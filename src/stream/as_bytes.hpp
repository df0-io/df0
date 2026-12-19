/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_STREAM_AS_BYTES_HPP
#define DF0_STREAM_AS_BYTES_HPP

#include <cstddef>
#include <span>
#include <string_view>

namespace df0::stream
{

/**
 * @brief Returns a byte view over a binary pattern.
 *
 * Customization point used by `df0::stream::concepts::byte_pattern`
 * and by components that search for caller-supplied patterns. The
 * returned span is non-owning; @p bytes' underlying storage must
 * outlive the span.
 *
 * @param bytes The binary pattern.
 * @return A non-owning view over the same bytes.
 */
constexpr std::span<const std::byte> as_bytes(
    std::span<const std::byte> bytes) noexcept
{
    return bytes;
}

/**
 * @brief Returns a byte view over a text pattern.
 *
 * Customization point used by `df0::stream::concepts::byte_pattern`
 * and by components that search for caller-supplied patterns. The
 * returned span is non-owning; @p text's underlying storage must
 * outlive the span.
 *
 * @param text The text pattern.
 * @return A non-owning view over the same bytes.
 */
constexpr std::span<const std::byte> as_bytes(
    std::string_view text) noexcept
{
    return std::span<const std::byte>{
        reinterpret_cast<const std::byte*>(text.data()),
        text.size()};
}

} // namespace df0::stream

#endif // DF0_STREAM_AS_BYTES_HPP
