/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ARCHIVE_NATIVE_INLINED_PARSER_HPP
#define DF0_ARCHIVE_NATIVE_INLINED_PARSER_HPP

#include "df0/archive/export.hpp"
#include "../../../pipeline/element_base.hpp"
#include "../../../audit/auditor_ref.hpp"
#include "../../../audit/with_auditor.hpp"
#include "../../../data_source.h"
#include "../../../error_tags.h"
#include "../../../audit/entry.hpp"
#include "../../../audit/scope.hpp"
#include "../../../make_error.h"
#include "../../../nested_exception.h"
#include "../../../throw_if.h"
#include "../../../message_counters.h"
#include "../../libarchive/outlined/reader.hpp"
#include <concepts>
#include <exception>
#include <filesystem>
#include <vector>

namespace df0::archive::detail
{

inline const std::vector<mime_type>& supported_mime_types()
{
    static const std::vector<mime_type> value =
    {
        mime_type{"application/zip-compressed"},
        mime_type{"application/x-zip-compressed"},
        mime_type{"application/zip"},
        mime_type{"application/x-tar"},
        mime_type{"application/x-rar-compressed"},
        mime_type{"application/vnd.rar"},
        mime_type{"application/gzip"},
        mime_type{"application/x-gzip"},
        mime_type{"application/x-bzip2"},
        mime_type{"application/x-xz"}
    };

    return value;
}

} // namespace df0::archive::detail

namespace df0::archive::native::inlined
{

/**
 * @brief Parses archive container formats (ZIP, TAR, RAR, GZIP, BZIP2, XZ).
 *
 * Each archive entry is emitted back through the pipeline as a nested
 * `data_source` (with the correct file extension derived from the entry
 * name) so that downstream format parsers can process it.
 *
 * @tparam auditor_type Injected auditor type.
 */
template<typename auditor_type = audit::null_auditor>
class DF0_ARCHIVES_EXPORT parser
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

    /**
     * @brief Executes transform operation for given node data.
     * @see df0::message_ptr
     * @param msg incoming message
     * @param emit_message callback to emit messages
     */
    continuation operator()(message_ptr msg, const message_callbacks& emit_message);

private:
    using audit::with_auditor<auditor_type>::auditor;
};

// Deduction guide for CTAD
parser() -> parser<audit::null_auditor>;

template<typename auditor_type>
continuation parser<auditor_type>::operator()(message_ptr msg, const message_callbacks& emit_message)
{
    audit::scope audit_scope{auditor(), [&]{ return "msg"_v = msg; }};

    if (!msg->is<data_source>())
        return emit_message(std::move(msg));

    data_source& data = msg->get<data_source>();
    data.assert_not_encrypted();

    if (!data.has_highest_confidence_mime_type_in(df0::archive::detail::supported_mime_types()))
        return emit_message(std::move(msg));

    std::shared_ptr<std::istream> in_stream = data.istream();

    try
    {
        df0::archive::libarchive::outlined::reader archive_reader{*in_stream};

        message_counters counters;
        auto counting_callbacks = make_counted_message_callbacks(emit_message, counters);

        for (auto entry = archive_reader.next(); entry; entry = archive_reader.next())
        {
            std::string entry_name = entry.name();

            audit::scope entry_audit_scope{
                auditor(),
                [&]{ return "entry_name"_v = entry_name; }
            };

            if (entry.is_dir())
            {
                audit::entry(auditor(), audit::no_context);
                continue;
            }

            try
            {
                data_source entry_data_source{
                    unseekable_stream_ptr{archive_reader.open_entry_stream()},
                    file_extension{std::filesystem::path{entry_name}}
                };

                if (counting_callbacks.back(std::move(entry_data_source)) == continuation::stop)
                    return continuation::stop;
            }
            catch (const std::exception&)
            {
                emit_message(
                    errors::make_nested_ptr(
                        std::current_exception(),
                        DF0_MAKE_ERROR("Failed to process archive entry", entry_name)));
            }
        }

        if (counters.all_failed())
            throw DF0_MAKE_ERROR("No entries were successfully processed", errors::uninterpretable_data{});
    }
    catch (const std::exception&)
    {
        std::throw_with_nested(DF0_MAKE_ERROR("Error processing archive"));
    }
    return continuation::proceed;
}

extern template class DF0_ARCHIVES_EXPORT parser<df0::audit::null_auditor>;

} // namespace df0::archive::native::inlined

#endif // DF0_ARCHIVE_NATIVE_INLINED_PARSER_HPP
