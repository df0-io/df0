/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_DOC_PARSER_H
#define DF0_DOC_PARSER_H

#include "ole_office_formats_export.h"
#include "pipeline/element_base.hpp"
#include "wv2_wrapper.hpp"
#include "data_source.h"
#include "document_elements.h"
#include "audit/auditor_ref.hpp"
#include "audit/with_auditor.hpp"
#include "audit/entry.hpp"
#include "audit/scope.hpp"
#include "named.h"
#include "serialization_message.h" // IWYU pragma: keep
#include <concepts>
#include <string>
#include <string_view>
#include <vector>

namespace df0
{

template<typename auditor_type = audit::null_auditor>
class DF0_OLE_OFFICE_FORMATS_EXPORT doc_parser
    : public pipeline::transformer_element<doc_parser<auditor_type>>,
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
    doc_parser()
        : doc_parser(audit::auditor_ref<stateless_auditor_type>{})
    {}

    explicit doc_parser(audit::auditor_ref<auditor_type> auditor);

    continuation operator()(message_ptr msg, const message_callbacks& emit_message);

private:
    using audit::with_auditor<auditor_type>::auditor;
};

// Deduction guide for CTAD
doc_parser() -> doc_parser<audit::null_auditor>;

namespace detail
{

/**
 * @brief Translates abstract wv2 events into DF-0 document messages.
 */
template<typename auditor_type>
class doc_parser_event_sink final : public df0::detail::wv2_wrapper::event_sink
{
public:
    doc_parser_event_sink(
        const message_callbacks& emit_message,
        audit::auditor_ref<auditor_type> auditor)
        : m_emit_message(&emit_message),
          m_auditor(auditor)
    {}

    void on_non_fatal_error(std::exception_ptr error) override
    {
        (*m_emit_message)(std::move(error));
    }

    void on_paragraph_start() override
    {
        (*m_emit_message)(document::paragraph{});
    }

    void on_paragraph_end() override
    {
        (*m_emit_message)(document::close_paragraph{});
    }

    void on_text(std::string_view text) override
    {
        (*m_emit_message)(document::text{.text = std::string{text}});
    }

    void on_hyperlink(std::string_view url, std::string_view text) override
    {
        (*m_emit_message)(document::link{.url = std::string{url}});
        (*m_emit_message)(document::text{.text = std::string{text}});
        (*m_emit_message)(document::close_link{});
    }

    void on_embedded_object_text(std::string_view text) override
    {
        (*m_emit_message)(document::text{.text = std::string{text}});
    }

    void on_table_start() override { (*m_emit_message)(document::table{}); }
    void on_table_end() override { (*m_emit_message)(document::close_table{}); }
    void on_table_row_start() override { (*m_emit_message)(document::table_row{}); }
    void on_table_row_end() override { (*m_emit_message)(document::close_table_row{}); }
    void on_table_cell_start() override { (*m_emit_message)(document::table_cell{}); }
    void on_table_cell_end() override { (*m_emit_message)(document::close_table_cell{}); }

    void on_header_start(int /*header_type*/) override { (*m_emit_message)(document::header{}); }
    void on_header_end() override { (*m_emit_message)(document::close_header{}); }
    void on_footer_start(int /*footer_type*/) override { (*m_emit_message)(document::footer{}); }
    void on_footer_end() override { (*m_emit_message)(document::close_footer{}); }

    void on_comment(std::string author, std::string text) override
    {
        (*m_emit_message)(document::comment{.author = std::move(author), .comment = std::move(text)});
    }

private:
    const message_callbacks* m_emit_message;
    audit::auditor_ref<auditor_type> m_auditor;
};

} // namespace detail

template<typename auditor_type>
doc_parser<auditor_type>::doc_parser(audit::auditor_ref<auditor_type> auditor)
    : audit::with_auditor<auditor_type>(auditor)
{
}

template<typename auditor_type>
continuation doc_parser<auditor_type>::operator()(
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
        detail::wv2_wrapper wrapper{data};
        detail::doc_parser_event_sink<auditor_type> sink{emit_message, auditor()};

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
        std::throw_with_nested(make_error("DOC parsing failed"));
    }
    return continuation::proceed;
}

} // namespace df0

#endif
