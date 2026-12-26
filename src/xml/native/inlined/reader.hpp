/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_XML_NATIVE_INLINED_READER_HPP
#define DF0_XML_NATIVE_INLINED_READER_HPP

#include "../../../safety_policy.h"
#include "../../../error_tags.h"
#include "../../../make_error.h"
#include "../../../ranged.h"
#include "../../../stream/step_result.hpp"
#include "../../../xml_attribute_ref.h"
#include "../../../xml_iterator_state.h"
#include "../../concepts/xml_source.hpp"
#include "../../event.hpp"

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <string_view>
#include <type_traits>

namespace df0::xml
{

/**
 * @brief Blank-node handling policy for the XML reader.
 */
enum class reader_blanks { keep, ignore };

/**
 * @brief Parser behaviour selector for the native XML reader.
 *
 * @note `strict` rejects malformed XML with `errors::uninterpretable_data{}`.
 * @note `lenient` performs best-effort recovery: closes unclosed elements at
 *       EOF, ignores text after the root, and skips mismatched closing tags.
 */
enum class reader_policy
{
	strict,
	lenient
};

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

namespace native::inlined
{

/**
 * @brief Compile-time maximum nesting depth tracked by the native reader.
 *
 * @note This limit exists to keep the reader's state within the deterministic
 *       stack budget. Input deeper than this is rejected with
 *       `errors::uninterpretable_data{}` in `strict` mode.
 */
inline constexpr std::size_t xml_max_depth = 64;

namespace detail
{

inline bool is_xml_name_start(char c) noexcept
{
	if (static_cast<unsigned char>(c) >= 0x80)
		return true;

	return (c >= 'a' && c <= 'z') ||
	       (c >= 'A' && c <= 'Z') ||
	       c == '_';
}

inline bool is_xml_name_char(char c) noexcept
{
	if (static_cast<unsigned char>(c) >= 0x80)
		return true;

	return is_xml_name_start(c) ||
	       (c >= '0' && c <= '9') ||
	       c == '-' || c == '.' || c == ':';
}

inline bool is_xml_ws(char c) noexcept
{
	return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

inline bool is_blank_text(std::string_view s) noexcept
{
	for (char c: s)
		if (!is_xml_ws(c))
			return false;
	return true;
}

inline bool is_valid_xml_char(char32_t cp) noexcept
{
	return cp == 0x9 ||
	       cp == 0xA ||
	       cp == 0xD ||
	       (cp >= 0x20 && cp <= 0xD7FF) ||
	       (cp >= 0xE000 && cp <= 0xFFFD) ||
	       (cp >= 0x10000 && cp <= 0x10FFFF);
}

inline std::size_t encode_utf8(char32_t cp, std::array<char, 4>& out) noexcept
{
	if (cp <= 0x7F)
	{
		out[0] = static_cast<char>(cp);
		return 1;
	}
	if (cp <= 0x7FF)
	{
		out[0] = static_cast<char>(0xC0 | (cp >> 6));
		out[1] = static_cast<char>(0x80 | (cp & 0x3F));
		return 2;
	}
	if (cp <= 0xFFFF)
	{
		out[0] = static_cast<char>(0xE0 | (cp >> 12));
		out[1] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
		out[2] = static_cast<char>(0x80 | (cp & 0x3F));
		return 3;
	}
	if (cp <= 0x10FFFF)
	{
		out[0] = static_cast<char>(0xF0 | (cp >> 18));
		out[1] = static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
		out[2] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
		out[3] = static_cast<char>(0x80 | (cp & 0x3F));
		return 4;
	}
	return 0;
}

inline constexpr std::string_view amp_lit   = "&";
inline constexpr std::string_view lt_lit    = "<";
inline constexpr std::string_view gt_lit    = ">";
inline constexpr std::string_view quot_lit  = "\"";
inline constexpr std::string_view apos_lit  = "'";

} // namespace detail

/**
 * @brief Deterministic native forward-only XML cursor.
 *
 * Single-pass, header-only, no hidden allocation. This is the primary
 * stateful XML event emitter and the streaming XML API.
 *
 * Views passed to `next(receiver)` are valid only until the next call
 * into the same cursor, as required by `[API-STREAM-PULL_EVENT]`.
 * Raw source slices may remain stable for the lifetime of the input
 * payload, but decoded numeric character references point into
 * cursor-owned fixed storage and must not be retained across calls.
 *
 * @tparam Source A source type satisfying
 *         `df0::xml::concepts::xml_source`. String-like sources use
 *         zero-copy views. Broader byte-source taxonomy support
 *         (`[API-STREAM-SOURCE-TAXONOMY]`) is future work and is not
 *         yet accepted by the public `xml_source` concept.
 * @tparam safety_level Safety policy used by returned strong types.
 * @tparam max_attribute_size Bounded attribute buffer for future
 *         stream-source support (see `[API-STREAM-CURSOR_NAMING]` and
 *         the component documentation). Not yet used by the string-like
 *         fast path.
 *
 * @note Malformed-input behaviour (`reader_policy::strict` vs
 *       `reader_policy::lenient`) is selected at construction time, so
 *       one cursor type serves both modes and interoperates with all
 *       existing XML views and parsers.
 * @note Range views (`children`, `descendants`, `nodes`, `attributes`)
 *       are in-memory adapters valid only for contiguous, synchronous
 *       XML sources. The primary API is `next(receiver)`.
 * @note This cursor is single-pass and non-copyable, including
 *       non-copyable/non-movable, because it may own its source while
 *       node/attribute views refer into that source
 *       (`[MEM-COPY-ZERO_DEFAULT]`).
 * @note This cursor is non-reentrant per
 *       `[API-STREAM-CURSOR_NON_REENTRANT]`: a call to `next()` from
 *       inside a receiver callback returns `step_result::error` and
 *       leaves the cursor state untouched.
 * @note Known limitations of the current native implementation:
 *       - Full Unicode XML-name validation is not implemented; any
 *         byte >= 0x80 is accepted as a name character.
 *       - CDATA line-ending normalization is not implemented.
 *       - Full UTF-8 well-formedness validation is not implemented
 *         beyond NUL-byte rejection in strict mode.
 *       - UTF-16 input is rejected rather than decoded.
 */
template<
	concepts::xml_source Source = std::string_view,
	safety_policy safety_level = default_safety_level,
	std::size_t max_attribute_size = 256>
class cursor
{
	static_assert(std::convertible_to<const Source&, std::string_view>,
		"df0::xml::cursor: streaming source support is pending; "
		"only string-like sources convertible to std::string_view are supported");
	static_assert(max_attribute_size > 0,
		"df0::xml::cursor: max_attribute_size must be positive");

public:
	explicit cursor(
		Source xml,
		reader_blanks blanks_option = reader_blanks::keep,
		reader_policy parse_policy = reader_policy::strict)
		: m_source(std::move(xml)),
		  m_xml(std::string_view{m_source}),
		  m_ignore_blanks(blanks_option == reader_blanks::ignore),
		  m_policy(parse_policy)
	{
		if (m_xml.size() >= 3 &&
		    static_cast<unsigned char>(m_xml[0]) == 0xEF &&
		    static_cast<unsigned char>(m_xml[1]) == 0xBB &&
		    static_cast<unsigned char>(m_xml[2]) == 0xBF)
		{
			m_xml.remove_prefix(3);
		}
		else if (m_xml.size() >= 2 &&
		         ((static_cast<unsigned char>(m_xml[0]) == 0xFF &&
		           static_cast<unsigned char>(m_xml[1]) == 0xFE) ||
		          (static_cast<unsigned char>(m_xml[0]) == 0xFE &&
		           static_cast<unsigned char>(m_xml[1]) == 0xFF)))
		{
			throw DF0_MAKE_ERROR(
				"UTF-16 XML is not yet supported by native XML cursor",
				errors::uninterpretable_data{});
		}

		if (m_policy == reader_policy::strict &&
		    m_xml.find('\0') != std::string_view::npos)
		{
			throw DF0_MAKE_ERROR(
				"XML source contains NUL byte",
				errors::uninterpretable_data{});
		}
	}

	cursor(const cursor&) = delete;
	cursor& operator=(const cursor&) = delete;
	cursor(cursor&&) = delete;
	cursor& operator=(cursor&&) = delete;

	/**
	 * @brief Advances the reader to the next event using the pull-driven cursor model.
	 *
	 * The receiver is a statically polymorphic callable invoked with one of the
	 * XML event types declared in `df0::xml`. If the receiver is invoked,
	 * `step_result::progress` is returned. Otherwise the reader either needs more
	 * input, is done, or encountered a structural error.
	 *
	 * @tparam Receiver Callable accepting an XML event by const reference.
	 * @param receiver Event sink callable.
	 * @return step_result describing the outcome.
	 */
	template<typename Receiver>
	df0::stream::step_result next(Receiver&& receiver);

	/**
	 * @brief Advances to the next node.
	 *
	 * Compatibility adapter implemented over `next()`. Populates the cached
	 * current-node state used by the range views.
	 *
	 * @return true if a node was produced, false at end of input.
	 * @throws df0::error on strict-mode malformed input.
	 */
	bool read_next();

	/// @brief Text content of the current node ("" for element nodes).
	std::string_view content() const noexcept { return m_content; }
	/// @brief Local (unprefixed) name of the current node.
	std::string_view name() const noexcept { return m_name; }
	/// @brief Fully qualified name of the current node including prefix.
	std::string_view full_name() const noexcept { return m_full_name; }
	/// @brief Raw attribute text of the current element (empty for non-elements).
	std::string_view raw_attributes() const noexcept { return m_attributes_raw; }

	/// @brief Returns the depth of the current node.
	/// @note Valid only after a successful `read_next()`.
	non_negative<int, safety_level> depth() const
	{
		const at_least<-1, int, safety_level> bounded{m_node_depth};
		return non_negative<int, safety_level>{bounded};
	}

	/// @brief Returns the type of the current node.
	node_type type() const noexcept { return m_type; }

	/// @brief Returns the stored parse exception after `next()` returned `error`.
	[[nodiscard]] std::exception_ptr parse_exception() const noexcept
	{
		return m_parse_exception;
	}

	/// @brief Accessor for the shared traversal state.
	bool node_ahead_flag() const noexcept { return m_state.m_node_ahead_flag; }
	/// @brief Mutator for the shared traversal state.
	void set_node_ahead_flag(bool value) noexcept { m_state.m_node_ahead_flag = value; }

	/// @brief Accessor for the shared traversal state object.
	iterator_state& state() noexcept { return m_state; }
	/// @brief Const accessor for the shared traversal state object.
	const iterator_state& state() const noexcept { return m_state; }

private:
	Source m_source;
	std::string_view m_xml;
	std::size_t m_pos = 0;
	bool m_ignore_blanks = false;
	reader_policy m_policy = reader_policy::strict;

	node_type m_type = node_type::none;
	int m_node_depth = -1;
	std::string_view m_content;
	std::string_view m_name;
	std::string_view m_full_name;
	std::string_view m_attributes_raw;

	int m_depth = -1;

	std::exception_ptr m_parse_exception;

	bool m_pending_end = false;
	std::string_view m_pending_end_name;
	std::string_view m_pending_end_full_name;

	bool m_at_end = false;
	bool m_in_next = false;

	// Per-depth open-element record. Offsets and lengths are stored as
	// std::size_t to avoid narrowing casts and 4 GiB input-size limits.
	struct open_name
	{
		std::size_t offset = 0;
		std::size_t length = 0;
	};
	std::array<open_name, xml_max_depth> m_open_names{};
	std::array<bool, xml_max_depth> m_has_child_content{};

	bool m_in_text = false;
	bool m_text_has_cr = false;
	std::size_t m_text_start = 0;
	std::size_t m_text_end = 0;
	std::size_t m_text_pos = 0;

	iterator_state m_state;

	std::array<char, 4> m_numeric_ref_buf{};
	bool m_root_started = false;
	bool m_root_closed = false;

	void skip_ws()
	{
		while (m_pos < m_xml.size() && detail::is_xml_ws(m_xml[m_pos]))
			m_pos++;
	}

	bool parse_name_into(std::size_t& pos, std::string_view& out) const noexcept
	{
		std::size_t s = pos;
		if (pos >= m_xml.size() || !detail::is_xml_name_start(m_xml[pos]))
			return false;
		pos++;
		while (pos < m_xml.size() && detail::is_xml_name_char(m_xml[pos]))
			pos++;
		out = m_xml.substr(s, pos - s);
		return true;
	}

	void split_name(std::string_view full, std::string_view& local) const noexcept
	{
		const auto c = full.find(':');
		local = (c == std::string_view::npos) ? full : full.substr(c + 1);
	}

	void malformed()
	{
		if (m_policy == reader_policy::strict)
		{
			throw DF0_MAKE_ERROR("Malformed XML", errors::uninterpretable_data{});
		}

		// Lenient: stop scanning and let EOF recovery close open elements.
		m_pos = m_xml.size();
		m_in_text = false;
	}

	template<typename Receiver>
	bool try_emit_text_chunk(Receiver&& receiver);

	template<typename Receiver>
	df0::stream::step_result next_impl(Receiver&& receiver);

	template<typename Event>
	void store_event(Event&& event);
};

template<concepts::xml_source Source, safety_policy safety_level, std::size_t max_attribute_size>
template<typename Receiver>
bool cursor<Source, safety_level, max_attribute_size>::try_emit_text_chunk(
	Receiver&& receiver)
{
	if (!m_in_text || m_text_pos >= m_text_end)
	{
		m_in_text = false;
		return false;
	}

	const std::size_t amp = m_xml.find('&', m_text_pos);
	const std::size_t cr = m_text_has_cr
		? m_xml.find('\r', m_text_pos)
		: std::string_view::npos;

	const std::size_t amp_pos =
		(amp == std::string_view::npos || amp >= m_text_end)
			? m_text_end
			: amp;
	const std::size_t cr_pos =
		(cr == std::string_view::npos || cr >= m_text_end)
			? m_text_end
			: cr;

	const std::size_t stop = amp_pos < cr_pos ? amp_pos : cr_pos;

	if (stop > m_text_pos)
	{
		receiver(xml::text{
			m_xml.substr(m_text_pos, stop - m_text_pos),
			m_depth + 1});

		m_text_pos = stop;
		return true;
	}

	if (m_text_pos >= m_text_end)
	{
		m_in_text = false;
		return false;
	}

	if (m_xml[m_text_pos] == '\r')
	{
		// XML 1.0 line-ending normalization: CR and CRLF become LF.
		receiver(xml::text{"\n", m_depth + 1});
		++m_text_pos;

		if (m_text_pos < m_text_end && m_xml[m_text_pos] == '\n')
			++m_text_pos;

		return true;
	}

	if (m_xml[m_text_pos] != '&')
	{
		// Defensive: no other text boundary is handled here.
		m_in_text = false;
		return false;
	}

	const std::size_t semi = m_xml.find(';', m_text_pos + 1);

	if (semi == std::string_view::npos || semi >= m_text_end)
	{
		if (m_policy == reader_policy::strict)
		{
			throw DF0_MAKE_ERROR(
				"Invalid XML character/entity reference",
				errors::uninterpretable_data{});
		}

		receiver(xml::text{
			m_xml.substr(m_text_pos, m_text_end - m_text_pos),
			m_depth + 1});

		m_in_text = false;
		return true;
	}

	const std::string_view entity = m_xml.substr(m_text_pos, semi - m_text_pos + 1);

	std::string_view decoded;

	if (entity.size() > 3 && entity[1] == '#' &&
	    entity[2] != 'x')
	{
		const auto digits = entity.substr(2, entity.size() - 3);
		char32_t cp = 0;
		bool valid = !digits.empty();

		for (char c : digits)
		{
			if (c < '0' || c > '9')
			{
				valid = false;
				break;
			}
			cp = cp * 10 + static_cast<char32_t>(c - '0');
			if (cp > 0x10FFFF)
			{
				valid = false;
				break;
			}
		}

		if (valid && !detail::is_valid_xml_char(cp))
			valid = false;

		if (valid)
		{
			const auto len = detail::encode_utf8(cp, m_numeric_ref_buf);
			decoded = std::string_view{
				m_numeric_ref_buf.data(),
				len};
		}
		else
		{
			if (m_policy == reader_policy::strict)
			{
				throw DF0_MAKE_ERROR(
					"Invalid XML character/entity reference",
					errors::uninterpretable_data{});
			}

			decoded = entity;
		}
	}
	else if (entity.size() > 4 &&
	         entity[1] == '#' &&
	         entity[2] == 'x')
	{
		const auto digits = entity.substr(3, entity.size() - 4);
		char32_t cp = 0;
		bool valid = !digits.empty();

		for (char c : digits)
		{
			const auto hex_value = [](char h) -> int {
				if (h >= '0' && h <= '9') return h - '0';
				if (h >= 'a' && h <= 'f') return h - 'a' + 10;
				if (h >= 'A' && h <= 'F') return h - 'A' + 10;
				return -1;
			}(c);

			if (hex_value < 0)
			{
				valid = false;
				break;
			}

			cp = cp * 16 + static_cast<char32_t>(hex_value);
			if (cp > 0x10FFFF)
			{
				valid = false;
				break;
			}
		}

		if (valid && !detail::is_valid_xml_char(cp))
			valid = false;

		if (valid)
		{
			const auto len = detail::encode_utf8(cp, m_numeric_ref_buf);
			decoded = std::string_view{
				m_numeric_ref_buf.data(),
				len};
		}
		else
		{
			if (m_policy == reader_policy::strict)
			{
				throw DF0_MAKE_ERROR(
					"Invalid XML character/entity reference",
					errors::uninterpretable_data{});
			}

			decoded = entity;
		}
	}
	else if (entity == "&amp;")
		decoded = detail::amp_lit;
	else if (entity == "&lt;")
		decoded = detail::lt_lit;
	else if (entity == "&gt;")
		decoded = detail::gt_lit;
	else if (entity == "&quot;")
		decoded = detail::quot_lit;
	else if (entity == "&apos;")
		decoded = detail::apos_lit;
	else
	{
		if (m_policy == reader_policy::strict)
		{
			throw DF0_MAKE_ERROR(
				"Invalid XML character/entity reference",
				errors::uninterpretable_data{});
		}

		decoded = entity; // Unknown entity: preserve the raw source sequence.
	}

	receiver(xml::text{decoded, m_depth + 1});
	m_text_pos = semi + 1;
	return true;
}

template<concepts::xml_source Source, safety_policy safety_level, std::size_t max_attribute_size>
template<typename Receiver>
df0::stream::step_result cursor<Source, safety_level, max_attribute_size>::next_impl(Receiver&& receiver)
{
	if (m_pending_end)
	{
		const int d = m_depth;
		const int closed_depth = m_depth;
		m_depth--;
		if (closed_depth == 0)
			m_root_closed = true;
		m_pending_end = false;
		receiver(xml::end_element{m_pending_end_name, m_pending_end_full_name, d});
		return df0::stream::step_result::progress;
	}

	if (m_in_text)
	{
		if (try_emit_text_chunk(receiver))
			return df0::stream::step_result::progress;

		// No chunk remained. Fall through to normal XML scanning.
	}

	if (m_at_end)
		return df0::stream::step_result::done;

	for (;;)
	{
		if (m_at_end)
			break;

		if (m_pos >= m_xml.size())
			break;

		if (m_xml[m_pos] == '<')
		{
			if (m_pos + 1 >= m_xml.size())
			{
				malformed();
				continue;
			}
			const char n = m_xml[m_pos + 1];

			if (n == '!')
			{
				// Comment
				if (m_pos + 3 < m_xml.size() && m_xml[m_pos + 2] == '-' && m_xml[m_pos + 3] == '-')
				{
					const std::size_t cstart = m_pos + 4;
					const std::size_t cend = m_xml.find("-->", cstart);
					if (cend == std::string_view::npos)
					{
						malformed();
						continue;
					}

					const std::string_view comment_content =
						m_xml.substr(cstart, cend - cstart);

					// XML 1.0 comment production forbids "--" inside
					// content and forbids content ending with "-".
					if (m_policy == reader_policy::strict &&
					    (comment_content.find("--") != std::string_view::npos ||
					     (!comment_content.empty() && comment_content.back() == '-')))
					{
						throw DF0_MAKE_ERROR(
							"Invalid XML comment content",
							errors::uninterpretable_data{});
					}

					m_pos = cend + 3;
					if (m_depth >= 0)
						m_has_child_content[m_depth] = true;
					receiver(xml::comment{comment_content, m_depth + 1});
					return df0::stream::step_result::progress;
				}
				// CDATA
				if (m_pos + 8 < m_xml.size() &&
				    m_xml.substr(m_pos + 2, 7) == "[CDATA[")
				{
					const std::size_t cstart = m_pos + 9;
					const std::size_t cend = m_xml.find("]]>", cstart);
					if (cend == std::string_view::npos)
					{
						malformed();
						continue;
					}
					m_pos = cend + 3;

					if (m_depth < 0)
					{
						// CDATA is only legal inside element content.
						// Outside the document element it is malformed
						// in strict mode and ignored in lenient mode.
						if (m_policy == reader_policy::strict)
						{
							throw DF0_MAKE_ERROR(
								"CDATA outside document element",
								errors::uninterpretable_data{});
						}
						continue;
					}

					m_has_child_content[m_depth] = true;
					receiver(xml::cdata{m_xml.substr(cstart, cend - cstart), m_depth + 1});
					return df0::stream::step_result::progress;
				}
				// DOCTYPE declaration.
				//
				// A generic XML parser must accept valid DOCTYPE
				// declarations. The DTD's internal subset and external
				// identifiers are parsed structurally and then ignored:
				// the cursor never resolves custom entities and decodes
				// only the five predefined entities plus numeric
				// character references, so a DOCTYPE cannot trigger any
				// entity expansion.
				//
				// Any other `<!...>` declaration is not valid outside a
				// DTD: rejected in strict mode, skipped in lenient mode.
				const bool is_doctype =
					m_pos + 9 <= m_xml.size() &&
					m_xml.substr(m_pos + 2, 7) == "DOCTYPE";

				if (!is_doctype)
				{
					if (m_policy == reader_policy::strict)
					{
						throw DF0_MAKE_ERROR(
							"Unknown XML declaration",
							errors::uninterpretable_data{});
					}

					// Lenient: skip the unknown declaration and continue.
					const std::size_t end = m_xml.find('>', m_pos + 2);
					if (end == std::string_view::npos)
					{
						malformed();
						continue;
					}
					m_pos = end + 1;
					continue;
				}

				// First pass: find the end of the DOCTYPE header while
				// skipping quoted system/public identifiers. A '[' defers
				// the internal subset to the bracket-aware scan below.
				std::size_t dend = m_pos + 9;
				char doctype_quote = 0;

				while (dend < m_xml.size())
				{
					const char c = m_xml[dend];

					if (doctype_quote != 0)
					{
						if (c == doctype_quote)
							doctype_quote = 0;
					}
					else if (c == '"' || c == '\'')
					{
						doctype_quote = c;
					}
					else if (c == '[' || c == '>')
					{
						break;
					}

					++dend;
				}

				if (dend >= m_xml.size())
				{
					malformed();
					continue;
				}

				if (m_xml[dend] == '[')
				{
					// Internal subset: scan to the matching ']' with
					// quote and nested-bracket awareness, then require
					// the declaration to close with '>'.
					int bracket_depth = 1;
					char dq = 0;
					std::size_t i = dend + 1;
					std::size_t close = std::string_view::npos;

					while (i < m_xml.size())
					{
						const char c = m_xml[i];

						if (dq != 0)
						{
							if (c == dq)
								dq = 0;
						}
						else if (c == '"' || c == '\'')
						{
							dq = c;
						}
						else if (c == '[')
						{
							++bracket_depth;
						}
						else if (c == ']')
						{
							--bracket_depth;

							if (bracket_depth == 0)
							{
								std::size_t after = i + 1;
								while (after < m_xml.size() &&
								       detail::is_xml_ws(m_xml[after]))
									++after;

								if (after >= m_xml.size() ||
								    m_xml[after] != '>')
									break;

								close = after;
								break;
							}
						}

						++i;
					}

					if (close == std::string_view::npos)
					{
						malformed();
						continue;
					}

					dend = close;
				}

				m_pos = dend + 1;
				if (m_depth >= 0)
					m_has_child_content[m_depth] = true;
				receiver(xml::doctype{m_depth + 1});
				return df0::stream::step_result::progress;
			}

			if (n == '?')
			{
				const std::size_t pend = m_xml.find("?>", m_pos + 2);
				if (pend == std::string_view::npos)
				{
					malformed();
					continue;
				}

				std::size_t target_pos = m_pos + 2;
				std::string_view pi_name;
				if (!parse_name_into(target_pos, pi_name))
				{
					malformed();
					continue;
				}

				// Reserved target "xml" (any ASCII case) must be a valid
				// XML declaration: exact lowercase spelling, at document
				// position 0, before any root element, and with a valid
				// version/encoding/standalone prefix.
				const bool is_reserved_target =
					pi_name.size() == 3 &&
					(pi_name[0] == 'x' || pi_name[0] == 'X') &&
					(pi_name[1] == 'm' || pi_name[1] == 'M') &&
					(pi_name[2] == 'l' || pi_name[2] == 'L');

				if (is_reserved_target)
				{
					const bool is_exact_xml =
						pi_name[0] == 'x' &&
						pi_name[1] == 'm' &&
						pi_name[2] == 'l';

					if (!is_exact_xml || m_pos != 0 ||
					    m_root_started || m_root_closed)
					{
						if (m_policy == reader_policy::strict)
						{
							throw DF0_MAKE_ERROR(
								"Invalid XML declaration",
								errors::uninterpretable_data{});
						}

						m_pos = pend + 2;
						continue;
					}

					const std::string_view decl_body =
						m_xml.substr(target_pos, pend - target_pos);

					bool decl_ok = true;
					bool has_version = false;
					bool encoding_seen = false;
					bool standalone_seen = false;
					std::size_t body_pos = 0;

					while (body_pos < decl_body.size())
					{
						while (body_pos < decl_body.size() &&
						       detail::is_xml_ws(decl_body[body_pos]))
						{
							++body_pos;
						}

						if (body_pos >= decl_body.size())
							break;

						std::string_view attr_name;
						std::string_view attr_value;

						if (!df0::xml::detail::parse_attribute_at(
								decl_body, body_pos, attr_name, attr_value))
						{
							decl_ok = false;
							break;
						}

						if (attr_name == "version")
						{
							if (has_version || attr_value != "1.0")
							{
								decl_ok = false;
								break;
							}
							has_version = true;
						}
						else if (attr_name == "encoding")
						{
							if (encoding_seen || attr_value != "UTF-8")
							{
								decl_ok = false;
								break;
							}
							encoding_seen = true;
						}
						else if (attr_name == "standalone")
						{
							if (standalone_seen ||
							    (attr_value != "yes" && attr_value != "no"))
							{
								decl_ok = false;
								break;
							}
							standalone_seen = true;
						}
						else
						{
							decl_ok = false;
							break;
						}
					}

					if (!has_version)
						decl_ok = false;

					if (!decl_ok)
					{
						if (m_policy == reader_policy::strict)
						{
							throw DF0_MAKE_ERROR(
								"Invalid XML declaration",
								errors::uninterpretable_data{});
						}

						m_pos = pend + 2;
						continue;
					}

					m_pos = pend + 2;
					receiver(xml::xml_declaration{pi_name, m_depth + 1});
					return df0::stream::step_result::progress;
				}

				m_pos = pend + 2;
				if (m_depth >= 0)
					m_has_child_content[m_depth] = true;
				receiver(xml::processing_instruction{pi_name, m_depth + 1});
				return df0::stream::step_result::progress;
			}

			if (n == '/')
			{
				// Closing tag
				std::size_t pos = m_pos + 2;
				std::string_view tag_name;
				if (!parse_name_into(pos, tag_name))
				{
					malformed();
					continue;
				}
				while (pos < m_xml.size() && detail::is_xml_ws(m_xml[pos]))
					++pos;
				if (pos >= m_xml.size() || m_xml[pos] != '>')
				{
					malformed();
					continue;
				}
				m_pos = pos + 1;

				if (m_depth < 0)
				{
					if (m_policy == reader_policy::strict)
					{
						throw DF0_MAKE_ERROR(
							"Unexpected closing tag",
							errors::uninterpretable_data{});
					}

					// lenient: skip stray closing tag
					continue;
				}

				const auto& expected_open = m_open_names[m_depth];
				const std::string_view expected_name =
					m_xml.substr(expected_open.offset, expected_open.length);

				if (expected_name != tag_name)
				{
					if (m_policy == reader_policy::strict)
					{
						throw DF0_MAKE_ERROR(
							"Mismatched closing tag",
							errors::uninterpretable_data{});
					}

					// lenient: ignore mismatched closing tag,
					// do not change the open-element stack
					continue;
				}

				// matching tag: close normally
				std::string_view local_name;
				split_name(tag_name, local_name);
				const int closed_depth = m_depth;
				const int d = m_depth;
				m_depth--;
				if (closed_depth == 0)
					m_root_closed = true;
				receiver(xml::end_element{local_name, tag_name, d});
				return df0::stream::step_result::progress;
			}

			// Opening tag
			std::size_t pos = m_pos + 1;
			const std::size_t name_start_in_xml = pos;
			std::string_view full_name;
			if (!parse_name_into(pos, full_name))
			{
				malformed();
				continue;
			}

			const std::size_t attr_start = pos;
			std::size_t attr_end = pos;
			std::size_t true_end = m_xml.size();
			bool self_closing = false;
			bool found = false;
			char quote = 0;

			while (pos < m_xml.size())
			{
				const char c = m_xml[pos];
				if (quote != 0)
				{
					if (c == quote)
						quote = 0;
					pos++;
					continue;
				}
				if (c == '"' || c == '\'')
				{
					quote = c;
					pos++;
					continue;
				}
				if (c == '>')
				{
					attr_end = pos;
					true_end = pos + 1;
					found = true;
					break;
				}
				if (c == '/' && pos + 1 < m_xml.size() && m_xml[pos + 1] == '>')
				{
					attr_end = pos;
					true_end = pos + 2;
					self_closing = true;
					found = true;
					break;
				}
				pos++;
			}

			if (!found)
			{
				malformed();
				continue;
			}

			if (m_depth + 1 >= static_cast<int>(xml_max_depth))
			{
				if (m_policy == reader_policy::strict)
				{
					throw DF0_MAKE_ERROR("XML depth limit exceeded",
					                     errors::uninterpretable_data{});
				}
				// lenient: skip this tag
				m_pos = true_end;
				continue;
			}

			if (m_depth == -1)
			{
				if (m_root_started || m_root_closed)
				{
					if (m_policy == reader_policy::strict)
					{
						throw DF0_MAKE_ERROR(
							"Multiple document elements",
							errors::uninterpretable_data{});
					}

					// lenient: skip additional top-level elements
					m_pos = true_end;
					continue;
				}

				m_root_started = true;
			}

			m_pos = true_end;
			if (m_depth >= 0)
				m_has_child_content[m_depth] = true;
			m_depth++;

			m_open_names[m_depth].offset = name_start_in_xml;
			m_open_names[m_depth].length = full_name.size();
			m_has_child_content[m_depth] = false;

			std::string_view local_name;
			split_name(full_name, local_name);

			if (self_closing)
			{
				m_pending_end = true;
				m_pending_end_name = local_name;
				m_pending_end_full_name = full_name;
			}

			const std::string_view attributes_slice =
				m_xml.substr(attr_start, attr_end - attr_start);

			if (m_policy == reader_policy::strict)
			{
				// Bounded local name cache so duplicate detection is O(1)
				// per attribute. Values for preceding attributes are never
				// reparsed. Names here are views into m_xml, which outlives
				// this block.
				constexpr std::size_t max_strict_attributes = 64;
				std::array<std::string_view, max_strict_attributes> attr_names{};
				std::size_t attr_pos = 0;
				std::size_t attr_count = 0;
				std::size_t prev_end = 0;

				while (attr_pos < attributes_slice.size())
				{
					while (attr_pos < attributes_slice.size() &&
					       df0::xml::detail::is_attr_ws(attributes_slice[attr_pos]))
					{
						++attr_pos;
					}

					if (attr_pos >= attributes_slice.size())
						break;

					// Whitespace is optional before the first attribute
					// but mandatory between consecutive attributes.
					if (attr_count > 0 && attr_pos == prev_end)
					{
						throw DF0_MAKE_ERROR(
							"Whitespace required between XML attributes",
							errors::uninterpretable_data{});
					}

					if (attr_count >= max_strict_attributes)
					{
						throw DF0_MAKE_ERROR(
							"Too many XML attributes",
							errors::uninterpretable_data{});
					}

					std::string_view attr_name;
					std::string_view attr_value;

					if (!df0::xml::detail::parse_attribute_at(
							attributes_slice, attr_pos, attr_name, attr_value))
					{
						throw DF0_MAKE_ERROR(
							"Malformed XML attribute syntax",
							errors::uninterpretable_data{});
					}

					if (!df0::xml::detail::validate_attribute_value_references(attr_value))
					{
						throw DF0_MAKE_ERROR(
							"Malformed XML attribute value reference",
							errors::uninterpretable_data{});
					}

					for (std::size_t i = 0; i < attr_count; ++i)
					{
						if (attr_names[i] == attr_name)
						{
							throw DF0_MAKE_ERROR(
								"Duplicate XML attribute",
								errors::uninterpretable_data{});
						}
					}

					attr_names[attr_count] = attr_name;
					prev_end = attr_pos;
					++attr_count;
				}
			}

			receiver(xml::begin_element{
				local_name,
				full_name,
				attributes_slice,
				m_depth
			});
			return df0::stream::step_result::progress;
		}
		else
		{
			// Text content between tags
			const std::size_t start = m_pos;
			while (m_pos < m_xml.size() && m_xml[m_pos] != '<')
				m_pos++;
			const std::size_t end = m_pos;
			const std::string_view content = m_xml.substr(start, end - start);

			if (m_depth < 0)
			{
				if (!content.empty() &&
				    m_policy == reader_policy::strict &&
				    !detail::is_blank_text(content))
				{
					throw DF0_MAKE_ERROR(
						"Text outside document element",
						errors::uninterpretable_data{});
				}

				// Lenient: trailing or leading non-element text is ignored.
				continue;
			}

			if (m_ignore_blanks && detail::is_blank_text(content))
			{
				const bool is_significant_solo_text =
					m_depth >= 0 &&
					!m_has_child_content[m_depth] &&
					m_pos + 1 < m_xml.size() &&
					m_xml[m_pos + 1] == '/';

				if (!is_significant_solo_text)
					continue;

				// Preserve whitespace-only text that is the sole content of the
				// current element; it is meaningful inline content, not indentation.
			}

			const bool has_entity =
				content.find('&') != std::string_view::npos;
			const bool has_cr =
				content.find('\r') != std::string_view::npos;

			if (!has_entity && !has_cr)
			{
				if (m_depth >= 0)
					m_has_child_content[m_depth] = true;

				receiver(xml::text{content, m_depth + 1});
				return df0::stream::step_result::progress;
			}

			if (m_depth >= 0)
				m_has_child_content[m_depth] = true;

			m_in_text = true;
			m_text_has_cr = has_cr;
			m_text_start = start;
			m_text_end = end;
			m_text_pos = start;

			if (try_emit_text_chunk(receiver))
				return df0::stream::step_result::progress;

			continue;
		}
	}

	// End of input
	if (m_policy == reader_policy::strict && !m_root_started)
	{
		throw DF0_MAKE_ERROR(
			"XML document does not contain a document element",
			errors::uninterpretable_data{});
	}

	if (!m_at_end && m_depth >= 0)
	{
		if (m_policy == reader_policy::lenient)
		{
			const int d = m_depth;
			const auto& open = m_open_names[m_depth];
			const std::string_view full_name =
				m_xml.substr(open.offset, open.length);

			std::string_view local_name;
			split_name(full_name, local_name);

			m_depth--;

			receiver(xml::end_element{local_name, full_name, d});
			return df0::stream::step_result::progress;
		}
		else
		{
			throw DF0_MAKE_ERROR("Unclosed XML elements",
			                     errors::uninterpretable_data{});
		}
	}

	m_at_end = true;
	return df0::stream::step_result::done;
}

template<concepts::xml_source Source, safety_policy safety_level, std::size_t max_attribute_size>
template<typename Receiver>
df0::stream::step_result cursor<Source, safety_level, max_attribute_size>::next(Receiver&& receiver)
{
	// Enforce [API-STREAM-CURSOR_NON_REENTRANT]: a receiver must not call
	// back into the same cursor while it is being advanced.
	if (m_in_next)
		return df0::stream::step_result::error;

	m_in_next = true;

	struct reentrancy_reset
	{
		bool& flag;
		~reentrancy_reset() { flag = false; }
	} reset{m_in_next};

	if (m_at_end && !m_pending_end)
		return df0::stream::step_result::done;
	try
	{
		return next_impl(std::forward<Receiver>(receiver));
	}
	catch (...)
	{
		m_at_end = true;
		m_pending_end = false;
		m_in_text = false;
		m_parse_exception = std::current_exception();
		return df0::stream::step_result::error;
	}
}

template<concepts::xml_source Source, safety_policy safety_level, std::size_t max_attribute_size>
template<typename Event>
void cursor<Source, safety_level, max_attribute_size>::store_event(Event&& event)
{
	using T = std::decay_t<Event>;
	if constexpr (std::is_same_v<T, xml::begin_element>)
	{
		m_type = node_type::element;
		m_node_depth = event.depth;
		m_name = event.name;
		m_full_name = event.full_name;
		m_content = {};
		m_attributes_raw = event.attributes_raw;
	}
	else if constexpr (std::is_same_v<T, xml::end_element>)
	{
		m_type = node_type::end_element;
		m_node_depth = event.depth;
		m_name = event.name;
		m_full_name = event.full_name;
		m_content = {};
		m_attributes_raw = {};
	}
	else if constexpr (std::is_same_v<T, xml::text>)
	{
		m_type = node_type::text;
		m_node_depth = event.depth;
		m_name = "#text";
		m_full_name = "#text";
		m_content = event.content;
		m_attributes_raw = {};
	}
	else if constexpr (std::is_same_v<T, xml::cdata>)
	{
		m_type = node_type::cdata;
		m_node_depth = event.depth;
		m_name = {};
		m_full_name = {};
		m_content = event.content;
		m_attributes_raw = {};
	}
	else if constexpr (std::is_same_v<T, xml::comment>)
	{
		m_type = node_type::comment;
		m_node_depth = event.depth;
		m_name = {};
		m_full_name = {};
		m_content = event.content;
		m_attributes_raw = {};
	}
	else if constexpr (std::is_same_v<T, xml::processing_instruction>)
	{
		m_type = node_type::processing_instruction;
		m_node_depth = event.depth;
		m_name = event.name;
		m_full_name = event.name;
		m_content = {};
		m_attributes_raw = {};
	}
	else if constexpr (std::is_same_v<T, xml::xml_declaration>)
	{
		m_type = node_type::xml_declaration;
		m_node_depth = event.depth;
		m_name = event.name;
		m_full_name = event.name;
		m_content = {};
		m_attributes_raw = {};
	}
	else if constexpr (std::is_same_v<T, xml::doctype>)
	{
		m_type = node_type::document_type;
		m_node_depth = event.depth;
		m_name = "DOCTYPE";
		m_full_name = "DOCTYPE";
		m_content = {};
		m_attributes_raw = {};
	}
}

template<concepts::xml_source Source, safety_policy safety_level, std::size_t max_attribute_size>
bool cursor<Source, safety_level, max_attribute_size>::read_next()
{
	auto rc = next([this](auto&& event) { store_event(std::forward<decltype(event)>(event)); });
	if (rc == df0::stream::step_result::error)
	{
		if (m_parse_exception)
		{
			auto e = m_parse_exception;
			m_parse_exception = nullptr;
			std::rethrow_exception(e);
		}
		return false;
	}
	return rc == df0::stream::step_result::progress;
}

/**
 * @brief Compatibility alias for the string-view XML cursor.
 *
 * `reader<safety_level>` resolves to `cursor<std::string_view, safety_level>`
 * so in-memory XML callers keep the familiar API while the primary primitive
 * is the source-generic `cursor`. `reader` is not the long-term primitive.
 */
template<
	safety_policy safety_level = default_safety_level>
using reader = cursor<std::string_view, safety_level>;

} // namespace native::inlined

} // namespace df0::xml

#endif // DF0_XML_NATIVE_INLINED_READER_HPP
