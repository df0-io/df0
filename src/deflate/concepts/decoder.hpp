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

#include <cstddef>

namespace df0::deflate
{

/**
 * @brief Result of a single DEFLATE pump iteration.
 */
struct decode_result
{
    std::size_t input_consumed{0};
    std::size_t output_produced{0};
    bool done{false};
    bool error{false};
};

} // namespace df0::deflate

#endif // DF0_DEFLATE_CONCEPTS_DECODER_HPP
