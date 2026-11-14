/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENAI_CHAT_H
#define DF0_OPENAI_CHAT_H

#include "pipeline/element_base.hpp"
#include "openai_export.h"
#include "base64.h"
#include "data_source.h"
#include "error_tags.h"
#include "make_error.h"
#include "named.h"
#include "post.h"
#include "audit/auditor_ref.hpp"
#include "audit/entry.hpp"
#include "audit/scope.hpp"
#include "audit/with_auditor.hpp"
#include "serialization_enum.h" // IWYU pragma: keep
#include "boost_json_wrapper.hpp"
#include "serialization_message.h" // IWYU pragma: keep
#include <concepts>
#include <sstream>
#include <stdexcept>
#include <string>

namespace df0
{
namespace openai
{

/**
 * @brief OpenAI models available for chat.
 */
enum class model
{
	/// GPT-5: The best model for coding and agentic tasks across domains
	gpt_5,
	/// GPT-5 mini: A faster, cost-efficient version of GPT-5 for well-defined tasks
	gpt_5_mini,
	/// GPT-5 nano: Fastest, most cost-efficient version of GPT-5
	gpt_5_nano,
	/// GPT-5 Chat: GPT-5 model used in ChatGPT
	gpt_5_chat_latest,
	/// GPT-4.1: Fast, highly intelligent model with largest context window
	gpt_41,
	/// GPT-4.1 mini: Balanced for intelligence, speed, and cost
	gpt_41_mini,
	/// GPT-4.1 nano: Fastest, most cost-effective GPT-4.1 model
	gpt_41_nano,
	/// GPT-4o: Fast, intelligent, flexible GPT model
	gpt_4o,
	/// GPT-4o mini: Fast, affordable small model for focused tasks
	gpt_4o_mini,
	/// o3: OpenAI most powerful reasoning model
	o3,
	/// o3-pro: Version of o3 with more compute for better responses
	o3_pro,
	/// o3-deep-research: OpenAI most powerful deep research model
	o3_deep_research,
	/// o3-mini: A small model alternative to o3
	o3_mini,
	/// o4-mini: Faster, more affordable reasoning model
	o4_mini,
	/// o4-mini-deep-research: Faster, more affordable deep research model
	o4_mini_deep_research
};

enum class image_detail
{
	low, high, automatic
};

namespace detail
{

enum class user_msg_type { text, image_url };

inline std::string model_to_string(openai::model model)
{
	switch (model)
	{
		case openai::model::gpt_5: return "gpt-5";
		case openai::model::gpt_5_mini: return "gpt-5-mini";
		case openai::model::gpt_5_nano: return "gpt-5-nano";
		case openai::model::gpt_5_chat_latest: return "gpt-5-chat-latest";
		case openai::model::gpt_41: return "gpt-4.1";
		case openai::model::gpt_41_mini: return "gpt-4.1-mini";
		case openai::model::gpt_41_nano: return "gpt-4.1-nano";
		case openai::model::gpt_4o: return "gpt-4o";
		case openai::model::gpt_4o_mini: return "gpt-4o-mini";
		case openai::model::o3: return "o3";
		case openai::model::o3_pro: return "o3-pro";
		case openai::model::o3_deep_research: return "o3-deep-research";
		case openai::model::o3_mini: return "o3-mini";
		case openai::model::o4_mini: return "o4-mini";
		case openai::model::o4_mini_deep_research: return "o4-mini-deep-research";
		default: throw make_error("Unexpected model value", model, errors::program_logic{});
	}
}

inline std::string image_detail_to_string(openai::image_detail image_detail)
{
	switch (image_detail)
	{
		case openai::image_detail::low: return "low";
		case openai::image_detail::high: return "high";
		case openai::image_detail::automatic: return "auto";
		default: throw make_error("Unexpected image detail value", image_detail, errors::program_logic{});
	}
}

template<typename auditor_type>
std::string prepare_query(
	const std::string& system_msg,
	detail::user_msg_type user_msg_type,
	const std::string& user_msg,
	openai::model model,
	float temperature,
	image_detail image_detail,
	audit::auditor_ref<auditor_type> auditor)
{
	audit::scope audit_scope{auditor, [&]{
		return
			"system_msg"_v = system_msg,
			"user_msg"_v = user_msg,
			"model"_v = model,
			"temperature"_v = temperature,
			"image_detail"_v = image_detail;
	}};
	using namespace df0::detail::boost_json;

	object system_obj;
	system_obj["role"] = "system";
	system_obj["content"] = system_msg;

	object user_obj;
	user_obj["role"] = "user";

	if (user_msg_type == detail::user_msg_type::text)
	{
		user_obj["content"] = user_msg;
	}
	else
	{
		object image_url_obj;
		image_url_obj["url"] = user_msg;
		image_url_obj["detail"] = image_detail_to_string(image_detail);

		object image_obj;
		image_obj["type"] = "image_url";
		image_obj["image_url"] = std::move(image_url_obj);

		array content_array;
		content_array.push_back(std::move(image_obj));
		user_obj["content"] = std::move(content_array);
	}

	array messages;
	messages.push_back(std::move(system_obj));
	messages.push_back(std::move(user_obj));

	object query;
	query["model"] = model_to_string(model);
	query["messages"] = std::move(messages);
	query["temperature"] =
		model == openai::model::gpt_5 ||
		model == openai::model::gpt_5_mini ||
		model == openai::model::gpt_5_nano
			? 1
			: temperature;

	return df0::detail::boost_json::serialize(query);
}

template<typename auditor_type>
std::string post_request(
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
				"https://api.openai.com/v1/chat/completions",
				api_key,
				http::ssl_verify_peer{true},
				auditor) |
			response_stream;
		// TODO: some models require Responses API instead
	}
	catch (const std::exception& e)
	{
		std::throw_with_nested(make_error(query));
	}
	return response_stream.str();
}

template<typename auditor_type>
std::string parse_response(
	const std::string& response,
	audit::auditor_ref<auditor_type> auditor)
{
	audit::scope audit_scope{auditor, [&]{ return "response"_v = response; }};
	try
	{
		auto response_val = df0::detail::boost_json::parse(response);
		return response_val.as_object()
			.at("choices").as_array()
			.at(0).as_object()
			.at("message").as_object()
			.at("content")
			.as_string();
	}
	catch (const std::exception& e)
	{
		std::throw_with_nested(make_error(response));
	}
}

} // namespace detail

template<typename auditor_type = audit::null_auditor>
class DF0_OPENAI_EXPORT chat
    : public pipeline::transformer_element<chat<auditor_type>>,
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
	chat(
		const std::string& system_message,
		const std::string& api_key,
		model model = model::gpt_5,
		float temperature = 0.7,
		image_detail image_detail = image_detail::automatic)
		: chat(system_message, api_key, model, temperature, image_detail,
		       audit::auditor_ref<stateless_auditor_type>{})
	{}

	explicit chat(
		const std::string& system_message,
		const std::string& api_key,
		model model,
		float temperature,
		image_detail image_detail,
		audit::auditor_ref<auditor_type> auditor);

	/**
	* @brief Executes transform operation for given node data.
	* @see df0::message_ptr
	* @see df0::message_callbacks
	* @param msg The input message to process.
	* @param emit_message Callback invoked to emit produced messages.
	*/
	continuation operator()(message_ptr msg, const message_callbacks& emit_message);

protected:
	using audit::with_auditor<auditor_type>::auditor;

private:
	std::string m_system_message;
	std::string m_api_key;
	model m_model;
	float m_temperature;
	image_detail m_image_detail;
};

// Deduction guide for CTAD
chat(const std::string&, const std::string&, model, float, image_detail) -> chat<audit::null_auditor>;

template<typename auditor_type>
chat<auditor_type>::chat(
	const std::string& system_message,
	const std::string& api_key,
	model model,
	float temperature,
	image_detail image_detail,
	audit::auditor_ref<auditor_type> auditor)
	: m_system_message(system_message),
	  m_api_key(api_key),
	  m_model(model),
	  m_temperature(temperature),
	  m_image_detail(image_detail),
	  audit::with_auditor<auditor_type>(auditor)
{
	audit::scope audit_scope{this->auditor(), [&]{
		return
			"system_message"_v = system_message,
			"model"_v = model,
			"temperature"_v = temperature,
			"image_detail"_v = image_detail;
	}};
}

template<typename auditor_type>
continuation chat<auditor_type>::operator()(
	message_ptr msg,
	const message_callbacks& emit_message)
{
	audit::scope chat_audit_scope{this->auditor(), [&]{ return "msg"_v = msg; }};

	if (!msg->is<data_source>())
		return emit_message(std::move(msg));

	audit::entry(this->auditor(), audit::no_context);
	const data_source& data = msg->get<data_source>();
	detail::user_msg_type user_msg_type;
	std::string data_str;

	if (data.has_highest_confidence_mime_type_in({mime_type{"text/plain"}}))
	{
		audit::scope text_audit_scope{this->auditor(), audit::no_context};
		user_msg_type = detail::user_msg_type::text;
		data_str = data.string();
	}
	else if (data.has_highest_confidence_mime_type_in(
		{mime_type{"image/jpeg"}, mime_type{"image/png"},
		 mime_type{"image/gif"}, mime_type{"image/webp"}}))
	{
		audit::scope image_audit_scope{this->auditor(), audit::no_context};
		user_msg_type = detail::user_msg_type::image_url;
		std::span<const std::byte> input_data = data.span();
		std::string base64Encoded = base64::encode(input_data);
		audit::entry(this->auditor(), [&]{ return "base64Encoded"_v = base64Encoded; });
		data_str = std::string{"data:image/*;base64,"} + base64Encoded;
	}
	else
	{
		throw make_error(
			"Unsupported MIME type for OpenAI Chat",
			data.highest_confidence_mime_type()->v,
			errors::program_logic{});
	}

	auto auditor_ref = this->auditor();
	std::string content =
		detail::parse_response(
			detail::post_request(
				detail::prepare_query(
					m_system_message,
					user_msg_type,
					data_str,
					m_model,
					m_temperature,
					m_image_detail,
					auditor_ref),
				m_api_key,
				auditor_ref),
			auditor_ref) + '\n';

	return emit_message(data_source{content});
}

extern template class DF0_OPENAI_EXPORT chat<df0::audit::null_auditor>;

} // namespace openai
} // namespace df0

#endif //DF0_OPENAI_CHAT_H
