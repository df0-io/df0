/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "content_type_xlsb.h"

#include "stream/step_result.hpp"
#include "zip/archive.hpp"
#include "zip/entry_info.hpp"
#include "zip/span_source.hpp"

namespace df0::content_type::xlsb
{

void detect(data_source& data)
{
    if (data.highest_mime_type_confidence() >= confidence::highest)
		return;
    if (!data.mime_types.empty())
    {
        // NOTE: libmagic < 5.47 often reported xlsb as xlsx.
        // libmagic >= 5.47 (when given a buffer) reports it as a generic zip.
        confidence xlsx_confidence = data.mime_type_confidence(mime_type { "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet" });
        confidence zip_confidence = data.mime_type_confidence(mime_type { "application/zip" });
        if (xlsx_confidence < confidence::medium && zip_confidence < confidence::medium)
            return;
    }

    // STEP 1: Fast Heuristic Check
    // Check Local File Headers at the beginning of the file to avoid full downloads on network streams.
    std::string_view initial_content = data.string_view(length_limit{4096});
    if (initial_content.find("xl/workbook.bin") != std::string_view::npos)
    {
        data.add_mime_type(mime_type { "application/vnd.ms-excel.sheet.binary.macroenabled.12" }, confidence::highest);
        return;
    }

    // STEP 2: Deep Inspection Fallback
    // Parse the ZIP Central Directory at the end of the file if the heuristic failed.
    try
    {
        zip::span_source source{data.span()};
        zip::archive<zip::span_source> zip_archive{source};

        zip_archive.open();

        bool found = false;

        auto entries = zip_archive.entries();

        for (;;)
        {
            auto result = entries.next([&](const zip::entry_info& info)
            {
                if (info.file_name == "xl/workbook.bin")
                    found = true;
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

        if (found)
            data.add_mime_type(
                mime_type { "application/vnd.ms-excel.sheet.binary.macroenabled.12" },
                confidence::highest);
    }
    catch (const std::exception& e)
    {
        // If it was previously detected as xlsx but failed ZIP parsing, downgrade it.
        if (data.mime_type_confidence(mime_type { "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet" }) >= confidence::medium)
        {
            data.add_mime_type(
                mime_type { "application/vnd.openxmlformats-officedocument.spreadsheetml.sheet" },
                confidence::low);
        }
    }
}

} // namespace df0::content_type::xlsb
