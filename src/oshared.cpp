/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "oshared.h"

namespace df0
{

template void parse_oshared_summary_info<audit::null_auditor>(
    ole_storage&,
    attributes::metadata&,
    const std::function<void(std::exception_ptr)>&,
    audit::auditor_ref<audit::null_auditor>);

template void parse_oshared_document_summary_info<audit::null_auditor>(
    ole_storage&,
    int&,
    audit::auditor_ref<audit::null_auditor>);

template std::string get_codepage_from_document_summary_info<audit::null_auditor>(
    ole_storage&,
    audit::auditor_ref<audit::null_auditor>);

} // namespace df0
