/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_XLS_NATIVE_INLINED_PARSER_HPP
#define DF0_XLS_NATIVE_INLINED_PARSER_HPP

#include "df0/ole_office_formats/export.hpp"
#include "../../../pipeline/element_base.hpp"

#include "../../../audit/auditor_ref.hpp"
#include "../../../audit/entry.hpp"
#include "../../../audit/scope.hpp"
#include "../../../audit/with_auditor.hpp"

#include "../../../attributes.h"
#include "../../../charset_converter.h"
#include "../../../data_source.h"
#include "../../../document_elements.h"
#include "../../../error_tags.h"
#include "../../../make_error.h"
#include "../../../named.h"
#include "../../../nested_exception.h"
#include "../../../ole_storage.hpp"
#include "../../../ole_stream_reader.hpp"
#include "../../../oshared.h"
#include "../../../scoped_stack_push.h"
#include "../../../throw_if.h"
#include "../../../time_utils.h"
#include "../../../unicode_conversion.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <span>
#include <sstream>
#include <stack>
#include <string>
#include <vector>

namespace df0::xls::detail
{

inline const std::vector<mime_type>& supported_mime_types()
{
    static const std::vector<mime_type> value = {
        mime_type{"application/vnd.ms-excel"},
        mime_type{"application/vnd.ms-excel.sheet.macroenabled.12"},
        mime_type{"application/vnd.ms-excel.template.macroenabled.12"}
    };
    return value;
}

inline std::mutex& xls_converter_mutex()
{
    static std::mutex mutex;
    return mutex;
}

inline std::mutex& parser_mutex()
{
    static std::mutex mutex;
    return mutex;
}

} // namespace df0::xls::detail

namespace df0::xls::native::inlined
{

template<typename auditor_type = audit::null_auditor>
class DF0_OLE_OFFICE_FORMATS_EXPORT parser
    : public pipeline::transformer_element<parser<auditor_type>>,
      private audit::with_auditor<auditor_type>
{
public:
    /**
     * @brief Constructs the component with the default stateless auditing policy.
     *
     * This overload is available only when the configured auditor is stateless
     * and therefore default-constructible.
     *
     * @tparam stateless_auditor_type Injected auditor type selected by this overload.
     */
    template<audit::stateless_auditor stateless_auditor_type = auditor_type>
    parser()
        : parser(audit::auditor_ref<stateless_auditor_type>{})
    {}

    explicit parser(audit::auditor_ref<auditor_type> auditor);

    parser(const parser&) = delete;
    parser& operator=(const parser&) = delete;
    parser(parser&&) noexcept = default;
    parser& operator=(parser&&) = delete;

    continuation operator()(message_ptr msg, const message_callbacks& emit_message);

    std::string parse(ole_storage& storage, const message_callbacks& emit_message);

private:
    using audit::with_auditor<auditor_type>::auditor;

    enum record_type
    {
        XLS_BOF = 0x809,
        XLS_CODEPAGE = 0x42,
        XLS_BLANK = 0x201,
        XLS_CONTINUE = 0x3C,
        XLS_DATE_1904 = 0x22,
        XLS_FILEPASS = 0x2F,
        XLS_FORMAT = 0x41E,
        XLS_FORMULA = 0x06,
        XLS_INTEGER_CELL = 0x202,
        XLS_LABEL = 0x204,
        XLS_RSTRING = 0xD6,
        XLS_LABEL_SST = 0xFD,
        XLS_MULBLANK = 0xBE,
        XLS_MULRK = 0xBD,
        XLS_NUMBER = 0x203,
        XLS_RK = 0x27E,
        XLS_SST = 0xFC,
        XLS_STRING = 0x207,
        XLS_XF = 0xE0,
        XLS_EOF = 0x0A
    };

    enum biff_version { BIFF2, BIFF3, BIFF4, BIFF5, BIFF8 };

    struct xf_record
    {
        short int num_format_id;
    };

    struct context
    {
        const message_callbacks& emit_message;
        std::string m_codepage = "cp1251";
        biff_version m_biff_version;
        std::vector<xf_record> m_xf_records;
        double m_date_shift;
        std::vector<std::string> m_shared_string_table;
        std::vector<unsigned char> m_shared_string_table_buf;
        std::vector<size_t> m_shared_string_table_record_sizes;
        int m_prev_rec_type;
        int m_last_string_formula_row;
        int m_last_string_formula_col;
        std::set<int> m_defined_num_format_ids;
        int m_last_row, m_last_col;
    };

    class standard_date_formats : public std::map<int, std::string>
    {
    public:
        standard_date_formats()
        {
            insert(value_type(0x0E, "%m-%d-%y"));
            insert(value_type(0x0F, "%d-%b-%y"));
            insert(value_type(0x10, "%d-%b"));
            insert(value_type(0x11, "%b-%d"));
            insert(value_type(0x12, "%l:%M %p"));
            insert(value_type(0x13, "%l:%M:%S %p"));
            insert(value_type(0x14, "%H:%M"));
            insert(value_type(0x15, "%H:%M:%S"));
            insert(value_type(0x16, "%m-%d-%y %H:%M"));
            insert(value_type(0x2d, "%M:%S"));
            insert(value_type(0x2e, "%H:%M:%S"));
            insert(value_type(0x2f, "%M:%S"));
            insert(value_type(0xa4, "%m.%d.%Y %l:%M:%S %p"));
        }
    };

    std::stack<context> m_context_stack;

    template <typename T>
    continuation emit_message(T&& object) const
    {
        return m_context_stack.top().emit_message(std::forward<T>(object));
    }

    void parse(const data_source& data, const message_callbacks& emit_message);

    uint16_t getU16LittleEndian(std::vector<unsigned char>::const_iterator buffer)
    {
        return (unsigned short int)(*buffer) | ((unsigned short int)(*(buffer + 1)) << 8);
    }

    int32_t getS32LittleEndian(std::vector<unsigned char>::const_iterator buffer)
    {
        return (long)(*buffer) | ((long)(*(buffer + 1)) << 8L) | ((long)(*(buffer + 2)) << 16L)|((long)(*(buffer + 3)) << 24L);
    }

    bool oleEof(ole_stream_reader& reader)
    {
        return reader.tell() == reader.size();
    }

    std::string getStandardDateFormat(int xf_index);
    std::string xlsDateToString(double xls_date, std::string date_fmt);
    std::string formatXLSNumber(double number, short int xf_index);
    std::string parseXNum(std::vector<unsigned char>::const_iterator src, int xf_index);
    std::string parseRkRec(std::vector<unsigned char>::const_iterator src, short int xf_index);
    std::string parseXLUnicodeString(
        std::vector<unsigned char>::const_iterator* src,
        std::vector<unsigned char>::const_iterator src_end,
        const std::vector<size_t>& record_sizes,
        size_t& record_index,
        size_t& record_pos);
    void parseSharedStringTable(const std::vector<unsigned char>& sst_buf);
    std::string cellText(int row, int col, const std::string& s);
    void processRecord(int rec_type, const std::vector<unsigned char>& rec, std::string& text);
    void parseXLS(ole_stream_reader& reader, std::string& text);
};

// Deduction guide for CTAD
parser() -> parser<audit::null_auditor>;

template<typename auditor_type>
parser<auditor_type>::parser(audit::auditor_ref<auditor_type> auditor)
    : audit::with_auditor<auditor_type>(auditor)
{}

template<typename auditor_type>
std::string parser<auditor_type>::getStandardDateFormat(int xf_index)
{
    audit::scope audit_scope{auditor(), [&]{ return "xf_index"_v = xf_index; }};
    static standard_date_formats formats;
    if (static_cast<size_t>(xf_index) >= m_context_stack.top().m_xf_records.size())
    {
        emit_message(DF0_MAKE_ERROR_PTR("Incorrect format code", xf_index));
        return "";
    }
    int num_format_id = m_context_stack.top().m_xf_records[xf_index].num_format_id;
    if (m_context_stack.top().m_defined_num_format_ids.count(num_format_id))
        return "";
    typename standard_date_formats::iterator i = formats.find(num_format_id);
    if (i == formats.end())
        return "";
    else
        return i->second;
}

template<typename auditor_type>
std::string parser<auditor_type>::xlsDateToString(double xls_date, std::string date_fmt)
{
    audit::scope audit_scope{auditor(), [&]{
        return "xls_date"_v = xls_date, "date_fmt"_v = date_fmt;
    }};
    time_t time = rint((xls_date - m_context_stack.top().m_date_shift) * 86400);
    char buffer[128];
    struct tm time_buffer;
    strftime(buffer, 127, date_fmt.c_str(), thread_safe_gmtime(&time, time_buffer));
    return buffer;
}

template<typename auditor_type>
std::string parser<auditor_type>::formatXLSNumber(double number, short int xf_index)
{
    audit::scope audit_scope{auditor(), [&]{
        return "number"_v = number, "xf_index"_v = xf_index;
    }};
    std::string date_fmt = getStandardDateFormat(xf_index);
    if (date_fmt != "")
        return xlsDateToString(number, date_fmt);
    else
    {
        char buffer[128];
        sprintf(buffer,"%.12g",number);
        return buffer;
    }
}

template<typename auditor_type>
std::string parser<auditor_type>::parseXNum(std::vector<unsigned char>::const_iterator src, int xf_index)
{
    audit::scope audit_scope{auditor(), [&]{ return "xf_index"_v = xf_index; }};
    union
    {
        unsigned char xls_num[8];
        double num;
    } xnum_conv;
    #ifdef WORDS_BIGENDIAN
        std::reverse_copy(src, src + 8, xnum_conv.xls_num);
    #else
        std::copy(src, src + 8, xnum_conv.xls_num);
    #endif
    return formatXLSNumber(xnum_conv.num, xf_index);
}

template<typename auditor_type>
std::string parser<auditor_type>::parseRkRec(std::vector<unsigned char>::const_iterator src, short int xf_index)
{
    audit::scope audit_scope{auditor(), [&]{ return "xf_index"_v = xf_index; }};
    double number;
    if ((*src) & 0x02)
        number = (double)(getS32LittleEndian(src) >> 2);
    else
    {
        union
        {
            unsigned char xls_num[8];
            double num;
        } rk_num_conv;
        std::fill(rk_num_conv.xls_num, rk_num_conv.xls_num + 8, '\0');
    #ifdef WORDS_BIGENDIAN
        std::reverse_copy(src, src + 4, rk_num_conv.xls_num);
        rk_num_conv.xls_num[0] &= 0xfc;
    #else
        std::copy(src, src + 4, rk_num_conv.xls_num + 4);
        rk_num_conv.xls_num[3] &= 0xfc;
    #endif
        number = rk_num_conv.num;
    }
    if ((*src) & 0x01)
        number *= 0.01;
    return formatXLSNumber(number, xf_index);
}

template<typename auditor_type>
std::string parser<auditor_type>::parseXLUnicodeString(
    std::vector<unsigned char>::const_iterator* src,
    std::vector<unsigned char>::const_iterator src_end,
    const std::vector<size_t>& record_sizes,
    size_t& record_index,
    size_t& record_pos)
{
    audit::scope audit_scope{auditor(), audit::no_context};
    if (record_pos >= record_sizes[record_index])
    {
        size_t diff = record_pos - record_sizes[record_index];
        if (diff > 0)
            emit_message(DF0_MAKE_ERROR_PTR("XLUnicodeString starts after record boundary", diff));
        record_pos = diff;
        record_index++;
    }
    /*
        This part is mostly based on OpenOffice/LibreOffice XLS format documentation and filter source code.
        record id   BIFF    ->  XF type     String type
        0x0004      2-7     ->  3 byte      8-bit length, byte string
        0x0004      8       ->  3 byte      16-bit length, unicode string
        0x0204      2-7     ->  2 byte      16-bit length, byte string
        0x0204      8       ->  2 byte      16-bit length, unicode string
    */
    // warning TODO: Add support for record 0x0004 (in BIFF2).
    if (src_end - *src < 2)
    {
        emit_message(DF0_MAKE_ERROR_PTR("Unexpected end of buffer."));
        *src = src_end;
        return "";
    }
    int count = getU16LittleEndian(*src);
    *src += 2;
    record_pos += 2;
    if (src_end - *src < 1)
    {
        emit_message(DF0_MAKE_ERROR_PTR("Unexpected end of buffer."));
        *src = src_end;
        return "";
    }
    int flags = 0;
    if (m_context_stack.top().m_biff_version >= BIFF8)
    {
        flags = **src;
        *src += 1;
        record_pos += 1;
    }
    int char_size = (flags & 0x01) ? 2 : 1;
    int after_text_block_len = 0;
    if (flags & 0x08) // rich text
    {
        audit::scope audit_scope{auditor(), audit::no_context};
        if (src_end - *src < 2)
        {
            emit_message(DF0_MAKE_ERROR_PTR("Unexpected end of buffer."));
            *src = src_end;
            return "";
        }
        after_text_block_len += 4*getU16LittleEndian(*src);
        *src += 2;
        record_pos += 2;
    }
    if (flags & 0x04) // asian
    {
        audit::scope audit_scope{auditor(), audit::no_context};
        if (src_end - *src < 4)
        {
            emit_message(DF0_MAKE_ERROR_PTR("Unexpected end of buffer."));
            *src = src_end;
            return "";
        }
        after_text_block_len += getS32LittleEndian(*src);
        *src += 4;
        record_pos += 4;
    }
    audit::entry(auditor(), [&]{ return "after_text_block_len"_v = after_text_block_len; });
    std::string dest;
    std::vector<unsigned char>::const_iterator s = *src;
    int char_count = 0;
    for (int i = 0; i < count; i++, s += char_size, record_pos += char_size)
    {
        if (s >= src_end)
        {
            emit_message(DF0_MAKE_ERROR_PTR("Unexpected end of buffer."));
            *src = src_end;
            return dest;
        }
        if (record_pos > record_sizes[record_index])
            emit_message(DF0_MAKE_ERROR_PTR("Record boundary crossed.", record_pos, record_sizes[record_index]));
        if (record_pos == record_sizes[record_index])
        {
            audit::scope audit_scope{auditor(), audit::no_context};
            record_index++;
            record_pos = 0;
            // At the beginning of each CONTINUE record the option flags byte is repeated.
            // Only the character size flag will be set in this flags byte, the Rich-Text flag and the Far-East flag are set to zero.
            // In each CONTINUE record it is possible that the character size changes
            // from 8‑bit characters to 16‑bit characters and vice versa.
            if (s >= src_end)
            {
                emit_message(DF0_MAKE_ERROR_PTR("Unexpected end of buffer."));
                *src = src_end;
                return dest;
            }
            if ((*s) != 0 && (*s) != 1)
                emit_message(DF0_MAKE_ERROR_PTR("Incorrect XLUnicodeString flag.", *s));
            char_size = ((*s) & 0x01) ? 2 : 1;
            if (char_size == 2)
            {
                s--;
                record_pos--;
            }
            i--;
            continue;
        }
        if (char_size == 2)
        {
            if (src_end - *src < 2)
            {
                emit_message(DF0_MAKE_ERROR_PTR("Unexpected end of buffer."));
                *src = src_end;
                return dest;
            }
            unsigned int uc = getU16LittleEndian(s);
            // warning TODO: Find explanation (documentation) of NULL characters (OO skips them).
            if (uc == 0)
                continue;
            if (utf16_unichar_has_4_bytes(uc))
            {
                record_pos += 2;
                s += 2;
                if (src_end - *src < 2)
                {
                    emit_message(DF0_MAKE_ERROR_PTR("Unexpected end of buffer."));
                    *src = src_end;
                    return dest;
                }
                uc = (uc << 16) | getU16LittleEndian(s);
            }
            dest += unichar_to_utf8(uc);
            char_count++;
        }
        else
        {
            if (s >= src_end)
            {
                emit_message(DF0_MAKE_ERROR_PTR("Unexpected end of buffer."));
                *src = src_end;
                return dest;
            }
            std::string c2(1, *s);
            if (m_context_stack.top().m_codepage != "ASCII")
            {
                std::lock_guard<std::mutex> xls_converter_mutex_lock(
                    df0::xls::detail::xls_converter_mutex());
                charset_converter converter(m_context_stack.top().m_codepage, "UTF-8");
                dest += converter.convert(c2);
            }
            else
                dest += c2;
            char_count++;
        }
    }
    *src = s + after_text_block_len;
    record_pos += after_text_block_len;
    return dest;
}

template<typename auditor_type>
void parser<auditor_type>::parseSharedStringTable(const std::vector<unsigned char>& sst_buf)
{
    audit::scope audit_scope{auditor(), [&]{ return "sst_size"_v = sst_buf.size(); }};
    if (sst_buf.size() < 8)
    {
        emit_message(DF0_MAKE_ERROR_PTR("Error while parsing shared string table. Buffer must contain at least 8 bytes.", sst_buf.size()));
        return;
    }
    int sst_size = getS32LittleEndian(sst_buf.begin() + 4);
    std::vector<unsigned char>::const_iterator src = sst_buf.begin() + 8;
    size_t record_index = 0;
    size_t record_pos = 8;
    while (src < sst_buf.end() && m_context_stack.top().m_shared_string_table.size() <= static_cast<size_t>(sst_size))
    m_context_stack.top().m_shared_string_table.push_back(parseXLUnicodeString(&src, sst_buf.end(), m_context_stack.top().m_shared_string_table_record_sizes, record_index, record_pos));
}

template<typename auditor_type>
std::string parser<auditor_type>::cellText(int row, int col, const std::string& s)
{
    audit::scope audit_scope{auditor(), [&]{
        return "row"_v = row, "col"_v = col, "s"_v = s;
    }};
    std::string r;
    while (row > m_context_stack.top().m_last_row)
    {
        r += "\n";
        ++m_context_stack.top().m_last_row;
        m_context_stack.top().m_last_col = 0;
    }
    if (col > 0 && col <= m_context_stack.top().m_last_col)
        r += "\t";
    while (col > m_context_stack.top().m_last_col)
    {
        r += "\t";
        ++m_context_stack.top().m_last_col;
    }
    r += s;
    return r;
}

template<typename auditor_type>
void parser<auditor_type>::processRecord(int rec_type, const std::vector<unsigned char>& rec, std::string& text)
{
    audit::scope audit_scope{auditor(), [&]{ return "rec_type"_v = rec_type; }};
    if (rec_type != XLS_CONTINUE && m_context_stack.top().m_prev_rec_type == XLS_SST)
        parseSharedStringTable(m_context_stack.top().m_shared_string_table_buf);
    switch (rec_type)
    {
        case XLS_BLANK:
        {
            if (rec.size() < 4)
            {
                emit_message(DF0_MAKE_ERROR_PTR("Record is too short. XLS_BLANK must be 4 bytes in length", rec.size()));
                break;
            }
            int row = getU16LittleEndian(rec.begin());
            int col = getU16LittleEndian(rec.begin() + 2);
            text += cellText(row, col, "");
            break;
        }
        case XLS_BOF:
        {
            m_context_stack.top().m_last_row = 0;
            m_context_stack.top().m_last_col = 0;
            // warning TODO: Check for stream type, ignore charts, or make it configurable
            // warning TODO: Mark beginning of sheet (configurable)
            break;
        }
        case XLS_CODEPAGE:
        {
            if (rec.size() == 2)
            {
                int codepage = getU16LittleEndian(rec.begin());
                if (codepage == 1200)
                    break;
                else if (codepage == 367)
                    m_context_stack.top().m_codepage = "ASCII";
                else
                    m_context_stack.top().m_codepage = "cp" + std::to_string(codepage);
            }
            break;
        }
        case XLS_CONTINUE:
        {
            if (m_context_stack.top().m_prev_rec_type != XLS_SST)
                return; // do not change m_prev_rec_type
            m_context_stack.top().m_shared_string_table_buf.reserve(m_context_stack.top().m_shared_string_table_buf.size() + rec.size());
            m_context_stack.top().m_shared_string_table_buf.insert(m_context_stack.top().m_shared_string_table_buf.end(), rec.begin(), rec.begin() + rec.size());
            const auto record_size = rec.size();
            m_context_stack.top().m_shared_string_table_record_sizes.push_back(record_size);
            const auto record_size_index = m_context_stack.top().m_shared_string_table_record_sizes.size() - 1;
            audit::entry(auditor(), [&]{
                return "record_size_index"_v = record_size_index, "record_size"_v = record_size;
            });
            return;
        }
        case XLS_DATE_1904:
            m_context_stack.top().m_date_shift = 24107.0;
            break;
        case XLS_EOF:
        {
            text += "\n";
            // warning TODO: Mark end of sheet (configurable)
            break;
        }
        case XLS_FILEPASS:
        {
            audit::scope audit_scope{auditor(), audit::no_context};
            if (rec.size() >= 2)
            {
                uint16_t encryption_type = getU16LittleEndian(rec.begin());
                if (encryption_type == 0x0000)
                    throw DF0_MAKE_ERROR(errors::file_encrypted{}, "XOR obfuscation encryption");
                else if (encryption_type == 0x0001 && rec.size() >= 4)
                {
                    uint16_t header_type = getU16LittleEndian(rec.begin() + 2);
                    if (header_type == 0x0001)
                        throw DF0_MAKE_ERROR(errors::file_encrypted{}, "RC4 encryption");
                    else if (header_type == 0x0002 || header_type == 0x0003)
                        throw DF0_MAKE_ERROR(errors::file_encrypted{}, "RC4 CryptoAPI encryption");
                    throw DF0_MAKE_ERROR(errors::file_encrypted{}, "unknown RC4 encryption");
                }
            }
            throw DF0_MAKE_ERROR(errors::file_encrypted{});
        }
        case XLS_FORMAT:
        {
            if (rec.size() < 2)
            {
                emit_message(DF0_MAKE_ERROR_PTR("Record is too short. XLS_FORMAT must be 2 bytes in length", rec.size()));
                break;
            }
            int num_format_id = getU16LittleEndian(rec.begin());
            m_context_stack.top().m_defined_num_format_ids.insert(num_format_id);
            break;
        }
        case XLS_FORMULA:
        {
            if (rec.size() < 14)
            {
                emit_message(DF0_MAKE_ERROR_PTR("Record is too short. XLS_FORMULA must be 14 bytes in length", rec.size()));
                break;
            }
            m_context_stack.top().m_last_string_formula_row = -1;
            int row = getU16LittleEndian(rec.begin());
            int col = getU16LittleEndian(rec.begin()+2);
            if (((unsigned char)rec[12] == 0xFF) && (unsigned char)rec[13] == 0xFF)
            {
                if (rec[6] == 0)
                {
                    m_context_stack.top().m_last_string_formula_row = row;
                    m_context_stack.top().m_last_string_formula_col = col;
                }
                else if (rec[6] == 1)
                {
                    // warning TODO: check and test boolean formulas
                    text += (rec[8] ? "TRUE" : "FALSE");
                }
                else if (rec[6] == 2)
                    text += "ERROR";
            }
            else
            {
                int xf_index=getU16LittleEndian(rec.begin()+4);
                text += cellText(row, col, parseXNum(rec.begin() + 6,xf_index));
            }
            break;
        }
        case XLS_INTEGER_CELL:
        {
            if (rec.size() < 9)
            {
                emit_message(DF0_MAKE_ERROR_PTR("Record is too short. XLS_INTEGER_CELL must be 9 bytes in length", rec.size()));
                break;
            }
            int row = getU16LittleEndian(rec.begin());
            int col = getU16LittleEndian(rec.begin()+2);
            text += cellText(row, col, std::to_string(getU16LittleEndian(rec.begin() + 7)));
            break;
        }
        case XLS_RSTRING:
        case XLS_LABEL:
        {
            if (rec.size() < 6)
            {
                emit_message(DF0_MAKE_ERROR_PTR("Record is too short. XLS_LABEL and XLS_RSTRING must be at least 6 bytes in length", rec.size()));
                break;
            }
            m_context_stack.top().m_last_string_formula_row = -1;
            int row = getU16LittleEndian(rec.begin());
            int col = getU16LittleEndian(rec.begin() + 2);
            std::vector<unsigned char>::const_iterator src=rec.begin() + 6;
            std::vector<size_t> sizes;
            sizes.push_back(rec.size() - 6);
            size_t record_index = 0;
            size_t record_pos = 0;
            text += cellText(row, col, parseXLUnicodeString(&src, rec.end(), sizes, record_index, record_pos));
            break;
        }
        case XLS_LABEL_SST:
        {
            if (rec.size() < 8)
            {
                emit_message(DF0_MAKE_ERROR_PTR("Record is too short. XLS_LABEL_SST must be at least 8 bytes in length", rec.size()));
                break;
            }
            m_context_stack.top().m_last_string_formula_row = -1;
            int row = getU16LittleEndian(rec.begin());
            int col = getU16LittleEndian(rec.begin() + 2);
            int sst_index = getU16LittleEndian(rec.begin() + 6);
            if (sst_index >= m_context_stack.top().m_shared_string_table.size() || sst_index < 0)
            {
                emit_message(DF0_MAKE_ERROR_PTR("Incorrect SST index.", sst_index, m_context_stack.top().m_shared_string_table.size()));
                return;
            }
            else
                text += cellText(row, col, m_context_stack.top().m_shared_string_table[sst_index]);
            break;
        }
        case XLS_MULBLANK:
        {
            if (rec.size() < 4)
            {
                emit_message(DF0_MAKE_ERROR_PTR("Record is too short. XLS_MULBLANK must be at least 4 bytes in length", rec.size()));
                break;
            }
            int row = getU16LittleEndian(rec.begin());
            int start_col = getU16LittleEndian(rec.begin() + 2);
            int end_col=getU16LittleEndian(rec.begin() + rec.size() - 2);
            for (int c = start_col; c <= end_col; c++)
                text += cellText(row, c, "");
            break;
        }
        case XLS_MULRK:
        {
            if (rec.size() < 4)
            {
                emit_message(DF0_MAKE_ERROR_PTR("Record is too short. XLS_MULRK must be at least 4 bytes in length", rec.size()));
                break;
            }
            m_context_stack.top().m_last_string_formula_row = -1;
            int row = getU16LittleEndian(rec.begin());
            int start_col = getU16LittleEndian(rec.begin() + 2);
            int end_col = getU16LittleEndian(rec.begin() + rec.size() - 2);
            int min_size = 4 + 6 * (end_col - start_col + 1);
            if (rec.size() < min_size)
            {
                emit_message(DF0_MAKE_ERROR_PTR("Record is too short. XLS_MULRK has its minimum size.", min_size, rec.size()));
                break;
            }
            for (int offset = 4, col = start_col; col <= end_col; offset += 6, col++)
            {
                int xf_index = getU16LittleEndian(rec.begin() + offset);
                text += cellText(row, col, parseRkRec(rec.begin() + offset + 2, xf_index));
            }
            break;
        }
        case XLS_NUMBER:
        case 0x03:
        case 0x103:
        case 0x303:
        {
            if (rec.size() < 14)
            {
                emit_message(DF0_MAKE_ERROR_PTR("Record is too short. XLS_NUMBER (or record of number 0x03, 0x103, 0x303) must be at least 14 bytes in length", rec.size()));
                break;
            }
            m_context_stack.top().m_last_string_formula_row = -1;
            int row = getU16LittleEndian(rec.begin());
            int col = getU16LittleEndian(rec.begin() + 2);
            text += cellText(row, col, parseXNum(rec.begin() + 6, getU16LittleEndian(rec.begin() + 4)));
            break;
        }
        case XLS_RK:
        {
            if (rec.size() < 10)
            {
                emit_message(DF0_MAKE_ERROR_PTR("Record is too short. XLS_RK must be at least 10 bytes in length", rec.size()));
                break;
            }
            m_context_stack.top().m_last_string_formula_row = -1;
            int row = getU16LittleEndian(rec.begin());
            int col = getU16LittleEndian(rec.begin() + 2);
            int xf_index = getU16LittleEndian(rec.begin() + 4);
            text += cellText(row, col, parseRkRec(rec.begin() + 6, xf_index));
            break;
        }
        case XLS_SST:
        {
            m_context_stack.top().m_shared_string_table_buf.clear();
            m_context_stack.top().m_shared_string_table_record_sizes.clear();
            m_context_stack.top().m_shared_string_table.clear();
            m_context_stack.top().m_shared_string_table_buf.reserve(rec.size());
            m_context_stack.top().m_shared_string_table_buf.insert(m_context_stack.top().m_shared_string_table_buf.end(), rec.begin(), rec.begin() + rec.size());
            m_context_stack.top().m_shared_string_table_record_sizes.push_back(rec.size());
            break;
        }
        case XLS_STRING:
        {
            std::vector<unsigned char>::const_iterator src = rec.begin();
            if (m_context_stack.top().m_last_string_formula_row < 0) {
                emit_message(DF0_MAKE_ERROR_PTR("String record without preceeding string formula."));
                break;
            }
            std::vector<size_t> sizes;
            sizes.push_back(rec.size());
            size_t record_index = 0;
            size_t record_pos = 0;
            text += cellText(m_context_stack.top().m_last_string_formula_row, m_context_stack.top().m_last_string_formula_col, parseXLUnicodeString(&src, rec.end(), sizes, record_index, record_pos));
            break;
        }
        case XLS_XF:
        case 0x43:
        {
            if (rec.size() < 4)
            {
                emit_message(DF0_MAKE_ERROR_PTR("Record is too short. XLS_XF (or record of number 0x43) must be at least 4 bytes in length", rec.size()));
                break;
            }
            xf_record xf_record;
            xf_record.num_format_id = getU16LittleEndian(rec.begin() + 2);
            m_context_stack.top().m_xf_records.push_back(xf_record);
                break;
        }
    }
    m_context_stack.top().m_prev_rec_type = rec_type;
}

template<typename auditor_type>
void parser<auditor_type>::parseXLS(ole_stream_reader& reader, std::string& text)
{
    audit::scope audit_scope{auditor(), audit::no_context};
    m_context_stack.top().m_xf_records.clear();
    m_context_stack.top().m_date_shift = 25569.0;
    m_context_stack.top().m_shared_string_table.clear();
    m_context_stack.top().m_shared_string_table_buf.clear();
    m_context_stack.top().m_shared_string_table_record_sizes.clear();
    m_context_stack.top().m_prev_rec_type = 0;
    int m_last_string_formula_row = -1;
    int m_last_string_formula_col = -1;
    m_context_stack.top().m_defined_num_format_ids.clear();
    m_context_stack.top().m_last_row = 0;
    m_context_stack.top().m_last_col = 0;

    std::vector<unsigned char> rec;
    bool read_status = true;
    while (read_status)
    {
        DF0_THROW_IF (oleEof(reader), "BOF record not found", errors::uninterpretable_data{});
        uint16_t rec_type, rec_len;
        DF0_THROW_IF (!reader.readU16(rec_type) || !reader.readU16(rec_len), reader.getLastError());
        audit::entry(auditor(), [&]{
            return "rec_type"_v = rec_type, "rec_len"_v = rec_len;
        });
        enum bof_record_types
        {
            BOF_BIFF_2 = 0x009,
            BOF_BIFF_3 = 0x209,
            BOF_BIFF_4 = 0x0409,
            BOF_BIFF_5_AND_8 = XLS_BOF
        };
        if (rec_type == BOF_BIFF_2 || rec_type == BOF_BIFF_3 || rec_type == BOF_BIFF_4 || rec_type == BOF_BIFF_5_AND_8)
        {
            int bof_struct_size;
            // warning Has all BOF records size 8 or 16?
            if (rec_len == 8 || rec_len == 16)
            {
                switch (rec_type)
                {
                    case BOF_BIFF_5_AND_8:
                    {
                        uint16_t biff_ver, data_type;
                        DF0_THROW_IF (!reader.readU16(biff_ver) || !reader.readU16(data_type), reader.getLastError());
                        audit::entry(auditor(), [&]{
                            return "biff_ver"_v = biff_ver, "data_type"_v = data_type;
                        });
                        //On microsoft site there is documentation only for "BIFF8". Documentation from OpenOffice is better:
                        /*
                            BIFF5:
                            Offset	Size	Contents
                            0		2		BIFF version (always 0500H for BIFF5). ...
                            2		2		Type of the following data:	0005H = Workbook globals
                                                                        0006H = Visual Basic module
                                                                        0010H = Sheet or dialogue
                                                                        0020H = Chart
                                                                        0040H = Macro sheet
                                                                        0100H = Workspace (BIFF5W only)
                            4		2		Build identifier, must not be 0
                            6		2		Build year
                        */
                        /*
                            BIFF8:
                            Offset	Size	Contents
                            0		2		BIFF version (always 0600H for BIFF8)
                            2		2		Type of the following data: 0005H = Workbook globals
                                                                        0006H = Visual Basic module
                                                                        0010H = Sheet or dialogue
                                                                        0020H = Chart
                                                                        0040H = Macro sheet
                                                                        0100H = Workspace (BIFF8W only)
                            4		2		Build identifier, must not be 0
                            6		2		Build year, must not be 0
                            8		4		File history flags
                            12		4		Lowest Excel version that can read all records in this file
                        */
                        if(biff_ver == 0x600)
                        {
                            audit::scope audit_scope{auditor(), audit::no_context};
                            rec.resize(8);
                            read_status = reader.read(&*rec.begin(), 8);
                            m_context_stack.top().m_biff_version = BIFF8;
                            bof_struct_size = 16;
                        }
                        else
                        {
                            audit::scope audit_scope{auditor(), audit::no_context};
                            m_context_stack.top().m_biff_version = BIFF5;
                            bof_struct_size = 8;
                        }
                        break;
                    }
                    case BOF_BIFF_3:
                    {
                        audit::scope audit_scope{auditor(), audit::no_context};
                        m_context_stack.top().m_biff_version = BIFF3;
                        bof_struct_size = 6;
                        break;
                    }
                    case BOF_BIFF_4:
                    {
                        audit::scope audit_scope{auditor(), audit::no_context};
                        m_context_stack.top().m_biff_version = BIFF4;
                        bof_struct_size = 6;
                        break;
                    }
                    default:
                    {
                        audit::scope audit_scope{auditor(), audit::no_context};
                        m_context_stack.top().m_biff_version = BIFF2;
                        bof_struct_size = 4;
                    }
                }
                rec.resize(rec_len - (bof_struct_size - 4));
                read_status = reader.read(&*rec.begin(), rec_len - (bof_struct_size - 4));
                break;
            }
            else
                DF0_THROW_IF (rec_len != 8 && rec_len != 16, "Invalid BOF record size", rec_len, errors::uninterpretable_data{});
        }
        else
        {
            rec.resize(126);
            DF0_THROW_IF (!reader.read(&*rec.begin(), 126), reader.getLastError());
        }
    }
    DF0_THROW_IF (oleEof(reader), "BOF record not found", errors::uninterpretable_data{});
    bool eof_rec_found = false;
    while (read_status)
    {
        uint16_t rec_type;
        try
        {
            DF0_THROW_IF (!reader.readU16(rec_type), reader.getLastError());
        }
        catch (const std::exception&)
        {
            if (text.length() == 0)
                std::throw_with_nested(DF0_MAKE_ERROR("Type of record could not be read"));
            else
                emit_message(errors::make_nested_ptr(std::current_exception(), DF0_MAKE_ERROR("Type of record could not be read")));
            break;
        }
        if (oleEof(reader))
        {
            processRecord(XLS_EOF, std::vector<unsigned char>(), text);
            return;
        }
        uint16_t rec_len;
        try
        {
            DF0_THROW_IF (!reader.readU16(rec_len), reader.getLastError());
        }
        catch (const std::exception&)
        {
            if (text.length() == 0)
                std::throw_with_nested(DF0_MAKE_ERROR("Length of record could not be read"));
            else
                emit_message(errors::make_nested_ptr(std::current_exception(), DF0_MAKE_ERROR("Length of record could not be read")));
            break;
        }
        if (rec_len > 0)
        {
            rec.resize(rec_len);
            read_status = reader.read(&*rec.begin(), rec_len);
            if (!read_status)
                emit_message(DF0_MAKE_ERROR_PTR("Error while reading next record", reader.getLastError()));
        }
        else
            rec.clear();
        if (eof_rec_found)
        {
            if (rec_type != XLS_BOF)
                break;
        }
        processRecord(rec_type, rec, text);
        if (rec_type == XLS_EOF)
            eof_rec_found = true;
        else
            eof_rec_found = false;
    }
}

template<typename auditor_type>
void parser<auditor_type>::parse(const data_source& data, const message_callbacks& emit_message)
{
    auto storage = std::make_unique<ole_storage>(data.span());
    DF0_THROW_IF (!storage->isValid(), storage->getLastError());
    emit_message(document::document
        {
            .metadata = [this, emit_message, &storage]()
            {
                attributes::metadata meta;
                df0::parse_oshared_summary_info(
                    *storage,
                    meta,
                    [emit_message](std::exception_ptr e) { emit_message(std::move(e)); },
                    auditor());
                return meta;
            }
        });
    emit_message(document::text{.text = parse(*storage, emit_message)});
    emit_message(document::close_document{});
}

template<typename auditor_type>
std::string parser<auditor_type>::parse(ole_storage& storage, const message_callbacks& emit_message)
{
    audit::scope audit_scope{auditor(), audit::no_context};
    scoped::stack_push<context> context_guard{m_context_stack, context{.emit_message = emit_message}};
    try
    {
        std::lock_guard<std::mutex> parser_mutex_lock(df0::xls::detail::parser_mutex());
        auto workbook_reader = storage.createStreamReader("Workbook");
        std::string text;
        if (workbook_reader != nullptr)
        {
            parseXLS(*workbook_reader, text);
        }
        else
        {
            auto book_reader = storage.createStreamReader("Book");
            DF0_THROW_IF (book_reader == nullptr, storage.getLastError());
            parseXLS(*book_reader, text);
        }
        return text;
    }
    catch (const std::exception& e)
    {
        std::throw_with_nested(DF0_MAKE_ERROR("Error processing XLS OLE storage"));
    }
}

template<typename auditor_type>
continuation parser<auditor_type>::operator()(message_ptr msg, const message_callbacks& emit_message)
{
    if (!msg->is<data_source>())
        return emit_message(std::move(msg));

    auto& data = msg->get<data_source>();
    data.assert_not_encrypted(); // This checks if the data_source itself is encrypted (e.g. encrypted ZIP)

    if (!data.has_highest_confidence_mime_type_in(df0::xls::detail::supported_mime_types()))
        return emit_message(std::move(msg));

    parse(data, emit_message);
    return continuation::proceed;
}

extern template class DF0_OLE_OFFICE_FORMATS_EXPORT parser<df0::audit::null_auditor>;

} // namespace df0::xls::native::inlined

#endif // DF0_XLS_NATIVE_INLINED_PARSER_HPP
