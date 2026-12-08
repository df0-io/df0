/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENAI_NATIVE_INLINED_TRANSCRIBE_HPP
#define DF0_OPENAI_NATIVE_INLINED_TRANSCRIBE_HPP

#include "../../transcribe_model.hpp"
#include "../../../pipeline/element_base.hpp"
#include "../../../pipeline/input_element.hpp"
#include "../../../pipeline/output_element.hpp"
#include "df0/openai/export.hpp"
#include "../../../audit/auditor_ref.hpp"
#include "../../../audit/with_auditor.hpp"
#include "../../../data_source.h"
#include "../../../document_elements.h"
#include "../../../error_tags.h"
#include "../../../post.h"
#include "../../../audit/entry.hpp"
#include "../../../audit/scope.hpp"
#include "../../../make_error.h"
#include "../../../nested_exception.h"
#include <concepts>
#include <exception>
#include <sstream>
#include <string>

namespace df0::audit
{
class json_stream_auditor;
}

namespace df0::openai::native::inlined
{

namespace detail::transcribe
{

inline std::string model_to_string(openai::transcribe_model m)
{
	switch (m)
	{
		case openai::transcribe_model::gpt_4o_transcribe: return "gpt-4o-transcribe";
		case openai::transcribe_model::gpt_4o_mini_transcribe: return "gpt-4o-mini-transcribe";
		case openai::transcribe_model::whisper_1: return "whisper-1";
		default: return "?";
	}
}

} // namespace detail::transcribe

template<typename auditor_type = audit::null_auditor>
class DF0_OPENAI_EXPORT transcribe
    : public pipeline::transformer_element<transcribe<auditor_type>>,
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
	transcribe(
		const std::string& api_key,
		transcribe_model model = transcribe_model::gpt_4o_transcribe)
		: transcribe(api_key, model, audit::auditor_ref<stateless_auditor_type>{})
	{}

	transcribe(
		const std::string& api_key,
		transcribe_model model,
		audit::auditor_ref<auditor_type> auditor);

	/**
	* @brief Executes transform operation for given node data.
	* @see df0::message_ptr
	* @param msg
	* @param emit_message
	*/
	continuation operator()(message_ptr msg, const message_callbacks& emit_message);

protected:
	using audit::with_auditor<auditor_type>::auditor;

private:
	std::string m_api_key;
	transcribe_model m_model;
};

// Deduction guide for CTAD
transcribe(const std::string&, transcribe_model) -> transcribe<audit::null_auditor>;

template<typename auditor_type>
transcribe<auditor_type>::transcribe(
	const std::string& api_key,
	transcribe_model model,
	audit::auditor_ref<auditor_type> auditor)
	: audit::with_auditor<auditor_type>(auditor),
	  m_api_key(api_key),
	  m_model(model)
{
	audit::scope audit_scope{this->auditor(), [&]{ return "model"_v = model; }};
}

template<typename auditor_type>
continuation transcribe<auditor_type>::operator()(
	message_ptr msg,
	const message_callbacks& emit_message)
{
	audit::scope audit_scope{this->auditor(), [&]{ return "msg"_v = msg; }};
	if (!msg->is<data_source>())
		return emit_message(std::move(msg));
	const data_source& data = msg->get<data_source>();
	std::shared_ptr<std::istream> in_stream = data.istream();
	std::ostringstream response_stream;
	try
	{
		auto auditor_ref = this->auditor();

		*in_stream | http::post<auditor_type>(
			"https://api.openai.com/v1/audio/transcriptions",
			std::map<std::string, std::string>{
				{"model", detail::transcribe::model_to_string(m_model)},
				{"response_format", "text"}
			},
			"file",
			default_file_name("audio.mp3"),
			m_api_key,
			http::ssl_verify_peer{true},
			auditor_ref
		) | response_stream;
	}
	catch (const std::exception& e)
	{
		std::throw_with_nested(DF0_MAKE_ERROR("Error during transcription"));
	}
    auto cont = emit_message(document::document{});
    if (cont == continuation::stop) return cont;
    cont = emit_message(document::text{response_stream.str()});
    if (cont == continuation::stop) return cont;
    return emit_message(document::close_document{});
}

extern template class DF0_OPENAI_EXPORT transcribe<df0::audit::null_auditor>;

} // namespace df0::openai::native::inlined

#endif // DF0_OPENAI_NATIVE_INLINED_TRANSCRIBE_HPP
