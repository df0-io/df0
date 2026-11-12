/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_XML_READER_H
#define DF0_XML_READER_H

#include "safety_policy.h"
#include <exception>
#include <limits>
#include <memory>
#include <mutex>
#include <string_view>
#include "checked.h"
#include "error_tags.h"
#include "not_null.h"
#include "ranged.h"
#include "throw_if.h"
#include "xml_export.h"
#include <libxml/xmlreader.h>

namespace df0::xml
{
/**
 * @brief Options for handling blank nodes in the XML reader.
 */
enum class reader_blanks { keep, ignore };
/**
 * @brief Represents the type of an XML node.
 */
enum class node_type
{
	none = 0,
	element = 1,
	attribute = 2,
	text = 3,
	cdata = 4,
	entity_reference = 5,
	entity = 6,
	processing_instruction = 7,
	comment = 8,
	document = 9,
	document_type = 10,
	document_fragment = 11,
	notation = 12,
	whitespace = 13,
	significant_whitespace = 14,
	end_element = 15,
	end_entity = 16,
	xml_declaration = 17
};

/**
 * @brief A forward-only, non-cached XML reader.
 * 
 * This class provides a wrapper around libxml2's xmlTextReader, offering a modern C++ interface
 * with configurable safety policies.
 * 
 * @tparam safety_level The safety policy to use (strict or relaxed).
 * @warning This is a single-pass reader. Once the reader advances, previous nodes cannot be revisited.
 * @sa @ref xml_parsing_example.cpp "XML parsing example"
 */
template <safety_policy safety_level = default_safety_level>
class DF0_XML_EXPORT reader
{
public:
	/**
	 * @brief Constructs a reader from a string view.
	 * @param xml_sv The XML content to parse.
	 * @param blanks_option Specifies whether to keep or ignore blank nodes (default: keep).
	 */
	explicit reader(std::string_view xml_sv, reader_blanks blanks_option = reader_blanks::keep);

	// Public low-level methods
	/**
	 * @brief Advances the reader to the next node.
	 * @return true if a node was read, false if the end of the document was reached.
	 */
	bool read_next() const;
	/**
	 * @brief Returns the content of the current node (e.g., text inside an element).
	 */
	std::string_view content() const;
	/**
	 * @brief Returns the local name of the current node.
	 */
	std::string_view name() const;
	/**
	 * @brief Returns the full name (including namespace) of the current node.
	 */
	std::string_view full_name() const;
	/**
	 * @brief Returns the string value of the current node (concatenated text of children).
	 */
	std::string_view string_value() const;
	// Attribute traversal methods
	/**
	 * @brief Moves the reader to the first attribute of the current element.
	 * @return true if successful, false if no attributes exist.
	 */
	bool move_to_first_attribute() const;
	/**
	 * @brief Moves the reader to the next attribute.
	 * @return true if successful, false if no more attributes exist.
	 */
	bool move_to_next_attribute() const;
	/**
	 * @brief Moves the reader back to the element containing the attributes.
	 * @throws df0::error In strict mode, throws if the operation fails (e.g., reader is not positioned on an attribute).
	 */
	void move_to_element() const noexcept(safety_level == relaxed);

	/**
	 * @brief Returns the depth of the current node in the XML tree.
	 */
	non_negative<int, safety_level> depth() const;

	/**
	 * @brief Returns the type of the current node.
	 */
	node_type type() const;

private:
	mutable not_null<
		std::unique_ptr<xmlTextReader, void (*)(xmlTextReaderPtr)>,
		safety_level>
		m_reader{nullptr, &xmlFreeTextReader};

	mutable checked<
		std::unique_ptr<xmlChar, void (*)(void*)>,
		safety_level>
		m_string_value_buffer{nullptr, xmlFree};

	std::exception_ptr m_callback_exception;

	bool should_skip() const;
};

namespace detail
{

inline int to_libxml_parse_options(reader_blanks blanks_option)
{
	int libxml_options = 0; // XML_PARSE_NOBLANKS is a libxml2 constant
	if (blanks_option == reader_blanks::ignore)
		libxml_options |= XML_PARSE_NOBLANKS;

	return libxml_options;
}

class lib_xml2_init_and_cleanup final
{
	public:
		lib_xml2_init_and_cleanup() { xmlInitParser(); }
		~lib_xml2_init_and_cleanup() { xmlCleanupParser(); }
};

inline std::unique_ptr<xmlTextReader, decltype(&xmlFreeTextReader)>
make_xml_text_reader_safely(std::string_view xml, reader_blanks blanks_option)
{
	static std::mutex s_xml_parser_init_mutex;
	static lib_xml2_init_and_cleanup s_init_and_cleanup{};
	std::lock_guard<std::mutex> xml_parser_init_mutex_lock(s_xml_parser_init_mutex);
	const int final_options = to_libxml_parse_options(blanks_option) | XML_PARSE_NOERROR | XML_PARSE_NOWARNING;
	throw_if (xml.size() > static_cast<size_t>(std::numeric_limits<int>::max()), "XML input too large for libxml2");
	return std::unique_ptr<xmlTextReader, decltype(&xmlFreeTextReader)>(
		xmlReaderForMemory(xml.data(), static_cast<int>(xml.size()), nullptr, nullptr, final_options),
		&xmlFreeTextReader);
}

} // namespace detail

template<safety_policy safety_level>
reader<safety_level>::reader(std::string_view xml_sv, reader_blanks blanks_option)
	: m_reader(detail::make_xml_text_reader_safely(xml_sv, blanks_option)) {}

template<safety_policy safety_level>
bool reader<safety_level>::read_next() const
{
	do
	{
		const ranged<-1, 1, int, safety_level> api_result{xmlTextReaderRead(m_reader.get())};

		if (api_result == 0) // EOF
			return false;

		if (api_result == -1 && m_callback_exception)
			std::rethrow_exception(m_callback_exception);

		throw_if(api_result != 1, "xmlTextReaderRead failed", errors::uninterpretable_data{});
	}
	while (should_skip());
	return true;
}

template<safety_policy safety_level>
bool reader<safety_level>::should_skip() const
{
	return type() == xml::node_type::processing_instruction;
}

template<safety_policy safety_level>
std::string_view reader<safety_level>::content() const
{
	const xmlChar* val = xmlTextReaderConstValue(m_reader.get());
	return val ? reinterpret_cast<const char*>(val) : "";
}

template<safety_policy safety_level>
std::string_view reader<safety_level>::name() const
{
	const xmlChar* val = xmlTextReaderConstLocalName(m_reader.get());
	return val ? reinterpret_cast<const char*>(val) : "";
}

template<safety_policy safety_level>
std::string_view reader<safety_level>::full_name() const
{
	const xmlChar* val = xmlTextReaderConstName(m_reader.get());
	return val ? reinterpret_cast<const char*>(val) : "";
}

template<safety_policy safety_level>
std::string_view reader<safety_level>::string_value() const
{
	// xmlTextReaderReadString returns the content of an element as a single string.
	// It's the correct streaming equivalent of xmlNodeListGetString.
	m_string_value_buffer.reset(xmlTextReaderReadString(m_reader.get()));
	if (!m_string_value_buffer)
		return "";
	return (const char*)m_string_value_buffer.get();
}

template<safety_policy safety_level>
bool reader<safety_level>::move_to_first_attribute() const
{
	const ranged<-1, 1, int, safety_level> api_result{xmlTextReaderMoveToFirstAttribute(m_reader.get())};
	const ranged<0, 1, int, safety_level> valid_result{api_result};
	return valid_result == 1;
}

template<safety_policy safety_level>
bool reader<safety_level>::move_to_next_attribute() const
{
	const ranged<-1, 1, int, safety_level> api_result{xmlTextReaderMoveToNextAttribute(m_reader.get())};
	const ranged<0, 1, int, safety_level> valid_result{api_result};
	return valid_result == 1;
}

template<safety_policy safety_level>
void reader<safety_level>::move_to_element() const noexcept(safety_level == relaxed)
{
	// This is a cleanup operation. A failure indicates a logic error in an iterator, not a runtime error.
	const ranged<-1, 1, int, safety_level> api_result{xmlTextReaderMoveToElement(m_reader.get())};
	[[maybe_unused]] const ranged<0, 1, int, safety_level> valid_result{api_result};
}

template<safety_policy safety_level>
non_negative<int, safety_level> reader<safety_level>::depth() const
{
	const at_least<-1, int, safety_level> api_result{xmlTextReaderDepth(m_reader.get())};
	const non_negative<int, safety_level> valid_result{api_result};
	return valid_result;
}

template<safety_policy safety_level>
node_type reader<safety_level>::type() const
{
	const ranged<-1, 17, int, safety_level> api_result{xmlTextReaderNodeType(m_reader.get())};
	const ranged<0, 17, int, safety_level> valid_result{api_result};
	return static_cast<xml::node_type>(valid_result.get());
}

extern template class DF0_XML_EXPORT reader<strict>;
extern template class DF0_XML_EXPORT reader<relaxed>;

} // namespace df0::xml

#endif // DF0_XML_READER_H
