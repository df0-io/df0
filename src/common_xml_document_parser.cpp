/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "common_xml_document_parser.h"

namespace df0
{

template class DF0_ODF_OOXML_EXPORT common_xml_document_parser<strict, audit::null_auditor>;
template class DF0_ODF_OOXML_EXPORT common_xml_document_parser<relaxed, audit::null_auditor>;

} // namespace df0
