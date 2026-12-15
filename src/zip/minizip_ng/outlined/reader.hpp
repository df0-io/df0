/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ZIP_MINIZIP_NG_OUTLINED_READER_HPP
#define DF0_ZIP_MINIZIP_NG_OUTLINED_READER_HPP

#include "df0/export.hpp"
#include "../../../pimpl.h"

#include <cstddef>
#include <iosfwd>
#include <span>
#include <string>
#include <utility>

namespace df0::zip::minizip_ng::outlined
{

/**
 * @brief Outlined boundary reader over minizip-ng.
 *
 * Narrow mechanical bridge between DF-0 pipelines and minizip-ng (over
 * zlib-ng). It exposes a minimal, type-safe API and hides all minizip-ng
 * and zlib-ng headers from consumers.
 *
 * @note Caller owns all buffers. The @p source span passed to the
 *       constructor must outlive the reader.
 */
class DF0_CORE_EXPORT reader : public with_pimpl<reader>
{
public:
    /**
     * @brief Constructs a reader over a caller-owned archive buffer.
     *
     * @param source Whole-archive bytes. Must outlive the reader.
     */
    explicit reader(std::span<const std::byte> source);

    /**
     * @brief Constructs a reader over a caller-owned seekable input stream.
     *
     * @param source Seekable input stream. Must outlive the reader.
     *
     * @note Transitional boundary. Prefer the span-based constructor when
     *       the archive is already resident in memory.
     */
    explicit reader(std::istream& source);

    ~reader();

    reader(const reader&) = delete;
    reader& operator=(const reader&) = delete;
    reader(reader&&) = delete;
    reader& operator=(reader&&) = delete;

    /**
     * @brief Opens the archive for entry lookup and reading.
     */
    void open();

    /**
     * @brief Returns true if the archive contains an entry with @p file_name.
     */
    bool exists(const std::string& file_name) const;

    /**
     * @brief Returns the uncompressed size of @p file_name.
     *
     * @param file_name Entry name.
     * @param file_size Receives the uncompressed size on success.
     * @return True on success, false on error.
     */
    bool get_file_size(const std::string& file_name, std::size_t& file_size);

    /**
     * @brief Reads up to @p dest.size() bytes of an entry into @p dest.
     *
     * No null terminator is written. Callers that need C-string semantics
     * must append one themselves; null termination is not a ZIP concept.
     *
     * @param file_name Entry name.
     * @param dest Destination buffer.
     * @param bytes_read Number of bytes actually read.
     * @return True on success (including end-of-entry), false on error.
     */
    bool read_chunk(
        const std::string& file_name,
        std::span<std::byte> dest,
        std::size_t& bytes_read);

    /**
     * @brief Push-based read of an entire entry using a fixed stack buffer.
     *
     * Uses a 1024-byte stack buffer (within [MEM-STACK-LIMITS]) and forwards
     * each chunk to @p slot as `slot(std::span<const std::byte>)`. The span
     * is only valid for the duration of the call.
     *
     * @param file_name Entry name.
     * @param slot Callable invoked for every chunk.
     * @return True on success, false on error.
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
                    std::span<const std::byte>{
                        stack_buffer,
                        bytes_read
                    });
            }

            if (bytes_read < sizeof(stack_buffer))
                return true;
        }
    }

    /**
     * @brief Closes the currently open chunked reading file, if any.
     */
    void close_reading_file();

};

} // namespace df0::zip::minizip_ng::outlined

#endif
