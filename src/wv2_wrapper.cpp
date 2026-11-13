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
#include "audit/stderr_redirection.hpp"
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

enum class table_state
{
    in_table,
    in_row,
    in_cell
};

struct current_header_footer
{
    bool in_header = false;
    bool in_footer = false;
};

// Constants are from the MS Word Binary File Format Specification.
enum field_type
{
    FLT_NONE = 0,
    FLT_FILLIN = 0x27,
    FLT_EMBED = 0x3A,
    FLT_HYPERLINK = 0x58
};

enum field_part
{
    FIELD_PART_NONE,
    FIELD_PART_PARAMS,
    FIELD_PART_VALUE
};

struct current_state
{
    std::stack<table_state> table_state;
    current_header_footer header_footer;
    std::list<std::string> obj_texts;
    std::list<std::string>::iterator obj_texts_iter;
    field_type field_type = FLT_NONE;
    field_part field_part = FIELD_PART_NONE;
    UString field_params;
    UString field_value;
};

struct comment
{
    int fc;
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
                c.fc = static_cast<int>(stream_offset);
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
        current_state* curr_state)
        : m_sink(&sink),
          m_parser(parser),
          m_curr_state(curr_state)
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
        if (!m_curr_state->table_state.empty())
        {
            if (m_curr_state->table_state.top() == table_state::in_table)
            {
                m_sink->on_table_end();
                m_curr_state->table_state.pop();
            }
            else if (m_curr_state->table_state.top() == table_state::in_row)
            {
                m_sink->on_table_cell_start();
                m_curr_state->table_state.push(table_state::in_cell);
            }
        }
        m_sink->on_paragraph_start();
        if (((Parser9x*)m_parser)->currentParagraph()->size() > 0)
        {
            if (m_comments_parsed)
            {
                for (size_t i = 0; i < m_comments.size(); i++)
                {
                    if (m_comments[i].fc >= m_prev_par_fc &&
                        m_comments[i].fc < ((Parser9x*)m_parser)->currentParagraph()->back().m_startFC)
                    {
                        std::string comment_text = m_comments[i].text;
                        std::replace(comment_text.begin(), comment_text.end(), '\x0b', '\n');
                        m_sink->on_comment(m_comments[i].author, comment_text);
                    }
                }
            }
            else
            {
                try
                {
                    parse_comments(m_parser, m_comments, *m_sink);
                }
                catch (std::exception&)
                {
                    m_sink->on_non_fatal_error(errors::make_nested_ptr(std::current_exception(), make_error("Parsing comments failed.")));
                    m_comments.clear();
                }
                m_comments_parsed = true;
            }
        }
    }

    void paragraphEnd() override
    {
        m_sink->on_paragraph_end();
        if (!((Parser9x*)m_parser)->currentParagraph()->empty())
            m_prev_par_fc = ((Parser9x*)m_parser)->currentParagraph()->back().m_startFC;
    }

    void runOfText (const UString &text, SharedPtr< const Word97::CHP > /*chp*/) override
    {
        if (m_curr_state->field_part == FIELD_PART_PARAMS)
            m_curr_state->field_params += text;
        else if (m_curr_state->field_part == FIELD_PART_VALUE)
            m_curr_state->field_value += text;
        else
        {
            std::string t = ustring_to_string(text);
            std::replace(t.begin(), t.end(), '\x0b', '\n');
            m_sink->on_text(t);
        }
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
        m_curr_state->field_type = (field_type)fld->flt;
        m_curr_state->field_part = FIELD_PART_PARAMS;
        switch (fld->flt)
        {
            case FLT_EMBED:
            {
                if (m_curr_state->obj_texts_iter == m_curr_state->obj_texts.end())
                    m_sink->on_non_fatal_error(make_error_ptr("Unexpected OLE object reference."));
                else
                {
                    std::string obj_text = *m_curr_state->obj_texts_iter;
                    std::replace(obj_text.begin(), obj_text.end(), '\x0b', '\n');
                    m_sink->on_embedded_object_text(obj_text);
                    m_curr_state->obj_texts_iter++;
                }
                break;
            }
            default:
                m_curr_state->field_params = "";
                m_curr_state->field_value = "";
        }
    }

    void fieldSeparator(const FLD* /*fld*/, SharedPtr<const Word97::CHP> /*chp*/) override
    {
        m_curr_state->field_part = FIELD_PART_VALUE;
    }

    void fieldEnd(const FLD* /*fld*/, SharedPtr<const Word97::CHP> /*chp*/) override
    {
        UString params = m_curr_state->field_params;
        int i = 0;
        while (i < params.length() && params[i] == ' ') i++;
        UString field_type;
        while (i < params.length() && params[i] != ' ')
        {
            field_type += UString(params[i]);
            i++;
        }
        while (i < params.length() && params[i] == ' ') i++;
        params = params.substr(i);
        UString res_text;
        switch (m_curr_state->field_type)
        {
            case FLT_FILLIN:
                res_text = params + UString(" ") + m_curr_state->field_value;
                break;
            case FLT_EMBED:
                break;
            case FLT_HYPERLINK:
                if (params[0] == '"')
                {
                    UString hyperlink_url;
                    for (i = 1; i < params.length() && params[i] != '"'; i++)
                        hyperlink_url += UString(params[i]);
                    m_sink->on_hyperlink(ustring_to_string(hyperlink_url), ustring_to_string(m_curr_state->field_value));
                }
                else
                    res_text = params + UString(" ") + m_curr_state->field_value;
                break;
            default:
                res_text = m_curr_state->field_value;
        }
        m_curr_state->field_type = FLT_NONE;
        m_curr_state->field_part = FIELD_PART_NONE;
        std::string t = ustring_to_string(res_text);
        std::replace(t.begin(), t.end(), '\x0b', '\n');
        m_sink->on_text(t);
    }

    void endOfDocument() override
    {
        if (m_comments_parsed)
        {
            for (size_t i = 0; i < m_comments.size(); i++)
            {
                if (m_comments[i].fc >= m_prev_par_fc)
                {
                    std::string comment_text = m_comments[i].text;
                    std::replace(comment_text.begin(), comment_text.end(), '\x0b', '\n');
                    m_sink->on_comment(m_comments[i].author, comment_text);
                }
            }
        }
    }

private:
    wv2_wrapper::event_sink* m_sink;
    const wvWare::Parser* m_parser;
    current_state* m_curr_state;
    bool m_comments_parsed = false;
    std::vector<comment> m_comments;
    U32 m_prev_par_fc = 0;
};

class table_handler : public wvWare::TableHandler
{
public:
    table_handler(wv2_wrapper::event_sink& sink, current_state& current_state)
        : m_sink(&sink),
          m_current_state(current_state)
    {
    }

    void tableRowStart(SharedPtr<const Word97::TAP> /*tap*/) override
    {
        if (m_current_state.table_state.empty() || m_current_state.table_state.top() == table_state::in_cell)
        {
            m_sink->on_table_start();
            m_current_state.table_state.push(table_state::in_table);
        }
        throw_if (m_current_state.table_state.top() != table_state::in_table, errors::uninterpretable_data{});
        m_sink->on_table_row_start();
        m_current_state.table_state.push(table_state::in_row);
    }

    void tableRowEnd() override
    {
        throw_if (m_current_state.table_state.empty(), errors::uninterpretable_data{});
        if (m_current_state.table_state.top() == table_state::in_cell)
        {
            m_sink->on_table_cell_end();
            m_current_state.table_state.pop();
        }
        throw_if (m_current_state.table_state.empty() || m_current_state.table_state.top() != table_state::in_row, errors::uninterpretable_data{});
        m_sink->on_table_row_end();
        m_current_state.table_state.pop();
    }

    void tableCellStart() override
    {
        throw_if (m_current_state.table_state.empty() || m_current_state.table_state.top() != table_state::in_row, errors::uninterpretable_data{});
        m_sink->on_table_cell_start();
        m_current_state.table_state.push(table_state::in_cell);
    }

    void tableCellEnd() override
    {
        if (!m_current_state.table_state.empty() && m_current_state.table_state.top() == table_state::in_table)
        {
            m_sink->on_table_end();
            m_current_state.table_state.pop();
        }
        throw_if (m_current_state.table_state.empty() || m_current_state.table_state.top() != table_state::in_cell, errors::uninterpretable_data{});
        m_sink->on_table_cell_end();
        m_current_state.table_state.pop();
    }

private:
    wv2_wrapper::event_sink* m_sink;
    current_state& m_current_state;
};

class subdocument_handler : public wvWare::SubDocumentHandler
{
public:
    subdocument_handler(wv2_wrapper::event_sink& sink, current_header_footer* curr_header_footer)
        : m_sink(&sink),
          m_curr_header_footer(curr_header_footer)
    {
    }

    void headerStart(HeaderData::Type type) override
    {
        switch (type)
        {
            case HeaderData::HeaderOdd:
            case HeaderData::HeaderEven:
            case HeaderData::HeaderFirst:
                m_curr_header_footer->in_header = true;
                m_sink->on_header_start(static_cast<int>(type));
                break;
            case HeaderData::FooterOdd:
            case HeaderData::FooterEven:
            case HeaderData::FooterFirst:
                m_curr_header_footer->in_footer = true;
                m_sink->on_footer_start(static_cast<int>(type));
                break;
            default:
                break;
        }
    }

    void headerEnd() override
    {
        if (m_curr_header_footer->in_header)
            m_sink->on_header_end();
        if (m_curr_header_footer->in_footer)
            m_sink->on_footer_end();
        m_curr_header_footer->in_header = false;
        m_curr_header_footer->in_footer = false;
    }

private:
    wv2_wrapper::event_sink* m_sink;
    current_header_footer* m_curr_header_footer;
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

        current_state curr_state;
        extract_embedded_objects(sink, curr_state.obj_texts);
        curr_state.obj_texts_iter = curr_state.obj_texts.begin();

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

        audit::stderr_redirection<audit::null_auditor> cerr_redirection{audit::auditor_ref<audit::null_auditor>{}};
        text_handler th{sink, parser.get(), &curr_state};
        parser->setTextHandler(&th);

        table_handler tah{sink, curr_state};
        parser->setTableHandler(&tah);

        subdocument_handler sh{sink, &curr_state.header_footer};
        parser->setSubDocumentHandler(&sh);

        cerr_redirection.redirect();
        bool res = parser->parse();
        cerr_redirection.restore();
        throw_if(!res, "parse() failed", errors::uninterpretable_data{});
        th.endOfDocument();
    }

private:
    void extract_embedded_objects(event_sink& sink, std::list<std::string>& obj_texts)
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
