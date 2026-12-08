/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_HTML_EXPORTER_H
#define DF0_HTML_EXPORTER_H

#include "pipeline/element_base.hpp"
#include "df0/html/export.hpp"
#include "audit/auditor_ref.hpp"
#include "audit/with_auditor.hpp"
#include "document_elements.h"
#include "html_writer.h"
#include "audit/scope.hpp"
#include "throw_if.h"
#include <concepts>
#include <memory>
#include <sstream>

namespace df0
{

/**
 * @brief Exports data to HTML format.
 */
template<typename auditor_type = audit::null_auditor>
class DF0_HTML_EXPORT html_exporter
    : public pipeline::transformer_element<html_exporter<auditor_type>>,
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
  html_exporter()
    : html_exporter(audit::auditor_ref<stateless_auditor_type>{})
  {}

  explicit html_exporter(audit::auditor_ref<auditor_type> auditor);

  continuation operator()(message_ptr msg, const message_callbacks& emit_message);

private:
  using audit::with_auditor<auditor_type>::auditor;

  std::shared_ptr<std::stringstream> m_stream;
  html_writer m_writer;
  int m_nested_docs_level = 0;
};

// Deduction guide for CTAD
html_exporter() -> html_exporter<audit::null_auditor>;

template<typename auditor_type>
html_exporter<auditor_type>::html_exporter(audit::auditor_ref<auditor_type> auditor)
	: audit::with_auditor<auditor_type>(auditor)
{}

template<typename auditor_type>
continuation html_exporter<auditor_type>::operator()(message_ptr msg, const message_callbacks& emit_message)
{
	audit::scope audit_scope{auditor(), [&]{ return "msg"_v = msg; }};
	if (msg->is<std::exception_ptr>())
		return emit_message(std::move(msg));
	if (msg->is<document::document>() || !m_stream)
	{
		++m_nested_docs_level;
		if (m_nested_docs_level == 1)
			m_stream = std::make_shared<std::stringstream>();
	}
	m_writer.write_to(msg, *m_stream);
	if (msg->is<document::close_document>())
	{
		DF0_THROW_IF(m_nested_docs_level <= 0, errors::program_logic{});
		--m_nested_docs_level;
		if (m_nested_docs_level == 0)
		{
			emit_message(data_source{seekable_stream_ptr{m_stream}});
			m_stream.reset();
		}
	}
	return continuation::proceed;
}

extern template class DF0_HTML_EXPORT html_exporter<df0::audit::null_auditor>;

} // namespace df0

#endif //DF0_HTML_EXPORTER_H
