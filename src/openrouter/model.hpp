/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENROUTER_MODEL_HPP
#define DF0_OPENROUTER_MODEL_HPP

namespace df0::openrouter {
inline constexpr const char *default_model = "openrouter/auto";

enum class image_detail { low, high, automatic };

} // namespace df0::openrouter

#endif // DF0_OPENROUTER_MODEL_HPP
