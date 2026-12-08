/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_AI_CT2_CTRANSLATE2_OUTLINED_BACKEND_HPP
#define DF0_AI_CT2_CTRANSLATE2_OUTLINED_BACKEND_HPP

#include "df0/ai/ct2/export.hpp"
#include "../../../../pimpl.h"
#include <filesystem>
#include <string>
#include <vector>

namespace df0::ai::ct2::ctranslate2::outlined
{

/**
 * @brief Outlined CTranslate2 execution backend.
 *
 * CTranslate2 and its transitive dependencies stay quarantined inside
 * backend.cpp, so header-defined components can embed this backend without
 * acquiring the third-party dependency graph.
 *
 * The backend is a narrow, mechanical bridge: it accepts tokenized input and
 * returns tokens or embedding values. Tokenization policy stays with the
 * caller.
 */
class DF0_AI_CT2_EXPORT backend
    : public with_pimpl<backend>
{
public:
    /**
     * @brief Loads the encoded model stored at @p model_data_path.
     * @param model_data_path Directory containing a CTranslate2 model.
     * @note Loading happens eagerly and is fallible.
     */
    explicit backend(const std::filesystem::path& model_data_path);

    ~backend();

    backend(const backend&) = delete;
    backend& operator=(const backend&) = delete;

    /**
     * @brief Runs generation over @p input_tokens.
     * @param input_tokens Tokenized input text.
     * @return The generated output tokens.
     */
    std::vector<std::string> process(const std::vector<std::string>& input_tokens);

    /**
     * @brief Runs embedding over @p input_tokens.
     * @param input_tokens Tokenized input text.
     * @return The L2-normalized embedding vector.
     */
    std::vector<double> embed(const std::vector<std::string>& input_tokens);

    /**
     * @brief Unloads the model while keeping the backend reusable.
     * @note Safe to call concurrently with process() and embed().
     */
    void unload();

private:
    using with_pimpl<backend>::impl;
};

} // namespace df0::ai::ct2::ctranslate2::outlined

#endif // DF0_AI_CT2_CTRANSLATE2_OUTLINED_BACKEND_HPP
