/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "message_matchers.h"
#include "rtf/native/inlined/parser.hpp"
#include "pipeline/input_element.hpp"
#include "pipeline/output_element.hpp"

#include <string>
#include <vector>

using namespace df0;
using namespace testing;

namespace
{
std::vector<message_ptr> parse_rtf(const std::string& rtf)
{
    std::vector<message_ptr> msgs;
    df0::data_source{rtf, mime_type{"application/rtf"}, confidence::highest}
        | df0::rtf::native::inlined::parser{} | msgs;
    return msgs;
}
}

TEST(rtf_parser, hebrew_cp1255_font_table_rtf_char)
{
    const std::string rtf =
        "{\\rtf1\\ansi\\deff0"
        "{\\fonttbl{\\f3\\froman\\fcharset177 Times New Roman;}}"
        "\\f3 "
        "\\'e0\\'e9\\'e5\\'e1 \\'f4\\'f8\\'f7 \\'ee\\'e0"
        "}";

    const auto msgs = parse_rtf(rtf);

    ASSERT_THAT(msgs, ElementsAre(
        MessagePtrWith<document::document>(_),
        MessagePtrWith<document::text>(
            Field(&document::text::text, StrEq("איוב פרק מא"))),
        MessagePtrWith<document::close_document>(_)
    ));
}
