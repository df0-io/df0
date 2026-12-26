/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_XML_CURSOR_H
#define DF0_XML_CURSOR_H

#include "native/inlined/reader.hpp"
#include "concepts/xml_source.hpp"

#include <cstddef>
#include <string_view>

namespace df0::xml
{

/**
 * @brief Primary source-generic XML cursor.
 *
 * Stateful, pull-driven XML event emitter. This is the primary streaming
 * XML API. `next(receiver)` advances the cursor and invokes `receiver`
 * with one of the XML event types declared in `df0::xml`.
 *
 * @note This cursor is non-reentrant by default
 *       (`[API-STREAM-CURSOR_NON_REENTRANT]`).
 * @note A single `next()` call emits one event; use it in a loop driven
 *       by the caller's backpressure policy.
 * @note `children`, `descendants`, `nodes`, and `attributes` are
 *       in-memory adapters valid only for contiguous, synchronous XML
 *       sources (`[API-STREAM-CURSOR_NAMING]`). The primary API is
 *       `next(receiver)`.
 *
 * @tparam Source Source type satisfying `concepts::xml_source`.
 * @tparam safety_level Safety policy used by returned strong types.
 * @tparam max_attribute_size Bounded attribute buffer for future
 *         stream-source support.
 * @note Malformed-input behaviour is selected at construction time via
 *       `reader_policy::strict` or `reader_policy::lenient`.
 * @sa reader
 * @sa @ref xml_parsing_example.cpp "XML parsing example"
 */
template<
	concepts::xml_source Source = std::string_view,
	safety_policy safety_level = default_safety_level,
	std::size_t max_attribute_size = 256>
using cursor = native::inlined::cursor<Source, safety_level, max_attribute_size>;

} // namespace df0::xml

#endif // DF0_XML_CURSOR_H
