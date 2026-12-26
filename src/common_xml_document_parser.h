/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_COMMON_XML_PARSER_H
#define DF0_COMMON_XML_PARSER_H

#include "attributes.h"
#include "audit.hpp"
#include "pipeline/element_base.hpp"
#include "xml_children.h"
#include "xml/reader.h"
#include "zip/reader.hpp"
#include "xml_root_element.h"
#include "xml_attributes.h"
#include "text_formatting.h"
#include "document_elements.h"
#include "audit/entry.hpp"
#include "audit/scope.hpp"
#include "make_error.h"
#include "nested_exception.h"
#include "convert_chrono.h"
#include "convert_numeric.h"
#include <algorithm>
#include <concepts>
#include <exception>
#include <functional>
#include <map>
#include <stack>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace df0
{
	class Metadata;

enum xml_parse_mode { PARSE_XML, FIX_XML, STRIP_XML };

template <safety_policy safety_level, typename auditor_type>
class common_xml_document_parser;

namespace detail
{

template <safety_policy safety_level, typename auditor_type>
struct common_xml_parser_context
{
	const message_callbacks& emit_message;
	bool is_bold = false;
	bool is_italic = false;
	bool is_underline = false;
	bool space_preserve = false;
	bool stop_emit_signals = false;
	size_t m_list_depth = 0;

	using parser_type = common_xml_document_parser<safety_level, auditor_type>;

	std::map<std::string, typename parser_type::ListStyleVector> m_list_styles;
	std::map<int, typename parser_type::comment> m_comments;
	std::map<std::string, typename parser_type::relationship> m_relationships;
	std::vector<typename parser_type::shared_string> m_shared_strings;
	bool m_disabled_text = false;
};

} // namespace detail

/**
 * @brief Base class for XML-based document parsers (ODF, OOXML, etc.).
 * 
 * This class is inherited by specific parsers (e.g., odf_ooxml_parser, odfxml_parser).
 * It allows registering handlers for specific XML tags.
 * 
 * @tparam safety_level The safety policy used for XML parsing operations.
 * @sa xml::reader
 * @sa @ref xml_parsing_example.cpp "XML parsing example"
 */
template <safety_policy safety_level = default_safety_level,
          typename auditor_type = audit::null_auditor>
class common_xml_document_parser
    : private audit::with_auditor<auditor_type>
{
	protected:
		using audit::with_auditor<auditor_type>::auditor;

	//public interface for derived classes (and its components)
	public:
		/// Enum for list styles (e.g., numbered or bulleted).
		enum odfooxml_list_style
		{
			number,
			bullet
		};

		/// Represents a comment with author, time, and text.
		struct comment
		{
			std::string m_author;
			std::string m_time;
			std::string m_text;
			comment() {}
			/**
			 * @brief Constructs a Comment.
			 * @param author The author of the comment.
			 * @param time The timestamp of the comment.
			 * @param text The content of the comment.
			 */
			comment(const std::string& author, const std::string& time, const std::string& text)
				: m_author(author), m_time(time), m_text(text) {}
		};

		/// Represents a relationship, typically for hyperlinks or embedded objects.
		struct relationship
		{
			std::string m_target;
		};

		/// Represents a shared string, a common optimization in OOXML formats.
		struct shared_string
		{
			std::string m_text;
		};

		/// Type alias for a vector of list styles.
		typedef std::vector<odfooxml_list_style> ListStyleVector;
		/// Type alias for a map of list style names to their definitions.
		using ListStyleMap = std::map<std::string, common_xml_document_parser<safety_level, auditor_type>::ListStyleVector>;
		/// Type alias for a map of comment IDs to Comment objects.
		using CommentMap = std::map<int, common_xml_document_parser<safety_level, auditor_type>::comment>;
		/// Type alias for a map of relationship IDs to Relationship objects.
		using RelationshipMap = std::map<std::string, common_xml_document_parser<safety_level, auditor_type>::relationship>;
		/// Type alias for a vector of shared strings.
		using SharedStringVector = std::vector<shared_string>;

		/**
		 * @brief Defines the function signature for an XML tag command handler.
		 */
		using CommandHandler = void (*)(
		    common_xml_document_parser* self,
		    xml::node_ref<safety_level>& xml_node,
		    xml_parse_mode mode,
		    zip::reader* zipfile,
		    std::string& text,
		    bool& children_processed,
		    std::string& level_suffix,
		    bool first_on_level);

		/**
		 * @brief Registers a handler for a specific XML tag.
		 * 
		 * Derived classes can use this to add or override behavior for specific XML tags.
		 * 
		 * @param xml_tag The XML tag name to handle.
		 * @param handler The function to execute when the tag is encountered.
		 */
		void registerODFOOXMLCommandHandler(const std::string& xml_tag, const CommandHandler& handler);

		/**
		 * @brief Parses XML data from a view of nodes.
		 * 
		 * Iterates through the provided XML nodes and executes registered command handlers.
		 * 
		 * @param xml_nodes The view of XML nodes to parse.
		 * @param mode The parsing mode (e.g., PARSE_XML, STRIP_XML).
		 * @param zipfile Pointer to the zip_reader if the XML is part of a zipped archive (e.g., DOCX, ODT).
		 * @return The extracted text content.
		 */
		std::string parseXmlData(xml::children_view<safety_level, auditor_type> xml_nodes, xml_parse_mode mode, zip::reader* zipfile);

		/**
		 * @brief Parses the children of a given XML node.
		 * 
		 * @param xml_node The parent node whose children will be parsed.
		 * @param mode The parsing mode.
		 * @param zipfile Pointer to the zip_reader if applicable.
		 * @return The extracted text content from the children.
		 */
		std::string parseXmlChildren(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode, zip::reader* zipfile);

		/**
		 * @brief Extracts text from raw XML content.
		 * 
		 * This is a high-level function that initializes the XML reader and calls parseXmlData.
		 * 
		 * @param xml_contents The raw XML string.
		 * @param mode The parsing mode.
		 * @param zipfile Pointer to the zip_reader if applicable.
		 * @param text Output parameter where the extracted text will be appended.
		 */
		void extractText(std::string_view xml_contents, xml_parse_mode mode, zip::reader* zipfile, std::string& text);

		/**
		 * @brief Parses ODF metadata from XML content.
		 * @param xml_content The raw XML content of the metadata file.
		 * @param metadata The structure to populate with parsed metadata.
		 */
		void parseODFMetadata(std::string_view xml_content, attributes::metadata& metadata) const;

		/**
		 * @brief Formats a comment for output.
		 * @param author The author of the comment.
		 * @param time The timestamp of the comment.
		 * @param text The content of the comment.
		 * @return The formatted comment string.
		 */
		const std::string formatComment(const std::string& author, const std::string& time, const std::string& text);

		/// Returns the current nesting depth of lists.
		size_t& getListDepth();

		/// Gets the map of list styles.
		ListStyleMap& getListStyles();

		/// Gets the map of comments.
		CommentMap& getComments();

		/// Gets the map of relationships.
		RelationshipMap& getRelationships();

		/// Gets the vector of shared strings.
		SharedStringVector& getSharedStrings();

		/// Checks if text extraction is currently disabled.
		bool disabledText() const;

		/// Gets the current blank node handling policy.
		xml::reader_blanks blanks() const;

		/// Enables or disables text extraction.
		void disableText(bool disable);

		/// Sets the blank node handling policy for the XML reader.
		void set_blanks(xml::reader_blanks blanks);

		/// Controls whether signal emission (callbacks) is active.
		void activeEmittingSignals(bool flag);

	//public interface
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
		common_xml_document_parser()
			: common_xml_document_parser(audit::auditor_ref<stateless_auditor_type>{})
		{}

		explicit common_xml_document_parser(audit::auditor_ref<auditor_type> auditor);

		common_xml_document_parser(const common_xml_document_parser&) = delete;
		common_xml_document_parser& operator=(const common_xml_document_parser&) = delete;
		common_xml_document_parser(common_xml_document_parser&&) noexcept = default;
		common_xml_document_parser& operator=(common_xml_document_parser&&) = delete;

	protected:
		/**
		 * @brief Helper class to manage the context stack scope.
		 * Pushes a new context on construction and pops it on destruction.
		 */
		class scoped_context_stack_push
		{
		public:
			/**
			 * @brief Constructs the helper and pushes a new context onto the parser's stack.
			 * @param parser The parser instance.
			 * @param emit_message The message callbacks for the new context.
			 */
			scoped_context_stack_push(common_xml_document_parser& parser, const message_callbacks& emit_message);
			/// Destructor that pops the context from the parser's stack.
			~scoped_context_stack_push();
		private:
			common_xml_document_parser& m_parser;
		};

private:
	std::map<std::string, CommandHandler> m_command_handlers;
	xml::reader_blanks m_blanks = xml::reader_blanks::keep;
	std::stack<detail::common_xml_parser_context<safety_level, auditor_type>> m_context_stack;

	template <auto Member>
	static void invoke_member(
		common_xml_document_parser* self,
		xml::node_ref<safety_level>& xml_node,
		xml_parse_mode mode,
		zip::reader* zipfile,
		std::string& text,
		bool& children_processed,
		std::string& level_suffix,
		bool first_on_level)
	{
		(self->*Member)(xml_node, mode, zipfile, text,
		                children_processed, level_suffix, first_on_level);
	}

protected:
	template <typename Derived, auto Handler>
	void register_derived_command_handler(const std::string& xml_tag)
	{
		m_command_handlers[xml_tag] =
			[](common_xml_document_parser* self,
			   xml::node_ref<safety_level>& xml_node,
			   xml_parse_mode mode,
			   zip::reader* zipfile,
			   std::string& text,
			   bool& children_processed,
			   std::string& level_suffix,
			   bool first_on_level)
			{
				auto* derived = static_cast<Derived*>(self);
				(derived->*Handler)(xml_node, mode, zipfile, text,
				                    children_processed, level_suffix,
				                    first_on_level);
			};
	}

private:
	template <typename T>
	continuation emit_message_impl(T&& object) const;

	void reset_format();

	void onpPr(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	           zip::reader* zipfile, std::string& text,
	           bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onR(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	         zip::reader* zipfile, std::string& text,
	         bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onrPr(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	           zip::reader* zipfile, std::string& text,
	           bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onODFOOXMLPara(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                    zip::reader* zipfile, std::string& text,
	                    bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onODFOOXMLText(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                    zip::reader* zipfile, std::string& text,
	                    bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onODFOOXMLTable(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                     zip::reader* zipfile, std::string& text,
	                     bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onODFOOXMLTableRow(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                        zip::reader* zipfile, std::string& text,
	                        bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onODFOOXMLTableCell(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                         zip::reader* zipfile, std::string& text,
	                         bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onODFOOXMLTextTag(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                       zip::reader* zipfile, std::string& text,
	                       bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onODFOOXMLBold(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                    zip::reader* zipfile, std::string& text,
	                    bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onODFOOXMLItalic(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                      zip::reader* zipfile, std::string& text,
	                      bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onODFOOXMLUnderline(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                         zip::reader* zipfile, std::string& text,
	                         bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onUnregisteredCommand(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                           zip::reader* zipfile, std::string& text,
	                           bool& children_processed, std::string& level_suffix, bool first_on_level);

	void executeCommand(const std::string& command, xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                    zip::reader* zipfile, std::string& text,
	                    bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onODFText(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	               zip::reader* zipfile, std::string& text,
	               bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onODFOOXMLTab(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                   zip::reader* zipfile, std::string& text,
	                   bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onODFOOXMLSpace(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                     zip::reader* zipfile, std::string& text,
	                     bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onODFUrl(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	              zip::reader* zipfile, std::string& text,
	              bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onODFOOXMLListStyle(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                         zip::reader* zipfile, std::string& text,
	                         bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onODFOOXMLList(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                    zip::reader* zipfile, std::string& text,
	                    bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onODFAnnotation(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                     zip::reader* zipfile, std::string& text,
	                     bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onODFLineBreak(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                    zip::reader* zipfile, std::string& text,
	                    bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onODFHeading(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                  zip::reader* zipfile, std::string& text,
	                  bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onODFObject(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                 zip::reader* zipfile, std::string& text,
	                 bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onOOXMLFldData(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                    zip::reader* zipfile, std::string& text,
	                    bool& children_processed, std::string& level_suffix, bool first_on_level);
};

// Deduction guide for CTAD
common_xml_document_parser() -> common_xml_document_parser<default_safety_level, audit::null_auditor>;

template <safety_policy safety_level, typename auditor_type>
common_xml_document_parser<safety_level, auditor_type>::common_xml_document_parser(
	audit::auditor_ref<auditor_type> auditor)
	: audit::with_auditor<auditor_type>{auditor}
{
	m_command_handlers["#text"] = &invoke_member<&common_xml_document_parser::onODFOOXMLText>;
	m_command_handlers["b"] = &invoke_member<&common_xml_document_parser::onODFOOXMLBold>;
	m_command_handlers["i"] = &invoke_member<&common_xml_document_parser::onODFOOXMLItalic>;
	m_command_handlers["u"] = &invoke_member<&common_xml_document_parser::onODFOOXMLUnderline>;
	m_command_handlers["p"] = &invoke_member<&common_xml_document_parser::onODFOOXMLPara>;
	m_command_handlers["rPr"] = &invoke_member<&common_xml_document_parser::onrPr>;
	m_command_handlers["pPr"] = &invoke_member<&common_xml_document_parser::onpPr>;
	m_command_handlers["r"] = &invoke_member<&common_xml_document_parser::onR>;
	m_command_handlers["tbl"] = &invoke_member<&common_xml_document_parser::onODFOOXMLTable>;
	m_command_handlers["tr"] = &invoke_member<&common_xml_document_parser::onODFOOXMLTableRow>;
	m_command_handlers["tc"] = &invoke_member<&common_xml_document_parser::onODFOOXMLTableCell>;
	m_command_handlers["t"] = &invoke_member<&common_xml_document_parser::onODFOOXMLTextTag>;
	m_command_handlers["text"] = &invoke_member<&common_xml_document_parser::onODFText>;
	m_command_handlers["tab"] = &invoke_member<&common_xml_document_parser::onODFOOXMLTab>;
	m_command_handlers["space"] = &invoke_member<&common_xml_document_parser::onODFOOXMLSpace>;
	m_command_handlers["s"] = &invoke_member<&common_xml_document_parser::onODFOOXMLSpace>;
	m_command_handlers["a"] = &invoke_member<&common_xml_document_parser::onODFUrl>;
	m_command_handlers["list-style"] = &invoke_member<&common_xml_document_parser::onODFOOXMLListStyle>;
	m_command_handlers["list"] = &invoke_member<&common_xml_document_parser::onODFOOXMLList>;
	m_command_handlers["table"] = &invoke_member<&common_xml_document_parser::onODFOOXMLTable>;
	m_command_handlers["table-row"] = &invoke_member<&common_xml_document_parser::onODFOOXMLTableRow>;
	m_command_handlers["table-cell"] = &invoke_member<&common_xml_document_parser::onODFOOXMLTableCell>;
	m_command_handlers["annotation"] = &invoke_member<&common_xml_document_parser::onODFAnnotation>;
	m_command_handlers["line-break"] = &invoke_member<&common_xml_document_parser::onODFLineBreak>;
	m_command_handlers["h"] = &invoke_member<&common_xml_document_parser::onODFHeading>;
	m_command_handlers["object"] = &invoke_member<&common_xml_document_parser::onODFObject>;
	m_command_handlers["fldData"] = &invoke_member<&common_xml_document_parser::onOOXMLFldData>;
}

template <safety_policy safety_level, typename auditor_type>
template <typename T>
continuation common_xml_document_parser<safety_level, auditor_type>::emit_message_impl(T&& object) const
{
	audit::scope audit_scope{auditor(), [&]{ return "stop_emit_signals"_v = m_context_stack.top().stop_emit_signals; }};
	if (!m_context_stack.top().stop_emit_signals || std::is_same_v<std::decay_t<T>, std::exception_ptr>)
		return m_context_stack.top().emit_message(std::forward<T>(object));
	else
		return continuation::proceed;
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::reset_format()
{
	m_context_stack.top().is_bold = false;
	m_context_stack.top().is_italic = false;
	m_context_stack.top().is_underline = false;
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onpPr(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	text += parseXmlChildren(xml_node, mode, zipfile);
	children_processed = true;

	if (m_context_stack.top().is_underline)
		emit_message_impl(document::close_underline{});
	if (m_context_stack.top().is_italic)
		emit_message_impl(document::close_italic{});
	if (m_context_stack.top().is_bold)
		emit_message_impl(document::close_bold{});
	reset_format();
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onR(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	text += parseXmlChildren(xml_node, mode, zipfile);
	children_processed = true;

	if (m_context_stack.top().is_underline)
		emit_message_impl(document::close_underline{});
	if (m_context_stack.top().is_italic)
		emit_message_impl(document::close_italic{});
	if (m_context_stack.top().is_bold)
		emit_message_impl(document::close_bold{});
	reset_format();
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onrPr(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	reset_format();
	parseXmlChildren(xml_node, mode, zipfile);
	if (m_context_stack.top().is_bold)
		emit_message_impl(document::bold{});
	if (m_context_stack.top().is_italic)
		emit_message_impl(document::italic{});
	if (m_context_stack.top().is_underline)
		emit_message_impl(document::underline{});
	children_processed = true;
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onODFOOXMLPara(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	reset_format();
	emit_message_impl(document::paragraph{});
	text += parseXmlChildren(xml_node, mode, zipfile) + '\n';
	children_processed = true;
	emit_message_impl(document::close_paragraph{});
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onODFOOXMLText(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	if (m_context_stack.top().m_disabled_text == false)
	{
		std::string content { xml_node.content() };
		audit::entry(auditor(), [&]{ return "content"_v = content; });
		text += content;
		children_processed = true;
		if (m_context_stack.top().space_preserve || !std::all_of(content.begin(), content.end(), [](auto c){return isspace(static_cast<unsigned char>(c));}))
			emit_message_impl(document::text{.text = content});
	}
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onODFOOXMLTable(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	reset_format();
	emit_message_impl(document::table{});
	text += parseXmlChildren(xml_node, mode, zipfile);
	children_processed = true;
	emit_message_impl(document::close_table{});
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onODFOOXMLTableRow(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	reset_format();
	emit_message_impl(document::table_row{});
	text += parseXmlChildren(xml_node, mode, zipfile);
	children_processed = true;
	emit_message_impl(document::close_table_row{});
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onODFOOXMLTableCell(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	reset_format();
	emit_message_impl(document::table_cell{});
	text += parseXmlChildren(xml_node, mode, zipfile);
	children_processed = true;
	emit_message_impl(document::close_table_cell{});
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onODFOOXMLTextTag(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	text += parseXmlChildren(xml_node, mode, zipfile);
	children_processed = true;
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onODFOOXMLBold(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	auto val_attr = xml::find_attribute(xml_node, "val");
	m_context_stack.top().is_bold =
		(val_attr ? std::string{val_attr->value()} : "") != "false";
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onODFOOXMLItalic(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	auto val_attr = xml::find_attribute(xml_node, "val");
	m_context_stack.top().is_italic =
		(val_attr ? std::string{val_attr->value()} : "") != "false";
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onODFOOXMLUnderline(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	auto val_attr = xml::find_attribute(xml_node, "val");
	m_context_stack.top().is_underline =
		(val_attr ? std::string{val_attr->value()} : "") != "none";
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onUnregisteredCommand(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	if (xml_node.type() != xml::node_type::element)
		children_processed = true;
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::executeCommand(
	const std::string& command, xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), [&]{ return "command"_v = command; }};
	children_processed = false;
	typename std::map<std::string, CommandHandler>::iterator it = m_command_handlers.find(command);
	if (it != m_command_handlers.end())
		it->second(this, xml_node, mode, zipfile, text, children_processed, level_suffix, first_on_level);
	else
		onUnregisteredCommand(xml_node, mode, zipfile, text, children_processed, level_suffix, first_on_level);
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onODFText(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	text += xml_node.content();
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onODFOOXMLTab(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	text += "\t";
	emit_message_impl(document::text{.text = "\t"});
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onODFOOXMLSpace(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	int count = xml::attribute_value<int>(xml_node, "c").value_or(1);
	for (int i = 0; i < count; i++)
		text += " ";
	emit_message_impl(document::text{.text = std::string(count, ' ')});
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onODFUrl(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	auto href_attr = xml::find_attribute(xml_node, "href");
	std::string mlink = href_attr ? std::string{href_attr->value()} : "";
	emit_message_impl(document::link{.url = mlink});
	std::string text_link = parseXmlChildren(xml_node, mode, zipfile);
	text += formatUrl(mlink, text_link);
	children_processed = true;
	emit_message_impl(document::close_link{});
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onODFOOXMLListStyle(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	auto style_code_attr = xml::find_attribute(xml_node, "name");
	std::string style_code = style_code_attr ? std::string{style_code_attr->value()} : "";
	if (!style_code.empty())
	{
		ListStyleVector list_style(10, common_xml_document_parser<safety_level, auditor_type>::bullet);
		for (auto node: xml::children(xml_node, auditor()))
		{
			std::string_view list_style_name = node.name();
			unsigned int level = xml::attribute_value<unsigned int>(node, "level").value_or(1);
			if (level <= 10 && level > 0)
			{
				if (list_style_name == "list-level-style-number")
					list_style[level - 1] = common_xml_document_parser<safety_level, auditor_type>::number;
				else
					list_style[level - 1] = common_xml_document_parser<safety_level, auditor_type>::bullet;
			}
		}
		children_processed = true;
		getListStyles()[style_code] = list_style;
	}
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onODFOOXMLList(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	std::vector<std::string> list_vector;
	getListDepth()++;
	std::string header;
	common_xml_document_parser<safety_level, auditor_type>::odfooxml_list_style list_style = common_xml_document_parser<safety_level, auditor_type>::bullet;
	auto style_name_attr = xml::find_attribute(xml_node, "style-name");
	std::string style_name = style_name_attr ? std::string{style_name_attr->value()} : "";
	if (getListDepth() <= 10 && !style_name.empty() && getListStyles().find(style_name) != getListStyles().end())
		list_style = getListStyles()[style_name].at(getListDepth() - 1);
	std::string list_type = (list_style == common_xml_document_parser<safety_level, auditor_type>::number ? "decimal" : "disc");
	emit_message_impl(document::list{.type = list_type});

	for (auto node: xml::children(xml_node, auditor()))
	{
		std::string_view list_element_type = node.name();
		if (list_element_type == "list-header")
			header = parseXmlChildren(node, mode, zipfile);
		else
		{
			emit_message_impl(document::list_item{});
			list_vector.push_back(parseXmlChildren(node, mode, zipfile));
		}
		emit_message_impl(document::close_list_item{});
	}

	if (header.length() > 0)
	{
		text += header;
		if (list_vector.size() > 0)
		{
			text += "\n";
			emit_message_impl(document::break_line{});
		}
	}
	getListDepth()--;
	emit_message_impl(document::close_list{});
	if (list_style == common_xml_document_parser<safety_level, auditor_type>::number)
		text += formatNumberedList(list_vector);
	else
		text += formatList(list_vector);
	children_processed = true;
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onODFAnnotation(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	std::string creator;
	std::string date;
	std::string content;
	auto get_text = [&](xml::node_ref<safety_level>& node) {
		std::string result;
		for (auto c: xml::descendants(node, auditor()))
		{
			if (c.type() == xml::node_type::text || c.type() == xml::node_type::cdata)
				result.append(c.content());
		}
		return result;
	};
	for (auto node: xml::children(xml_node, auditor()))
	{
		// Capture the tag name before node_text() advances the single-pass
		// reader and invalidates `node`.
		const std::string node_name{node.name()};

		if (node_name == "creator")
			creator = get_text(node);
		else if (node_name == "date")
			date = get_text(node);
		else if (node_name == "p")
		{
			if (!content.empty())
				content += "\n";
			activeEmittingSignals(false);
			content += parseXmlChildren(node, mode, zipfile);
			activeEmittingSignals(true);
		}
	}
	emit_message_impl(document::comment{.author = creator, .time = date, .comment = content});
	text += formatComment(creator, date, content);
	children_processed = true;
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onODFLineBreak(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	text += "\n";
	emit_message_impl(document::break_line{});
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onODFHeading(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	text += parseXmlChildren(xml_node, mode, zipfile) + '\n';
	children_processed = true;
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onODFObject(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	auto href_attr = xml::find_attribute(xml_node, "href");
	std::string href = href_attr ? std::string{href_attr->value()} : "";
	std::string content_fn = std::string{href.substr(0, 2) == "./" ? href.substr(2) : href} + "/content.xml";
	std::string content;
	const bool content_read_ok = zipfile->read_all(
		content_fn,
		[&content](std::span<const std::byte> chunk)
		{
			content.append(
				reinterpret_cast<const char*>(chunk.data()),
				chunk.size());
		});
	if (!content_read_ok)
	{
		emit_message_impl(DF0_MAKE_ERROR_PTR("Error reading file", content_fn));
		return;
	}
	std::string object_text;
	try
	{
		extractText(content, mode, zipfile, object_text);
	}
	catch (const std::exception&)
	{
		emit_message_impl(make_nested_ptr(std::current_exception(), DF0_MAKE_ERROR("Error parsing file", content_fn)));
	}
	text += object_text;
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::onOOXMLFldData(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	children_processed = true;
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::activeEmittingSignals(bool flag)
{
	audit::scope audit_scope{auditor(), [&]{ return "flag"_v = flag; }};
	m_context_stack.top().stop_emit_signals = !flag;
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::registerODFOOXMLCommandHandler(
	const std::string& xml_tag, const CommandHandler& handler)
{
	m_command_handlers[xml_tag] = handler;
}

template <safety_policy safety_level, typename auditor_type>
std::string common_xml_document_parser<safety_level, auditor_type>::parseXmlData(
	xml::children_view<safety_level, auditor_type> xml_nodes, xml_parse_mode mode, zip::reader* zipfile)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	std::string text;
	std::string level_suffix;
	bool first_on_level = true;

	for (auto node: xml_nodes)
	{
		bool space_preserve_prev = m_context_stack.top().space_preserve;
		auto space_attr_result = xml::find_attribute(node, "space");
		std::string space_attr = space_attr_result ? std::string{space_attr_result->value()} : "";
		if (!space_attr.empty())
		{
			if (space_attr == "preserve")
				m_context_stack.top().space_preserve = true;
			else if (space_attr == "default")
				m_context_stack.top().space_preserve = false;
		}
		bool children_processed;
		executeCommand(std::string{node.name()}, node, mode, zipfile, text,
			children_processed, level_suffix, first_on_level);
		if (!children_processed)
			text += parseXmlChildren(node, mode, zipfile);
		m_context_stack.top().space_preserve = space_preserve_prev;
		first_on_level = false;
	}
	if (!level_suffix.empty())
		text += level_suffix;
	return text;
}

template <safety_policy safety_level, typename auditor_type>
std::string common_xml_document_parser<safety_level, auditor_type>::parseXmlChildren(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode, zip::reader* zipfile)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	std::string text;
	text = parseXmlData(
		xml::children(xml_node, auditor()),
		mode,
		zipfile);
	return text;
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::extractText(
	std::string_view xml_contents, xml_parse_mode mode, zip::reader* zipfile, std::string& text)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	if (mode == STRIP_XML)
	{
		text = "";
		bool in_tag = false;
		for (int i = 0; i < xml_contents.length(); i++)
		{
			char ch = xml_contents[i];
			if (ch == '<')
				in_tag = true;
			else if (ch == '>')
				in_tag = false;
			else if (!in_tag)
				text += ch;
		}
		return;
	}
	try
	{
		auto parse_root = [&](xml::node_ref<safety_level>& root) -> std::string
		{
			bool space_preserve_prev = m_context_stack.top().space_preserve;
			auto space_attr_result = xml::find_attribute(root, "space");
			std::string space_attr = space_attr_result ? std::string{space_attr_result->value()} : "";
			if (!space_attr.empty())
			{
				if (space_attr == "preserve")
					m_context_stack.top().space_preserve = true;
				else if (space_attr == "default")
					m_context_stack.top().space_preserve = false;
			}
			std::string result = parseXmlData(
				xml::children(root, auditor()),
				mode,
				zipfile);
			m_context_stack.top().space_preserve = space_preserve_prev;
			return result;
		};

		if (mode == FIX_XML)
		{
			xml::reader<safety_level> reader(xml_contents, blanks(), xml::reader_policy::lenient);
			auto root = xml::root_element(reader);
			text = parse_root(root);
		}
		else
		{
			xml::reader<safety_level> xml_reader(xml_contents, blanks());
			auto root = xml::root_element(xml_reader);
			text = parse_root(root);
		}
	}
	catch (const std::exception& e)
	{
		std::throw_with_nested(DF0_MAKE_ERROR("Parsing XML failed"));
	}
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::parseODFMetadata(
	std::string_view xml_content, attributes::metadata& metadata) const
{
	audit::scope audit_scope{auditor(), audit::no_context};
	try
	{
		xml::reader<safety_level> xml_reader(xml_content, xml::reader_blanks::ignore);
		for (auto sub_node: xml::children(xml::root_element(xml_reader), auditor()))
		{
			if (sub_node.name() == "meta")
			{
				for (auto node: xml::children(sub_node, auditor()))
				{
					// Capture the tag name before node_text() advances the
					// single-pass reader and invalidates `node`.
					const std::string node_name{node.name()};

					auto node_text = [&]{
						std::string result;
						for (auto c: xml::descendants(node, auditor()))
						{
							if (c.type() == xml::node_type::text || c.type() == xml::node_type::cdata)
								result.append(c.content());
						}
						return result;
					};
					if (node_name == "initial-creator")
						metadata.author = node_text();
					if (node_name == "creation-date")
						metadata.creation_date = convert::try_to<std::chrono::sys_seconds>(with::date_format::iso8601{node_text()});
					if (node_name == "creator")
						metadata.last_modified_by = node_text();
					if (node_name == "date")
						metadata.last_modification_date = convert::try_to<std::chrono::sys_seconds>(with::date_format::iso8601{node_text()});
					if (node_name == "document-statistic")
					{
						metadata.page_count = xml::attribute_value<int>(node, "meta:page-count").unwrap();
						if (!metadata.page_count)
							metadata.page_count = xml::attribute_value<int>(node, "page-count").unwrap();
						metadata.word_count = xml::attribute_value<int>(node, "meta:word-count").unwrap();
						if (!metadata.word_count)
							metadata.word_count = xml::attribute_value<int>(node, "word-count").unwrap();
					}
				}
			}
		}
	}
	catch (const std::exception& e)
	{
		std::throw_with_nested(DF0_MAKE_ERROR("Error parsing ODF metadata"));
	}
}

template <safety_policy safety_level, typename auditor_type>
const std::string common_xml_document_parser<safety_level, auditor_type>::formatComment(
	const std::string& author, const std::string& time, const std::string& text)
{
	audit::scope audit_scope{auditor(), [&]{ return "author"_v = author, "time"_v = time, "text"_v = text; }};
	std::string comment = "\n[[[COMMENT BY " + author + " (" + time + ")]]]\n" + text;
	if (text.empty() || *text.rbegin() != '\n')
		comment += "\n";
	comment += "[[[---]]]\n";
	return comment;
}

template <safety_policy safety_level, typename auditor_type>
size_t& common_xml_document_parser<safety_level, auditor_type>::getListDepth()
{
	return m_context_stack.top().m_list_depth;
}

template <safety_policy safety_level, typename auditor_type>
typename common_xml_document_parser<safety_level, auditor_type>::ListStyleMap&
common_xml_document_parser<safety_level, auditor_type>::getListStyles()
{
	return m_context_stack.top().m_list_styles;
}

template <safety_policy safety_level, typename auditor_type>
typename common_xml_document_parser<safety_level, auditor_type>::CommentMap&
common_xml_document_parser<safety_level, auditor_type>::getComments()
{
	return m_context_stack.top().m_comments;
}

template <safety_policy safety_level, typename auditor_type>
typename common_xml_document_parser<safety_level, auditor_type>::RelationshipMap&
common_xml_document_parser<safety_level, auditor_type>::getRelationships()
{
	return m_context_stack.top().m_relationships;
}

template <safety_policy safety_level, typename auditor_type>
typename common_xml_document_parser<safety_level, auditor_type>::SharedStringVector&
common_xml_document_parser<safety_level, auditor_type>::getSharedStrings()
{
	return m_context_stack.top().m_shared_strings;
}

template <safety_policy safety_level, typename auditor_type>
bool common_xml_document_parser<safety_level, auditor_type>::disabledText() const
{
	return m_context_stack.top().m_disabled_text;
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::disableText(bool disable)
{
	m_context_stack.top().m_disabled_text = disable;
}

template <safety_policy safety_level, typename auditor_type>
void common_xml_document_parser<safety_level, auditor_type>::set_blanks(xml::reader_blanks blanks)
{
	m_blanks = blanks;
}

template <safety_policy safety_level, typename auditor_type>
xml::reader_blanks common_xml_document_parser<safety_level, auditor_type>::blanks() const
{
	return m_blanks;
}

template <safety_policy safety_level, typename auditor_type>
common_xml_document_parser<safety_level, auditor_type>::scoped_context_stack_push::scoped_context_stack_push(
	common_xml_document_parser& parser, const message_callbacks& emit_message)
	: m_parser{parser}
{
	audit::scope audit_scope{parser.auditor(), audit::no_context};
	m_parser.m_context_stack.push({emit_message});
}

template <safety_policy safety_level, typename auditor_type>
common_xml_document_parser<safety_level, auditor_type>::scoped_context_stack_push::~scoped_context_stack_push()
{
	audit::scope audit_scope{m_parser.auditor(), audit::no_context};
	m_parser.m_context_stack.pop();
}

} // namespace df0

#endif
