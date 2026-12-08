/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_AI_EMBED_H
#define DF0_AI_EMBED_H

#include "df0/ai/export.hpp"
#include "ai_runner.h"
#include "ai_elements.h"
#include "pipeline/element_base.hpp"
#include "not_null.h"
#include "data_source.h"
#include "error_tags.h"
#include "make_error.h"
#include "named.h"
#include "throw_if.h"
#include "audit/auditor_ref.hpp"
#include "audit/entry.hpp"
#include "audit/scope.hpp"
#include "audit/with_auditor.hpp"
#include "serialization_message.h" // IWYU pragma: keep
#include <concepts>
#include <memory>
#include <string>
#include <vector>

namespace df0::ai
{

template<typename auditor_type = audit::null_auditor>
class DF0_AI_EXPORT embed
    : public pipeline::transformer_element<embed<auditor_type>>,
      private audit::with_auditor<auditor_type>
{
public:
    /**
     * @brief Construct a local AI embed chain element with a specific model runner and prefix.
     *
     * @param model_runner The model runner to use for generating embeddings.
     * @param prefix The string to prepend to the input text. Use an empty string for no prefix.
     * @param auditor Optional injected auditor for observability.
     */
    /**
     * @brief Constructs the component with the default stateless auditing policy.
     *
     * This overload is available only when the configured auditor is stateless
     * and therefore default-constructible.
     *
     * @tparam stateless_auditor_type Injected auditor type selected by this overload.
     */
    template<audit::stateless_auditor stateless_auditor_type = auditor_type>
    embed(
        not_null<std::shared_ptr<ai_runner>> model_runner,
        std::string prefix)
        : embed(std::move(model_runner), std::move(prefix),
                audit::auditor_ref<stateless_auditor_type>{})
    {}

    explicit embed(
        not_null<std::shared_ptr<ai_runner>> model_runner,
        std::string prefix,
        audit::auditor_ref<auditor_type> auditor);

    continuation operator()(message_ptr msg, const message_callbacks& emit_message);

private:
    using audit::with_auditor<auditor_type>::auditor;

    not_null<std::shared_ptr<ai_runner>> m_model_runner;
    std::string m_prefix;
};

// Deduction guide for CTAD
embed(not_null<std::shared_ptr<ai_runner>>, std::string) -> embed<audit::null_auditor>;

template<typename auditor_type>
embed<auditor_type>::embed(
    not_null<std::shared_ptr<ai_runner>> model_runner,
    std::string prefix,
    audit::auditor_ref<auditor_type> auditor)
    : m_model_runner(std::move(model_runner)),
      m_prefix(std::move(prefix)),
      audit::with_auditor<auditor_type>(auditor)
{
    audit::scope audit_scope{this->auditor(), [&]{
        return
            "prefix"_v = m_prefix;
    }};
}

template<typename auditor_type>
continuation embed<auditor_type>::operator()(
    message_ptr msg,
    const message_callbacks& emit_message)
{
    audit::scope audit_scope{this->auditor(), [&]{ return "msg"_v = msg; }};
    if (!msg->is<data_source>())
        return emit_message(std::move(msg));

    const data_source& data = msg->get<data_source>();
    DF0_THROW_IF(!data.has_highest_confidence_mime_type_in({mime_type{"text/plain"}}), "Input for ai::embed must be text/plain", errors::program_logic{});
    std::string data_str = data.string();

    std::string prefixed_input = m_prefix + data_str;
    std::vector<double> embedding_vector = m_model_runner->embed(prefixed_input);
    return emit_message(ai::embedding{std::move(embedding_vector)});
}

extern template class DF0_AI_EXPORT df0::ai::embed<df0::audit::null_auditor>;

} // namespace df0::ai

#endif // DF0_AI_EMBED_H
