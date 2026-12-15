/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ZIP_CONCEPTS_SEEKABLE_SOURCE_HPP
#define DF0_ZIP_CONCEPTS_SEEKABLE_SOURCE_HPP

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

namespace df0::zip::concepts
{

/**
 * @brief Non-owning random-access byte source.
 *
 * A source supports absolute-position reads into a caller-provided span.
 * It is the future replacement for std::istream in ZIP / archive APIs.
 *
 * Implementations are expected to be stateless-ish adapters around an
 * existing host-owned buffer or seekable stream. They must not own the
 * underlying resource and must not require synchronization.
 */
template<typename T>
concept seekable_source =
    requires(T& source, std::uint64_t offset, std::span<std::byte> dest)
    {
        { source.size() } -> std::convertible_to<std::uint64_t>;
        { source.read(offset, dest) } -> std::same_as<std::size_t>;
    };

} // namespace df0::zip::concepts

#endif
