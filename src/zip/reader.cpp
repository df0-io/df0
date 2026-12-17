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
#include "../deflate/decoder.hpp"
#include "../error_tags.h"
#include "../throw_if.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <ios>
#include <istream>
#include <memory>
#include <string>
#include <vector>

namespace df0::zip
{

namespace
{

struct span_source
{
    std::span<const std::byte> data;

    std::uint64_t size() const noexcept
    {
        return data.size();
    }

    std::span<const std::byte> read(
        std::uint64_t offset,
        std::size_t max_len) const noexcept
    {
        if (offset >= data.size())
            return {};
        const auto available =
            data.size() - static_cast<std::size_t>(offset);
        const auto take = std::min(max_len, available);
        return data.subspan(static_cast<std::size_t>(offset), take);
    }
};

struct cached_entry
{
    std::string file_name;
    std::uint32_t index{0};
    std::uint16_t compression_method{0};
    std::uint64_t compressed_size{0};
    std::uint64_t uncompressed_size{0};
    std::uint64_t local_header_offset{0};
    bool is_encrypted{false};
};

} // namespace

struct reader::impl
{
    std::vector<std::byte> owned_data;
    span_source source;
    std::vector<cached_entry> entries;
    bool opened{false};

    // Current streaming state.
    bool streaming{false};
    std::string streaming_file_name;
    std::uint16_t streaming_compression_method{0};
    std::uint64_t streaming_in_pos{0};
    std::uint64_t streaming_in_remaining{0};
    std::unique_ptr<::df0::deflate::decoder> streaming_decoder;

    explicit impl(std::span<const std::byte> src)
        : source{src}
    {
    }

    explicit impl(std::istream& stream)
        : source{}
    {
        stream.seekg(0, std::ios::end);
        const auto size = stream.tellg();
        stream.seekg(0, std::ios::beg);

        DF0_THROW_IF(size < 0, "Could not determine input stream size",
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

        source.data = std::span<const std::byte>{
            owned_data.data(), owned_data.size()};
    }

    void open()
    {
        entries.clear();
        streaming = false;
        streaming_file_name.clear();
        streaming_in_pos = 0;
        streaming_in_remaining = 0;

        ::df0::zip::native::inlined::archive<span_source> arch{source};
        arch.open();

        arch.for_each_entry([this](const entry_info& info)
        {
            cached_entry ce{};
            ce.file_name = std::string{info.file_name};
            ce.index = info.index;
            ce.compression_method = info.compression_method;
            ce.compressed_size = info.compressed_size;
            ce.uncompressed_size = info.uncompressed_size;
            ce.local_header_offset = info.local_header_offset;
            ce.is_encrypted = info.is_encrypted;
            entries.push_back(std::move(ce));
        });

        opened = true;
    }

    const cached_entry* find_entry(const std::string& name) const
    {
        for (const auto& e : entries)
            if (e.file_name == name)
                return &e;
        return nullptr;
    }

    void close_current()
    {
        streaming = false;
        streaming_file_name.clear();
        streaming_in_pos = 0;
        streaming_in_remaining = 0;
        streaming_compression_method = 0;
    }

    bool start_entry(const cached_entry& e)
    {
        close_current();

        if (e.is_encrypted)
            return false;

        auto lfh = source.read(e.local_header_offset, 30);
        if (lfh.size() < 30)
            return false;

        if (df0::zip::native::inlined::detail::read_u32_le(lfh.data()) != 0x04034b50u)
            return false;

        std::uint16_t fname_len =
            df0::zip::native::inlined::detail::read_u16_le(lfh.data() + 26);
        std::uint16_t extra_len =
            df0::zip::native::inlined::detail::read_u16_le(lfh.data() + 28);

        if (e.compression_method == 8)
        {
            if (!streaming_decoder)
                streaming_decoder = std::make_unique<::df0::deflate::decoder>();
            else if (!streaming_decoder->reset())
                return false;
        }

        streaming = true;
        streaming_file_name = e.file_name;
        streaming_compression_method = e.compression_method;
        streaming_in_pos = e.local_header_offset + 30 + fname_len + extra_len;
        streaming_in_remaining = e.compressed_size;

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

bool reader::read_chunk(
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

    // STORE entry — no decompression.
    if (st.streaming_compression_method == 0)
    {
        if (st.streaming_in_remaining == 0)
        {
            st.close_current();
            return true;
        }

        const auto chunk_len = std::min<std::size_t>(
            dest.size(),
            static_cast<std::size_t>(st.streaming_in_remaining));
        auto chunk = st.source.read(st.streaming_in_pos, chunk_len);
        if (chunk.size() < chunk_len)
        {
            st.close_current();
            return false;
        }
        const auto to_copy = std::min(dest.size(), chunk.size());
        if (to_copy > 0)
            std::memcpy(dest.data(), chunk.data(), to_copy);

        st.streaming_in_pos += to_copy;
        st.streaming_in_remaining -= to_copy;
        bytes_read = to_copy;

        if (st.streaming_in_remaining == 0)
            st.close_current();

        return true;
    }

    // DEFLATE entry — feed source spans through the decoder.
    if (st.streaming_compression_method == 8)
    {
        if (!st.streaming_decoder)
            return false;

        std::size_t out_pos = 0;

        while (out_pos < dest.size())
        {
            if (st.streaming_in_remaining == 0)
                break;

            const auto in_chunk_len = std::min<std::size_t>(
                static_cast<std::size_t>(st.streaming_in_remaining), 4096);
            auto in_chunk = st.source.read(st.streaming_in_pos, in_chunk_len);
            if (in_chunk.empty())
                return false;

            const bool finished =
                (st.streaming_in_remaining == in_chunk.size());
            auto res = st.streaming_decoder->pump(
                in_chunk, dest.subspan(out_pos), finished);

            st.streaming_in_pos += res.input_consumed;
            st.streaming_in_remaining -= res.input_consumed;
            out_pos += res.output_produced;

            if (res.error)
            {
                st.close_current();
                return false;
            }

            if (res.done)
            {
                st.close_current();
                bytes_read = out_pos;
                return true;
            }

            if (res.input_consumed == 0 && res.output_produced == 0)
            {
                st.close_current();
                return false;
            }
        }

        bytes_read = out_pos;
        return true;
    }

    return false;
}

void reader::close_reading_file()
{
    m_impl->close_current();
}

} // namespace df0::zip
