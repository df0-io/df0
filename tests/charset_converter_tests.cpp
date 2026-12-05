/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "charset_converter.h"
#include "gtest/gtest.h"

#include <exception>
#include <string>
#include <string_view>

using namespace df0;

TEST(charset_converter, cp1255_per_byte_conversion)
{
    charset_converter converter{"CP1255", "UTF-8"};

    // Raw CP1255 bytes for Hebrew "שלום" = "shalom" / "peace".
    //
    // Explicit hex bytes are intentional. They ensure this test is testing
    // exact CP1255 input rather than UTF-8 Hebrew source text.
    const std::string input =
        "\xF9" "\xEC" "\xE5" "\xED";

    std::string result;
    for (char ch : input)
    {
        result += converter.convert(std::string_view(&ch, 1));
    }

    // UTF-8 for the same Hebrew word: "שלום".
    //
    // Adjacent string literals are used per byte so that future edits cannot
    // accidentally merge two `\xNN` escapes into a single hexadecimal value.
    EXPECT_EQ(result,
        "\xD7\xA9" "\xD7\x9C" "\xD7\x95" "\xD7\x9D");
}

TEST(charset_converter, cp1255_full_string_conversion)
{
    charset_converter converter{"CP1255", "UTF-8"};

    // Raw CP1255 bytes for Hebrew "שלום" = "shalom" / "peace".
    const std::string input =
        "\xF9" "\xEC" "\xE5" "\xED";

    // UTF-8 for the same Hebrew word.
    EXPECT_EQ(converter.convert(input),
        "\xD7\xA9" "\xD7\x9C" "\xD7\x95" "\xD7\x9D");
}

TEST(charset_converter, cp1250_polish_conversion)
{
    charset_converter converter{"CP1250", "UTF-8"};

    // CP1250 bytes for Polish "ąśćłż".
    const std::string input =
        "\xB9" "\x9C" "\xE6" "\xB3" "\xBF";

    // UTF-8 for the same Polish text.
    EXPECT_EQ(converter.convert(input),
        "\xC4\x85" "\xC5\x9B" "\xC4\x87" "\xC5\x82" "\xC5\xBC");
}

TEST(charset_converter, utf8_to_cp1255_hebrew)
{
    charset_converter converter{"UTF-8", "CP1255"};

    // UTF-8 for Hebrew "ש".
    const std::string input =
        "\xD7\xA9";

    // CP1255 byte for Hebrew "ש".
    EXPECT_EQ(converter.convert(input), "\xF9");
}

TEST(charset_converter, empty_input_returns_empty)
{
    charset_converter converter{"CP1255", "UTF-8"};

    EXPECT_TRUE(converter.convert("").empty());
}

TEST(charset_converter, invalid_charset_throws)
{
    EXPECT_THROW(charset_converter("UTF-8", "INVALID-CHARSET"), std::exception);
}
