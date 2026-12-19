/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "content_type_odf_ooxml.h"

#include "deflate/decoder.hpp"
#include "stream/pattern_searcher.hpp"
#include "stream/step_result.hpp"
#include "zip/archive.hpp"
#include "zip/deflate/entry_reader.hpp"
#include "zip/entry_info.hpp"
#include "zip/span_source.hpp"
#include "zip/store/entry_reader.hpp"

#include <array>
#include <cstring>
#include <string_view>

namespace df0::content_type::odf_ooxml
{

void detect(data_source& data)
{
    if (data.highest_mime_type_confidence() >= confidence::highest)
        return;

    if (!data.mime_types.empty() && data.mime_type_confidence(mime_type{"application/zip"}) < confidence::medium)
        return;

    // STEP 1: Fast Heuristic Check
    // ZIP files store their definitive index (the Central Directory) at the very END of the file.
    // libmagic >= 5.47 fails to detect OOXML/ODF from memory buffers because it cannot seek to the end.
    // To avoid downloading entire files on network streams, we first check the Local File Headers 
    // located at the beginning of the file (first 4KB).
    std::string_view initial_content = data.string_view(length_limit{4096});

    if (initial_content.find("mimetypeapplication/vnd.oasis.opendocument.text") != std::string_view::npos) {
        data.add_mime_type(mime_type{"application/vnd.oasis.opendocument.text"}, confidence::highest); return;
    } else if (initial_content.find("mimetypeapplication/vnd.oasis.opendocument.spreadsheet") != std::string_view::npos) {
        data.add_mime_type(mime_type{"application/vnd.oasis.opendocument.spreadsheet"}, confidence::highest); return;
    } else if (initial_content.find("mimetypeapplication/vnd.oasis.opendocument.presentation") != std::string_view::npos) {
        data.add_mime_type(mime_type{"application/vnd.oasis.opendocument.presentation"}, confidence::highest); return;
    } else if (initial_content.find("mimetypeapplication/vnd.oasis.opendocument.graphics") != std::string_view::npos) {
        data.add_mime_type(mime_type{"application/vnd.oasis.opendocument.graphics"}, confidence::highest); return;
    } else if (initial_content.find("word/document.xml") != std::string_view::npos) {
        data.add_mime_type(mime_type{"application/vnd.openxmlformats-officedocument.wordprocessingml.document"}, confidence::highest); return;
    } else if (initial_content.find("xl/workbook.xml") != std::string_view::npos) {
        data.add_mime_type(mime_type{"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"}, confidence::highest); return;
    } else if (initial_content.find("ppt/presentation.xml") != std::string_view::npos) {
        data.add_mime_type(mime_type{"application/vnd.openxmlformats-officedocument.presentationml.presentation"}, confidence::highest); return;
    }

    // STEP 2: Deep Inspection Fallback
    // If the identifying files were not in the first 4KB (e.g., the ZIP was packed in a non-standard order),
    // we prioritize quality over speed and parse the actual ZIP Central Directory.
    try
    {
        zip::span_source source{data.span()};
        zip::archive<zip::span_source> zip_archive{source};

        zip_archive.open();

        bool is_docx = false;
        bool is_xlsx = false;
        bool is_pptx = false;
        bool has_mimetype = false;
        zip::entry_info mimetype_info{};

        auto entries = zip_archive.entries();

        for (;;)
        {
            auto result = entries.next([&](const zip::entry_info& info)
            {
                if (info.file_name == "word/document.xml")
                {
                    is_docx = true;
                }
                else if (info.file_name == "xl/workbook.xml")
                {
                    is_xlsx = true;
                }
                else if (info.file_name == "ppt/presentation.xml")
                {
                    is_pptx = true;
                }
                else if (info.file_name == "mimetype")
                {
                    has_mimetype = true;
                    // Copy only the metadata we need. Do not retain
                    // `file_name`, since it points into the central-directory
                    // span and is only valid for the duration of this callback.
                    mimetype_info = info;
                    mimetype_info.file_name = {};
                }
            });

            if (result == df0::stream::step_result::progress)
                continue;

            if (result == df0::stream::step_result::done)
                break;

            if (result == df0::stream::step_result::error)
            {
                throw DF0_MAKE_ERROR(
                    "ZIP directory cursor reported an error",
                    errors::uninterpretable_data{});
            }

            DF0_THROW_IF(
                result == df0::stream::step_result::need_input,
                "Unexpected need_input for contiguous ZIP source",
                errors::uninterpretable_data{});
        }

        if (is_docx)
        {
            data.add_mime_type(
                mime_type{"application/vnd.openxmlformats-officedocument.wordprocessingml.document"},
                confidence::highest);
        }
        else if (is_xlsx)
        {
            data.add_mime_type(
                mime_type{"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet"},
                confidence::highest);
        }
        else if (is_pptx)
        {
            data.add_mime_type(
                mime_type{"application/vnd.openxmlformats-officedocument.presentationml.presentation"},
                confidence::highest);
        }
        else if (has_mimetype)
        {
            std::array<std::string_view, 4> patterns = {
                "application/vnd.oasis.opendocument.text",
                "application/vnd.oasis.opendocument.spreadsheet",
                "application/vnd.oasis.opendocument.presentation",
                "application/vnd.oasis.opendocument.graphics"
            };

            bool found_text = false;
            bool found_spreadsheet = false;
            bool found_presentation = false;
            bool found_graphics = false;

            auto handle_match = [&](const auto& match)
            {
                switch (match.pattern_index)
                {
                case 0: found_text = true; break;
                case 1: found_spreadsheet = true; break;
                case 2: found_presentation = true; break;
                case 3: found_graphics = true; break;
                default: break;
                }
            };

            bool search_succeeded = false;

            if (zip::is_stored(mimetype_info))
            {
                zip::store::entry_reader<zip::span_source> reader{
                    source, mimetype_info};

                stream::native::inlined::pattern_searcher searcher{
                    reader,
                    stream::pattern_view{std::span<const std::string_view>{patterns}}};

                for (;;)
                {
                    auto r = searcher.next(handle_match);

                    if (r == df0::stream::step_result::progress)
                        continue;

                    if (r == df0::stream::step_result::done)
                        search_succeeded = true;

                    break;
                }
            }
            else if (zip::is_deflated(mimetype_info))
            {
                ::df0::deflate::decoder decoder;

                zip::deflate::entry_reader<
                    zip::span_source, ::df0::deflate::decoder> reader{
                        source, mimetype_info, decoder};

                stream::native::inlined::pattern_searcher searcher{
                    reader,
                    stream::pattern_view{std::span<const std::string_view>{patterns}}};

                for (;;)
                {
                    auto r = searcher.next(handle_match);

                    if (r == df0::stream::step_result::progress)
                        continue;

                    if (r == df0::stream::step_result::done)
                        search_succeeded = true;

                    break;
                }
            }

            if (!search_succeeded)
            {
                // Do not publish an ODF mimetype from a failed or truncated
                // ODF stream.
            }
            else if (found_text)
                data.add_mime_type(mime_type{"application/vnd.oasis.opendocument.text"}, confidence::highest);
            else if (found_spreadsheet)
                data.add_mime_type(mime_type{"application/vnd.oasis.opendocument.spreadsheet"}, confidence::highest);
            else if (found_presentation)
                data.add_mime_type(mime_type{"application/vnd.oasis.opendocument.presentation"}, confidence::highest);
            else if (found_graphics)
                data.add_mime_type(mime_type{"application/vnd.oasis.opendocument.graphics"}, confidence::highest);
        }
    }
    // ZIP structure errors are not propagated for content-type
    // detection. Detection is best-effort and malformed archives
    // intentionally fall back to existing MIME hints.
    catch (const std::exception&)
    {
    }
}

} // namespace df0::content_type::odf_ooxml
