/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ODF_OOXML_PARSER_HPP
#define DF0_ODF_OOXML_PARSER_HPP

#include "odf_ooxml/native/inlined/parser.hpp"

namespace df0::odf_ooxml
{

template<safety_policy safety_level = default_safety_level,
         typename auditor_type = audit::null_auditor>
using parser = native::inlined::parser<safety_level, auditor_type>;

} // namespace df0::odf_ooxml

#endif // DF0_ODF_OOXML_PARSER_HPP
