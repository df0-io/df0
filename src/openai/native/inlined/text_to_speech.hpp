/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENAI_NATIVE_INLINED_TEXT_TO_SPEECH_HPP
#define DF0_OPENAI_NATIVE_INLINED_TEXT_TO_SPEECH_HPP

#include "../../text_to_speech_model.hpp"
#include "../../../pipeline/input_element.hpp"
#include "../../../pipeline/output_element.hpp"
#include "df0/openai/export.hpp"
#include "../../../message.h"
#include "../../../audit/auditor_ref.hpp"
#include "../../../audit/with_auditor.hpp"
#include "../../../data_source.h"
#include "../../../json/value.hpp"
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

namespace detail::text_to_speech
{

inline std::string model_to_string(openai::text_to_speech_model m)
{
	switch (m)
	{
		case openai::text_to_speech_model::gpt_4o_mini_tts: return "gpt-4o-mini-tts";
		case openai::text_to_speech_model::tts_1: return "tts-1";
		case openai::text_to_speech_model::tts_1_hd: return "tts-1-hd";
		default: return "?";
	}
}

inline std::string voice_to_string(openai::text_to_speech_voice v)
{
	switch (v)
	{
		case openai::text_to_speech_voice::alloy: return "alloy";
		case openai::text_to_speech_voice::echo: return "echo";
		case openai::text_to_speech_voice::fable: return "fable";
		case openai::text_to_speech_voice::onyx: return "onyx";
		case openai::text_to_speech_voice::nova: return "nova";
		case openai::text_to_speech_voice::shimmer: return "shimmer";
		default: return "?";
	}
}

template<typename auditor_type>
std::string prepare_query(
	const std::string& input,
	openai::text_to_speech_model model,
	openai::text_to_speech_voice voice,
	audit::auditor_ref<auditor_type> auditor)
{
	audit::scope audit_scope{auditor, [&]{
		return "input"_v = input, "model"_v = model, "voice"_v = voice;
	}};
	using namespace df0::json;

	object query = {
		{"model", model_to_string(model)},
		{"input", input},
		{"voice", voice_to_string(voice)}
	};

	return df0::json::serialize(query);
}

template<typename auditor_type>
std::string post_speech_request(
	const std::string& query,
	const std::string& api_key,
	audit::auditor_ref<auditor_type> auditor)
{
	audit::scope audit_scope{auditor, [&]{ return "query"_v = query; }};
	std::ostringstream response_stream{};
	try
	{
		data_source{query, mime_type{"application/json"}, confidence::highest} |
			http::post<auditor_type>(
				"https://api.openai.com/v1/audio/speech",
				api_key,
				http::ssl_verify_peer{true},
				auditor) |
			response_stream;
	}
	catch (const std::exception& e)
	{
		std::throw_with_nested(DF0_MAKE_ERROR(query));
	}
	return response_stream.str();
}

} // namespace detail::text_to_speech

template<typename auditor_type = audit::null_auditor>
class DF0_OPENAI_EXPORT text_to_speech
    : public pipeline::transformer_element<text_to_speech<auditor_type>>,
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
	text_to_speech(
		const std::string& api_key,
		text_to_speech_model model = text_to_speech_model::gpt_4o_mini_tts,
		text_to_speech_voice voice = text_to_speech_voice::alloy)
		: text_to_speech(api_key, model, voice,
		                 audit::auditor_ref<stateless_auditor_type>{})
	{}

	text_to_speech(
		const std::string& api_key,
		text_to_speech_model model,
		text_to_speech_voice voice,
		audit::auditor_ref<auditor_type> auditor);

	/**
	* @brief Executes transform operation for given node data.
	* @see df0::message_ptr, df0::message_callbacks
	* @param msg
	* @param emit_message
	**/
	continuation operator()(message_ptr msg, const message_callbacks& emit_message);

protected:
	using audit::with_auditor<auditor_type>::auditor;

private:
	std::string m_api_key;
	text_to_speech_model m_model;
	text_to_speech_voice m_voice;
};

// Deduction guide for CTAD
text_to_speech(const std::string&, text_to_speech_model, text_to_speech_voice) -> text_to_speech<audit::null_auditor>;

template<typename auditor_type>
text_to_speech<auditor_type>::text_to_speech(
	const std::string& api_key,
	text_to_speech_model model,
	text_to_speech_voice voice,
	audit::auditor_ref<auditor_type> auditor)
	: audit::with_auditor<auditor_type>(auditor),
	  m_api_key(api_key),
	  m_model(model),
	  m_voice(voice)
{
	audit::scope audit_scope{this->auditor(), [&]{
		return "model"_v = model, "voice"_v = voice;
	}};
}

template<typename auditor_type>
continuation text_to_speech<auditor_type>::operator()(
	message_ptr msg,
	const message_callbacks& emit_message)
{
	audit::scope audit_scope{this->auditor(), [&]{ return "msg"_v = msg; }};
	if (!msg->is<data_source>())
		return emit_message(std::move(msg));
	const data_source& data = msg->get<data_source>();
	std::string data_str = data.string();
	auto auditor_ref = this->auditor();
	std::string content =
		detail::text_to_speech::post_speech_request(
			detail::text_to_speech::prepare_query(data_str, m_model, m_voice, auditor_ref),
			m_api_key,
			auditor_ref);
	return emit_message(data_source{content});
}

extern template class DF0_OPENAI_EXPORT text_to_speech<df0::audit::null_auditor>;

} // namespace df0::openai::native::inlined

#endif // DF0_OPENAI_NATIVE_INLINED_TEXT_TO_SPEECH_HPP
