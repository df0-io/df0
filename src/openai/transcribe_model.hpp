/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENAI_TRANSCRIBE_MODEL_HPP
#define DF0_OPENAI_TRANSCRIBE_MODEL_HPP

namespace df0::openai
{

enum class transcribe_model
{
	gpt_4o_transcribe, gpt_4o_mini_transcribe, whisper_1
};

} // namespace df0::openai

#endif // DF0_OPENAI_TRANSCRIBE_MODEL_HPP
