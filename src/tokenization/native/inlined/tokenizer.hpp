/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_AI_NATIVE_INLINED_TOKENIZER_HPP
#define DF0_AI_NATIVE_INLINED_TOKENIZER_HPP

#include "df0/tokenization/export.hpp"
#include "../../sentencepiece/outlined/backend.hpp"
#include "../../../audit/auditor_ref.hpp"
#include "../../../audit/with_auditor.hpp"
#include "../../../error_tags.h"
#include "../../../throw_if.h"
#include "../../../make_error.h"
#include "../../../audit/entry.hpp"
#include "../../../audit/scope.hpp"
#include "../../../json/value.hpp"
#include "../../../named.h"
#include <concepts>
#include <exception>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace df0::tokenization::native::inlined
{

namespace detail
{

inline std::string read_file_content(const std::filesystem::path& path)
{
    std::ifstream ifs(path);
    DF0_THROW_IF(
        !ifs.is_open(),
        "Failed to open file",
        path,
        errors::program_corrupted{});
    std::stringstream ss;
    ss << ifs.rdbuf();
    return ss.str();
}

struct tokenizer_config
{
    explicit tokenizer_config(const std::filesystem::path& model_data_path)
    {
        try
        {
            const std::string config_str =
                read_file_content(model_data_path / "tokenizer_config.json");
            const auto cfg = df0::json::parse(config_str).as_object();

            tokenizer_class = std::string{cfg.at("tokenizer_class").as_string()};

            if (std::filesystem::exists(model_data_path / "spiece.model"))
                tokenizer_model_path = model_data_path / "spiece.model";

            if (std::filesystem::exists(model_data_path / "vocabulary.json"))
                vocab_path = model_data_path / "vocabulary.json";
            else if (std::filesystem::exists(model_data_path / "shared_vocabulary.txt"))
                vocab_path = model_data_path / "shared_vocabulary.txt";
            else
                throw DF0_MAKE_ERROR(
                    "Could not find vocabulary.json or shared_vocabulary.txt",
                    model_data_path,
                    errors::program_corrupted{});

            try
            {
                eos_token = std::string{cfg.at("eos_token").as_string()};
            }
            catch (...)
            {}

            try
            {
                cls_token = std::string{cfg.at("cls_token").as_string()};
            }
            catch (...)
            {}

            try
            {
                sep_token = std::string{cfg.at("sep_token").as_string()};
            }
            catch (...)
            {}
        }
        catch (const std::exception&)
        {
            std::throw_with_nested(DF0_MAKE_ERROR(model_data_path));
        }
    }

    std::string tokenizer_class;
    std::filesystem::path tokenizer_model_path;
    std::filesystem::path vocab_path;
    std::optional<std::string> eos_token;
    std::optional<std::string> cls_token;
    std::optional<std::string> sep_token;
};

inline void load_vocabulary(
    const std::filesystem::path& vocab_path,
    std::unordered_map<std::string, int>& token_to_id)
{
    const std::string content = read_file_content(vocab_path);
    if (vocab_path.extension() == ".json")
    {
        // Parse JSON vocabulary from "fast" tokenizers
        // This is a flat array where the index is the token ID.
        const auto vocab_array = df0::json::parse(content).as_array();
        int id = 0;
        for (std::size_t i = 0; i < vocab_array.size(); ++i)
            token_to_id[std::string{vocab_array.at(i).as_string()}] = id++;
    }
    else // Assuming .txt from "slow" tokenizers
    {
        // Parse line-by-line vocabulary where the line number is the token ID.
        std::istringstream stream{content};
        std::string line;
        int id = 0;
        while (std::getline(stream, line))
        {
            token_to_id[line] = id++;
        }
    }
}

} // namespace detail

/**
 * @brief Tokenizer for T5 and XLM-Roberta style models.
 *
 * Loads the model's SentencePiece model, tokenizer config, and vocabulary,
 * then applies any model-specific special tokens (EOS for T5, CLS/SEP for
 * XLM-Roberta). The heavy SentencePiece dependency is hidden behind
 * `df0::tokenization::sentencepiece::outlined::backend`.
 *
 * @tparam auditor_type Injected auditor type for structured telemetry.
 */
template<typename auditor_type = audit::null_auditor>
class DF0_TOKENIZATION_EXPORT tokenizer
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

    detail::tokenizer_config m_tokenizer_config;
    df0::tokenization::sentencepiece::outlined::backend m_backend;
    std::unordered_map<std::string, int> m_token_to_id;
};

// Deduction guide for CTAD
tokenizer(const std::filesystem::path&) -> tokenizer<audit::null_auditor>;

template<typename auditor_type>
tokenizer<auditor_type>::tokenizer(
    const std::filesystem::path& model_data_path,
    audit::auditor_ref<auditor_type> auditor)
    : audit::with_auditor<auditor_type>(auditor),
      m_tokenizer_config(model_data_path),
      m_backend(m_tokenizer_config.tokenizer_model_path)
{
    DF0_THROW_IF(m_tokenizer_config.tokenizer_class != "T5Tokenizer" &&
                 m_tokenizer_config.tokenizer_class != "XLMRobertaTokenizer",
             "Unsupported tokenizer class",
             m_tokenizer_config.tokenizer_class,
             errors::program_corrupted{});

    detail::load_vocabulary(m_tokenizer_config.vocab_path, m_token_to_id);
}

template<typename auditor_type>
std::vector<std::string> tokenizer<auditor_type>::tokenize(const std::string& input)
{
    audit::scope audit_scope{this->auditor(), [&]{ return "input"_v = input; }};
    std::vector<std::string> input_tokens = m_backend.tokenize(input);
    if (m_tokenizer_config.tokenizer_class == "T5Tokenizer")
    {
        DF0_THROW_IF(!m_tokenizer_config.eos_token, errors::program_corrupted{});
        input_tokens.push_back(*m_tokenizer_config.eos_token);
    }
    else if (m_tokenizer_config.tokenizer_class == "XLMRobertaTokenizer")
    {
        DF0_THROW_IF(!m_tokenizer_config.cls_token, errors::program_corrupted{});
        input_tokens.insert(input_tokens.begin(), *m_tokenizer_config.cls_token);
        DF0_THROW_IF(!m_tokenizer_config.sep_token, errors::program_corrupted{});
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
        DF0_THROW_IF(
            it == m_token_to_id.end(),
            "Token not found in vocabulary",
            token_str,
            errors::uninterpretable_data{});
        input_ids.push_back(it->second);
    }

    audit::entry(this->auditor(), [&]{ return "input_ids"_v = input_ids; });
    return input_ids;
}

template<typename auditor_type>
std::string tokenizer<auditor_type>::detokenize(const std::vector<std::string>& output_tokens)
{
    audit::scope audit_scope{this->auditor(), [&]{ return "output_tokens"_v = output_tokens; }};
    return m_backend.detokenize(output_tokens);
}

extern template class DF0_TOKENIZATION_EXPORT df0::tokenization::native::inlined::tokenizer<df0::audit::null_auditor>;

} // namespace df0::tokenization::native::inlined

#endif // DF0_AI_NATIVE_INLINED_TOKENIZER_HPP
