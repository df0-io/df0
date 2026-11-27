/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENAI_TRANSCRIBE_HPP
#define DF0_OPENAI_TRANSCRIBE_HPP

#include "transcribe_model.hpp"
#include "native/inlined/transcribe.hpp"

namespace df0::openai
{

template<typename auditor_type = audit::null_auditor>
using transcribe = native::inlined::transcribe<auditor_type>;

} // namespace df0::openai

#endif // DF0_OPENAI_TRANSCRIBE_HPP
