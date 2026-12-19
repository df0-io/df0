/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_DEFLATE_NATIVE_INLINED_READER_HPP
#define DF0_DEFLATE_NATIVE_INLINED_READER_HPP

#include "../../concepts/decoder.hpp"
#include "../../../stream/read_result.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <utility>

namespace df0::deflate::native::inlined
{

/**
 * @brief Unseekable stream-source decompression reader.
 *
 * Wraps a `df0::deflate::concepts::decoder` backend (which exposes the
 * raw `pump` contract) behind the standard unseekable-stream-source
 * interface from `[API-STREAM-SOURCE-TAXONOMY]`:
 *
 *     df0::stream::read_result read_some(std::span<std::byte> dest);
 *
 * @tparam compressed_source_type A stream source exposing `read_some()` over
 *         the compressed bytes. May return either a view into its own
 *         storage or a view into @p dest.
 * @tparam decoder_type           A `deflate::concepts::decoder` backend.
 *
 * @note Compressed bytes are fed into the backend through a small
 *       internal buffer that retains any unconsumed input between
 *       calls. The buffer is a fixed inline array, so `read_some`
 *       performs no per-call heap allocation.
 * @note The supplied CompressedSource must return `df0::stream::read_result`.
 *       `status == done` means EOF; `status == need_input` means the source
 *       is temporarily unavailable; `status == error` is a terminal source
 *       failure.
 */
template<typename compressed_source_type, concepts::decoder decoder_type>
class reader
{
public:
    /**
     * @brief Constructs the reader over @p source and @p backend.
     *
     * @param source  The compressed-byte stream source.
     * @param backend The DEFLATE backend. Must outlive this reader.
     */
    reader(compressed_source_type source, decoder_type& backend)
        : m_source{std::move(source)}
        , m_backend{&backend}
    {}

    reader(const reader&) = delete;
    reader& operator=(const reader&) = delete;
    reader(reader&&) = delete;
    reader& operator=(reader&&) = delete;

    /**
     * @brief Reads up to @p dest.size() decompressed bytes into @p dest.
     *
     * @note @p dest must not be empty. If @p dest is empty, the call is a
     *       contract violation and the returned status is unspecified.
     *       Callers should always provide a non-empty destination when they
     *       expect data.
     *
     * @note `need_input` is returned only when the underlying compressed
     *       source returns `need_input` and no output has been produced yet.
     *       Terminating a caller loop on `need_input` is correct for
     *       synchronous sources; asynchronous callers must resume by
     *       calling `read_some` again after more input is available.
     *
     * @return A `read_result` carrying status, data, and error category.
     *         `read_result::status` distinguishes progress, EOF,
     *         need_input, and error.
     */
    df0::stream::read_result read_some(std::span<std::byte> dest)
    {
        if (m_done)
            return {.status = df0::stream::step_result::done};

        if (m_error)
            return {
                .status = df0::stream::step_result::error,
                .error = m_error_kind};

        if (dest.empty())
            return {.status = df0::stream::step_result::progress};

        std::size_t out_pos = 0;

        while (out_pos < dest.size())
        {
            // Drain whatever the decoder can already produce from the
            // currently pending input before asking the source for more
            // compressed bytes. This avoids blocking on the source while
            // the backend still has buffered output to emit.
            const bool finish_now =
                m_input_finished && m_pending_input.empty();

            auto res = m_backend->pump(
                m_pending_input,
                dest.subspan(out_pos),
                finish_now);

            m_pending_input = m_pending_input.subspan(res.input_consumed);
            out_pos += res.output_produced;

            if (res.error)
            {
                m_error = true;
                m_error_kind = df0::stream::stream_error::invalid_data;
                break;
            }

            if (res.done)
            {
                m_done = true;
                break;
            }

            if (out_pos > 0)
            {
                return {
                    .status = df0::stream::step_result::progress,
                    .data = dest.subspan(0, out_pos)};
            }

            const bool no_progress =
                res.input_consumed == 0 && res.output_produced == 0;

            if (no_progress)
            {
                if (finish_now ||
                    m_input_finished ||
                    m_pending_input.size() == m_in_buffer.size())
                {
                    m_error = true;
                    m_error_kind = df0::stream::stream_error::invalid_data;
                    break;
                }
            }

            // Refill the compressed-input buffer only after the decoder
            // has had a chance to drain any buffered output. We avoid
            // fetching more input while the decoder is still consuming
            // the pending buffer.
            const bool need_refill =
                !m_input_finished &&
                (m_pending_input.empty() || no_progress);

            if (!need_refill)
            {
                continue;
            }

            const std::size_t pending_len = m_pending_input.size();

            if (pending_len > 0 &&
                m_pending_input.data() != m_in_buffer.data())
            {
                std::memmove(
                    m_in_buffer.data(),
                    m_pending_input.data(),
                    pending_len);
            }

            m_pending_input = std::span<const std::byte>{
                m_in_buffer.data(),
                pending_len};

            auto src_res = m_source.read_some(
                std::span<std::byte>{
                    m_in_buffer.data() + pending_len,
                    m_in_buffer.size() - pending_len});

            if (src_res.status == df0::stream::step_result::done)
            {
                m_input_finished = true;

                if (!src_res.data.empty())
                {
                    const std::size_t added = src_res.data.size();

                    if (added > m_in_buffer.size() - pending_len)
                    {
                        m_error = true;
                        m_error_kind =
                            df0::stream::stream_error::invalid_data;
                        break;
                    }

                    if (src_res.data.data() != m_in_buffer.data() + pending_len)
                    {
                        std::memmove(
                            m_in_buffer.data() + pending_len,
                            src_res.data.data(),
                            added);
                    }

                    m_pending_input = std::span<const std::byte>{
                        m_in_buffer.data(),
                        pending_len + added};

                    // Process the final bytes in the next decoder pump.
                    continue;
                }
            }
            else if (src_res.status == df0::stream::step_result::error)
            {
                m_error = true;
                m_error_kind = src_res.error;
                break;
            }
            else if (src_res.status == df0::stream::step_result::need_input)
            {
                // No output has been produced yet. Let the caller
                // resume after more input becomes available.
                break;
            }
            else if (src_res.status == df0::stream::step_result::progress)
            {
                const std::size_t added = src_res.data.size();

                if (added == 0 ||
                    added > m_in_buffer.size() - pending_len)
                {
                    m_error = true;
                    m_error_kind = df0::stream::stream_error::invalid_data;
                    break;
                }

                if (src_res.data.data() != m_in_buffer.data() + pending_len)
                {
                    // The source may return a subspan of the destination
                    // it was given, so the two ranges can overlap.
                    std::memmove(
                        m_in_buffer.data() + pending_len,
                        src_res.data.data(),
                        added);
                }

                m_pending_input = std::span<const std::byte>{
                    m_in_buffer.data(),
                    pending_len + added};
            }
        }

        if (out_pos > 0)
            return {
                .status = df0::stream::step_result::progress,
                .data = dest.subspan(0, out_pos)};

        if (m_error)
            return {
                .status = df0::stream::step_result::error,
                .error = m_error_kind};

        if (m_done)
            return {.status = df0::stream::step_result::done};

        return {.status = df0::stream::step_result::need_input};
    }

private:
    compressed_source_type m_source;
    decoder_type* m_backend;
    std::array<std::byte, 512> m_in_buffer{};
    std::span<const std::byte> m_pending_input{};
    bool m_done{false};
    bool m_error{false};
    df0::stream::stream_error m_error_kind{df0::stream::stream_error::none};
    bool m_input_finished{false};
};

} // namespace df0::deflate::native::inlined

#endif // DF0_DEFLATE_NATIVE_INLINED_READER_HPP
