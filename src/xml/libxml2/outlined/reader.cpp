/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "xml/libxml2/outlined/reader.hpp"

#include <libxml/xmlreader.h>

#include <limits>
#include <mutex>

#include "error_tags.h"
#include "throw_if.h"

namespace df0::xml::libxml2::outlined
{

namespace
{

class lib_xml2_init_and_cleanup final
{
public:
    lib_xml2_init_and_cleanup()
    {
        xmlInitParser();
    }

    ~lib_xml2_init_and_cleanup()
    {
        xmlCleanupParser();
    }
};

std::mutex& xml_parser_init_mutex()
{
    static std::mutex mutex;
    return mutex;
}

void ensure_libxml2_initialized_once()
{
    static lib_xml2_init_and_cleanup init_and_cleanup;
    (void)init_and_cleanup;
}

int parse_options(bool ignore_blanks)
{
    int options = XML_PARSE_NOERROR | XML_PARSE_NOWARNING;
    if (ignore_blanks)
        options |= XML_PARSE_NOBLANKS;
    return options;
}

} // anonymous namespace

void reader::destroy(void* reader) noexcept
{
    xmlFreeTextReader(static_cast<xmlTextReaderPtr>(reader));
}

reader::reader(std::string_view xml, bool ignore_blanks)
    : m_reader(nullptr, &reader::destroy)
{
    throw_if(
        xml.size() > static_cast<size_t>(std::numeric_limits<int>::max()),
        "XML input too large for libxml2");

    std::lock_guard<std::mutex> lock{xml_parser_init_mutex()};
    ensure_libxml2_initialized_once();

    xmlTextReaderPtr raw_reader = xmlReaderForMemory(
        xml.data(),
        static_cast<int>(xml.size()),
        nullptr,
        nullptr,
        parse_options(ignore_blanks));

    throw_if(raw_reader == nullptr, "xmlReaderForMemory failed");

    m_reader.reset(raw_reader);
}

reader::~reader() = default;

reader::reader(reader&&) noexcept = default;
reader& reader::operator=(reader&&) noexcept = default;

int reader::read_next()
{
    return xmlTextReaderRead(static_cast<xmlTextReaderPtr>(m_reader.get()));
}

const char* reader::content() const noexcept
{
    const auto* value = xmlTextReaderConstValue(
        static_cast<xmlTextReaderPtr>(m_reader.get()));
    return value ? reinterpret_cast<const char*>(value) : "";
}

const char* reader::name() const noexcept
{
    const auto* value = xmlTextReaderConstLocalName(
        static_cast<xmlTextReaderPtr>(m_reader.get()));
    return value ? reinterpret_cast<const char*>(value) : "";
}

const char* reader::full_name() const noexcept
{
    const auto* value = xmlTextReaderConstName(
        static_cast<xmlTextReaderPtr>(m_reader.get()));
    return value ? reinterpret_cast<const char*>(value) : "";
}

std::string_view reader::string_value()
{
    xmlChar* raw = xmlTextReaderReadString(
        static_cast<xmlTextReaderPtr>(m_reader.get()));
    if (raw == nullptr)
        return {};
    m_string_value.assign(reinterpret_cast<const char*>(raw));
    xmlFree(raw);
    return m_string_value;
}

int reader::move_to_first_attribute()
{
    return xmlTextReaderMoveToFirstAttribute(
        static_cast<xmlTextReaderPtr>(m_reader.get()));
}

int reader::move_to_next_attribute()
{
    return xmlTextReaderMoveToNextAttribute(
        static_cast<xmlTextReaderPtr>(m_reader.get()));
}

int reader::move_to_element()
{
    return xmlTextReaderMoveToElement(
        static_cast<xmlTextReaderPtr>(m_reader.get()));
}

int reader::depth() const noexcept
{
    return xmlTextReaderDepth(
        static_cast<xmlTextReaderPtr>(m_reader.get()));
}

int reader::node_type() const noexcept
{
    return xmlTextReaderNodeType(
        static_cast<xmlTextReaderPtr>(m_reader.get()));
}

} // namespace df0::xml::libxml2::outlined
