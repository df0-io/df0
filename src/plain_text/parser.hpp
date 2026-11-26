/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_PLAIN_TEXT_PARSER_HPP
#define DF0_PLAIN_TEXT_PARSER_HPP

#include "plain_text/native/inlined/parser.hpp"

namespace df0::plain_text
{

template<typename auditor_type = audit::null_auditor>
using parser = native::inlined::parser<auditor_type>;

} // namespace df0::plain_text

#endif // DF0_PLAIN_TEXT_PARSER_HPP
