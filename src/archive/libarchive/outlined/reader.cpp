/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "reader.hpp"
#include "df0/archive/export.hpp"

#include <archive.h>
#include <archive_entry.h>

#include <sys/stat.h>

#include <cerrno>
#include <cstddef>
#include <exception>
#include <istream>
#include <memory>
#include <streambuf>
#include <string>
#include <utility>

#include "../../../error_tags.h"
#include "../../../make_error.h"
#include "../../../throw_if.h"

namespace df0::archive::libarchive::outlined
{

namespace
{

struct stream_client_data
{
    std::istream* input;
    static constexpr std::size_t buffer_size = 16 * 1024;
    char buffer[buffer_size];
};

la_ssize_t archive_read_callback(struct archive* a, void* client_data, const void** buffer)
{
    auto* data = static_cast<stream_client_data*>(client_data);
    *buffer = data->buffer;

    if (data->input->read(data->buffer, data->buffer_size))
        return data->buffer_size;

    if (!data->input->eof())
    {
        archive_set_error(a, EIO, "Stream reading error");
        return -1;
    }

    return static_cast<la_ssize_t>(data->input->gcount());
}

int archive_close_callback(struct archive* /*archive*/, void* /*client_data*/)
{
    return ARCHIVE_OK;
}

class entry_stream : public std::istream
{
public:
    explicit entry_stream(std::streambuf* buffer)
        : std::istream(buffer)
    {}

    ~entry_stream() override
    {
        delete rdbuf();
    }
};

} // namespace

class reader::entry::impl
{
public:
    explicit impl(archive_entry* entry_handle)
        : m_entry{entry_handle}
    {}

    std::string name() const
    {
        const char* path = archive_entry_pathname(m_entry);
        return path ? std::string{path} : std::string{};
    }

    bool is_dir() const
    {
        return (archive_entry_mode(m_entry) & AE_IFDIR) != 0;
    }

private:
    archive_entry* m_entry;
};

class reader::impl
{
public:
    explicit impl(std::istream& input)
        : m_stream{&input}
    {
        m_archive = archive_read_new();
        throw_if(
            !m_archive,
            "archive_read_new() failed",
            errors::uninterpretable_data{});

        archive_read_support_filter_all(m_archive);
        archive_read_support_format_all(m_archive);

        int result = archive_read_open(
            m_archive,
            &m_stream,
            nullptr,
            archive_read_callback,
            archive_close_callback);

        if (result != ARCHIVE_OK)
        {
            std::string message = error_string();
            archive_read_free(m_archive);
            m_archive = nullptr;
            throw make_error(message, errors::uninterpretable_data{});
        }
    }

    ~impl()
    {
        if (m_archive)
            archive_read_free(m_archive);
    }

    entry next()
    {
        archive_entry* entry_handle = nullptr;
        int result = archive_read_next_header(m_archive, &entry_handle);

        if (result == ARCHIVE_EOF)
            return {};

        throw_if(
            result != ARCHIVE_OK,
            error_string(),
            errors::uninterpretable_data{});

        entry result_entry;
        result_entry.m_impl = std::make_shared<entry::impl>(entry_handle);
        return result_entry;
    }

    int read_data(char* destination, std::size_t size)
    {
        la_ssize_t bytes_read = archive_read_data(m_archive, destination, size);
        throw_if(
            bytes_read < 0,
            error_string(),
            errors::uninterpretable_data{});
        return static_cast<int>(bytes_read);
    }

    std::string error_string() const
    {
        if (!m_archive)
            return {};

        const char* message = archive_error_string(m_archive);
        return message ? std::string{message} : std::string{};
    }

private:
    struct archive* m_archive{nullptr};
    stream_client_data m_stream;
};

DF0_ARCHIVES_EXPORT reader::entry::operator bool() const noexcept
{
    return m_impl != nullptr;
}

DF0_ARCHIVES_EXPORT std::string reader::entry::name() const
{
    return m_impl ? m_impl->name() : std::string{};
}

DF0_ARCHIVES_EXPORT bool reader::entry::is_dir() const
{
    return m_impl ? m_impl->is_dir() : false;
}

DF0_ARCHIVES_EXPORT reader::stream_buf::stream_buf(reader* owner)
    : m_owner{owner}
{
    setg(m_buffer, m_buffer, m_buffer);
}

DF0_ARCHIVES_EXPORT reader::stream_buf::int_type reader::stream_buf::underflow()
{
    int bytes_read = m_owner->read_data(m_buffer, stream_chunk_size);

    if (bytes_read <= 0)
        return traits_type::eof();

    setg(m_buffer, m_buffer, m_buffer + bytes_read);
    return traits_type::to_int_type(*gptr());
}

DF0_ARCHIVES_EXPORT reader::reader(std::istream& input)
    : m_impl{std::make_unique<impl>(input)}
{}

DF0_ARCHIVES_EXPORT reader::~reader() = default;

DF0_ARCHIVES_EXPORT reader::entry reader::next()
{
    return m_impl->next();
}

DF0_ARCHIVES_EXPORT int reader::read_data(char* destination, std::size_t size)
{
    return m_impl->read_data(destination, size);
}

DF0_ARCHIVES_EXPORT std::string reader::error_string() const
{
    return m_impl->error_string();
}

DF0_ARCHIVES_EXPORT std::unique_ptr<std::istream> reader::open_entry_stream()
{
    auto stream = std::make_unique<entry_stream>(new stream_buf(this));
    return stream;
}

} // namespace df0::archive::libarchive::outlined
