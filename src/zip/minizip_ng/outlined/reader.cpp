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

#include <zlib-ng.h>

#include <array>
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

    enum class entry_method
    {
        none,
        store,
        deflate
    };

    source_kind kind = source_kind::span;
    std::span<const std::byte> source_span{};
    std::istream* source_stream{nullptr};
    istream_userdata stream_ud{nullptr};

    void* archive{nullptr};
    void* stream_handle{nullptr};
    bool opened_for_chunks{false};

    // Decompression state. All scratch buffers live inside this pimpl
    // object, so their sizes are fixed and independent of entry size.
    entry_method method = entry_method::none;
    std::array<std::byte, 1024> raw_buffer{};
    zng_stream inflate_stream{};
    bool inflate_initialized = false;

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
        if (inflate_initialized)
        {
            zng_inflateEnd(&inflate_stream);
            inflate_initialized = false;
        }

        if (archive != nullptr)
        {
            if (opened_for_chunks)
                mz_zip_entry_read_close(archive);

            mz_zip_close(archive);
            mz_zip_delete(&archive);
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

    void* archive = mz_zip_create();

    try
    {
        DF0_THROW_IF(archive == nullptr, "Could not create minizip-ng ZIP handle");
        DF0_THROW_IF(
            mz_zip_open(archive, stream, MZ_OPEN_MODE_READ) != MZ_OK,
            "Could not open ZIP archive");
    }
    catch (...)
    {
        if (archive != nullptr)
            mz_zip_delete(&archive);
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

    return mz_zip_locate_entry(archive, file_name.c_str(), ignore_case) == MZ_OK;
}

bool reader::get_file_size(const std::string& file_name, std::size_t& file_size)
{
    auto& st = impl();
    void* archive = st.archive;
    if (archive == nullptr)
        return false;

    if (mz_zip_locate_entry(archive, file_name.c_str(), ignore_case) != MZ_OK)
        return false;

    mz_zip_file* info = nullptr;
    if (mz_zip_entry_get_info(archive, &info) != MZ_OK || info == nullptr)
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
        if (mz_zip_locate_entry(archive, file_name.c_str(), ignore_case) != MZ_OK)
            return false;

        mz_zip_file* info = nullptr;
        if (mz_zip_entry_get_info(archive, &info) != MZ_OK || info == nullptr)
            return false;

        if (info->compression_method == MZ_COMPRESS_METHOD_STORE)
        {
            st.method = pimpl_impl<reader>::entry_method::store;
        }
        else if (info->compression_method == MZ_COMPRESS_METHOD_DEFLATE)
        {
            st.method = pimpl_impl<reader>::entry_method::deflate;
        }
        else
        {
            // Unsupported compression method. We only handle STORE and
            // DEFLATE natively via zlib-ng.
            return false;
        }

        // Open the entry in raw mode: minizip-ng exposes the compressed
        // bytes unmodified and does not invoke its bundled zlib for
        // decompression. We drive zlib-ng ourselves below.
        if (mz_zip_entry_read_open(archive, 1, nullptr) != MZ_OK)
            return false;

        st.opened_for_chunks = true;

        if (st.method == pimpl_impl<reader>::entry_method::deflate)
        {
            std::memset(&st.inflate_stream, 0, sizeof(st.inflate_stream));

            // ZIP raw DEFLATE has no zlib header; windowBits = -15.
            if (zng_inflateInit2(&st.inflate_stream, -15) != Z_OK)
            {
                st.inflate_initialized = false;
                mz_zip_entry_read_close(archive);
                st.opened_for_chunks = false;
                return false;
            }

            st.inflate_initialized = true;
        }
    }

    if (st.method == pimpl_impl<reader>::entry_method::store)
    {
        // No decompression; the raw entry bytes are already uncompressed.
        const int32_t raw_bytes = mz_zip_entry_read(
            archive,
            reinterpret_cast<char*>(dest.data()),
            static_cast<int32_t>(dest.size()));

        if (raw_bytes < 0)
        {
            mz_zip_entry_read_close(archive);
            st.opened_for_chunks = false;
            return false;
        }

        bytes_read = static_cast<std::size_t>(raw_bytes);

        if (raw_bytes < static_cast<int32_t>(dest.size()))
        {
            mz_zip_entry_read_close(archive);
            st.opened_for_chunks = false;
        }

        return true;
    }

    // DEFLATE path: stream raw compressed bytes through zlib-ng into dest.
    st.inflate_stream.next_out = reinterpret_cast<zng_Bytef*>(dest.data());
    st.inflate_stream.avail_out = static_cast<unsigned int>(dest.size());

    while (st.inflate_stream.avail_out > 0)
    {
        if (st.inflate_stream.avail_in == 0)
        {
            const int32_t raw_bytes = mz_zip_entry_read(
                archive,
                reinterpret_cast<char*>(st.raw_buffer.data()),
                static_cast<int32_t>(st.raw_buffer.size()));

            if (raw_bytes <= 0)
            {
                // raw_bytes < 0: minizip-ng error.
                // raw_bytes == 0: unexpected EOF while inflate still expects input.
                zng_inflateEnd(&st.inflate_stream);
                st.inflate_initialized = false;
                mz_zip_entry_read_close(archive);
                st.opened_for_chunks = false;
                return false;
            }

            st.inflate_stream.next_in =
                reinterpret_cast<zng_Bytef*>(st.raw_buffer.data());
            st.inflate_stream.avail_in = static_cast<unsigned int>(raw_bytes);
        }

        const int ret = zng_inflate(&st.inflate_stream, Z_NO_FLUSH);

        if (ret == Z_STREAM_END)
        {
            bytes_read = dest.size() - st.inflate_stream.avail_out;

            zng_inflateEnd(&st.inflate_stream);
            st.inflate_initialized = false;

            mz_zip_entry_read_close(archive);
            st.opened_for_chunks = false;
            return true;
        }

        if (ret != Z_OK)
        {
            zng_inflateEnd(&st.inflate_stream);
            st.inflate_initialized = false;
            mz_zip_entry_read_close(archive);
            st.opened_for_chunks = false;
            return false;
        }
    }

    bytes_read = dest.size() - st.inflate_stream.avail_out;
    return true;
}

void reader::close_reading_file()
{
    auto& st = impl();
    if (!st.opened_for_chunks)
        return;

    if (st.inflate_initialized)
    {
        zng_inflateEnd(&st.inflate_stream);
        st.inflate_initialized = false;
    }

    if (st.archive != nullptr)
        mz_zip_entry_read_close(st.archive);

    st.opened_for_chunks = false;
}

} // namespace df0::zip::minizip_ng::outlined
