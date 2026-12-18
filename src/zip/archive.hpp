/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ZIP_ARCHIVE_HPP
#define DF0_ZIP_ARCHIVE_HPP

#include "native/inlined/archive.hpp"

namespace df0::zip
{

/**
 * @brief Public entry point for the DF-0 ZIP archive primitive.
 *
 * The archive is a stateless, allocation-free enumeration primitive built
 * on top of a caller-supplied `df0::zip::concepts::zip_source`. It exposes
 * only central-directory enumeration:
 *
 *     void open();
 *     std::uint64_t entry_count() const;
 *     template<typename Sink> void for_each_entry(Sink&& sink);
 *
 * Entry extraction is performed by dedicated stateful byte-source readers
 * under `df0::zip::store::entry_reader` and
 * `df0::zip::deflate::entry_reader`, each of which models one of the
 * byte-source categories from `[API-STREAM-SOURCE-TAXONOMY]`.
 */
template<concepts::zip_source Source>
using archive = native::inlined::archive<Source>;

} // namespace df0::zip

#endif // DF0_ZIP_ARCHIVE_HPP
