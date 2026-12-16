/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENROUTER_NATIVE_INLINED_TEXT_TO_SPEECH_HPP
#define DF0_OPENROUTER_NATIVE_INLINED_TEXT_TO_SPEECH_HPP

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
#include <exception>
#include <sstream>
#include <string>

namespace df0::audit {
class json_stream_auditor;
}

namespace df0::openrouter::native::inlined {

namespace detail::text_to_speech {

template <typename auditor_type>
std::string prepare_query(const std::string &input, const std::string &model,
                          const std::string &voice,
                          const std::string &response_format,
                          audit::auditor_ref<auditor_type> auditor) {
  audit::scope audit_scope{auditor, [&] {
                             return "input_size"_v = input.size(),
                                    "model"_v = model, "voice"_v = voice,
                                    "response_format"_v = response_format;
                           }};
  using namespace df0::json;

  object query = {{"model", model},
                  {"input", input},
                  {"voice", voice},
                  {"response_format", response_format}};

  return df0::json::serialize(query);
}

template <typename auditor_type>
std::string post_speech_request(const std::string &query,
                                const credentials::api_key &api_key,
                                audit::auditor_ref<auditor_type> auditor) {
  audit::scope audit_scope{auditor,
                           [&] { return "query_size"_v = query.size(); }};
  audit::entry(auditor, [&] { return "query"_v = query; }, audit::sensitive{});
  std::ostringstream response_stream{};
  try {
    data_source{query, mime_type{"application/json"}, confidence::highest} |
        http::post<auditor_type>("https://openrouter.ai/api/v1/audio/speech",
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

} // namespace detail::text_to_speech

template <typename auditor_type = audit::null_auditor>
class text_to_speech
    : public pipeline::transformer_element<text_to_speech<auditor_type>>,
      private audit::with_auditor<auditor_type> {
public:
  /**
   * @brief Constructs the component with the default stateless auditing policy.
   *
   * This overload is available only when the configured auditor is stateless
   * and therefore default-constructible.
   *
   * @tparam stateless_auditor_type Injected auditor type selected by this
   * overload.
   * @param api_key OpenRouter API key. Never written to audit output.
   * @param model OpenRouter speech model slug (required).
   * @param voice Voice name (required; voices are model-specific).
   * @param response_format Audio format produced, e.g. "mp3" or "pcm".
   */
  template <audit::stateless_auditor stateless_auditor_type = auditor_type>
  text_to_speech(const std::string &api_key, const std::string &model,
                 const std::string &voice,
                 const std::string &response_format = "mp3")
      : text_to_speech(api_key, model, voice, response_format,
                       audit::auditor_ref<stateless_auditor_type>{}) {}

  text_to_speech(const std::string &api_key, const std::string &model,
                 const std::string &voice, const std::string &response_format,
                 audit::auditor_ref<auditor_type> auditor);

  continuation operator()(message_ptr msg,
                          const message_callbacks &emit_message);

protected:
  using audit::with_auditor<auditor_type>::auditor;

private:
  credentials::api_key m_api_key;
  std::string m_model;
  std::string m_voice;
  std::string m_response_format;
};

// Deduction guides for CTAD
text_to_speech(const std::string &, const std::string &,
               const std::string &) -> text_to_speech<audit::null_auditor>;
text_to_speech(const std::string &, const std::string &, const std::string &,
               const std::string &) -> text_to_speech<audit::null_auditor>;

template <typename auditor_type>
text_to_speech<auditor_type>::text_to_speech(
    const std::string &api_key, const std::string &model,
    const std::string &voice, const std::string &response_format,
    audit::auditor_ref<auditor_type> auditor)
    : audit::with_auditor<auditor_type>(auditor), m_api_key(api_key),
      m_model(model), m_voice(voice), m_response_format(response_format) {
  audit::scope audit_scope{this->auditor(), [&] {
                             return "model"_v = model, "voice"_v = voice,
                                    "response_format"_v = response_format;
                           }};
}

template <typename auditor_type>
continuation text_to_speech<auditor_type>::operator()(
    message_ptr msg, const message_callbacks &emit_message) {
  audit::scope audit_scope{this->auditor(), [&] { return "msg"_v = msg; }};
  if (!msg->is<data_source>())
    return emit_message(std::move(msg));
  const data_source &data = msg->get<data_source>();
  std::string data_str = data.string();
  auto auditor_ref = this->auditor();
  std::string content = detail::text_to_speech::post_speech_request(
      detail::text_to_speech::prepare_query(data_str, m_model, m_voice,
                                            m_response_format, auditor_ref),
      m_api_key, auditor_ref);
  return emit_message(
      data_source{std::move(content), file_extension{"." + m_response_format}});
}

} // namespace df0::openrouter::native::inlined

#endif // DF0_OPENROUTER_NATIVE_INLINED_TEXT_TO_SPEECH_HPP
