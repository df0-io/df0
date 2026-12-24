/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_STREAM_READ_RESULT_HPP
#define DF0_STREAM_READ_RESULT_HPP

#include "step_result.hpp"

#include <cstddef>
#include <span>

namespace df0::stream
{

/**
 * @brief Coarse-grained error category for a stream source read.
 *
 * Low-level byte sources report only the physical category here.
 * Higher-level domain components translate it into DF-0 typed errors
 * or audit events.
 */
enum class stream_error
{
    none,
    io_failure,
    invalid_data,
    unsupported
};

/**
 * @brief Result of a single stream-source read.
 *
 * Returned by `read_some(dest)` on seekable and unseekable stream
 * sources (see `[API-STREAM-SOURCE-TAXONOMY]`):
 *
 *   - `status == progress`   → `data` is valid.
 *   - `status == done`       → EOF (data empty).
 *   - `status == need_input` → no data now; caller may call again later.
 *   - `status == error`      → data empty, `error` carries category.
 *
 * @note The returned `data` span is valid only until the next call
 *       into the same source.
 * @note For `status == progress`, `data.size()` must be less than or equal
 *       to the destination span size passed to `read_some`.
 */
struct read_result
{
    step_result status{step_result::need_input};
    std::span<const std::byte> data{};
    stream_error error{stream_error::none};
};

} // namespace df0::stream

#endif // DF0_STREAM_READ_RESULT_HPP
