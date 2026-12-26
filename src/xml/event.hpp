/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_XML_EVENT_HPP
#define DF0_XML_EVENT_HPP

#include <string_view>

namespace df0::xml
{

/**
 * @brief Event emitted when an XML element is opened.
 *
 * @note Views are valid only until the next call into the same cursor
 *       (`[API-STREAM-PULL_EVENT]`). `attributes_raw` is a raw source slice
 *       and normally remains stable for the lifetime of the input payload.
 */
struct begin_element
{
	std::string_view name;
	std::string_view full_name;
	std::string_view attributes_raw;
	int depth = 0;
};

/** @brief Event emitted when an XML element is closed. */
struct end_element
{
	std::string_view name;
	std::string_view full_name;
	int depth = 0;
};

/**
 * @brief Event emitted for character data between tags.
 *
 * @note A logical XML text run may be emitted as multiple `text` events.
 *       Predefined XML entities (`&amp;`, `&lt;`, `&gt;`, `&quot;`,
 *       `&apos;`) are decoded and may be delivered as separate events.
 *       Receivers must concatenate consecutive `text` events when a
 *       single logical text value is required. Line endings in ordinary
 *       text are normalized (CR and CRLF become LF).
 * @note Views are valid only until the next call into the same cursor.
 *       Decoded numeric character references point into fixed,
 *       cursor-owned storage and must not be retained across calls.
 */
struct text
{
	std::string_view content;
	int depth = 0;
};

/** @brief Event emitted for CDATA sections. */
struct cdata
{
	std::string_view content;
	int depth = 0;
};

/** @brief Event emitted for XML comments. */
struct comment
{
	std::string_view content;
	int depth = 0;
};

/** @brief Event emitted for processing instructions. */
struct processing_instruction
{
	std::string_view name;
	int depth = 0;
};

/** @brief Event emitted for the XML declaration `<?xml ... ?>`. */
struct xml_declaration
{
	std::string_view name;
	int depth = 0;
};

/** @brief Event emitted for a `<!DOCTYPE ...>` declaration. */
struct doctype
{
	int depth = 0;
};

} // namespace df0::xml

#endif // DF0_XML_EVENT_HPP
