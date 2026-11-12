/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "text_to_speech.h"

namespace df0
{
namespace openai
{

template class DF0_OPENAI_EXPORT df0::openai::text_to_speech<df0::audit::null_auditor>;

} // namespace openai
} // namespace df0
