/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_DOC_NATIVE_INLINED_PARSER_H
#define DF0_DOC_NATIVE_INLINED_PARSER_H

#include "df0/ole_office_formats/export.hpp"
#include "../../../pipeline/element_base.hpp"
#include "../../wv2/outlined/reader.hpp"
#include "../../../xls/native/inlined/parser.hpp"
#include "../../../data_source.h"
#include "../../../document_elements.h"
#include "../../../audit/auditor_ref.hpp"
#include "../../../audit/with_auditor.hpp"
#include "../../../audit/entry.hpp"
#include "../../../audit/scope.hpp"
#include "../../../audit/stderr_redirection.hpp"
#include "../../../error_tags.h"
#include "../../../file_extension.h"
#include "../../../throw_if.h"
#include "../../../make_error.h"
#include "../../../named.h"
#include "../../../nested_exception.h"
#include "../../../serialization_message.h" // IWYU pragma: keep
#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <span>
#include <stack>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace df0::doc::native::inlined
{

/**
 * @brief Native DF-0 document (DOC) parser.
 *
 * Header-defined, template component that composes the third-party wv2 bridge
 * (`df0::doc::wv2::outlined::reader`) into DF-0's pipeline, translating the
 * abstract wv2 events into `document::*` messages.
 *
 * @tparam auditor_type Injected auditor type used for diagnostics.
 */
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

    continuation operator()(message_ptr msg, const message_callbacks& emit_message);

private:
    using audit::with_auditor<auditor_type>::auditor;
};

// Deduction guide for CTAD
parser() -> parser<audit::null_auditor>;

namespace detail
{

enum class table_state
{
    in_table,
    in_row,
    in_cell
};

struct comment_info
{
    std::uint32_t fc;
    std::string author;
    std::string text;
};

/**
 * @brief Translates abstract wv2 events into DF-0 document messages.
 */
template<typename auditor_type>
class parser_event_sink final : public df0::doc::wv2::outlined::reader::event_sink
{
public:
    parser_event_sink(
        const message_callbacks& emit_message,
        audit::auditor_ref<auditor_type> auditor)
        : m_emit_message(&emit_message),
          m_auditor(auditor)
    {}

    void on_non_fatal_error(std::exception_ptr error) override
    {
        (*m_emit_message)(std::move(error));
    }

    void on_paragraph_start(bool has_fc, std::uint32_t paragraph_fc) override
    {
        if (!m_table_state.empty())
        {
            if (m_table_state.top() == table_state::in_table)
            {
                (*m_emit_message)(document::close_table{});
                m_table_state.pop();
            }
            else if (m_table_state.top() == table_state::in_row)
            {
                (*m_emit_message)(document::table_cell{});
                m_table_state.push(table_state::in_cell);
            }
        }

        (*m_emit_message)(document::paragraph{});

        if (has_fc)
        {
            for (const auto& comment_info : m_comments)
            {
                if (comment_info.fc >= m_prev_par_fc &&
                    comment_info.fc < paragraph_fc)
                {
                    (*m_emit_message)(document::comment{
                        .author = comment_info.author,
                        .comment = comment_info.text
                    });
                }
            }
        }
    }

    void on_paragraph_end(bool has_fc, std::uint32_t paragraph_fc) override
    {
        (*m_emit_message)(document::close_paragraph{});
        if (has_fc)
            m_prev_par_fc = paragraph_fc;
    }

    void on_text(std::string_view text) override
    {
        switch (m_field_part)
        {
        case field_part::params:
            m_field_params += std::string{text};
            break;
        case field_part::value:
            m_field_value += std::string{text};
            break;
        default:
            if (!text.empty())
                (*m_emit_message)(document::text{.text = std::string{text}});
            break;
        }
    }

    void on_embedded_workbook(
        std::string_view object_name,
        df0::ole_storage& storage) override
    {
        audit::scope audit_scope{
            m_auditor,
            [&] {
                return "object_name"_v = std::string{object_name};
            }
        };

        std::string obj_text;
        try
        {
            df0::xls::native::inlined::parser<auditor_type> xls_parser{
                m_auditor
            };
            obj_text = xls_parser.parse(storage, *m_emit_message);
        }
        catch (const std::exception&)
        {
            (*m_emit_message)(errors::make_nested_ptr(
                std::current_exception(),
                DF0_MAKE_ERROR("Error while parsing embedded MS Excel workbook.")));
        }

        m_obj_texts.push_back(std::move(obj_text));
    }

    void on_field_start(int field_type) override
    {
        m_field_type = field_type;
        m_field_part = field_part::params;

        if (field_type == df0::doc::wv2::outlined::reader::field_embed)
        {
            if (m_obj_texts_iter >= m_obj_texts.size())
            {
                (*m_emit_message)(DF0_MAKE_ERROR_PTR(
                    "Unexpected OLE object reference."));
            }
            else
            {
                std::string obj_text = m_obj_texts[m_obj_texts_iter++];
                std::replace(obj_text.begin(), obj_text.end(), '\x0b', '\n');
                if (!obj_text.empty())
                    (*m_emit_message)(document::text{.text = std::move(obj_text)});
            }
        }
        else
        {
            m_field_params.clear();
            m_field_value.clear();
        }
    }

    void on_field_separator() override
    {
        m_field_part = field_part::value;
    }

    void on_field_end() override
    {
        std::string params{m_field_params};

        // The wv2 bridge reports the raw field instruction text,
        // e.g. `HYPERLINK "https://..."` or `FILLIN "..."`.
        // Strip the leading field-type token so the remaining text matches
        // the old field-parser contract.
        auto pos = params.find_first_not_of(' ');
        if (pos != std::string::npos)
        {
            const auto token_end = params.find(' ', pos);
            if (token_end != std::string::npos)
                pos = params.find_first_not_of(' ', token_end);
            else
                pos = std::string::npos;
        }

        if (pos == std::string::npos)
            params.clear();
        else
            params.erase(0, pos);

        std::string res_text;

        switch (m_field_type)
        {
        case df0::doc::wv2::outlined::reader::field_fillin:
            res_text = params + " " + m_field_value;
            break;

        case df0::doc::wv2::outlined::reader::field_embed:
            break;

        case df0::doc::wv2::outlined::reader::field_hyperlink:
            if (!params.empty() && params.front() == '"')
            {
                std::string url;
                const auto end_quote = params.find('"', 1);
                if (end_quote != std::string::npos)
                {
                    url = params.substr(1, end_quote - 1);
                    (*m_emit_message)(document::link{.url = url});
                    (*m_emit_message)(document::text{.text = m_field_value});
                    (*m_emit_message)(document::close_link{});
                }
                else
                {
                    res_text = params + " " + m_field_value;
                }
            }
            else
            {
                res_text = params + " " + m_field_value;
            }
            break;

        default:
            res_text = m_field_value;
            break;
        }

        m_field_type = df0::doc::wv2::outlined::reader::field_none;
        m_field_part = field_part::none;

        if (!res_text.empty())
            (*m_emit_message)(document::text{.text = std::move(res_text)});
    }

    void on_table_row_start() override
    {
        if (m_table_state.empty() ||
            m_table_state.top() == table_state::in_cell)
        {
            (*m_emit_message)(document::table{});
            m_table_state.push(table_state::in_table);
        }

        DF0_THROW_IF(
            m_table_state.top() != table_state::in_table,
            errors::uninterpretable_data{});

        (*m_emit_message)(document::table_row{});
        m_table_state.push(table_state::in_row);
    }

    void on_table_row_end() override
    {
        DF0_THROW_IF(m_table_state.empty(), errors::uninterpretable_data{});

        if (m_table_state.top() == table_state::in_cell)
        {
            (*m_emit_message)(document::close_table_cell{});
            m_table_state.pop();
        }

        DF0_THROW_IF(
            m_table_state.empty() ||
            m_table_state.top() != table_state::in_row,
            errors::uninterpretable_data{});

        (*m_emit_message)(document::close_table_row{});
        m_table_state.pop();
    }

    void on_table_cell_start() override
    {
        DF0_THROW_IF(
            m_table_state.empty() ||
            m_table_state.top() != table_state::in_row,
            errors::uninterpretable_data{});

        (*m_emit_message)(document::table_cell{});
        m_table_state.push(table_state::in_cell);
    }

    void on_table_cell_end() override
    {
        if (!m_table_state.empty() &&
            m_table_state.top() == table_state::in_table)
        {
            (*m_emit_message)(document::close_table{});
            m_table_state.pop();
        }

        DF0_THROW_IF(
            m_table_state.empty() ||
            m_table_state.top() != table_state::in_cell,
            errors::uninterpretable_data{});

        (*m_emit_message)(document::close_table_cell{});
        m_table_state.pop();
    }

    void on_header_start(df0::doc::wv2::outlined::reader::header_footer_type type) override
    {
        switch (type)
        {
        case df0::doc::wv2::outlined::reader::header_footer_type::header_odd:
        case df0::doc::wv2::outlined::reader::header_footer_type::header_even:
        case df0::doc::wv2::outlined::reader::header_footer_type::header_first:
            m_in_header = true;
            (*m_emit_message)(document::header{});
            break;

        case df0::doc::wv2::outlined::reader::header_footer_type::footer_odd:
        case df0::doc::wv2::outlined::reader::header_footer_type::footer_even:
        case df0::doc::wv2::outlined::reader::header_footer_type::footer_first:
            m_in_footer = true;
            (*m_emit_message)(document::footer{});
            break;
        }
    }

    void on_header_end() override
    {
        if (m_in_header)
            (*m_emit_message)(document::close_header{});

        if (m_in_footer)
            (*m_emit_message)(document::close_footer{});

        m_in_header = false;
        m_in_footer = false;
    }

    void on_comment_found(
        std::uint32_t fc,
        std::string author,
        std::string text) override
    {
        m_comments.push_back({
            fc,
            std::move(author),
            std::move(text)
        });
    }

    void on_end_of_document() override
    {
        for (const auto& comment_info : m_comments)
        {
            if (comment_info.fc >= m_prev_par_fc)
            {
                (*m_emit_message)(document::comment{
                    .author = comment_info.author,
                    .comment = comment_info.text
                });
            }
        }
    }

private:
    enum class field_part { none, params, value };

    const message_callbacks* m_emit_message;
    audit::auditor_ref<auditor_type> m_auditor;

    std::stack<table_state> m_table_state;
    std::vector<comment_info> m_comments;
    std::uint32_t m_prev_par_fc = 0;

    std::vector<std::string> m_obj_texts;
    std::size_t m_obj_texts_iter = 0;

    int m_field_type = df0::doc::wv2::outlined::reader::field_none;
    field_part m_field_part = field_part::none;
    std::string m_field_params;
    std::string m_field_value;

    bool m_in_header = false;
    bool m_in_footer = false;
};

} // namespace detail

template<typename auditor_type>
parser<auditor_type>::parser(audit::auditor_ref<auditor_type> auditor)
    : audit::with_auditor<auditor_type>(auditor)
{
}

template<typename auditor_type>
continuation parser<auditor_type>::operator()(
    message_ptr msg,
    const message_callbacks& emit_message)
{
    static const std::vector<mime_type> supported_mime_types =
    {
        mime_type{"application/msword"}
    };

    audit::scope audit_scope{auditor(), [&]{ return "msg"_v = msg; }};

    if (!msg->is<data_source>())
        return emit_message(std::move(msg));

    auto& data = msg->get<data_source>();
    data.assert_not_encrypted();

    if (!data.has_highest_confidence_mime_type_in(supported_mime_types))
        return emit_message(std::move(msg));

    try
    {
        wv2::outlined::reader wrapper{data};
        detail::parser_event_sink<auditor_type> sink{
            emit_message,
            auditor()
        };

        audit::stderr_redirection<auditor_type> stderr_redirection{
            auditor()
        };

        emit_message(document::document
            {
                .metadata = [&wrapper]()
                {
                    return wrapper.metadata();
                }
            });

        wrapper.parse(sink);

        emit_message(document::close_document{});
    }
    catch (const std::exception& e)
    {
        std::throw_with_nested(DF0_MAKE_ERROR("DOC parsing failed"));
    }
    return continuation::proceed;
}

} // namespace df0::doc::native::inlined

#endif // DF0_DOC_NATIVE_INLINED_PARSER_H
