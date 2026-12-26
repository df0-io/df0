/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ODF_OOXML_NATIVE_INLINED_PARSER_HPP
#define DF0_ODF_OOXML_NATIVE_INLINED_PARSER_HPP

#include "../../../attributes.h"
#include "../../../audit/auditor_ref.hpp"
#include "../../../audit/entry.hpp"
#include "../../../audit/scope.hpp"
#include "../../../common_xml_document_parser.h"
#include "../../../convert_chrono.h" // IWYU pragma: keep
#include "../../../convert_numeric.h" // IWYU pragma: keep
#include "../../../data_source.h"
#include "../../../document_elements.h"
#include "../../../error_tags.h"
#include "../../../make_error.h"
#include "../../../message.h"
#include "../../../named.h"
#include "../../../nested_exception.h"
#include "../../../office/crypto/native/inlined/detector.hpp"
#include "../../../pipeline/element_base.hpp"
#include "../../../scoped_stack_push.h"
#include "../../../serialization_data_source.h" // IWYU pragma: keep
#include "../../../serialization_message.h" // IWYU pragma: keep
#include "../../../text_formatting.h"
#include "../../../throw_if.h"
#include "../../../xml/reader.h"
#include "../../../xml_children.h"
#include "../../../xml_root_element.h"
#include "../../../zip/reader.hpp"
#include <concepts>
#include <cstdlib>
#include <exception>
#include <map>
#include <mutex>
#include <regex>
#include <stack>
#include <string>
#include <string_view>
#include <vector>

namespace df0::odf_ooxml::detail
{

inline const std::vector<mime_type>& supported_mime_types()
{
	static const std::vector<mime_type> value =
	{
		mime_type{"application/vnd.oasis.opendocument.text"},
		mime_type{"application/vnd.oasis.opendocument.spreadsheet"},
		mime_type{"application/vnd.oasis.opendocument.presentation"},
		mime_type{"application/vnd.oasis.opendocument.graphics"},
		mime_type{"application/vnd.oasis.opendocument.text-template"},
		mime_type{"application/vnd.oasis.opendocument.spreadsheet-template"},
		mime_type{"application/vnd.oasis.opendocument.presentation-template"},
		mime_type{"application/vnd.oasis.opendocument.graphics-template"},
		mime_type{"application/vnd.oasis.opendocument.text-web"},
		mime_type{"application/vnd.openxmlformats-officedocument.wordprocessingml.document"},
		mime_type{"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"},
		mime_type{"application/vnd.openxmlformats-officedocument.presentationml.presentation"},
		mime_type{"application/vnd.openxmlformats-officedocument.wordprocessingml.template"},
		mime_type{"application/vnd.openxmlformats-officedocument.spreadsheetml.template"},
		mime_type{"application/vnd.openxmlformats-officedocument.presentationml.template"},
		mime_type{"application/vnd.openxmlformats-officedocument.presentationml.slideshow"}
	};

	return value;
}

inline std::string locate_main_file(const zip::reader& zipfile)
{
	if (zipfile.exists("content.xml"))
		return "content.xml";
	if (zipfile.exists("word/document.xml"))
		return "word/document.xml";
	if (zipfile.exists("xl/workbook.xml"))
		return "xl/workbook.xml";
	if (zipfile.exists("ppt/presentation.xml"))
		return "ppt/presentation.xml";
	throw DF0_MAKE_ERROR("No content.xml, no word/document.xml and no ppt/presentation.xml", errors::uninterpretable_data{});
}

} // namespace df0::odf_ooxml::detail

namespace df0::odf_ooxml::native::inlined
{

namespace detail
{

struct context
{
	const message_callbacks& emit_message;
	int last_ooxml_col_num = 0;
	int last_ooxml_row_num = 0;
};

} // namespace detail

/**
 * @brief Parser for ODF and OOXML (zip packaged) documents.
 *
 * @tparam safety_level The safety policy used while parsing XML fragments.
 * @tparam auditor_type The injected auditor type.
 */
template <safety_policy safety_level = default_safety_level,
          typename auditor_type = audit::null_auditor>
class parser
    : public df0::common_xml_document_parser<safety_level, auditor_type>,
      public df0::pipeline::transformer_element<parser<safety_level, auditor_type>>
{
private:
	using base_type = df0::common_xml_document_parser<safety_level, auditor_type>;

	using base_type::activeEmittingSignals;
	using base_type::auditor;
	using base_type::blanks;
	using base_type::extractText;
	using base_type::formatComment;
	using base_type::getComments;
	using base_type::getRelationships;
	using base_type::getSharedStrings;
	using base_type::parseODFMetadata;
	using base_type::parseXmlChildren;
	using base_type::parseXmlData;
	using base_type::register_derived_command_handler;
	using base_type::set_blanks;

	using scoped_context_stack_push = typename base_type::scoped_context_stack_push;

	using comment = typename base_type::comment;
	using relationship = typename base_type::relationship;
	using shared_string = typename base_type::shared_string;

	std::stack<detail::context> m_context_stack;

	template <typename T>
	continuation emit_message(T&& object) const
	{
		return m_context_stack.top().emit_message(std::forward<T>(object));
	}

	void onOOXMLAttribute(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                      zip::reader* zipfile, std::string& text,
	                      bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onOOXMLRow(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                zip::reader* zipfile, std::string& text,
	                bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onOOXMLSheetData(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                      zip::reader* zipfile, std::string& text,
	                      bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onOOXMLCell(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                 zip::reader* zipfile, std::string& text,
	                 bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onOOXMLHeaderFooter(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                         zip::reader* zipfile, std::string& text,
	                         bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onOOXMLCommentReference(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                             zip::reader* zipfile, std::string& text,
	                             bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onOOXMLHyperlink(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                      zip::reader* zipfile, std::string& text,
	                      bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onOOXMLInstrtext(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                      zip::reader* zipfile, std::string& text,
	                      bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onOOXMLTableStyleId(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                         zip::reader* zipfile, std::string& text,
	                         bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onOOXMLStyle(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                  zip::reader* zipfile, std::string& text,
	                  bool& children_processed, std::string& level_suffix, bool first_on_level);

	void onOOXMLBreak(xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	                  zip::reader* zipfile, std::string& text,
	                  bool& children_processed, std::string& level_suffix, bool first_on_level);

	void assertODFFileIsNotEncrypted(zip::reader& zipfile) const;
	void readOOXMLComments(zip::reader& zipfile, xml_parse_mode mode);
	void readOOXMLRelationships(zip::reader& zipfile, xml_parse_mode mode);
	void readStyles(zip::reader& zipfile, xml_parse_mode mode, const message_callbacks& emit_message);

	attributes::metadata metaData(zip::reader& zipfile) const;
	void parse(const data_source& data, xml_parse_mode mode, const message_callbacks& emit_message);
	void parse(const data_source& data, const message_callbacks& emit_message);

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

	parser(const parser&) = delete;
	parser& operator=(const parser&) = delete;
	parser(parser&&) noexcept = default;
	parser& operator=(parser&&) = delete;

	continuation operator()(message_ptr msg, const message_callbacks& emit_message);

	int lastOOXMLRowNum();
	void setLastOOXMLRowNum(int r);
	int lastOOXMLColNum();
	void setLastOOXMLColNum(int c);
};

// Deduction guide for CTAD
parser() -> parser<default_safety_level, audit::null_auditor>;

template <safety_policy safety_level, typename auditor_type>
parser<safety_level, auditor_type>::parser(audit::auditor_ref<auditor_type> auditor)
	: df0::common_xml_document_parser<safety_level, auditor_type>(auditor)
{
	this->template register_derived_command_handler<parser, &parser::onOOXMLAttribute>("attrName");
	this->template register_derived_command_handler<parser, &parser::onOOXMLCell>("c");
	this->template register_derived_command_handler<parser, &parser::onOOXMLRow>("row");
	this->template register_derived_command_handler<parser, &parser::onOOXMLSheetData>("sheetData");
	this->template register_derived_command_handler<parser, &parser::onOOXMLHeaderFooter>("headerFooter");
	this->template register_derived_command_handler<parser, &parser::onOOXMLCommentReference>("commentReference");
	this->template register_derived_command_handler<parser, &parser::onOOXMLHyperlink>("hyperlink");
	this->template register_derived_command_handler<parser, &parser::onOOXMLBreak>("br");
	this->template register_derived_command_handler<parser, &parser::onOOXMLStyle>("document-styles");
	this->template register_derived_command_handler<parser, &parser::onOOXMLInstrtext>("instrText");
	this->template register_derived_command_handler<parser, &parser::onOOXMLTableStyleId>("tableStyleId");
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::onOOXMLAttribute(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	children_processed = true;
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::onOOXMLRow(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	setLastOOXMLColNum(0);
	const int expected_row_num = lastOOXMLRowNum() + 1;
	int row_num = xml::attribute_value<int>(xml_node, "r").value_or(expected_row_num);
	if (row_num > expected_row_num)
	{
		int empty_rows_count = row_num - expected_row_num;
		for (int i = 0; i < empty_rows_count; i++)
		{
			emit_message(document::table_row{});
			emit_message(document::close_table_row{});
		}
	}
	setLastOOXMLRowNum(row_num);
	emit_message(document::table_row{});
	text += parseXmlChildren(xml_node, mode, zipfile);
	emit_message(document::close_table_row{});
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::onOOXMLSheetData(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	setLastOOXMLRowNum(0);
	emit_message(document::table{});
	text += parseXmlChildren(xml_node, mode, zipfile);
	emit_message(document::close_table{});
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::onOOXMLCell(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	if (!first_on_level)
	{
		text += "\t";
	}
	int expected_col_num = lastOOXMLColNum() + 1;
	auto cell_addr_attr_result = xml::find_attribute(xml_node, "r");
	std::string cell_addr_attr = cell_addr_attr_result ? std::string{cell_addr_attr_result->value()} : "";
	bool matched;
	std::smatch match;
	static std::mutex cell_addr_rgx_mutex;
	{
		std::lock_guard<std::mutex> cell_addr_rgx_mutex_lock(cell_addr_rgx_mutex);
		static const std::regex cell_addr_rgx("([A-Z]+)([0-9]+)");
		matched = std::regex_search(cell_addr_attr, match, cell_addr_rgx);
	}
	if (matched && match.size() == 3)
	{
		std::string col_addr = match[1].str();
		std::string row_addr = match[2].str();
		int col_num = 0;
		for (char ch: col_addr)
			col_num = col_num * 26 + (ch - 'A') + 1;
		int row_num = std::stoi(row_addr);
		if (col_num > expected_col_num)
		{
			int empty_cols_count = col_num - expected_col_num;
			for (int i = 0; i < empty_cols_count; i++)
			{
				emit_message(document::table_cell{});
				emit_message(document::close_table_cell{});
			}
		}
		setLastOOXMLColNum(col_num);
	}
	else
	{
		// we accept when cell address attribute is incorrect or missing
		setLastOOXMLColNum(expected_col_num);
	}
	emit_message(document::table_cell{});
	auto cell_type_attr_result = xml::find_attribute(xml_node, "t");
	const std::string cell_type = cell_type_attr_result ? std::string{cell_type_attr_result->value()} : "";
	if (cell_type == "s")
	{
		activeEmittingSignals(false);
		int shared_string_index = convert::to<int>(parseXmlChildren(xml_node, mode, zipfile));
		activeEmittingSignals(true);
		if (shared_string_index < getSharedStrings().size())
		{
			text += getSharedStrings()[shared_string_index].m_text;
			emit_message(document::text{.text = getSharedStrings()[shared_string_index].m_text});
		}
	}
	else
	{
		text += parseXmlChildren(xml_node, mode, zipfile);
	}
	emit_message(document::close_table_cell{});
	level_suffix = "\n";
	children_processed = true;
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::onOOXMLHeaderFooter(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	// Ignore headers and footers. They can contain commands like font settings that would break output.
	children_processed = true;
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::onOOXMLCommentReference(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	auto comment_id = xml::attribute_value<int>(xml_node, "id");
	if (comment_id && getComments().count(*comment_id))
	{
		const comment& c = getComments()[*comment_id];
		text += formatComment(c.m_author, c.m_time, c.m_text);
		emit_message(document::comment{.author = c.m_author, .time = c.m_time, .comment = c.m_text});
	}
	else
		emit_message(DF0_MAKE_ERROR_PTR("Comment not found, skipping", comment_id));
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::onOOXMLHyperlink(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	auto rid_attr = xml::find_attribute(xml_node, "id");
	std::string rid = rid_attr ? std::string{rid_attr->value()} : "";
	if (getRelationships().count(rid))
	{
		const relationship& r = getRelationships()[rid];
		emit_message(document::link{.url = r.m_target});
		std::string link_text = parseXmlChildren(xml_node, mode, zipfile);
		children_processed = true;
		text += formatUrl(r.m_target, link_text);
		emit_message(document::close_link{});
	}
	else
		emit_message(DF0_MAKE_ERROR_PTR("Relationship not found, skipping", rid));
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::onOOXMLInstrtext(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	children_processed = true;
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::onOOXMLTableStyleId(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	// Ignore the style identifier embedded in this tag so it is not treated as document text.
	children_processed = true;
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::onOOXMLStyle(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	activeEmittingSignals(false);
	text += parseXmlChildren(xml_node, mode, zipfile);
	children_processed = true;
	activeEmittingSignals(true);
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::onOOXMLBreak(
	xml::node_ref<safety_level>& xml_node, xml_parse_mode mode,
	zip::reader* zipfile, std::string& text,
	bool& children_processed, std::string& level_suffix, bool first_on_level)
{
	audit::scope audit_scope{auditor(), audit::no_context};
	text += "\n";
	emit_message(document::break_line{});
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::assertODFFileIsNotEncrypted(zip::reader& zipfile) const
{
	audit::scope audit_scope{auditor(), audit::no_context};

	if (!zipfile.exists("META-INF/manifest.xml"))
		return;

	std::string content;
	const bool manifest_read = zipfile.read_all(
		"META-INF/manifest.xml",
		[&content](std::span<const std::byte> chunk)
		{
			content.append(
				reinterpret_cast<const char*>(chunk.data()),
				chunk.size());
		});

	DF0_THROW_IF(
		!manifest_read,
		"Error reading META-INF/manifest.xml",
		errors::uninterpretable_data{});

	DF0_THROW_IF(
		content.find("manifest:encryption-data") != std::string::npos,
		errors::file_encrypted{});
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::readOOXMLComments(zip::reader& zipfile, xml_parse_mode mode)
{
	audit::scope audit_scope{auditor(), [&]{ return "mode"_v = mode; }};
	std::string content;
	const bool comments_read = zipfile.read_all(
		"word/comments.xml",
		[&content](std::span<const std::byte> chunk)
		{
			content.append(
				reinterpret_cast<const char*>(chunk.data()),
				chunk.size());
		});
	DF0_THROW_IF (!comments_read, "Error reading word/comments.xml");
	try
	{
		xml::reader<safety_level> xml_reader(content, blanks(), xml::reader_policy::lenient);
		for (auto node: xml::children(xml::root_element(xml_reader), auditor()))
		{
			if (node.name() == "comment")
			{
				auto id = xml::attribute_value<int>(node, "id");
				if (!id.has_value())
					continue;
				auto author_attr = xml::find_attribute(node, "author");
				std::string author = author_attr ? std::string{author_attr->value()} : "";
				auto date_attr = xml::find_attribute(node, "date");
				std::string date = date_attr ? std::string{date_attr->value()} : "";
				activeEmittingSignals(false);
				std::string text = parseXmlChildren(node, mode, &zipfile);
				activeEmittingSignals(true);
				comment c(author, date, text);
				getComments()[*id] = c;
			}
		}
	}
	catch (const std::exception& e)
	{
		std::throw_with_nested(DF0_MAKE_ERROR("Error parsing word/comments.xml."));
	}
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::readOOXMLRelationships(zip::reader& zipfile, xml_parse_mode mode)
{
	audit::scope audit_scope{auditor(), [&]{ return "mode"_v = mode; }};
	std::string content;
	const bool relationships_read = zipfile.read_all(
		"word/_rels/document.xml.rels",
		[&content](std::span<const std::byte> chunk)
		{
			content.append(
				reinterpret_cast<const char*>(chunk.data()),
				chunk.size());
		});
	DF0_THROW_IF (!relationships_read, "Error reading word/_rels/document.xml.rels");
	try
	{
		xml::reader<safety_level> xml_reader(content, blanks(), xml::reader_policy::lenient);
		for (auto node: xml::children(xml::root_element(xml_reader), auditor()))
		{
			if (node.name() == "Relationship")
			{
				auto id_attr = xml::find_attribute(node, "Id");
				std::string id = id_attr ? std::string{id_attr->value()} : "";
				auto target_attr = xml::find_attribute(node, "Target");
				std::string target = target_attr ? std::string{target_attr->value()} : "";
				if (id.empty() || target.empty())
					continue;
				relationship r{target};
				getRelationships()[id] = r;
			}
		}
	}
	catch (const std::exception& e)
	{
		std::throw_with_nested(DF0_MAKE_ERROR("Error parsing word/_rels/document.xml.rels."));
	}
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::readStyles(zip::reader& zipfile, xml_parse_mode mode, const message_callbacks& emit_message)
{
	audit::scope audit_scope{auditor(), [&]{ return "mode"_v = mode; }};
	std::string content;
	const bool styles_read = zipfile.read_all(
		"styles.xml",
		[&content](std::span<const std::byte> chunk)
		{
			content.append(
				reinterpret_cast<const char*>(chunk.data()),
				chunk.size());
		});
	DF0_THROW_IF (!styles_read, "Error reading styles.xml");
	try
	{
		xml::reader<safety_level> xml_reader(content, blanks(), xml::reader_policy::lenient);
		auto root = xml::root_element(xml_reader);
		// styles.xml is metadata, not document content: parsing it must not
		// emit paragraphs, bold/italic markers or other document signals.
		activeEmittingSignals(false);
		parseXmlData(
			xml::children(root, auditor()),
			mode,
			&zipfile);
		activeEmittingSignals(true);
	}
	catch (const std::exception& e)
	{
		std::throw_with_nested(DF0_MAKE_ERROR("Error parsing styles.xml."));
	}
}

template <safety_policy safety_level, typename auditor_type>
int parser<safety_level, auditor_type>::lastOOXMLRowNum()
{
	return m_context_stack.top().last_ooxml_row_num;
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::setLastOOXMLRowNum(int r)
{
	m_context_stack.top().last_ooxml_row_num = r;
}

template <safety_policy safety_level, typename auditor_type>
int parser<safety_level, auditor_type>::lastOOXMLColNum()
{
	return m_context_stack.top().last_ooxml_col_num;
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::setLastOOXMLColNum(int c)
{
	m_context_stack.top().last_ooxml_col_num = c;
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::parse(
	const data_source& data, xml_parse_mode mode, const message_callbacks& emit_message)
{
	audit::scope audit_scope{auditor(), [&]{ return "data"_v = data, "mode"_v = mode; }};
	zip::reader zipfile { data.span() };
	try
	{
		zipfile.open();
		std::string main_file_name;
		try
		{
			main_file_name = df0::odf_ooxml::detail::locate_main_file(zipfile);
		}
		catch (const std::exception&)
		{
			std::throw_with_nested(DF0_MAKE_ERROR("Invalid file structure"));
		}
		emit_message(document::document{.metadata=[this, &zipfile](){ return metaData(zipfile);}});
		// ODF specification requires skipping blank nodes for content.xml.
		if (main_file_name == "content.xml")
		{
			assertODFFileIsNotEncrypted(zipfile);
			set_blanks(xml::reader_blanks::ignore);
		}
		if (zipfile.exists("word/comments.xml"))
		{
			try
			{
				readOOXMLComments(zipfile, mode);
			}
			catch (const std::exception&)
			{
				emit_message(make_nested_ptr(std::current_exception(), DF0_MAKE_ERROR("Error parsing comments.")));
			}
		}
		if (zipfile.exists("word/_rels/document.xml.rels"))
		{
			try
			{
				readOOXMLRelationships(zipfile, mode);
			}
			catch (const std::exception&)
			{
				emit_message(make_nested_ptr(std::current_exception(), DF0_MAKE_ERROR("Error parsing relationships.")));
			}
		}
		if (zipfile.exists("styles.xml"))
			readStyles(zipfile, mode, emit_message);
		std::string content;
		if (main_file_name == "ppt/presentation.xml")
		{
			for (int i = 1; i < 2500; i++)
			{
				const std::string slide_file_name = "ppt/slides/slide" + std::to_string(i) + ".xml";
				if (!zipfile.exists(slide_file_name))
					break;

				content.clear();
				const bool slide_read = zipfile.read_all(
					slide_file_name,
					[&content](std::span<const std::byte> chunk)
					{
						content.append(
							reinterpret_cast<const char*>(chunk.data()),
							chunk.size());
					});

				DF0_THROW_IF(
					!slide_read,
					"Error reading XML file from ZIP file",
					std::make_pair("file_name", slide_file_name));
				try
				{
					std::string text;
					extractText(content, mode, &zipfile, text);
				}
				catch (const std::exception&)
				{
					std::throw_with_nested(DF0_MAKE_ERROR(std::make_pair("file_name", slide_file_name)));
				}
			}
		}
		else if (main_file_name == "xl/workbook.xml")
		{
			if (!zipfile.exists("xl/sharedStrings.xml"))
			{
				audit::entry(auditor(), audit::no_context);
			}
			else
			{
				content.clear();
				const bool shared_strings_read = zipfile.read_all(
					"xl/sharedStrings.xml",
					[&content](std::span<const std::byte> chunk)
					{
						content.append(
							reinterpret_cast<const char*>(chunk.data()),
							chunk.size());
					});

				DF0_THROW_IF(
					!shared_strings_read,
					"Error reading XML file from ZIP file",
					std::make_pair("file_name", "xl/sharedStrings.xml"));

				DF0_THROW_IF(mode == STRIP_XML, "Stripping XML is not possible for xlsx files", errors::program_logic{});
				try
				{
					xml::reader<safety_level> xml_reader(content, blanks(), xml::reader_policy::lenient);
					for (auto node: xml::children(xml::root_element(xml_reader), auditor()))
					{
						if (node.name() == "si")
						{
							shared_string shared_string;
							activeEmittingSignals(false);
							shared_string.m_text = parseXmlChildren(node, mode, &zipfile);
							activeEmittingSignals(true);
							getSharedStrings().push_back(shared_string);
						}
					}
				}
				catch (const std::exception&)
				{
					std::throw_with_nested(DF0_MAKE_ERROR(std::make_pair("file_name", "xl/sharedStrings.xml")));
				}
			}
			for (int i = 1;; i++)
			{
				const std::string sheet_file_name = "xl/worksheets/sheet" + std::to_string(i) + ".xml";
				if (!zipfile.exists(sheet_file_name))
					break;

				content.clear();
				const bool sheet_read = zipfile.read_all(
					sheet_file_name,
					[&content](std::span<const std::byte> chunk)
					{
						content.append(
							reinterpret_cast<const char*>(chunk.data()),
							chunk.size());
					});

				DF0_THROW_IF(
					!sheet_read,
					"Error reading XML file from ZIP file",
					std::make_pair("file_name", sheet_file_name));
				try
				{
					std::string text;
					extractText(content, mode, &zipfile, text);
				}
				catch (const std::exception&)
				{
					std::throw_with_nested(DF0_MAKE_ERROR(std::make_pair("file_name", sheet_file_name)));
				}
			}
		}
		else
		{
			content.clear();
			const bool main_file_read = zipfile.read_all(
				main_file_name,
				[&content](std::span<const std::byte> chunk)
				{
					content.append(
						reinterpret_cast<const char*>(chunk.data()),
						chunk.size());
				});
			DF0_THROW_IF(!main_file_read, "Error reading XML file from ZIP file", main_file_name);
			try
			{
				std::string text;
				extractText(content, mode, &zipfile, text);
			}
			catch (const std::exception&)
			{
				std::throw_with_nested(DF0_MAKE_ERROR(main_file_name));
			}
		}
		emit_message(document::close_document{});
	}
	catch (const std::exception&)
	{
		DF0_THROW_IF(
			df0::office::crypto::native::inlined::detector::is_encrypted(data),
			errors::file_encrypted{},
			"Microsoft Office Document Cryptography");
		throw;
	}
}

template <safety_policy safety_level, typename auditor_type>
attributes::metadata parser<safety_level, auditor_type>::metaData(zip::reader& zipfile) const
{
	audit::scope audit_scope{auditor(), audit::no_context};
	attributes::metadata meta;
	if (zipfile.exists("meta.xml"))
	{
		assertODFFileIsNotEncrypted(zipfile);
		std::string meta_xml;
		const bool meta_xml_read = zipfile.read_all(
			"meta.xml",
			[&meta_xml](std::span<const std::byte> chunk)
			{
				meta_xml.append(
					reinterpret_cast<const char*>(chunk.data()),
					chunk.size());
			});
		DF0_THROW_IF (!meta_xml_read, "Error reading XML file from ZIP file", std::make_pair("file_name", "meta.xml"));
		try
		{
			parseODFMetadata(meta_xml, meta);
		}
		catch (const std::exception&)
		{
			std::throw_with_nested(DF0_MAKE_ERROR(std::make_pair("file_name", "meta.xml")));
		}
	}
	else if (zipfile.exists("docProps/core.xml"))
	{
		std::string core_xml;
		const bool core_xml_read = zipfile.read_all(
			"docProps/core.xml",
			[&core_xml](std::span<const std::byte> chunk)
			{
				core_xml.append(
					reinterpret_cast<const char*>(chunk.data()),
					chunk.size());
			});
		DF0_THROW_IF (!core_xml_read, "Error reading XML file from ZIP file", std::make_pair("file_name", "docProps/core.xml"));
		try
		{
			xml::reader<safety_level> xml_reader(core_xml, blanks());
			auto get_text = [&](xml::node_ref<safety_level>& node) {
				std::string result;
				for (auto c: xml::descendants(node, auditor()))
				{
					if (c.type() == xml::node_type::text || c.type() == xml::node_type::cdata)
						result.append(c.content());
				}
				return result;
			};
			for (auto node: xml::children(xml::root_element(xml_reader), auditor()))
			{
				// Capture the tag name before get_text(node) advances the
				// single-pass reader and invalidates `node`.
				const std::string node_name{node.name()};

				if (node_name == "creator")
					meta.author = get_text(node);
				else if (node_name == "created")
					meta.creation_date = convert::try_to<std::chrono::sys_seconds>(with::date_format::iso8601{get_text(node)});
				else if (node_name == "lastModifiedBy")
					meta.last_modified_by = get_text(node);
				else if (node_name == "modified")
					meta.last_modification_date = convert::try_to<std::chrono::sys_seconds>(with::date_format::iso8601{get_text(node)});
			}
		}
		catch (const std::exception&)
		{
			std::throw_with_nested(DF0_MAKE_ERROR(std::make_pair("file_name", "docProps/core.xml")));
		}

		std::string app_xml;
		const bool app_xml_read = zipfile.read_all(
			"docProps/app.xml",
			[&app_xml](std::span<const std::byte> chunk)
			{
				app_xml.append(
					reinterpret_cast<const char*>(chunk.data()),
					chunk.size());
			});
		DF0_THROW_IF (!app_xml_read, "Error reading XML file from ZIP file", std::make_pair("file_name", "docProps/app.xml"));
		try
		{
			xml::reader<safety_level> app_stream(app_xml, blanks());
			auto get_text = [&](xml::node_ref<safety_level>& node) {
				std::string result;
				for (auto c: xml::descendants(node, auditor()))
				{
					if (c.type() == xml::node_type::text || c.type() == xml::node_type::cdata)
						result.append(c.content());
				}
				return result;
			};
			for (auto node: xml::children(xml::root_element(app_stream), auditor()))
			{
				// Capture the tag name before get_text(node) advances the
				// single-pass reader and invalidates `node`.
				const std::string node_name{node.name()};

				if (node_name == "Pages")
					meta.page_count = convert::try_to<int>(get_text(node));
				else if (node_name == "Words")
					meta.word_count = convert::try_to<int>(get_text(node));
			}
		}
		catch (const std::exception&)
		{
			std::throw_with_nested(DF0_MAKE_ERROR(std::make_pair("file_name", "docProps/app.xml")));
		}
	}
	if (!meta.page_count)
	{
		if (zipfile.exists("ppt/presentation.xml"))
		{
			int page_count = 0;
			for (int i = 1; zipfile.exists("ppt/slides/slide" + std::to_string(i) + ".xml"); i++)
				page_count++;
			meta.page_count = page_count;
		}
		else if (zipfile.exists("content.xml"))
		{
			std::string content;
			const bool content_read_ok = zipfile.read_all(
				"content.xml",
				[&content](std::span<const std::byte> chunk)
				{
					content.append(
						reinterpret_cast<const char*>(chunk.data()),
						chunk.size());
				});
			if (content_read_ok &&
				(content.find("<office:presentation") != std::string::npos ||
				content.find("<office:drawing") != std::string::npos))
			{
				int page_count = 0;
				std::string page_str = "<draw:page ";
				for (size_t pos = content.find(page_str); pos != std::string::npos;
						pos = content.find(page_str, pos + page_str.length()))
					page_count++;
				meta.page_count = page_count;
			}
		}
	}
	return meta;
}

template <safety_policy safety_level, typename auditor_type>
void parser<safety_level, auditor_type>::parse(const data_source& data, const message_callbacks& emit_message)
{
	audit::scope audit_scope{auditor(), [&]{ return "data"_v = data; }};
	scoped_context_stack_push base_context_guard{*this, emit_message};
	scoped::stack_push<detail::context> context_guard{m_context_stack, detail::context{emit_message}};
	parse(data, xml_parse_mode::PARSE_XML, emit_message);
}

template <safety_policy safety_level, typename auditor_type>
continuation parser<safety_level, auditor_type>::operator()(message_ptr msg, const message_callbacks& emit_message)
{
	audit::scope audit_scope{auditor(), [&]{ return "msg"_v = msg; }};
	if (!msg->is<data_source>())
		return emit_message(std::move(msg));

	auto& data = msg->get<data_source>();
	data.assert_not_encrypted();

	if (!data.has_highest_confidence_mime_type_in(df0::odf_ooxml::detail::supported_mime_types()))
		return emit_message(std::move(msg));

	parse(data, emit_message);
	return continuation::proceed;
}

} // namespace df0::odf_ooxml::native::inlined

#endif // DF0_ODF_OOXML_NATIVE_INLINED_PARSER_HPP
