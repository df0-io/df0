/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ZIP_READER_HPP
#define DF0_ZIP_READER_HPP

#include <cstddef>
#include <istream>
#include <memory>
#include <span>
#include <string>
#include <utility>

#include "df0/export.hpp"

namespace df0::zip
{

/**
 * @brief Transitional compatibility shim implementing the legacy
 *        `df0::zip::reader` API on top of the new stateless
 *        `df0::zip::archive` primitives.
 *
 * @note Do not add new usage. Migrate to `df0::zip::archive` directly and
 *       then remove this class. The old minizip-ng backend files
 *       (`src/zip/minizip_ng/outlined/reader.{hpp,cpp}`) should be
 *       deleted from the repository as a follow-up.
 */
class DF0_CORE_EXPORT reader
{
public:
    /**
     * @brief Constructs a reader over a caller-owned archive buffer.
     *
     * @param source Whole-archive bytes. Must outlive the reader.
     */
    explicit reader(std::span<const std::byte> source);

    /**
     * @brief Constructs a reader over a seekable input stream.
     *
     * @note Transitional. The stream is materialized into memory once;
     *       prefer the span-based constructor when possible.
     */
    explicit reader(std::istream& source);

    ~reader();

    reader(const reader&) = delete;
    reader& operator=(const reader&) = delete;
    reader(reader&&) = delete;
    reader& operator=(reader&&) = delete;

    /**
     * @brief Parses the archive's central directory.
     */
    void open();

    /**
     * @brief Returns true if the archive contains an entry with @p file_name.
     */
    bool exists(const std::string& file_name) const;

    /**
     * @brief Returns the uncompressed size of @p file_name.
     */
    bool get_file_size(const std::string& file_name, std::size_t& file_size);

    /**
     * @brief Reads up to @p dest.size() bytes of an entry into @p dest.
     *
     * @note Opens the entry on the first call for a given @p file_name and
     *       maintains decoder state across successive calls until the entry
     *       is exhausted or @ref close_reading_file is invoked.
     */
    bool read_chunk(
        const std::string& file_name,
        std::span<std::byte> dest,
        std::size_t& bytes_read);

    /**
     * @brief Push-based read of an entire entry using a fixed stack buffer.
     *
     * @note Uses a 1024-byte stack buffer (within [MEM-STACK-LIMITS]).
     */
    template<typename Slot>
    bool read_into(const std::string& file_name, Slot&& slot)
    {
        std::byte stack_buffer[1024];
        std::size_t bytes_read = 0;

        for (;;)
        {
            if (!read_chunk(
                    file_name,
                    std::span<std::byte>{stack_buffer, sizeof(stack_buffer)},
                    bytes_read))
            {
                return false;
            }

            if (bytes_read > 0)
            {
                std::forward<Slot>(slot)(
                    std::span<const std::byte>{stack_buffer, bytes_read});
            }

            if (bytes_read < sizeof(stack_buffer))
                return true;
        }
    }

    /**
     * @brief Closes the currently open chunked reading file, if any.
     */
    void close_reading_file();

private:
    struct impl;
    std::unique_ptr<impl> m_impl;
};

} // namespace df0::zip

namespace df0
{

// Compatibility alias for the pre-refactor name (zip_reader). Prefer
// df0::zip::reader. Remove this alias once all callers are migrated.
using zip_reader = zip::reader;

} // namespace df0

#endif // DF0_ZIP_READER_HPP
