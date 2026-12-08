/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_DOC_PARSER_PUBLIC_H
#define DF0_DOC_PARSER_PUBLIC_H

#include "../audit/auditor_ref.hpp"
#include "native/inlined/parser.hpp"

namespace df0::doc
{

/**
 * @brief Public entry point for the DF-0 document (DOC) parser.
 *
 * Selects the SDK-native, header-defined parser implementation.
 * The underlying third-party wv2 backend is used through the outlined
 * bridge `df0::doc::wv2::outlined::reader` and is not visible at this
 * boundary.
 *
 * @tparam auditor_type Injected auditor type used for diagnostics.
 */
template<typename auditor_type = audit::null_auditor>
using parser = native::inlined::parser<auditor_type>;

} // namespace df0::doc

#endif // DF0_DOC_PARSER_PUBLIC_H
