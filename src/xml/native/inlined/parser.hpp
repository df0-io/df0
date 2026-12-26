/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_XML_NATIVE_INLINED_PARSER_HPP
#define DF0_XML_NATIVE_INLINED_PARSER_HPP

#include "../../../safety_policy.h"
#include "../../../audit.hpp"
#include "../../../audit/entry.hpp"
#include "../../../audit/scope.hpp"
#include "../../../data_source.h"
#include "../../../document_elements.h"
#include "../../../make_error.h"
#include "../../../named.h"
#include "../../../pipeline/element_base.hpp"
#include "../../../serialization_message.h" // IWYU pragma: keep
#include "../../../xml_children.h"
#include "../../../xml_root_element.h"
#include "../../reader.h"
#include <concepts>
#include <exception>
#include <string>
#include <string_view>
#include <vector>

namespace df0
{

namespace xml::detail
{

inline const std::vector<mime_type> supported_xml_mime_types = {
	mime_type{"application/xml"},
	mime_type{"text/xml"}
};

template<safety_policy safety_level, typename auditor_type>
void parse_xml_data_into_messages(
	audit::auditor_ref<auditor_type> auditor,
	const message_callbacks& emit_message,
	xml::children_view<safety_level, auditor_type> view);

template<safety_policy safety_level, typename auditor_type>
void parse_xml_node_into_messages(
	audit::auditor_ref<auditor_type> auditor,
	const message_callbacks& emit_message,
	xml::node_ref<safety_level> node)
{
	audit::scope audit_scope{auditor, audit::no_context};

	const std::string_view tag_name = node.name();
	const std::string_view full_tag_name = node.full_name();

	if (tag_name == "#text")
	{
		const std::string_view text = node.content();
		if (!text.empty())
			emit_message(document::text{std::string{text}});
		return;
	}

	if (tag_name == "style" ||
		full_tag_name == "o:DocumentProperties" ||
		full_tag_name == "o:CustomDocumentProperties" ||
		full_tag_name == "w:binData")
	{
		return;
	}

	if (full_tag_name == "w:p")
		emit_message(document::paragraph{});

	parse_xml_data_into_messages(
		auditor,
		emit_message,
		children(node, auditor));

	if (full_tag_name == "w:p")
		emit_message(document::close_paragraph{});
	else if (full_tag_name == "w:tab")
		emit_message(document::text{"\t"});
}

template<safety_policy safety_level, typename auditor_type>
void parse_xml_data_into_messages(
	audit::auditor_ref<auditor_type> auditor,
	const message_callbacks& emit_message,
	xml::children_view<safety_level, auditor_type> view)
{
	audit::scope audit_scope{auditor, audit::no_context};

	for (auto node: view)
		parse_xml_node_into_messages(auditor, emit_message, node);
}

} // namespace xml::detail

namespace xml::native::inlined
{

/**
 * @brief A parser for generic XML documents.
 * @tparam safety_level The safety policy to use.
 * @tparam auditor_type The injected auditor type.
 */
template <safety_policy safety_level = default_safety_level,
          typename auditor_type = audit::null_auditor>
class parser
    : public pipeline::transformer_element<parser<safety_level, auditor_type>>,
      private audit::with_auditor<auditor_type>
{
    using audit::with_auditor<auditor_type>::auditor;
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

template <safety_policy safety_level, typename auditor_type>
parser<safety_level, auditor_type>::parser(
	audit::auditor_ref<auditor_type> auditor)
	: audit::with_auditor<auditor_type>(auditor)
{}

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

	if (!data.has_highest_confidence_mime_type_in(xml::detail::supported_xml_mime_types))
		return emit_message(std::move(msg));

	audit::entry(auditor(), audit::no_context);
	try
	{
		emit_message(document::document{});
		xml::reader<safety_level> reader(data.string_view());
		auto root = xml::root_element(reader);
		xml::detail::parse_xml_node_into_messages(
			auditor(), emit_message, root);

		// Consume the remainder so strict mode rejects trailing text,
		// a second root, or malformed EOF.
		while (reader.read_next())
		{
		}

		emit_message(document::close_document{});
	}
	catch (const std::exception& e)
	{
		std::throw_with_nested(DF0_MAKE_ERROR("XML parsing failed"));
	}
	return continuation::proceed;
}

} // namespace xml::native::inlined

} // namespace df0

#endif // DF0_XML_NATIVE_INLINED_PARSER_HPP
