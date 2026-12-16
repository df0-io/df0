/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ZIP_NATIVE_INLINED_ARCHIVE_HPP
#define DF0_ZIP_NATIVE_INLINED_ARCHIVE_HPP

#include "../../concepts/zip_source.hpp"
#include "../../entry_info.hpp"
#include "../../../deflate/concepts/decoder.hpp"
#include "../../../error_tags.h"
#include "../../../make_error.h"
#include "../../../throw_if.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <utility>

namespace df0::zip::native::inlined
{

namespace detail
{

inline std::uint16_t byteswap_u16(std::uint16_t v) noexcept
{
    return static_cast<std::uint16_t>((v << 8) | (v >> 8));
}

inline std::uint32_t byteswap_u32(std::uint32_t v) noexcept
{
    return ((v & 0x000000FFu) << 24) |
           ((v & 0x0000FF00u) << 8)  |
           ((v & 0x00FF0000u) >> 8)  |
           ((v & 0xFF000000u) >> 24);
}

inline std::uint16_t read_u16_le(const std::byte* p) noexcept
{
    std::uint16_t v = 0;
    std::memcpy(&v, p, sizeof(v));

    if constexpr (std::endian::native == std::endian::big)
        v = detail::byteswap_u16(v);

    return v;
}

inline std::uint32_t read_u32_le(const std::byte* p) noexcept
{
    std::uint32_t v = 0;
    std::memcpy(&v, p, sizeof(v));

    if constexpr (std::endian::native == std::endian::big)
        v = detail::byteswap_u32(v);

    return v;
}

inline constexpr std::uint32_t eocd_signature = 0x06054b50u;
inline constexpr std::uint32_t cdd_signature  = 0x02014b50u;
inline constexpr std::uint32_t lfh_signature  = 0x04034b50u;

} // namespace detail

/**
 * @brief Allocation-free stateless ZIP archive primitive.
 *
 * @tparam Source A `df0::zip::concepts::zip_source` implementation.
 *
 * @note The archive itself performs no heap allocation and holds no
 *       internal read buffers. All byte movement is delegated to the
 *       caller-owned @p Source and to `df0::deflate::decoder`.
 */
template<concepts::zip_source Source>
class archive
{
public:
    explicit archive(Source source)
        : m_source{std::move(source)}
    {}

    /**
     * @brief Parses the End of Central Directory record and validates
     *        the archive layout. Throws a DF-0 error on malformed input.
     *        Idempotent — calling twice re-parses from scratch.
     */
    void open()
    {
        m_opened = false;
        m_entry_count = 0;
        m_central_dir_offset = 0;
        m_central_dir_size = 0;

        const std::uint64_t total = m_source.size();
        DF0_THROW_IF (total < 22,
            "ZIP archive: file too small",
            errors::uninterpretable_data{});

        const std::uint64_t tail_len = std::min<std::uint64_t>(total, 22 + 65535);
        const std::uint64_t tail_start = total - tail_len;

        auto tail = m_source.read(tail_start, static_cast<std::size_t>(tail_len));
        DF0_THROW_IF (tail.size() < 22,
            "ZIP archive: could not read tail",
            errors::uninterpretable_data{});

        for (std::size_t i = tail.size(); i >= 22; --i)
        {
            if (detail::read_u32_le(tail.data() + i - 22) != detail::eocd_signature)
                continue;

            const std::byte* eocd = tail.data() + i - 22;
            m_entry_count = detail::read_u16_le(eocd + 10);
            m_central_dir_size = detail::read_u32_le(eocd + 12);
            m_central_dir_offset = detail::read_u32_le(eocd + 16);

            // ZIP64 is not yet supported in this primitive.
            DF0_THROW_IF (m_entry_count == 0xFFFF ||
                m_central_dir_size == 0xFFFFFFFFu ||
                m_central_dir_offset == 0xFFFFFFFFu,
                "ZIP archive: ZIP64 is not supported",
                errors::uninterpretable_data{});

            m_opened = true;
            return;
        }
        throw DF0_MAKE_ERROR("ZIP archive: EOCD not found", errors::uninterpretable_data{});
    }

    std::uint64_t entry_count() const noexcept
    {
        return m_entry_count;
    }

    /**
     * @brief Invokes @p sink with each @ref entry_info parsed from the
     *        central directory.
     *
     * @note @ref entry_info::file_name is only valid for the duration of
     *       the call. Copy it if you need it longer.
     */
    template<typename Sink>
    void for_each_entry(Sink&& sink)
    {
        if (!m_opened)
            return;

        auto cd = m_source.read(
            m_central_dir_offset,
            static_cast<std::size_t>(m_central_dir_size));

        std::size_t pos = 0;
        std::uint32_t index = 0;

        while (pos + 46 <= cd.size())
        {
            if (detail::read_u32_le(cd.data() + pos) != detail::cdd_signature)
                break;

            const std::uint16_t fname_len = detail::read_u16_le(cd.data() + pos + 28);
            const std::uint16_t extra_len = detail::read_u16_le(cd.data() + pos + 30);
            const std::uint16_t comment_len = detail::read_u16_le(cd.data() + pos + 32);

            if (pos + 46 + fname_len + extra_len + comment_len > cd.size())
                break;

            entry_info info{};
            info.index = index;
            info.file_name = std::string_view{
                reinterpret_cast<const char*>(cd.data() + pos + 46), fname_len};
            info.compression_method = detail::read_u16_le(cd.data() + pos + 10);
            info.crc32 = detail::read_u32_le(cd.data() + pos + 16);
            info.compressed_size = detail::read_u32_le(cd.data() + pos + 20);
            info.uncompressed_size = detail::read_u32_le(cd.data() + pos + 24);
            info.local_header_offset = detail::read_u32_le(cd.data() + pos + 42);

            const std::uint16_t flags = detail::read_u16_le(cd.data() + pos + 8);
            info.is_encrypted = (flags & 0x0001u) != 0;
            info.has_data_descriptor = (flags & 0x0008u) != 0;

            std::forward<Sink>(sink)(info);

            pos += 46 + fname_len + extra_len + comment_len;
            ++index;
        }
    }

    /**
     * @brief Reads up to @p dest.size() bytes of a STORE-compressed entry
     *        described by @p info, starting at the beginning of the entry.
     *
     * @param info        Entry metadata obtained from @ref for_each_entry.
     * @param dest        Destination buffer.
     * @param bytes_read  Number of bytes actually written.
     * @return True on success, false on error (or malformed archive).
     *
     * @note This overload handles uncompressed (STORE) entries only. It
     *       returns `false` if @p info is not STORE-compressed. Use the
     *       `Decoder&` overload for DEFLATE-compressed entries.
     * @note The destination buffer is not null-terminated. Only @p bytes_read
     *       bytes are valid after the call.
     */
    bool read_entry(
        const entry_info& info,
        std::span<std::byte> dest,
        std::size_t& bytes_read)
    {
        bytes_read = 0;

        if (info.is_encrypted)
            return false;

        if (info.compression_method != 0)
            return false;

        auto lfh = m_source.read(info.local_header_offset, 30);
        if (lfh.size() < 30)
            return false;

        if (detail::read_u32_le(lfh.data()) != detail::lfh_signature)
            return false;

        const std::uint16_t fname_len = detail::read_u16_le(lfh.data() + 26);
        const std::uint16_t extra_len = detail::read_u16_le(lfh.data() + 28);
        const std::uint64_t data_offset =
            info.local_header_offset + 30 + fname_len + extra_len;

        // Clamp to the declared uncompressed size so a caller-provided
        // oversized buffer cannot read past the entry boundary into
        // neighbouring ZIP records.
        const std::size_t requested = std::min<std::size_t>(
            dest.size(),
            static_cast<std::size_t>(info.uncompressed_size));

        auto data = m_source.read(data_offset, requested);
        const std::size_t to_copy = std::min(requested, data.size());
        if (to_copy > 0)
            std::memcpy(dest.data(), data.data(), to_copy);
        bytes_read = to_copy;
        return true;
    }

    /**
     * @brief Reads up to @p dest.size() bytes of a DEFLATE-compressed entry
     *        described by @p info, starting at the beginning of the entry.
     *
     * @tparam Decoder Must satisfy `df0::deflate::concepts::decoder`.
     * @param info        Entry metadata obtained from @ref for_each_entry.
     * @param dest        Destination buffer.
     * @param bytes_read  Number of bytes actually written.
     * @param decoder     Caller-owned DEFLATE decoder. The decoder is not
     *                    reset by this function; call `decoder.reset()`
     *                    before reuse if the decoder holds state from a
     *                    previous entry.
     * @return True on success, false on error (or malformed archive).
     *
     * @note This overload handles DEFLATE-compressed entries only. It
     *       returns `false` if @p info is not DEFLATE-compressed. Use the
     *       STORE-only overload for uncompressed entries.
     * @note The destination buffer is not null-terminated. Only @p bytes_read
     *       bytes are valid after the call.
     */
    template<deflate::concepts::decoder Decoder>
    bool read_entry(
        const entry_info& info,
        std::span<std::byte> dest,
        std::size_t& bytes_read,
        Decoder& decoder)
    {
        bytes_read = 0;

        if (info.is_encrypted)
            return false;

        if (info.compression_method != 8)
            return false;

        auto lfh = m_source.read(info.local_header_offset, 30);
        if (lfh.size() < 30)
            return false;

        if (detail::read_u32_le(lfh.data()) != detail::lfh_signature)
            return false;

        const std::uint16_t fname_len = detail::read_u16_le(lfh.data() + 26);
        const std::uint16_t extra_len = detail::read_u16_le(lfh.data() + 28);
        const std::uint64_t data_offset =
            info.local_header_offset + 30 + fname_len + extra_len;

        std::uint64_t in_pos = data_offset;
        std::uint64_t in_remaining = info.compressed_size;
        std::size_t out_pos = 0;

        while (out_pos < dest.size())
        {
            if (in_remaining == 0)
                break;

            const std::size_t in_chunk_len = std::min<std::size_t>(
                static_cast<std::size_t>(in_remaining), 4096);
            auto in_chunk = m_source.read(in_pos, in_chunk_len);
            if (in_chunk.empty())
                return false;

            const bool finished = (in_remaining == in_chunk.size());
            auto res = decoder.pump(in_chunk, dest.subspan(out_pos), finished);

            in_pos += res.input_consumed;
            in_remaining -= res.input_consumed;
            out_pos += res.output_produced;

            if (res.error)
                return false;
            if (res.done)
                break;
            if (res.input_consumed == 0 && res.output_produced == 0)
            {
                // No progress from the decoder. Unless the stream has
                // explicitly reached end-of-DEFLATE, this indicates a
                // malformed or truncated stream. Fail loudly instead of
                // silently truncating the output.
                if (!res.done)
                    return false;
                break;
            }
        }

        bytes_read = out_pos;
        return true;
    }

    /**
     * @brief Reads up to @p dest.size() bytes of a STORE-compressed entry
     *        at @p entry_index from the beginning of the entry.
     *
     * @param entry_index Central-directory entry index.
     * @param dest        Destination buffer.
     * @param bytes_read  Number of bytes actually written.
     * @return True on success, false on error (or malformed archive).
     *
     * @note This overload handles uncompressed (STORE) entries only. Use the
     *       `Decoder&` overload for DEFLATE-compressed entries.
     * @note The destination buffer is not null-terminated. Only @p bytes_read
     *       bytes are valid after the call.
     * @note Compatibility helper. Prefer the overload that accepts an
     *       @ref entry_info obtained from @ref for_each_entry, which
     *       avoids re-parsing the central directory for every read.
     */
    bool read_entry(
        std::uint32_t entry_index,
        std::span<std::byte> dest,
        std::size_t& bytes_read)
    {
        bytes_read = 0;

        entry_info info{};
        if (!find_entry_info(entry_index, info))
            return false;

        return read_entry(info, dest, bytes_read);
    }

    /**
     * @brief Reads up to @p dest.size() bytes of a DEFLATE-compressed entry
     *        at @p entry_index from the beginning of the entry.
     *
     * @tparam Decoder Must satisfy `df0::deflate::concepts::decoder`.
     * @param entry_index Central-directory entry index.
     * @param dest        Destination buffer.
     * @param bytes_read  Number of bytes actually written.
     * @param decoder     Caller-owned DEFLATE decoder. The decoder is not
     *                    reset by this function; call `decoder.reset()`
     *                    before reuse if the decoder holds state from a
     *                    previous entry.
     * @return True on success, false on error (or malformed archive).
     *
     * @note This overload handles DEFLATE-compressed entries only. Use the
     *       STORE-only overload for uncompressed entries.
     * @note The destination buffer is not null-terminated. Only @p bytes_read
     *       bytes are valid after the call.
     * @note Compatibility helper. Prefer the overload that accepts an
     *       @ref entry_info obtained from @ref for_each_entry, which
     *       avoids re-parsing the central directory for every read.
     */
    template<deflate::concepts::decoder Decoder>
    bool read_entry(
        std::uint32_t entry_index,
        std::span<std::byte> dest,
        std::size_t& bytes_read,
        Decoder& decoder)
    {
        bytes_read = 0;

        entry_info info{};
        if (!find_entry_info(entry_index, info))
            return false;

        return read_entry(info, dest, bytes_read, decoder);
    }

private:
    bool find_entry_info(std::uint32_t entry_index, entry_info& out_info)
    {
        auto cd = m_source.read(
            m_central_dir_offset,
            static_cast<std::size_t>(m_central_dir_size));

        std::size_t pos = 0;
        std::uint32_t index = 0;

        while (pos + 46 <= cd.size())
        {
            if (detail::read_u32_le(cd.data() + pos) != detail::cdd_signature)
                break;

            const std::uint16_t fname_len = detail::read_u16_le(cd.data() + pos + 28);
            const std::uint16_t extra_len = detail::read_u16_le(cd.data() + pos + 30);
            const std::uint16_t comment_len = detail::read_u16_le(cd.data() + pos + 32);

            if (pos + 46 + fname_len + extra_len + comment_len > cd.size())
                break;

            if (index == entry_index)
            {
                out_info.index = index;
                out_info.file_name = std::string_view{
                    reinterpret_cast<const char*>(cd.data() + pos + 46), fname_len};
                out_info.compression_method = detail::read_u16_le(cd.data() + pos + 10);
                out_info.crc32 = detail::read_u32_le(cd.data() + pos + 16);
                out_info.compressed_size = detail::read_u32_le(cd.data() + pos + 20);
                out_info.uncompressed_size = detail::read_u32_le(cd.data() + pos + 24);
                out_info.local_header_offset = detail::read_u32_le(cd.data() + pos + 42);

                const std::uint16_t flags = detail::read_u16_le(cd.data() + pos + 8);
                out_info.is_encrypted = (flags & 0x0001u) != 0;
                out_info.has_data_descriptor = (flags & 0x0008u) != 0;

                return true;
            }

            pos += 46 + fname_len + extra_len + comment_len;
            ++index;
        }

        return false;
    }

    Source m_source;
    std::uint64_t m_entry_count{0};
    std::uint64_t m_central_dir_offset{0};
    std::uint64_t m_central_dir_size{0};
    bool m_opened{false};
};

} // namespace df0::zip::native::inlined

#endif // DF0_ZIP_NATIVE_INLINED_ARCHIVE_HPP
