/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_XML_LIBXML2_OUTLINED_READER_HPP
#define DF0_XML_LIBXML2_OUTLINED_READER_HPP

#include "df0/xml/export.hpp"

#include <exception>
#include <memory>
#include <string>
#include <string_view>

namespace df0::xml::libxml2::outlined
{

/**
 * @brief Outlined libxml2-backed forward-only XML reader.
 *
 * This class is a narrow mechanical bridge. It exposes only the fixed
 * operation set required by the public `df0::xml::reader` facade, and
 * intentionally does not include `<libxml/xmlreader.h>` so that libxml2
 * symbols, macros, and headers never leak through the public API.
 *
 * @note This is a single-pass reader. Once advanced, previous nodes
 * cannot be revisited.
 * @note The returned `const char*` and `std::string_view` results from
 * `content()`, `name()`, `full_name()`, and `string_value()` point into
 * either the source payload or the reader's internal buffer, respectively.
 */
class DF0_XML_EXPORT reader
{
public:
    /**
     * @brief Constructs the underlying libxml2 text reader over the given buffer.
     * @param xml The XML payload to parse. Must outlive this reader.
     * @param ignore_blanks If true, blank nodes are suppressed.
     */
    explicit reader(std::string_view xml, bool ignore_blanks);
    ~reader();

    reader(const reader&) = delete;
    reader& operator=(const reader&) = delete;

    reader(reader&&) noexcept;
    reader& operator=(reader&&) noexcept;

    /**
     * @brief Advances to the next node.
     * @return 1 on success, 0 at end of document, -1 on error.
     */
    int read_next();

    /**
     * @brief Returns the current node's content.
     * @note The returned pointer points directly into the source payload or
     *       the libxml2 internal buffer; it is valid until the next read.
     */
    const char* content() const noexcept;

    /**
     * @brief Returns the local name of the current node.
     * @note The returned pointer is valid until the next read.
     */
    const char* name() const noexcept;

    /**
     * @brief Returns the namespaced full name of the current node.
     * @note The returned pointer is valid until the next read.
     */
    const char* full_name() const noexcept;

    /**
     * @brief Returns the string value (concatenated descendant text).
     * @note The returned view points into this reader's internal buffer and
     *       remains valid until the next call to `string_value()`.
     */
    std::string_view string_value();

    /// @return 1 on success, 0 if no attribute exists, -1 on error.
    int move_to_first_attribute();
    /// @return 1 on success, 0 if no next attribute exists, -1 on error.
    int move_to_next_attribute();
    /// @return 1 on success, -1 on error.
    int move_to_element();

    /// @brief Returns the depth of the current node.
    int depth() const noexcept;

    /// @brief Returns the libxml2 node type of the current node.
    int node_type() const noexcept;

private:
    using reader_ptr = std::unique_ptr<void, void(*)(void*)>;

    static void destroy(void* reader) noexcept;

    reader_ptr m_reader;
    std::string m_string_value;
    std::exception_ptr m_callback_exception;
};

} // namespace df0::xml::libxml2::outlined

#endif // DF0_XML_LIBXML2_OUTLINED_READER_HPP
