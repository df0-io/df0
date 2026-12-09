/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "contains_type.h" // IWYU pragma: keep
#include "content_type.h"
#include "error_tags.h"
#include "message_matchers.h" // IWYU pragma: keep
#include "ocr_parser.h"
#include "pipeline/input_element.hpp"
#include "pipeline/output_element.hpp"
#include "plain_text_exporter.h"

#include <fstream>
#include <sstream>

using namespace df0;
using namespace testing;

TEST(ocr_parser, leptonica_stderr_capturer)
{
    try
    {
        data_source{std::string{"Incorrect image data"}, 
            mime_type{"image/jpeg"}, confidence::highest} |
            ocr_parser{} | std::vector<message_ptr>{};
        FAIL() << "ocr_parser should have thrown an exception";
    }
    catch (const std::exception& e)
    {
        ASSERT_TRUE(errors::contains_type<errors::uninterpretable_data>(e))
            << "Thrown exception diagnostic message:\n" << errors::diagnostic_message(e);
        ASSERT_THAT(errors::diagnostic_message(e), HasSubstr(
            "with context \"leptonica_stderr_capturer.contents(): Error in pixReadMem: Unknown format: no pix returned\""));
    }
}

TEST(ocr_parser, large_white_low_dpi_png_does_not_overflow_histogram)
{
    // 1500x1500 at 100 DPI. The low DPI triggers 2x scaling and creates
    // a 3000x3000 image. Before sum was promoted to double, the old
    // signed 32-bit multiplication could overflow for a high histogram bin.
    std::ifstream input{
        "large-white-100dpi.png",
        std::ios::binary
    };
    ASSERT_TRUE(input.good());

    std::ostringstream output_stream;

    EXPECT_NO_THROW(
        input |
        content_type::detector{} |
        ocr_parser{} |
        plain_text_exporter{} |
        output_stream
    );

    SUCCEED();
}

TEST(ocr_parser, missing_dpi_png_does_not_throw)
{
    std::ifstream input{
        "missing-dpi-eng.png",
        std::ios::binary
    };
    ASSERT_TRUE(input.good());

    std::ostringstream output_stream;

    EXPECT_NO_THROW(
        input |
        content_type::detector{} |
        ocr_parser{} |
        plain_text_exporter{} |
        output_stream
    );
}
