/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_XML_CONCEPTS_XML_SOURCE_HPP
#define DF0_XML_CONCEPTS_XML_SOURCE_HPP

#include "../../stream/concepts/contiguous_source.hpp"
#include "../../stream/concepts/seekable_stream_source.hpp"
#include "../../stream/concepts/unseekable_stream_source.hpp"

#include <concepts>
#include <string_view>

namespace df0::xml::concepts
{

/**
 * @brief Concept for a valid XML source.
 *
 * Satisfied by string-like sources convertible to `std::string_view`
 * (contiguous in-memory XML, such as `std::string` or `const char*`).
 *
 * @note The broader byte-source taxonomy from
 *       `[API-STREAM-SOURCE-TAXONOMY]` (`contiguous_source`,
 *       `seekable_stream_source`, `unseekable_stream_source`) is not
 *       accepted by `df0::xml::cursor` yet. Stream sources will be
 *       admitted through a separate `xml_stream_source` concept when
 *       incremental stream support is implemented.
 *
 * @tparam Source Candidate source type.
 */
template<typename Source>
concept xml_source =
    std::convertible_to<const Source&, std::string_view>;

} // namespace df0::xml::concepts

#endif // DF0_XML_CONCEPTS_XML_SOURCE_HPP
