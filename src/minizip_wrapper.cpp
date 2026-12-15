/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "minizip_wrapper.h"

#include "throw_if.h"

#include <mz.h>
#include <mz_strm.h>
#include <mz_strm_mem.h>
#include <mz_zip.h>
#include <mz_zip_rw.h>

#include <cstdint>
#include <cstring>
#include <limits>
#include <string>

namespace df0::detail::minizip
{

namespace
{

// minizip-ng interprets this argument as "ignore case" when non-zero.
// It replaces the legacy minizip CASESENSITIVITY flag.
constexpr uint8_t ignore_case = 1;

} // anonymous namespace

DF0_CORE_EXPORT void open(state& st, std::span<const std::byte> source)
{
    st.source = source;

    void* archive = mz_zip_reader_create();
    void* stream = mz_stream_mem_create();

    try
    {
        DF0_THROW_IF(archive == nullptr, "Could not create minizip-ng ZIP reader");
        DF0_THROW_IF(stream == nullptr, "Could not create minizip-ng memory stream");
        DF0_THROW_IF(
            source.size() > static_cast<std::size_t>(std::numeric_limits<int32_t>::max()),
            "ZIP source exceeds the minizip-ng memory stream limit");

        // The memory stream neither owns nor copies the buffer. The span is
        // owned by the data_source and must outlive this state.
        DF0_THROW_IF(
            mz_stream_mem_set_buffer(
                stream,
                const_cast<void*>(static_cast<const void*>(source.data())),
                static_cast<int32_t>(source.size())) != MZ_OK,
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

    st.archive = reinterpret_cast<std::uintptr_t>(archive);
    st.buffer = reinterpret_cast<std::uintptr_t>(stream);
}

DF0_CORE_EXPORT void close(state& st) noexcept
{
    if (st.archive != 0)
    {
        void* archive = reinterpret_cast<void*>(st.archive);
        if (st.opened_for_chunks)
        {
            mz_zip_reader_entry_close(archive);
            st.opened_for_chunks = false;
        }
        mz_zip_reader_close(archive);
        mz_zip_reader_delete(&archive);
        st.archive = 0;
    }

    if (st.buffer != 0)
    {
        void* stream = reinterpret_cast<void*>(st.buffer);
        mz_stream_mem_delete(&stream);
        st.buffer = 0;
    }
}

DF0_CORE_EXPORT bool exists(state& st, const std::string& file_name)
{
    void* archive = reinterpret_cast<void*>(st.archive);
    if (archive == nullptr)
        return false;

    return mz_zip_reader_locate_entry(archive, file_name.c_str(), ignore_case) == MZ_OK;
}

DF0_CORE_EXPORT bool get_file_size(state& st, const std::string& file_name, unsigned long& file_size)
{
    void* archive = reinterpret_cast<void*>(st.archive);
    if (archive == nullptr)
        return false;

    if (mz_zip_reader_locate_entry(archive, file_name.c_str(), ignore_case) != MZ_OK)
        return false;

    mz_zip_file* info = nullptr;
    if (mz_zip_reader_entry_get_info(archive, &info) != MZ_OK || info == nullptr)
        return false;

    file_size = static_cast<unsigned long>(info->uncompressed_size);
    return true;
}

DF0_CORE_EXPORT bool read_chunk(
    state& st,
    const std::string& file_name,
    char* contents,
    int num_of_chars,
    int& readed,
    bool add_null_terminator)
{
    if (num_of_chars == 0)
    {
        readed = 0;
        return true;
    }

    void* archive = reinterpret_cast<void*>(st.archive);
    if (archive == nullptr)
    {
        readed = 0;
        return false;
    }

    if (!st.opened_for_chunks)
    {
        if (mz_zip_reader_locate_entry(archive, file_name.c_str(), ignore_case) != MZ_OK)
        {
            readed = 0;
            return false;
        }

        if (mz_zip_reader_entry_open(archive) != MZ_OK)
        {
            readed = 0;
            return false;
        }

        st.opened_for_chunks = true;
    }

    const int32_t bytes_read =
        mz_zip_reader_entry_read(archive, contents, num_of_chars);

    if (bytes_read < 0)
    {
        mz_zip_reader_entry_close(archive);
        st.opened_for_chunks = false;
        readed = 0;
        return false;
    }

    readed = static_cast<int>(bytes_read);

    if (readed < num_of_chars)
    {
        if (add_null_terminator)
            contents[readed] = '\0';

        mz_zip_reader_entry_close(archive);
        st.opened_for_chunks = false;
        return true;
    }

    if (add_null_terminator)
    {
        // Preserves historical behavior. Callers requesting the null
        // terminator must provide num_of_chars + 1 bytes.
        contents[readed] = '\0';
    }

    return true;
}

DF0_CORE_EXPORT void close_reading_file_for_chunks(state& st)
{
    if (!st.opened_for_chunks)
        return;

    void* archive = reinterpret_cast<void*>(st.archive);
    if (archive != nullptr)
        mz_zip_reader_entry_close(archive);

    st.opened_for_chunks = false;
}

DF0_CORE_EXPORT bool load_directory(state& st)
{
    void* archive = reinterpret_cast<void*>(st.archive);
    if (archive == nullptr)
        return false;

    // With minizip-ng every named lookup walks the Central Directory on its
    // own, so no preloaded directory is required. This traversal remains as
    // an archive validation step for compatibility with existing callers.
    if (mz_zip_reader_goto_first_entry(archive) != MZ_OK)
        return false;

    do
    {
        mz_zip_file* info = nullptr;
        if (mz_zip_reader_entry_get_info(archive, &info) != MZ_OK)
            return false;
    }
    while (mz_zip_reader_goto_next_entry(archive) == MZ_OK);

    return true;
}

} // namespace df0::detail::minizip
