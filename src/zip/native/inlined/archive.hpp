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
 *       - central-directory digital-signature records.
 *
 *       These are unsupported until the corresponding APPNOTE structures
 *       are explicitly parsed; they fail with a typed DF-0 error rather
 *       than being partially accepted.
 *
 * @note EOCD detection commits to the first candidate from the end of the
 *       file whose `comment_len` field accounts exactly for the remaining
 *       bytes. This is the standard first-candidate semantic; rejecting
 *       archives whose comment contains a self-consistent EOCD-like record
 *       is not implemented.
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

        for (;;)
        {
            if (detail::read_u32_le(tail.data() + candidate) == detail::eocd_signature)
            {
                const std::byte* eocd = tail.data() + candidate;
                const std::uint16_t comment_len = detail::read_u16_le(eocd + 20);

                // Standard PKWARE EOCD signal: the comment field must
                // account exactly for the rest of the file. Coincidental
                // signature bytes inside a comment almost never satisfy
                // this relationship, so the first candidate that does is
                // committed to.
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

                    DF0_THROW_IF (
                        cd_size == 0xFFFFFFFFu || cd_offset == 0xFFFFFFFFu,
                        "ZIP archive: ZIP64 is not supported",
                        errors::uninterpretable_data{});

                    DF0_THROW_IF (
                        this_disk != 0 || disk_with_cd != 0 ||
                        entries_this_disk != total_entries,
                        "ZIP archive: split/multi-disk archives are not supported",
                        errors::uninterpretable_data{});

                    const std::uint64_t cd_end =
                        static_cast<std::uint64_t>(cd_offset) + cd_size;

                    DF0_THROW_IF (cd_end > eocd_offset,
                        "ZIP archive: central directory overlaps EOCD",
                        errors::uninterpretable_data{});

                    auto cd = m_source.read(
                        cd_offset,
                        static_cast<std::size_t>(cd_size));

                    DF0_THROW_IF (cd.size() != static_cast<std::size_t>(cd_size),
                        "ZIP archive: could not read central directory",
                        errors::uninterpretable_data{});

                    std::size_t check_pos = 0;

                    for (std::uint32_t idx = 0; idx < total_entries; ++idx)
                    {
                        entry_info tmp{};

                        DF0_THROW_IF (!detail::parse_entry_record(cd, check_pos, tmp),
                            "ZIP archive: malformed central directory entry",
                            errors::uninterpretable_data{});
                    }

                    // Reject unsupported trailing records, including
                    // digital-signature records, until explicitly
                    // supported.
                    DF0_THROW_IF (check_pos != cd.size(),
                        "ZIP archive: unsupported trailing records in central directory",
                        errors::uninterpretable_data{});

                    m_entry_count = total_entries;
                    m_central_dir_size = cd_size;
                    m_central_dir_offset = cd_offset;
                    m_opened = true;
                    return;
                }
            }

            if (candidate == 0)
                break;

            --candidate;
        }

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
