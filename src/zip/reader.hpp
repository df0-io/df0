/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ZIP_READER_HPP
#define DF0_ZIP_READER_HPP

#include "minizip_ng/outlined/reader.hpp"

namespace df0::zip
{

/**
 * @brief Public entry point for the DF-0 ZIP reader.
 *
 * Selects the outlined minizip-ng backend. Consumers of this alias never
 * see minizip-ng or zlib-ng types; the underlying outlined bridge
 * quarantines those dependencies in a private .cpp translation unit.
 */
using reader = minizip_ng::outlined::reader;

} // namespace df0::zip

namespace df0
{

// Compatibility alias for the pre-refactor name (zip_reader). Prefer
// df0::zip::reader. Remove this alias once all callers are migrated.
using zip_reader = zip::reader;

} // namespace df0

#endif
