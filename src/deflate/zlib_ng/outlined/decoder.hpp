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

#include "../../concepts/decoder.hpp"

#include <cstddef>
#include <memory>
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
 */
class DF0_CORE_EXPORT decoder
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

private:
    struct impl;
    std::unique_ptr<impl> m_impl;
};

} // namespace df0::deflate::zlib_ng::outlined

#endif // DF0_DEFLATE_ZLIB_NG_OUTLINED_DECODER_HPP
