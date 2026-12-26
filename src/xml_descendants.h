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

#ifndef DF0_XML_DESCENDANTS_VIEW_H
#define DF0_XML_DESCENDANTS_VIEW_H

#include "xml_nodes.h"
#include "xml_iterator_state.h"
#include "audit/auditor_ref.hpp"
#include "audit/core.hpp"
#include "audit/scope.hpp"
#include "xml_node_ref.h"
#include <concepts>
#include <ranges>

namespace df0::xml
{

template<safety_policy safety_level>
class nodes_view;

/**
 * @brief A view over all descendants of an XML node (recursive).
 *
 * @tparam safety_level The safety policy to use.
 * @warning This class relies on a single-pass XML reader. Advancing the reader invalidates this view and any iterators derived from it.
 * @sa @ref xml_parsing_example.cpp "XML parsing example"
 */
template <safety_policy safety_level = default_safety_level,
          typename auditor_type = audit::null_auditor>
class descendants_view : public std::ranges::view_base
{
public:
	class iterator;
	iterator begin() const
	{
		return iterator{m_reader, m_start_depth, m_auditor};
	}
	sentinel end() const { return {}; }

	/**
	 * @brief Constructs a view from a reader and start depth.
	 * @param reader Non-owning pointer to the XML reader.
	 * @param depth The depth of the root node of this view.
	 * @param auditor The injected auditor for this view.
	 */
	explicit descendants_view(
		reader<safety_level>* reader,
		int depth,
		audit::auditor_ref<auditor_type> auditor)
		: m_reader(reader), m_start_depth(depth), m_auditor(auditor)
	{}

private:
	reader<safety_level>* m_reader;
	int m_start_depth;
	audit::auditor_ref<auditor_type> m_auditor;
};

/**
 * @brief Iterator for recursively traversing descendant nodes.
 */
template <safety_policy safety_level, typename auditor_type>
class descendants_view<safety_level, auditor_type>::iterator final
{
	friend class descendants_view<safety_level, auditor_type>;

public:
	using iterator_concept = std::input_iterator_tag;
	using difference_type = std::ptrdiff_t;
	using value_type = node_ref<safety_level>;
	using pointer = const node_ref<safety_level>*;
	using reference = const node_ref<safety_level>&;

	bool operator==(const sentinel& s) const { return m_nodes_iter == s; }
	reference operator*() const { return *m_nodes_iter; }
	pointer operator->() const { return m_nodes_iter.operator->(); }
	iterator& operator++()
	{
		audit::scope audit_scope{m_auditor, [&]{ return "start_depth"_v = m_start_depth; }};

		if (m_reader->node_ahead_flag())
		{
			m_reader->set_node_ahead_flag(false);
		}
		else
		{
			++m_nodes_iter;
		}

		invalidate_if_out_of_scope();
		return *this;
	}
	void operator++(int)
	{
		++(*this);
	}

private:
	void invalidate_if_out_of_scope()
	{
		if (m_nodes_iter != sentinel{} && (*m_nodes_iter).depth() <= m_start_depth)
		{
			m_reader->set_node_ahead_flag(true); // Mark that the next ++ should not advance the underlying reader.
			m_nodes_iter.reset(); // Invalidate this iterator to mark it as the end.
		}
	}

	explicit iterator(
		reader<safety_level>* reader,
		int start_depth,
		audit::auditor_ref<auditor_type> auditor)
		: m_reader(reader), m_start_depth(start_depth),
		  m_nodes_iter(nodes_view<safety_level>{reader}.begin()),
		  m_auditor(auditor)
	{
		// If the first node is already out of scope, this iterator is invalid from the start.
		invalidate_if_out_of_scope();
	}

	reader<safety_level>* m_reader;
	int m_start_depth;
	typename nodes_view<safety_level>::iterator m_nodes_iter;
	audit::auditor_ref<auditor_type> m_auditor;
};

/**
 * @brief Returns a view of all descendants of the given node.
 * @tparam safety_level The safety policy to use.
 * @param node The node to retrieve descendants for.
 * @warning This function relies on a single-pass XML reader.
 * @sa @ref xml_parsing_example.cpp "XML parsing example"
 */
template <safety_policy safety_level, typename auditor_type>
descendants_view<safety_level, auditor_type> descendants(
	const node_ref<safety_level>& node,
	audit::auditor_ref<auditor_type> auditor)
{
	return descendants_view<safety_level, auditor_type>{node.reader_pointer(), node.depth(), auditor};
}

template <safety_policy safety_level,
          audit::stateless_auditor stateless_auditor_type = audit::null_auditor>
descendants_view<safety_level, stateless_auditor_type> descendants(
	const node_ref<safety_level>& node)
{
	return descendants<safety_level, stateless_auditor_type>(
		node,
		audit::auditor_ref<stateless_auditor_type>{});
}

/**
 * @brief Returns a view of all descendants in the reader (entire document).
 * @tparam safety_level The safety policy to use.
 * @param reader The XML reader to traverse.
 * @warning This function relies on a single-pass XML reader.
 * @sa @ref xml_parsing_example.cpp "XML parsing example"
 */
template <safety_policy safety_level, typename auditor_type>
descendants_view<safety_level, auditor_type> descendants(
	reader<safety_level>& reader,
	audit::auditor_ref<auditor_type> auditor)
{
	return descendants_view<safety_level, auditor_type>{&reader, -1, auditor};
}

template <safety_policy safety_level,
          audit::stateless_auditor stateless_auditor_type = audit::null_auditor>
descendants_view<safety_level, stateless_auditor_type> descendants(
	reader<safety_level>& reader)
{
	return descendants<safety_level, stateless_auditor_type>(
		reader,
		audit::auditor_ref<stateless_auditor_type>{});
}

}

#endif
