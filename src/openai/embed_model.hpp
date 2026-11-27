/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENAI_EMBED_MODEL_HPP
#define DF0_OPENAI_EMBED_MODEL_HPP

namespace df0::openai
{

enum class embed_model
{
	/// text-embedding-3-small: A new third generation embedding model, is OpenAI recommended default for most use cases.
	text_embedding_3_small,
	/// text-embedding-3-large: A larger and more powerful third generation embedding model, is OpenAI best performing embedding model.
	text_embedding_3_large,
	/// text-embedding-ada-002: Older generation of OpenAI's embedding model.
	text_embedding_ada_002,
};

} // namespace df0::openai

#endif // DF0_OPENAI_EMBED_MODEL_HPP
