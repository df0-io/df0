/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_STREAM_CONCEPTS_UNSEEKABLE_STREAM_SOURCE_HPP
#define DF0_STREAM_CONCEPTS_UNSEEKABLE_STREAM_SOURCE_HPP

#include "../read_result.hpp"

#include <concepts>
#include <span>

namespace df0::stream::concepts
{

/**
 * @brief Concept for an unseekable stream byte source.
 *
 * Models `[API-STREAM-SOURCE-TAXONOMY]` category 3: a sequential source
 * that requires a caller-provided destination buffer. It has no seek and
 * no size query, may return short reads, and reports EOF, transient
 * unavailability, and failure through `read_result`.
 *
 * @tparam source_type Candidate source type.
 */
template<typename source_type>
concept unseekable_stream_source =
    requires(source_type& source, std::span<std::byte> dest)
    {
        { source.read_some(dest) } -> std::same_as<::df0::stream::read_result>;
    };

} // namespace df0::stream::concepts

#endif // DF0_STREAM_CONCEPTS_UNSEEKABLE_STREAM_SOURCE_HPP
