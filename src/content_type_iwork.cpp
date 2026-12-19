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
#include "stream/step_result.hpp"
#include "zip/archive.hpp"
#include "zip/deflate/entry_reader.hpp"
#include "zip/entry_info.hpp"
#include "zip/span_source.hpp"
#include "zip/store/entry_reader.hpp"

#include <algorithm>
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

/**
 * @brief Streams @p reader and searches for iWork root markers.
 *
 * Uses a bounded carry buffer (see `[API-STREAM-SEARCH_CARRY]`) so no
 * chunk-sized heap allocations happen and markers split across chunk
 * boundaries are still recognised.
 */
template<typename Reader>
void scan_for_markers(Reader& reader, marker_state& state)
{
    // Longest marker is "<key:presentation" (17 chars).
    constexpr std::size_t carry_bytes = 16;
    constexpr std::size_t chunk_bytes = 512;

    std::byte buffer[chunk_bytes];

    char carry[carry_bytes];
    std::size_t carry_len = 0;

    while (!state.done())
    {
        auto res = reader.read_some(
            std::span<std::byte>{buffer, sizeof(buffer)});

        if (res.status != df0::stream::step_result::progress ||
            res.data.empty())
            break;

        const auto chunk_bytes_span = res.data;

        const std::string_view chunk{
            reinterpret_cast<const char*>(chunk_bytes_span.data()),
            chunk_bytes_span.size()};

        // Search the chunk body.
        if (chunk.find("<sl:document") != std::string_view::npos)
            state.pages = true;
        if (chunk.find("<ls:document") != std::string_view::npos)
            state.numbers = true;
        if (chunk.find("<key:presentation") != std::string_view::npos)
            state.keynote = true;
        if (state.done())
            break;

        // Search the boundary (previous carry + first part of chunk).
        const std::size_t take =
            std::min<std::size_t>(carry_bytes, chunk.size());
        char boundary[carry_bytes * 2];
        if (carry_len > 0)
            std::memcpy(boundary, carry, carry_len);
        if (take > 0)
            std::memcpy(boundary + carry_len, chunk.data(), take);

        const std::string_view bs{boundary, carry_len + take};
        if (bs.find("<sl:document") != std::string_view::npos)
            state.pages = true;
        if (bs.find("<ls:document") != std::string_view::npos)
            state.numbers = true;
        if (bs.find("<key:presentation") != std::string_view::npos)
            state.keynote = true;
        if (state.done())
            break;

        // Update carry with the tail of the stream.
        if (chunk.size() >= carry_bytes)
        {
            std::memcpy(carry,
                        chunk.data() + chunk.size() - carry_bytes,
                        carry_bytes);
            carry_len = carry_bytes;
        }
        else
        {
            char combined[carry_bytes * 2];
            if (carry_len > 0)
                std::memcpy(combined, carry, carry_len);
            std::memcpy(combined + carry_len, chunk.data(), chunk.size());

            const std::size_t total = carry_len + chunk.size();
            const std::size_t new_len =
                std::min<std::size_t>(carry_bytes, total);
            std::memcpy(carry, combined + total - new_len, new_len);
            carry_len = new_len;
        }
    }
}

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

    zip::span_source source{data.span()};
    zip::archive<zip::span_source> archive{source};

    try
    {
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

        if (zip::is_stored(*main_info))
        {
            zip::store::entry_reader<zip::span_source> reader{
                source, *main_info};
            scan_for_markers(reader, state);
        }
        else if (zip::is_deflated(*main_info))
        {
            ::df0::deflate::decoder decoder;
            zip::deflate::entry_reader<
                zip::span_source, ::df0::deflate::decoder> reader{
                source, *main_info, decoder};
            scan_for_markers(reader, state);
        }
        else
        {
            return;
        }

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
    catch (const std::exception&)
    {
        data.add_mime_type(
            mime_type{"application/zip"},
            confidence::low);
    }
}

} // namespace df0::content_type::iwork
