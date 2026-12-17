/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENROUTER_NATIVE_INLINED_EMBED_HPP
#define DF0_OPENROUTER_NATIVE_INLINED_EMBED_HPP

#include "../../../ai_elements.h"
#include "../../../audit/auditor_ref.hpp"
#include "../../../audit/entry.hpp"
#include "../../../audit/scope.hpp"
#include "../../../audit/sensitive_tag.hpp"
#include "../../../audit/with_auditor.hpp"
#include "../../../credentials.h"
#include "../../../data_source.h"
#include "../../../error_tags.h"
#include "../../../json/value.hpp"
#include "../../../make_error.h"
#include "../../../message.h"
#include "../../../named.h"
#include "../../../pipeline/element_base.hpp"
#include "../../../pipeline/input_element.hpp"
#include "../../../pipeline/output_element.hpp"
#include "../../../post.h"
#include "../../../serialization_credentials.h" // IWYU pragma: keep
#include "../../../serialization_message.h"     // IWYU pragma: keep
#include "../../../throw_if.h"
#include "api_error.hpp"
#include <exception>
#include <sstream>
#include <string>
#include <vector>

namespace df0::audit {
class json_stream_auditor;
}

namespace df0::openrouter::native::inlined {

namespace detail::embed {

template <typename auditor_type>
std::string prepare_query(const std::string &input, const std::string &model,
                          audit::auditor_ref<auditor_type> auditor) {
  audit::scope audit_scope{auditor, [&] {
                             return "input_size"_v = input.size(),
                                    "model"_v = model;
                           }};
  using namespace df0::json;

  object query = {{"model", model}, {"input", input}};

  return df0::json::serialize(query);
}

template <typename auditor_type>
std::string post_embedding_request(const std::string &query,
                                   const credentials::api_key &api_key,
                                   audit::auditor_ref<auditor_type> auditor) {
  audit::scope audit_scope{auditor,
                           [&] { return "query_size"_v = query.size(); }};
  audit::entry(auditor, [&] { return "query"_v = query; }, audit::sensitive{});
  std::ostringstream response_stream{};
  try {
    data_source{query, mime_type{"application/json"}, confidence::highest} |
        http::post<auditor_type>("https://openrouter.ai/api/v1/embeddings",
                                 api_key.reveal(), http::ssl_verify_peer{true},
                                 auditor) |
        response_stream;
  } catch (const std::exception &e) {
    audit::entry(
        auditor, [&] { return "http_error"_v = errors::diagnostic_message(e); },
        audit::sensitive{});
    throw DF0_MAKE_ERROR("OpenRouter HTTP request failed", query.size());
  }
  return response_stream.str();
}

template <typename auditor_type>
std::vector<double>
parse_embedding_response(const std::string &response,
                         audit::auditor_ref<auditor_type> auditor) {
  audit::scope audit_scope{auditor,
                           [&] { return "response_size"_v = response.size(); }};
  audit::entry(
      auditor, [&] { return "response"_v = response; }, audit::sensitive{});

  df0::json::value response_val = df0::json::parse(response);
  if (!response_val.is_object())
    throw DF0_MAKE_ERROR("OpenRouter response is not a JSON object");
  const df0::json::object &response_obj = response_val.as_object();

  inlined::detail::throw_if_api_error(response_obj);

  const df0::json::array &embedding_array = response_obj.at("data")
                                                .as_array()
                                                .at(0)
                                                .as_object()
                                                .at("embedding")
                                                .as_array();

  std::vector<double> embedding;
  embedding.reserve(embedding_array.size());
  for (std::size_t i = 0; i < embedding_array.size(); ++i) {
    const df0::json::value &v = embedding_array.at(i);
    // JSON numbers like 0 may be parsed as integers
    embedding.push_back(v.is_double() ? v.as_double()
                                      : static_cast<double>(v.as_int64()));
  }

  return embedding;
}

} // namespace detail::embed

template <typename auditor_type = audit::null_auditor>
class embed : public pipeline::transformer_element<embed<auditor_type>>,
              private audit::with_auditor<auditor_type> {
public:
  template <audit::stateless_auditor stateless_auditor_type = auditor_type>
  embed(const std::string &api_key, const std::string &model)
      : embed(api_key, model, audit::auditor_ref<stateless_auditor_type>{}) {}

  explicit embed(const std::string &api_key, const std::string &model,
                 audit::auditor_ref<auditor_type> auditor);

  continuation operator()(message_ptr msg,
                          const message_callbacks &emit_message);

protected:
  using audit::with_auditor<auditor_type>::auditor;

private:
  credentials::api_key m_api_key;
  std::string m_model;
};

// Deduction guide for CTAD
embed(const std::string &, const std::string &) -> embed<audit::null_auditor>;

template <typename auditor_type>
embed<auditor_type>::embed(const std::string &api_key, const std::string &model,
                           audit::auditor_ref<auditor_type> auditor)
    : audit::with_auditor<auditor_type>(auditor), m_api_key(api_key),
      m_model(model) {
  audit::scope audit_scope{this->auditor(), [&] {
                             return "model"_v = model,
                                    "has_api_key"_v = !api_key.empty();
                           }};
}

template <typename auditor_type>
continuation
embed<auditor_type>::operator()(message_ptr msg,
                                const message_callbacks &emit_message) {
  audit::scope audit_scope{this->auditor(), [&] { return "msg"_v = msg; }};
  if (!msg->is<data_source>())
    return emit_message(std::move(msg));
  const data_source &data = msg->get<data_source>();
  DF0_THROW_IF(
      !data.has_highest_confidence_mime_type_in({mime_type{"text/plain"}}),
      errors::program_logic{});
  std::string data_str = data.string();
  auto auditor_ref = this->auditor();
  std::vector<double> embedding_vector =
      detail::embed::parse_embedding_response(
          detail::embed::post_embedding_request(
              detail::embed::prepare_query(data_str, m_model, auditor_ref),
              m_api_key, auditor_ref),
          auditor_ref);
  return emit_message(ai::embedding{std::move(embedding_vector)});
}

} // namespace df0::openrouter::native::inlined

#endif // DF0_OPENROUTER_NATIVE_INLINED_EMBED_HPP
