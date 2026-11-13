/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#include "wv2_wrapper.hpp"

#include "document_elements.h"
#include "error_tags.h"
#include "make_error.h"
#include "named.h"
#include "nested_exception.h"
#include "oshared.h"
#include "throw_if.h"
#include "xls_parser.h"

#include "audit/auditor_ref.hpp"
#include "detail/thread_safe_ole_storage.h"
#include "detail/thread_safe_ole_stream_reader.h"
#include "detail/ustring_conversions.h"
#include "serialization_data_source.h" // IWYU pragma: keep
#include "serialization_message.h" // IWYU pragma: keep

#include "wv2/src/fields.h"
#include "wv2/src/handlers.h"
#include "wv2/src/paragraphproperties.h"
#include "wv2/src/parser.h"
#include "wv2/src/parser9x.h"
#include "wv2/src/parserfactory.h"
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

namespace df0
{

namespace detail
{

namespace
{

using namespace wvWare;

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
    wv2_wrapper::event_sink& sink)
{
    try
    {
        if (parser->fib().lcbPlcfandTxt == 0)
            return;

        U32 atn_part_cp = parser->fib().ccpText + parser->fib().ccpFtn + parser->fib().ccpHdd + parser->fib().ccpMcr;
        std::unique_ptr<OLEStreamReader> reader { parser->storage()->createStreamReader("WordDocument") };
        throw_if (!reader, "Error opening WordDocument stream.", errors::uninterpretable_data{});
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
            reader->seek(stream_begin_offset);
            U8 annotation_mark = reader->readU8();
            throw_if (annotation_mark != 0x05, "Incorrect annotation mark.", errors::uninterpretable_data{});
            std::string annotation;
            while (reader->tell() < stream_end_offset - 1)
            {
                // warning TODO: Unicode support in comments
                if (unicode)
                    reader->seek(1, SEEK_CUR);
                S8 ch = reader->readS8();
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
        wv2_wrapper::event_sink& sink,
        const wvWare::Parser* parser,
        std::vector<std::string>* obj_texts,
        size_t* obj_texts_index)
        : m_sink(&sink),
          m_parser(parser),
          m_obj_texts(obj_texts),
          m_obj_texts_index(obj_texts_index)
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

        if (fld->flt == wv2_wrapper::field_embed)
        {
            if (*m_obj_texts_index >= m_obj_texts->size())
            {
                m_sink->on_non_fatal_error(
                    make_error_ptr("Unexpected OLE object reference."));
            }
            else
            {
                std::string obj_text = (*m_obj_texts)[*m_obj_texts_index];
                ++(*m_obj_texts_index);
                std::replace(obj_text.begin(), obj_text.end(), '\x0b', '\n');
                m_sink->on_embedded_object_text(obj_text);
            }
        }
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
    wv2_wrapper::event_sink* m_sink;
    const wvWare::Parser* m_parser;
    std::vector<std::string>* m_obj_texts;
    size_t* m_obj_texts_index;
};

class table_handler : public wvWare::TableHandler
{
public:
    table_handler(wv2_wrapper::event_sink& sink)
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
    wv2_wrapper::event_sink* m_sink;
};

class subdocument_handler : public wvWare::SubDocumentHandler
{
public:
    subdocument_handler(wv2_wrapper::event_sink& sink)
        : m_sink(&sink)
    {
    }

    void headerStart(HeaderData::Type type) override
    {
        switch (type)
        {
            case HeaderData::HeaderOdd:
                m_sink->on_header_start(wv2_wrapper::header_footer_type::header_odd);
                break;
            case HeaderData::HeaderEven:
                m_sink->on_header_start(wv2_wrapper::header_footer_type::header_even);
                break;
            case HeaderData::HeaderFirst:
                m_sink->on_header_start(wv2_wrapper::header_footer_type::header_first);
                break;
            case HeaderData::FooterOdd:
                m_sink->on_header_start(wv2_wrapper::header_footer_type::footer_odd);
                break;
            case HeaderData::FooterEven:
                m_sink->on_header_start(wv2_wrapper::header_footer_type::footer_even);
                break;
            case HeaderData::FooterFirst:
                m_sink->on_header_start(wv2_wrapper::header_footer_type::footer_first);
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
    wv2_wrapper::event_sink* m_sink;
};

} // anonymous namespace

class wv2_wrapper::impl
{
public:
    explicit impl(const data_source& data)
        : m_storage(std::make_unique<thread_safe_ole_storage>(data.span()))
    {
        if (!m_storage->isValid())
        {
            m_storage_error = m_storage->getLastError();
            return;
        }
        try
        {
            parse_oshared_summary_info(
                *m_storage,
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

        std::vector<std::string> obj_texts;
        extract_embedded_objects(sink, obj_texts);

        SharedPtr<wvWare::Parser> parser;
        {
            std::lock_guard<std::mutex> lock{parser_factory_mutex()};
            parser = ParserFactory::createParser(m_storage.release());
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

        size_t obj_texts_index = 0;

        text_handler th{
            sink,
            parser.get(),
            &obj_texts,
            &obj_texts_index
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
    void extract_embedded_objects(event_sink& sink, std::vector<std::string>& obj_texts)
    {
        if (!m_storage->enterDirectory("ObjectPool"))
            return;

        struct directory_guard
        {
            thread_safe_ole_storage& storage;
            ~directory_guard() { storage.leaveDirectory(); }
        } guard{*m_storage};

        std::vector<std::string> obj_list;
        throw_if(!m_storage->getStreamsAndStoragesList(obj_list), m_storage->getLastError(), errors::uninterpretable_data{});

        for (size_t i = 0; i < obj_list.size(); ++i)
        {
            std::string obj_text;
            std::string current_dir = obj_list[i];
            if (m_storage->enterDirectory(obj_list[i]))
            {
                std::vector<std::string> inner_list;
                throw_if(!m_storage->getStreamsAndStoragesList(inner_list), m_storage->getLastError(), current_dir, errors::uninterpretable_data{});
                if (std::find(inner_list.begin(), inner_list.end(), "Workbook") != inner_list.end())
                {
                    try
                    {
                        xls_parser<audit::null_auditor> xls{audit::auditor_ref<audit::null_auditor>{}};
                        obj_text = xls.parse(*m_storage, make_sink_callbacks(sink));
                    }
                    catch (const std::exception&)
                    {
                        sink.on_non_fatal_error(errors::make_nested_ptr(std::current_exception(), make_error("Error while parsing embedded MS Excel workbook.")));
                    }
                }
                m_storage->leaveDirectory();
            }
            obj_texts.push_back(obj_text);
        }
    }

    static message_callbacks make_sink_callbacks(event_sink& sink)
    {
        return message_callbacks{
            [&sink](message_ptr m) -> continuation {
                if (m->is<std::exception_ptr>())
                    sink.on_non_fatal_error(m->get<std::exception_ptr>());
                return continuation::proceed;
            }
        };
    }

    std::unique_ptr<thread_safe_ole_storage> m_storage;
    std::string m_storage_error;
    attributes::metadata m_metadata;
    std::vector<std::exception_ptr> m_metadata_errors;
};

wv2_wrapper::wv2_wrapper(const data_source& data)
    : m_impl(std::make_unique<impl>(data))
{
}

wv2_wrapper::~wv2_wrapper() = default;

attributes::metadata wv2_wrapper::metadata() const
{
    return m_impl->metadata();
}

void wv2_wrapper::parse(event_sink& sink)
{
    m_impl->parse(sink);
}

} // namespace detail

} // namespace df0
