/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ZIP_NATIVE_INLINED_DETAIL_CENTRAL_DIRECTORY_HPP
#define DF0_ZIP_NATIVE_INLINED_DETAIL_CENTRAL_DIRECTORY_HPP

#include "../../../entry_info.hpp"
#include "../../../../error_tags.h"
#include "../../../../throw_if.h"

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>

namespace df0::zip::native::inlined::detail
{

inline std::uint16_t byteswap_u16(std::uint16_t v) noexcept
{
    return static_cast<std::uint16_t>((v << 8) | (v >> 8));
}

inline std::uint32_t byteswap_u32(std::uint32_t v) noexcept
{
    return ((v & 0x000000FFu) << 24) |
           ((v & 0x0000FF00u) << 8)  |
           ((v & 0x00FF0000u) >> 8)  |
           ((v & 0xFF000000u) >> 24);
}

inline std::uint16_t read_u16_le(const std::byte* p) noexcept
{
    std::uint16_t v = 0;
    std::memcpy(&v, p, sizeof(v));

    if constexpr (std::endian::native == std::endian::big)
        v = byteswap_u16(v);

    return v;
}

inline std::uint32_t read_u32_le(const std::byte* p) noexcept
{
    std::uint32_t v = 0;
    std::memcpy(&v, p, sizeof(v));

    if constexpr (std::endian::native == std::endian::big)
        v = byteswap_u32(v);

    return v;
}

inline constexpr std::uint32_t eocd_signature = 0x06054b50u;
inline constexpr std::uint32_t cdd_signature  = 0x02014b50u;
inline constexpr std::uint32_t lfh_signature  = 0x04034b50u;

inline bool parse_entry_record(
    const std::span<const std::byte>& cd,
    std::size_t& pos,
    entry_info& out)
{
    if (pos + 46 > cd.size())
        return false;

    if (read_u32_le(cd.data() + pos) != cdd_signature)
        return false;

    const std::uint16_t fname_len = read_u16_le(cd.data() + pos + 28);
    const std::uint16_t extra_len = read_u16_le(cd.data() + pos + 30);
    const std::uint16_t comment_len = read_u16_le(cd.data() + pos + 32);

    if (pos + 46 + fname_len + extra_len + comment_len > cd.size())
        return false;

    // Reject ZIP64 entry fields until the extra-field parser exists.
    const std::uint32_t compressed = read_u32_le(cd.data() + pos + 20);
    const std::uint32_t uncompressed = read_u32_le(cd.data() + pos + 24);
    const std::uint32_t local_offset = read_u32_le(cd.data() + pos + 42);

    DF0_THROW_IF(
        compressed == 0xFFFFFFFFu ||
        uncompressed == 0xFFFFFFFFu ||
        local_offset == 0xFFFFFFFFu,
        "ZIP archive: ZIP64 entry fields are not supported",
        errors::uninterpretable_data{});

    // Reject entries that live on another disk.
    DF0_THROW_IF(
        read_u16_le(cd.data() + pos + 34) != 0,
        "ZIP archive: split/multi-disk entry is not supported",
        errors::uninterpretable_data{});

    out = entry_info{};
    out.file_name = std::string_view{
        reinterpret_cast<const char*>(cd.data() + pos + 46), fname_len};
    out.compression_method = read_u16_le(cd.data() + pos + 10);
    out.crc32 = read_u32_le(cd.data() + pos + 16);
    out.compressed_size = compressed;
    out.uncompressed_size = uncompressed;
    out.local_header_offset = local_offset;

    const std::uint16_t flags = read_u16_le(cd.data() + pos + 8);
    out.is_encrypted = (flags & 0x0001u) != 0;
    out.has_data_descriptor = (flags & 0x0008u) != 0;

    pos += 46 + fname_len + extra_len + comment_len;
    return true;
}

} // namespace df0::zip::native::inlined::detail

#endif // DF0_ZIP_NATIVE_INLINED_DETAIL_CENTRAL_DIRECTORY_HPP
