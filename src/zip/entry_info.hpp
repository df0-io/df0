/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ZIP_ENTRY_INFO_HPP
#define DF0_ZIP_ENTRY_INFO_HPP

#include <cstdint>
#include <string_view>

namespace df0::zip
{

/**
 * @brief Metadata for a single ZIP central-directory entry.
 *
 * @note @ref file_name is a non-owning view into the archive's central
 *       directory buffer and is valid only until the next call into the
 *       `directory_cursor` or its underlying source.
 */
struct entry_info
{
    std::uint32_t index{0};
    std::string_view file_name{};

    std::uint16_t compression_method{0};
    std::uint32_t crc32{0};

    std::uint64_t compressed_size{0};
    std::uint64_t uncompressed_size{0};
    std::uint64_t local_header_offset{0};

    bool has_data_descriptor{false};
    bool is_encrypted{false};
};

/**
 * @brief Returns true if @p info describes an uncompressed (STORE) entry.
 */
inline bool is_stored(const entry_info& info) noexcept
{
    return info.compression_method == 0;
}

/**
 * @brief Returns true if @p info describes a DEFLATE-compressed entry.
 */
inline bool is_deflated(const entry_info& info) noexcept
{
    return info.compression_method == 8;
}

} // namespace df0::zip

#endif // DF0_ZIP_ENTRY_INFO_HPP
