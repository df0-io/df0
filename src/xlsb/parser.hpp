/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_XLSB_PARSER_PUBLIC_H
#define DF0_XLSB_PARSER_PUBLIC_H

#include "native/inlined/parser.hpp"

namespace df0::xlsb
{

template<typename auditor_type = audit::null_auditor>
using parser = native::inlined::parser<auditor_type>;

} // namespace df0::xlsb

#endif // DF0_XLSB_PARSER_PUBLIC_H
