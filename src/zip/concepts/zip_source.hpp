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
 * @brief Random-access contiguous-region byte source for ZIP parsing.
 *
 * A zip_source models a contiguous random-access range, not a general
 * buffered stream. The caller supplies a required byte count (not a
 * destination buffer); the source returns a contiguous span over its own
 * storage (or over caller-owned storage it materializes the requested
 * range into). The span remains valid until the next call into the same
 * source.
 *
 * @note This concept is intentionally narrower than a general streaming
 *       byte source. It is designed for zero-copy sources that can hand
 *       back a contiguous slice of their backing storage for an arbitrary
 *       requested range — such as an in-memory `std::span` and a
 *       memory-mapped file. Sources that can only satisfy short reads
 *       from a small fixed internal buffer (e.g. a polling buffered
 *       stream) must not model this concept; they require a separate
 *       buffered/short-read source concept for incremental parsing.
 *
 * @note Implementations may reorganize, cache, or invalidate their backing
 *       storage between calls. Never hold a previously returned span across
 *       another call into the same source.
 *
 * @note For an in-bounds offset and a non-zero @p byte_count, `read()`
 *       must return a span of exactly `min(byte_count, size() - offset)`
 *       bytes. Callers such as `df0::zip::native::inlined::archive` rely
 *       on this full-range contract for central-directory and entry reads.
 */
template<typename source_type>
concept zip_source =
    requires(source_type& source, std::uint64_t offset, std::size_t byte_count)
    {
        { source.size() } -> std::convertible_to<std::uint64_t>;
        { source.read(offset, byte_count) } -> std::same_as<std::span<const std::byte>>;
    };

} // namespace df0::zip::concepts

#endif // DF0_ZIP_CONCEPTS_ZIP_SOURCE_HPP
