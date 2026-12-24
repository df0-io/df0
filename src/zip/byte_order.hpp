/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ZIP_BYTE_ORDER_HPP
#define DF0_ZIP_BYTE_ORDER_HPP

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace df0::zip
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

} // namespace df0::zip

#endif // DF0_ZIP_BYTE_ORDER_HPP
