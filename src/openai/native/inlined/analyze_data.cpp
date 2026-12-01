/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "analyze_data.hpp"
#include "audit/json_stream_auditor.hpp"

namespace df0::openai::native::inlined
{

template class DF0_OPENAI_EXPORT analyze_data<df0::audit::null_auditor>;
template class DF0_OPENAI_EXPORT analyze_data<df0::audit::json_stream_auditor>;

} // namespace df0::openai::native::inlined
