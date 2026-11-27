/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENAI_TEXT_TO_SPEECH_MODEL_HPP
#define DF0_OPENAI_TEXT_TO_SPEECH_MODEL_HPP

namespace df0::openai
{

enum class text_to_speech_model
{
	gpt_4o_mini_tts, tts_1, tts_1_hd
};

enum class text_to_speech_voice
{
	alloy, echo, fable, onyx, nova, shimmer
};

} // namespace df0::openai

#endif // DF0_OPENAI_TEXT_TO_SPEECH_MODEL_HPP
