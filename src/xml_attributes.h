/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_XML_ATTRIBUTES_H
#define DF0_XML_ATTRIBUTES_H

#include "safety_policy.h"
#include "xml_node_ref.h"
#include "xml_attribute_ref.h"
#include "sentinel.h"
#include "checked.h"
#include "convert_base.h"
#include <algorithm>
#include <concepts>
#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>

/**
 * @brief XML processing utilities.
 */
namespace df0::xml
{

/**
 * @brief A view over the raw attribute text of an XML element.
 *
 * @note This view parses its own attribute range independently of any
 *       element cursor. It holds only value views into the source payload,
 *       so it does not share or mutate traversal state with the parent
 *       XML cursor as required by `[API-STREAM-MODEL-CONSISTENCY]`.
 *
 * @tparam safety_level The safety policy to use.
 * @sa xml::reader
 * @sa @ref xml_parsing_example.cpp "XML parsing example"
 */
template <safety_policy safety_level = default_safety_level>
class attributes_view : public std::ranges::view_base
{
public:
    class iterator;
    iterator begin() const { return iterator{m_raw}; }
    sentinel end() const { return {}; }

    /**
     * @brief Constructs a view from raw attribute text.
     * @param raw The raw attribute slice (may be empty).
     */
    explicit attributes_view(std::string_view raw) : m_raw(raw) {}
private:
    std::string_view m_raw;
};

/**
 * @brief A factory function to create an attributes_view with a specified safety policy.
 * @param node The XML node whose attributes will be viewed.
 * @tparam safety_level The safety policy to use.
 * @return An attributes_view over the node's raw attribute range.
 * @sa @ref xml_parsing_example.cpp "XML parsing example"
 */
template<safety_policy safety_level>
attributes_view<safety_level> attributes(const node_ref<safety_level>& node)
{
    return attributes_view<safety_level>{node.raw_attributes()};
}

/**
 * @brief Finds an attribute by local name.
 *
 * Returns the matching `attribute_ref` by value. The returned object
 * owns any decoded attribute value storage; no heap allocation occurs.
 *
 * @tparam safety_level The safety policy to use.
 * @param node The XML node to search within.
 * @param name The local name of the attribute to find.
 * @warning This is an in-memory adapter. It is not the primary streaming
 *          XML API and cannot be used with future stream sources.
 * @return A checked optional containing the matching `attribute_ref` if
 *         found, otherwise `std::nullopt`.
 * @sa @ref xml_parsing_example.cpp "XML parsing example"
 */
template<safety_policy safety_level>
checked<std::optional<attribute_ref<safety_level>>, safety_level>
find_attribute(const node_ref<safety_level>& node, std::string_view name)
{
    auto attrs = attributes<safety_level>(node);

    if (auto it = std::ranges::find_if(attrs,
            [name](const auto& attr)
            {
                return attr.name() == name;
            });
        it != attrs.end())
    {
        return *it;
    }

    return std::nullopt;
}

/**
 * @brief A convenience helper to find an attribute by name and convert its value to a specific type.
 * @tparam T The target type for conversion.
 * @tparam safety_level The safety policy for the node reference and attribute access.
 * @param node The XML node to search within.
 * @param name The name of the attribute to find.
 * @warning This function relies on a single-pass XML reader.
 * @return An std::optional<T> containing the converted value if the attribute is found and conversion succeeds, otherwise std::nullopt.
 * @sa @ref xml_parsing_example.cpp "XML parsing example"
 */
template<typename T, safety_policy safety_level>
requires convert::conversion_implementation_exists<T, std::string_view>
      && (!std::same_as<T, std::string_view>)
checked<std::optional<T>, safety_level> attribute_value(const node_ref<safety_level>& node, std::string_view name)
{
    if (auto attr = find_attribute(node, name))
        return convert::try_to<T>(attr->value());
    return std::nullopt;
}

/**
 * @brief Iterator for traversing XML attributes.
 */
template<safety_policy safety_level>
class attributes_view<safety_level>::iterator
{
public:
    using iterator_concept  = std::input_iterator_tag;
    using difference_type   = std::ptrdiff_t;
    using value_type        = attribute_ref<safety_level>;
    using pointer           = const value_type*;
    using reference         = const value_type&;

    bool operator==(const sentinel&) const {
        return !m_attribute.has_value();
    }

    reference operator*() const {
        return *m_attribute;
    }

    pointer operator->() const {
        return &operator*();
    }

    iterator& operator++() {
        if (m_attribute.has_value()) {
            std::string_view name;
            std::string_view value;
            if (detail::parse_attribute_at(m_raw, m_pos, name, value))
                m_attribute.emplace(name, value);
            else
                m_attribute.reset();
        }
        return *this;
    }

    void operator++(int) {
        ++(*this);
    }

private:
    friend class attributes_view<safety_level>;
    explicit iterator(std::string_view raw) : m_raw(raw) {
        std::string_view name;
        std::string_view value;
        if (detail::parse_attribute_at(m_raw, m_pos, name, value)) {
            m_attribute.emplace(name, value);
        }
    }
    std::string_view m_raw;
    std::size_t m_pos = 0;
    checked<std::optional<value_type>, safety_level> m_attribute; // The presence of a value indicates a valid iterator.
};

} // namespace df0::xml

#endif // DF0_XML_ATTRIBUTES_H
