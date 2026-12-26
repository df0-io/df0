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

#ifndef DF0_XML_NODES_VIEW_H
#define DF0_XML_NODES_VIEW_H

#include <optional>
#include "checked.h"
#include <ranges>
#include "sentinel.h"
#include "xml_node_ref.h"
#include "xml_iterator_state.h"
#include "xml/reader.h"

namespace df0::xml
{

/**
 * @brief A view over a sequence of XML nodes.
 * @tparam safety_level The safety policy.
 * @warning This view relies on a single-pass XML reader.
 * @sa @ref xml_parsing_example.cpp "XML parsing example"
 */
template<safety_policy safety_level = default_safety_level>
class nodes_view : public std::ranges::view_base
{
public:
	class iterator;
	iterator begin() const { return iterator{m_reader}; }
	sentinel end() const { return {}; }

	/**
	 * @brief Constructs a view from a reader.
	 * @param reader Non-owning pointer to the XML reader.
	 */
	explicit nodes_view(reader<safety_level>* reader) : m_reader(reader) {}
private:
	reader<safety_level>* m_reader;
};

/**
 * @brief Iterator for traversing a sequence of XML nodes.
 */
template<safety_policy safety_level>
class nodes_view<safety_level>::iterator
{
	friend class nodes_view<safety_level>;

public:
	using iterator_concept  = std::input_iterator_tag;
	using difference_type   = std::ptrdiff_t;
	using value_type        = node_ref<safety_level>;
	using pointer           = const value_type*;
	using reference         = const value_type&;

	bool operator==(const sentinel& s) const { return !m_node.has_value(); }
	reference operator*() const { return *m_node; }
	pointer operator->() const { return &*m_node; }
	iterator& operator++()
	{
		if (!m_reader->read_next())
		{
			m_node.reset();
			return *this;
		}
		m_node.emplace(m_reader);
		return *this;
	}
	void operator++(int)
	{
		++(*this);
	}
	/**
	 * @brief Resets the iterator to the end state (invalidates it).
	 */
	void reset() { m_node.reset(); }

private:
	explicit iterator(reader<safety_level>* reader)
		: m_reader(reader)
	{
		++(*this); // Advance to the first node upon construction
	}
	reader<safety_level>* m_reader;
	checked<std::optional<node_ref<safety_level>>, safety_level> m_node;
};

/**
 * @brief Creates a view of nodes starting from the given node's reader.
 * @tparam safety_level The safety policy.
 * @param node The reference node.
 * @warning This function relies on a single-pass XML reader.
 */
template<safety_policy safety_level>
nodes_view<safety_level> nodes(const node_ref<safety_level>& node)
{
	return nodes_view<safety_level>{node.reader_pointer()};
}

/**
 * @brief Creates a view of nodes from the reader.
 * @tparam safety_level The safety policy.
 * @param reader The XML reader.
 * @warning This function relies on a single-pass XML reader.
 */
template<safety_policy safety_level>
nodes_view<safety_level> nodes(reader<safety_level>& reader)
{
	return nodes_view<safety_level>{&reader};
}

}

#endif
