/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_DEFLATE_CONCEPTS_DECODER_HPP
#define DF0_DEFLATE_CONCEPTS_DECODER_HPP

#include "../decode_result.hpp"

#include <concepts>
#include <cstddef>
#include <span>

namespace df0::deflate::concepts
{

/**
 * @brief Concept for a raw-DEFLATE decoder exposing pump-based streaming
 *        over caller-provided spans.
 *
 * @tparam T Candidate decoder type.
 */
template<typename T>
concept decoder =
    requires(
        T& d,
        std::span<const std::byte> in,
        std::span<std::byte> out,
        bool finish)
    {
        { d.pump(in, out, finish) } -> std::same_as<::df0::deflate::decode_result>;
    };

} // namespace df0::deflate::concepts

#endif // DF0_DEFLATE_CONCEPTS_DECODER_HPP
