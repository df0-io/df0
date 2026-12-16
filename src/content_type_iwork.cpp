/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "content_type_iwork.h"

#include "deflate/decoder.hpp"
#include "zip/archive.hpp"
#include "zip/entry_info.hpp"
#include "zip/span_source.hpp"

#include <array>
#include <string_view>

namespace df0::content_type::iwork
{

void detect(data_source& data)
{
    if (data.highest_mime_type_confidence() >= confidence::highest)
		return;
    if (!data.mime_types.empty())
    {
        confidence zip_confidence = data.mime_type_confidence(mime_type { "application/zip" });
        if (zip_confidence < confidence::medium)
            return;
    }
    zip::span_source source{data.span()};
    zip::archive<zip::span_source> zip_archive{source};

    try
    {
        zip_archive.open();

        bool has_presentation = false;
        bool has_index_xml = false;
        bool has_index_apxl = false;
        bool have_main_info = false;
        zip::entry_info main_info{};

        zip_archive.for_each_entry([&](const zip::entry_info& info)
        {
            if (info.file_name == "presentation.apxl")
            {
                has_presentation = true;
            }
            else if (info.file_name == "index.xml")
            {
                has_index_xml = true;
                main_info = info;
                main_info.file_name = {};
                have_main_info = true;
            }
            else if (info.file_name == "index.apxl")
            {
                has_index_apxl = true;
                main_info = info;
                main_info.file_name = {};
                have_main_info = true;
            }
        });

        if (has_presentation)
        {
            data.add_mime_type(
                mime_type { "application/vnd.apple.keynote" },
                confidence::highest);
        }
        else if (has_index_xml || has_index_apxl)
        {
            if (have_main_info)
            {
                std::array<std::byte, 1024> buffer{};
                std::size_t bytes_read = 0;

                bool read_ok = false;

                if (zip::is_stored(main_info))
                {
                    read_ok = zip_archive.read_entry(main_info, buffer, bytes_read);
                }
                else if (zip::is_deflated(main_info))
                {
                    ::df0::deflate::decoder decoder;
                    read_ok = zip_archive.read_entry(main_info, buffer, bytes_read, decoder);
                }

                if (read_ok)
                {
                    const std::string_view content{
                        reinterpret_cast<const char*>(buffer.data()),
                        bytes_read};

                    if (content.find("<sl:document") != std::string_view::npos)
                        data.add_mime_type(mime_type { "application/vnd.apple.pages" }, confidence::highest);
                    else if (content.find("<ls:document") != std::string_view::npos)
                        data.add_mime_type(mime_type { "application/vnd.apple.numbers" }, confidence::highest);
                    else if (content.find("<key:presentation") != std::string_view::npos)
                        data.add_mime_type(mime_type { "application/vnd.apple.keynote" }, confidence::highest);
                    else
                    {
                        data.add_mime_type(mime_type { "application/vnd.apple.pages" }, confidence::low);
                        data.add_mime_type(mime_type { "application/vnd.apple.numbers" }, confidence::low);
                        data.add_mime_type(mime_type { "application/vnd.apple.keynote" }, confidence::low);
                    }
                }
            }
        }
    }
    catch (const std::exception& e)
    {
        data.add_mime_type(
            mime_type { "application/zip" },
            confidence::low);
    }
}

} // namespace df0::content_type::iwork
