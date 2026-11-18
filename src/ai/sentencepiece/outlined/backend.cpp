/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "ai/sentencepiece/outlined/backend.hpp"

#include "error_tags.h"
#include "make_error.h"
#include "pimpl.h"
#include "throw_if.h"
#include <mutex>
#include <sentencepiece_processor.h>

namespace df0::ai::sentencepiece::outlined
{

template<>
struct pimpl_impl<backend>
    : pimpl_impl_base
{
    explicit pimpl_impl(const std::filesystem::path& model_path)
    {
        throw_if(
            !m_processor.Load(model_path.string()).ok(),
            "Failed to load sentencepiece model",
            model_path,
            errors::program_corrupted{});
    }

    std::vector<std::string> tokenize(const std::string& input)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::vector<std::string> tokens;
        throw_if(
            !m_processor.Encode(input, &tokens).ok(),
            "Sentencepiece encode failed",
            errors::uninterpretable_data{});
        return tokens;
    }

    std::string detokenize(const std::vector<std::string>& tokens)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::string output;
        throw_if(
            !m_processor.Decode(tokens, &output).ok(),
            "Sentencepiece decode failed",
            errors::uninterpretable_data{});
        return output;
    }

    sentencepiece::SentencePieceProcessor m_processor;
    std::mutex m_mutex;
};

backend::backend(const std::filesystem::path& model_path)
    : with_pimpl<backend>{model_path}
{}

backend::~backend() = default;

std::vector<std::string> backend::tokenize(const std::string& input)
{
    return impl().tokenize(input);
}

std::string backend::detokenize(const std::vector<std::string>& output_tokens)
{
    return impl().detokenize(output_tokens);
}

} // namespace df0::ai::sentencepiece::outlined
