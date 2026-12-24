/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENROUTER_EXTRACT_KEYWORDS_HPP
#define DF0_OPENROUTER_EXTRACT_KEYWORDS_HPP

#include "../audit/auditor_ref.hpp"
#include "native/inlined/extract_keywords.hpp"

namespace df0::openrouter {

template <typename auditor_type = audit::null_auditor>
using extract_keywords = native::inlined::extract_keywords<auditor_type>;

} // namespace df0::openrouter

#endif // DF0_OPENROUTER_EXTRACT_KEYWORDS_HPP
