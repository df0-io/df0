/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OPENROUTER_NATIVE_INLINED_TRANSCRIBE_HPP
#define DF0_OPENROUTER_NATIVE_INLINED_TRANSCRIBE_HPP

#include "../../../audit/auditor_ref.hpp"
#include "../../../audit/entry.hpp"
#include "../../../audit/scope.hpp"
#include "../../../audit/sensitive_tag.hpp"
#include "../../../audit/with_auditor.hpp"
#include "../../../base64.h"
#include "../../../credentials.h"
#include "../../../data_source.h"
#include "../../../document_elements.h"
#include "../../../error_tags.h"
#include "../../../json/value.hpp"
#include "../../../make_error.h"
#include "../../../named.h"
#include "../../../pipeline/element_base.hpp"
#include "../../../pipeline/input_element.hpp"
#include "../../../pipeline/output_element.hpp"
#include "../../../post.h"
#include "../../../serialization_credentials.h" // IWYU pragma: keep
#include "api_error.hpp"
#include <exception>
#include <map>
#include <sstream>
#include <string>

namespace df0::audit {
class json_stream_auditor;
}

namespace df0::openrouter::native::inlined {

namespace detail::transcribe {

inline std::string audio_format(const data_source &data) {
  static const std::map<std::string, std::string> by_extension{
      {".wav", "wav"}, {".mp3", "mp3"}, {".flac", "flac"}, {".m4a", "m4a"},
      {".ogg", "ogg"}, {".oga", "ogg"}, {".webm", "webm"}, {".aac", "aac"}};
  static const std::map<std::string, std::string> by_mime{
      {"audio/wav", "wav"},     {"audio/wave", "wav"},  {"audio/x-wav", "wav"},
      {"audio/mpeg", "mp3"},    {"audio/mp3", "mp3"},   {"audio/flac", "flac"},
      {"audio/x-flac", "flac"}, {"audio/mp4", "m4a"},   {"audio/x-m4a", "m4a"},
      {"audio/ogg", "ogg"},     {"audio/webm", "webm"}, {"audio/aac", "aac"}};
  if (auto ext = data.file_extension())
    if (auto it = by_extension.find(ext->string()); it != by_extension.end())
      return it->second;
  if (auto mt = data.highest_confidence_mime_type())
    if (auto it = by_mime.find(mt->v); it != by_mime.end())
      return it->second;
  throw DF0_MAKE_ERROR("Unable to determine audio format for OpenRouter "
                       "transcription (unknown file extension and MIME type)",
                       errors::uninterpretable_data{});
}

template <typename auditor_type>
std::string prepare_query(const std::string &model, const std::string &language,
                          const std::string &format,
                          const std::string &audio_base64,
                          audit::auditor_ref<auditor_type> auditor) {
  // The audio payload is never audited, only its size.
  audit::scope audit_scope{auditor, [&] {
                             return "model"_v = model, "language"_v = language,
                                    "format"_v = format,
                                    "audio_base64_size"_v = audio_base64.size();
                           }};
  using namespace df0::json;

  object query = {
      {"model", model},
      {"input_audio", object{{"data", audio_base64}, {"format", format}}}};
  if (!language.empty())
    query["language"] = language;

  return df0::json::serialize(query);
}

template <typename auditor_type>
std::string post_request(const std::string &query,
                         const credentials::api_key &api_key,
                         audit::auditor_ref<auditor_type> auditor) {
  audit::scope audit_scope{auditor,
                           [&] { return "query_size"_v = query.size(); }};
  std::ostringstream response_stream{};
  try {
    data_source{query, mime_type{"application/json"}, confidence::highest} |
        http::post<auditor_type>(
            "https://openrouter.ai/api/v1/audio/transcriptions",
            api_key.reveal(), http::ssl_verify_peer{true}, auditor) |
        response_stream;
  } catch (const std::exception &e) {
    audit::entry(
        auditor, [&] { return "http_error"_v = errors::diagnostic_message(e); },
        audit::sensitive{});
    throw DF0_MAKE_ERROR("Error during transcription", query.size());
  }
  return response_stream.str();
}

template <typename auditor_type>
std::string parse_response(const std::string &response,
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

  if (!response_obj.contains("text") || !response_obj.at("text").is_string())
    throw DF0_MAKE_ERROR("OpenRouter transcription response has no text");
  return response_obj.at("text").as_string();
}

} // namespace detail::transcribe

/**
 * @brief Speech-to-text via OpenRouter. Emits document::document,
 * document::text, document::close_document.
 */
template <typename auditor_type = audit::null_auditor>
class transcribe
    : public pipeline::transformer_element<transcribe<auditor_type>>,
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
   * @param model OpenRouter transcription model slug (required), e.g.
   * "openai/whisper-large-v3".
   * @param language Optional ISO-639-1 code (e.g. "en"); empty = auto-detect.
   */
  template <audit::stateless_auditor stateless_auditor_type = auditor_type>
  transcribe(const std::string &api_key, const std::string &model,
             const std::string &language = "")
      : transcribe(api_key, model, language,
                   audit::auditor_ref<stateless_auditor_type>{}) {}

  transcribe(const std::string &api_key, const std::string &model,
             const std::string &language,
             audit::auditor_ref<auditor_type> auditor);

  /**
   * @brief Executes transform operation for given node data.
   * @see df0::message_ptr
   * @param msg
   * @param emit_message
   */
  continuation operator()(message_ptr msg,
                          const message_callbacks &emit_message);

protected:
  using audit::with_auditor<auditor_type>::auditor;

private:
  credentials::api_key m_api_key;
  std::string m_model;
  std::string m_language;
};

// Deduction guides for CTAD
transcribe(const std::string &,
           const std::string &) -> transcribe<audit::null_auditor>;
transcribe(const std::string &, const std::string &,
           const std::string &) -> transcribe<audit::null_auditor>;

template <typename auditor_type>
transcribe<auditor_type>::transcribe(const std::string &api_key,
                                     const std::string &model,
                                     const std::string &language,
                                     audit::auditor_ref<auditor_type> auditor)
    : audit::with_auditor<auditor_type>(auditor), m_api_key(api_key),
      m_model(model), m_language(language) {
  audit::scope audit_scope{this->auditor(), [&] {
                             return "model"_v = model, "language"_v = language;
                           }};
}

template <typename auditor_type>
continuation
transcribe<auditor_type>::operator()(message_ptr msg,
                                     const message_callbacks &emit_message) {
  audit::scope audit_scope{this->auditor(), audit::no_context};
  if (!msg->is<data_source>())
    return emit_message(std::move(msg));
  audit::entry(this->auditor(), audit::no_context);
  const data_source &data = msg->get<data_source>();
  auto auditor_ref = this->auditor();

  std::string text = detail::transcribe::parse_response(
      detail::transcribe::post_request(
          detail::transcribe::prepare_query(
              m_model, m_language, detail::transcribe::audio_format(data),
              base64::encode(data.span()), auditor_ref),
          m_api_key, auditor_ref),
      auditor_ref);

  auto cont = emit_message(document::document{});
  if (cont == continuation::stop)
    return cont;
  cont = emit_message(document::text{text});
  if (cont == continuation::stop)
    return cont;
  return emit_message(document::close_document{});
}

} // namespace df0::openrouter::native::inlined

#endif // DF0_OPENROUTER_NATIVE_INLINED_TRANSCRIBE_HPP
