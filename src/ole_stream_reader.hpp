/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_OLE_STREAM_READER_H
#define DF0_OLE_STREAM_READER_H

#include "data_stream.h"
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace df0
{

class ole_storage;

class ole_stream_reader
{
public:
	ole_stream_reader(const ole_stream_reader&) = delete;
	ole_stream_reader& operator=(const ole_stream_reader&) = delete;
	ole_stream_reader(ole_stream_reader&&) noexcept = default;
	ole_stream_reader& operator=(ole_stream_reader&&) noexcept = default;

	~ole_stream_reader();

	std::string getLastError() const;
	bool isValid() const;
	int tell() const;
	size_t size() const;
	bool seek(int offset, int whence = SEEK_SET);

	bool read(uint8_t* data, size_t length);

	bool readU8(uint8_t& data);
	uint8_t readU8();

	bool readS8(int8_t& data);
	int8_t readS8();

	bool readU16(uint16_t& data);
	uint16_t readU16();

	bool readS16(int16_t& data);
	int16_t readS16();

	bool readU32(uint32_t& data);
	uint32_t readU32();

	bool readS32(int32_t& data);
	int32_t readS32();

private:
	friend class ole_storage;

	struct stream
	{
		uint64_t m_size;
		std::vector<uint32_t> m_file_positions;
		uint32_t m_sector_size;
		data_stream* m_data_stream;
	};

	ole_stream_reader(ole_storage* storage, stream&& stream);

	data_stream* m_data_stream{};
	uint64_t m_size{0};
	uint64_t m_position{0};
	uint64_t m_chunk_position{0};
	std::vector<uint64_t> m_sector_positions;
	uint32_t m_sector_size{0};
	uint32_t m_current_sector{0};
	std::string m_error;
	bool m_valid{false};
};

inline ole_stream_reader::ole_stream_reader(ole_storage* /*storage*/, stream&& stream)
{
	m_data_stream = stream.m_data_stream;
	m_position = 0;
	m_chunk_position = 0;
	m_size = stream.m_size;
	m_sector_positions.assign(stream.m_file_positions.begin(), stream.m_file_positions.end());
	m_sector_size = stream.m_sector_size;
	m_valid = true;
	m_current_sector = 0;
	if (!m_data_stream->open())
	{
		m_error = "Empty file";
		m_valid = false;
		return;
	}
	if (m_sector_positions.empty())
	{
		m_error = "Stream is empty";
		m_valid = false;
		return;
	}
	if (!m_data_stream->seek(m_sector_positions[0], SEEK_SET))
	{
		m_error = "Cant seek to the first sector";
		m_valid = false;
	}
}

inline ole_stream_reader::~ole_stream_reader()
{
	m_data_stream->close();
	delete m_data_stream;
}

inline std::string ole_stream_reader::getLastError() const
{
	return m_error;
}

inline bool ole_stream_reader::isValid() const
{
	return m_valid;
}

inline int ole_stream_reader::tell() const
{
	return static_cast<int>(m_position);
}

inline size_t ole_stream_reader::size() const
{
	return static_cast<size_t>(m_size);
}

inline bool ole_stream_reader::read(uint8_t* buf, size_t length)
{
	if (!m_valid)
		return false;
	uint64_t to_read = length;
	uint64_t read_pos = 0;
	if (to_read > m_size - m_position)
	{
		m_error = "Requested size to read is too big";
		to_read = m_size - m_position;
	}
	while (to_read > 0)
	{
		if (to_read <= m_sector_size - m_chunk_position)
		{
			if (!m_data_stream->read(buf + read_pos, sizeof(uint8_t), to_read))
			{
				m_valid = false;
				m_error = "Read past EOF";
				return false;
			}
			m_position += to_read;
			m_chunk_position += to_read;
			to_read = 0;
		}
		else
		{
			uint32_t rest = m_sector_size - m_chunk_position;
			if (rest > 0)
			{
				if (!m_data_stream->read(buf + read_pos, sizeof(uint8_t), rest))
				{
					m_valid = false;
					m_error = "Read past EOF";
					return false;
				}
				read_pos += rest;
				m_position += rest;
				to_read -= rest;
			}
			++m_current_sector;
			if (m_current_sector >= m_sector_positions.size())
			{
				m_valid = false;
				m_error = "Read past EOF";
				return false;
			}
			if (!m_data_stream->seek(m_sector_positions[m_current_sector], SEEK_SET))
			{
				m_error = "Cant seek to the next sector";
				m_valid = false;
				return false;
			}
			m_chunk_position = 0;
		}
	}
	return true;
}

inline bool ole_stream_reader::seek(int offset, int whence)
{
	uint64_t new_position;
	if (!m_valid)
		return false;
	if (whence == SEEK_SET)
		new_position = offset;
	else if (whence == SEEK_CUR)
		new_position = m_position + offset;
	else if (whence == SEEK_END)
		new_position = m_size - offset;
	else
	{
		m_error = "Wrong seek type";
		return false;
	}
	if (new_position > m_size)
	{
		m_error = "New position is beyond stream size";
		return false;
	}
	m_position = new_position;
	m_current_sector = new_position / m_sector_size;
	m_chunk_position = new_position - m_current_sector * m_sector_size;
	if (m_current_sector >= m_sector_positions.size())
	{
		m_valid = false;
		m_error = "Read past EOF";
		return false;
	}
	if (!m_data_stream->seek(m_sector_positions[m_current_sector] + m_chunk_position, SEEK_SET))
	{
		m_error = "Cant seek to the selected position";
		m_valid = false;
		return false;
	}
	return true;
}

inline bool ole_stream_reader::readU8(uint8_t& data)
{
	return read(&data, 1);
}

inline uint8_t ole_stream_reader::readU8()
{
	uint8_t data = 0;
	if (!read(&data, 1))
		return 0;
	return data;
}

inline bool ole_stream_reader::readS8(int8_t& data)
{
	return read(reinterpret_cast<uint8_t*>(&data), 1);
}

inline int8_t ole_stream_reader::readS8()
{
	uint8_t data = 0;
	if (!read(&data, 1))
		return 0;
	return static_cast<int8_t>(data);
}

inline bool ole_stream_reader::readU16(uint16_t& data)
{
#if defined(WORDS_BIGENDIAN)
	return read(reinterpret_cast<uint8_t*>(&data) + 1, 1) && read(reinterpret_cast<uint8_t*>(&data), 1);
#else
	return read(reinterpret_cast<uint8_t*>(&data), 2);
#endif
}

inline uint16_t ole_stream_reader::readU16()
{
	uint16_t data = 0;
#if defined(WORDS_BIGENDIAN)
	if (!read(reinterpret_cast<uint8_t*>(&data) + 1, 1) || !read(reinterpret_cast<uint8_t*>(&data), 1))
#else
	if (!read(reinterpret_cast<uint8_t*>(&data), 2))
#endif
		return 0;
	return data;
}

inline bool ole_stream_reader::readS16(int16_t& data)
{
#if defined(WORDS_BIGENDIAN)
	return read(reinterpret_cast<uint8_t*>(&data) + 1, 1) && read(reinterpret_cast<uint8_t*>(&data), 1);
#else
	return read(reinterpret_cast<uint8_t*>(&data), 2);
#endif
}

inline int16_t ole_stream_reader::readS16()
{
	uint16_t data = 0;
#if defined(WORDS_BIGENDIAN)
	if (!read(reinterpret_cast<uint8_t*>(&data) + 1, 1) || !read(reinterpret_cast<uint8_t*>(&data), 1))
#else
	if (!read(reinterpret_cast<uint8_t*>(&data), 2))
#endif
		return 0;
	return static_cast<int16_t>(data);
}

inline bool ole_stream_reader::readU32(uint32_t& data)
{
#if defined(WORDS_BIGENDIAN)
	return read(reinterpret_cast<uint8_t*>(&data) + 3, 1) && read(reinterpret_cast<uint8_t*>(&data) + 2, 1) && read(reinterpret_cast<uint8_t*>(&data) + 1, 1) && read(reinterpret_cast<uint8_t*>(&data), 1);
#else
	return read(reinterpret_cast<uint8_t*>(&data), 4);
#endif
}

inline uint32_t ole_stream_reader::readU32()
{
	uint32_t data = 0;
#if defined(WORDS_BIGENDIAN)
	if (!read(reinterpret_cast<uint8_t*>(&data) + 3, 1) || !read(reinterpret_cast<uint8_t*>(&data) + 2, 1) || !read(reinterpret_cast<uint8_t*>(&data) + 1, 1) || !read(reinterpret_cast<uint8_t*>(&data), 1))
#else
	if (!read(reinterpret_cast<uint8_t*>(&data), 4))
#endif
		return 0;
	return data;
}

inline bool ole_stream_reader::readS32(int32_t& data)
{
#if defined(WORDS_BIGENDIAN)
	return read(reinterpret_cast<uint8_t*>(&data) + 3, 1) && read(reinterpret_cast<uint8_t*>(&data) + 2, 1) && read(reinterpret_cast<uint8_t*>(&data) + 1, 1) && read(reinterpret_cast<uint8_t*>(&data), 1);
#else
	return read(reinterpret_cast<uint8_t*>(&data), 4);
#endif
}

inline int32_t ole_stream_reader::readS32()
{
	uint32_t data = 0;
#if defined(WORDS_BIGENDIAN)
	if (!read(reinterpret_cast<uint8_t*>(&data) + 3, 1) || !read(reinterpret_cast<uint8_t*>(&data) + 2, 1) || !read(reinterpret_cast<uint8_t*>(&data) + 1, 1) || !read(reinterpret_cast<uint8_t*>(&data), 1))
#else
	if (!read(reinterpret_cast<uint8_t*>(&data), 4))
#endif
		return 0;
	return static_cast<int32_t>(data);
}

} // namespace df0

#endif // DF0_OLE_STREAM_READER_H
