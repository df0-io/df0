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
#include <ios>
#include <istream>
#include <limits>
#include <memory>
#include <string>

#include "../../../pimpl.h"
#include "../../../throw_if.h"

namespace df0::zip::minizip_ng::outlined
{

namespace
{

// minizip-ng interprets this argument as "ignore case" when non-zero.
// It replaces the legacy minizip CASESENSITIVITY flag.
constexpr uint8_t ignore_case = 1;

// Per-stream userdata threaded through minizip-ng's base pointer.
struct istream_userdata
{
    std::istream* stream;
};

int32_t istream_open(void* /*stream*/, const char* /*path*/, int32_t /*mode*/)
{
    return MZ_OK;
}

int32_t istream_is_open(void* stream)
{
    auto* ud = static_cast<istream_userdata*>(stream);
    return (ud && ud->stream) ? MZ_OK : MZ_ERROR;
}

int32_t istream_read(void* stream, void* buf, int32_t size)
{
    auto* ud = static_cast<istream_userdata*>(stream);
    ud->stream->read(static_cast<char*>(buf), size);
    return static_cast<int32_t>(ud->stream->gcount());
}

int32_t istream_write(void* /*stream*/, const void* /*buf*/, int32_t /*size*/)
{
    return MZ_ERROR;
}

int64_t istream_tell(void* stream)
{
    auto* ud = static_cast<istream_userdata*>(stream);
    const auto pos = ud->stream->tellg();
    if (pos < 0)
        return MZ_ERROR;
    return static_cast<int64_t>(pos);
}

int64_t istream_seek(void* stream, int64_t offset, int32_t origin)
{
    auto* ud = static_cast<istream_userdata*>(stream);

    std::ios_base::seekdir dir{};
    switch (origin)
    {
    case MZ_SEEK_SET:
        dir = std::ios::beg;
        break;
    case MZ_SEEK_CUR:
        dir = std::ios::cur;
        break;
    case MZ_SEEK_END:
        dir = std::ios::end;
        break;
    default:
        return MZ_ERROR;
    }

    ud->stream->clear();
    ud->stream->seekg(static_cast<std::streamoff>(offset), dir);
    if (!*ud->stream)
        return MZ_ERROR;

    const auto pos = ud->stream->tellg();
    if (pos < 0)
        return MZ_ERROR;
    return static_cast<int64_t>(pos);
}

int32_t istream_close(void* /*stream*/)
{
    return MZ_OK;
}

int32_t istream_error(void* stream)
{
    auto* ud = static_cast<istream_userdata*>(stream);
    return (*ud->stream) ? MZ_OK : MZ_ERROR;
}

// NOTE: The field order must match the installed minizip-ng mz_stream_vtbl
// (open, is_open, read, write, tell, seek, close, error, set_prop_int64,
// get_prop_int64). If your minizip-ng version uses a different layout,
// adapt this initializer. Keep this table private to this translation unit.
mz_stream_vtbl istream_stream_vtbl = {
    istream_open,
    istream_is_open,
    istream_read,
    istream_write,
    istream_tell,
    istream_seek,
    istream_close,
    istream_error,
    nullptr,
    nullptr
};

} // anonymous namespace

template<>
struct pimpl_impl<reader> : pimpl_impl_base
{
    enum class source_kind
    {
        span,
        stream
    };

    source_kind kind = source_kind::span;
    std::span<const std::byte> source_span{};
    std::istream* source_stream{nullptr};
    istream_userdata stream_ud{nullptr};

    void* archive{nullptr};
    void* stream_handle{nullptr};
    bool opened_for_chunks{false};

    explicit pimpl_impl(std::span<const std::byte> source)
        : kind{source_kind::span},
          source_span{source}
    {
    }

    explicit pimpl_impl(std::istream& source)
        : kind{source_kind::stream},
          source_stream{&source},
          stream_ud{&source}
    {
    }

    ~pimpl_impl() override
    {
        if (archive != nullptr)
        {
            if (opened_for_chunks)
                mz_zip_reader_entry_close(archive);

            mz_zip_reader_close(archive);
            mz_zip_reader_delete(&archive);
            archive = nullptr;
        }

        if (stream_handle != nullptr)
        {
            if (kind == source_kind::span)
                mz_stream_mem_delete(&stream_handle);
            else
                mz_stream_delete(&stream_handle);

            stream_handle = nullptr;
        }
    }
};

reader::reader(std::span<const std::byte> source)
    : with_pimpl<reader>(source)
{
}

reader::reader(std::istream& source)
    : with_pimpl<reader>(source)
{
}

reader::~reader() = default;

void reader::open()
{
    auto& st = impl();
    void* stream = nullptr;

    if (st.kind == pimpl_impl<reader>::source_kind::span)
    {
        stream = mz_stream_mem_create();
        DF0_THROW_IF(stream == nullptr, "Could not create minizip-ng memory stream");
        DF0_THROW_IF(
            st.source_span.size() > static_cast<std::size_t>(std::numeric_limits<int32_t>::max()),
            "ZIP source exceeds the minizip-ng memory stream limit");

        // The memory stream neither owns nor copies the buffer. The span is
        // owned by the caller and must outlive this reader.
        DF0_THROW_IF(
            mz_stream_mem_set_buffer(
                stream,
                const_cast<void*>(static_cast<const void*>(st.source_span.data())),
                static_cast<int32_t>(st.source_span.size())) != MZ_OK,
            "Could not set the minizip-ng memory stream buffer");
    }
    else
    {
        DF0_THROW_IF(
            mz_stream_create(&stream, &istream_stream_vtbl) != MZ_OK,
            "Could not create minizip-ng istream adapter");
        DF0_THROW_IF(
            mz_stream_set_base(stream, &st.stream_ud) != MZ_OK,
            "Could not configure minizip-ng istream adapter");
    }

    void* archive = mz_zip_reader_create();

    try
    {
        DF0_THROW_IF(archive == nullptr, "Could not create minizip-ng ZIP reader");
        DF0_THROW_IF(
            mz_zip_reader_open(archive, stream) != MZ_OK,
            "Could not open ZIP archive");
    }
    catch (...)
    {
        if (archive != nullptr)
            mz_zip_reader_delete(&archive);
        if (stream != nullptr)
        {
            if (st.kind == pimpl_impl<reader>::source_kind::span)
                mz_stream_mem_delete(&stream);
            else
                mz_stream_delete(&stream);
        }
        throw;
    }

    st.archive = archive;
    st.stream_handle = stream;
}

bool reader::exists(const std::string& file_name) const
{
    const auto& st = impl();
    void* archive = st.archive;
    if (archive == nullptr)
        return false;

    return mz_zip_reader_locate_entry(archive, file_name.c_str(), ignore_case) == MZ_OK;
}

bool reader::get_file_size(const std::string& file_name, std::size_t& file_size)
{
    auto& st = impl();
    void* archive = st.archive;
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

    auto& st = impl();
    void* archive = st.archive;
    if (archive == nullptr)
        return false;

    if (!st.opened_for_chunks)
    {
        if (mz_zip_reader_locate_entry(archive, file_name.c_str(), ignore_case) != MZ_OK)
            return false;

        if (mz_zip_reader_entry_open(archive) != MZ_OK)
            return false;

        st.opened_for_chunks = true;
    }

    const int32_t bytes =
        mz_zip_reader_entry_read(
            archive,
            reinterpret_cast<char*>(dest.data()),
            static_cast<int32_t>(dest.size()));

    if (bytes < 0)
    {
        mz_zip_reader_entry_close(archive);
        st.opened_for_chunks = false;
        return false;
    }

    bytes_read = static_cast<std::size_t>(bytes);

    if (bytes_read < dest.size())
    {
        mz_zip_reader_entry_close(archive);
        st.opened_for_chunks = false;
    }

    return true;
}

void reader::close_reading_file()
{
    auto& st = impl();
    if (!st.opened_for_chunks)
        return;

    if (st.archive != nullptr)
        mz_zip_reader_entry_close(st.archive);

    st.opened_for_chunks = false;
}

} // namespace df0::zip::minizip_ng::outlined
