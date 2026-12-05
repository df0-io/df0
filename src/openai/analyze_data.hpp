/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENAI_ANALYZE_DATA_HPP
#define DF0_OPENAI_ANALYZE_DATA_HPP

#include "../audit/core.hpp"
#include "model.hpp"
#include "native/inlined/analyze_data.hpp"

namespace df0::openai
{

template<typename auditor_type = audit::null_auditor>
using analyze_data = native::inlined::analyze_data<auditor_type>;

} // namespace df0::openai

#endif // DF0_OPENAI_ANALYZE_DATA_HPP
