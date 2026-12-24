/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_STREAM_NATIVE_INLINED_PATTERN_SEARCHER_HPP
#define DF0_STREAM_NATIVE_INLINED_PATTERN_SEARCHER_HPP

#include "../../step_result.hpp"
#include "../../read_result.hpp"
#include "../../as_bytes.hpp"
#include "../../concepts/byte_pattern.hpp"
#include "../../../error_tags.h"
#include "../../../throw_if.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>

namespace df0::stream::native::inlined
{

/**
 * @brief Compile-time view over a homogeneous list of search patterns.
 *
 * The concrete @p pattern_type statically selects the conversion path
 * used to obtain byte spans:
 *
 *  - `std::string_view` for text literals.
 *  - `std::span<const std::byte>` for binary patterns.
 *
 * @tparam pattern_type Pattern element type, satisfying
 *         `df0::stream::concepts::byte_pattern`.
 */
template<typename pattern_type>
struct pattern_view
{
    std::span<const pattern_type> values;
};

/**
 * @brief Streaming multi-pattern searcher over a byte source.
 *
 * Concrete implementation of `[API-STREAM-SEARCH_CARRY]`: a bounded
 * carry buffer of `max_pattern_size - 1` bytes tracks matches that
 * span chunk boundaries, so no whole-stream accumulation happens and
 * no heap allocation is performed.
 *
 * The searcher drives a caller-supplied stream source (either seekable
 * or unseekable; see `[API-STREAM-SOURCE-TAXONOMY]`) via `read_some()`
 * and reports matches through a caller-supplied receiver.
 *
 * @tparam source_type      A stream source exposing
 *                          `read_some(std::span<std::byte>)`.
 * @tparam max_pattern_size Maximum pattern length in bytes.
 *
 * @note Patterns must be non-empty and no longer than
 *       @p max_pattern_size. The constructor throws a DF-0 error on
 *       violation.
 * @note The source reference must outlive this searcher.
 * @note A single `next()` call may invoke the receiver multiple times
 *       when multiple matches are found within the newly read data.
 *       Overlapping occurrences of the same pattern are reported
 *       independently.
 * @note This searcher is not reentrant. The receiver must not call
 *       `next()` on the same searcher from inside a callback. A
 *       reentrant call returns `step_result::error`.
 */
template<
    typename source_type,
    concepts::byte_pattern pattern_type,
    std::size_t max_pattern_size = 128>
class pattern_searcher
{
    static_assert(max_pattern_size > 0,
                  "pattern_searcher: max_pattern_size must be positive");

public:
    using patterns_t = pattern_view<pattern_type>;

    struct match
    {
        std::size_t pattern_index;
        std::uint64_t offset;
    };

    /**
     * @brief Constructs the searcher over @p source with @p patterns.
     *
     * @param source   The byte source to scan. Must outlive this object.
     * @param patterns Caller-owned list of patterns to search for.
     *
     * @note The concrete @p pattern_type is part of the type, so
     *       selecting between text (`std::string_view`) and binary
     *       (`byte_pattern`) patterns is a compile-time decision, not a
     *       runtime discriminator.
     *
     * @throws df0 error via DF0_THROW_IF if any pattern is empty or
     *         longer than @p max_pattern_size.
     */
    pattern_searcher(source_type& source, patterns_t patterns)
        : m_source{&source}
        , m_patterns{patterns}
    {
        for (const auto& pat : m_patterns.values)
            validate_pattern(to_bytes(pat));
    }

    /**
     * @brief Advances the search, emitting matches through @p receiver.
     *
     * @return
     *   - `step_result::progress` if one or more matches were emitted;
     *   - `step_result::need_input` if the source returned `need_input`
     *     (caller may retry after more input becomes available);
     *   - `step_result::error` if the source returned `error`;
     *   - `step_result::done` at end of source.
     */
    template<typename receiver_type>
    df0::stream::step_result next(receiver_type&& receiver)
    {
        if (m_in_next)
            return df0::stream::step_result::error;

        m_in_next = true;

        struct reset_flag
        {
            bool& flag;
            ~reset_flag() { flag = false; }
        } reset{m_in_next};

        if (m_done)
            return df0::stream::step_result::done;

        if (m_has_error)
            return df0::stream::step_result::error;

        while (true)
        {
            // Single contiguous working buffer: carry (if any) is placed
            // at the front, then the fresh read fills the tail directly.
            std::byte window_buf[carry_capacity + chunk_buffer_size];

            if (m_carry_len > 0)
                std::memcpy(window_buf, m_carry.data(), m_carry_len);

            auto src_result = m_source->read_some(
                std::span<std::byte>{
                    window_buf + m_carry_len,
                    chunk_buffer_size});

            if (src_result.status == df0::stream::step_result::error)
            {
                m_has_error = true;
                return df0::stream::step_result::error;
            }

            if (src_result.status == df0::stream::step_result::need_input)
                return df0::stream::step_result::need_input;

            if (src_result.status == df0::stream::step_result::done)
            {
                m_done = true;
                return df0::stream::step_result::done;
            }

            const auto chunk_bytes = src_result.data;
            if (chunk_bytes.size() > chunk_buffer_size)
            {
                // A conforming source MUST return a view no larger than
                // the destination span it was given. A larger view would
                // overflow the fixed local window buffer.
                m_has_error = true;
                return df0::stream::step_result::error;
            }

            if (chunk_bytes.empty())
            {
                // Source claimed progress without producing bytes.
                // Treat as need_input to avoid an infinite loop.
                return df0::stream::step_result::need_input;
            }

            const std::size_t chunk_len = chunk_bytes.size();

            // If the source did not return a span into our destination
            // (e.g. it returned a view into its own storage), copy it in.
            // The source may also return an interior subspan of the
            // destination it was given, so the ranges can overlap.
            if (chunk_bytes.data() != window_buf + m_carry_len)
            {
                std::memmove(window_buf + m_carry_len,
                             chunk_bytes.data(),
                             chunk_len);
            }

            const std::size_t window_len = m_carry_len + chunk_len;
            bool any_match = false;

            for (std::size_t pos = 0; pos < window_len; ++pos)
            {
                const std::size_t count = pattern_count();

                for (std::size_t p = 0; p < count; ++p)
                {
                    const auto pat = pattern_at(p);

                    if (pat.size() > window_len - pos)
                        continue;

                    if (std::memcmp(window_buf + pos,
                                    pat.data(),
                                    pat.size()) != 0)
                        continue;

                    // A match entirely within the previous iteration's
                    // carry was already emitted; only report matches that
                    // extend past the carry boundary into the fresh data.
                    if (pos + pat.size() <= m_carry_len)
                        continue;

                    receiver(match{p, m_stream_pos + pos});
                    any_match = true;
                }
            }

            const std::size_t new_carry_len =
                window_len > carry_capacity ? carry_capacity : window_len;

            if (new_carry_len > 0)
                std::memcpy(m_carry.data(),
                            window_buf + window_len - new_carry_len,
                            new_carry_len);

            m_carry_len = new_carry_len;
            m_stream_pos += window_len - new_carry_len;

            if (any_match)
                return df0::stream::step_result::progress;
        }
    }

private:
    static constexpr std::size_t chunk_buffer_size = 512;
    static constexpr std::size_t carry_capacity = max_pattern_size - 1;
    static_assert(
        chunk_buffer_size + carry_capacity <= 1024,
        "pattern_searcher: fixed local working buffer exceeds [MEM-STACK-LIMITS]");
    static constexpr std::size_t carry_storage_size =
        carry_capacity > 0 ? carry_capacity : 1;

    static constexpr std::span<const std::byte> to_bytes(
        std::string_view sv) noexcept
    {
        return ::df0::stream::as_bytes(sv);
    }

    static constexpr std::span<const std::byte> to_bytes(
        std::span<const std::byte> bytes) noexcept
    {
        return bytes;
    }

    void validate_pattern(std::span<const std::byte> pat) const
    {
        DF0_THROW_IF(
            pat.empty(),
            "pattern_searcher: pattern must be non-empty",
            errors::program_logic{});

        DF0_THROW_IF(
            pat.size() > max_pattern_size,
            "pattern_searcher: pattern larger than max_pattern_size",
            errors::program_logic{});
    }

    std::size_t pattern_count() const noexcept
    {
        return m_patterns.values.size();
    }

    std::span<const std::byte> pattern_at(std::size_t index) const noexcept
    {
        return to_bytes(m_patterns.values[index]);
    }

    source_type* m_source;
    patterns_t m_patterns;
    std::array<std::byte, carry_storage_size> m_carry{};
    std::size_t m_carry_len{0};
    std::uint64_t m_stream_pos{0};
    bool m_done{false};
    bool m_has_error{false};
    bool m_in_next{false};
};

/**
 * @brief CTAD deduction guide.
 *
 * Deduces @p source_type and @p pattern_type from the constructor
 * arguments; @p max_pattern_size uses its default.
 */
template<
    typename source_type,
    concepts::byte_pattern pattern_type,
    std::size_t max_pattern_size = 128>
pattern_searcher(source_type&, pattern_view<pattern_type>)
    -> pattern_searcher<source_type, pattern_type, max_pattern_size>;

} // namespace df0::stream::native::inlined

#endif // DF0_STREAM_NATIVE_INLINED_PATTERN_SEARCHER_HPP
