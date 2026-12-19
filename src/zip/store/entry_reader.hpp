/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ZIP_STORE_ENTRY_READER_HPP
#define DF0_ZIP_STORE_ENTRY_READER_HPP

#include "../byte_order.hpp"
#include "../concepts/zip_source.hpp"
#include "../crc32.hpp"
#include "../entry_info.hpp"
#include "../native/inlined/archive.hpp"
#include "../../error_tags.h"
#include "../../make_error.h"
#include "../../stream/read_result.hpp"
#include "../../throw_if.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace df0::zip::store
{

/**
 * @brief Seekable stream-source reader over a single STORE-compressed
 *        ZIP entry.
 *
 * Models the seekable-stream-source category from
 * `[API-STREAM-SOURCE-TAXONOMY]`. It exposes `seek()` and
 * `read_some(dest)` and owns no heap buffers.
 *
 * @tparam source_type A `df0::zip::concepts::zip_source` implementation.
 *
 * @note The @p source reference must outlive the reader.
 * @note The span returned by `read_some` is valid only until the next
 *       call into the underlying source.
 */
template<concepts::zip_source source_type>
class entry_reader
{
public:
    /**
     * @brief Opens a STORE entry for streaming reads.
     *
     * @param source The underlying ZIP byte source.
     * @param info   Entry metadata obtained from
     *               `df0::zip::directory_cursor::next`.
     *
     * @pre @p info.file_name must remain stable for the duration of the
     *      constructor. The constructor performs local-header reads before
     *      comparing the local and central-directory file names. If
     *      @p info came from `directory_cursor::next`, clear or copy
     *      `info.file_name` before calling this constructor.
     */
    entry_reader(source_type& source, const entry_info& info)
        : m_source{&source}
        , m_total{info.uncompressed_size}
        , m_remaining{info.uncompressed_size}
        , m_expected_crc{info.crc32}
    {
        DF0_THROW_IF(
            info.is_encrypted,
            "ZIP store entry_reader: encrypted entries are not supported",
            errors::uninterpretable_data{});

        DF0_THROW_IF(
            info.compression_method != 0,
            "ZIP store entry_reader: entry is not STORE-compressed",
            errors::uninterpretable_data{});

        DF0_THROW_IF(
            info.compressed_size != info.uncompressed_size,
            "ZIP store entry_reader: STORE entry compressed and uncompressed sizes differ",
            errors::uninterpretable_data{});

        auto lfh = m_source->read(info.local_header_offset, 30);
        DF0_THROW_IF(
            lfh.size() < 30,
            "ZIP store entry_reader: truncated local file header",
            errors::uninterpretable_data{});

        DF0_THROW_IF(
            read_u32_le(lfh.data()) != native::inlined::detail::lfh_signature,
            "ZIP store entry_reader: bad local file header signature",
            errors::uninterpretable_data{});

        const std::uint16_t fname_len =
            read_u16_le(lfh.data() + 26);
        const std::uint16_t extra_len =
            read_u16_le(lfh.data() + 28);

        if (!info.file_name.empty())
        {
            auto local_name = m_source->read(
                info.local_header_offset + 30,
                fname_len);

            DF0_THROW_IF(
                local_name.size() < fname_len,
                "ZIP store entry_reader: truncated local file name",
                errors::uninterpretable_data{});

            DF0_THROW_IF(
                (
                    std::string_view{
                        reinterpret_cast<const char*>(local_name.data()),
                        fname_len}
                    != info.file_name
                ),
                "ZIP store entry_reader: local and central directory names differ",
                errors::uninterpretable_data{});
        }

        m_payload_offset =
            info.local_header_offset + 30 + fname_len + extra_len;

        const std::uint64_t source_size = m_source->size();

        DF0_THROW_IF(
            m_payload_offset > source_size,
            "ZIP store entry_reader: local header extends past end of source",
            errors::uninterpretable_data{});

        DF0_THROW_IF(
            m_payload_offset + info.compressed_size > source_size,
            "ZIP store entry_reader: payload extends past end of source",
            errors::uninterpretable_data{});
    }

    /**
     * @brief Repositions the reader to @p offset within the entry payload.
     *
     * @return True if @p offset is within `[0, uncompressed_size]`;
     *         false otherwise.
     *
     * @note Random-access positioning invalidates the running CRC, so
     *       CRC validation is disabled until the reader is rewound to
     *       offset 0. Sequential reads from offset 0 retain validation.
     */
    bool seek(std::uint64_t offset)
    {
        if (offset > m_total)
            return false;
        m_position = offset;
        m_remaining = m_total - offset;
        m_completed = false;
        m_completed_result = {};
        if (offset == 0)
        {
            m_crc = crc32_init;
            m_crc_disabled = false;
        }
        else
        {
            m_crc_disabled = true;
        }
        return true;
    }

    /**
     * @brief Reads up to @p dest.size() bytes from the current position.
     *
     * The compressed stream is verified against `entry_info::crc32`
     * before the reader reports `step_result::done`. A CRC mismatch is
     * surfaced as `step_result::error` with
     * `stream_error::invalid_data`.
     *
     * @note @p dest must not be empty. If @p dest is empty, the call is a
     *       contract violation and the returned status is unspecified.
     *       Callers should always provide a non-empty destination when they
     *       expect data.
     *
     * @return A `read_result` carrying status and data. The returned
     *         span may be a view into the underlying `Source` memory.
     */
    df0::stream::read_result read_some(std::span<std::byte> dest)
    {
        if (m_completed)
            return m_completed_result;

        if (m_remaining == 0)
        {
            m_completed = true;
            if (!m_crc_disabled && crc32_final(m_crc) != m_expected_crc)
            {
                m_completed_result = {
                    .status = df0::stream::step_result::error,
                    .error = df0::stream::stream_error::invalid_data};
            }
            else
            {
                m_completed_result = {.status = df0::stream::step_result::done};
            }
            return m_completed_result;
        }

        if (dest.empty())
            return {.status = df0::stream::step_result::progress};

        const std::size_t request = std::min<std::size_t>(
            dest.size(),
            static_cast<std::size_t>(m_remaining));

        auto chunk = m_source->read(m_payload_offset + m_position, request);

        if (chunk.size() != request)
        {
            m_completed = true;
            m_completed_result = {
                .status = df0::stream::step_result::error,
                .error = df0::stream::stream_error::invalid_data};
            return m_completed_result;
        }

        m_position += chunk.size();
        m_remaining -= chunk.size();

        if (!m_crc_disabled)
            m_crc = crc32_update(m_crc, chunk.data(), chunk.size());

        return {
            .status = df0::stream::step_result::progress,
            .data = chunk};
    }

private:
    source_type* m_source;
    std::uint64_t m_payload_offset{0};
    std::uint64_t m_total{0};
    std::uint64_t m_remaining{0};
    std::uint64_t m_position{0};
    std::uint32_t m_expected_crc{0};
    std::uint32_t m_crc{crc32_init};
    bool m_crc_disabled{false};
    bool m_completed{false};
    df0::stream::read_result m_completed_result{};
};

} // namespace df0::zip::store

#endif // DF0_ZIP_STORE_ENTRY_READER_HPP
