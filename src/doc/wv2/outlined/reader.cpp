/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "reader.hpp"

#include "error_tags.h"
#include "make_error.h"
#include "named.h"
#include "nested_exception.h"
#include "ole_storage.hpp"
#include "ole_stream_reader.hpp"
#include "oshared.h"
#include "throw_if.h"

#include "audit/auditor_ref.hpp"
#include "unicode_conversion.h"

#include "wv2/src/fields.h"
#include "wv2/src/handlers.h"
#include "wv2/src/olestorage.h"
#include "wv2/src/olestream.h"
#include "wv2/src/paragraphproperties.h"
#include "wv2/src/parser.h"
#include "wv2/src/parser9x.h"
#include "wv2/src/parserfactory.h"
#include "wv2/src/word_helper.h"
#include "wv2/src/ustring.h"
#include "wv2/src/word97_generated.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <list>
#include <memory>
#include <mutex>
#include <stack>
#include <string>
#include <string_view>
#include <vector>

namespace df0::doc::wv2::outlined
{

namespace
{

using namespace wvWare;

inline std::string ustring_to_string(const UString& s)
{
    const UChar* src = s.data();
    int length = s.length();
    std::string r;
    int index = 0;

    while (index < length)
    {
        unsigned int ch = src[index++].unicode();
        if (utf16_unichar_has_4_bytes(ch) && index < length)
            ch = (ch << 16) + src[index++].unicode();
        if (ch != 0)
            r += unichar_to_utf8(ch);
    }

    return r;
}

std::mutex& parser_factory_mutex()
{
    static std::mutex m;
    return m;
}

struct comment
{
    std::uint32_t fc;
    std::string text;
    std::string author;
};

void cp_to_stream_offset(
    const wvWare::Parser* parser,
    U32 cp,
    U32& stream_offset,
    bool* unicode_detected = nullptr)
{
    const Parser9x* parser9 = dynamic_cast<const Parser9x*>(parser);
    throw_if (parser9 == NULL, "This is not a 9x parser.", errors::program_logic{});
    U32 piece = 0;
    U32 offset = cp;
    throw_if (parser9->pieceTable() == nullptr, "No pieces table found.", errors::uninterpretable_data{});
    PLCFIterator<Word97::PCD> it( *parser9->pieceTable() );
    for ( ; it.current(); ++it, ++piece ) {
        if ( it.currentLim() > cp && it.currentStart() <= cp )
            break;
        offset -= it.currentRun();
    }
    PLCFIterator<Word97::PCD> it2(parser9->pieceTable()->at( piece ) );
    throw_if (!it2.current(), "Specified piece not found.", errors::uninterpretable_data{});
    U32 piece_fc = it2.current()->fc;
    bool unicode;
    U32 real_fc = piece_fc;
    parser9->calculateRealFC(real_fc, unicode);
    U32 final_stream_offset = real_fc + (unicode ? offset * 2 : offset);
    stream_offset = final_stream_offset;
    if (unicode_detected != nullptr)
        *unicode_detected = unicode;
}

void parse_comments(
    const wvWare::Parser* parser,
    std::vector<comment>& comments,
    reader::event_sink& sink)
{
    try
    {
        if (parser->fib().lcbPlcfandTxt == 0)
            return;

        U32 atn_part_cp = parser->fib().ccpText + parser->fib().ccpFtn + parser->fib().ccpHdd + parser->fib().ccpMcr;
        std::unique_ptr<OLEStreamReader> reader_stream { parser->storage()->createStreamReader("WordDocument") };
        throw_if (!reader_stream, "Error opening WordDocument stream.", errors::uninterpretable_data{});
        const Parser9x* parser9 = dynamic_cast<const Parser9x*>(parser);
        std::unique_ptr<OLEStreamReader> table_reader { parser->storage()->createStreamReader(parser9->tableStream()) };
        throw_if (!table_reader, "Error opening table stream.", errors::uninterpretable_data{});

        U32 annotation_txts_offset = parser->fib().fcPlcfandTxt;
        table_reader->seek(annotation_txts_offset);
        U32 annotation_begin_cp = table_reader->readU32();
        std::vector<std::string> annotations;
        for (;;)
        {
            U32 annotation_end_cp = table_reader->readU32();
            U32 stream_begin_offset;
            bool unicode;
            try
            {
                cp_to_stream_offset(parser, atn_part_cp + annotation_begin_cp, stream_begin_offset, &unicode);
            }
            catch (const std::exception&)
            {
                std::throw_with_nested(make_error("Converting annotation start position to stream offset failed.", errors::uninterpretable_data{}));
            }
            U32 stream_end_offset;
            try
            {
                cp_to_stream_offset(parser, atn_part_cp + annotation_end_cp, stream_end_offset);
            }
            catch (const std::exception&)
            {
                std::throw_with_nested(make_error("Converting annotation end position to stream offset failed.", errors::uninterpretable_data{}));
            }
            reader_stream->seek(stream_begin_offset);
            U8 annotation_mark = reader_stream->readU8();
            throw_if (annotation_mark != 0x05, "Incorrect annotation mark.", errors::uninterpretable_data{});
            std::string annotation;
            while (reader_stream->tell() < stream_end_offset - 1)
            {
                // warning TODO: Unicode support in comments
                if (unicode)
                    reader_stream->seek(1, SEEK_CUR);
                S8 ch = reader_stream->readS8();
                if (ch >= 32 || (ch >= 8 && ch <= 13))
                {
                    if (ch == '\r')
                        annotation += "\n";
                    else
                        annotation += ch;
                }
            }
            annotations.push_back(annotation);
            if (annotation_end_cp >= parser->fib().ccpAtn - 1)
                break;
            annotation_begin_cp = annotation_end_cp;
        }

        U32 annotation_owners_offset = parser->fib().fcGrpXstAtnOwners;
        U32 annotation_owners_len = parser->fib().lcbGrpXstAtnOwners;
        table_reader->seek(annotation_owners_offset);
        std::vector<std::string> owners;
        for (int total_len = 0; total_len < static_cast<int>(annotation_owners_len);)
        {
            U16 len = table_reader->readU16();
            total_len += 2;
            std::string owner;
            if (len * 2 + total_len > static_cast<int>(annotation_owners_len))
            {
                sink.on_non_fatal_error(make_error_ptr("Something is wrong with XST table. Authors of comments could not be parsed."));
                owners.clear();
                break;
            }
            for (int i = 0; i < len; i++)
            {
                S16 ch = table_reader->readS16();
                owner += (char)ch;
                total_len += 2;
            }
            owners.push_back(owner);
        }

        U32 annotation_refs_offset = parser->fib().fcPlcfandRef;
        table_reader->seek(annotation_refs_offset);
        for (int i = 0;; i++)
        {
            U32 annotation_ref_cp = table_reader->readU32();
            if (annotation_ref_cp >= parser->fib().ccpText)
                break;
            U32 stream_offset;
            try
            {
                cp_to_stream_offset(parser, annotation_ref_cp, stream_offset);
            }
            catch (const std::exception&)
            {
                std::throw_with_nested(make_error("Converting annotation reference position to stream offset failed.", errors::uninterpretable_data{}));
            }
            if (i < static_cast<int>(annotations.size()))
            {
                comment c;
                c.fc = static_cast<std::uint32_t>(stream_offset);
                c.text = annotations[i];
                comments.push_back(c);
            }
        }
        table_reader->seek(annotation_refs_offset + 4 * (comments.size() + 1));
        for (size_t i = 0; i < comments.size(); i++)
        {
            Word97::ATRD atrd(table_reader.get());
            if (atrd.ibst < owners.size())
                comments[i].author = owners[atrd.ibst];
        }
    }
    catch (std::bad_alloc&)
    {
        throw;
    }
}

class text_handler : public wvWare::TextHandler
{
public:
    text_handler(
        reader::event_sink& sink,
        const wvWare::Parser* parser)
        : m_sink(&sink),
          m_parser(parser)
    {
    }

    void sectionStart(SharedPtr<const Word97::SEP> /*sep*/) override
    {
        m_sink->on_section_start();
    }

    void sectionEnd() override
    {
        m_sink->on_section_end();
    }

    void pageBreak() override
    {
        m_sink->on_page_break();
    }

    void paragraphStart(SharedPtr<const ParagraphProperties> /*paragraphProperties*/) override
    {
        const bool has_fc = !((Parser9x*)m_parser)->currentParagraph()->empty();
        const std::uint32_t fc = has_fc
            ? static_cast<std::uint32_t>(
                  ((Parser9x*)m_parser)->currentParagraph()->back().m_startFC)
            : 0;

        m_sink->on_paragraph_start(has_fc, fc);
    }

    void paragraphEnd() override
    {
        const bool has_fc = !((Parser9x*)m_parser)->currentParagraph()->empty();
        const std::uint32_t fc = has_fc
            ? static_cast<std::uint32_t>(
                  ((Parser9x*)m_parser)->currentParagraph()->back().m_startFC)
            : 0;

        m_sink->on_paragraph_end(has_fc, fc);
    }

    void runOfText (const UString &text, SharedPtr< const Word97::CHP > /*chp*/) override
    {
        std::string t = ustring_to_string(text);
        std::replace(t.begin(), t.end(), '\x0b', '\n');
        m_sink->on_text(t);
    }

    void specialCharacter(SpecialCharacter /*character*/,
        SharedPtr<const Word97::CHP> /*chp*/) override
    {
    }

    void footnoteFound (FootnoteData::Type /*type*/, UChar /*character*/,
        SharedPtr<const Word97::CHP> /*chp*/,
        const FootnoteFunctor & /*parseFootnote*/) override
    {
    }

    void footnoteAutoNumber(SharedPtr<const Word97::CHP> /*chp*/) override
    {
    }

    void fieldStart(const FLD *fld, SharedPtr<const Word97::CHP> /*chp*/) override
    {
        m_sink->on_field_start(static_cast<int>(fld->flt));
    }

    void fieldSeparator(const FLD* /*fld*/, SharedPtr<const Word97::CHP> /*chp*/) override
    {
        m_sink->on_field_separator();
    }

    void fieldEnd(const FLD* /*fld*/, SharedPtr<const Word97::CHP> /*chp*/) override
    {
        m_sink->on_field_end();
    }

    void endOfDocument() override
    {
    }

private:
    reader::event_sink* m_sink;
    const wvWare::Parser* m_parser;
};

class table_handler : public wvWare::TableHandler
{
public:
    table_handler(reader::event_sink& sink)
        : m_sink(&sink)
    {
    }

    void tableRowStart(SharedPtr<const Word97::TAP> /*tap*/) override
    {
        m_sink->on_table_row_start();
    }

    void tableRowEnd() override
    {
        m_sink->on_table_row_end();
    }

    void tableCellStart() override
    {
        m_sink->on_table_cell_start();
    }

    void tableCellEnd() override
    {
        m_sink->on_table_cell_end();
    }

private:
    reader::event_sink* m_sink;
};

class subdocument_handler : public wvWare::SubDocumentHandler
{
public:
    subdocument_handler(reader::event_sink& sink)
        : m_sink(&sink)
    {
    }

    void headerStart(HeaderData::Type type) override
    {
        switch (type)
        {
            case HeaderData::HeaderOdd:
                m_sink->on_header_start(reader::header_footer_type::header_odd);
                break;
            case HeaderData::HeaderEven:
                m_sink->on_header_start(reader::header_footer_type::header_even);
                break;
            case HeaderData::HeaderFirst:
                m_sink->on_header_start(reader::header_footer_type::header_first);
                break;
            case HeaderData::FooterOdd:
                m_sink->on_header_start(reader::header_footer_type::footer_odd);
                break;
            case HeaderData::FooterEven:
                m_sink->on_header_start(reader::header_footer_type::footer_even);
                break;
            case HeaderData::FooterFirst:
                m_sink->on_header_start(reader::header_footer_type::footer_first);
                break;
            default:
                break;
        }
    }

    void headerEnd() override
    {
        m_sink->on_header_end();
    }

private:
    reader::event_sink* m_sink;
};

class wv2_ole_storage_adapter final : public wvWare::OLEStorage
{
public:
    explicit wv2_ole_storage_adapter(ole_storage& storage)
        : m_storage(storage)
    {}

    bool isValid() const override { return m_storage.isValid(); }

    bool open(wvWare::OLEStorage::Mode mode) override
    {
        return mode == wvWare::OLEStorage::ReadOnly;
    }

    void close() override {}

    std::string name() const override { return m_storage.name(); }

    std::string getLastError() { return m_storage.getLastError(); }

    wvWare::OLEStreamReader* createStreamReader(
        const std::string& stream_path) override;

    bool readDirectFromBuffer(unsigned char*, int, int) override
    {
        return false;
    }

private:
    void streamDestroyed(wvWare::OLEStream*) override {}

    ole_storage& m_storage;
};

class wv2_ole_stream_reader_adapter final : public wvWare::OLEStreamReader
{
public:
    explicit wv2_ole_stream_reader_adapter(
        std::unique_ptr<ole_stream_reader> reader)
        : m_reader(std::move(reader))
    {}

    bool isValid() const override { return m_reader->isValid(); }
    int tell() const override { return m_reader->tell(); }
    size_t size() const override { return m_reader->size(); }

    bool seek(int offset, int whence = SEEK_SET) override
    {
        return m_reader->seek(offset, whence);
    }

    wvWare::U8 readU8() override { return m_reader->readU8(); }
    bool readU8(wvWare::U8& data) override
    {
        uint8_t v = 0;
        if (!m_reader->readU8(v))
            return false;
        data = v;
        return true;
    }

    wvWare::S8 readS8() override { return m_reader->readS8(); }
    bool readS8(wvWare::S8& data) override
    {
        int8_t v = 0;
        if (!m_reader->readS8(v))
            return false;
        data = static_cast<wvWare::S8>(v);
        return true;
    }

    wvWare::U16 readU16() override { return m_reader->readU16(); }
    bool readU16(wvWare::U16& data) override
    {
        uint16_t v = 0;
        if (!m_reader->readU16(v))
            return false;
        data = v;
        return true;
    }

    wvWare::S16 readS16() override { return m_reader->readS16(); }
    bool readS16(wvWare::S16& data) override
    {
        int16_t v = 0;
        if (!m_reader->readS16(v))
            return false;
        data = static_cast<wvWare::S16>(v);
        return true;
    }

    wvWare::U32 readU32() override { return m_reader->readU32(); }
    bool readU32(wvWare::U32& data) override
    {
        uint32_t v = 0;
        if (!m_reader->readU32(v))
            return false;
        data = v;
        return true;
    }

    wvWare::S32 readS32() override { return m_reader->readS32(); }
    bool readS32(wvWare::S32& data) override
    {
        int32_t v = 0;
        if (!m_reader->readS32(v))
            return false;
        data = static_cast<wvWare::S32>(v);
        return true;
    }

    bool read(wvWare::U8* buffer, size_t length) override
    {
        return m_reader->read(reinterpret_cast<uint8_t*>(buffer), length);
    }

private:
    std::unique_ptr<ole_stream_reader> m_reader;
};

wvWare::OLEStreamReader* wv2_ole_storage_adapter::createStreamReader(
    const std::string& stream_path)
{
    auto raw_reader = m_storage.createStreamReader(stream_path);
    if (!raw_reader)
        return nullptr;
    return new wv2_ole_stream_reader_adapter(std::move(raw_reader));
}

} // anonymous namespace

class reader::impl
{
public:
    explicit impl(const data_source& data)
        : m_storage(data.span())
    {
        if (!m_storage.isValid())
        {
            m_storage_error = m_storage.getLastError();
            return;
        }
        try
        {
            parse_oshared_summary_info(
                m_storage,
                m_metadata,
                [this](std::exception_ptr e) { m_metadata_errors.push_back(e); },
                audit::auditor_ref<audit::null_auditor>{});
        }
        catch (...)
        {
            m_metadata_errors.push_back(std::current_exception());
        }
    }

    attributes::metadata metadata() const
    {
        if (!m_storage_error.empty())
            throw make_error(m_storage_error, errors::uninterpretable_data{});
        return m_metadata;
    }

    void parse(event_sink& sink)
    {
        if (!m_storage_error.empty())
            throw make_error(m_storage_error, errors::uninterpretable_data{});

        for (auto& e : m_metadata_errors)
            sink.on_non_fatal_error(e);
        m_metadata_errors.clear();

        extract_embedded_workbooks(sink);

        SharedPtr<wvWare::Parser> parser;
        {
            std::lock_guard<std::mutex> lock{parser_factory_mutex()};
            parser = ParserFactory::createParser(
                new wv2_ole_storage_adapter(m_storage));
        }
        throw_if(!parser, "Error while creating parser");
        if (!parser->isOk())
        {
            throw_if(parser->fib().fEncrypted, errors::file_encrypted{});
            throw make_error("Error while creating parser", errors::uninterpretable_data{});
        }

        std::vector<comment> comments;
        try
        {
            parse_comments(parser.get(), comments, sink);
        }
        catch (const std::exception&)
        {
            sink.on_non_fatal_error(
                errors::make_nested_ptr(
                    std::current_exception(),
                    make_error("Parsing comments failed.")));
            comments.clear();
        }

        for (auto& c : comments)
            sink.on_comment_found(c.fc, std::move(c.author), std::move(c.text));

        text_handler th{
            sink,
            parser.get()
        };
        parser->setTextHandler(&th);

        table_handler tah{sink};
        parser->setTableHandler(&tah);

        subdocument_handler sh{sink};
        parser->setSubDocumentHandler(&sh);

        bool res = parser->parse();
        throw_if(!res, "parse() failed", errors::uninterpretable_data{});
        sink.on_end_of_document();
    }

private:
    void extract_embedded_workbooks(event_sink& sink)
    {
        if (!m_storage.enterDirectory("ObjectPool"))
            return;

        struct directory_guard
        {
            ole_storage& storage;
            ~directory_guard() { storage.leaveDirectory(); }
        } guard{m_storage};

        std::vector<std::string> obj_list;
        throw_if(
            !m_storage.getStreamsAndStoragesList(obj_list),
            m_storage.getLastError(),
            errors::uninterpretable_data{});

        for (const auto& object_name : obj_list)
        {
            if (!m_storage.enterDirectory(object_name))
                continue;

            std::vector<std::string> inner_list;
            if (!m_storage.getStreamsAndStoragesList(inner_list))
            {
                m_storage.leaveDirectory();
                continue;
            }

            if (std::find(inner_list.begin(), inner_list.end(), "Workbook") == inner_list.end())
            {
                m_storage.leaveDirectory();
                continue;
            }

            auto stream_reader = m_storage.createStreamReader("Workbook");
            if (!stream_reader)
            {
                m_storage.leaveDirectory();
                continue;
            }

            std::vector<std::byte> bytes(stream_reader->size());
            throw_if(
                !stream_reader->read(reinterpret_cast<uint8_t*>(bytes.data()), bytes.size()),
                stream_reader->getLastError(),
                errors::uninterpretable_data{});

            m_storage.leaveDirectory();

            sink.on_embedded_workbook(object_name, bytes);
        }
    }

    ole_storage m_storage;
    std::string m_storage_error;
    attributes::metadata m_metadata;
    std::vector<std::exception_ptr> m_metadata_errors;
};

reader::reader(const data_source& data)
    : m_impl(std::make_unique<impl>(data))
{
}

reader::~reader() = default;

attributes::metadata reader::metadata() const
{
    return m_impl->metadata();
}

void reader::parse(event_sink& sink)
{
    m_impl->parse(sink);
}

} // namespace df0::doc::wv2::outlined
