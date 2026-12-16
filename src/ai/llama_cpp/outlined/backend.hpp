/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_AI_LLAMA_CPP_OUTLINED_BACKEND_HPP
#define DF0_AI_LLAMA_CPP_OUTLINED_BACKEND_HPP

#include "df0/ai/llama_cpp/export.hpp"
#include "../../../model_inference_config.h"
#include "../../../pimpl.h"

#include <string>
#include <vector>

namespace df0::ai::llama_cpp::outlined
{

/**
 * @brief Narrow outlined llama.cpp backend.
 *
 * All llama.cpp headers and types live only in backend.cpp. This class owns
 * model loading, generation, embedding, and teardown. It does not own audit,
 * safety, or host-customizable template policy.
 */
class DF0_AI_LLAMA_EXPORT backend
    : public with_pimpl<backend>
{
public:
    explicit backend(const df0::ai::model_inference_config& config);
    ~backend();

    backend(const backend&) = delete;
    backend& operator=(const backend&) = delete;

    std::string process(const std::string& input);
    std::vector<double> embed(const std::string& input);
    void unload();

private:
    using with_pimpl<backend>::impl;
};

} // namespace df0::ai::llama_cpp::outlined

#endif // DF0_AI_LLAMA_CPP_OUTLINED_BACKEND_HPP
