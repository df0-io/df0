/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "odfxml_parser.h"

#include "audit/entry.hpp"
#include "audit/scope.hpp"
#include "data_source.h"
#include "document_elements.h"
#include "make_error.h"
#include "nested_exception.h"
#include "serialization_enum.h" // IWYU pragma: keep
#include "serialization_message.h" // IWYU pragma: keep

namespace df0
{

namespace
{

const std::vector<mime_type> supported_mime_types =
{
	mime_type{"application/vnd.oasis.opendocument.text-flat-xml"},
	mime_type{"application/vnd.oasis.opendocument.spreadsheet-flat-xml"},
	mime_type{"application/vnd.oasis.opendocument.presentation-flat-xml"},
	mime_type{"application/vnd.oasis.opendocument.graphics-flat-xml"}
};

} // anonymous namespace

template <safety_policy safety_level, typename auditor_type>
continuation odfxml_parser<safety_level, auditor_type>::operator()(message_ptr msg, const message_callbacks& emit_message)
{
	audit::scope audit_scope{auditor(), [&]{ return "msg"_v = msg; }};

	if (!msg->is<data_source>())
		return emit_message(std::move(msg));

	auto& data = msg->get<data_source>();
	data.assert_not_encrypted(); // General check on data_source

	if (!data.has_highest_confidence_mime_type_in(supported_mime_types))
	{
		return emit_message(std::move(msg));
	}

	audit::entry(auditor(), audit::no_context);
	try
	{
		parse(data, xml_parse_mode::PARSE_XML, emit_message);
	}
	catch (const std::exception&)
	{
		std::throw_with_nested(make_error("ODF Flat XML parsing failed"));
	}
	return continuation::proceed;
}

template class DF0_ODF_OOXML_EXPORT odfxml_parser<strict, audit::null_auditor>;
template class DF0_ODF_OOXML_EXPORT odfxml_parser<relaxed, audit::null_auditor>;

} // namespace df0
