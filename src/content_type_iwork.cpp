/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "content_type_iwork.h"

#include "data_source.h"
#include "zip/reader.hpp"
#include "error_tags.h"
#include "throw_if.h"

#include <exception>
#include <string>
#include <string_view>

namespace df0::content_type::iwork
{

void detect(data_source& data)
{
    if (data.highest_mime_type_confidence() >= confidence::highest)
        return;
    if (!data.mime_types.empty())
    {
        confidence zip_confidence = data.mime_type_confidence(mime_type{"application/zip"});
        if (zip_confidence < confidence::medium)
            return;
    }

    zip::reader unzip{data.span()};

    try
    {
        unzip.open();

        if (unzip.exists("presentation.apxl"))
        {
            data.add_mime_type(
                mime_type{"application/vnd.apple.keynote"},
                confidence::highest);
            return;
        }

        std::string main_file;
        if (unzip.exists("index.xml"))
            main_file = "index.xml";
        else if (unzip.exists("index.apxl"))
            main_file = "index.apxl";
        else
            return;

        struct marker_found
        {
        };

        std::string tail;
        bool found_pages = false;
        bool found_numbers = false;
        bool found_keynote = false;

        try
        {
            unzip.read_into(
                main_file,
                [&](std::span<const std::byte> chunk)
                {
                    std::string_view sv{
                        reinterpret_cast<const char*>(chunk.data()),
                        chunk.size()};

                    std::string combined = tail + std::string{sv};

                    if (combined.find("<sl:document") != std::string::npos)
                        found_pages = true;
                    if (combined.find("<ls:document") != std::string::npos)
                        found_numbers = true;
                    if (combined.find("<key:presentation") != std::string::npos)
                        found_keynote = true;

                    if (found_pages || found_numbers || found_keynote)
                        throw marker_found{};

                    constexpr std::size_t lag = 31; // enough to catch split marker
                    const std::size_t keep = std::min(lag, combined.size());
                    tail = combined.substr(combined.size() - keep);
                });
        }
        catch (marker_found&)
        {
            // Marker found; do not read the whole entry.
        }

        if (found_pages)
        {
            data.add_mime_type(
                mime_type{"application/vnd.apple.pages"},
                confidence::highest);
            return;
        }

        if (found_numbers)
        {
            data.add_mime_type(
                mime_type{"application/vnd.apple.numbers"},
                confidence::highest);
            return;
        }

        if (found_keynote)
        {
            data.add_mime_type(
                mime_type{"application/vnd.apple.keynote"},
                confidence::highest);
            return;
        }
    }
    catch (const std::exception&)
    {
        data.add_mime_type(
            mime_type{"application/zip"},
            confidence::low);
    }
}

} // namespace df0::content_type::iwork
