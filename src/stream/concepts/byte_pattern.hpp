/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_STREAM_CONCEPTS_BYTE_PATTERN_HPP
#define DF0_STREAM_CONCEPTS_BYTE_PATTERN_HPP

#include "../as_bytes.hpp"

#include <concepts>
#include <cstddef>
#include <span>

namespace df0::stream::concepts
{

/**
 * @brief Concept for a type usable as a byte search pattern.
 *
 * A type models `byte_pattern` when `df0::stream::as_bytes(p)`
 * produces a `std::span<const std::byte>`. Built-in supported
 * pattern types are:
 *
 *  - `std::string_view` for text literals.
 *  - `std::span<const std::byte>` for binary patterns.
 *
 * Components that accept caller-supplied patterns must constrain
 * their pattern template parameter with this concept so that
 * unsupported pattern types fail at compile time.
 *
 * @tparam pattern_type Candidate pattern type.
 */
template<typename pattern_type>
concept byte_pattern =
    requires(const pattern_type& p)
    {
        { ::df0::stream::as_bytes(p) }
            -> std::same_as<std::span<const std::byte>>;
    };

} // namespace df0::stream::concepts

#endif // DF0_STREAM_CONCEPTS_BYTE_PATTERN_HPP
