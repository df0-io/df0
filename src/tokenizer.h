/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_AI_TOKENIZER_H
#define DF0_AI_TOKENIZER_H

#include "ai_ct2_export.h"
#include "audit/auditor_ref.hpp"
#include "audit/with_auditor.hpp"
#include "error_tags.h"
#include "throw_if.h"
#include "audit/entry.hpp"
#include "audit/scope.hpp"
#include <concepts>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace df0::ai::ct2
{

namespace detail
{

class sentencepiece_backend;

using sentencepiece_backend_ptr =
    std::unique_ptr<sentencepiece_backend, void(*)(sentencepiece_backend*)>;

sentencepiece_backend_ptr make_sentencepiece_backend(
    const std::filesystem::path& model_path);

std::vector<std::string> sentencepiece_tokenize(
    const sentencepiece_backend_ptr& backend,
    const std::string& input);

std::string sentencepiece_detokenize(
    const sentencepiece_backend_ptr& backend,
    const std::vector<std::string>& output_tokens);

void load_sentencepiece_vocabulary(
    const std::filesystem::path& vocab_path,
    std::unordered_map<std::string, int>& token_to_id);

struct tokenizer_config
{
    explicit tokenizer_config(const std::filesystem::path& model_data_path);

    std::string tokenizer_class;
    std::filesystem::path tokenizer_model_path;
    std::filesystem::path vocab_path;
    std::optional<std::string> eos_token;
    std::optional<std::string> cls_token;
    std::optional<std::string> sep_token;
};

} // namespace detail

template<typename auditor_type = audit::null_auditor>
class DF0_AI_CT2_EXPORT tokenizer
    : private audit::with_auditor<auditor_type>
{
public:
    /**
     * @brief Constructs the component with the default stateless auditing policy.
     *
     * This overload is available only when the configured auditor is stateless
     * and therefore default-constructible.
     *
     * @tparam stateless_auditor_type Injected auditor type selected by this overload.
     */
    template<audit::stateless_auditor stateless_auditor_type = auditor_type>
    tokenizer(const std::filesystem::path& model_data_path)
        : tokenizer(model_data_path, audit::auditor_ref<stateless_auditor_type>{})
    {}

    explicit tokenizer(
        const std::filesystem::path& model_data_path,
        audit::auditor_ref<auditor_type> auditor);

    std::vector<std::string> tokenize(const std::string& input);

    std::vector<int> encode(const std::string& input);

    std::string detokenize(const std::vector<std::string>& output_tokens);

private:
    using audit::with_auditor<auditor_type>::auditor;

    detail::sentencepiece_backend_ptr m_backend;
    detail::tokenizer_config m_tokenizer_config;
    std::unordered_map<std::string, int> m_token_to_id;
};

// Deduction guide for CTAD
tokenizer(const std::filesystem::path&) -> tokenizer<audit::null_auditor>;

template<typename auditor_type>
tokenizer<auditor_type>::tokenizer(
    const std::filesystem::path& model_data_path,
    audit::auditor_ref<auditor_type> auditor)
    : audit::with_auditor<auditor_type>(auditor),
      m_tokenizer_config(model_data_path)
{
    throw_if(m_tokenizer_config.tokenizer_class != "T5Tokenizer" &&
                 m_tokenizer_config.tokenizer_class != "XLMRobertaTokenizer",
             "Unsupported tokenizer class", m_tokenizer_config.tokenizer_class, errors::program_corrupted{});

    m_backend = detail::make_sentencepiece_backend(m_tokenizer_config.tokenizer_model_path);
    detail::load_sentencepiece_vocabulary(m_tokenizer_config.vocab_path, m_token_to_id);
}

template<typename auditor_type>
std::vector<std::string> tokenizer<auditor_type>::tokenize(const std::string& input)
{
    audit::scope audit_scope{this->auditor(), [&]{ return "input"_v = input; }};
    std::vector<std::string> input_tokens = detail::sentencepiece_tokenize(m_backend, input);
    if (m_tokenizer_config.tokenizer_class == "T5Tokenizer")
    {
        throw_if(!m_tokenizer_config.eos_token, errors::program_corrupted{});
        input_tokens.push_back(*m_tokenizer_config.eos_token);
    }
    else if (m_tokenizer_config.tokenizer_class == "XLMRobertaTokenizer")
    {
        throw_if(!m_tokenizer_config.cls_token, errors::program_corrupted{});
        input_tokens.insert(input_tokens.begin(), *m_tokenizer_config.cls_token);
        throw_if(!m_tokenizer_config.sep_token, errors::program_corrupted{});
        input_tokens.push_back(*m_tokenizer_config.sep_token);
    }
    audit::entry(this->auditor(), [&]{ return "input_tokens"_v = input_tokens; });
    return input_tokens;
}

template<typename auditor_type>
std::vector<int> tokenizer<auditor_type>::encode(const std::string& input)
{
    audit::scope audit_scope{this->auditor(), [&]{ return "input"_v = input; }};

    // 1. Get string tokens (this already includes special tokens from the tokenize method)
    const std::vector<std::string> tokens = this->tokenize(input);

    // 2. Convert string tokens to integer IDs using the loaded vocabulary map
    std::vector<int> input_ids;
    input_ids.reserve(tokens.size());
    for (const auto& token_str : tokens)
    {
        auto it = m_token_to_id.find(token_str);
        throw_if(it == m_token_to_id.end(), "Token not found in vocabulary", token_str, errors::uninterpretable_data{});
        input_ids.push_back(it->second);
    }

    audit::entry(this->auditor(), [&]{ return "input_ids"_v = input_ids; });
    return input_ids;
}

template<typename auditor_type>
std::string tokenizer<auditor_type>::detokenize(const std::vector<std::string>& output_tokens)
{
    audit::scope audit_scope{this->auditor(), [&]{ return "output_tokens"_v = output_tokens; }};
    std::string output = detail::sentencepiece_detokenize(m_backend, output_tokens);
    return output;
}

extern template class DF0_AI_CT2_EXPORT df0::ai::ct2::tokenizer<df0::audit::null_auditor>;

} // namespace df0::ai::ct2

#endif // DF0_AI_TOKENIZER_H
