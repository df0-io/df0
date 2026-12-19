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

#include "detail/central_directory.hpp"
#include "directory_cursor.hpp"
#include "../../../stream/step_result.hpp"
#include "../../concepts/zip_source.hpp"
#include "../../entry_info.hpp"
#include "../../../error_tags.h"
#include "../../../make_error.h"
#include "../../../throw_if.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

namespace df0::zip::native::inlined
{

/**
 * @brief Allocation-free stateless ZIP archive primitive.
 *
 * @tparam source_type A `df0::zip::concepts::zip_source` implementation.
 *
 * @note The archive itself performs no heap allocation and holds no
 *       internal read buffers. All byte movement is delegated to the
 *       caller-owned @p source and to `df0::deflate::decoder`.
 *
 * @note The current native ZIP archive deliberately rejects:
 *       - ZIP64 archives,
 *       - split/multi-disk archives,
 *       - central-directory digital-signature records,
 *       - archives whose trailing comment contains a self-consistent
 *         EOCD-like record that would otherwise hide the real central
 *         directory.
 *
 *       These are unsupported until the corresponding APPNOTE structures
 *       are explicitly parsed; they fail with a typed DF-0 error rather
 *       than being partially accepted.
 */
template<concepts::zip_source source_type>
class archive
{
public:
    explicit archive(source_type source)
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

        std::size_t candidate = tail.size() - 22;
        bool saw_zip64_candidate = false;
        bool saw_unsupported_layout = false;

        for (;;)
        {
            if (detail::read_u32_le(tail.data() + candidate) == detail::eocd_signature)
            {
                const std::byte* eocd = tail.data() + candidate;

                // Reject candidates that are not actually at the end of
                // the archive.
                const std::uint16_t comment_len = detail::read_u16_le(eocd + 20);

                if (tail_start + candidate + 22 + comment_len == total)
                {
                    const std::uint16_t this_disk         = detail::read_u16_le(eocd + 4);
                    const std::uint16_t disk_with_cd      = detail::read_u16_le(eocd + 6);
                    const std::uint16_t entries_this_disk = detail::read_u16_le(eocd + 8);
                    const std::uint16_t total_entries     = detail::read_u16_le(eocd + 10);
                    const std::uint32_t cd_size           = detail::read_u32_le(eocd + 12);
                    const std::uint32_t cd_offset         = detail::read_u32_le(eocd + 16);

                    const std::uint64_t eocd_offset =
                        tail_start + static_cast<std::uint64_t>(candidate);

                    // Structural directory bounds must match this candidate.
                    if (cd_offset + static_cast<std::uint64_t>(cd_size) == eocd_offset)
                    {
                        // A classic (non-ZIP64) archive may legitimately
                        // carry 65,535 entries, so entry-count sentinels
                        // alone do not imply ZIP64. Only the 32-bit
                        // offset/size sentinels do.
                        const bool is_zip64_candidate =
                            cd_size == 0xFFFFFFFFu ||
                            cd_offset == 0xFFFFFFFFu;

                        if (is_zip64_candidate)
                        {
                            // Cannot validate ZIP64 with only 32-bit
                            // fields. Skip this candidate and keep
                            // searching in case a real EOCD exists lower
                            // in the tail.
                            saw_zip64_candidate = true;
                        }
                        else
                        {
                            const std::uint64_t cd_end =
                                static_cast<std::uint64_t>(cd_offset) + cd_size;

                            if (cd_end <= total)
                            {
                                const bool unsupported_layout =
                                    this_disk != 0 ||
                                    disk_with_cd != 0 ||
                                    entries_this_disk != total_entries;

                                if (unsupported_layout)
                                {
                                    // Do not throw here: this candidate may
                                    // be comment bytes that merely resemble
                                    // an EOCD. Remember the layout problem
                                    // and keep scanning for a real EOCD.
                                    saw_unsupported_layout = true;
                                }
                                else
                                {
                                    // Confirm the central directory is
                                    // well-formed before committing to this
                                    // candidate. Reading the CD invalidates
                                    // `tail`; on validation failure we
                                    // refresh `tail` before continuing.
                                    auto cd = m_source.read(
                                        cd_offset,
                                        static_cast<std::size_t>(cd_size));

                                    bool cd_ok =
                                        cd.size() == static_cast<std::size_t>(cd_size);

                                    if (cd_ok)
                                    {
                                        std::size_t check_pos = 0;

                                        for (std::uint32_t idx = 0; idx < total_entries; ++idx)
                                        {
                                            entry_info tmp{};

                                            if (!detail::parse_entry_record(cd, check_pos, tmp))
                                            {
                                                cd_ok = false;
                                                break;
                                            }
                                        }

                                        // Reject unsupported trailing records,
                                        // including digital-signature records,
                                        // until explicitly supported.
                                        if (cd_ok && check_pos != cd.size())
                                            cd_ok = false;
                                    }

                                    if (cd_ok)
                                    {
                                        // Commit only after full validation
                                        // succeeds.
                                        m_entry_count = total_entries;
                                        m_central_dir_size = cd_size;
                                        m_central_dir_offset = cd_offset;
                                        m_opened = true;
                                        return;
                                    }
                                }

                                // Refresh `tail` after the CD read; the
                                // previous read invalidated the span.
                                tail = m_source.read(
                                    tail_start,
                                    static_cast<std::size_t>(tail_len));

                                DF0_THROW_IF (tail.size() < 22,
                                    "ZIP archive: could not read tail",
                                    errors::uninterpretable_data{});

                                // Resume from below the rejected candidate.
                                // If the refreshed tail is shorter, clamp.
                                candidate = std::min<std::size_t>(
                                    candidate,
                                    tail.size() - 22);
                            }
                        }
                    }
                }
            }

            if (candidate == 0)
                break;

            --candidate;
        }

        if (saw_zip64_candidate)
            throw DF0_MAKE_ERROR(
                "ZIP archive: ZIP64 is not supported",
                errors::uninterpretable_data{});

        if (saw_unsupported_layout)
            throw DF0_MAKE_ERROR(
                "ZIP archive: split/multi-disk archives are not supported",
                errors::uninterpretable_data{});

        throw DF0_MAKE_ERROR(
            "ZIP archive: EOCD not found",
            errors::uninterpretable_data{});
    }

    std::uint64_t entry_count() const noexcept
    {
        return m_entry_count;
    }

    /**
     * @brief Returns a pull-driven cursor over the central directory.
     *
     * @note @ref entry_info::file_name is only valid until the next call
     *       into the cursor's underlying source (the next `next()` call).
     */
    directory_cursor<source_type> entries() noexcept
    {
        return directory_cursor<source_type>{
            m_source,
            m_central_dir_offset,
            m_central_dir_size,
            static_cast<std::uint32_t>(m_entry_count)
        };
    }

private:
    source_type m_source;
    std::uint64_t m_entry_count{0};
    std::uint64_t m_central_dir_offset{0};
    std::uint64_t m_central_dir_size{0};
    bool m_opened{false};
};

} // namespace df0::zip::native::inlined

#endif // DF0_ZIP_NATIVE_INLINED_ARCHIVE_HPP
