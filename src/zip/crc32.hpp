/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ZIP_CRC32_HPP
#define DF0_ZIP_CRC32_HPP

#include <array>
#include <cstddef>
#include <cstdint>

namespace df0::zip
{

namespace detail
{

consteval std::array<std::uint32_t, 256> make_crc32_table() noexcept
{
    std::array<std::uint32_t, 256> table{};
    for (std::uint32_t i = 0; i < 256; ++i)
    {
        std::uint32_t c = i;
        for (int k = 0; k < 8; ++k)
            c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
        table[i] = c;
    }
    return table;
}

inline constexpr auto crc32_table = make_crc32_table();

} // namespace detail

/**
 * @brief Initial CRC32 state for the standard IEEE 802.3 (ZIP) algorithm.
 */
inline constexpr std::uint32_t crc32_init = 0xFFFFFFFFu;

/**
 * @brief Updates a running CRC32 value with the given bytes.
 *
 * @param crc  Current CRC state, starting from @ref crc32_init.
 * @param data Bytes to accumulate.
 * @param size Number of bytes to accumulate.
 * @return     Updated CRC state. Finalize via @ref crc32_final.
 */
inline std::uint32_t crc32_update(
    std::uint32_t crc,
    const std::byte* data,
    std::size_t size) noexcept
{
    for (std::size_t i = 0; i < size; ++i)
    {
        const std::uint8_t byte = static_cast<std::uint8_t>(data[i]);
        crc = detail::crc32_table[(crc ^ byte) & 0xFFu] ^ (crc >> 8);
    }
    return crc;
}

/**
 * @brief Finalizes a running CRC32 state into the on-wire value stored in
 *        a ZIP central-directory entry.
 */
inline std::uint32_t crc32_final(std::uint32_t crc) noexcept
{
    return crc ^ 0xFFFFFFFFu;
}

} // namespace df0::zip

#endif // DF0_ZIP_CRC32_HPP
