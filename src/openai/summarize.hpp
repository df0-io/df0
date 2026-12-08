/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENAI_SUMMARIZE_HPP
#define DF0_OPENAI_SUMMARIZE_HPP

#include "../audit/auditor_ref.hpp"
#include "native/inlined/summarize.hpp"

namespace df0::openai
{

template<typename auditor_type = audit::null_auditor>
using summarize = native::inlined::summarize<auditor_type>;

} // namespace df0::openai

#endif // DF0_OPENAI_SUMMARIZE_HPP
