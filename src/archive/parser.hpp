/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ARCHIVE_PARSER_HPP
#define DF0_ARCHIVE_PARSER_HPP

#include "../audit/auditor_ref.hpp"
#include "native/inlined/parser.hpp"

namespace df0::archive
{

/**
 * @brief Public entry point for the DF-0 archive container parser.
 *
 * Selects the SDK-native, header-defined parser implementation. The
 * libarchive backend is used through the outlined bridge
 * `df0::archive::libarchive::outlined::reader` and is not visible at this
 * boundary.
 *
 * @tparam auditor_type Injected auditor type used for diagnostics.
 */
template<typename auditor_type = audit::null_auditor>
using parser = native::inlined::parser<auditor_type>;

} // namespace df0::archive

#endif // DF0_ARCHIVE_PARSER_HPP
