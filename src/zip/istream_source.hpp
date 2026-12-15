/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ZIP_ISTREAM_SOURCE_HPP
#define DF0_ZIP_ISTREAM_SOURCE_HPP

#include "concepts/seekable_source.hpp"

#include <cstdint>
#include <ios>
#include <istream>
#include <span>

namespace df0::zip
{

/**
 * @brief Adapts a seekable std::istream to zip::concepts::seekable_source.
 *
 * The referenced stream must outlive the adapter. The adapter does not
 * own the stream and does not perform any allocation.
 *
 * @note Transitional boundary. Prefer a span-backed seekable source once
 *       the data_source refactor lands, since std::istream introduces
 *       indirect virtual dispatch on every read.
 */
class istream_source
{
public:
    explicit istream_source(std::istream& stream) noexcept
        : m_stream{&stream}
    {}

    std::uint64_t size() const
    {
        const auto current = m_stream->tellg();
        m_stream->seekg(0, std::ios::end);
        const auto end = m_stream->tellg();
        m_stream->seekg(current, std::ios::beg);

        if (end < 0)
            return 0;

        return static_cast<std::uint64_t>(end);
    }

    std::size_t read(std::uint64_t offset, std::span<std::byte> dest)
    {
        m_stream->clear();
        m_stream->seekg(static_cast<std::streamoff>(offset), std::ios::beg);

        if (!*m_stream)
            return 0;

        m_stream->read(
            reinterpret_cast<char*>(dest.data()),
            static_cast<std::streamsize>(dest.size()));

        const auto count = m_stream->gcount();
        return static_cast<std::size_t>(count);
    }

private:
    std::istream* m_stream;
};

static_assert(concepts::seekable_source<istream_source>);

} // namespace df0::zip

#endif
