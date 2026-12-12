/* Translation.h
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

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>



// Runtime translation catalog. This is a deliberately small gettext-compatible
// loader: it reads UTF-8 .po files from translations/<language>/ and exposes the
// T()/TN() helpers below. Untranslated strings are returned unchanged, so code
// can be wrapped in T() before any catalog exists.
class Translation {
public:
	// Load every .po file in translations/<language>/. Returns false if the
	// catalog could not be loaded; the English fallback remains active then.
	static bool Load(const std::string &language);
	// Replace the current catalog with a single .po file. Primarily useful for
	// tests and for plugins that ship their own catalogs.
	static bool LoadFile(const std::filesystem::path &path);
	// Replace the current catalog with the given .po contents.
	static bool LoadString(const std::string &contents, const std::string &language = {});

	// Clear the catalog and fall back to the source strings.
	static void Reset();

	// The currently active language code, or "en" when no catalog is loaded.
	static const std::string &Language();
	// Languages that have at least one .po file, with "en" always first.
	static const std::vector<std::string> &AvailableLanguages();

	static std::string Get(const std::string &source);
	static std::string Get(const char *source);
	static std::string Get(const std::string &context, const std::string &source);
	static std::string GetPlural(const std::string &singular, const std::string &plural, int64_t count);
	static std::string GetPlural(const char *singular, const char *plural, int64_t count);

private:
	struct Entry {
		std::vector<std::string> translations;
		bool plural = false;
	};

	static bool MergeFile(const std::filesystem::path &path, const std::string &language, bool &first);
	static int PluralIndex(int64_t count);
	static std::string Key(const std::string &context, const std::string &source);

	static std::unordered_map<std::string, Entry> entries;
	static std::string language;
	static int pluralCount;
	static std::string pluralExpression;
};



// Translate a single string. The overload taking const char * avoids building a
// temporary std::string for the common T("literal") case.
inline std::string T(const std::string &source)
{
	return Translation::Get(source);
}



inline std::string T(const char *source)
{
	return Translation::Get(source);
}



inline std::string T(const std::string &context, const std::string &source)
{
	return Translation::Get(context, source);
}



// Translate a plural form. count is used both to select the form and, if the
// catalog has no entry, to choose between the English singular and plural.
inline std::string TN(const std::string &singular, const std::string &plural, int64_t count)
{
	return Translation::GetPlural(singular, plural, count);
}



inline std::string TN(const char *singular, const char *plural, int64_t count)
{
	return Translation::GetPlural(singular, plural, count);
}



// gettext-compatible spelling for code that prefers it to TN().
inline std::string ngettext(const char *singular, const char *plural, int64_t count)
{
	return Translation::GetPlural(singular, plural, count);
}
