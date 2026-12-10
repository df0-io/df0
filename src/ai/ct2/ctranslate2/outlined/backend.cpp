/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "backend.hpp"

#include <cmath>
#include <ctranslate2/encoder.h>
#include <ctranslate2/ops/mean.h>
#include <ctranslate2/translator.h>
#include <exception>
#include <memory>
#include <mutex>
#include <string>
#include <variant>
#include <vector>

#include "../../../../error_tags.h"
#include "../../../../make_error.h"
#include "../../../../throw_if.h"

namespace df0
{

namespace
{

using model_variant = std::variant<
    std::monostate,
    std::shared_ptr<::ctranslate2::Translator>,
    std::shared_ptr<::ctranslate2::Encoder>>;

model_variant load_model(const std::filesystem::path& model_data_path)
{
    try
    {
        return std::make_shared<::ctranslate2::Translator>(
            ::ctranslate2::models::ModelLoader{model_data_path.string()});
    }
    catch (const std::exception&)
    {
        try
        {
            return std::make_shared<::ctranslate2::Encoder>(
                ::ctranslate2::models::ModelLoader{model_data_path.string()});
        }
        catch (const std::exception&)
        {
            std::throw_with_nested(
                make_error("Failed to load model as either Translator or Encoder",
                           model_data_path,
                           errors::program_corrupted{}));
        }
    }
}

} // anonymous namespace

template<>
struct pimpl_impl<ai::ct2::ctranslate2::outlined::backend>
    : pimpl_impl_base
{
    explicit pimpl_impl(const std::filesystem::path& model_data_path)
        : m_model_path(model_data_path),
          m_model(load_model(model_data_path))
    {}

    std::vector<std::string> process(const std::vector<std::string>& input_tokens)
    {
        auto translator_ptr = acquire_translator();

        ::ctranslate2::TranslationOptions options{};
        options.max_decoding_length = 1024;
        options.sampling_temperature = 0.0;
        options.beam_size = 1;
        options.disable_unk = true;

        const std::vector<std::vector<std::string>> token_batch{input_tokens};
        auto results = translator_ptr->translate_batch_async(token_batch, options);
        throw_if(results.size() != 1,
                 "Unexpected number of results",
                 results.size(),
                 errors::program_logic{});

        auto result = results.front().get();
        throw_if(result.hypotheses.size() != 1,
                 "Unexpected number of hypotheses",
                 result.hypotheses.size(),
                 errors::program_logic{});

        return result.hypotheses.front();
    }

    std::vector<double> embed(const std::vector<std::string>& input_tokens)
    {
        auto encoder_ptr = acquire_encoder();

        const std::vector<std::vector<std::string>> token_batch{input_tokens};
        ::ctranslate2::EncoderForwardOutput encoder_output =
            encoder_ptr->forward_batch_async(token_batch).get();
        ::ctranslate2::StorageView& last_hidden_state = encoder_output.last_hidden_state;

        const size_t actual_length = token_batch.front().size();
        const size_t hidden_size = last_hidden_state.dim(-1);

        // Restrict the pooled view to the real sequence length so padding
        // contributions never enter the mean.
        ::ctranslate2::StorageView effective_hidden_state(
            {1, static_cast<int64_t>(actual_length), static_cast<int64_t>(hidden_size)},
            last_hidden_state.data<float>(),
            last_hidden_state.device());

        ::ctranslate2::StorageView pooled_result;
        ::ctranslate2::ops::Mean(1)(effective_hidden_state, pooled_result);

        const ::ctranslate2::StorageView pooled_result_float =
            pooled_result.to(::ctranslate2::DataType::FLOAT32);
        const float* pooled_data = pooled_result_float.data<float>();
        std::vector<double> embedding_values(
            pooled_data,
            pooled_data + pooled_result_float.size());

        double l2_norm = 0.0;
        for (double value : embedding_values)
            l2_norm += value * value;
        l2_norm = std::sqrt(l2_norm);

        // E5 style sentence-transformer models expect L2-normalized vectors.
        if (l2_norm > 1e-6)
        {
            for (double& value : embedding_values)
                value /= l2_norm;
        }

        return embedding_values;
    }

    void unload()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_model.emplace<std::monostate>();
    }

private:
    std::shared_ptr<::ctranslate2::Translator> acquire_translator()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (std::holds_alternative<std::monostate>(m_model))
            m_model = load_model(m_model_path);

        throw_if(!std::holds_alternative<std::shared_ptr<::ctranslate2::Translator>>(m_model),
                 "Model is not a Translator, cannot process.",
                 errors::program_logic{});

        return std::get<std::shared_ptr<::ctranslate2::Translator>>(m_model);
    }

    std::shared_ptr<::ctranslate2::Encoder> acquire_encoder()
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (std::holds_alternative<std::monostate>(m_model))
            m_model = load_model(m_model_path);

        throw_if(!std::holds_alternative<std::shared_ptr<::ctranslate2::Encoder>>(m_model),
                 "Model is not an Encoder, cannot embed.",
                 errors::program_logic{});

        return std::get<std::shared_ptr<::ctranslate2::Encoder>>(m_model);
    }

    std::mutex m_mutex;
    std::filesystem::path m_model_path;
    model_variant m_model;
};

} // namespace df0

namespace df0::ai::ct2::ctranslate2::outlined
{

backend::backend(const std::filesystem::path& model_data_path)
    : with_pimpl<backend>(model_data_path)
{}

backend::~backend() = default;

std::vector<std::string> backend::process(const std::vector<std::string>& input_tokens)
{
    return impl().process(input_tokens);
}

std::vector<double> backend::embed(const std::vector<std::string>& input_tokens)
{
    return impl().embed(input_tokens);
}

void backend::unload()
{
    impl().unload();
}

} // namespace df0::ai::ct2::ctranslate2::outlined
