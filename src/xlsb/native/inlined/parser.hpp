/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_XLSB_NATIVE_INLINED_PARSER_HPP
#define DF0_XLSB_NATIVE_INLINED_PARSER_HPP

#include "../../../pipeline/element_base.hpp"

#include "../../../attributes.h"
#include "../../../audit/auditor_ref.hpp"
#include "../../../audit/entry.hpp"
#include "../../../audit/scope.hpp"
#include "../../../audit/with_auditor.hpp"
#include "../../../binary_reader.h"
#include "../../../charset_converter.h"
#include "../../../convert_chrono.h"
#include "../../../data_source.h"
#include "../../../document_elements.h"
#include "../../../error_tags.h"
#include "../../../make_error.h"
#include "../../../message.h"
#include "../../../named.h"
#include "../../../nested_exception.h"
#include "../../../office/crypto/native/inlined/detector.hpp"
#include "../../../scoped_stack_push.h"
#include "../../../serialization_data_source.h" // IWYU pragma: keep
#include "../../../serialization_message.h" // IWYU pragma: keep
#include "../../../throw_if.h"
#include "../../../zip/reader.hpp"

#include <array>
#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <functional>
#include <map>
#include <sstream>
#include <span>
#include <stack>
#include <string>
#include <utility>
#include <vector>

namespace df0::xlsb::detail
{

inline const std::vector<mime_type>& xlsb_supported_mime_types()
{
    static const std::vector<mime_type> value =
    {
        mime_type{"application/vnd.ms-excel.sheet.binary.macroenabled.12"}
    };
    return value;
}

struct xlsb_rk_number
{
    double value;
    bool is_int;
};

template<typename auditor_type>
xlsb_rk_number xlsb_read_rk_number(
    binary::reader& reader,
    audit::auditor_ref<auditor_type> auditor)
{
    audit::scope audit_scope{auditor, audit::no_context};
    uint32_t uvalue = reader.read_little_endian<uint32_t>();
    bool fx100 = (uvalue & 0x00000001) > 0;
    bool fint = (uvalue & 0x00000002) > 0;
    if (fint)
    {
        int svalue = (int) uvalue;
        svalue /= 4; //remove 2 last bits
        double final_value = svalue;
        if (fx100)
            final_value /= 100.0;
        return { final_value, true };
    }
    else
    {
        uvalue = uvalue & 0xFFFFFFFC;
        uint64_t temp_val = (uint64_t)uvalue << 32;
        double final_value = std::bit_cast<double>(temp_val);
        if (fx100)
            final_value /= 100.0;
        return { final_value, false };
    }
}

template<typename auditor_type>
std::string xlsb_read_xl_wide_string(
    binary::reader& reader,
    audit::auditor_ref<auditor_type> auditor)
{
    audit::scope audit_scope{auditor, audit::no_context};
    const uint32_t num_chars = reader.read_little_endian<uint32_t>();
    audit::entry(auditor, [&]{ return "num_chars"_v = num_chars; });
    if (num_chars == 0)
        return "";

    // The string is stored as a raw sequence of UTF-16LE bytes.
    const size_t buffer_byte_size = num_chars * sizeof(char16_t);
    std::vector<char> utf16_bytes(buffer_byte_size);
    reader.read({reinterpret_cast<std::byte*>(utf16_bytes.data()), utf16_bytes.size()});

    thread_local charset_converter conv("UTF-16LE", "UTF-8");
    return conv.convert({utf16_bytes.data(), utf16_bytes.size()});
}

template<typename auditor_type>
std::string xlsb_read_rich_str(
    binary::reader& reader,
    audit::auditor_ref<auditor_type> auditor)
{
    audit::scope audit_scope{auditor, audit::no_context};
    reader.read_little_endian<uint8_t>(); // skip flags
    return xlsb_read_xl_wide_string(reader, auditor);
}

} // namespace df0::xlsb::detail

namespace df0::xlsb::native::inlined
{

/**
 * @brief Parses XLSB (Excel Binary Workbook) documents.
 *
 * @tparam auditor_type Injected auditor type.
 */
template<typename auditor_type = audit::null_auditor>
class parser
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

    explicit parser(audit::auditor_ref<auditor_type> auditor)
        : audit::with_auditor<auditor_type>(auditor)
    {}

    parser(const parser&) = delete;
    parser& operator=(const parser&) = delete;
    parser(parser&&) noexcept = default;
    parser& operator=(parser&&) = delete;

    continuation operator()(message_ptr msg, const message_callbacks& emit_message)
    {
        audit::scope audit_scope{auditor(), [&]{ return "msg"_v = msg; }};
        if (!msg->is<data_source>())
            return emit_message(std::move(msg));

        auto& data = msg->get<data_source>();
        data.assert_not_encrypted();

        if (!data.has_highest_confidence_mime_type_in(df0::xlsb::detail::xlsb_supported_mime_types()))
            return emit_message(std::move(msg));

        parse(data, emit_message);
        return continuation::proceed;
    }

private:
    using audit::with_auditor<auditor_type>::auditor;

    template<typename T>
    continuation emit_message(T&& object) const
    {
        return m_context_stack.top().emit_message(std::forward<T>(object));
    }

    struct xlsb_content
    {
        class errors_codes : public std::map<uint32_t, std::string>
        {
            public:
                errors_codes()
                {
                    insert(std::pair<uint32_t, std::string>(0x00, "#NULL!"));
                    insert(std::pair<uint32_t, std::string>(0x07, "#DIV/0!"));
                    insert(std::pair<uint32_t, std::string>(0x0F, "#VALUE!"));
                    insert(std::pair<uint32_t, std::string>(0x17, "#REF!"));
                    insert(std::pair<uint32_t, std::string>(0x1D, "#NAME?"));
                    insert(std::pair<uint32_t, std::string>(0x24, "#NUM!"));
                    insert(std::pair<uint32_t, std::string>(0x2A, "#N/A"));
                    insert(std::pair<uint32_t, std::string>(0x2B, "#GETTING_DATA"));
                }
        };

        errors_codes m_error_codes;
        std::vector<std::string> m_shared_strings;
        uint32_t m_row_start;
        uint32_t m_row_end;
        uint32_t m_col_start;
        uint32_t m_col_end;
        uint32_t m_current_column;
        uint32_t m_current_row;

        xlsb_content()
        {
            m_row_start = 0;
            m_row_end = 0;
            m_col_start = 0;
            m_col_end = 0;
            m_current_column = 0;
            m_current_row = 0;
        }
    };

    struct context
    {
        const message_callbacks& emit_message;
        xlsb_content content;
    };

    std::stack<context> m_context_stack;

    xlsb_content& content()
    {
        return m_context_stack.top().content;
    }

    class xlsb_reader
    {
        public:
            enum record_type
            {
                BRT_ROW_HDR = 0x0,
                BRT_CELL_BLANK = 0x1,
                BRT_CELL_RK = 0x2,
                BRT_CELL_ERROR = 0x3,
                BRT_CELL_BOOL = 0x4,
                BRT_CELL_REAL = 0x5,
                BRT_CELL_ST = 0x6,
                BRT_CELL_ISST = 0x7,
                BRT_FMLA_STRING = 0x8,
                BRT_FMLA_NUM = 0x9,
                BRT_FMLA_BOOL = 0xA,
                BRT_FMLA_ERROR = 0xB,
                BRT_SS_ITEM = 0x13,
                BRT_WS_DIM = 0x94,
                BRT_BEGIN_SST = 0x9F
            };

            struct record
            {
                uint32_t m_type;
                uint32_t m_size;

                record()
                {
                    m_type = 0;
                    m_size = 0;
                }
            };

        private:
            zip::reader* m_zipfile;
            std::size_t m_file_size;
            std::size_t m_read_total;
            std::string m_file_name;
            binary::reader m_stream_reader;
            audit::auditor_ref<auditor_type> m_auditor;

        public:
            xlsb_reader(zip::reader& zipfile, const std::string& file_name,
                        audit::auditor_ref<auditor_type> auditor)
                : m_zipfile(&zipfile),
                  m_file_name(file_name),
                  m_read_total(0),
                  m_file_size(0),
                  m_auditor(auditor),
                  m_stream_reader([this](std::span<std::byte> dest)
                  {
                      std::size_t read_now = 0;
                      if (!m_zipfile->read_filled(m_file_name, dest, read_now))
                          throw DF0_MAKE_ERROR("Failed to read chunk from zip", m_file_name, errors::uninterpretable_data{});

                      DF0_THROW_IF(read_now != dest.size(),
                               "Unexpected EOF reading from zip chunk", m_file_name,
                               errors::uninterpretable_data{});

                      m_read_total += read_now;
                      if (m_read_total == m_file_size)
                      {
                          std::array<std::byte, 1024> probe_storage{};
                          std::span<std::byte> probe{probe_storage};
                          std::size_t extra = 0;

                          if (!m_zipfile->read_filled(m_file_name, probe, extra) || extra != 0)
                              throw DF0_MAKE_ERROR(
                                  "ZIP entry CRC validation failed",
                                  m_file_name,
                                  errors::uninterpretable_data{});

                          m_zipfile->close_entry();
                      }
                  })
            {
                if (!m_zipfile->get_file_size(file_name, m_file_size))
                    throw DF0_MAKE_ERROR(
                        "Failed to get ZIP entry size",
                        file_name,
                        errors::uninterpretable_data{});
            }

            bool done()
            {
                return m_read_total == m_file_size;
            }

            void readRecord(record& record)
            {
                audit::scope audit_scope{m_auditor, audit::no_context};
                record.m_type = 0;
                record.m_size = 0;
                for (int i = 0; i < 2; ++i)	//read record type
                {
                    uint8_t byte = m_stream_reader.read_little_endian<uint8_t>();
                    record.m_type += ((byte & 0x7F) << (i * 7));
                    if (byte < 128)
                        break;
                }
                for (int i = 0; i < 4; ++i)	//read record size
                {
                    uint8_t byte = m_stream_reader.read_little_endian<uint8_t>();
                    record.m_size += ((byte & 0x7F) << (i * 7));
                    if (byte < 128)
                        break;
                }
            }

            // This function reads the record payload from the main stream into a temporary buffer
            // and returns a new reader that operates only on that buffer.
            binary::reader record_reader(uint32_t record_size)
            {
                audit::scope audit_scope{m_auditor, audit::no_context};
                std::vector<std::byte> record_bytes(record_size);
                m_stream_reader.read(record_bytes);
                return binary::reader([bytes = std::move(record_bytes), pos = 0](std::span<std::byte> dest) mutable {
                    DF0_THROW_IF(pos + dest.size() > bytes.size(), "Reading past record boundary", errors::uninterpretable_data{});
                    std::memcpy(dest.data(), bytes.data() + pos, dest.size());
                    pos += dest.size();
                });
            }
    };

    void parseRecordForSharedStrings(binary::reader& record_reader, typename xlsb_reader::record& record)
    {
        audit::scope audit_scope{auditor(), [&]{ return "record_type"_v = record.m_type; }};
        switch (record.m_type)
        {
            case xlsb_reader::BRT_BEGIN_SST:
            {
                try
                {
                    // This record contains the total number of strings and the count of unique strings.
                    // We only need the total count to reserve space.
                    uint32_t total_strings;
                    total_strings = record_reader.read_little_endian<uint32_t>();
                    content().m_shared_strings.reserve(total_strings);
                }
                catch (const std::exception& e)
                {
                    std::throw_with_nested(DF0_MAKE_ERROR(record.m_type));
                }
                break;
            }
            case xlsb_reader::BRT_SS_ITEM:
            {
                try
                {
                    content().m_shared_strings.push_back(std::string());
                    std::string* new_string = &content().m_shared_strings[content().m_shared_strings.size() - 1];
                    *new_string = df0::xlsb::detail::xlsb_read_rich_str(
                        record_reader,
                        auditor());
                }
                catch (const std::exception& e)
                {
                    std::throw_with_nested(DF0_MAKE_ERROR(record.m_type));
                }
                break;
            }
        }
    }

    void parseColumn(binary::reader& record_reader, std::string& text)
    {
        audit::scope audit_scope{auditor(), audit::no_context};
        uint32_t column = record_reader.read_little_endian<uint32_t>();
        if (content().m_current_column > 0)
            text += "	";
        while (column > content().m_current_column)
        {
            text += "	";
            ++content().m_current_column;
        }
        record_reader.read_little_endian<uint32_t>(); // Skip xf_index
        content().m_current_column = column + 1;
    }

    void parseRecordForWorksheets(binary::reader& record_reader,
                                  typename xlsb_reader::record& record,
                                  std::string& text)
    {
        audit::scope audit_scope{auditor(), [&]{ return "record_type"_v = record.m_type; }};
        switch (record.m_type)
        {
            case xlsb_reader::BRT_CELL_BLANK:
            {
                try
                {
                    parseColumn(record_reader, text);
                }
                catch (const std::exception& e)
                {
                    std::throw_with_nested(DF0_MAKE_ERROR(record.m_type));
                }
                break;
            }
            case xlsb_reader::BRT_FMLA_ERROR:
            case xlsb_reader::BRT_CELL_ERROR:
            {
                try
                {
                    parseColumn(record_reader, text);
                    uint8_t value = record_reader.read_little_endian<uint8_t>();
                    text += content().m_error_codes[value];
                }
                catch (const std::exception& e)
                {
                    std::throw_with_nested(DF0_MAKE_ERROR(record.m_type));
                }
                break;
            }
            case xlsb_reader::BRT_FMLA_BOOL:
            case xlsb_reader::BRT_CELL_BOOL:
            {
                try
                {
                    parseColumn(record_reader, text);
                    uint8_t value = record_reader.read_little_endian<uint8_t>();
                    if (value)
                        text += "1";
                    else
                        text += "0";
                }
                catch (const std::exception& e)
                {
                    std::throw_with_nested(DF0_MAKE_ERROR(record.m_type));
                }
                break;
            }
            case xlsb_reader::BRT_FMLA_NUM:
            case xlsb_reader::BRT_CELL_REAL:
            {
                try
                {
                    parseColumn(record_reader, text);
                    double value;
                    value = record_reader.read_double_le();
                    std::ostringstream os;
                    os << value;
                    text += os.str();
                }
                catch (const std::exception& e)
                {
                    std::throw_with_nested(DF0_MAKE_ERROR(record.m_type));
                }
                break;
            }
            case xlsb_reader::BRT_FMLA_STRING:
            case xlsb_reader::BRT_CELL_ST:
            {
                try
                {
                    parseColumn(record_reader, text);
                    text += df0::xlsb::detail::xlsb_read_xl_wide_string(
                        record_reader,
                        auditor());
                }
                catch (const std::exception& e)
                {
                    std::throw_with_nested(DF0_MAKE_ERROR(record.m_type));
                }
                break;
            }
            case xlsb_reader::BRT_WS_DIM:
            {
                try
                {
                    content().m_row_start = record_reader.read_little_endian<uint32_t>();
                    content().m_row_end = record_reader.read_little_endian<uint32_t>();
                    content().m_col_start = record_reader.read_little_endian<uint32_t>();
                    content().m_col_end = record_reader.read_little_endian<uint32_t>();
                }
                catch (const std::exception& e)
                {
                    std::throw_with_nested(DF0_MAKE_ERROR(record.m_type));
                }
                break;
            }
            case xlsb_reader::BRT_ROW_HDR:
            {
                try
                {
                    audit::scope row_audit_scope{auditor(), audit::no_context};
                    uint32_t row = record_reader.read_little_endian<uint32_t>();
                    audit::entry(auditor(), [&]{
                        return "current_row"_v = content().m_current_row, "row"_v = row;
                    });
                    for (int i = content().m_current_row; i < row; ++i)
                        text += "\n";
                    content().m_current_row = row;
                    content().m_current_column = 0;
                }
                catch (const std::exception& e)
                {
                    std::throw_with_nested(DF0_MAKE_ERROR(record.m_type));
                }
                break;
            }
            case xlsb_reader::BRT_CELL_RK:
            {
                try
                {
                    parseColumn(record_reader, text);
                    df0::xlsb::detail::xlsb_rk_number rk = df0::xlsb::detail::xlsb_read_rk_number(
                        record_reader,
                        auditor());
                    if (rk.is_int)
                        text += stringify((int)rk.value);
                    else
                        text += stringify(rk.value);
                }
                catch (const std::exception& e)
                {
                    std::throw_with_nested(DF0_MAKE_ERROR(record.m_type));
                }
                break;
            }
            case xlsb_reader::BRT_CELL_ISST:
            {
                try
                {
                    parseColumn(record_reader, text);
                    uint32_t str_index = record_reader.read_little_endian<uint32_t>();
                    if (str_index >= content().m_shared_strings.size())
                        emit_message(DF0_MAKE_ERROR_PTR("Detected reference to string that does not exist", str_index, content().m_shared_strings.size()));
                    else
                        text += content().m_shared_strings[str_index];
                }
                catch (const std::exception& e)
                {
                    std::throw_with_nested(DF0_MAKE_ERROR(record.m_type));
                }
                break;
            }
        }
    }

    void parseSharedStrings(zip::reader& unzip)
    {
        audit::scope audit_scope{auditor(), audit::no_context};
        typename xlsb_reader::record record;
        std::string file_name = "xl/sharedStrings.bin";
        if (!unzip.exists(file_name))
        {
            //file may not exist, nothing wrong is with that.
            audit::entry(auditor(), audit::no_context);
            return;
        }
        xlsb_reader reader(unzip, file_name, auditor());
        while (!reader.done())
        {
            try
            {
                reader.readRecord(record);
            }
            catch (const std::exception&)
            {
                std::throw_with_nested(DF0_MAKE_ERROR(std::make_pair("file_name", "xl/sharedStrings.bin")));
            }
            try
            {
                auto record_reader = reader.record_reader(record.m_size);
                parseRecordForSharedStrings(record_reader, record);
            }
            catch (const std::exception&)
            {
                std::throw_with_nested(DF0_MAKE_ERROR(std::make_pair("file_name", "xl/sharedStrings.bin")));
            }
        }
        unzip.close_entry();
    }

    void parseWorksheets(zip::reader& unzip, std::string& text)
    {
        audit::scope audit_scope{auditor(), audit::no_context};
        typename xlsb_reader::record record;
        int sheet_index = 1;
        std::string sheet_file_name = "xl/worksheets/sheet1.bin";
        while (unzip.exists(sheet_file_name))
        {
            xlsb_reader reader(unzip, sheet_file_name, auditor());
            while (!reader.done())
            {
                try
                {
                    reader.readRecord(record);
                }
                catch (const std::exception&)
                {
                    std::throw_with_nested(DF0_MAKE_ERROR(sheet_file_name));
                }
                try
                {
                    auto record_reader = reader.record_reader(record.m_size);
                    parseRecordForWorksheets(record_reader, record, text);
                }
                catch (const std::exception&)
                {
                    std::throw_with_nested(DF0_MAKE_ERROR(sheet_file_name));
                }
            }
            unzip.close_entry();
            ++sheet_index;
            std::ostringstream os;
            os << sheet_index;
            sheet_file_name = "xl/worksheets/sheet" + os.str() + ".bin";
            text += "\n\n";
        }
    }

    void parseXLSB(zip::reader& unzip, std::string& text)
    {
        audit::scope audit_scope{auditor(), audit::no_context};
        text.reserve(1024 * 1024);
        try
        {
            parseSharedStrings(unzip);
        }
        catch (const std::exception&)
        {
            std::throw_with_nested(DF0_MAKE_ERROR("parseSharedStrings() failed"));
        }
        try
        {
            parseWorksheets(unzip, text);
        }
        catch (const std::exception&)
        {
            std::throw_with_nested(DF0_MAKE_ERROR("parseWorksheets() failed"));
        }
    }

    void readMetadata(zip::reader& unzip, attributes::metadata& metadata)
    {
        audit::scope audit_scope{auditor(), audit::no_context};
        std::string data;
        const bool app_xml_read = unzip.read_all(
            "docProps/app.xml",
            [&data](std::span<const std::byte> chunk)
            {
                data.append(
                    reinterpret_cast<const char*>(chunk.data()),
                    chunk.size());
            });
        DF0_THROW_IF (!app_xml_read, "Error reading docProps/app.xml", errors::uninterpretable_data{});
        if (data.find("<TitlesOfParts>") != std::string::npos && data.find("</TitlesOfParts>") != std::string::npos)
        {
            data.erase(data.find("</TitlesOfParts>"));
            data.erase(0, data.find("<TitlesOfParts>") + 15);
            size_t pages_count_start = data.find("<vt:vector size=\"");
            if (pages_count_start != std::string::npos)
                metadata.page_count = strtol(data.c_str() + pages_count_start + 17, NULL, 10);
        }
        data.clear();
        const bool core_xml_read = unzip.read_all(
            "docProps/core.xml",
            [&data](std::span<const std::byte> chunk)
            {
                data.append(
                    reinterpret_cast<const char*>(chunk.data()),
                    chunk.size());
            });
        DF0_THROW_IF(
            !core_xml_read,
            "Error reading docProps/core.xml",
            errors::uninterpretable_data{});
        bool author_exist = data.find("<dc:creator/>") == std::string::npos && data.find("<dc:creator") != std::string::npos;
        if (author_exist)
        {
            size_t author_start = data.find("<dc:creator");
            size_t author_end = data.find("</dc:creator>");
            std::string author = data.substr(author_start + 11, author_end - author_start - 11);
            if (author.find(">") != std::string::npos)
            {
                author.erase(0, author.find(">") + 1);
                if (author.length() > 0)
                    metadata.author = author;
            }
        }
        bool last_modify_by_exist = data.find("<cp:lastModifiedBy/>") == std::string::npos && data.find("<cp:lastModifiedBy") != std::string::npos;
        if (last_modify_by_exist)
        {
            size_t last_modify_by_start = data.find("<cp:lastModifiedBy");
            size_t last_modify_by_end = data.find("</cp:lastModifiedBy>");
            std::string last_modify_by = data.substr(last_modify_by_start + 18, last_modify_by_end - last_modify_by_start - 18);
            if (last_modify_by.find(">") != std::string::npos)
            {
                last_modify_by.erase(0, last_modify_by.find(">") + 1);
                if (last_modify_by.length() > 0)
                    metadata.last_modified_by = last_modify_by;
            }
        }
        bool creation_date_exist = data.find("<dcterms:created/>") == std::string::npos && data.find("<dcterms:created") != std::string::npos;
        if (creation_date_exist)
        {
            size_t creation_date_start = data.find("<dcterms:created");
            size_t creation_date_end = data.find("</dcterms:created>");
            std::string creation_date = data.substr(creation_date_start + 16, creation_date_end - creation_date_start - 16);
            if (creation_date.find(">") != std::string::npos)
            {
                creation_date.erase(0, creation_date.find(">") + 1);
                if (auto creation_date_tp = convert::try_to<std::chrono::sys_seconds>(with::date_format::iso8601{creation_date}))
                    metadata.creation_date = creation_date_tp;
            }
        }
        bool last_modification_date_exist = data.find("<dcterms:modified/>") == std::string::npos && data.find("<dcterms:modified") != std::string::npos;
        if (last_modification_date_exist)
        {
            size_t last_modification_date_start = data.find("<dcterms:modified");
            size_t last_modification_date_end = data.find("</dcterms:modified>");
            std::string last_modification_date = data.substr(last_modification_date_start + 17, last_modification_date_end - last_modification_date_start - 17);
            if (last_modification_date.find(">") != std::string::npos)
            {
                last_modification_date.erase(0, last_modification_date.find(">") + 1);
                if (auto last_modification_date_tp = convert::try_to<std::chrono::sys_seconds>(with::date_format::iso8601{last_modification_date}))
                    metadata.last_modification_date = last_modification_date_tp;
            }
        }
    }

    attributes::metadata metaData(zip::reader& unzip)
    {
        attributes::metadata metadata;
        try
        {
            readMetadata(unzip, metadata);
        }
        catch (const std::exception&)
        {
            std::throw_with_nested(DF0_MAKE_ERROR("Error reading metadata"));
        }
        return metadata;
    }

    void parse(const df0::data_source& data, const message_callbacks& emit_message)
    {
        audit::scope audit_scope{auditor(), [&]{ return "data"_v = data; }};
        scoped::stack_push<context> context_guard{m_context_stack, context{emit_message}};
        std::string text;
        zip::reader unzip{data.span()};
        try
        {
            unzip.open();
            emit_message(document::document
                {
                    .metadata = [this, &unzip]() { return metaData(unzip); }
                });
        }
        catch (const std::exception&)
        {
            if (df0::office::crypto::native::inlined::detector::is_encrypted(data))
                std::throw_with_nested(DF0_MAKE_ERROR(errors::file_encrypted{}, "Microsoft Office Document Cryptography"));
            std::throw_with_nested(DF0_MAKE_ERROR("Failed to open zip archive"));
        }
        try
        {
            parseXLSB(unzip, text);
        }
        catch (const std::exception&)
        {
            std::throw_with_nested(DF0_MAKE_ERROR("Error parsing XLSB"));
        }
        emit_message(document::text{.text = text});
        emit_message(document::close_document{});
    }
};

// Deduction guide for CTAD
parser() -> parser<audit::null_auditor>;

} // namespace df0::xlsb::native::inlined

#endif // DF0_XLSB_NATIVE_INLINED_PARSER_HPP
