/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "local_ai_embed.h"

template class DF0_LOCAL_AI_EXPORT df0::ai::local::passage::embedder<df0::audit::null_auditor>;
template class DF0_LOCAL_AI_EXPORT df0::ai::local::query::embedder<df0::audit::null_auditor>;
