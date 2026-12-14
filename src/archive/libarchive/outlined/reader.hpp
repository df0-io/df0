/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ARCHIVE_LIBARCHIVE_OUTLINED_READER_HPP
#define DF0_ARCHIVE_LIBARCHIVE_OUTLINED_READER_HPP

#include <cstddef>
#include <exception>
#include <istream>
#include <memory>
#include <streambuf>
#include <string>

#include "df0/archive/export.hpp"

namespace df0::archive::libarchive::outlined
{

/**
 * @brief Outlined boundary reader over libarchive.
 *
 * Narrow mechanical bridge between DF-0 pipelines and libarchive. It exposes
 * a minimal, type-safe API and hides all libarchive types and headers
 * (e.g. <archive.h>, <archive_entry.h>) from consumers.
 *
 * It performs no DF-0 business logic, error categorization, auditing,
 * allocator selection, or policy decisions.
 */
class DF0_ARCHIVES_EXPORT reader
{
public:
    /**
     * @brief A single entry (file or directory) inside an opened archive.
     *
     * Default-constructed entries are "empty" and compare falsy. Their
     * lifetime is tied to the reader that produced them; the reader must
     * outlive every entry it returns.
     */
    class DF0_ARCHIVES_EXPORT entry
    {
    public:
        entry() = default;

        /**
         * @brief Returns true if this object refers to a real archive entry.
         */
        explicit operator bool() const noexcept;

        /**
         * @brief Returns the pathname of the entry inside the archive.
         */
        std::string name() const;

        /**
         * @brief Returns true if the entry is a directory.
         */
        bool is_dir() const;

    private:
        friend class reader;

        class impl;
        std::shared_ptr<impl> m_impl;
    };

    /**
     * @brief Streambuf adapter reading an entry through the owner reader.
     *
     * The streambuf does not own the reader. The owner reader must outlive
     * the streambuf and any std::istream constructed from it.
     */
    class DF0_ARCHIVES_EXPORT stream_buf : public std::streambuf
    {
    public:
        explicit stream_buf(reader* owner);

    protected:
        int_type underflow() override;

    private:
        reader* m_owner;
        // Streaming chunk size for libarchive's read callback.
        static constexpr std::size_t stream_chunk_size = 16 * 1024;
        char m_buffer[stream_chunk_size];
    };

    /**
     * @brief Constructs the reader over an existing input stream.
     *
     * The input stream must outlive the reader.
     *
     * @throws df0 error (via make_error) if the underlying libarchive
     *         context cannot be created or opened.
     */
    explicit reader(std::istream& input);

    ~reader();

    reader(const reader&) = delete;
    reader& operator=(const reader&) = delete;

    /**
     * @brief Advances to the next archive entry.
     *
     * @return The next entry. If the end of archive is reached, an empty
     *         (falsy) entry is returned.
     */
    entry next();

    /**
     * @brief Reads up to @p size bytes of the current entry.
     *
     * @return Number of bytes read, or 0 at end of entry.
     */
    int read_data(char* destination, std::size_t size);

    /**
     * @brief Returns the last libarchive error message, if any.
     */
    std::string error_string() const;

    /**
     * @brief Creates a new std::istream that reads the current entry.
     *
     * The returned stream uses a stream_buf that references this reader.
     * This reader must outlive the returned stream.
     */
    std::unique_ptr<std::istream> open_entry_stream();

private:
    class impl;
    std::unique_ptr<impl> m_impl;
};

} // namespace df0::archive::libarchive::outlined

#endif // DF0_ARCHIVE_LIBARCHIVE_OUTLINED_READER_HPP
