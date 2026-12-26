/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_XML_NODE_REF_H
#define DF0_XML_NODE_REF_H

#include "xml/reader.h"
#include "xml_iterator_state.h"
#include "ranged.h"
#include "convert_base.h"
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>

namespace df0::xml
{

/**
 * @brief A non-owning reference to the current XML node in a reader.
 *
 * @tparam safety_level The safety policy to use.
 * @warning This reference relies on the state of a single-pass XML reader.
 *          Advancing the reader invalidates this reference.
 * @sa @ref xml_parsing_example.cpp "XML parsing example"
 */
template <safety_policy safety_level = default_safety_level>
class node_ref
{
public:
    /**
     * @brief Constructs a reference to the reader's current node.
     * @param reader Non-owning pointer to the XML reader.
     */
    explicit node_ref(reader<safety_level>* reader) noexcept : m_reader(reader) {}

    /// Returns the local name of the node.
    std::string_view name() const { return m_reader->name(); }
    /// Returns the full name (including namespace prefix) of the node.
    std::string_view full_name() const { return m_reader->full_name(); }
    /// Returns the content of the node (text content for text nodes).
    std::string_view content() const { return m_reader->content(); }
    /// Returns the raw attribute text of the current element (empty for non-elements).
    std::string_view raw_attributes() const { return m_reader->raw_attributes(); }
    /// Returns the depth of the node in the XML tree.
    non_negative<int, safety_level> depth() const { return m_reader->depth(); }
    /// Returns the type of the node.
    node_type type() const { return m_reader->type(); }
    /// Returns the reader that owns the current node.
    reader<safety_level>* reader_pointer() const noexcept { return m_reader; }
    /// Returns the traversal state owned by the reader.
    iterator_state& state() const noexcept { return m_reader->state(); }
    /// @brief Transitional convenience: materializes descendant text.
    std::string string_value() const;

private:
    reader<safety_level>* m_reader;
};

template<safety_policy safety_level>
std::string node_ref<safety_level>::string_value() const
{
    std::string result;

    for (auto c : descendants(*this))
    {
        if (c.type() == node_type::text || c.type() == node_type::cdata)
            result.append(c.content());
    }

    return result;
}

/**
 * @brief Conversion implementation to convert a `node_ref` to another type `T`.
 * This is done by attempting to convert the node's content.
 * @tparam T The target type.
 * @tparam safety_level The safety policy.
 */
template<typename T, safety_policy safety_level>
requires convert::conversion_implementation_exists<T, std::string_view>
std::optional<T> convert_impl(const node_ref<safety_level>& node, convert::dest_type_tag<T>) noexcept
{
    static_assert(!std::is_same_v<T, std::string_view>,
        "convert::to<std::string_view>(xml::node_ref) is unsafe: "
        "the backing string is temporary; use string_value() explicitly "
        "or iterate text nodes");

    return convert::try_to<T>(node.string_value());
}

} // namespace df0::xml

// Pull in the descendants view definitions so that node_ref::string_value()
// and convert::to<T>(node_ref) resolve in a translation unit that includes
// this header directly. Placed at the bottom to break the include cycle with
// xml_nodes.h (which needs node_ref while this header needs descendants).
#include "xml_descendants.h"

#endif
