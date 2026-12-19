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
 * The archive is a stateless, allocation-free layout validator. Use
 * `entries()` to obtain a `directory_cursor` for pull-driven entry
 * enumeration.
 */
template<concepts::zip_source source_type>
using archive = native::inlined::archive<source_type>;

} // namespace df0::zip

#endif // DF0_ZIP_ARCHIVE_HPP
