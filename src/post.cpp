/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "post.h"
#include "audit/json_stream_auditor.hpp"

namespace df0
{
namespace http
{

template class DF0_HTTP_EXPORT df0::http::post<df0::audit::null_auditor>;
template class DF0_HTTP_EXPORT df0::http::post<df0::audit::json_stream_auditor>;

} // namespace http
} // namespace df0
