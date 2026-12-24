/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "reader.hpp"

#include "native/inlined/archive.hpp"
#include "entry_info.hpp"
#include "span_source.hpp"
#include "store/entry_reader.hpp"
#include "deflate/entry_reader.hpp"
#include "../stream/step_result.hpp"
#include "../stream/read_result.hpp"
#include "../deflate/decoder.hpp"
#include "../error_tags.h"
#include "../throw_if.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <ios>
#include <istream>
#include <limits>
#include <memory>
#include <string>
#include <variant>
#include <vector>

namespace df0::zip
{

namespace
{

struct cached_entry
{
    std::string file_name;
    std::uint32_t index{0};
    std::uint16_t compression_method{0};
    std::uint32_t crc32{0};
    std::uint64_t compressed_size{0};
    std::uint64_t uncompressed_size{0};
    std::uint64_t local_header_offset{0};
    bool is_encrypted{false};
};

} // namespace

struct reader::impl
{
    using store_reader_t = store::entry_reader<zip::span_source>;
    using deflate_reader_t =
        deflate::entry_reader<zip::span_source, ::df0::deflate::decoder>;

    std::vector<std::byte> owned_data;
    zip::span_source source;
    std::vector<cached_entry> entries;
    bool opened{false};

    // Current streaming state. The active reader delegates all decompression
    // and byte movement to the standard byte-source readers from
    // `[API-STREAM-SOURCE-TAXONOMY]`.
    bool streaming{false};
    std::string streaming_file_name;
    std::unique_ptr<::df0::deflate::decoder> streaming_deflate_backend;
    std::variant<
        std::monostate,
        std::unique_ptr<store_reader_t>,
        std::unique_ptr<deflate_reader_t>> active_reader;

    explicit impl(std::span<const std::byte> src)
        : source{src}
    {
    }

    explicit impl(std::istream& stream)
        : source{std::span<const std::byte>{}}
    {
        stream.seekg(0, std::ios::end);
        const auto size = stream.tellg();
        stream.seekg(0, std::ios::beg);

        DF0_THROW_IF(size < 0, "Could not determine input stream size",
                     errors::uninterpretable_data{});

        DF0_THROW_IF(
            static_cast<std::uintmax_t>(size) >
                static_cast<std::uintmax_t>(
                    (std::numeric_limits<std::size_t>::max)()),
            "Input file is too large for this platform",
            errors::uninterpretable_data{});

        owned_data.resize(static_cast<std::size_t>(size));

        if (size > 0)
        {
            stream.read(reinterpret_cast<char*>(owned_data.data()),
                        static_cast<std::streamsize>(size));

            DF0_THROW_IF(
                !stream || stream.gcount() != static_cast<std::streamsize>(size),
                "Incomplete stream read while materializing ZIP input",
                errors::uninterpretable_data{});
        }

        source = zip::span_source{
            std::span<const std::byte>{owned_data.data(), owned_data.size()}};
    }

    void open()
    {
        opened = false;
        entries.clear();
        streaming = false;
        streaming_file_name.clear();
        active_reader = std::monostate{};

        ::df0::zip::native::inlined::archive<span_source> arch{source};
        arch.open();

        auto entry_cursor = arch.entries();

        for (;;)
        {
            auto result = entry_cursor.next([this](const entry_info& info)
            {
                cached_entry ce{};
                ce.file_name = std::string{info.file_name};
                ce.index = info.index;
                ce.compression_method = info.compression_method;
                ce.crc32 = info.crc32;
                ce.compressed_size = info.compressed_size;
                ce.uncompressed_size = info.uncompressed_size;
                ce.local_header_offset = info.local_header_offset;
                ce.is_encrypted = info.is_encrypted;
                entries.push_back(std::move(ce));
            });

            if (result == df0::stream::step_result::progress)
                continue;

            if (result == df0::stream::step_result::done)
                break;

            if (result == df0::stream::step_result::error)
                throw DF0_MAKE_ERROR(
                    "Failed to enumerate ZIP central directory",
                    errors::uninterpretable_data{});

            DF0_THROW_IF(
                result == df0::stream::step_result::need_input,
                "Unexpected need_input for contiguous ZIP source",
                errors::uninterpretable_data{});
        }

        opened = true;
    }

    const cached_entry* find_entry(const std::string& name) const
    {
        // Preserve legacy `loadDirectory()` behavior: when duplicate
        // names exist, the last central-directory entry wins.
        for (auto it = entries.rbegin(); it != entries.rend(); ++it)
        {
            if (it->file_name == name)
                return &*it;
        }

        return nullptr;
    }

    void close_current()
    {
        streaming = false;
        streaming_file_name.clear();
        active_reader = std::monostate{};
    }

    static entry_info to_entry_info(const cached_entry& e)
    {
        entry_info info{};
        info.file_name = std::string_view{e.file_name};
        info.compression_method = e.compression_method;
        info.crc32 = e.crc32;
        info.compressed_size = e.compressed_size;
        info.uncompressed_size = e.uncompressed_size;
        info.local_header_offset = e.local_header_offset;
        info.is_encrypted = e.is_encrypted;
        return info;
    }

    bool start_entry(const cached_entry& e)
    {
        close_current();

        if (e.is_encrypted)
            return false;

        try
        {
            const entry_info info = to_entry_info(e);

            if (e.compression_method == 0)
            {
                active_reader.emplace<std::unique_ptr<store_reader_t>>(
                    std::make_unique<store_reader_t>(source, info));
            }
            else if (e.compression_method == 8)
            {
                if (!streaming_deflate_backend)
                    streaming_deflate_backend =
                        std::make_unique<::df0::deflate::decoder>();
                else if (!streaming_deflate_backend->reset())
                    return false;

                active_reader.emplace<std::unique_ptr<deflate_reader_t>>(
                    std::make_unique<deflate_reader_t>(
                        source, info, *streaming_deflate_backend));
            }
            else
            {
                return false;
            }
        }
        catch (const std::exception&)
        {
            return false;
        }

        streaming_file_name = e.file_name;
        streaming = true;
        return true;
    }
};

reader::reader(std::span<const std::byte> source)
    : m_impl{std::make_unique<impl>(source)}
{
}

reader::reader(std::istream& source)
    : m_impl{std::make_unique<impl>(source)}
{
}

reader::~reader() = default;

void reader::open()
{
    m_impl->open();
}

bool reader::exists(const std::string& file_name) const
{
    if (!m_impl->opened)
        return false;
    return m_impl->find_entry(file_name) != nullptr;
}

bool reader::get_file_size(const std::string& file_name, std::size_t& file_size)
{
    if (!m_impl->opened)
        return false;

    const auto* e = m_impl->find_entry(file_name);
    if (!e)
        return false;

    file_size = static_cast<std::size_t>(e->uncompressed_size);
    return true;
}

bool reader::read_filled(
    const std::string& file_name,
    std::span<std::byte> dest,
    std::size_t& bytes_read)
{
    bytes_read = 0;

    auto& st = *m_impl;
    if (!st.opened)
        return false;
    if (dest.empty())
        return true;

    if (!st.streaming || st.streaming_file_name != file_name)
    {
        const auto* e = st.find_entry(file_name);
        if (!e || e->is_encrypted)
            return false;
        if (!st.start_entry(*e))
            return false;
    }

    std::size_t total_read = 0;

    while (total_read < dest.size())
    {
        auto result = std::visit(
            [dest, total_read](auto& reader_ptr) -> df0::stream::read_result
            {
                using reader_ptr_t = std::decay_t<decltype(reader_ptr)>;

                if constexpr (std::is_same_v<reader_ptr_t, std::monostate>)
                    return {.status = df0::stream::step_result::done};
                else
                    return reader_ptr->read_some(dest.subspan(total_read));
            },
            st.active_reader);

        if (result.status == df0::stream::step_result::progress &&
            !result.data.empty())
        {
            const auto out = result.data;

            if (out.data() != dest.data() + total_read)
                std::memmove(dest.data() + total_read, out.data(), out.size());

            total_read += out.size();
            continue;
        }

        bytes_read = total_read;

        if (result.status == df0::stream::step_result::done)
        {
            // If we already delivered bytes before reaching EOF, leave the
            // active reader in its completed state. The next call must
            // observe zero bytes for EOF rather than restarting the entry.
            if (total_read == 0)
                st.close_current();

            return true;
        }

        // need_input or error. Never leave a partially advanced reader
        // active after a terminal failure.
        st.close_current();
        return false;
    }

    bytes_read = total_read;
    return true;
}

void reader::close_entry()
{
    m_impl->close_current();
}

} // namespace df0::zip
