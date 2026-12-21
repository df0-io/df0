/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "zip/archive.hpp"
#include "zip/byte_order.hpp"
#include "zip/entry_info.hpp"
#include "zip/reader.hpp"
#include "zip/span_source.hpp"
#include "zip/store/entry_reader.hpp"
#include "zip/deflate/entry_reader.hpp"
#include "deflate/decoder.hpp"
#include "stream/step_result.hpp"
#include "zip/crc32.hpp"
#include "gtest/gtest.h"
#include "error.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace df0;

namespace
{

void append_u16(std::vector<std::byte>& v, std::uint16_t val)
{
    v.push_back(std::byte{static_cast<std::uint8_t>(val & 0xFFu)});
    v.push_back(std::byte{static_cast<std::uint8_t>((val >> 8) & 0xFFu)});
}

void append_u32(std::vector<std::byte>& v, std::uint32_t val)
{
    v.push_back(std::byte{static_cast<std::uint8_t>(val & 0xFFu)});
    v.push_back(std::byte{static_cast<std::uint8_t>((val >> 8) & 0xFFu)});
    v.push_back(std::byte{static_cast<std::uint8_t>((val >> 16) & 0xFFu)});
    v.push_back(std::byte{static_cast<std::uint8_t>((val >> 24) & 0xFFu)});
}

void set_u16(std::vector<std::byte>& v, std::size_t pos, std::uint16_t val)
{
    v[pos] = std::byte{static_cast<std::uint8_t>(val & 0xFFu)};
    v[pos + 1] = std::byte{static_cast<std::uint8_t>((val >> 8) & 0xFFu)};
}

void set_u32(std::vector<std::byte>& v, std::size_t pos, std::uint32_t val)
{
    v[pos] = std::byte{static_cast<std::uint8_t>(val & 0xFFu)};
    v[pos + 1] = std::byte{static_cast<std::uint8_t>((val >> 8) & 0xFFu)};
    v[pos + 2] = std::byte{static_cast<std::uint8_t>((val >> 16) & 0xFFu)};
    v[pos + 3] = std::byte{static_cast<std::uint8_t>((val >> 24) & 0xFFu)};
}

std::uint32_t central_directory_offset(const std::vector<std::byte>& zip)
{
    // EOCD is the final 22 bytes.
    const std::size_t eocd_pos = zip.size() - 22;
    return zip::read_u32_le(zip.data() + eocd_pos + 16);
}

void append_string(std::vector<std::byte>& v, std::string_view s)
{
    for (char c : s)
        v.push_back(std::byte{static_cast<std::uint8_t>(c)});
}

void append_bytes(std::vector<std::byte>& v, const std::vector<std::uint8_t>& b)
{
    for (auto x : b)
        v.push_back(std::byte{x});
}

/**
 * @brief Builds a tiny in-memory ZIP archive fixture.
 *
 * Contains two entries, both carrying the payload "hello":
 *
 *  - "store.txt"   : STORE-compressed (method 0)
 *  - "deflate.txt" : raw DEFLATE stored-block (method 8)
 *
 * The DEFLATE payload is a valid BFINAL=1 / BTYPE=00 stored block, so we
 * do not have to bundle an external compressor just to exercise the
 * `read_entry(..., decoder)` path.
 */
std::vector<std::byte> build_test_archive()
{
    const std::string name1 = "store.txt";
    const std::string data1 = "hello";

    const std::string name2 = "deflate.txt";
    // Raw DEFLATE stored block for "hello":
    //   0x01  -> BFINAL=1, BTYPE=00, padded to byte boundary
    //   0x05 0x00 -> LEN = 5 (LSB-first)
    //   0xFA 0xFF -> NLEN = ~5 (LSB-first)
    //   0x68 0x65 0x6C 0x6C 0x6F -> "hello"
    const std::vector<std::uint8_t> data2 = {
        0x01, 0x05, 0x00, 0xFA, 0xFF, 'h', 'e', 'l', 'l', 'o'
    };

    std::vector<std::byte> zip;

    // ---- Local file header for entry 1 (STORE) ----
    const std::uint32_t lfh1 = static_cast<std::uint32_t>(zip.size());
    append_u32(zip, 0x04034b50u);           // signature
    append_u16(zip, 20);                     // version needed
    append_u16(zip, 0);                      // flags
    append_u16(zip, 0);                      // method (STORE)
    append_u16(zip, 0);                      // time
    append_u16(zip, 0);                      // date
    append_u32(zip, 0x3610A686u);            // crc32 of "hello"
    append_u32(zip, static_cast<std::uint32_t>(data1.size())); // compressed
    append_u32(zip, static_cast<std::uint32_t>(data1.size())); // uncompressed
    append_u16(zip, static_cast<std::uint16_t>(name1.size()));
    append_u16(zip, 0);                      // extra len
    append_string(zip, name1);
    append_string(zip, data1);

    // ---- Local file header for entry 2 (DEFLATE) ----
    const std::uint32_t lfh2 = static_cast<std::uint32_t>(zip.size());
    append_u32(zip, 0x04034b50u);
    append_u16(zip, 20);
    append_u16(zip, 0);
    append_u16(zip, 8);                      // method (DEFLATE)
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u32(zip, 0x3610A686u);            // crc32 of "hello"
    append_u32(zip, static_cast<std::uint32_t>(data2.size())); // compressed
    append_u32(zip, 5);                      // uncompressed size
    append_u16(zip, static_cast<std::uint16_t>(name2.size()));
    append_u16(zip, 0);
    append_string(zip, name2);
    append_bytes(zip, data2);

    // ---- Central directory ----
    const std::uint32_t cd_offset = static_cast<std::uint32_t>(zip.size());

    // CDD for entry 1
    append_u32(zip, 0x02014b50u);
    append_u16(zip, 20);                     // version made by
    append_u16(zip, 20);                     // version needed
    append_u16(zip, 0);                      // flags
    append_u16(zip, 0);                      // method (STORE)
    append_u16(zip, 0);                      // time
    append_u16(zip, 0);                      // date
    append_u32(zip, 0x3610A686u);            // crc32 of "hello"
    append_u32(zip, static_cast<std::uint32_t>(data1.size()));
    append_u32(zip, static_cast<std::uint32_t>(data1.size()));
    append_u16(zip, static_cast<std::uint16_t>(name1.size()));
    append_u16(zip, 0);                      // extra len
    append_u16(zip, 0);                      // comment len
    append_u16(zip, 0);                      // disk start
    append_u16(zip, 0);                      // internal attrs
    append_u32(zip, 0);                      // external attrs
    append_u32(zip, lfh1);                   // local header offset
    append_string(zip, name1);

    // CDD for entry 2
    append_u32(zip, 0x02014b50u);
    append_u16(zip, 20);
    append_u16(zip, 20);
    append_u16(zip, 0);
    append_u16(zip, 8);                      // method (DEFLATE)
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u32(zip, 0x3610A686u);            // crc32 of "hello"
    append_u32(zip, static_cast<std::uint32_t>(data2.size()));
    append_u32(zip, 5);
    append_u16(zip, static_cast<std::uint16_t>(name2.size()));
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u32(zip, 0);
    append_u32(zip, lfh2);
    append_string(zip, name2);

    const std::uint32_t cd_size =
        static_cast<std::uint32_t>(zip.size()) - cd_offset;

    // ---- End of central directory ----
    append_u32(zip, 0x06054b50u);
    append_u16(zip, 0);                      // disk number
    append_u16(zip, 0);                      // disk with CD
    append_u16(zip, 2);                      // entries on this disk
    append_u16(zip, 2);                      // total entries
    append_u32(zip, cd_size);
    append_u32(zip, cd_offset);
    append_u16(zip, 0);                      // comment len

    return zip;
}

std::vector<std::byte> build_store_only_archive(std::string_view payload)
{
    const std::string name = "large.bin";
    std::vector<std::byte> zip;

    const std::uint32_t lfh = static_cast<std::uint32_t>(zip.size());
    append_u32(zip, 0x04034b50u);
    append_u16(zip, 20);
    append_u16(zip, 0);
    append_u16(zip, 0);   // STORE
    append_u16(zip, 0);
    append_u16(zip, 0);

    std::uint32_t crc = zip::crc32_init;
    crc = zip::crc32_update(
        crc,
        reinterpret_cast<const std::byte*>(payload.data()),
        payload.size());
    crc = zip::crc32_final(crc);
    append_u32(zip, crc);
    append_u32(zip, static_cast<std::uint32_t>(payload.size()));
    append_u32(zip, static_cast<std::uint32_t>(payload.size()));
    append_u16(zip, static_cast<std::uint16_t>(name.size()));
    append_u16(zip, 0);
    append_string(zip, name);
    append_string(zip, payload);

    const std::uint32_t cd_offset = static_cast<std::uint32_t>(zip.size());

    append_u32(zip, 0x02014b50u);
    append_u16(zip, 20);
    append_u16(zip, 20);
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u32(zip, crc);
    append_u32(zip, static_cast<std::uint32_t>(payload.size()));
    append_u32(zip, static_cast<std::uint32_t>(payload.size()));
    append_u16(zip, static_cast<std::uint16_t>(name.size()));
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u32(zip, 0);
    append_u32(zip, lfh);
    append_string(zip, name);

    const std::uint32_t cd_size =
        static_cast<std::uint32_t>(zip.size()) - cd_offset;

    append_u32(zip, 0x06054b50u);
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u16(zip, 1);
    append_u16(zip, 1);
    append_u32(zip, cd_size);
    append_u32(zip, cd_offset);
    append_u16(zip, 0);

    return zip;
}

/**
 * @brief Builds a single-entry ZIP whose payload is DEFLATE-compressed as
 * one or more raw `BFINAL`/`BTYPE=00` stored blocks.
 *
 * Stored blocks make arbitrary payload sizes possible without bundling a
 * compressor, so this fixture can drive the legacy `zip::reader` DEFLATE
 * path through many chunk boundaries.
 *
 * Entry name is `"large_deflate.bin"`; callers must use that name with
 * `zip::reader::read_all` / `read_filled`.
 */
std::vector<std::byte> build_deflate_only_archive(std::string_view payload)
{
    const std::string name = "large_deflate.bin";

    std::uint32_t crc = zip::crc32_init;
    crc = zip::crc32_update(
        crc,
        reinterpret_cast<const std::byte*>(payload.data()),
        payload.size());
    crc = zip::crc32_final(crc);

    // Raw DEFLATE stored blocks: max block payload for a stored block is
    // 65535 bytes (16-bit LEN field). The BFINAL bit is carried in the
    // first byte's low bit only, with the remaining 5 bits zero-padded.
    std::vector<std::uint8_t> deflate_payload;
    deflate_payload.reserve(5 + payload.size());

    std::size_t offset = 0;
    while (offset < payload.size())
    {
        const std::size_t remaining = payload.size() - offset;
        const std::size_t block_size =
            std::min<std::size_t>(remaining, 65535);
        const bool last = (offset + block_size >= payload.size());

        deflate_payload.push_back(last ? 0x01u : 0x00u);
        deflate_payload.push_back(
            static_cast<std::uint8_t>(block_size & 0xFFu));
        deflate_payload.push_back(
            static_cast<std::uint8_t>((block_size >> 8) & 0xFFu));

        const std::uint16_t block_size_u16 =
            static_cast<std::uint16_t>(block_size);
        const std::uint16_t nlen =
            static_cast<std::uint16_t>(~block_size_u16);

        deflate_payload.push_back(
            static_cast<std::uint8_t>(nlen & 0xFFu));
        deflate_payload.push_back(
            static_cast<std::uint8_t>((nlen >> 8) & 0xFFu));

        for (std::size_t i = 0; i < block_size; ++i)
            deflate_payload.push_back(
                static_cast<std::uint8_t>(payload[offset + i]));

        offset += block_size;
    }

    std::vector<std::byte> zip;

    const std::uint32_t lfh = static_cast<std::uint32_t>(zip.size());
    append_u32(zip, 0x04034b50u);
    append_u16(zip, 20);
    append_u16(zip, 0);
    append_u16(zip, 8);   // DEFLATE
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u32(zip, crc);
    append_u32(zip, static_cast<std::uint32_t>(deflate_payload.size()));
    append_u32(zip, static_cast<std::uint32_t>(payload.size()));
    append_u16(zip, static_cast<std::uint16_t>(name.size()));
    append_u16(zip, 0);
    append_string(zip, name);
    append_bytes(zip, deflate_payload);

    const std::uint32_t cd_offset = static_cast<std::uint32_t>(zip.size());

    append_u32(zip, 0x02014b50u);
    append_u16(zip, 20);
    append_u16(zip, 20);
    append_u16(zip, 0);
    append_u16(zip, 8);   // DEFLATE
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u32(zip, crc);
    append_u32(zip, static_cast<std::uint32_t>(deflate_payload.size()));
    append_u32(zip, static_cast<std::uint32_t>(payload.size()));
    append_u16(zip, static_cast<std::uint16_t>(name.size()));
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u32(zip, 0);
    append_u32(zip, lfh);
    append_string(zip, name);

    const std::uint32_t cd_size =
        static_cast<std::uint32_t>(zip.size()) - cd_offset;

    append_u32(zip, 0x06054b50u);
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u16(zip, 1);
    append_u16(zip, 1);
    append_u32(zip, cd_size);
    append_u32(zip, cd_offset);
    append_u16(zip, 0);

    return zip;
}

std::vector<std::byte> build_empty_archive()
{
    std::vector<std::byte> zip;
    append_u32(zip, 0x06054b50u);
    append_u16(zip, 0); // disk number
    append_u16(zip, 0); // disk with CD
    append_u16(zip, 0); // entries on this disk
    append_u16(zip, 0); // total entries
    append_u32(zip, 0); // CD size
    append_u32(zip, 0); // CD offset
    append_u16(zip, 0); // comment len
    return zip;
}

std::vector<std::byte> with_comment(std::vector<std::byte> zip, std::string_view comment)
{
    const std::size_t eocd_pos = zip.size() - 22;
    set_u16(zip, eocd_pos + 20, static_cast<std::uint16_t>(comment.size()));
    for (char c : comment)
        zip.push_back(std::byte{static_cast<std::uint8_t>(c)});
    return zip;
}

} // namespace

TEST(ZipReader, OpenInvalidArchiveThrowsDf0Error)
{
    std::vector<std::byte> empty_zip;
    zip::reader reader{empty_zip};

    // Malformed input must throw a DF-0 error, not std::runtime_error.
    EXPECT_THROW(reader.open(), df0::errors::base);
}

TEST(ZipArchive, OpensFixtureAndEnumeratesEntries)
{
    auto bytes = build_test_archive();
    zip::span_source source{std::span<const std::byte>{bytes}};
    zip::archive<zip::span_source> arch{source};

    ASSERT_NO_THROW(arch.open());
    ASSERT_EQ(arch.entry_count(), 2u);

    std::vector<std::string> names;
    zip::entry_info store_info{};
    zip::entry_info deflate_info{};
    bool have_store = false;
    bool have_deflate = false;

    auto entries = arch.entries();

    for (;;)
    {
        auto result = entries.next([&](const zip::entry_info& info)
        {
            names.emplace_back(info.file_name);
            if (info.file_name == "store.txt")
            {
                store_info = info;
                have_store = true;
            }
            else if (info.file_name == "deflate.txt")
            {
                deflate_info = info;
                have_deflate = true;
            }
        });

        if (result == df0::stream::step_result::progress)
            continue;

        if (result == df0::stream::step_result::done)
            break;

        if (result == df0::stream::step_result::error)
            FAIL() << "ZIP directory cursor reported an error";

        FAIL() << "Unexpected need_input for contiguous ZIP source";
    }

    ASSERT_EQ(names.size(), 2u);
    EXPECT_EQ(names[0], "store.txt");
    EXPECT_EQ(names[1], "deflate.txt");

    ASSERT_TRUE(have_store);
    ASSERT_TRUE(have_deflate);
    store_info.file_name = {};
    deflate_info.file_name = {};
    EXPECT_EQ(store_info.compression_method, 0);
    EXPECT_EQ(deflate_info.compression_method, 8);
    EXPECT_EQ(store_info.uncompressed_size, 5u);
    EXPECT_EQ(deflate_info.uncompressed_size, 5u);
    EXPECT_FALSE(store_info.is_encrypted);
    EXPECT_FALSE(deflate_info.is_encrypted);

    // STORE read path via the seekable stream-source entry_reader.
    {
        zip::store::entry_reader<zip::span_source> reader{source, store_info};
        std::array<std::byte, 64> buf{};
        auto res = reader.read_some(std::span<std::byte>{buf});
        ASSERT_EQ(res.status, df0::stream::step_result::progress);
        ASSERT_EQ(res.data.size(), 5u);
        EXPECT_EQ(
            std::string(reinterpret_cast<const char*>(res.data.data()),
                        res.data.size()),
            "hello");
    }

    // DEFLATE read path (raw stored-block) via the unseekable stream-source
    // entry_reader.
    {
        ::df0::deflate::decoder decoder;
        zip::deflate::entry_reader<
            zip::span_source, ::df0::deflate::decoder> reader{
            source, deflate_info, decoder};
        std::array<std::byte, 64> dbuf{};
        auto res = reader.read_some(std::span<std::byte>{dbuf});
        ASSERT_EQ(res.status, df0::stream::step_result::progress);
        ASSERT_EQ(res.data.size(), 5u);
        EXPECT_EQ(
            std::string(reinterpret_cast<const char*>(res.data.data()),
                        res.data.size()),
            "hello");
    }
}

TEST(ZipArchive, StoreEntryReaderRejectsSizeMismatch)
{
    auto zip = build_test_archive();
    zip::span_source source{std::span<const std::byte>{zip}};
    zip::archive<zip::span_source> arch{source};
    arch.open();

    zip::entry_info store_info{};
    bool found = false;

    auto entries = arch.entries();
    for (;;)
    {
        auto r = entries.next([&](const zip::entry_info& info)
        {
            if (info.file_name == "store.txt")
            {
                store_info = info;
                found = true;
            }
        });

        if (r == df0::stream::step_result::done)
            break;
        if (r == df0::stream::step_result::error)
            FAIL() << "ZIP directory cursor reported an error";
    }

    ASSERT_TRUE(found);

    store_info.file_name = {};
    store_info.compressed_size = 1;
    store_info.uncompressed_size = 2;

    EXPECT_THROW(
        (zip::store::entry_reader<zip::span_source>{source, store_info}),
        df0::errors::base);
}

TEST(ZipArchive, StoreEntryReaderRejectsEncryptedEntry)
{
    auto zip = build_test_archive();
    zip::span_source source{std::span<const std::byte>{zip}};
    zip::archive<zip::span_source> arch{source};
    arch.open();

    zip::entry_info store_info{};
    bool found = false;

    auto entries = arch.entries();
    for (;;)
    {
        auto r = entries.next([&](const zip::entry_info& info)
        {
            if (info.file_name == "store.txt")
            {
                store_info = info;
                found = true;
            }
        });

        if (r == df0::stream::step_result::done)
            break;
        if (r == df0::stream::step_result::error)
            FAIL() << "ZIP directory cursor reported an error";
    }

    ASSERT_TRUE(found);
    store_info.file_name = {};
    store_info.is_encrypted = true;

    EXPECT_THROW(
        (zip::store::entry_reader<zip::span_source>{source, store_info}),
        df0::errors::base);
}

TEST(ZipArchive, DeflateEntryReaderRejectsEncryptedEntry)
{
    auto zip = build_test_archive();
    zip::span_source source{std::span<const std::byte>{zip}};
    zip::archive<zip::span_source> arch{source};
    arch.open();

    zip::entry_info deflate_info{};
    bool found = false;

    auto entries = arch.entries();
    for (;;)
    {
        auto r = entries.next([&](const zip::entry_info& info)
        {
            if (info.file_name == "deflate.txt")
            {
                deflate_info = info;
                found = true;
            }
        });

        if (r == df0::stream::step_result::done)
            break;
        if (r == df0::stream::step_result::error)
            FAIL() << "ZIP directory cursor reported an error";
    }

    ASSERT_TRUE(found);
    deflate_info.file_name = {};
    deflate_info.is_encrypted = true;

    ::df0::deflate::decoder decoder;

    EXPECT_THROW(
        (zip::deflate::entry_reader<
            zip::span_source,
            ::df0::deflate::decoder>{source, deflate_info, decoder}),
        df0::errors::base);
}

TEST(ZipArchive, StoreEntryReaderRejectsCrcMismatch)
{
    auto zip = build_test_archive();
    zip::span_source source{std::span<const std::byte>{zip}};
    zip::archive<zip::span_source> arch{source};
    arch.open();

    zip::entry_info store_info{};
    bool found = false;

    auto entries = arch.entries();
    for (;;)
    {
        auto r = entries.next([&](const zip::entry_info& info)
        {
            if (info.file_name == "store.txt")
            {
                store_info = info;
                found = true;
            }
        });

        if (r == df0::stream::step_result::done)
            break;
        if (r == df0::stream::step_result::error)
            FAIL() << "ZIP directory cursor reported an error";
    }

    ASSERT_TRUE(found);

    store_info.file_name = {};

    // Store entry payload starts after local header 30 bytes + name length 9 bytes.
    zip[39] = std::byte{'X'};

    zip::store::entry_reader<zip::span_source> reader{source, store_info};
    std::array<std::byte, 64> buf{};

    auto first = reader.read_some(std::span<std::byte>{buf});
    ASSERT_EQ(first.status, df0::stream::step_result::progress);
    ASSERT_EQ(first.data.size(), 5u);

    auto final = reader.read_some(std::span<std::byte>{buf});
    ASSERT_EQ(final.status, df0::stream::step_result::error);
    EXPECT_EQ(final.error, df0::stream::stream_error::invalid_data);
}

TEST(ZipArchive, DeflateEntryReaderRejectsCrcMismatch)
{
    auto zip = build_test_archive();
    zip::span_source source{std::span<const std::byte>{zip}};
    zip::archive<zip::span_source> arch{source};
    arch.open();

    zip::entry_info deflate_info{};
    bool found = false;

    auto entries = arch.entries();
    for (;;)
    {
        auto r = entries.next([&](const zip::entry_info& info)
        {
            if (info.file_name == "deflate.txt")
            {
                deflate_info = info;
                found = true;
            }
        });

        if (r == df0::stream::step_result::done)
            break;
        if (r == df0::stream::step_result::error)
            FAIL() << "ZIP directory cursor reported an error";
    }

    ASSERT_TRUE(found);

    deflate_info.file_name = {};
    deflate_info.crc32 = 0xDEADBEEFu;

    ::df0::deflate::decoder decoder;
    zip::deflate::entry_reader<
        zip::span_source,
        ::df0::deflate::decoder> reader{source, deflate_info, decoder};

    std::array<std::byte, 64> buf{};
    df0::stream::read_result res;

    for (;;)
    {
        res = reader.read_some(std::span<std::byte>{buf});
        if (res.status != df0::stream::step_result::progress)
            break;
    }

    ASSERT_EQ(res.status, df0::stream::step_result::error);
    EXPECT_EQ(res.error, df0::stream::stream_error::invalid_data);
}

TEST(ZipArchive, DeflateEntryReaderRespectsSmallDestination)
{
    auto zip = build_test_archive();
    zip::span_source source{std::span<const std::byte>{zip}};
    zip::archive<zip::span_source> arch{source};
    arch.open();

    zip::entry_info deflate_info{};
    bool found = false;

    auto entries = arch.entries();
    for (;;)
    {
        auto r = entries.next([&](const zip::entry_info& info)
        {
            if (info.file_name == "deflate.txt")
            {
                deflate_info = info;
                found = true;
            }
        });

        if (r == df0::stream::step_result::done)
            break;
        if (r == df0::stream::step_result::error)
            FAIL() << "ZIP directory cursor reported an error";
    }

    ASSERT_TRUE(found);

    deflate_info.file_name = {};

    ::df0::deflate::decoder decoder;
    zip::deflate::entry_reader<
        zip::span_source,
        ::df0::deflate::decoder> reader{source, deflate_info, decoder};

    std::array<std::byte, 2> small_buf{};
    std::string output;

    for (;;)
    {
        auto res = reader.read_some(std::span<std::byte>{small_buf});

        if (res.status == df0::stream::step_result::progress)
        {
            output.append(
                reinterpret_cast<const char*>(res.data.data()),
                res.data.size());
            continue;
        }

        if (res.status == df0::stream::step_result::done)
            break;

        FAIL() << "Deflate entry reader returned an unexpected status";
    }

    EXPECT_EQ(output, "hello");
}

TEST(ZipArchive, ArchiveRejectsSplitMultiDisk)
{
    auto zip = build_test_archive();

    // EOCD offset is zip.size() - 22.
    const std::size_t eocd_pos = zip.size() - 22;
    set_u16(zip, eocd_pos + 4, 1); // disk number
    set_u16(zip, eocd_pos + 6, 1); // CD disk number

    zip::span_source source{std::span<const std::byte>{zip}};
    zip::archive<zip::span_source> arch{source};

    EXPECT_THROW(arch.open(), df0::errors::base);
}

TEST(ZipArchive, ArchiveRejectsZip64EntrySentinel)
{
    auto zip = build_test_archive();

    const std::uint32_t cd_offset = central_directory_offset(zip);

    // Patch first central-directory entry's compressed size to ZIP64 sentinel.
    set_u32(zip, cd_offset + 20, 0xFFFFFFFFu);

    zip::span_source source{std::span<const std::byte>{zip}};
    zip::archive<zip::span_source> arch{source};

    EXPECT_THROW(arch.open(), df0::errors::base);
}

TEST(ZipArchive, EmptyInputThrowsDf0Error)
{
    std::vector<std::byte> empty;
    zip::span_source source{std::span<const std::byte>{empty}};
    zip::archive<zip::span_source> arch{source};

    EXPECT_THROW(arch.open(), df0::errors::base);
}

TEST(ZipReader, ReadIntoStoreLargerThanStackBuffer)
{
    std::string payload;
    for (int i = 0; i < 2048; ++i)
        payload.push_back(static_cast<char>('A' + (i % 26)));

    auto bytes = build_store_only_archive(payload);
    zip::reader reader{std::span<const std::byte>{bytes}};
    ASSERT_NO_THROW(reader.open());

    std::string result;
    const bool ok = reader.read_all(
        "large.bin",
        [&](std::span<const std::byte> chunk)
        {
            result.append(
                reinterpret_cast<const char*>(chunk.data()),
                chunk.size());
        });

    ASSERT_TRUE(ok);
    ASSERT_EQ(result.size(), payload.size());
    EXPECT_EQ(result, payload);
}

TEST(ZipReader, ReadChunkFillOrEof)
{
    std::string payload = "0123456789ABCDEF"; // 16 bytes
    auto bytes = build_store_only_archive(payload);
    zip::reader reader{std::span<const std::byte>{bytes}};
    ASSERT_NO_THROW(reader.open());

    std::array<std::byte, 8> buf{};
    std::size_t n = 0;

    // First chunk: should fill all 8 bytes.
    ASSERT_TRUE(reader.read_filled("large.bin", buf, n));
    ASSERT_EQ(n, 8u);

    // Second chunk: remaining 8 bytes are available.
    n = 0;
    ASSERT_TRUE(reader.read_filled("large.bin", buf, n));
    ASSERT_EQ(n, 8u);

    // Third chunk: EOF should return true with 0 bytes.
    n = 0;
    ASSERT_TRUE(reader.read_filled("large.bin", buf, n));
    ASSERT_EQ(n, 0u);

    // A subsequent read of the same entry must restart from byte zero.
    n = 0;
    ASSERT_TRUE(reader.read_filled("large.bin", buf, n));
    ASSERT_EQ(n, 8u);
}

TEST(ZipArchive, EmptyArchiveOpensCorrectly)
{
    auto zip = build_empty_archive();

    zip::span_source source{std::span<const std::byte>{zip}};
    zip::archive<zip::span_source> arch{source};
    ASSERT_NO_THROW(arch.open());
    EXPECT_EQ(arch.entry_count(), 0u);

    // Reading a 0-byte central directory must not throw or misbehave.
    zip::reader reader{std::span<const std::byte>{zip}};
    ASSERT_NO_THROW(reader.open());
    EXPECT_FALSE(reader.exists("anything.txt"));
}

TEST(ZipReader, MissingMemberReturnsFalse)
{
    auto bytes = build_test_archive();
    zip::reader reader{std::span<const std::byte>{bytes}};
    ASSERT_NO_THROW(reader.open());

    EXPECT_FALSE(reader.exists("does_not_exist.txt"));

    std::size_t size = 0;
    EXPECT_FALSE(reader.get_file_size("does_not_exist.txt", size));

    std::array<std::byte, 64> buf{};
    std::size_t bytes_read = 0;
    EXPECT_FALSE(reader.read_filled(
        "does_not_exist.txt",
        std::span<std::byte>{buf},
        bytes_read));

    EXPECT_FALSE(reader.read_all(
        "does_not_exist.txt",
        [](std::span<const std::byte>) {}));
}

TEST(ZipReader, ReadAllWithBadCrcFails)
{
    auto zip = build_test_archive();

    // Corrupt the store entry payload ("hello"). LFH is 30 bytes, name
    // "store.txt" is 9 bytes, so the payload starts at offset 39.
    zip[39] = std::byte{'X'};

    zip::reader reader{std::span<const std::byte>{zip}};
    ASSERT_NO_THROW(reader.open());

    std::string result;
    const bool ok = reader.read_all(
        "store.txt",
        [&result](std::span<const std::byte> chunk)
        {
            result.append(
                reinterpret_cast<const char*>(chunk.data()),
                chunk.size());
        });

    EXPECT_FALSE(ok);
}

TEST(ZipReader, StoreEntryWithDataDescriptorReadsCorrectly)
{
    const std::string name = "data.bin";
    const std::string payload = "hello data descriptor";

    std::uint32_t crc = zip::crc32_init;
    crc = zip::crc32_update(
        crc,
        reinterpret_cast<const std::byte*>(payload.data()),
        payload.size());
    crc = zip::crc32_final(crc);

    std::vector<std::byte> zip;

    // Local file header: data-descriptor flag (bit 3) set, sizes/crc = 0.
    const std::uint32_t lfh = static_cast<std::uint32_t>(zip.size());
    append_u32(zip, 0x04034b50u);
    append_u16(zip, 20);
    append_u16(zip, 0x0008);
    append_u16(zip, 0); // STORE
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u32(zip, 0);
    append_u32(zip, 0);
    append_u32(zip, 0);
    append_u16(zip, static_cast<std::uint16_t>(name.size()));
    append_u16(zip, 0);
    append_string(zip, name);
    append_string(zip, payload);

    // Data descriptor
    append_u32(zip, 0x08074b50u);
    append_u32(zip, crc);
    append_u32(zip, static_cast<std::uint32_t>(payload.size()));
    append_u32(zip, static_cast<std::uint32_t>(payload.size()));

    // Central directory: authoritative values
    const std::uint32_t cd_offset = static_cast<std::uint32_t>(zip.size());
    append_u32(zip, 0x02014b50u);
    append_u16(zip, 20);
    append_u16(zip, 20);
    append_u16(zip, 0x0008);
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u32(zip, crc);
    append_u32(zip, static_cast<std::uint32_t>(payload.size()));
    append_u32(zip, static_cast<std::uint32_t>(payload.size()));
    append_u16(zip, static_cast<std::uint16_t>(name.size()));
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u32(zip, 0);
    append_u32(zip, lfh);
    append_string(zip, name);

    const std::uint32_t cd_size =
        static_cast<std::uint32_t>(zip.size()) - cd_offset;

    // EOCD
    append_u32(zip, 0x06054b50u);
    append_u16(zip, 0);
    append_u16(zip, 0);
    append_u16(zip, 1);
    append_u16(zip, 1);
    append_u32(zip, cd_size);
    append_u32(zip, cd_offset);
    append_u16(zip, 0);

    zip::reader reader{std::span<const std::byte>{zip}};
    ASSERT_NO_THROW(reader.open());

    std::string out;
    const bool ok = reader.read_all(
        name,
        [&out](std::span<const std::byte> chunk)
        {
            out.append(
                reinterpret_cast<const char*>(chunk.data()),
                chunk.size());
        });

    ASSERT_TRUE(ok);
    EXPECT_EQ(out, payload);
}

TEST(ZipArchive, EocdLikeRecordInCommentDoesNotHideRealDirectory)
{
    auto zip = build_test_archive();

    // Fake EOCD inside the comment: signature is present, but its
    // comment_len field does not account for the rest of the file, so it
    // is skipped during the EOCD search.
    std::vector<std::byte> fake_eocd;
    append_u32(fake_eocd, 0x06054b50u);
    for (int i = 0; i < 16; ++i)
        fake_eocd.push_back(std::byte{0});
    append_u16(fake_eocd, 0);

    std::string comment = "XX";
    for (auto b : fake_eocd)
        comment.push_back(static_cast<char>(b));
    comment += "YY";

    zip = with_comment(zip, comment);

    zip::span_source source{std::span<const std::byte>{zip}};
    zip::archive<zip::span_source> arch{source};
    ASSERT_NO_THROW(arch.open());
    EXPECT_EQ(arch.entry_count(), 2u);
}

// ---------------------------------------------------------------------------
// directory_cursor: reentrancy and direct-construction bounds
// ---------------------------------------------------------------------------

TEST(ZipDirectoryCursor, RejectsReentrantNext)
{
    auto bytes = build_test_archive();
    zip::span_source source{std::span<const std::byte>{bytes}};
    zip::archive<zip::span_source> arch{source};
    arch.open();

    auto cursor = arch.entries();

    df0::stream::step_result nested_result =
        df0::stream::step_result::progress;
    bool nested_checked = false;
    int receiver_calls = 0;

    for (;;)
    {
        auto result = cursor.next([&](const zip::entry_info&)
        {
            ++receiver_calls;
            if (!nested_checked)
            {
                nested_checked = true;
                // Calling cursor.next() from inside the receiver must be
                // rejected without mutating the outer cursor's state.
                nested_result = cursor.next(
                    [](const zip::entry_info&) {});
            }
        });

        if (result == df0::stream::step_result::progress)
            continue;

        if (result == df0::stream::step_result::done)
            break;

        FAIL() << "Outer cursor failed after nested call";
    }

    EXPECT_TRUE(nested_checked);
    EXPECT_EQ(nested_result, df0::stream::step_result::error);
    // Outer traversal still advanced through both entries normally.
    EXPECT_EQ(receiver_calls, 2);
}

TEST(ZipDirectoryCursor, RejectsInvalidDirectConstructionBounds)
{
    auto bytes = build_test_archive();
    zip::span_source source{std::span<const std::byte>{bytes}};

    // central_dir_size = 1 is far too small for any CD record, but
    // entry_count = 1 promises one entry. next() must reject this with a
    // typed step_result::error instead of reading out of bounds.
    df0::zip::native::inlined::directory_cursor<zip::span_source> cursor{
        source, 0, 1, 1};

    auto result = cursor.next([](const zip::entry_info&) {});
    EXPECT_EQ(result, df0::stream::step_result::error);
}

// ---------------------------------------------------------------------------
// Legacy zip::reader: DEFLATE entries through read_filled / read_all
// ---------------------------------------------------------------------------

TEST(ZipReader, ReadFilledDeflateChunks)
{
    std::string payload;
    for (int i = 0; i < 2048; ++i)
        payload.push_back(static_cast<char>('A' + (i % 26)));

    auto bytes = build_deflate_only_archive(payload);
    zip::reader reader{std::span<const std::byte>{bytes}};
    ASSERT_NO_THROW(reader.open());

    std::array<std::byte, 512> buf{};
    std::string collected;

    for (;;)
    {
        std::size_t n = 0;
        ASSERT_TRUE(reader.read_filled("large_deflate.bin", buf, n));
        if (n == 0)
            break;
        EXPECT_LE(n, buf.size());
        collected.append(
            reinterpret_cast<const char*>(buf.data()),
            n);
    }

    ASSERT_EQ(collected.size(), payload.size());
    EXPECT_EQ(collected, payload);
}

TEST(ZipReader, ReadAllDeflateLargerThanStackBuffer)
{
    std::string payload;
    for (int i = 0; i < 2048; ++i)
        payload.push_back(static_cast<char>('A' + (i % 26)));

    auto bytes = build_deflate_only_archive(payload);
    zip::reader reader{std::span<const std::byte>{bytes}};
    ASSERT_NO_THROW(reader.open());

    std::string result;
    const bool ok = reader.read_all(
        "large_deflate.bin",
        [&result](std::span<const std::byte> chunk)
        {
            result.append(
                reinterpret_cast<const char*>(chunk.data()),
                chunk.size());
        });

    ASSERT_TRUE(ok);
    ASSERT_EQ(result.size(), payload.size());
    EXPECT_EQ(result, payload);
}

TEST(ZipReader, ReadAllWithBadDeflateCrcFails)
{
    std::string payload = "hello bad deflate crc";

    auto zip = build_deflate_only_archive(payload);

    const std::size_t eocd_pos = zip.size() - 22;
    const std::uint32_t cd_offset =
        zip::read_u32_le(zip.data() + eocd_pos + 16);

    // CD entry CRC field is at offset 16 within the central-directory record.
    set_u32(zip, cd_offset + 16, 0xDEADBEEFu);

    zip::reader reader{std::span<const std::byte>{zip}};
    ASSERT_NO_THROW(reader.open());

    std::string result;
    const bool ok = reader.read_all(
        "large_deflate.bin",
        [&result](std::span<const std::byte> chunk)
        {
            result.append(
                reinterpret_cast<const char*>(chunk.data()),
                chunk.size());
        });

    EXPECT_FALSE(ok);
}

// ---------------------------------------------------------------------------
// entry_reader: bounds, method, and offset validation
// ---------------------------------------------------------------------------

namespace
{

// Helper to locate a specific entry's metadata in a fixture. Used by tests
// below to avoid repeating the enumeration boilerplate.
template<typename Predicate>
zip::entry_info find_entry(zip::span_source& source, Predicate&& pred)
{
    zip::archive<zip::span_source> arch{source};
    arch.open();

    zip::entry_info found{};
    bool have = false;

    auto entries = arch.entries();
    for (;;)
    {
        auto r = entries.next([&](const zip::entry_info& info)
        {
            if (!have && pred(info))
            {
                found = info;
                have = true;
            }
        });

        if (r == df0::stream::step_result::done)
            break;
        if (r == df0::stream::step_result::error)
            throw std::runtime_error("ZIP directory cursor reported an error");
    }

    if (!have)
        throw std::runtime_error("Fixture entry not found");

    // The file_name view is invalidated by the source's next read.
    found.file_name = {};
    return found;
}

} // namespace

TEST(ZipArchive, StoreEntryReaderRejectsOutOfRangeLocalHeaderOffset)
{
    auto zip = build_test_archive();
    zip::span_source source{std::span<const std::byte>{zip}};

    auto info = find_entry(source, [](const zip::entry_info& e)
    {
        return e.file_name == "store.txt";
    });

    info.local_header_offset = zip.size() + 1000000;

    EXPECT_THROW(
        (zip::store::entry_reader<zip::span_source>{source, info}),
        df0::errors::base);
}

TEST(ZipArchive, DeflateEntryReaderRejectsOutOfRangeLocalHeaderOffset)
{
    auto zip = build_test_archive();
    zip::span_source source{std::span<const std::byte>{zip}};

    auto info = find_entry(source, [](const zip::entry_info& e)
    {
        return e.file_name == "deflate.txt";
    });

    info.local_header_offset = zip.size() + 1000000;

    ::df0::deflate::decoder decoder;
    EXPECT_THROW(
        (zip::deflate::entry_reader<
            zip::span_source,
            ::df0::deflate::decoder>{source, info, decoder}),
        df0::errors::base);
}

TEST(ZipArchive, StoreEntryReaderRejectsUnsupportedCompressionMethod)
{
    auto zip = build_test_archive();
    zip::span_source source{std::span<const std::byte>{zip}};

    auto info = find_entry(source, [](const zip::entry_info& e)
    {
        return e.file_name == "store.txt";
    });

    // 9 is the DEFLATE64-like marker; store::entry_reader only accepts 0.
    info.compression_method = 9;

    EXPECT_THROW(
        (zip::store::entry_reader<zip::span_source>{source, info}),
        df0::errors::base);
}

TEST(ZipArchive, DeflateEntryReaderRejectsUnsupportedCompressionMethod)
{
    auto zip = build_test_archive();
    zip::span_source source{std::span<const std::byte>{zip}};

    auto info = find_entry(source, [](const zip::entry_info& e)
    {
        return e.file_name == "deflate.txt";
    });

    // 1 is "shrunk"; deflate::entry_reader only accepts 8.
    info.compression_method = 1;

    ::df0::deflate::decoder decoder;
    EXPECT_THROW(
        (zip::deflate::entry_reader<
            zip::span_source,
            ::df0::deflate::decoder>{source, info, decoder}),
        df0::errors::base);
}

TEST(ZipArchive, StoreEntryReaderRejectsTruncatedLocalHeader)
{
    auto zip = build_test_archive();
    zip::span_source source{std::span<const std::byte>{zip}};

    auto info = find_entry(source, [](const zip::entry_info& e)
    {
        return e.file_name == "store.txt";
    });

    // Only 20 bytes remain after this offset, so the 30-byte LFH cannot be
    // read. Sizes are left intact so the bounds check that fires is the
    // truncated-local-header one.
    info.local_header_offset = zip.size() - 20;

    EXPECT_THROW(
        (zip::store::entry_reader<zip::span_source>{source, info}),
        df0::errors::base);
}

TEST(ZipArchive, DeflateEntryReaderRejectsTruncatedLocalHeader)
{
    auto zip = build_test_archive();
    zip::span_source source{std::span<const std::byte>{zip}};

    auto info = find_entry(source, [](const zip::entry_info& e)
    {
        return e.file_name == "deflate.txt";
    });

    info.local_header_offset = zip.size() - 20;

    ::df0::deflate::decoder decoder;
    EXPECT_THROW(
        (zip::deflate::entry_reader<
            zip::span_source,
            ::df0::deflate::decoder>{source, info, decoder}),
        df0::errors::base);
}

TEST(ZipArchive, StoreEntryReaderRejectsPayloadPastEndOfSource)
{
    auto zip = build_test_archive();
    zip::span_source source{std::span<const std::byte>{zip}};

    auto info = find_entry(source, [](const zip::entry_info& e)
    {
        return e.file_name == "store.txt";
    });

    // Keep compressed == uncompressed so the size-consistency check passes
    // and the payload bounds check is what fires.
    const std::uint64_t too_large = zip.size() + 1000;
    info.compressed_size = too_large;
    info.uncompressed_size = too_large;

    EXPECT_THROW(
        (zip::store::entry_reader<zip::span_source>{source, info}),
        df0::errors::base);
}

TEST(ZipArchive, DeflateEntryReaderRejectsPayloadPastEndOfSource)
{
    auto zip = build_test_archive();
    zip::span_source source{std::span<const std::byte>{zip}};

    auto info = find_entry(source, [](const zip::entry_info& e)
    {
        return e.file_name == "deflate.txt";
    });

    info.compressed_size = zip.size() + 1000;

    ::df0::deflate::decoder decoder;
    EXPECT_THROW(
        (zip::deflate::entry_reader<
            zip::span_source,
            ::df0::deflate::decoder>{source, info, decoder}),
        df0::errors::base);
}

TEST(ZipArchive, SpeculativeDirectoryInCommentDoesNotHideRealEocd)
{
    auto zip = build_test_archive();

    // Fake EOCD with a valid signature but an unsupported split/multi-disk
    // field. Its comment_len does not account for the rest of the file,
    // so it is skipped before any disk-field validation; the real EOCD is
    // then found and accepted.
    std::vector<std::byte> fake_eocd;
    append_u32(fake_eocd, 0x06054b50u);
    append_u16(fake_eocd, 1); // this disk (unsupported)
    append_u16(fake_eocd, 1); // disk with CD (unsupported)
    append_u16(fake_eocd, 0);
    append_u16(fake_eocd, 0);
    append_u32(fake_eocd, 0);
    append_u32(fake_eocd, 0);
    append_u16(fake_eocd, 0);

    std::string comment = "AA";
    for (auto b : fake_eocd)
        comment.push_back(static_cast<char>(b));
    comment += "BB";

    zip = with_comment(zip, comment);

    zip::span_source source{std::span<const std::byte>{zip}};
    zip::archive<zip::span_source> arch{source};
    ASSERT_NO_THROW(arch.open());
    EXPECT_EQ(arch.entry_count(), 2u);
}
