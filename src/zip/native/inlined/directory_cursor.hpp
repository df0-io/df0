/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ZIP_NATIVE_INLINED_DIRECTORY_CURSOR_HPP
#define DF0_ZIP_NATIVE_INLINED_DIRECTORY_CURSOR_HPP

#include "../../../stream/step_result.hpp"
#include "../../concepts/zip_source.hpp"
#include "../../entry_info.hpp"
#include "detail/central_directory.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>

namespace df0::zip::native::inlined
{

/**
 * @brief Pull-driven cursor over a ZIP archive's central directory.
 *
 * The cursor emits one @ref entry_info per `next()` call through the
 * caller-supplied receiver. It owns no heap buffers and relies on the
 * caller's `df0::zip::concepts::zip_source` for random access.
 *
 * @tparam source_type A `df0::zip::concepts::zip_source` implementation.
 *
 * @note Preferred construction is through `archive::entries()`.
 *       Direct construction is supported only for callers that have
 *       already validated `central_dir_offset`, `central_dir_size`, and
 *       `entry_count` through `archive::open()`. The cursor itself still
 *       performs record-by-record bounds checks.
 *
 * @note The underlying source must outlive the cursor.
 *
 * @note This cursor is not reentrant. The receiver must not call
 *       `next()` on the same cursor from inside a callback. A reentrant
 *       call returns `step_result::error`.
 */
template<concepts::zip_source source_type>
class directory_cursor
{
public:
    directory_cursor(
        source_type& source,
        std::uint64_t central_dir_offset,
        std::uint64_t central_dir_size,
        std::uint32_t entry_count)
        : m_source{&source}
        , m_central_dir_offset{central_dir_offset}
        , m_central_dir_size{central_dir_size}
        , m_entry_count{entry_count}
    {}

    template<typename receiver_type>
    df0::stream::step_result next(receiver_type&& receiver)
    {
        if (m_in_next)
            return df0::stream::step_result::error;

        m_in_next = true;

        struct reset_flag
        {
            bool& flag;
            ~reset_flag() { flag = false; }
        } reset{m_in_next};

        if (m_index >= m_entry_count)
            return df0::stream::step_result::done;

        if (m_position + 46 > m_central_dir_size)
            return df0::stream::step_result::error;

        const std::uint64_t record_offset =
            m_central_dir_offset + m_position;

        // Read the fixed header first to learn full record size.
        auto header = m_source->read(record_offset, 46);
        if (header.size() < 46)
            return df0::stream::step_result::error;

        const std::uint16_t fname_len =
            detail::read_u16_le(header.data() + 28);
        const std::uint16_t extra_len =
            detail::read_u16_le(header.data() + 30);
        const std::uint16_t comment_len =
            detail::read_u16_le(header.data() + 32);

        const std::uint64_t record_len =
            46 +
            static_cast<std::uint64_t>(fname_len) +
            static_cast<std::uint64_t>(extra_len) +
            static_cast<std::uint64_t>(comment_len);

        if (record_len > m_central_dir_size - m_position)
            return df0::stream::step_result::error;

        auto record = m_source->read(
            record_offset,
            static_cast<std::size_t>(record_len));

        if (record.size() != static_cast<std::size_t>(record_len))
            return df0::stream::step_result::error;

        entry_info info{};
        std::size_t parse_pos = 0;

        if (!detail::parse_entry_record(record, parse_pos, info))
            return df0::stream::step_result::error;

        info.index = m_index;

        std::forward<receiver_type>(receiver)(info);

        m_position += record_len;
        ++m_index;

        return m_index == m_entry_count
            ? df0::stream::step_result::done
            : df0::stream::step_result::progress;
    }

private:
    source_type* m_source;
    std::uint64_t m_central_dir_offset;
    std::uint64_t m_central_dir_size;
    std::uint64_t m_position{0};
    std::uint32_t m_index{0};
    std::uint32_t m_entry_count{0};
    bool m_in_next{false};
};

} // namespace df0::zip::native::inlined

#endif // DF0_ZIP_NATIVE_INLINED_DIRECTORY_CURSOR_HPP
