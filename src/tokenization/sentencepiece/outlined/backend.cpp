/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "backend.hpp"

#include "../../../error_tags.h"
#include "../../../make_error.h"
#include "../../../throw_if.h"
#include <mutex>
#include <sentencepiece_processor.h>
#include <string>
#include <vector>

namespace df0
{

template<>
struct pimpl_impl<tokenization::sentencepiece::outlined::backend>
    : pimpl_impl_base
{
    explicit pimpl_impl(const std::filesystem::path& model_path)
    {
        const auto status = processor.Load(model_path.string());
        throw_if(!status.ok(),
                 "Failed to load SentencePiece model",
                 model_path,
                 errors::program_corrupted{});
    }

    std::vector<std::string> tokenize(const std::string& input)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::vector<std::string> pieces;
        const auto status = processor.Encode(input, &pieces);
        throw_if(!status.ok(),
                 "SentencePiece Encode failed",
                 errors::uninterpretable_data{});
        return pieces;
    }

    std::string detokenize(const std::vector<std::string>& output_tokens)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::string output;
        const auto status = processor.Decode(output_tokens, &output);
        throw_if(!status.ok(),
                 "SentencePiece Decode failed",
                 errors::uninterpretable_data{});
        return output;
    }

private:
    std::mutex m_mutex;
    ::sentencepiece::SentencePieceProcessor processor;
};

} // namespace df0

namespace df0::tokenization::sentencepiece::outlined
{

backend::backend(const std::filesystem::path& model_path)
    : with_pimpl<backend>(model_path)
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

} // namespace df0::tokenization::sentencepiece::outlined
