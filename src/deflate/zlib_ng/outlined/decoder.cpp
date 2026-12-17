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

#include <algorithm>
#include <cstdint>
#include <limits>

namespace df0
{

template<>
struct pimpl_impl<deflate::zlib_ng::outlined::decoder> : pimpl_impl_base
{
    zng_stream stream{};
    bool initialized{false};

    pimpl_impl()
    {
        // windowBits = -15 selects raw DEFLATE (no zlib/gzip header).
        initialized = (zng_inflateInit2(&stream, -15) == Z_OK);
    }

    ~pimpl_impl() override
    {
        if (initialized)
        {
            zng_inflateEnd(&stream);
            initialized = false;
        }
    }
};

} // namespace df0

namespace df0::deflate::zlib_ng::outlined
{

decoder::decoder()
    : with_pimpl<decoder>()
{
}

decoder::~decoder() = default;

decode_result decoder::pump(
    std::span<const std::byte> input,
    std::span<std::byte> output,
    bool input_finished)
{
    decode_result result{};

    if (!impl().initialized)
    {
        result.error = true;
        return result;
    }

    zng_stream& s = impl().stream;

    const std::size_t max_u32 = static_cast<std::size_t>(
        (std::numeric_limits<std::uint32_t>::max)());
    const std::size_t submitted_in = std::min<std::size_t>(input.size(), max_u32);
    const std::size_t submitted_out = std::min<std::size_t>(output.size(), max_u32);

    s.next_in = reinterpret_cast<std::uint8_t*>(
        const_cast<std::byte*>(input.data()));
    s.avail_in = static_cast<std::uint32_t>(submitted_in);

    s.next_out = reinterpret_cast<std::uint8_t*>(output.data());
    s.avail_out = static_cast<std::uint32_t>(submitted_out);

    const int flush = input_finished ? Z_FINISH : Z_NO_FLUSH;
    const int ret = zng_inflate(&s, flush);

    result.input_consumed = submitted_in - s.avail_in;
    result.output_produced = submitted_out - s.avail_out;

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

bool decoder::reset()
{
    auto& st = impl();
    if (!st.initialized)
        return false;

    return zng_inflateReset(&st.stream) == Z_OK;
}

} // namespace df0::deflate::zlib_ng::outlined
