/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_AI_CT2_RUNNER_HPP
#define DF0_AI_CT2_RUNNER_HPP

#include "df0/ai/ct2/export.hpp"
#include "../../ai_runner.h"
#include "ctranslate2/outlined/backend.hpp"
#include "../../tokenization/native/inlined/tokenizer.hpp"
#include "../../audit/auditor_ref.hpp"
#include "../../audit/scope.hpp"
#include "../../audit/with_auditor.hpp"
#include "../../named.h"
#include <concepts>
#include <filesystem>
#include <string>
#include <vector>

namespace df0::ai::ct2
{

using df0::tokenization::native::inlined::tokenizer;

/**
 * @brief Runs a CTranslate2 model loaded from a model data directory.
 *
 * The runner owns the tokenizer and delegates the third-party dependent model
 * execution to the outlined backend. It is header-defined on purpose: the
 * heavy dependency stays behind the backend boundary, while the auditor policy
 * remains freely instantiable by the host.
 *
 * @note The runner keeps the loaded model resident; duplicating it duplicates
 * the model memory footprint.
 */
template<typename auditor_type = audit::null_auditor>
class DF0_AI_CT2_EXPORT runner
    : public ai_runner,
      private audit::with_auditor<auditor_type>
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
    runner(const std::filesystem::path& model_data_path)
        : runner(model_data_path, audit::auditor_ref<stateless_auditor_type>{})
    {}

    explicit runner(
        const std::filesystem::path& model_data_path,
        audit::auditor_ref<auditor_type> auditor);

    /**
     * @brief Processes @p input with the model.
     * @param input Text to process.
     * @return The generated output text.
     */
    std::string process(const std::string& input) override;

    /**
     * @brief Creates an embedding vector for @p input.
     * @param input Text to embed.
     * @return The L2-normalized embedding vector.
     */
    std::vector<double> embed(const std::string& input) override;

    /**
     * @brief Unloads the model and releases its resources.
     * @note Must be thread-safe and safe to call concurrently with
     * process() and embed().
     */
    void unload() override;

private:
    using audit::with_auditor<auditor_type>::auditor;

    ctranslate2::outlined::backend m_backend;
    tokenizer<auditor_type> m_tokenizer;
};

// Deduction guide for CTAD
runner(const std::filesystem::path&) -> runner<audit::null_auditor>;

template<typename auditor_type>
runner<auditor_type>::runner(
    const std::filesystem::path& model_data_path,
    audit::auditor_ref<auditor_type> auditor)
    : audit::with_auditor<auditor_type>(auditor),
      m_backend(model_data_path),
      m_tokenizer(model_data_path, auditor)
{}

template<typename auditor_type>
std::string runner<auditor_type>::process(const std::string& input)
{
    audit::scope audit_scope{auditor(), [&]{ return "input"_v = input; }};
    const std::vector<std::string> input_tokens = m_tokenizer.tokenize(input);
    const std::vector<std::string> output_tokens = m_backend.process(input_tokens);
    return m_tokenizer.detokenize(output_tokens);
}

template<typename auditor_type>
std::vector<double> runner<auditor_type>::embed(const std::string& input)
{
    audit::scope audit_scope{auditor(), [&]{ return "input"_v = input; }};
    const std::vector<std::string> input_tokens = m_tokenizer.tokenize(input);
    return m_backend.embed(input_tokens);
}

template<typename auditor_type>
void runner<auditor_type>::unload()
{
    audit::scope audit_scope{auditor(), audit::no_context};
    m_backend.unload();
}

extern template class DF0_AI_CT2_EXPORT runner<df0::audit::null_auditor>;

} // namespace df0::ai::ct2

#endif // DF0_AI_CT2_RUNNER_HPP
