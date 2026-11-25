/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_RTF_PARSER_HPP
#define DF0_RTF_PARSER_HPP

#include "../rtf_parser.h"

namespace df0::rtf
{

template<typename auditor_type = df0::audit::null_auditor>
using parser = ::df0::rtf_parser<auditor_type>;

} // namespace df0::rtf

#endif // DF0_RTF_PARSER_HPP
