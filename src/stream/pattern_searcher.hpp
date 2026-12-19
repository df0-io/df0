/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_STREAM_PATTERN_SEARCHER_HPP
#define DF0_STREAM_PATTERN_SEARCHER_HPP

#include "native/inlined/pattern_searcher.hpp"

#include <cstddef>

namespace df0::stream
{

/**
 * @brief A single binary search pattern.
 *
 * Alias of `df0::stream::native::inlined::byte_pattern`.
 */
using byte_pattern = native::inlined::byte_pattern;

/**
 * @brief Public alias for the DF-0 compile-time pattern view.
 *
 * See `df0::stream::native::inlined::pattern_view` for the full
 * contract.
 */
template<typename pattern_type>
using pattern_view = native::inlined::pattern_view<pattern_type>;

/**
 * @brief Public alias for the DF-0 streaming multi-pattern searcher.
 *
 * See `df0::stream::native::inlined::pattern_searcher` for the full
 * contract.
 */
template<
    typename source_type,
    typename pattern_type,
    std::size_t max_pattern_size = 128>
using pattern_searcher =
    native::inlined::pattern_searcher<source_type, pattern_type, max_pattern_size>;

} // namespace df0::stream

#endif // DF0_STREAM_PATTERN_SEARCHER_HPP
