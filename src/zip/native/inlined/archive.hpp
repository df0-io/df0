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

            // Reject candidates that are not actually at the end of the archive.
            const std::uint16_t comment_len = detail::read_u16_le(eocd + 20);
            if (tail_start + (i - 22) + 22 + comment_len != total)
                continue;

            // Reject split/multi-disk archives; DF-0 ZIP primitive supports only
            // single-disk archives for now.
            DF0_THROW_IF(
                detail::read_u16_le(eocd + 4) != 0 ||
                detail::read_u16_le(eocd + 6) != 0,
                "ZIP archive: split/multi-disk archives are not supported",
                errors::uninterpretable_data{});

            m_entry_count = detail::read_u16_le(eocd + 10);
            m_central_dir_size = detail::read_u32_le(eocd + 12);
            m_central_dir_offset = detail::read_u32_le(eocd + 16);

            // ZIP64 is not yet supported in this primitive.
            DF0_THROW_IF (m_entry_count == 0xFFFF ||
                m_central_dir_size == 0xFFFFFFFFu ||
                m_central_dir_offset == 0xFFFFFFFFu,
                "ZIP archive: ZIP64 is not supported",
                errors::uninterpretable_data{});

            // Validate that the central directory is fully present and
            // contains the declared number of complete records before
            // accepting the archive.
            const std::uint64_t cd_end = m_central_dir_offset + m_central_dir_size;
            DF0_THROW_IF(
                cd_end > total,
                "ZIP archive: central directory extends past end of source",
                errors::uninterpretable_data{});

            auto cd = m_source.read(
                m_central_dir_offset,
                static_cast<std::size_t>(m_central_dir_size));

            DF0_THROW_IF(
                cd.size() != static_cast<std::size_t>(m_central_dir_size),
                "ZIP archive: source returned short central directory",
                errors::uninterpretable_data{});

            {
                std::size_t check_pos = 0;
                entry_info tmp{};
                for (std::uint32_t idx = 0; idx < m_entry_count; ++idx)
                {
                    if (!parse_entry_record(cd, check_pos, tmp))
                        throw DF0_MAKE_ERROR(
                            "ZIP archive: truncated or malformed central directory",
                            errors::uninterpretable_data{});
                }
            }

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
            entry_info info{};
            if (!parse_entry_record(cd, pos, info))
                break;

            info.index = index;
            std::forward<Sink>(sink)(info);
            ++index;
        }
    }

private:
    bool parse_entry_record(
        const std::span<const std::byte>& cd,
        std::size_t& pos,
        entry_info& out) const
    {
        if (pos + 46 > cd.size())
            return false;

        if (detail::read_u32_le(cd.data() + pos) != detail::cdd_signature)
            return false;

        const std::uint16_t fname_len = detail::read_u16_le(cd.data() + pos + 28);
        const std::uint16_t extra_len = detail::read_u16_le(cd.data() + pos + 30);
        const std::uint16_t comment_len = detail::read_u16_le(cd.data() + pos + 32);

        if (pos + 46 + fname_len + extra_len + comment_len > cd.size())
            return false;

        // Reject ZIP64 entry fields until the extra-field parser exists.
        const std::uint32_t compressed = detail::read_u32_le(cd.data() + pos + 20);
        const std::uint32_t uncompressed = detail::read_u32_le(cd.data() + pos + 24);
        const std::uint32_t local_offset = detail::read_u32_le(cd.data() + pos + 42);

        DF0_THROW_IF(
            compressed == 0xFFFFFFFFu ||
            uncompressed == 0xFFFFFFFFu ||
            local_offset == 0xFFFFFFFFu,
            "ZIP archive: ZIP64 entry fields are not supported",
            errors::uninterpretable_data{});

        // Reject entries that live on another disk.
        DF0_THROW_IF(
            detail::read_u16_le(cd.data() + pos + 34) != 0,
            "ZIP archive: split/multi-disk entry is not supported",
            errors::uninterpretable_data{});

        out = entry_info{};
        out.file_name = std::string_view{
            reinterpret_cast<const char*>(cd.data() + pos + 46), fname_len};
        out.compression_method = detail::read_u16_le(cd.data() + pos + 10);
        out.crc32 = detail::read_u32_le(cd.data() + pos + 16);
        out.compressed_size = compressed;
        out.uncompressed_size = uncompressed;
        out.local_header_offset = local_offset;

        const std::uint16_t flags = detail::read_u16_le(cd.data() + pos + 8);
        out.is_encrypted = (flags & 0x0001u) != 0;
        out.has_data_descriptor = (flags & 0x0008u) != 0;

        pos += 46 + fname_len + extra_len + comment_len;
        return true;
    }

    Source m_source;
    std::uint64_t m_entry_count{0};
    std::uint64_t m_central_dir_offset{0};
    std::uint64_t m_central_dir_size{0};
    bool m_opened{false};
};

} // namespace df0::zip::native::inlined

#endif // DF0_ZIP_NATIVE_INLINED_ARCHIVE_HPP
