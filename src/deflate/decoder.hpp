/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_DEFLATE_DECODER_HPP
#define DF0_DEFLATE_DECODER_HPP

#include "zlib_ng/outlined/decoder.hpp"

namespace df0::deflate
{

/**
 * @brief Public entry point for the DF-0 DEFLATE decoder.
 *
 * Selects the outlined zlib-ng backend. Consumers of this alias never
 * see zlib-ng types; the underlying outlined bridge quarantines the
 * zlib-ng dependency inside a private translation unit.
 */
using decoder = zlib_ng::outlined::decoder;

} // namespace df0::deflate

#endif // DF0_DEFLATE_DECODER_HPP
