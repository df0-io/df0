/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_DOC_WV2_OUTLINED_READER_H
#define DF0_DOC_WV2_OUTLINED_READER_H

#include "../../../attributes.h"
#include "../../../data_source.h"
#include "df0/ole_office_formats/export.hpp"

#include <cstdint>
#include <exception>
#include <memory>
#include <string>
#include <string_view>

namespace df0
{
class ole_storage;
}

namespace df0::doc::wv2::outlined
{

/**
 * @brief Boundary class around the third-party wv2/WVWare DOC parser.
 *
 * This class isolates all wv2 (and its OLE plumbing) from DF-0's public
 * surface. It translates wv2 callback events into abstract `event_sink`
 * invocations so the actual DF-0 interpretation (message emission,
 * templating over auditors, etc.) stays inside the native parser.
 *
 * @note The instantiation of the wrapped wv2 library happens in the
 *       outlined `.cpp`. This header remains safe to include from public
 *       DF-0 headers.
 */
class DF0_OLE_OFFICE_FORMATS_EXPORT reader
{
public:
    static constexpr int field_none = 0;
    static constexpr int field_fillin = 0x27;
    static constexpr int field_embed = 0x3A;
    static constexpr int field_hyperlink = 0x58;

    enum class header_footer_type
    {
        header_odd,
        header_even,
        header_first,
        footer_odd,
        footer_even,
        footer_first
    };

    /**
     * @brief Abstract receiver of wv2 parser events.
     *
     * All methods default to no-ops so implementers only override what they
     * care about.
     */
    class event_sink
    {
    public:
        virtual ~event_sink() = default;

        virtual void on_non_fatal_error(std::exception_ptr /*error*/) {}

        virtual void on_section_start() {}
        virtual void on_section_end() {}

        virtual void on_page_break() {}

        virtual void on_paragraph_start(bool /*has_fc*/, std::uint32_t /*paragraph_fc*/) {}
        virtual void on_paragraph_end(bool /*has_fc*/, std::uint32_t /*paragraph_fc*/) {}

        virtual void on_text(std::string_view /*text*/) {}
        virtual void on_hyperlink(std::string_view /*url*/, std::string_view /*text*/) {}
        virtual void on_embedded_workbook(
            std::string_view /*object_name*/,
            df0::ole_storage& /*storage*/) {}

        virtual void on_field_start(int /*field_type*/) {}
        virtual void on_field_separator() {}
        virtual void on_field_end() {}
        virtual void on_field_text(std::string_view /*text*/, bool /*is_parameter*/) {}

        virtual void on_footnote_auto_number(int /*footnote_number*/) {}

        virtual void on_table_start() {}
        virtual void on_table_end() {}
        virtual void on_table_row_start() {}
        virtual void on_table_row_end() {}
        virtual void on_table_cell_start() {}
        virtual void on_table_cell_end() {}

        virtual void on_header_start(header_footer_type /*type*/) {}
        virtual void on_header_end() {}

        virtual void on_comment_found(
            std::uint32_t /*fc*/,
            std::string /*author*/,
            std::string /*text*/) {}

        virtual void on_end_of_document() {}
    };

    explicit reader(const data_source& data);
    ~reader();

    reader(const reader&) = delete;
    reader& operator=(const reader&) = delete;

    /**
     * @brief Returns metadata parsed from the underlying OLE container.
     * @note Extraction happens eagerly during construction.
     */
    attributes::metadata metadata() const;

    /**
     * @brief Parses the DOC document, invoking `sink` callbacks as events arrive.
     */
    void parse(event_sink& sink);

private:
    class impl;
    std::unique_ptr<impl> m_impl;
};

} // namespace df0::doc::wv2::outlined

#endif // DF0_DOC_WV2_OUTLINED_READER_H
