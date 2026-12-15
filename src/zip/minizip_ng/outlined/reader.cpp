/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "reader.hpp"

#include <mz.h>
#include <mz_strm.h>
#include <mz_strm_mem.h>
#include <mz_zip.h>
#include <mz_zip_rw.h>

#include <cstdint>
#include <cstring>
#include <limits>
#include <string>

#include "../../../throw_if.h"

namespace df0::zip::minizip_ng::outlined
{

namespace
{

// minizip-ng interprets this argument as "ignore case" when non-zero.
// It replaces the legacy minizip CASESENSITIVITY flag.
constexpr uint8_t ignore_case = 1;

} // anonymous namespace

reader::reader(std::span<const std::byte> source)
    : m_state{source, 0, 0, false}
{
}

reader::~reader()
{
    if (m_state.archive != 0)
    {
        void* archive = reinterpret_cast<void*>(m_state.archive);
        if (m_state.opened_for_chunks)
        {
            mz_zip_reader_entry_close(archive);
            m_state.opened_for_chunks = false;
        }
        mz_zip_reader_close(archive);
        mz_zip_reader_delete(&archive);
        m_state.archive = 0;
    }

    if (m_state.buffer != 0)
    {
        void* stream = reinterpret_cast<void*>(m_state.buffer);
        mz_stream_mem_delete(&stream);
        m_state.buffer = 0;
    }
}

void reader::open()
{
    void* archive = mz_zip_reader_create();
    void* stream = mz_stream_mem_create();

    try
    {
        DF0_THROW_IF(archive == nullptr, "Could not create minizip-ng ZIP reader");
        DF0_THROW_IF(stream == nullptr, "Could not create minizip-ng memory stream");
        DF0_THROW_IF(
            m_state.source.size() > static_cast<std::size_t>(std::numeric_limits<int32_t>::max()),
            "ZIP source exceeds the minizip-ng memory stream limit");

        // The memory stream neither owns nor copies the buffer. The span is
        // owned by the caller and must outlive this state.
        DF0_THROW_IF(
            mz_stream_mem_set_buffer(
                stream,
                const_cast<void*>(static_cast<const void*>(m_state.source.data())),
                static_cast<int32_t>(m_state.source.size())) != MZ_OK,
            "Could not set the minizip-ng memory stream buffer");

        DF0_THROW_IF(
            mz_zip_reader_open(archive, stream) != MZ_OK,
            "Could not open ZIP archive");
    }
    catch (...)
    {
        if (archive != nullptr)
            mz_zip_reader_delete(&archive);
        if (stream != nullptr)
            mz_stream_mem_delete(&stream);
        throw;
    }

    m_state.archive = reinterpret_cast<std::uintptr_t>(archive);
    m_state.buffer = reinterpret_cast<std::uintptr_t>(stream);
}

bool reader::exists(const std::string& file_name) const
{
    void* archive = reinterpret_cast<void*>(m_state.archive);
    if (archive == nullptr)
        return false;

    return mz_zip_reader_locate_entry(archive, file_name.c_str(), ignore_case) == MZ_OK;
}

bool reader::get_file_size(const std::string& file_name, std::size_t& file_size)
{
    void* archive = reinterpret_cast<void*>(m_state.archive);
    if (archive == nullptr)
        return false;

    if (mz_zip_reader_locate_entry(archive, file_name.c_str(), ignore_case) != MZ_OK)
        return false;

    mz_zip_file* info = nullptr;
    if (mz_zip_reader_entry_get_info(archive, &info) != MZ_OK || info == nullptr)
        return false;

    file_size = static_cast<std::size_t>(info->uncompressed_size);
    return true;
}

bool reader::read_chunk(
    const std::string& file_name,
    std::span<std::byte> dest,
    std::size_t& bytes_read)
{
    bytes_read = 0;

    if (dest.empty())
        return true;

    void* archive = reinterpret_cast<void*>(m_state.archive);
    if (archive == nullptr)
        return false;

    if (!m_state.opened_for_chunks)
    {
        if (mz_zip_reader_locate_entry(archive, file_name.c_str(), ignore_case) != MZ_OK)
            return false;

        if (mz_zip_reader_entry_open(archive) != MZ_OK)
            return false;

        m_state.opened_for_chunks = true;
    }

    const int32_t bytes =
        mz_zip_reader_entry_read(
            archive,
            reinterpret_cast<char*>(dest.data()),
            static_cast<int32_t>(dest.size()));

    if (bytes < 0)
    {
        mz_zip_reader_entry_close(archive);
        m_state.opened_for_chunks = false;
        return false;
    }

    bytes_read = static_cast<std::size_t>(bytes);

    if (bytes_read < dest.size())
    {
        mz_zip_reader_entry_close(archive);
        m_state.opened_for_chunks = false;
    }

    return true;
}

void reader::close_reading_file()
{
    if (!m_state.opened_for_chunks)
        return;

    void* archive = reinterpret_cast<void*>(m_state.archive);
    if (archive != nullptr)
        mz_zip_reader_entry_close(archive);

    m_state.opened_for_chunks = false;
}

} // namespace df0::zip::minizip_ng::outlined
