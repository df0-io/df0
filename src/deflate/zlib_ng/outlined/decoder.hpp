/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_DEFLATE_ZLIB_NG_OUTLINED_DECODER_HPP
#define DF0_DEFLATE_ZLIB_NG_OUTLINED_DECODER_HPP

#include "df0/export.hpp"

#include "../../decode_result.hpp"
#include "../../../pimpl.h"

#include <cstddef>
#include <span>

namespace df0::deflate::zlib_ng::outlined
{

/**
 * @brief Outlined raw-DEFLATE decoder over zlib-ng.
 *
 * Narrow mechanical bridge between DF-0 pipelines and zlib-ng. It performs
 * no policy decisions and holds no fixed-size buffers of its own — all
 * byte movement is driven by caller-provided input/output spans.
 *
 * @note The decoder is stateful across `pump` invocations to enable
 *       true streaming. It owns only zlib-ng's internal state; callers
 *       supply every byte buffer.
 *
 * @note Transitional memory-policy deviation:
 *       This decoder currently allocates its pimpl and zlib-ng internal
 *       state through the default allocator. It does not yet accept a
 *       `df0::workspace` or an allocator derived from one, because the
 *       workspace/arena infrastructure is not yet implemented. This is a
 *       known exception under [MEM-EXPLICIT-PROPAGATION], quarantined
 *       inside this outlined backend and scheduled for elimination once
 *       workspace support lands.
 */
class DF0_CORE_EXPORT decoder : public df0::with_pimpl<decoder>
{
public:
    decoder();
    ~decoder();

    decoder(const decoder&) = delete;
    decoder& operator=(const decoder&) = delete;
    decoder(decoder&&) = delete;
    decoder& operator=(decoder&&) = delete;

    /**
     * @brief Pumps raw DEFLATE data from @p input into @p output.
     *
     * @param input          Bytes to feed into the decoder.
     * @param output         Buffer to receive decoded bytes.
     * @param input_finished True if no further input bytes will follow
     *                       this call.
     * @return Per-call consumption and stream status.
     */
    decode_result pump(
        std::span<const std::byte> input,
        std::span<std::byte> output,
        bool input_finished);

    /**
     * @brief Resets the DEFLATE decoder to its initial state.
     *
     * Reuses the existing zlib-ng internal state instead of freeing and
     * reallocating it.
     *
     * @return True on success, false if the decoder was not initialized
     *         or zlib-ng failed to reset.
     */
    bool reset();
};

} // namespace df0::deflate::zlib_ng::outlined

#endif // DF0_DEFLATE_ZLIB_NG_OUTLINED_DECODER_HPP
