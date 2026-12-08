/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_PPT_NATIVE_INLINED_PARSER_HPP
#define DF0_PPT_NATIVE_INLINED_PARSER_HPP

#include "df0/ole_office_formats/export.hpp"
#include "../../../pipeline/element_base.hpp"
#include "../../../audit/auditor_ref.hpp"
#include "../../../audit/with_auditor.hpp"
#include "../../../document_elements.h"
#include "../../../error_tags.h"
#include "../../../audit/entry.hpp"
#include "../../../audit/scope.hpp"
#include "../../../make_error.h"
#include "../../../named.h"
#include "../../../nested_exception.h"
#include "../../../oshared.h"
#include "../../../serialization_data_source.h" // IWYU pragma: keep
#include "../../../serialization_message.h" // IWYU pragma: keep
#include "../../../charset_converter.h"
#include "../../../unicode_conversion.h"
#include "../../../ole_storage.hpp"
#include "../../../ole_stream_reader.hpp"
#include "../../../throw_if.h"
#include <concepts>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stack>
#include <vector>

namespace df0
{

class ole_storage;

namespace ppt::detail
{

inline const std::vector<mime_type> supported_mime_types =
{
	mime_type{"application/vnd.ms-powerpoint"},
	mime_type{"application/vnd.ms-powerpoint.presentation.macroenabled.12"},
	mime_type{"application/vnd.ms-powerpoint.template.macroenabled.12"},
	mime_type{"application/vnd.ms-powerpoint.slideshow.macroenabled.12"}
};

} // namespace df0::ppt::detail

namespace ppt::native::inlined
{

/**
 * @brief Parses legacy PPT (PowerPoint Binary) documents.
 *
 * @tparam auditor_type Injected auditor type.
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

namespace
{

enum record_type
{
	RT_CSTRING = 0xFBA,
	RT_DOCUMENT = 0x03E8,
	RT_DRAWING = 0x040C,
	RT_END_DOCUMENT_ATOM = 0x03EA,
	RT_LIST = 0x07D0,
	RT_MAIN_MASTER = 0x03F8,
	RT_SLIDE_BASE = 0x03EC, // Not in MS specification
	RT_SLIDE_LIST_WITH_TEXT = 0x0FF0,
	RT_SLIDE = 0x03EE,
	RT_TEXT_BYTES_ATOM = 0x0FA8,
	RT_TEXT_CHARS_ATOM = 0x0FA0,
	OFFICE_ART_CLIENT_TEXTBOX = 0xF00D,
	OFFICE_ART_DG_CONTAINER = 0xF002,
	OFFICE_ART_SPGR_CONTAINER = 0xF003,
	OFFICE_ART_SP_CONTAINER = 0xF004
};

inline uint16_t getU16LittleEndian(std::vector<unsigned char>::const_iterator buffer)
{
	return (uint16_t)(*buffer) | ((uint16_t)(*(buffer + 1)) << 8);
}

inline uint32_t getU32LittleEndian(std::vector<unsigned char>::const_iterator buffer)
{
	return (uint32_t)(*buffer) | ((uint32_t)(*(buffer +1 )) << 8L) | ((uint32_t)(*(buffer + 2)) << 16L) | ((uint32_t)(*(buffer + 3)) << 24L);
}

template<typename auditor_type>
void parseRecord(
	int rec_type,
	unsigned long rec_len,
	ole_stream_reader& reader,
	std::string& text,
	const std::function<void(std::exception_ptr)>& non_fatal_error_handler,
	audit::auditor_ref<auditor_type> auditor)
{
	audit::scope audit_scope{auditor, [&]{
		return "rec_type"_v = rec_type, "rec_len"_v = rec_len;
	}};
	switch(rec_type)
	{
		case RT_CSTRING:
		case RT_TEXT_CHARS_ATOM:
		{
			audit::scope audit_scope{auditor, audit::no_context};
			std::vector<unsigned char> buf(2);
			unsigned long text_len = rec_len / 2;
			if (text_len * 2 > reader.size() - reader.tell())
			{
				text_len = (reader.size() - reader.tell()) / 2;
				non_fatal_error_handler(DF0_MAKE_ERROR_PTR("Read past EOF"));
			}
			for (int i = 0; i < text_len; i++)
			{
				reader.read((uint8_t*)&*buf.begin(), 2);
				uint32_t u = getU16LittleEndian(buf.begin());
				if (u == 0x0D || u == 0x0B)
					text += '\n';
				else
				{
					if (utf16_unichar_has_4_bytes(u) && ++i < text_len)
					{
						reader.read((uint8_t*)&*buf.begin(), 2);
						u = (u << 16) | getU16LittleEndian(buf.begin());
					}
					text += unichar_to_utf8(u);
				}
			}
			text += '\n';
			break;
		}
		case RT_DOCUMENT:
		{
			audit::scope audit_scope{auditor, audit::no_context};
			break;
		}
		case RT_DRAWING:
		{
			audit::scope audit_scope{auditor, audit::no_context};
			break;
		}
		case RT_END_DOCUMENT_ATOM:
		{
			audit::scope audit_scope{auditor, audit::no_context};
			unsigned long len = rec_len;
			if (reader.tell() + len > reader.size())
			{
				non_fatal_error_handler(DF0_MAKE_ERROR_PTR("Read past EOF"));
				len = reader.size() - reader.tell();
			}
			reader.seek(len, SEEK_CUR);
			break;
		}
		case RT_LIST:
		{
			audit::scope audit_scope{auditor, audit::no_context};
			break;
		}
		case RT_MAIN_MASTER:
		{
			audit::scope audit_scope{auditor, audit::no_context};
			// warning TODO: Make extracting text from main master slide configurable
			unsigned long len = rec_len;
			if (reader.tell() + len > reader.size())
			{
				non_fatal_error_handler(DF0_MAKE_ERROR_PTR("Read past EOF"));
				len = reader.size() - reader.tell();
			}
			reader.seek(len, SEEK_CUR);
			break;
		}
		case RT_SLIDE:
		{
			audit::scope audit_scope{auditor, audit::no_context};
			break;
		}
		case RT_SLIDE_BASE:
			break;
		case RT_SLIDE_LIST_WITH_TEXT:
		{
			audit::scope audit_scope{auditor, audit::no_context};
			break;
		}
		case RT_TEXT_BYTES_ATOM:
		{
			audit::scope audit_scope{auditor, audit::no_context};
			std::vector<unsigned char> buf(2);
			unsigned long text_len = rec_len;
			buf[0] = buf[1] = 0;
			if (text_len > reader.size() - reader.tell())
			{
				text_len = reader.size() - reader.tell();
				non_fatal_error_handler(DF0_MAKE_ERROR_PTR("Read past EOF"));
			}
			for (int i = 0; i < text_len; i++)
			{
				reader.read((uint8_t*)&*buf.begin(), 1);
				uint32_t u = getU16LittleEndian(buf.begin());
				if (u == 0x0B || u == 0x0D)
					text += '\n';
				else
					text += unichar_to_utf8(u);
			}
			text += '\n';
			break;
		}
		case OFFICE_ART_CLIENT_TEXTBOX:
		{
			audit::scope audit_scope{auditor, audit::no_context};
			break;
		}
		case OFFICE_ART_DG_CONTAINER:
		{
			audit::scope audit_scope{auditor, audit::no_context};
			break;
		}
		case OFFICE_ART_SPGR_CONTAINER:
		{
			audit::scope audit_scope{auditor, audit::no_context};
			break;
		}
		case OFFICE_ART_SP_CONTAINER:
		{
			audit::scope audit_scope{auditor, audit::no_context};
			break;
		}
		default:
			unsigned long len = rec_len;
			if (reader.tell() + len > reader.size())
			{
				non_fatal_error_handler(DF0_MAKE_ERROR_PTR("Read past EOF"));
				len = reader.size() - reader.tell();
			}
			reader.seek(len, SEEK_CUR);
	}
	DF0_THROW_IF (!reader.isValid(), reader.getLastError());
}

inline bool oleEof(ole_stream_reader& reader)
{
	return reader.tell() == reader.size();
}

template<typename auditor_type>
void parseOldPPT(
	ole_storage& storage,
	ole_stream_reader& reader,
	std::string& text,
	const std::function<void(std::exception_ptr)>& non_fatal_error_handler,
	audit::auditor_ref<auditor_type> auditor)
{
	audit::scope audit_scope{auditor, audit::no_context};
	std::vector<unsigned char> content(reader.size());
	DF0_THROW_IF (!reader.read(&*content.begin(), reader.size()));	//this stream should only contain text
	text = std::string(content.begin(), content.end());
	try
	{
		std::string codepage = get_codepage_from_document_summary_info(
			storage,
			auditor);
		charset_converter converter(codepage, "UTF-8");
		text = converter.convert(text);
	}
	catch (const std::exception&)
	{
		non_fatal_error_handler(errors::make_nested_ptr(std::current_exception(), DF0_MAKE_ERROR("Error converting text")));
	}
	//new lines problem?
	for (size_t i = 0; i < text.length(); ++i)
		if (text[i] == 11)
			text[i] = 13;
}

template<typename auditor_type>
void parsePPT(
	ole_stream_reader& reader,
	std::string& text,
	const std::function<void(std::exception_ptr)>& non_fatal_error_handler,
	audit::auditor_ref<auditor_type> auditor)
{
	audit::scope audit_scope{auditor, audit::no_context};
	std::vector<unsigned char> rec(8);
	bool read_status = true;
	std::stack<long> container_ends;
	while (read_status)
	{
		int pos = reader.tell();
		read_status = reader.read(&*rec.begin(), 8);
		if (rec.size() < 8)
			break;
		if (oleEof(reader))
		{
			parseRecord(RT_END_DOCUMENT_ATOM, 0, reader, text, non_fatal_error_handler, auditor);
			return;
		}
		int rec_type = getU16LittleEndian(rec.begin() + 2);
		uint32_t rec_len = getU32LittleEndian(rec.begin() + 4);
		uint32_t rec_end = pos + rec_len + 8 - 1;
		audit::entry(auditor, [&]{
			return
				"rec_type"_v = rec_type,
				"rec_len"_v = rec_len,
				"pos"_v = pos,
				"rec_end"_v = rec_end;
		});
		container_ends.push(rec_end);
		try
		{
			parseRecord(rec_type, rec_len, reader, text, non_fatal_error_handler, auditor);
		}
		catch (const std::exception& e)
		{
			std::throw_with_nested(DF0_MAKE_ERROR(rec_type, rec_len));
		}
	}
}

template<typename auditor_type>
void assertFileIsNotEncrypted(
	ole_storage& storage,
	audit::auditor_ref<auditor_type> auditor)
{
	audit::scope audit_scope{auditor, audit::no_context};
	std::vector<std::string> dirs;
	if (storage.getStreamsAndStoragesList(dirs))
	{
		for (size_t i = 0; i < dirs.size(); ++i)
		{
			if (dirs[i] == "EncryptedSummary")
			{
				//this is very easy way to detect if file is encrypted: just to check if EncryptedSummary stream exist.
				//This stream is obligatory in encrypted files and prohibited in non-encrypted files.
				throw DF0_MAKE_ERROR(errors::file_encrypted{});
			}
		}
	}
}

template<typename auditor_type>
attributes::metadata metaData(
	const std::unique_ptr<ole_storage>& storage,
	const message_callbacks& emit_message,
	audit::auditor_ref<auditor_type> auditor);

template<typename auditor_type>
void parse(
	const data_source& data,
	const message_callbacks& emit_message,
	audit::auditor_ref<auditor_type> auditor)
{
	audit::scope audit_scope{auditor, [&]{ return "data"_v = data; }};
	try
	{
		std::unique_ptr<ole_storage> storage = std::make_unique<ole_storage>(data.span());
		DF0_THROW_IF (!storage->isValid(), "Error opening stream as OLE container");
		assertFileIsNotEncrypted(*storage, auditor);
		emit_message(document::document
			{
				.metadata = [&storage, emit_message, auditor]()
				{
						return metaData(storage, emit_message, auditor);
				}
			});
		std::string text;
		std::vector<std::string> dirs;
		if (storage->getStreamsAndStoragesList(dirs))
		{
			for (size_t i = 0; i < dirs.size(); ++i)
			{
				// warning TODO: Older PPT files (like Microsoft PowerPoint 4.0) have stream named "Text_Content". \
				I have only one file of this type and I cant find any documentation about it. I am not sure \
				if parsing those files is correct now... but for this one file that I have it works. It should be tested \
				more, one file is not enough. Stream "Text_Content" does not exist in newer versions of PowerPoint. \
				In older versions of PowerPoint (the file I have is an example) reading stream "PowerPoint Document" does not work.
				// warning TODO: Check if there is a better way to get PowerPoint version.
				if (dirs[i] == "Text_Content")
				{
					auto reader = storage->createStreamReader("Text_Content");
					DF0_THROW_IF (!reader, storage->getLastError(), std::make_pair("stream_path", "Text_Content"));
					parseOldPPT(*storage, *reader, text, [emit_message](std::exception_ptr e) { emit_message(std::move(e)); }, auditor);
					emit_message(document::text{.text = text});
					return;
				}
			}
		}
		auto reader = storage->createStreamReader("PowerPoint Document");
		DF0_THROW_IF (!reader, storage->getLastError(), std::make_pair("stream_path", "PowerPoint Document"));
		parsePPT(*reader, text, [emit_message](std::exception_ptr e) { emit_message(std::move(e)); }, auditor);
		emit_message(document::text{.text = text});
		emit_message(document::close_document{});
		return;
	}
	catch (const std::exception& e)
	{
		std::throw_with_nested(DF0_MAKE_ERROR("Error parsing PPT document"));
	}
}

template<typename auditor_type>
attributes::metadata metaData(
	const std::unique_ptr<ole_storage>& storage,
	const message_callbacks& emit_message,
	audit::auditor_ref<auditor_type> auditor)
{
	audit::scope audit_scope{auditor, audit::no_context};
	attributes::metadata meta;
		parse_oshared_summary_info(
			*storage,
			meta,
			[emit_message](std::exception_ptr e) { emit_message(std::move(e)); },
			auditor);
		// If page count not found use slide count as page count
		if (!meta.page_count)
		{
			int slide_count = 150;
			try
			{
				parse_oshared_document_summary_info(
					*storage,
					slide_count,
					auditor);
				if(slide_count!=-1){
					meta.page_count = slide_count;
				}
			}
			catch (const std::exception& e)
			{
				emit_message(std::current_exception());
			}
		}
		return meta;
}

} // anonymous namespace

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
	audit::scope audit_scope{auditor(), [&]{ return "msg"_v = msg; }};

	if (!msg->is<data_source>())
		return emit_message(std::move(msg));

	auto& data = msg->get<data_source>();
	data.assert_not_encrypted();

	if (!data.has_highest_confidence_mime_type_in(ppt::detail::supported_mime_types))
		return emit_message(std::move(msg));

	try
	{
		parse(data, emit_message, auditor());
	}
	catch (const std::exception& e)
	{
		std::throw_with_nested(DF0_MAKE_ERROR("PPT parsing failed"));
	}
	return continuation::proceed;
}

extern template class DF0_OLE_OFFICE_FORMATS_EXPORT parser<df0::audit::null_auditor>;

} // namespace ppt::native::inlined

} // namespace df0

#endif // DF0_PPT_NATIVE_INLINED_PARSER_HPP
