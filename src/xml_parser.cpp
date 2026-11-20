/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "xml_parser.h"

namespace df0
{

template class xml_parser<strict, audit::null_auditor>;
template class xml_parser<relaxed, audit::null_auditor>;

} // namespace df0
