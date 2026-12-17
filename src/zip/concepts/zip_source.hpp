/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ZIP_CONCEPTS_ZIP_SOURCE_HPP
#define DF0_ZIP_CONCEPTS_ZIP_SOURCE_HPP

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

namespace df0::zip::concepts
{

/**
 * @brief Non-owning byte source for ZIP central-directory and entry parsing.
 *
 * A zip_source supports random-access reads of contiguous byte spans. The
 * caller supplies a destination length (not a destination buffer); the
 * source returns a span over its own storage which remains valid until the
 * next call to the same source.
 *
 * @note Implementations may reorganize, cache, or invalidate their backing
 *       storage between calls. Never hold a previously returned span across
 *       another call into the same source.
 *
 * @note For an in-bounds offset and a non-zero @p max_len, `read()` must
 *       return a span of exactly `min(max_len, size() - offset)` bytes.
 *       Callers such as `df0::zip::native::inlined::archive` rely on this
 *       full-range contract for central-directory and entry reads.
 */
template<typename T>
concept zip_source =
    requires(T& source, std::uint64_t offset, std::size_t max_len)
    {
        { source.size() } -> std::convertible_to<std::uint64_t>;
        { source.read(offset, max_len) } -> std::same_as<std::span<const std::byte>>;
    };

} // namespace df0::zip::concepts

#endif // DF0_ZIP_CONCEPTS_ZIP_SOURCE_HPP
