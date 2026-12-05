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

TEST(rtf_parser, hebrew_cp1255_font_table_raw_bytes)
{
    // Raw CP1255 bytes for Hebrew "איוב פרק מא" = "Job chapter 41".
    //
    // Do NOT replace these with Hebrew source literals. Source literals would be
    // UTF-8 in this file, not CP1255. These explicit hex escapes guarantee the
    // exact bytes being fed into the parser, independently of source encoding.
    const std::string raw_hebrew_cp1255 =
        "\xE0" "\xE9" "\xE5" "\xE1" " "   // איוב
        "\xF4" "\xF8" "\xF7" " "           // פרק
        "\xEE" "\xE0";                     // מא

    std::string rtf =
        "{\\rtf1\\ansi\\deff0"
        "{\\fonttbl{\\f3\\froman\\fcharset177 Times New Roman;}}"
        "\\f3 ";
    rtf += raw_hebrew_cp1255;
    rtf += "}";

    const auto msgs = parse_rtf(rtf);

    ASSERT_THAT(msgs, ElementsAre(
        MessagePtrWith<document::document>(_),
        MessagePtrWith<document::text>(
            Field(&document::text::text, StrEq("איוב פרק מא"))),
        MessagePtrWith<document::close_document>(_)
    ));
}

TEST(rtf_parser, ignores_trailing_null_byte)
{
    // A well-formed RTF body, plus trailing top-level NUL bytes as they
    // commonly appear in files produced by C-style writers.
    std::string rtf =
        "{\\rtf1\\ansi\\deff0"
        "\\pard Text here\\par"
        "}";
    rtf.push_back('\0');
    rtf.push_back('\0');

    const auto msgs = parse_rtf(rtf);

    for (const auto& msg : msgs)
    {
        if (msg->is<document::text>())
        {
            EXPECT_EQ(msg->get<document::text>().text.find('\0'), std::string::npos)
                << "document::text must not contain NUL bytes";
        }
    }
}

TEST(rtf_parser, basic_text_and_par)
{
    const auto msgs = parse_rtf(
        "{\\rtf1\\ansi First\\par Second}");

    EXPECT_THAT(msgs, Contains(
        MessagePtrWith<document::text>(
            Field(&document::text::text, HasSubstr("First\nSecond")))));
}

TEST(rtf_parser, ansi_hex_escape_without_converter)
{
    // \'e6 is Latin-1 ae = æ. Without a specified codepage, the parser
    // should convert the byte value to Unicode U+00E6.
    const auto msgs = parse_rtf(
        "{\\rtf1\\ansi \\'e6}");

    EXPECT_THAT(msgs, Contains(
        MessagePtrWith<document::text>(
            Field(&document::text::text, StrEq("\xC3" "\xA6")))));
}

TEST(rtf_parser, ignores_hex_null_byte)
{
    const auto msgs = parse_rtf(
        "{\\rtf1\\ansi Text before\\'00 text after}");

    for (const auto& msg : msgs)
    {
        if (msg->is<document::text>())
        {
            EXPECT_EQ(msg->get<document::text>().text.find('\0'), std::string::npos)
                << "document::text must not contain NUL bytes";
        }
    }
}

TEST(rtf_parser, unicode_char_emits_utf8)
{
    // U+05D0 HEBREW LETTER ALEF is decimal 1488 in RTF \uN syntax.
    const auto msgs = parse_rtf(
        "{\\rtf1\\ansi \\u1488 }");

    ASSERT_THAT(msgs, ElementsAre(
        MessagePtrWith<document::document>(_),
        MessagePtrWith<document::text>(
            Field(&document::text::text, StrEq("\xD7\x90"))),
        MessagePtrWith<document::close_document>(_)
    ));
}

TEST(rtf_parser, ignores_font_table_contents)
{
    const auto msgs = parse_rtf(
        "{\\rtf1{\\fonttbl{\\f0 Froman;}}Visible text}");

    for (const auto& msg : msgs)
    {
        if (msg->is<document::text>())
        {
            EXPECT_THAT(msg->get<document::text>().text, Not(HasSubstr("Froman")));
        }
    }
}
