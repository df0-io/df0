/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_STREAM_CONCEPTS_CONTIGUOUS_SOURCE_HPP
#define DF0_STREAM_CONCEPTS_CONTIGUOUS_SOURCE_HPP

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>

namespace df0::stream::concepts
{

/**
 * @brief Concept for a contiguous random-access byte source.
 *
 * Models `[API-STREAM-SOURCE-TAXONOMY]` category 1: a source that owns or
 * exposes a contiguous byte range. It returns spans over its own storage
 * and must satisfy full-range reads.
 *
 * @note For a valid request, `read()` must return exactly
 *       `min(byte_count, size() - offset)` bytes. A short read is
 *       permitted only at EOF. The returned span is valid only until the
 *       next call into the same source.
 *
 * @tparam source_type Candidate source type.
 */
template<typename source_type>
concept contiguous_source =
    requires(source_type& source, std::uint64_t offset, std::size_t byte_count)
    {
        { source.size() } -> std::convertible_to<std::uint64_t>;
        { source.read(offset, byte_count) } -> std::same_as<std::span<const std::byte>>;
    };

} // namespace df0::stream::concepts

#endif // DF0_STREAM_CONCEPTS_CONTIGUOUS_SOURCE_HPP
