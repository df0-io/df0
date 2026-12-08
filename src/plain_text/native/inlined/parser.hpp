/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_PLAIN_TEXT_NATIVE_INLINED_PARSER_HPP
#define DF0_PLAIN_TEXT_NATIVE_INLINED_PARSER_HPP

#include "../../../pipeline/element_base.hpp"
#include "df0/plain_text/export.hpp"
#include "../../../audit/auditor_ref.hpp"
#include "../../../audit/with_auditor.hpp"
#include "../../../charset_detector.hpp"
#include "../../../charset_converter.h"
#include "../../../data_source.h"
#include "../../../document_elements.h"
#include "../../../audit/entry.hpp"
#include "../../../audit/scope.hpp"
#include "../../../make_error.h"
#include "../../../nested_exception.h"
#include "../../../serialization_message.h"
#include <concepts>
#include <exception>
#include <optional>
#include <string.h>

namespace df0
{

struct parse_paragraphs { bool v; };
struct parse_lines { bool v; };

namespace plain_text::detail
{

inline const std::vector<mime_type> supported_mime_types =
{
    mime_type{"text/x-asm"},
    mime_type{"text/asp"},
    mime_type{"text/aspdotnet"},
    mime_type{"text/x-basic"},
    mime_type{"text/x-bat"},
    mime_type{"text/x-c"},
    mime_type{"text/x-cmake"},
    mime_type{"text/x-csharp"},
    mime_type{"text/css"},
    mime_type{"text/csv"},
    mime_type{"text/x-d"},
    mime_type{"text/x-fortran"},
    mime_type{"text/x-fsharp"},
    mime_type{"text/x-go"},
    mime_type{"text/x-c++hdr"},
    mime_type{"text/html"},
    mime_type{"text/x-java-source"},
    mime_type{"application/javascript"},
    mime_type{"text/javascript"},
    mime_type{"application/json"},
    mime_type{"text/x-jsp"},
    mime_type{"text/x-lua"},
    mime_type{"text/markdown"},
    mime_type{"text/x-pascal"},
    mime_type{"application/x-httpd-php"},
    mime_type{"text/x-perl"},
    mime_type{"text/x-python"},
    mime_type{"text/x-rsrc"},
    mime_type{"application/rss+xml"},
    mime_type{"application/x-sh"},
    mime_type{"application/x-tcl"},
    mime_type{"text/plain"},
    mime_type{"text/x-vbdotnet"},
    mime_type{"text/x-vbscript"},
    mime_type{"application/xml"},
    mime_type{"text/yaml"}
};

template<typename auditor_type = audit::null_auditor>
std::string sequences_of_printable_characters(
	const std::string& text,
	size_t min_seq_len = 4,
	char seq_delim = '\n',
	audit::auditor_ref<auditor_type> auditor = {})
{
	audit::scope audit_scope{auditor, [&]{ return "min_seq_len"_v = min_seq_len, "seq_delim"_v = seq_delim; }};
	std::string result;
	result.reserve(text.length());
	std::string printable_field;
	printable_field.reserve(text.length());
	size_t printable_count = 0;
	size_t non_printable_count = 0;
	for (auto const& ch: text)
	{
		if (std::isprint(ch))
		{
			printable_field += ch;
			printable_count++;
			non_printable_count = 0;
		}
		else
		{
			if (printable_count >= min_seq_len)
			{
				result += printable_field;
				if (non_printable_count == 0)
					result += seq_delim;
			}
			printable_field.clear();
			printable_count = 0;
			non_printable_count++;
		}
	}
	result += printable_field;
	return result;
}

} // namespace plain_text::detail

namespace plain_text::native::inlined
{

/**
 * @brief Parses plain-text documents into DF-0 document messages.
 *
 * @tparam auditor_type Injected auditor type.
 */
template<typename auditor_type = audit::null_auditor>
class DF0_PLAIN_TEXT_EXPORT parser
    : public pipeline::transformer_element<parser<auditor_type>>,
      private audit::with_auditor<auditor_type>
{
public:
	explicit parser(audit::auditor_ref<auditor_type> auditor);

	/**
	 * @brief Constructs the component with the default stateless auditing policy.
	 *
	 * This overload is available only when the configured auditor is stateless
	 * and therefore default-constructible.
	 *
	 * @tparam stateless_auditor_type Injected auditor type selected by this overload.
	 */
	template<audit::stateless_auditor stateless_auditor_type = auditor_type>
	parser()
		: parser(
		      parse_paragraphs{true},
		      parse_lines{true},
		      audit::auditor_ref<stateless_auditor_type>{})
	{}

	template<audit::stateless_auditor stateless_auditor_type = auditor_type>
	parser(parse_paragraphs parse_paragraphs_arg)
		: parser(
		      parse_paragraphs_arg,
		      parse_lines{true},
		      audit::auditor_ref<stateless_auditor_type>{})
	{}

	template<audit::stateless_auditor stateless_auditor_type = auditor_type>
	parser(
		parse_paragraphs parse_paragraphs_arg,
		parse_lines parse_lines_arg)
		: parser(
		      parse_paragraphs_arg,
		      parse_lines_arg,
		      audit::auditor_ref<stateless_auditor_type>{})
	{}

	explicit parser(
		parse_paragraphs parse_paragraphs_arg,
		parse_lines parse_lines_arg,
		audit::auditor_ref<auditor_type> auditor);

	continuation operator()(message_ptr msg, const message_callbacks& emit_message);

private:
	using audit::with_auditor<auditor_type>::auditor;

	parse_paragraphs m_parse_paragraphs;
	parse_lines m_parse_lines;

	void parse(const data_source& data, const message_callbacks& emit_message);
};

// Deduction guides for CTAD
parser() -> parser<audit::null_auditor>;
parser(parse_paragraphs) -> parser<audit::null_auditor>;
parser(parse_paragraphs, parse_lines) -> parser<audit::null_auditor>;

template<typename auditor_type>
parser<auditor_type>::parser(audit::auditor_ref<auditor_type> auditor)
	: parser(parse_paragraphs{true}, parse_lines{true}, auditor)
{}

template<typename auditor_type>
parser<auditor_type>::parser(
	parse_paragraphs parse_paragraphs_arg,
	parse_lines parse_lines_arg,
	audit::auditor_ref<auditor_type> auditor)
	: audit::with_auditor<auditor_type>{auditor},
	  m_parse_paragraphs{parse_paragraphs_arg},
	  m_parse_lines{parse_lines_arg}
{}

template<typename auditor_type>
void parser<auditor_type>::parse(const data_source& data, const message_callbacks& emit_message)
{
	audit::scope parse_audit_scope{auditor(), [&]{ return "data"_v = data; }};
	std::string text;
	charset_converter* converter = NULL;
	try
	{
		std::string encoding;
		std::string content = data.string();
		std::optional<std::string> detected_encoding = charset_detector{}.detect(content);
		if (!detected_encoding)
		{
			emit_message(DF0_MAKE_ERROR_PTR("Could not detect charset"));
			encoding = "ASCII"; // Assume ASCII as a fallback
			content = plain_text::detail::sequences_of_printable_characters(
				content, 4, '\n', auditor()); // Extract printable sequences
		}
		else
		{
			encoding = *detected_encoding;
			audit::entry(auditor(), [&]{ return "encoding"_v = encoding; });
		}
		if (encoding != "utf-8" && encoding != "UTF-8")
		{
			audit::scope converter_audit_scope{auditor(), [&]{ return "encoding"_v = encoding; }};
			try
			{
				converter = new charset_converter(encoding, "UTF-8");
			}
			catch (std::exception&)
			{
				emit_message(make_nested_ptr(std::current_exception(), DF0_MAKE_ERROR("Cannot convert text to UTF-8", encoding)));
				if (converter)
					delete converter;
				converter = NULL;
			}
		}
		if (converter)
		{
			audit::scope converter_success_audit_scope{auditor(), audit::no_context};
			text = converter->convert(content);
			delete converter;
			converter = NULL;
		}
		else
			text = content;
	}
	catch (const std::exception& e)
	{
		if (converter)
			delete converter;
		converter = NULL;
		std::throw_with_nested(DF0_MAKE_ERROR("Error converting text to UTF-8"));
	}
	bool parse_paragraphs_enabled = m_parse_paragraphs.v;
	bool parse_lines_enabled = m_parse_lines.v;
	emit_message(document::document{});
	if (parse_lines_enabled || parse_paragraphs_enabled)
	{
		std::string::size_type curr_pos = 0;
		enum { outside_paragraph, empty_paragraph, filled_paragraph } paragraph_state = outside_paragraph;
		std::string last_eol = "";
		for (;;)
		{
			std::string::size_type eol_pos = text.find_first_of("\r\n", curr_pos);
			std::string eol = (eol_pos == std::string::npos ? std::string{""} : text.substr(eol_pos, 1));
			if (eol == "\r" && eol_pos + 1 < text.size() && text[eol_pos + 1] == '\n')
				eol += '\n';
			std::string line = text.substr(curr_pos, eol_pos - curr_pos);
			if (parse_paragraphs_enabled)
			{
				if (paragraph_state == outside_paragraph)
				{
					emit_message(document::paragraph{});
					paragraph_state = empty_paragraph;
				}
				if (line.empty())
				{
					emit_message(document::close_paragraph{});
					paragraph_state = outside_paragraph;
				}
				else
				{
					if (paragraph_state == filled_paragraph)
					{
						if (parse_lines_enabled)
							emit_message(document::break_line{});
						else
							emit_message(document::text{.text = last_eol});
					}
					emit_message(document::text{.text = line});
					paragraph_state = filled_paragraph;
				}
			}
			else
			{
				if (!line.empty())
					emit_message(document::text{.text = line});
				if (!eol.empty())
				{
					if (parse_lines_enabled)
						emit_message(document::break_line{});
					else
						emit_message(document::text{.text = eol});
				}
			}
			if (eol.empty())
				break;
			curr_pos = eol_pos + eol.size();
			last_eol = eol;
		}
		if (parse_paragraphs_enabled && paragraph_state != outside_paragraph)
			emit_message(document::close_paragraph{});
	}
	else
		emit_message(document::text{.text = text});
	emit_message(document::close_document{});
}

template<typename auditor_type>
continuation parser<auditor_type>::operator()(message_ptr msg, const message_callbacks& emit_message)
{
  audit::scope audit_scope{auditor(), [&]{ return "msg"_v = msg; }};

  if (!msg->is<data_source>())
    return emit_message(std::move(msg));

  auto& data = msg->get<data_source>();
  data.assert_not_encrypted();

  if (!data.has_highest_confidence_mime_type_in(plain_text::detail::supported_mime_types))
    return emit_message(std::move(msg));

  try
  {
      parse(data, emit_message);
  }
  catch (const std::exception& e)
  {
    std::throw_with_nested(DF0_MAKE_ERROR("Parsing failed"));
  }
  return continuation::proceed;
}

extern template class DF0_PLAIN_TEXT_EXPORT parser<df0::audit::null_auditor>;

} // namespace plain_text::native::inlined

} // namespace df0

#endif // DF0_PLAIN_TEXT_NATIVE_INLINED_PARSER_HPP
