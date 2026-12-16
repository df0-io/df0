/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "zip/reader.hpp"
#include "gtest/gtest.h"
#include "error.h"

#include <cstddef>
#include <stdexcept>
#include <vector>

using namespace df0;

TEST(ZipReader, OpenInvalidArchiveThrows)
{
    std::vector<std::byte> empty_zip;
    zip::reader reader{empty_zip};

    // Temporary expectation for the first build: `archive::open()` still
    // throws std::runtime_error. This will be replaced by a proper DF-0
    // error once the archive error taxonomy is fixed.
    EXPECT_THROW(reader.open(), std::runtime_error);
}
