/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENAI_EMBED_H
#define DF0_OPENAI_EMBED_H

#include "pipeline/element_base.hpp"
#include "openai_export.h"
#include "message.h"
#include "pipeline/input_element.hpp"
#include "pipeline/output_element.hpp"
#include "ai_elements.h"
#include "data_source.h"
#include "error_tags.h"
#include "make_error.h"
#include "named.h"
#include "post.h"
#include "throw_if.h"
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
#include <vector>

namespace df0
{
namespace openai
{

enum class embed_model
{
	/// text-embedding-3-small: A new third generation embedding model, is OpenAI recommended default for most use cases.
	text_embedding_3_small,
	/// text-embedding-3-large: A larger and more powerful third generation embedding model, is OpenAI best performing embedding model.
	text_embedding_3_large,
	/// text-embedding-ada-002: Older generation of OpenAI's embedding model.
	text_embedding_ada_002,
};

namespace detail
{

inline std::string model_to_string(openai::embed_model model)
{
	switch (model)
	{
		case openai::embed_model::text_embedding_3_small: return "text-embedding-3-small";
		case openai::embed_model::text_embedding_3_large: return "text-embedding-3-large";
		case openai::embed_model::text_embedding_ada_002: return "text-embedding-ada-002";
		default: throw make_error("Unknown model", model, errors::program_logic{});
	}
}

template<typename auditor_type>
std::string prepare_query(
	const std::string& input,
	openai::embed_model model,
	audit::auditor_ref<auditor_type> auditor)
{
	audit::scope audit_scope{auditor, [&]{
		return "input"_v = input, "model"_v = model;
	}};
	using namespace df0::detail::boost_json;

	object query = {
		{"model", model_to_string(model)},
		{"input", input}
	};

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
				"https://api.openai.com/v1/embeddings",
				api_key,
				http::ssl_verify_peer{true},
				auditor) |
			response_stream;
	}
	catch (const std::exception& e)
	{
		std::throw_with_nested(make_error(query));
	}
	return response_stream.str();
}

template<typename auditor_type>
std::vector<double> parse_response(
	const std::string& response,
	audit::auditor_ref<auditor_type> auditor)
{
	audit::scope audit_scope{auditor, [&]{ return "response"_v = response; }};
	try
	{
		auto response_val = df0::detail::boost_json::parse(response);
		const auto& embedding_array = response_val.as_object()
			.at("data").as_array()
			.at(0).as_object()
			.at("embedding").as_array();

		std::vector<double> embedding;
		embedding.reserve(embedding_array.size());
		for (std::size_t i = 0; i < embedding_array.size(); ++i)
			embedding.push_back(embedding_array.at(i).as_double());

		return embedding;
	}
	catch (const std::exception& e)
	{
		std::throw_with_nested(make_error(response));
	}
}

} // namespace detail

template<typename auditor_type = audit::null_auditor>
class DF0_OPENAI_EXPORT embed
    : public pipeline::transformer_element<embed<auditor_type>>,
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
	embed(
		const std::string& api_key,
		embed_model model = embed_model::text_embedding_3_small)
		: embed(api_key, model, audit::auditor_ref<stateless_auditor_type>{})
	{}

	explicit embed(
		const std::string& api_key,
		embed_model model,
		audit::auditor_ref<auditor_type> auditor);

	/**
	* @brief Executes transform operation for given node data.
	* @see df0::message_ptr
	* @param tag
	* @param callback
	*/
	continuation operator()(message_ptr msg, const message_callbacks& emit_message);

protected:
	using audit::with_auditor<auditor_type>::auditor;

private:
	std::string m_api_key;
	openai::embed_model m_model;
};

// Deduction guide for CTAD
embed(const std::string&, embed_model) -> embed<audit::null_auditor>;

template<typename auditor_type>
embed<auditor_type>::embed(
	const std::string& api_key,
	embed_model model,
	audit::auditor_ref<auditor_type> auditor)
	: m_api_key(api_key),
	  m_model(model),
	  audit::with_auditor<auditor_type>(auditor)
{
	audit::scope audit_scope{this->auditor(), [&]{
		return
			"model"_v = model,
			"has_api_key"_v = !api_key.empty();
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
	throw_if (!data.has_highest_confidence_mime_type_in({mime_type{"text/plain"}}), errors::program_logic{});
	std::string data_str = data.string();
	auto auditor_ref = this->auditor();
	std::vector<double> embedding_vector =
		detail::parse_response(
			detail::post_request(
				detail::prepare_query(data_str, m_model, auditor_ref),
				m_api_key,
				auditor_ref),
			auditor_ref);
	return emit_message(ai::embedding{std::move(embedding_vector)});
}

extern template class DF0_OPENAI_EXPORT embed<df0::audit::null_auditor>;

} // namespace openai
} // namespace df0

#endif //DF0_OPENAI_EMBED_H
