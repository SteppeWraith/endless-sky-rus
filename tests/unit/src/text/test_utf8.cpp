/* test_utf8.cpp
Copyright (c) 2026 by the Endless Sky contributors

Endless Sky is free software: you can redistribute it and/or modify it under the
terms of the GNU General Public License as published by the Free Software
Foundation, either version 3 of the License, or (at your option) any later version.

Endless Sky is distributed in the hope that it will be useful, but WITHOUT ANY
WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A
PARTICULAR PURPOSE. See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License along with
this program. If not, see <https://www.gnu.org/licenses/>.
*/

#include "es-test.hpp"

#include "../../../../source/text/Utf8.h"

#include <initializer_list>
#include <string>

namespace { // test namespace

// Build a UTF-8 string without putting non-ASCII bytes in this source file.
std::string Encode(std::initializer_list<char32_t> codePoints)
{
	std::string result;
	for(char32_t c : codePoints)
	{
		if(c < 0x80)
			result += static_cast<char>(c);
		else if(c < 0x800)
		{
			result += static_cast<char>(0xC0 | (c >> 6));
			result += static_cast<char>(0x80 | (c & 0x3F));
		}
		else if(c < 0x10000)
		{
			result += static_cast<char>(0xE0 | (c >> 12));
			result += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
			result += static_cast<char>(0x80 | (c & 0x3F));
		}
		else
		{
			result += static_cast<char>(0xF0 | (c >> 18));
			result += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
			result += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
			result += static_cast<char>(0x80 | (c & 0x3F));
		}
	}
	return result;
}

} // test namespace



TEST_CASE( "Utf8::DecodeCodePoint decodes ASCII and multi-byte text", "[Utf8]") {
	const std::string text = Encode({0x41, 0x434, 0x436, 0x1F600});
	size_t pos = 0;
	CHECK( Utf8::DecodeCodePoint(text, pos) == 0x41 );
	CHECK( pos == 1 );
	CHECK( Utf8::DecodeCodePoint(text, pos) == 0x434 );
	CHECK( pos == 3 );
	CHECK( Utf8::DecodeCodePoint(text, pos) == 0x436 );
	CHECK( pos == 5 );
	CHECK( Utf8::DecodeCodePoint(text, pos) == 0x1F600 );
	CHECK( pos == 9 );
	CHECK( Utf8::DecodeCodePoint(text, pos) == 0 );
	CHECK( pos == std::string::npos );
}



TEST_CASE( "Utf8 boundary helpers stay on code point boundaries", "[Utf8]") {
	const std::string text = Encode({0x41, 0x434, 0x436});
	CHECK( Utf8::NextCodePoint(text, 0) == 1 );
	CHECK( Utf8::NextCodePoint(text, 1) == 3 );
	CHECK( Utf8::NextCodePoint(text, 3) == 5 );
	CHECK( Utf8::NextCodePoint(text, 5) == std::string::npos );
	CHECK( Utf8::CodePointStart(text, 0) == 0 );
	CHECK( Utf8::CodePointStart(text, 2) == 1 );
	CHECK( Utf8::CodePointStart(text, 3) == 3 );
	CHECK( Utf8::CodePointStart(text, 5) == 5 );
}



TEST_CASE( "Utf8::IsBOM recognizes the byte order mark", "[Utf8]") {
	CHECK( Utf8::IsBOM(0xFEFF) );
	CHECK_FALSE( Utf8::IsBOM('A') );
}
