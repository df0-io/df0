/**************************************************************************/
/*                                                                        */
/*  DF-0: Data processing Framework with Zero-overhead                    */
/*                                                                        */
/*  Copyright (c) DF-0 Team               https://github.com/df0-io/df0   */
/*  SPDX-License-Identifier: AGPL-3.0-only OR LicenseRef-DF0-Commercial   */
/*                                                                        */
/**************************************************************************/

#ifndef DF0_UNICODE_CONVERSION_H
#define DF0_UNICODE_CONVERSION_H

#include <string>

namespace df0
{

/**
 * @brief Returns true if the given UTF-16 code unit is the high surrogate
 * of a surrogate pair (i.e. the code point encodes to 4 UTF-8 bytes).
 *
 * @param ch A single UTF-16 code unit.
 * @return true when @p ch is a high surrogate, false otherwise.
 *
 * @note Dependency-free; safe to include from any public header.
 */
inline bool utf16_unichar_has_4_bytes(unsigned int ch)
{
	return (ch & 0xFC00) == 0xD800;
}

/**
 * @brief Converts a single Unicode scalar value (or UTF-16 surrogate pair
 * already packed into a 32-bit integer) to its UTF-8 byte sequence.
 *
 * @param unichar A Unicode code point.
 * @return A freshly constructed std::string holding the UTF-8 encoding.
 *
 * @note Dependency-free; safe to include from any public header.
 */
inline std::string unichar_to_utf8(unsigned int unichar)
{
	char out[4];
	if (unichar < 0x80)
	{
		out[0] = (char)unichar;
		return std::string(out, 1);
	}
	else if (unichar < 0x800)
	{
		out[0] = 0xC0 | (unichar >> 6);
		out[1] = 0x80 | (unichar & 0x0000003F);
		return std::string(out, 2);
	}
	else if (unichar < 0x10000)
	{
		out[0] = 0xE0 | (unichar >> 12);
		out[1] = 0x80 | ((unichar & 0x00000FFF) >> 6);
		out[2] = 0x80 | (unichar & 0x0000003F);
		return std::string(out, 3);
	}
	else
	{
		unsigned short second_byte = unichar & 0x000003FF;
		unichar = (unichar & 0x03FF0000) >> 6;
		unichar = (unichar | second_byte) + 0x10000;
		out[0] = 0xF0 | (unichar >> 18);
		out[1] = 0x80 | ((unichar & 0x0003FFFF) >> 12);
		out[2] = 0x80 | ((unichar & 0x00000FFF) >> 6);
		out[3] = 0x80 | (unichar & 0x0000003F);
		return std::string(out, 4);
	}
	return "";
}

} // namespace df0

#endif // DF0_UNICODE_CONVERSION_H
