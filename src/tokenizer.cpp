/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "tokenizer.h"

#include <boost/json.hpp>
#include <sentencepiece_processor.h>

#include "make_error.h"
#include <exception>
#include <fstream>
#include <memory>

namespace df0::ai::ct2::detail
{

class sentencepiece_backend
{
public:
    explicit sentencepiece_backend(const std::filesystem::path& model_path)
    {
        throw_if(!m_processor.Load(model_path.string()).ok(),
                 errors::program_corrupted{});
    }

    std::vector<std::string> tokenize(const std::string& input)
    {
        std::vector<std::string> input_tokens;
        throw_if(!m_processor.Encode(input, &input_tokens).ok(),
                 errors::uninterpretable_data{});
        return input_tokens;
    }

    std::string detokenize(const std::vector<std::string>& output_tokens)
    {
        std::string output;
        throw_if(!m_processor.Decode(output_tokens, &output).ok(),
                 errors::uninterpretable_data{});
        return output;
    }

private:
    sentencepiece::SentencePieceProcessor m_processor;
};

void destroy_sentencepiece_backend(sentencepiece_backend* backend) noexcept
{
    delete backend;
}

sentencepiece_backend_ptr make_sentencepiece_backend(
    const std::filesystem::path& model_path)
{
    return sentencepiece_backend_ptr{
        new sentencepiece_backend(model_path),
        &destroy_sentencepiece_backend
    };
}

std::vector<std::string> sentencepiece_tokenize(
    const sentencepiece_backend_ptr& backend,
    const std::string& input)
{
    return backend->tokenize(input);
}

std::string sentencepiece_detokenize(
    const sentencepiece_backend_ptr& backend,
    const std::vector<std::string>& output_tokens)
{
    return backend->detokenize(output_tokens);
}

void load_sentencepiece_vocabulary(
    const std::filesystem::path& vocab_path,
    std::unordered_map<std::string, int>& token_to_id)
{
    std::ifstream vocab_file(vocab_path);
    throw_if(!vocab_file.is_open(), "Failed to open vocabulary file", vocab_path);

    if (vocab_path.extension() == ".json")
    {
        // Parse JSON vocabulary from "fast" tokenizers
        // This is a flat array where the index is the token ID.
        const auto vocab_array = boost::json::parse(vocab_file).as_array();
        int id = 0;
        for (const auto& token_val : vocab_array)
        {
            token_to_id[token_val.as_string().c_str()] = id++;
        }
    }
    else // Assuming .txt from "slow" tokenizers
    {
        // Parse line-by-line vocabulary where the line number is the token ID.
        std::string line;
        int id = 0;
        while (std::getline(vocab_file, line))
        {
            token_to_id[line] = id++;
        }
    }
}

tokenizer_config::tokenizer_config(const std::filesystem::path& model_data_path)
{
    try
    {
        std::ifstream ifs(model_data_path.string() + "/tokenizer_config.json");
        const auto tokenizer_config = boost::json::parse(ifs).as_object();
        tokenizer_class = tokenizer_config.at("tokenizer_class").as_string().c_str();
        if (std::filesystem::exists(model_data_path / "spiece.model"))
            tokenizer_model_path = model_data_path / "spiece.model";
        if (std::filesystem::exists(model_data_path / "vocabulary.json"))
            vocab_path = model_data_path / "vocabulary.json";
        else if (std::filesystem::exists(model_data_path / "shared_vocabulary.txt"))
            vocab_path = model_data_path / "shared_vocabulary.txt";
        else
            throw make_error("Could not find vocabulary.json or shared_vocabulary.txt", model_data_path, errors::program_corrupted{});
        if (tokenizer_config.contains("eos_token"))
            eos_token = tokenizer_config.at("eos_token").as_string().c_str();
        if (tokenizer_config.contains("cls_token"))
            cls_token = tokenizer_config.at("cls_token").as_string().c_str();
        if (tokenizer_config.contains("sep_token"))
            sep_token = tokenizer_config.at("sep_token").as_string().c_str();
    }
    catch (const std::exception& e)
    {
        std::throw_with_nested(make_error(model_data_path));
    }
}

} // namespace df0::ai::ct2::detail

namespace df0
{

namespace df0::ai::ct2
{

template class DF0_AI_CT2_EXPORT df0::ai::ct2::tokenizer<df0::audit::null_auditor>;

} // namespace df0::ai::ct2
