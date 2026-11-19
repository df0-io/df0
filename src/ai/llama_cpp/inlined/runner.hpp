/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_AI_LLAMA_CPP_INLINED_RUNNER_HPP
#define DF0_AI_LLAMA_CPP_INLINED_RUNNER_HPP

#include "ai_llama_export.h"
#include "../../../ai_runner.h"
#include "../../../model_inference_config.h"
#include "../outlined/backend.hpp"
#include "../../../audit/auditor_ref.hpp"
#include "../../../audit/scope.hpp"
#include "../../../audit/with_auditor.hpp"
#include "../../../named.h"

#include <concepts>
#include <string>
#include <vector>

namespace df0::ai::llama_cpp::inlined
{

/**
 * @brief Llama.cpp inference runner.
 *
 * Loads a GGUF model, runs synchronous text generation, and produces
 * mean-pooled, L2-normalized embeddings.
 */
template<typename auditor_type = df0::audit::null_auditor>
class DF0_AI_LLAMA_EXPORT runner
    : public df0::ai::ai_runner,
      private df0::audit::with_auditor<auditor_type>
{
public:
    template<df0::audit::stateless_auditor stateless_auditor_type = auditor_type>
    runner(const model_inference_config& config)
        : runner(config, df0::audit::auditor_ref<stateless_auditor_type>{})
    {}

    explicit runner(
        const model_inference_config& config,
        df0::audit::auditor_ref<auditor_type> auditor);

    std::string process(const std::string& input) override;
    std::vector<double> embed(const std::string& input) override;
    void unload() override;

private:
    using df0::audit::with_auditor<auditor_type>::auditor;

    model_inference_config m_config;
    df0::ai::llama_cpp::outlined::backend m_backend;
};

// Deduction guide for CTAD.
runner(const model_inference_config&)
    -> runner<df0::audit::null_auditor>;

template<typename auditor_type>
runner<auditor_type>::runner(
    const model_inference_config& config,
    df0::audit::auditor_ref<auditor_type> auditor)
    : df0::audit::with_auditor<auditor_type>(auditor),
      m_config(config),
      m_backend(config)
{
    df0::audit::scope audit_scope{
        this->auditor(),
        [&] {
            return
                "model_path"_v = std::string{config.model_path.string()},
                "verbose"_v = config.verbose;
        }
    };
}

template<typename auditor_type>
std::string runner<auditor_type>::process(const std::string& input)
{
    df0::audit::scope audit_scope{
        this->auditor(),
        [&] { return "input"_v = input; }
    };

    return m_backend.process(input);
}

template<typename auditor_type>
std::vector<double> runner<auditor_type>::embed(const std::string& input)
{
    df0::audit::scope audit_scope{
        this->auditor(),
        [&] { return "input"_v = input; }
    };

    return m_backend.embed(input);
}

template<typename auditor_type>
void runner<auditor_type>::unload()
{
    df0::audit::scope audit_scope{this->auditor(), df0::audit::no_context};
    m_backend.unload();
}

extern template class DF0_AI_LLAMA_EXPORT
    df0::ai::llama_cpp::inlined::runner<df0::audit::null_auditor>;

} // namespace df0::ai::llama_cpp::inlined

#endif // DF0_AI_LLAMA_CPP_INLINED_RUNNER_HPP
