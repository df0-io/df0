/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_STREAM_STEP_RESULT_HPP
#define DF0_STREAM_STEP_RESULT_HPP

namespace df0::stream
{

enum class step_result
{
    need_input,
    progress,
    done,
    error
};

} // namespace df0::stream

#endif // DF0_STREAM_STEP_RESULT_HPP
