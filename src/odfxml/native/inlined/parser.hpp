/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ODFXML_NATIVE_INLINED_PARSER_HPP
#define DF0_ODFXML_NATIVE_INLINED_PARSER_HPP

#include "audit.hpp"
#include "audit/entry.hpp"
#include "audit/scope.hpp"
#include "common_xml_document_parser.h"
#include "data_source.h"
#include "document_elements.h"
#include "make_error.h"
#include "message.h"
#include "nested_exception.h"
#include "odf_ooxml_export.h"
#include "safety_policy.h"
#include "serialization_message.h" // IWYU pragma: keep
#include <concepts>
#include <exception>

namespace df0
{

namespace odfxml::detail
{

inline const std::vector<mime_type>& odfxml_supported_mime_types()
{
    static const std::vector<mime_type> value =
    {
        mime_type{"application/vnd.oasis.opendocument.text-flat-xml"},
        mime_type{"application/vnd.oasis.opendocument.spreadsheet-flat-xml"},
        mime_type{"application/vnd.oasis.opendocument.presentation-flat-xml"},
        mime_type{"application/vnd.oasis.opendocument.graphics-flat-xml"}
    };

    return value;
}

} // namespace odfxml::detail

namespace odfxml::native::inlined
{

/**
 * @brief A parser for flat ODF XML documents.
 * @tparam safety_level The safety policy to use.
 * @tparam auditor_type The injected auditor type.
 */
template <safety_policy safety_level = default_safety_level,
          typename auditor_type = audit::null_auditor>
class DF0_ODF_OOXML_EXPORT parser
    : public common_xml_document_parser<safety_level, auditor_type>,
      public pipeline::transformer_element<parser<safety_level, auditor_type>>
{
	private:
		using base_type = common_xml_document_parser<safety_level, auditor_type>;

		using base_type::registerODFOOXMLCommandHandler;
		using base_type::auditor;
		using base_type::parseXmlChildren;
		using base_type::extractText;
		using base_type::parseODFMetadata;
		using base_type::set_blanks;
		using base_type::disableText;
		using base_type::blanks;
		using scoped_context_stack_push = typename base_type::scoped_context_stack_push;

		void parse(const data_source& data, xml_parse_mode mode, const message_callbacks& emit_message);
		attributes::metadata extract_metadata(std::string_view xml_content) const;

		void onODFBody(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
		                       const zip_reader* zipfile, std::string& text,
		                       bool& children_processed, std::string& level_suffix, bool first_on_level);
		void onODFObject(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
		                       zip_reader* zipfile, std::string& text,
		                       bool& children_processed, std::string& level_suffix, bool first_on_level);
		void onODFBinaryData(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
		                       const zip_reader* zipfile, std::string& text,
		                       bool& children_processed, std::string& level_suffix, bool first_on_level);

	protected:
		auto create_base_context_guard(const message_callbacks& emit_message)
		{
			return scoped_context_stack_push{*this, emit_message};
		}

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
		parser()
			: parser(audit::auditor_ref<stateless_auditor_type>{})
		{}

		explicit parser(audit::auditor_ref<auditor_type> auditor);
		/**
		 * @brief Processes a message in the parsing chain.
		 * @return The continuation status.
		 */
		continuation operator()(message_ptr msg, const message_callbacks& emit_message);
};

// Deduction guide for CTAD
parser() -> parser<default_safety_level, audit::null_auditor>;

template <safety_policy safety_level, typename auditor_type>
parser<safety_level, auditor_type>::parser(audit::auditor_ref<auditor_type> auditor)
	: common_xml_document_parser<safety_level, auditor_type>(auditor)
{
	registerODFOOXMLCommandHandler("body", [this](xml::node_ref<safety_level>& xml_node, xml_parse_mode mode, zip_reader* zipfile, std::string& text, bool& children_processed, std::string& level_suffix, bool first_on_level)
	{
		onODFBody(xml_node, mode, zipfile, text, children_processed, level_suffix, first_on_level);
	});
	registerODFOOXMLCommandHandler("object", [this](xml::node_ref<safety_level>& xml_node, xml_parse_mode mode, zip_reader* zipfile, std::string& text, bool& children_processed, std::string& level_suffix, bool first_on_level)
	{
		onODFObject(xml_node, mode, zipfile, text, children_processed, level_suffix, first_on_level);
	});
	registerODFOOXMLCommandHandler("binary-data", [this](xml::node_ref<safety_level>& xml_node, xml_parse_mode mode, zip_reader* zipfile, std::string& text, bool& children_processed, std::string& level_suffix, bool first_on_level)
	{
		onODFBinaryData(xml_node, mode, zipfile, text, children_processed, level_suffix, first_on_level);
	});
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::onODFBody(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	const zip_reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	// warning TODO: Unfortunately, in common_xml_document_parser we are not checking full names for xml tags.\
	Thats a problem, since we can have table:body, office:body etc. What if more xml tags are not handled correctly?
	if (xml_node.full_name() != "office:body")
	{
		audit::entry(auditor(), audit::no_context);
		return;
	}
	//we are inside body, we can disable adding text nodes
	disableText(false);
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::onODFObject(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip_reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	disableText(true);
	text += parseXmlChildren(xml_node, mode, zipfile);
	disableText(false);
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::onODFBinaryData(
	xml::node_ref<safety_level>&, xml_parse_mode,
	const zip_reader*, std::string&,
	bool& children_processed, std::string&, bool)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	children_processed = true;
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::parse(
	const data_source& data, xml_parse_mode mode, const message_callbacks& emit_message)
{
	audit::scope audit_scope{auditor(), [&]{ return "mode"_v = mode; }};
	std::string_view xml_content = data.string_view();
	auto base_context_guard = create_base_context_guard(emit_message);

	emit_message(document::document
		{
			.metadata = [this, xml_content]()
			{
				return extract_metadata(xml_content);
			}
		});

	//according to the ODF specification, we must skip blank nodes. Otherwise output from flat xml will be messed up.
	set_blanks(xml::reader_blanks::ignore);
	//in the beginning of xml stream, there are some options which we do not want to parse
	disableText(true);
	try
	{
		std::string text;
		extractText(xml_content, mode, nullptr, text);
	}
	catch (const std::exception&)
	{
		std::throw_with_nested(DF0_MAKE_ERROR("Extracting text failed"));
	}
	emit_message(document::close_document{});
}

template <safety_policy safety_level, typename auditor_type>
attributes::metadata parser<safety_level, auditor_type>::extract_metadata(std::string_view xml_content) const
{
	audit::scope audit_scope{auditor(), audit::no_context};
	attributes::metadata metadata;

	parseODFMetadata(xml_content, metadata);
	if (!metadata.page_count)
	{
		// If we are processing ODP use slide count as page count
		// If we are processing ODG extract page count the same way
		if (xml_content.find("<office:presentation") != std::string::npos ||
			xml_content.find("<office:drawing") != std::string::npos)
		{
			int page_count = 0;
			std::string page_str = "<draw:page ";
			for (size_t pos = xml_content.find(page_str); pos != std::string::npos;
					pos = xml_content.find(page_str, pos + page_str.length()))
				page_count++;
			metadata.page_count = page_count;
		}
	}
	return metadata;
}

template <safety_policy safety_level, typename auditor_type>
continuation parser<safety_level, auditor_type>::operator()(
    message_ptr msg,
    const message_callbacks& emit_message)
{
    audit::scope audit_scope{auditor(), [&]{ return "msg"_v = msg; }};

    if (!msg->is<data_source>())
        return emit_message(std::move(msg));

    auto& data = msg->get<data_source>();
    data.assert_not_encrypted();

    if (!data.has_highest_confidence_mime_type_in(odfxml::detail::odfxml_supported_mime_types()))
        return emit_message(std::move(msg));

    audit::entry(auditor(), audit::no_context);

    try
    {
        parse(data, xml_parse_mode::PARSE_XML, emit_message);
    }
    catch (const std::exception&)
    {
        std::throw_with_nested(DF0_MAKE_ERROR("ODF Flat XML parsing failed"));
    }

    return continuation::proceed;
}

extern template class DF0_ODF_OOXML_EXPORT parser<strict, audit::null_auditor>;
extern template class DF0_ODF_OOXML_EXPORT parser<relaxed, audit::null_auditor>;

} // namespace odfxml::native::inlined

} // namespace df0

#endif // DF0_ODFXML_NATIVE_INLINED_PARSER_HPP
