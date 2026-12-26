/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_XML_ATTRIBUTE_REF_H
#define DF0_XML_ATTRIBUTE_REF_H

#include "safety_policy.h"
#include "throw_if.h"
#include <array>
#include <cstddef>
#include <optional>
#include <string_view>
#include "convert_base.h"
#include "error_tags.h"
#include "make_error.h"

namespace df0::xml
{

namespace detail
{

inline bool is_attr_ws(char c) noexcept
{
	return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

inline bool is_attr_name_start(char c) noexcept
{
	if (static_cast<unsigned char>(c) >= 0x80)
		return true;

	return (c >= 'a' && c <= 'z') ||
	       (c >= 'A' && c <= 'Z') ||
	       c == '_';
}

inline bool is_attr_name_char(char c) noexcept
{
	if (static_cast<unsigned char>(c) >= 0x80)
		return true;

	return is_attr_name_start(c) ||
	       (c >= '0' && c <= '9') ||
	       c == '-' || c == '.' || c == ':';
}

/**
 * @brief Parses one XML attribute from a raw attribute range.
 *
 * @note This function is a pure value parser. It does not touch any cursor
 *       state, which keeps attribute iteration independent from element
 *       traversal as required by `[API-STREAM-MODEL_CONSISTENCY]`.
 *
 * @param raw  The raw attribute slice between an element's name and `>`.
 * @param pos  In/out cursor position within `raw`.
 * @param name Receives the parsed attribute name.
 * @param value Receives the parsed attribute value.
 * @return true if one attribute was parsed, false at end of range.
 */
inline bool parse_attribute_at(
	std::string_view raw,
	std::size_t& pos,
	std::string_view& name,
	std::string_view& value) noexcept
{
	while (pos < raw.size() && is_attr_ws(raw[pos]))
		pos++;
	if (pos >= raw.size())
		return false;

	const std::size_t name_start = pos;
	if (!is_attr_name_start(raw[pos]))
		return false;
	pos++;
	while (pos < raw.size() && is_attr_name_char(raw[pos]))
		pos++;
	name = raw.substr(name_start, pos - name_start);

	while (pos < raw.size() && is_attr_ws(raw[pos]))
		pos++;
	if (pos >= raw.size() || raw[pos] != '=')
		return false;
	pos++;
	while (pos < raw.size() && is_attr_ws(raw[pos]))
		pos++;
	if (pos >= raw.size())
		return false;

	const char q = raw[pos];
	if (q != '"' && q != '\'')
		return false;
	pos++;

	const std::size_t val_start = pos;
	while (pos < raw.size() && raw[pos] != q)
	{
		if (raw[pos] == '<')
			return false; // XML forbids literal '<' in attribute values
		pos++;
	}
	if (pos >= raw.size())
		return false;
	value = raw.substr(val_start, pos - val_start);
	pos++;
	return true;
}

/**
 * @brief Checks whether a code point is a legal XML 1.0 `Char`.
 *
 * Reference: XML 1.0 Fifth Edition, production [2] `Char`.
 */
inline bool is_valid_xml_char(char32_t cp) noexcept
{
	return cp == 0x9 || cp == 0xA || cp == 0xD ||
	       (cp >= 0x20 && cp <= 0xD7FF) ||
	       (cp >= 0xE000 && cp <= 0xFFFD) ||
	       (cp >= 0x10000 && cp <= 0x10FFFF);
}

/**
 * @brief Encodes a code point as UTF-8 into @p out.
 *
 * @return Number of bytes written, or 0 for an unencodable code point.
 */
inline std::size_t encode_attr_utf8(char32_t cp, char* out) noexcept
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

/**
 * @brief Decodes one XML entity or character reference.
 *
 * @param entity Raw reference text starting with `&` and ending with `;`.
 * @param out    Destination buffer of at least 4 bytes.
 * @return Number of bytes written, or 0 if the reference is unknown or
 *         decodes to an illegal XML character.
 */
inline std::size_t decode_entity_ref(std::string_view entity, char* out) noexcept
{
	if (entity == "&amp;")  { out[0] = '&';  return 1; }
	if (entity == "&lt;")   { out[0] = '<';  return 1; }
	if (entity == "&gt;")   { out[0] = '>';  return 1; }
	if (entity == "&quot;") { out[0] = '"';  return 1; }
	if (entity == "&apos;") { out[0] = '\''; return 1; }

	if (entity.size() < 4 || entity[1] != '#')
		return 0;

	// XML hexadecimal references require the lowercase 'x' marker.
	if (entity[2] == 'x')
	{
		if (entity.size() < 5)
			return 0;
		char32_t cp = 0;
		for (std::size_t i = 3; i + 1 < entity.size(); ++i)
		{
			const char c = entity[i];
			int v;
			if (c >= '0' && c <= '9') v = c - '0';
			else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
			else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
			else return 0;
			cp = cp * 16 + static_cast<char32_t>(v);
			if (cp > 0x10FFFF)
				return 0;
		}
		if (!is_valid_xml_char(cp))
			return 0;
		return encode_attr_utf8(cp, out);
	}

	char32_t cp = 0;
	for (std::size_t i = 2; i + 1 < entity.size(); ++i)
	{
		const char c = entity[i];
		if (c < '0' || c > '9')
			return 0;
		cp = cp * 10 + static_cast<char32_t>(c - '0');
		if (cp > 0x10FFFF)
			return 0;
	}
	if (!is_valid_xml_char(cp))
		return 0;
	return encode_attr_utf8(cp, out);
}

/**
 * @brief Validates every `&...;` reference in an attribute value.
 *
 * Used by the strict reader to reject unknown named entities and
 * character references that decode to illegal XML characters before a
 * `begin_element` event is emitted.
 */
inline bool validate_attribute_value_references(std::string_view raw) noexcept
{
	std::size_t pos = 0;
	const std::size_t size = raw.size();

	while (pos < size)
	{
		if (raw[pos] != '&')
		{
			++pos;
			continue;
		}

		const std::size_t semi = raw.find(';', pos + 1);
		if (semi == std::string_view::npos)
			return false;

		const std::string_view entity = raw.substr(pos, semi - pos + 1);

		char decoded[4];
		if (decode_entity_ref(entity, decoded) == 0)
			return false;

		pos = semi + 1;
	}

	return true;
}

} // namespace detail

/**
 * @brief A value reference to an XML attribute.
 *
 * Attribute values are normalized by decoding XML entity references
 * (`&amp;`, `&lt;`, `&gt;`, `&quot;`, `&apos;`) and numeric character
 * references (`&#NN;`, `&#xHH;`). When decoding is required the decoded
 * bytes are stored in a fixed inline buffer owned by this object; no
 * heap allocation is performed.
 *
 * @note `name()` is always a view into the underlying source payload.
 * @note `value()` returns a view into the source payload only when the
 *       raw value required neither entity decoding nor whitespace
 *       normalization. Otherwise the returned view points into an
 *       internal buffer owned by this `attribute_ref`, so the view is
 *       valid only for the lifetime of this object.
 * @tparam safety_level The safety policy.
 * @sa attributes_view
 * @sa @ref xml_parsing_example.cpp "XML parsing example"
 */
template <safety_policy safety_level = default_safety_level>
class attribute_ref
{
 public:
  /**
   * @brief Maximum size of a normalized (entity-decoded) attribute value.
   *
   * When decoding is required, the decoded bytes must fit in an inline
   * buffer of this size. A decoded value that exceeds this limit is
   * rejected with `errors::uninterpretable_data{}`.
   *
   * @note Attribute values that require neither entity decoding nor
   *       whitespace normalization are returned as zero-copy views into
   *       the source payload and are not subject to this limit.
   */
  static constexpr std::size_t max_normalized_value_size = 256;

  attribute_ref() = default;

  /**
   * @brief Constructs a value reference from a parsed full attribute name.
   *
   * The input @p name is the qualified name as it appears in the source
   * (for example `r:id` or `xlink:href`). The constructor stores it in
   * full and derives the local name, so `name()` and `full_name()` stay
   * consistent with the element API: `name()` is the local name and
   * `full_name()` is the qualified name.
   *
   * @param name  The qualified attribute name, including any prefix.
   * @param value The raw attribute value. XML entity references are
   *              decoded and literal attribute whitespace is normalized
   *              into an inline buffer when either is required.
   * @throws df0::errors::base with `errors::uninterpretable_data{}`
   *         attached when the decoded value exceeds
   *         `max_normalized_value_size` bytes.
   */
  attribute_ref(std::string_view name, std::string_view value)
      : m_full_name(name), m_name(local_name_of(name)), m_raw_value(value)
  {
      normalize_value();
  }

  /// Returns the local (unprefixed) name of the attribute.
  std::string_view name() const noexcept { return m_name; }
  /// Returns the full qualified name of the attribute, including any prefix.
  std::string_view full_name() const noexcept { return m_full_name; }

  /**
   * @brief Returns the normalized (entity-decoded) value.
   *
   * @note The returned view points into the original source payload only
   *       when the raw value required neither entity decoding nor
   *       whitespace normalization. Otherwise the view points into an
   *       internal buffer owned by this `attribute_ref`, so the view is
   *       valid only for the lifetime of this object.
   */
  std::string_view value() const noexcept
  {
      if (m_buffer_len > 0)
          return std::string_view{m_buffer.data(), m_buffer_len};
      return m_raw_value;
  }

 private:
  static std::string_view local_name_of(std::string_view full) noexcept
  {
      const auto colon = full.find(':');
      return (colon == std::string_view::npos) ? full : full.substr(colon + 1);
  }

  void normalize_value()
  {
      const bool has_entity =
          m_raw_value.find('&') != std::string_view::npos;
      const bool has_ws =
          m_raw_value.find('\t') != std::string_view::npos ||
          m_raw_value.find('\n') != std::string_view::npos ||
          m_raw_value.find('\r') != std::string_view::npos;

      if (!has_entity && !has_ws)
          return;

      std::size_t out_pos = 0;
      std::size_t pos = 0;
      const std::size_t size = m_raw_value.size();

      auto append = [&](char ch) {
          if (out_pos < m_buffer.size())
              m_buffer[out_pos] = ch;
          ++out_pos;
      };

      while (pos < size)
      {
          const char c = m_raw_value[pos];

          // XML attribute-value normalization: literal whitespace
          // (tab, LF, CR, and CRLF) becomes a single space. Character
          // references such as `&#xA;` are decoded below and are not
          // re-normalized.
          if (c == '\r')
          {
              append(' ');
              ++pos;
              if (pos < size && m_raw_value[pos] == '\n')
                  ++pos;
              continue;
          }

          if (c == '\n' || c == '\t')
          {
              append(' ');
              ++pos;
              continue;
          }

          if (c != '&')
          {
              append(c);
              ++pos;
              continue;
          }

          const std::size_t semi = m_raw_value.find(';', pos + 1);
          if (semi == std::string_view::npos)
          {
              // Copy the remainder once and stop scanning rather than
              // re-searching for ';' from every subsequent byte.
              while (pos < size)
              {
                  append(m_raw_value[pos]);
                  ++pos;
              }
              break;
          }

          const std::string_view entity =
              m_raw_value.substr(pos, semi - pos + 1);

          char decoded[4];
          const std::size_t decoded_len =
              detail::decode_entity_ref(entity, decoded);

          if (decoded_len == 0)
          {
              for (std::size_t i = 0; i < entity.size(); ++i)
                  append(entity[i]);
          }
          else
          {
              for (std::size_t i = 0; i < decoded_len; ++i)
                  append(decoded[i]);
          }

          pos = semi + 1;
      }

      DF0_THROW_IF(
          out_pos > m_buffer.size(),
          "XML attribute value exceeds max_normalized_value_size",
          errors::uninterpretable_data{});

      m_buffer_len = out_pos;
  }

  std::string_view m_full_name;
  std::string_view m_name;
  std::string_view m_raw_value;
  std::array<char, max_normalized_value_size> m_buffer{};
  std::size_t m_buffer_len = 0;
};

/**
 * @brief Conversion implementation to convert an `attribute_ref` to another type `T`.
 * This is done by attempting to convert the attribute's string value.
 * @tparam T The target type.
 * @tparam safety_level The safety policy.
 */
template<typename T, safety_policy safety_level>
requires convert::conversion_implementation_exists<T, std::string_view>
std::optional<T> convert_impl(const attribute_ref<safety_level>& attr, convert::dest_type_tag<T>) noexcept
{
    return convert::try_to<T>(attr.value());
}

}

#endif // DF0_XML_ATTRIBUTE_REF_H
