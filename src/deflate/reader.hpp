/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_DEFLATE_READER_HPP
#define DF0_DEFLATE_READER_HPP

#include "native/inlined/reader.hpp"

namespace df0::deflate
{

/**
 * @brief Public stream-source decompression reader.
 *
 * Wraps a `deflate::concepts::decoder` backend behind the standard
 * unseekable-stream-source interface from `[API-STREAM-SOURCE-TAXONOMY]`:
 *
 *     std::span<const std::byte> read_some(std::span<std::byte> dest);
 *
 * @tparam CompressedSource Stream source over the compressed bytes.
 * @tparam Decoder          A `deflate::concepts::decoder` backend.
 */
template<typename compressed_source_type, concepts::decoder decoder_type>
using reader = native::inlined::reader<compressed_source_type, decoder_type>;

} // namespace df0::deflate

#endif // DF0_DEFLATE_READER_HPP
