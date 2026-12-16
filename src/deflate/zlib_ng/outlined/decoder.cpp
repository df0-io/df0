/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "decoder.hpp"

#include <zlib-ng.h>

#include <cstdint>
#include <memory>

namespace df0::deflate::zlib_ng::outlined
{

struct decoder::impl
{
    zng_stream stream{};
    bool initialized{false};

    impl()
    {
        // windowBits = -15 selects raw DEFLATE (no zlib/gzip header).
        initialized = (zng_inflateInit2(&stream, -15) == Z_OK);
    }

    ~impl()
    {
        if (initialized)
        {
            zng_inflateEnd(&stream);
            initialized = false;
        }
    }
};

decoder::decoder()
    : m_impl{std::make_unique<impl>()}
{
}

decoder::~decoder() = default;

decode_result decoder::pump(
    std::span<const std::byte> input,
    std::span<std::byte> output,
    bool input_finished)
{
    decode_result result{};

    if (!m_impl || !m_impl->initialized)
    {
        result.error = true;
        return result;
    }

    zng_stream& s = m_impl->stream;
    s.next_in = reinterpret_cast<zng_Bytef*>(const_cast<std::byte*>(input.data()));
    s.avail_in = static_cast<unsigned int>(input.size());
    s.next_out = reinterpret_cast<zng_Bytef*>(output.data());
    s.avail_out = static_cast<unsigned int>(output.size());

    const int flush = input_finished ? Z_FINISH : Z_NO_FLUSH;
    const int ret = zng_inflate(&s, flush);

    result.input_consumed = input.size() - s.avail_in;
    result.output_produced = output.size() - s.avail_out;

    if (ret == Z_STREAM_END)
    {
        result.done = true;
    }
    else if (ret == Z_OK || ret == Z_BUF_ERROR)
    {
        // Z_BUF_ERROR just means "no progress possible" — the caller
        // should supply more input or free more output space.
        result.done = false;
        result.error = false;
    }
    else
    {
        result.error = true;
    }

    return result;
}

} // namespace df0::deflate::zlib_ng::outlined
