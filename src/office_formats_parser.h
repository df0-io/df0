/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/


#ifndef DF0_OFFICE_FORMATS_PARSER_H
#define DF0_OFFICE_FORMATS_PARSER_H

#include "doc/parser.hpp"
#include "html/parser.hpp"
#include "iwork/parser.hpp"
#include "odfxml/parser.hpp"
#include "pdf/parser.hpp"
#include "xls/parser.hpp"
#include "xlsb/parser.hpp"
#include "odf_ooxml/parser.hpp"
#include "pipeline/composition.hpp"
#include "ppt/parser.hpp"
#include "rtf/parser.hpp"
#include "plain_text/parser.hpp"
#include "xml/parser.hpp"
#include "audit/auditor_ref.hpp"
#include "audit/with_auditor.hpp"
#include <concepts>
#include <utility>

namespace df0
{

// Forward declaration so the detail alias can reference the class.
template <safety_policy safety_level, typename auditor_type>
class office_formats_parser;

namespace detail
{

template <safety_policy safety_level, typename auditor_type>
using office_formats_parser_base = pipeline::composition_wrapper<
    office_formats_parser<safety_level, auditor_type>,
    html::parser<auditor_type>,
    doc::parser<auditor_type>,
    pdf::parser<auditor_type>,
    xls::parser<auditor_type>,
    xlsb::parser<auditor_type>,
    iwork::parser<auditor_type>,
    ppt::parser<auditor_type>,
    rtf::parser<auditor_type>,
    odf_ooxml::parser<safety_level, auditor_type>,
    odfxml::parser<safety_level, auditor_type>,
    xml::parser<safety_level, auditor_type>,
    plain_text::parser<auditor_type>>;

} // namespace detail

/**
 * @brief Composite parser for common office document formats.
 *
 * This is a named composition of the individual format parsers. It can be
 * constructed with either:
 *
 * - `office_formats_parser{}` for the default no-op auditor, or
 * - `office_formats_parser<auditor_type>{auditor}` for an explicit auditor.
 *
 * @tparam safety_level XML safety policy for ODF/OOXML parsers.
 * @tparam auditor_type Injected auditor type.
 */
template <safety_policy safety_level = default_safety_level,
          typename auditor_type = audit::null_auditor>
class office_formats_parser
    : public detail::office_formats_parser_base<safety_level, auditor_type>
{
public:
    using base_type = detail::office_formats_parser_base<safety_level, auditor_type>;

    /**
     * @brief Constructs the composite parser with the default stateless audit policy.
     */
    template<audit::stateless_auditor stateless_auditor_type = auditor_type>
    office_formats_parser()
        : office_formats_parser(
              audit::auditor_ref<stateless_auditor_type>{})
    {}

    /**
     * @brief Constructs the composite parser with an explicit injected auditor.
     */
    explicit office_formats_parser(
        audit::auditor_ref<auditor_type> auditor)
        : base_type(auditor)
    {}
};

// Default deduction guide enabling `office_formats_parser{}`.
office_formats_parser() ->
    office_formats_parser<default_safety_level, audit::null_auditor>;

} // namespace df0

#endif //DF0_OFFICE_FORMATS_PARSER_H
