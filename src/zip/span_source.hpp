/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ZIP_SPAN_SOURCE_HPP
#define DF0_ZIP_SPAN_SOURCE_HPP

#include "concepts/zip_source.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

namespace df0::zip
{

/**
 * @brief Non-owning `zip_source` backing a `df0::zip::archive` on a
 *        contiguous in-memory byte span.
 *
 * @note The span must outlive the source. The archive does not own it.
 */
class span_source
{
public:
    /**
     * @brief Constructs the source over a caller-owned byte span.
     */
    explicit span_source(std::span<const std::byte> data) noexcept
        : m_data{data}
    {}

    /**
     * @brief Total number of bytes available.
     */
    std::uint64_t size() const noexcept
    {
        return static_cast<std::uint64_t>(m_data.size());
    }

    /**
     * @brief Reads a contiguous chunk starting at @p offset.
     *
     * @param offset  Byte offset into the span.
     * @param max_len Maximum number of bytes to expose.
     * @return A subspan over the span storage (clamped to the tail).
     *         Returns an empty span if @p offset is past the end.
     */
    std::span<const std::byte> read(
        std::uint64_t offset,
        std::size_t max_len) const noexcept
    {
        if (offset >= m_data.size())
            return {};

        const std::size_t available =
            m_data.size() - static_cast<std::size_t>(offset);
        const std::size_t take = std::min(max_len, available);

        return m_data.subspan(static_cast<std::size_t>(offset), take);
    }

private:
    std::span<const std::byte> m_data;
};

static_assert(concepts::zip_source<span_source>);

} // namespace df0::zip

#endif // DF0_ZIP_SPAN_SOURCE_HPP
