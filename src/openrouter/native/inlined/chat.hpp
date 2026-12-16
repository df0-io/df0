/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENROUTER_NATIVE_INLINED_CHAT_HPP
#define DF0_OPENROUTER_NATIVE_INLINED_CHAT_HPP

#include "../../../audit/auditor_ref.hpp"
#include "../../../audit/entry.hpp"
#include "../../../audit/scope.hpp"
#include "../../../audit/sensitive_tag.hpp"
#include "../../../audit/with_auditor.hpp"
#include "../../../base64.h"
#include "../../../credentials.h"
#include "../../../data_source.h"
#include "../../../error_tags.h"
#include "../../../http_types.h"
#include "../../../json/value.hpp"
#include "../../../make_error.h"
#include "../../../named.h"
#include "../../../pipeline/element_base.hpp"
#include "../../../pipeline/input_element.hpp"
#include "../../../pipeline/output_element.hpp"
#include "../../../post.h"
#include "../../../serialization_credentials.h" // IWYU pragma: keep
#include "../../../serialization_enum.h"        // IWYU pragma: keep
#include "../../../serialization_http_types.h"  // IWYU pragma: keep
#include "../../../serialization_message.h"     // IWYU pragma: keep
#include "../../model.hpp"
#include "api_error.hpp"
#include <exception>
#include <span>
#include <sstream>
#include <string>

namespace df0::audit {
class json_stream_auditor;
}

namespace df0::openrouter::native::inlined {

namespace detail::chat {

enum class user_msg_type { text, image_url };

inline std::string image_detail_to_string(openrouter::image_detail detail) {
  switch (detail) {
  case openrouter::image_detail::low:
    return "low";
  case openrouter::image_detail::high:
    return "high";
  case openrouter::image_detail::automatic:
    return "auto";
  default:
    throw DF0_MAKE_ERROR("Unexpected image detail value", detail,
                         errors::program_logic{});
  }
}

template <typename auditor_type>
http::request prepare_query(const std::string &system_msg,
                            user_msg_type msg_type, const std::string &user_msg,
                            const std::string &model, float temperature,
                            openrouter::image_detail image_detail_v,
                            audit::auditor_ref<auditor_type> auditor) {
  // Message bodies may contain private data: only sizes are audited here.
  audit::scope audit_scope{auditor, [&] {
                             return "user_msg"_v = user_msg.size(),
                                    "model"_v = model,
                                    "temperature"_v = temperature,
                                    "image_detail"_v = image_detail_v;
                           }};
  using namespace df0::json;

  value user_content = user_msg;
  if (msg_type != user_msg_type::text) {
    object image_url_obj = {{"url", user_msg},
                            {"detail", image_detail_to_string(image_detail_v)}};

    object image_obj = {{"type", "image_url"},
                        {"image_url", std::move(image_url_obj)}};

    user_content = array{std::move(image_obj)};
  }

  array messages = {
      object{{"role", "system"}, {"content", system_msg}},
      object{{"role", "user"}, {"content", std::move(user_content)}}};

  object query = {{"model", model},
                  {"messages", std::move(messages)},
                  {"temperature", temperature}};

  return http::request{df0::json::serialize(query)};
}

template <typename auditor_type>
http::response post_request(const http::request &query,
                            const credentials::api_key &api_key,
                            audit::auditor_ref<auditor_type> auditor) {
  audit::scope audit_scope{
      auditor, [&] { return "query_size"_v = query.value().size(); }};
  audit::entry(auditor, [&] { return "query"_v = query; }, audit::sensitive{});
  std::ostringstream response_stream{};
  try {
    data_source{query.value(), mime_type{"application/json"},
                confidence::highest} |
        http::post<auditor_type>(
            "https://openrouter.ai/api/v1/chat/completions", api_key.reveal(),
            http::ssl_verify_peer{true}, auditor) |
        response_stream;
  } catch (const std::exception &e) {
    // The request/response bodies must not leak into exceptions.
    audit::entry(
        auditor, [&] { return "http_error"_v = errors::diagnostic_message(e); },
        audit::sensitive{});
    throw DF0_MAKE_ERROR("OpenRouter HTTP request failed",
                         query.value().size());
  }
  return http::response{response_stream.str()};
}

template <typename auditor_type>
std::string parse_response(const http::response &response, bool allow_truncated,
                           audit::auditor_ref<auditor_type> auditor) {
  audit::scope audit_scope{
      auditor, [&] { return "response_size"_v = response.value().size(); }};
  audit::entry(
      auditor, [&] { return "response"_v = response; }, audit::sensitive{});

  df0::json::value response_val = df0::json::parse(response.value());
  if (!response_val.is_object())
    throw DF0_MAKE_ERROR("OpenRouter response is not a JSON object");
  const df0::json::object &response_obj = response_val.as_object();

  inlined::detail::throw_if_api_error(response_obj);

  if (!response_obj.contains("choices") ||
      !response_obj.at("choices").is_array())
    throw DF0_MAKE_ERROR("OpenRouter response contains no choices");
  const df0::json::array &choices = response_obj.at("choices").as_array();
  if (choices.size() == 0)
    throw DF0_MAKE_ERROR("OpenRouter response contains no choices");

  const df0::json::value &choice_val = choices.at(0);
  if (!choice_val.is_object())
    throw DF0_MAKE_ERROR("OpenRouter response has a malformed choice");
  const df0::json::object &choice = choice_val.as_object();

  if (choice.contains("error") && !choice.at("error").is_null())
    throw DF0_MAKE_ERROR("OpenRouter choice returned an error",
                         inlined::detail::error_code(choice.at("error")));

  if (choice.contains("finish_reason") &&
      choice.at("finish_reason").is_string()) {
    const std::string reason = choice.at("finish_reason").as_string();
    if (reason == "length" && !allow_truncated)
      throw DF0_MAKE_ERROR("OpenRouter output truncated", reason);
    if (reason == "content_filter")
      throw DF0_MAKE_ERROR("OpenRouter output blocked by content filter",
                           reason);
    if (reason == "error")
      throw DF0_MAKE_ERROR("OpenRouter generation failed", reason);
    if (reason == "tool_calls")
      throw DF0_MAKE_ERROR(
          "OpenRouter returned tool calls, which this element does not support",
          reason);
  }

  if (!choice.contains("message") || !choice.at("message").is_object())
    throw DF0_MAKE_ERROR("OpenRouter choice has no message");
  const df0::json::object &message = choice.at("message").as_object();

  if (!message.contains("content") || !message.at("content").is_string())
    throw DF0_MAKE_ERROR("OpenRouter message has no text content");

  return message.at("content").as_string();
}

} // namespace detail::chat

template <typename auditor_type = audit::null_auditor>
class chat : public pipeline::transformer_element<chat<auditor_type>>,
             private audit::with_auditor<auditor_type> {
public:
  /**
   * @brief Constructs the component with the default stateless auditing policy.
   * @param system_message System prompt sent with every request.
   * @param api_key OpenRouter API key (https://openrouter.ai/keys). Never
   * written to audit output.
   * @param model OpenRouter model slug, e.g. "openai/gpt-5". Defaults to
   * "openrouter/auto".
   * @param temperature Sampling temperature.
   * @param image_detail Vision hint forwarded to models that support image
   * input.
   * @param allow_truncated If false (default), a response cut off by the output
   * token limit is an error.
   */
  template <audit::stateless_auditor stateless_auditor_type = auditor_type>
  chat(const std::string &system_message, const std::string &api_key,
       const std::string &model = default_model, float temperature = 0.7f,
       image_detail image_detail = image_detail::automatic,
       bool allow_truncated = false)
      : chat(system_message, api_key, model, temperature, image_detail,
             audit::auditor_ref<stateless_auditor_type>{}, allow_truncated) {}

  explicit chat(const std::string &system_message, const std::string &api_key,
                const std::string &model, float temperature,
                image_detail image_detail,
                audit::auditor_ref<auditor_type> auditor,
                bool allow_truncated = false);

  continuation operator()(message_ptr msg,
                          const message_callbacks &emit_message);

protected:
  using audit::with_auditor<auditor_type>::auditor;

private:
  std::string m_system_message;
  credentials::api_key m_api_key;
  std::string m_model;
  float m_temperature;
  image_detail m_image_detail;
  bool m_allow_truncated;
};

// Deduction guides for CTAD
chat(const std::string &, const std::string &, const std::string &, float,
     image_detail) -> chat<audit::null_auditor>;
chat(const std::string &, const std::string &, const std::string &, float,
     image_detail, bool) -> chat<audit::null_auditor>;

template <typename auditor_type>
chat<auditor_type>::chat(const std::string &system_message,
                         const std::string &api_key, const std::string &model,
                         float temperature, image_detail image_detail,
                         audit::auditor_ref<auditor_type> auditor,
                         bool allow_truncated)
    : audit::with_auditor<auditor_type>(auditor),
      m_system_message(system_message), m_api_key(api_key), m_model(model),
      m_temperature(temperature), m_image_detail(image_detail),
      m_allow_truncated(allow_truncated) {
  audit::scope audit_scope{this->auditor(), [&] {
                             return "model"_v = model,
                                    "temperature"_v = temperature,
                                    "image_detail"_v = image_detail;
                           }};
  audit::entry(
      this->auditor(), [&] { return "system_message"_v = system_message; },
      audit::sensitive{});
}

template <typename auditor_type>
continuation
chat<auditor_type>::operator()(message_ptr msg,
                               const message_callbacks &emit_message) {
  audit::scope chat_audit_scope{this->auditor(), [&] { return "msg"_v = msg; }};

  if (!msg->is<data_source>())
    return emit_message(std::move(msg));

  audit::entry(this->auditor(), audit::no_context);
  const data_source &data = msg->get<data_source>();
  detail::chat::user_msg_type user_msg_type;
  std::string data_str;

  if (data.has_highest_confidence_mime_type_in({mime_type{"text/plain"}})) {
    audit::scope text_audit_scope{this->auditor(), audit::no_context};
    user_msg_type = detail::chat::user_msg_type::text;
    data_str = data.string();
  } else if (data.has_highest_confidence_mime_type_in(
                 {mime_type{"image/jpeg"}, mime_type{"image/png"},
                  mime_type{"image/gif"}, mime_type{"image/webp"}})) {
    audit::scope image_audit_scope{this->auditor(), audit::no_context};
    user_msg_type = detail::chat::user_msg_type::image_url;
    std::span<const std::byte> input_data = data.span();
    std::string base64Encoded = base64::encode(input_data);
    data_str = std::string{"data:image/*;base64,"} + base64Encoded;
  } else {
    throw DF0_MAKE_ERROR("Unsupported MIME type for OpenRouter Chat",
                         data.highest_confidence_mime_type()->v,
                         errors::program_logic{});
  }

  auto auditor_ref = this->auditor();
  std::string content =
      detail::chat::parse_response(
          detail::chat::post_request(
              detail::chat::prepare_query(m_system_message, user_msg_type,
                                          data_str, m_model, m_temperature,
                                          m_image_detail, auditor_ref),
              m_api_key, auditor_ref),
          m_allow_truncated, auditor_ref) +
      '\n';

  return emit_message(
      data_source{content, mime_type{"text/plain"}, confidence::high});
}

} // namespace df0::openrouter::native::inlined

#endif // DF0_OPENROUTER_NATIVE_INLINED_CHAT_HPP
