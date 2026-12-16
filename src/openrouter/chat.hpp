/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENROUTER_CHAT_HPP
#define DF0_OPENROUTER_CHAT_HPP

#include "../audit/auditor_ref.hpp"
#include "model.hpp"
#include "native/inlined/chat.hpp"

namespace df0::openrouter {

template <typename auditor_type = audit::null_auditor>
using chat = native::inlined::chat<auditor_type>;

} // namespace df0::openrouter

#endif // DF0_OPENROUTER_CHAT_HPP
