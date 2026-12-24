/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_STREAM_CONCEPTS_SEEKABLE_STREAM_SOURCE_HPP
#define DF0_STREAM_CONCEPTS_SEEKABLE_STREAM_SOURCE_HPP

#include "../read_result.hpp"

#include <concepts>
#include <cstdint>
#include <span>

namespace df0::stream::concepts
{

/**
 * @brief Concept for a seekable stream byte source.
 *
 * Models `[API-STREAM-SOURCE-TAXONOMY]` category 2: a random-access
 * source that requires a caller-provided destination buffer, supports
 * explicit `seek()`, and may return short reads. End of stream and
 * failures are reported through `read_result`.
 *
 * @tparam source_type Candidate source type.
 */
template<typename source_type>
concept seekable_stream_source =
    requires(source_type& source, std::uint64_t offset, std::span<std::byte> dest)
    {
        { source.seek(offset) } -> std::convertible_to<bool>;
        { source.read_some(dest) } -> std::same_as<::df0::stream::read_result>;
    };

} // namespace df0::stream::concepts

#endif // DF0_STREAM_CONCEPTS_SEEKABLE_STREAM_SOURCE_HPP
