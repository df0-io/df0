/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "stream/pattern_searcher.hpp"

#include "stream/as_bytes.hpp"
#include "stream/concepts/contiguous_source.hpp"
#include "stream/concepts/unseekable_stream_source.hpp"
#include "stream/read_result.hpp"
#include "stream/step_result.hpp"
#include "zip/span_source.hpp"

#include "gtest/gtest.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <span>
#include <string>
#include <string_view>

using namespace df0;

namespace
{

class chunked_source
{
public:
    explicit chunked_source(
        std::span<const std::byte> data,
        std::size_t max_read = 512)
        : m_data{data}
        , m_max_read{max_read}
    {}

    df0::stream::read_result read_some(std::span<std::byte> dest)
    {
        if (m_pos == m_data.size())
            return {.status = df0::stream::step_result::done};

        const std::size_t n = std::min<std::size_t>({
            dest.size(),
            m_max_read,
            static_cast<std::size_t>(m_data.size() - m_pos)
        });

        std::memcpy(dest.data(), m_data.data() + m_pos, n);
        m_pos += n;

        return {
            .status = df0::stream::step_result::progress,
            .data = std::span<const std::byte>{dest.data(), n}
        };
    }

private:
    std::span<const std::byte> m_data;
    std::size_t m_max_read;
    std::size_t m_pos{0};
};

static_assert(
    df0::stream::concepts::unseekable_stream_source<chunked_source>);

std::span<const std::byte> bytes_of(std::string_view text)
{
    return df0::stream::as_bytes(text);
}

} // namespace

TEST(StreamPatternSearcher, FindsPatternSplitAcrossChunks)
{
    const std::string_view text = "abcdef";
    chunked_source source{bytes_of(text), 3};

    std::array<std::string_view, 1> patterns = {"def"};

    stream::native::inlined::pattern_searcher searcher{
        source,
        stream::pattern_view{std::span<const std::string_view>{patterns}}
    };

    std::size_t count = 0;
    for (;;)
    {
        auto result = searcher.next([&](const auto& match)
        {
            ++count;
            EXPECT_EQ(match.pattern_index, 0u);
            EXPECT_EQ(match.offset, 3u);
        });

        if (result == stream::step_result::progress)
            continue;

        ASSERT_EQ(result, stream::step_result::done);
        break;
    }

    EXPECT_EQ(count, 1u);
}

TEST(StreamPatternSearcher, ReportsMultiplePatterns)
{
    const std::string_view text = "say hello to world";
    chunked_source source{bytes_of(text), 7};

    std::array<std::string_view, 2> patterns = {"hello", "world"};

    stream::native::inlined::pattern_searcher searcher{
        source,
        stream::pattern_view{std::span<const std::string_view>{patterns}}
    };

    std::size_t hello_count = 0;
    std::size_t world_count = 0;

    for (;;)
    {
        auto result = searcher.next([&](const auto& match)
        {
            if (match.pattern_index == 0)
                ++hello_count;
            else if (match.pattern_index == 1)
                ++world_count;
        });

        if (result == stream::step_result::progress)
            continue;

        ASSERT_EQ(result, stream::step_result::done);
        break;
    }

    EXPECT_EQ(hello_count, 1u);
    EXPECT_EQ(world_count, 1u);
}

TEST(StreamPatternSearcher, SupportsBinaryPatterns)
{
    const std::array<std::byte, 4> blob = {
        std::byte{0x00}, std::byte{0x01}, std::byte{0x02}, std::byte{0x03}
    };

    chunked_source source{std::span<const std::byte>{blob}, 2};

    const std::array<std::byte, 2> pattern_bytes = {
        std::byte{0x01}, std::byte{0x02}
    };

    std::array<std::span<const std::byte>, 1> patterns = {
        std::span<const std::byte>{pattern_bytes}
    };

    stream::native::inlined::pattern_searcher<
        chunked_source,
        std::span<const std::byte>> searcher{
            source,
            stream::pattern_view<std::span<const std::byte>>{
                std::span<const std::span<const std::byte>>{patterns}
            }
        };

    std::size_t count = 0;
    for (;;)
    {
        auto result = searcher.next([&](const auto& match)
        {
            ++count;
            EXPECT_EQ(match.pattern_index, 0u);
            EXPECT_EQ(match.offset, 1u);
        });

        if (result == stream::step_result::progress)
            continue;

        ASSERT_EQ(result, stream::step_result::done);
        break;
    }

    EXPECT_EQ(count, 1u);
}

TEST(StreamPatternSearcher, PropagatesNeedInput)
{
    struct need_input_source
    {
        std::size_t calls{0};
        std::span<const std::byte> data;

        df0::stream::read_result read_some(std::span<std::byte> dest)
        {
            ++calls;

            if (calls == 1)
                return {.status = stream::step_result::need_input};

            if (calls > 2)
                return {.status = stream::step_result::done};

            std::memcpy(dest.data(), data.data(), data.size());
            return {
                .status = stream::step_result::progress,
                .data = std::span<const std::byte>{dest.data(), data.size()}
            };
        }
    };

    const std::string_view text = "needle";
    need_input_source source{0, bytes_of(text)};

    std::array<std::string_view, 1> patterns = {"needle"};

    stream::native::inlined::pattern_searcher searcher{
        source,
        stream::pattern_view{std::span<const std::string_view>{patterns}}
    };

    auto r1 = searcher.next([](const auto&) { FAIL(); });
    EXPECT_EQ(r1, stream::step_result::need_input);

    auto r2 = searcher.next([](const auto&) {});
    EXPECT_EQ(r2, stream::step_result::progress);

    auto r3 = searcher.next([](const auto&) {});
    EXPECT_EQ(r3, stream::step_result::done);
}

TEST(StreamPatternSearcher, PropagatesSourceError)
{
    struct error_source
    {
        df0::stream::read_result read_some(std::span<std::byte>)
        {
            return {
                .status = stream::step_result::error,
                .error = stream::stream_error::io_failure
            };
        }
    };

    error_source source;
    std::array<std::string_view, 1> patterns = {"hello"};

    stream::native::inlined::pattern_searcher searcher{
        source,
        stream::pattern_view{std::span<const std::string_view>{patterns}}
    };

    auto r = searcher.next([](const auto&) { FAIL(); });
    ASSERT_EQ(r, stream::step_result::error);
}

TEST(StreamPatternSearcher, RejectsPatternLargerThanMaxSize)
{
    const std::string too_large(129, 'x');
    chunked_source source{bytes_of(too_large)};

    std::array<std::string_view, 1> patterns = {
        std::string_view{too_large}
    };

    EXPECT_THROW(
        (stream::native::inlined::pattern_searcher<
            chunked_source,
            std::string_view>{
                source,
                stream::pattern_view<std::string_view>{
                    std::span<const std::string_view>{patterns}
                }
            }),
        df0::errors::base);
}

TEST(StreamPatternSearcher, RejectsEmptyPattern)
{
    const std::string_view text = "hello";
    chunked_source source{bytes_of(text)};

    std::array<std::string_view, 1> patterns = {std::string_view{}};

    EXPECT_THROW(
        (stream::native::inlined::pattern_searcher<
            chunked_source,
            std::string_view>{
                source,
                stream::pattern_view<std::string_view>{
                    std::span<const std::string_view>{patterns}
                }
            }),
        df0::errors::base);
}

TEST(StreamPatternSearcher, RejectsReentrantNext)
{
    const std::string_view text = "hello world";
    chunked_source source{bytes_of(text), 16};

    std::array<std::string_view, 1> patterns = {"world"};

    stream::native::inlined::pattern_searcher searcher{
        source,
        stream::pattern_view{std::span<const std::string_view>{patterns}}
    };

    stream::step_result nested_result = stream::step_result::progress;
    bool nested_checked = false;
    std::size_t outer_matches = 0;

    for (;;)
    {
        auto result = searcher.next([&](const auto&)
        {
            ++outer_matches;
            if (!nested_checked)
            {
                nested_checked = true;
                // Calling next() from inside a receiver must be rejected
                // without mutating the outer searcher's state.
                nested_result = searcher.next([](const auto&) {});
            }
        });

        if (result == stream::step_result::progress)
            continue;

        ASSERT_EQ(result, stream::step_result::done);
        break;
    }

    EXPECT_TRUE(nested_checked);
    EXPECT_EQ(nested_result, stream::step_result::error);
    // Outer traversal still completed normally.
    EXPECT_EQ(outer_matches, 1u);
}

TEST(StreamPatternSearcher, RejectsOversizedSourceSpan)
{
    // A hostile source that ignores the destination size it was given
    // and returns a span larger than the pattern_searcher's chunk buffer.
    // The searcher must reject this as step_result::error instead of
    // overflowing its fixed local window buffer.
    struct oversized_source
    {
        static constexpr std::size_t chunk_size = 513;
        std::array<std::byte, chunk_size> storage{};
        std::size_t calls{0};

        df0::stream::read_result read_some(std::span<std::byte>)
        {
            ++calls;
            if (calls > 1)
                return {.status = stream::step_result::done};

            return {
                .status = stream::step_result::progress,
                .data = std::span<const std::byte>{
                    storage.data(), storage.size()}
            };
        }
    };

    oversized_source source;
    std::array<std::string_view, 1> patterns = {"needle"};

    stream::native::inlined::pattern_searcher searcher{
        source,
        stream::pattern_view{std::span<const std::string_view>{patterns}}
    };

    auto result = searcher.next([](const auto&) { FAIL(); });
    EXPECT_EQ(result, stream::step_result::error);
}

TEST(StreamConcepts, ZipSpanSourceSatisfiesContiguousSource)
{
    static_assert(
        stream::concepts::contiguous_source<zip::span_source>);
}

TEST(StreamConcepts, ChunkedSourceSatisfiesUnseekableStreamSource)
{
    static_assert(
        stream::concepts::unseekable_stream_source<chunked_source>);
}
