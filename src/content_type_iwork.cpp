/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "content_type_iwork.h"

#include "zip/reader.hpp"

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
    zip::reader unzip{data.span()};
    try
    {
        unzip.open();
        if (unzip.exists("presentation.apxl"))
            data.add_mime_type(mime_type { "application/vnd.apple.keynote" }, confidence::highest);
        else if (unzip.exists("index.xml") || unzip.exists("index.apxl"))
        {
            std::string contents;
            const std::string main_xml_name =
                unzip.exists("index.xml") ? std::string{"index.xml"} : std::string{"index.apxl"};
            unzip.read_into(main_xml_name, [&contents](std::span<const std::byte> chunk)
            {
                contents.append(
                    reinterpret_cast<const char*>(chunk.data()),
                    chunk.size());
            });
            if (contents.find("<sl:document") != std::string::npos)
                data.add_mime_type(mime_type { "application/vnd.apple.pages" }, confidence::highest);
            else if (contents.find("<ls:document") != std::string::npos)
                data.add_mime_type(mime_type { "application/vnd.apple.numbers" }, confidence::highest);
            else if (contents.find("<key:presentation") != std::string::npos)
                data.add_mime_type(mime_type { "application/vnd.apple.keynote" }, confidence::highest);
            else
            {
                data.add_mime_type(mime_type { "application/vnd.apple.pages" }, confidence::low);
                data.add_mime_type(mime_type { "application/vnd.apple.numbers" }, confidence::low);
                data.add_mime_type(mime_type { "application/vnd.apple.keynote" }, confidence::low);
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
