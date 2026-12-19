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
#include "deflate/decoder.hpp"
#include "error_tags.h"
#include "stream/pattern_searcher.hpp"
#include "stream/step_result.hpp"
#include "zip/archive.hpp"
#include "zip/deflate/entry_reader.hpp"
#include "zip/entry_info.hpp"
#include "zip/span_source.hpp"
#include "zip/store/entry_reader.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <exception>
#include <string_view>

namespace df0::content_type::iwork
{

namespace
{

struct marker_state
{
    bool pages{false};
    bool numbers{false};
    bool keynote{false};

    bool done() const noexcept
    {
        return pages || numbers || keynote;
    }
};

} // namespace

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

    try
    {
        zip::span_source source{data.span()};
        zip::archive<zip::span_source> archive{source};

        archive.open();

        bool has_presentation_apxl = false;
        bool has_index_xml = false;
        bool has_index_apxl = false;
        zip::entry_info index_xml_info{};
        zip::entry_info index_apxl_info{};

        auto entries = archive.entries();

        for (;;)
        {
            auto result = entries.next([&](const zip::entry_info& info)
            {
                if (info.file_name == "presentation.apxl")
                {
                    has_presentation_apxl = true;
                }
                else if (info.file_name == "index.xml")
                {
                    has_index_xml = true;
                    index_xml_info = info;
                    index_xml_info.file_name = {};
                }
                else if (info.file_name == "index.apxl")
                {
                    has_index_apxl = true;
                    index_apxl_info = info;
                    index_apxl_info.file_name = {};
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

        if (has_presentation_apxl)
        {
            data.add_mime_type(
                mime_type{"application/vnd.apple.keynote"},
                confidence::highest);
            return;
        }

        const zip::entry_info* main_info = nullptr;
        if (has_index_xml)
            main_info = &index_xml_info;
        else if (has_index_apxl)
            main_info = &index_apxl_info;
        else
            return;

        marker_state state;

        std::array<std::string_view, 3> patterns = {
            "<sl:document",
            "<ls:document",
            "<key:presentation"
        };

        auto handle_match = [&](const auto& match)
        {
            switch (match.pattern_index)
            {
            case 0: state.pages = true; break;
            case 1: state.numbers = true; break;
            case 2: state.keynote = true; break;
            default: break;
            }
        };

        bool search_succeeded = false;

        if (zip::is_stored(*main_info))
        {
            zip::store::entry_reader<zip::span_source> reader{
                source, *main_info};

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
        else if (zip::is_deflated(*main_info))
        {
            ::df0::deflate::decoder decoder;
            zip::deflate::entry_reader<
                zip::span_source, ::df0::deflate::decoder> reader{
                    source, *main_info, decoder};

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
        else
        {
            return;
        }

        if (!search_succeeded)
            return;

        if (state.pages)
        {
            data.add_mime_type(
                mime_type{"application/vnd.apple.pages"},
                confidence::highest);
            return;
        }

        if (state.numbers)
        {
            data.add_mime_type(
                mime_type{"application/vnd.apple.numbers"},
                confidence::highest);
            return;
        }

        if (state.keynote)
        {
            data.add_mime_type(
                mime_type{"application/vnd.apple.keynote"},
                confidence::highest);
            return;
        }
    }
    // ZIP structure errors are not propagated for content-type
    // detection. Detection is best-effort and malformed archives
    // intentionally fall back to existing MIME hints.
    catch (const std::exception&)
    {
        data.add_mime_type(
            mime_type{"application/zip"},
            confidence::low);
    }
}

} // namespace df0::content_type::iwork
