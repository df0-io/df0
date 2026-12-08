/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_AI_SENTENCEPIECE_OUTLINED_BACKEND_HPP
#define DF0_AI_SENTENCEPIECE_OUTLINED_BACKEND_HPP

#include "df0/tokenization/export.hpp"
#include "../../../pimpl.h"
#include <filesystem>
#include <string>
#include <vector>

namespace df0::tokenization::sentencepiece::outlined
{

/**
 * @brief Outlined wrapper around the SentencePiece processor.
 *
 * Isolates the 3rd-party SentencePiece dependency so that public headers
 * and inline code do not include `<sentencepiece_processor.h>`.
 *
 * @note The processor is loaded eagerly during construction; failures are
 * reported through the project error mechanism. The internal state is
 * protected by a mutex, so a single instance may be shared across threads.
 */
class DF0_TOKENIZATION_EXPORT backend
    : public with_pimpl<backend>
{
public:
    /**
     * @brief Loads the SentencePiece processor from the given model file.
     *
     * @param model_path Filesystem path to the `spiece.model` file.
     */
    explicit backend(const std::filesystem::path& model_path);

    ~backend();

    backend(const backend&) = delete;
    backend& operator=(const backend&) = delete;
    backend(backend&&) = delete;
    backend& operator=(backend&&) = delete;

    /**
     * @brief Encodes the input into SentencePiece pieces.
     *
     * @param input Raw UTF-8 input string.
     * @return Vector of string pieces.
     */
    std::vector<std::string> tokenize(const std::string& input);

    /**
     * @brief Decodes SentencePiece pieces back into UTF-8.
     *
     * @param output_tokens Vector of string pieces.
     * @return Raw UTF-8 string.
     */
    std::string detokenize(const std::vector<std::string>& output_tokens);

private:
    using with_pimpl<backend>::impl;
    friend pimpl_impl<backend>;
};

} // namespace df0::tokenization::sentencepiece::outlined

#endif // DF0_AI_SENTENCEPIECE_OUTLINED_BACKEND_HPP
