/* test_files.cpp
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

#include "../../../source/Files.h"

#include <string>

namespace { // test namespace

// Build a UTF-8 string without putting non-ASCII bytes in this source file.
std::string Encode(char32_t c)
{
	std::string result;
	if(c < 0x80)
		result += static_cast<char>(c);
	else if(c < 0x800)
	{
		result += static_cast<char>(0xC0 | (c >> 6));
		result += static_cast<char>(0x80 | (c & 0x3F));
	}
	return result;
}

} // test namespace



TEST_CASE( "Files::IsValidCharacter accepts ordinary file name characters", "[Files]") {
	CHECK( Files::IsValidCharacter('a') );
	CHECK( Files::IsValidCharacter('Z') );
	CHECK( Files::IsValidCharacter('0') );
	CHECK( Files::IsValidCharacter(' ') );
	CHECK( Files::IsValidCharacter('_') );
	CHECK( Files::IsValidCharacter('-') );
	// The conversation panel excludes '~' for pilot names, but it is a valid
	// character for other file names.
	CHECK( Files::IsValidCharacter('~') );
}



TEST_CASE( "Files::IsValidCharacter rejects characters forbidden in file names", "[Files]") {
	for(const char c : std::string("/\\?*:|\"<>"))
		CHECK_FALSE( Files::IsValidCharacter(static_cast<char32_t>(c)) );
}



TEST_CASE( "Files::IsValidCharacter accepts Cyrillic letters", "[Files]") {
	// Every Cyrillic letter must be accepted, including the ones whose low byte
	// happens to equal a forbidden ASCII character (e.g. U+043A 'к' looks like
	// ':' when truncated to a char).
	for(char32_t c = 0x0410; c <= 0x044F; ++c)
		CHECK( Files::IsValidCharacter(c) );
	CHECK( Files::IsValidCharacter(0x0401) );
	CHECK( Files::IsValidCharacter(0x0451) );

	CHECK( Files::IsValidCharacter(0x043A) ); // к, low byte ':'
	CHECK( Files::IsValidCharacter(0x043C) ); // м, low byte '<'
	CHECK( Files::IsValidCharacter(0x043D) ); // н, low byte '='
	CHECK( Files::IsValidCharacter(0x043E) ); // о, low byte '>'
	CHECK( Files::IsValidCharacter(0x043F) ); // п, low byte '?'
	CHECK( Files::IsValidCharacter(0x042F) ); // П, low byte '/'
	CHECK( Files::IsValidCharacter(0x042A) ); // Ъ, low byte '*'
	CHECK( Files::IsValidCharacter(0x0422) ); // Т, low byte '"'
}



TEST_CASE( "Files::IsValid accepts a Cyrillic file name", "[Files]") {
	CHECK( Files::IsValid(Encode(0x043A) + "pilot") );
	CHECK_FALSE( Files::IsValid("bad/name") );
}
