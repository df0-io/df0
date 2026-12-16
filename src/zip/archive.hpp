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
 * The archive is a stateless, allocation-free primitive built on top of a
 * caller-supplied `df0::zip::concepts::zip_source`. Callers that require
 * cache, streaming, or lookup semantics must build those on top of this
 * primitive.
 */
template<concepts::zip_source Source>
using archive = native::inlined::archive<Source>;

} // namespace df0::zip

#endif // DF0_ZIP_ARCHIVE_HPP
