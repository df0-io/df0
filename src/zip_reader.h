/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_ZIP_READER_H
#define DF0_ZIP_READER_H

#include "df0/export.hpp"
#include "data_source.h"
#include "minizip_wrapper.h"
#include <cstddef>
#include <span>
#include <string>
#include <utility>

namespace df0
{

class zip_reader
{
public:
	explicit zip_reader(const data_source& data)
		: m_state{data.span(), 0, 0, false}
	{
	}

	~zip_reader()
	{
		detail::minizip::close(m_state);
	}

	void open()
	{
		detail::minizip::open(m_state, m_state.source);
	}

	bool exists(const std::string& file_name) const
	{
		return detail::minizip::exists(const_cast<detail::minizip::state&>(m_state), file_name);
	}

	bool getFileSize(const std::string& file_name, unsigned long& file_size)
	{
		return detail::minizip::get_file_size(m_state, file_name, file_size);
	}

	bool readChunk(const std::string& file_name, char* contents, int num_of_chars, int& readed, bool add_null_terminator = true)
	{
		return detail::minizip::read_chunk(m_state, file_name, contents, num_of_chars, readed, add_null_terminator);
	}

	/**
	 * @brief Non-allocating, push-based read of a whole ZIP entry.
	 *
	 * The entry is pulled through a fixed 1024-byte stack buffer (within
	 * [MEM-STACK-LIMITS]) and forwarded to the caller-provided slot. The
	 * ZIP layer therefore never performs hidden heap allocation; storage
	 * policy belongs entirely to the slot.
	 *
	 * @param file_name Entry name inside the archive.
	 * @param slot Callable invoked as `slot(std::span<const std::byte>)`
	 *             for every chunk. The span is only valid for the duration
	 *             of the call and points at internal scratch storage.
	 * @return True on success, false if the entry could not be read.
	 */
	template<typename Slot>
	bool read_into(const std::string& file_name, Slot&& slot)
	{
		std::byte stack_buffer[1024];
		int readed = 0;

		for (;;)
		{
			if (!detail::minizip::read_chunk(
					m_state,
					file_name,
					reinterpret_cast<char*>(stack_buffer),
					static_cast<int>(sizeof(stack_buffer)),
					readed,
					false))
			{
				return false;
			}

			if (readed > 0)
			{
				std::forward<Slot>(slot)(
					std::span<const std::byte>{
						stack_buffer,
						static_cast<std::size_t>(readed)
					});
			}

			if (static_cast<std::size_t>(readed) < sizeof(stack_buffer))
				return true;
		}
	}

	void closeReadingFileForChunks()
	{
		detail::minizip::close_reading_file_for_chunks(m_state);
	}

	bool loadDirectory()
	{
		return detail::minizip::load_directory(m_state);
	}

private:
	detail::minizip::state m_state;
};

}; // namespace df0

#endif
