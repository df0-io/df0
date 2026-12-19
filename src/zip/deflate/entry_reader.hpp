/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ZIP_DEFLATE_ENTRY_READER_HPP
#define DF0_ZIP_DEFLATE_ENTRY_READER_HPP

#include "../byte_order.hpp"
#include "../concepts/zip_source.hpp"
#include "../crc32.hpp"
#include "../entry_info.hpp"
#include "../native/inlined/archive.hpp"
#include "../../deflate/concepts/decoder.hpp"
#include "../../deflate/reader.hpp"
#include "../../error_tags.h"
#include "../../make_error.h"
#include "../../stream/read_result.hpp"
#include "../../throw_if.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace df0::zip::deflate
{

namespace detail
{

/**
 * @brief Stream source over a bounded byte range of a `zip_source`.
 *
 * Converts `Source::read(offset, count)` (contiguous-view API) into the
 * unseekable-stream-source `read_some(dest)` API expected by
 * `df0::deflate::reader`. Ignores @p dest and returns the underlying
 * source's own view.
 *
 * @note This source is only driven by `df0::deflate::native::inlined::reader`.
 *       The DEFLATE reader never calls `read_some` with an empty destination;
 *       therefore `need_input` for an empty `dest` is a defensive contract
 *       violation path for unsupported direct callers.
 */
template<concepts::zip_source source_type>
class range_source
{
public:
    range_source(source_type& source, std::uint64_t start, std::uint64_t size)
        : m_source{&source}
        , m_pos{start}
        , m_remaining{size}
    {}

    df0::stream::read_result read_some(std::span<std::byte> dest)
    {
        if (m_remaining == 0)
            return {.status = df0::stream::step_result::done};

        if (dest.empty())
            return {.status = df0::stream::step_result::need_input};

        const std::size_t take = std::min<std::size_t>(
            static_cast<std::size_t>(m_remaining),
            dest.size());

        auto chunk = m_source->read(m_pos, take);
        m_pos += chunk.size();
        m_remaining -= chunk.size();

        if (chunk.empty())
            return {.status = df0::stream::step_result::done};

        return {
            .status = df0::stream::step_result::progress,
            .data = chunk};
    }

private:
    source_type* m_source;
    std::uint64_t m_pos{0};
    std::uint64_t m_remaining{0};
};

} // namespace detail

/**
 * @brief Unseekable stream-source reader over a single DEFLATE-compressed
 *        ZIP entry.
 *
 * Models the unseekable-stream-source category from
 * `[API-STREAM-SOURCE-TAXONOMY]`. The `pump`-based backend contract is
 * hidden inside `df0::deflate::reader`.
 *
 * @tparam source_type  A `df0::zip::concepts::zip_source` implementation.
 * @tparam decoder_type A `df0::deflate::concepts::decoder` backend.
 *
 * @note The @p source and @p decoder references must outlive the reader.
 */
template<concepts::zip_source source_type,
         ::df0::deflate::concepts::decoder decoder_type>
class entry_reader
{
public:
    /**
     * @brief Opens a DEFLATE entry for streaming reads.
     *
     * @param source  The underlying ZIP byte source.
     * @param info    Entry metadata from
     *                `df0::zip::directory_cursor::next`.
     * @param decoder Caller-owned DEFLATE backend. The backend must be in
     *                its initial state (or reset beforehand if reused).
     */
    entry_reader(source_type& source, const entry_info& info, decoder_type& decoder)
        : m_reader{make_reader(source, info, decoder)}
        , m_expected_size{info.uncompressed_size}
        , m_expected_crc{info.crc32}
    {}

    /**
     * @brief Reads up to @p dest.size() decompressed bytes.
     *
     * The decompressed stream is verified against `entry_info::crc32`
     * before the reader reports `step_result::done`. A CRC mismatch is
     * surfaced as `step_result::error` with
     * `stream_error::invalid_data`.
     *
     * @note @p dest must not be empty. If @p dest is empty, the call is a
     *       contract violation and the returned status is unspecified.
     *       Callers should always provide a non-empty destination when they
     *       expect data.
     *
     * @return A `read_result` carrying status, data, and error category.
     */
    df0::stream::read_result read_some(std::span<std::byte> dest)
    {
        if (m_completed)
            return m_completed_result;

        auto res = m_reader.read_some(dest);

        if (res.status == df0::stream::step_result::progress &&
            !res.data.empty())
        {
            m_output_size += res.data.size();

            if (m_output_size > m_expected_size)
            {
                m_completed = true;
                m_completed_result = {
                    .status = df0::stream::step_result::error,
                    .error = df0::stream::stream_error::invalid_data};
                return m_completed_result;
            }

            m_crc = crc32_update(m_crc, res.data.data(), res.data.size());
        }

        if (res.status == df0::stream::step_result::done)
        {
            m_completed = true;

            if (m_output_size != m_expected_size)
            {
                m_completed_result = {
                    .status = df0::stream::step_result::error,
                    .error = df0::stream::stream_error::invalid_data};
            }
            else if (crc32_final(m_crc) != m_expected_crc)
            {
                m_completed_result = {
                    .status = df0::stream::step_result::error,
                    .error = df0::stream::stream_error::invalid_data};
            }
            else
            {
                m_completed_result = res;
            }
            return m_completed_result;
        }

        return res;
    }

private:
    using inner_reader_t =
        ::df0::deflate::reader<detail::range_source<source_type>, decoder_type>;

    static std::uint64_t compute_payload_offset(
        source_type& source, const entry_info& info)
    {
        DF0_THROW_IF(
            info.is_encrypted,
            "ZIP deflate entry_reader: encrypted entries are not supported",
            errors::uninterpretable_data{});

        DF0_THROW_IF(
            info.compression_method != 8,
            "ZIP deflate entry_reader: entry is not DEFLATE-compressed",
            errors::uninterpretable_data{});

        auto lfh = source.read(info.local_header_offset, 30);
        DF0_THROW_IF(
            lfh.size() < 30,
            "ZIP deflate entry_reader: truncated local file header",
            errors::uninterpretable_data{});

        DF0_THROW_IF(
            read_u32_le(lfh.data()) != native::inlined::detail::lfh_signature,
            "ZIP deflate entry_reader: bad local file header signature",
            errors::uninterpretable_data{});

        const std::uint16_t fname_len =
            read_u16_le(lfh.data() + 26);
        const std::uint16_t extra_len =
            read_u16_le(lfh.data() + 28);

        if (!info.file_name.empty())
        {
            auto local_name = source.read(
                info.local_header_offset + 30,
                fname_len);

            DF0_THROW_IF(
                local_name.size() < fname_len,
                "ZIP deflate entry_reader: truncated local file name",
                errors::uninterpretable_data{});

            DF0_THROW_IF(
                (
                    std::string_view{
                        reinterpret_cast<const char*>(local_name.data()),
                        fname_len}
                    != info.file_name
                ),
                "ZIP deflate entry_reader: local and central directory names differ",
                errors::uninterpretable_data{});
        }

        return info.local_header_offset + 30 + fname_len + extra_len;
    }

    static inner_reader_t make_reader(
        source_type& source, const entry_info& info, decoder_type& decoder)
    {
        const std::uint64_t offset = compute_payload_offset(source, info);

        DF0_THROW_IF(
            offset > source.size(),
            "ZIP deflate entry_reader: local header extends past end of source",
            errors::uninterpretable_data{});

        DF0_THROW_IF(
            offset + info.compressed_size > source.size(),
            "ZIP deflate entry_reader: payload extends past end of source",
            errors::uninterpretable_data{});

        detail::range_source<source_type> cs{source, offset, info.compressed_size};
        return inner_reader_t{std::move(cs), decoder};
    }

    inner_reader_t m_reader;
    std::uint64_t m_expected_size{0};
    std::uint64_t m_output_size{0};
    std::uint32_t m_expected_crc{0};
    std::uint32_t m_crc{crc32_init};
    bool m_completed{false};
    df0::stream::read_result m_completed_result{};
};

} // namespace df0::zip::deflate

#endif // DF0_ZIP_DEFLATE_ENTRY_READER_HPP
