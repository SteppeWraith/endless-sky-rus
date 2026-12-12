/* Translation.cpp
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

#include "Translation.h"

#include "../Files.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <exception>
#include <utility>

using namespace std;

namespace {
	// An entry as read from a .po file, before it is merged into the live catalog.
	struct PoEntry {
		vector<string> translations;
		bool plural = false;
	};

	struct PoCatalog {
		unordered_map<string, PoEntry> entries;
		int pluralCount = 2;
		string pluralExpression;
		string language;
	};



	string Trim(const string &value)
	{
		const size_t begin = value.find_first_not_of(" \t\r\n");
		if(begin == string::npos)
			return {};
		const size_t end = value.find_last_not_of(" \t\r\n");
		return value.substr(begin, end - begin + 1);
	}



	string TrimLeft(const string &value)
	{
		const size_t begin = value.find_first_not_of(" \t\r\n");
		return begin == string::npos ? string{} : value.substr(begin);
	}



	vector<string> SplitLines(const string &text)
	{
		vector<string> lines;
		size_t begin = 0;
		while(begin <= text.size())
		{
			const size_t end = text.find('\n', begin);
			if(end == string::npos)
			{
				string line = text.substr(begin);
				if(!line.empty() && line.back() == '\r')
					line.pop_back();
				lines.push_back(std::move(line));
				break;
			}
			string line = text.substr(begin, end - begin);
			if(!line.empty() && line.back() == '\r')
				line.pop_back();
			lines.push_back(std::move(line));
			begin = end + 1;
		}
		return lines;
	}



	string LowerLanguage(const string &code)
	{
		string result = code;
		for(char &c : result)
			c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
		const size_t separator = result.find_first_of("_-.");
		if(separator != string::npos)
			result.erase(separator);
		return result;
	}



	struct PluralRule {
		int count;
		const char *expression;
	};



	PluralRule DefaultPluralRule(const string &code)
	{
		const string language = LowerLanguage(code);
		if(language == "ru" || language == "uk" || language == "be"
				|| language == "sr" || language == "hr" || language == "bs")
			return {3, "n%10==1&&n%100!=11?0:n%10>=2&&n%10<=4&&(n%100<10||n%100>=20)?1:2"};
		if(language == "pl")
			return {3, "n==1?0:n%10>=2&&n%10<=4&&(n%100<10||n%100>=20)?1:2"};
		if(language == "cs" || language == "sk")
			return {3, "n==1?0:n>=2&&n<=4?1:2"};
		if(language == "fr" || language == "pt" || language == "ptbr")
			return {2, "n>1?1:0"};
		if(language == "ja" || language == "zh" || language == "ko" || language == "tr"
				|| language == "th" || language == "vi")
			return {1, "0"};
		return {2, "n!=1"};
	}



	// A tiny evaluator for the C-like expression in a .po Plural-Forms header.
	// It supports the operators that gettext plural rules actually use.
	class PluralExpression {
	private:
		class Parser {
		public:
			Parser(const string &text, int64_t n) : text(text), n(n)
			{
			}

			bool Ok() const
			{
				return ok;
			}

			int64_t Parse()
			{
				const int64_t value = ParseTernary();
				Skip();
				if(pos != text.size())
					Fail();
				return value;
			}

		private:
			const string &text;
			size_t pos = 0;
			int64_t n = 0;
			bool ok = true;



			void Fail()
			{
				ok = false;
			}



			void Skip()
			{
				while(pos < text.size() && isspace(static_cast<unsigned char>(text[pos])))
					++pos;
			}



			bool Match(char c)
			{
				Skip();
				if(pos < text.size() && text[pos] == c)
				{
					++pos;
					return true;
				}
				return false;
			}



			bool Match(const char *token)
			{
				Skip();
				const size_t length = strlen(token);
				if(text.compare(pos, length, token) == 0)
				{
					pos += length;
					return true;
				}
				return false;
			}



			int64_t ParseTernary()
			{
				const int64_t condition = ParseOr();
				if(!Match('?'))
					return condition;
				const int64_t whenTrue = ParseTernary();
				if(!Match(':'))
				{
					Fail();
					return 0;
				}
				const int64_t whenFalse = ParseTernary();
				return condition ? whenTrue : whenFalse;
			}



			int64_t ParseOr()
			{
				int64_t value = ParseAnd();
				while(Match("||"))
				{
					const int64_t right = ParseAnd();
					value = (value || right) ? 1 : 0;
				}
				return value;
			}



			int64_t ParseAnd()
			{
				int64_t value = ParseEquality();
				while(Match("&&"))
				{
					const int64_t right = ParseEquality();
					value = (value && right) ? 1 : 0;
				}
				return value;
			}



			int64_t ParseEquality()
			{
				int64_t value = ParseRelational();
				while(true)
				{
					if(Match("=="))
						value = value == ParseRelational();
					else if(Match("!="))
						value = value != ParseRelational();
					else
						break;
				}
				return value;
			}



			int64_t ParseRelational()
			{
				int64_t value = ParseAdditive();
				while(true)
				{
					if(Match("<="))
						value = value <= ParseAdditive();
					else if(Match(">="))
						value = value >= ParseAdditive();
					else if(Match('<'))
						value = value < ParseAdditive();
					else if(Match('>'))
						value = value > ParseAdditive();
					else
						break;
				}
				return value;
			}



			int64_t ParseAdditive()
			{
				int64_t value = ParseMultiplicative();
				while(true)
				{
					if(Match('+'))
						value += ParseMultiplicative();
					else if(Match('-'))
						value -= ParseMultiplicative();
					else
						break;
				}
				return value;
			}



			int64_t ParseMultiplicative()
			{
				int64_t value = ParseUnary();
				while(true)
				{
					if(Match('*'))
						value *= ParseUnary();
					else if(Match('/'))
					{
						const int64_t right = ParseUnary();
						if(right == 0)
						{
							Fail();
							return 0;
						}
						value /= right;
					}
					else if(Match('%'))
					{
						const int64_t right = ParseUnary();
						if(right == 0)
						{
							Fail();
							return 0;
						}
						value %= right;
					}
					else
						break;
				}
				return value;
			}



			int64_t ParseUnary()
			{
				if(Match('!'))
					return ParseUnary() ? 0 : 1;
				if(Match('-'))
					return -ParseUnary();
				if(Match('+'))
					return ParseUnary();
				return ParsePrimary();
			}



			int64_t ParsePrimary()
			{
				Skip();
				if(Match('('))
				{
					const int64_t value = ParseTernary();
					if(!Match(')'))
						Fail();
					return value;
				}
				if(pos < text.size() && text[pos] == 'n')
				{
					++pos;
					if(pos < text.size() && (isalnum(static_cast<unsigned char>(text[pos]))
							|| text[pos] == '_'))
					{
						Fail();
						return 0;
					}
					return n;
				}
				if(pos < text.size() && isdigit(static_cast<unsigned char>(text[pos])))
				{
					int64_t value = 0;
					while(pos < text.size() && isdigit(static_cast<unsigned char>(text[pos])))
					{
						value = value * 10 + (text[pos] - '0');
						++pos;
					}
					return value;
				}
				Fail();
				return 0;
			}
		};



	public:
		PluralExpression() = default;
		explicit PluralExpression(string expression) : expression(std::move(expression))
		{
			Parser parser(this->expression, 0);
			parser.Parse();
			valid = parser.Ok();
		}

		bool Valid() const
		{
			return valid;
		}

		int Evaluate(int64_t n) const
		{
			if(!valid)
				return 0;

			Parser parser(expression, n);
			const int64_t value = parser.Parse();
			return parser.Ok() ? static_cast<int>(value) : 0;
		}

	private:
		string expression;
		bool valid = false;
	};



	int ParseInteger(const string &text, size_t &pos)
	{
		while(pos < text.size() && isspace(static_cast<unsigned char>(text[pos])))
			++pos;
		int value = 0;
		bool found = false;
		while(pos < text.size() && isdigit(static_cast<unsigned char>(text[pos])))
		{
			value = value * 10 + (text[pos] - '0');
			++pos;
			found = true;
		}
		return found ? value : 0;
	}



	void ParseHeader(const string &header, PoCatalog &catalog)
	{
		for(const string &line : SplitLines(header))
		{
			const string trimmed = Trim(line);
			if(trimmed.rfind("Plural-Forms:", 0) == 0)
			{
				const string value = trimmed.substr(strlen("Plural-Forms:"));
				size_t pos = value.find("nplurals=");
				if(pos != string::npos)
				{
					pos += strlen("nplurals=");
					catalog.pluralCount = max(1, ParseInteger(value, pos));
				}
				pos = value.find("plural=");
				if(pos != string::npos)
				{
					pos += strlen("plural=");
					const size_t end = value.find(';', pos);
					catalog.pluralExpression = Trim(value.substr(pos, end == string::npos ? end : end - pos));
				}
			}
			else if(trimmed.rfind("Language:", 0) == 0)
			{
				const string value = Trim(trimmed.substr(strlen("Language:")));
				if(!value.empty())
					catalog.language = value;
			}
		}
	}



	// Decode a quoted PO string starting at the opening quote. Returns the
	// decoded text and the position just after the closing quote, or npos if
	// the string is unterminated.
	pair<string, size_t> DecodeQuoted(const string &line, size_t quote)
	{
		string result;
		size_t pos = quote + 1;
		while(pos < line.size())
		{
			const char c = line[pos++];
			if(c == '"')
				return {std::move(result), pos};
			if(c != '\\')
			{
				result += c;
				continue;
			}
			if(pos >= line.size())
				break;

			const char escaped = line[pos++];
			switch(escaped)
			{
				case 'n':
					result += '\n';
					break;
				case 't':
					result += '\t';
					break;
				case 'r':
					result += '\r';
					break;
				case 'a':
					result += '\a';
					break;
				case 'b':
					result += '\b';
					break;
				case 'f':
					result += '\f';
					break;
				case 'v':
					result += '\v';
					break;
				case '\\':
					result += '\\';
					break;
				case '"':
					result += '"';
					break;
				case 'x':
				{
					int value = 0;
					int digits = 0;
					while(digits < 2 && pos < line.size()
							&& isxdigit(static_cast<unsigned char>(line[pos])))
					{
						const char digit = line[pos++];
						value = value * 16 + (digit >= '0' && digit <= '9'
								? digit - '0'
								: tolower(static_cast<unsigned char>(digit)) - 'a' + 10);
						++digits;
					}
					if(digits)
						result += static_cast<char>(value);
					else
						result += 'x';
					break;
				}
				case '0':
				case '1':
				case '2':
				case '3':
				case '4':
				case '5':
				case '6':
				case '7':
				{
					int value = escaped - '0';
					int digits = 1;
					while(digits < 3 && pos < line.size()
							&& line[pos] >= '0' && line[pos] <= '7')
					{
						value = value * 8 + (line[pos++] - '0');
						++digits;
					}
					result += static_cast<char>(value);
					break;
				}
				default:
					// gettext treats unknown escapes as the escaped character.
					result += escaped;
					break;
			}
		}
		return {std::move(result), string::npos};
	}



	// Read a PO string that may be split over several quoted lines. index is
	// advanced to the next unread line.
	string ReadString(const vector<string> &lines, size_t &index)
	{
		string result;
		if(index >= lines.size())
			return result;

		const size_t quote = lines[index].find('"');
		if(quote == string::npos)
		{
			++index;
			return result;
		}

		auto decoded = DecodeQuoted(lines[index], quote);
		result = std::move(decoded.first);
		size_t next = index + 1;
		while(next < lines.size())
		{
			const string continuation = TrimLeft(lines[next]);
			if(continuation.empty() || continuation[0] != '"')
				break;

			decoded = DecodeQuoted(continuation, 0);
			result += decoded.first;
			++next;
		}
		index = next;
		return result;
	}



	PoCatalog ParsePo(const string &contents, const string &language)
	{
		PoCatalog catalog;
		catalog.language = language;

		string text = contents;
		if(text.size() >= 3
				&& static_cast<unsigned char>(text[0]) == 0xEF
				&& static_cast<unsigned char>(text[1]) == 0xBB
				&& static_cast<unsigned char>(text[2]) == 0xBF)
			text.erase(0, 3);

		const vector<string> lines = SplitLines(text);

		struct Pending {
			string context;
			string id;
			string idPlural;
			vector<string> translations;
			bool plural = false;
			bool fuzzy = false;
		};

		Pending pending;
		bool hasPending = false;

		auto flush = [&]() {
			if(!hasPending)
				return;

			if(pending.id.empty() && pending.context.empty())
			{
				if(!pending.translations.empty())
					ParseHeader(pending.translations[0], catalog);
			}
			else if(!pending.fuzzy && !pending.id.empty())
			{
				const bool translated = any_of(pending.translations.begin(), pending.translations.end(),
					[](const string &value) { return !value.empty(); });
				if(translated)
				{
					const string key = pending.context.empty()
						? pending.id
						: pending.context + '\x04' + pending.id;
					catalog.entries[key] = PoEntry{std::move(pending.translations), pending.plural};
				}
			}

			pending = Pending{};
			hasPending = false;
		};

		size_t index = 0;
		while(index < lines.size())
		{
			const string line = TrimLeft(lines[index]);
			if(line.empty())
			{
				flush();
				++index;
				continue;
			}
			if(line[0] == '#')
			{
				if(line.rfind("#,", 0) == 0 && line.find("fuzzy") != string::npos)
					pending.fuzzy = true;
				++index;
				continue;
			}

			if(line.rfind("msgctxt", 0) == 0)
			{
				if(hasPending)
					flush();
				pending.context = ReadString(lines, index);
			}
			else if(line.rfind("msgid_plural", 0) == 0)
			{
				pending.idPlural = ReadString(lines, index);
				pending.plural = true;
			}
			else if(line.rfind("msgid", 0) == 0)
			{
				if(hasPending)
					flush();
				pending.id = ReadString(lines, index);
				hasPending = true;
			}
			else if(line.rfind("msgstr[", 0) == 0)
			{
				const size_t open = line.find('[');
				const size_t close = line.find(']', open);
				size_t pos = open + 1;
				const int form = ParseInteger(line, pos);
				if(close == string::npos || form < 0)
				{
					++index;
					continue;
				}
				const string value = ReadString(lines, index);
				if(pending.translations.size() <= static_cast<size_t>(form))
					pending.translations.resize(form + 1);
				pending.translations[form] = value;
			}
			else if(line.rfind("msgstr", 0) == 0)
			{
				pending.translations.clear();
				pending.translations.push_back(ReadString(lines, index));
			}
			else
				++index;
		}
		flush();

		return catalog;
	}
}



unordered_map<string, Translation::Entry> Translation::entries;
string Translation::language = "en";
int Translation::pluralCount = 2;
string Translation::pluralExpression = "n!=1";



bool Translation::Load(const string &languageCode)
{
	Reset();
	if(languageCode.empty() || languageCode == "en")
		return true;

	const filesystem::path directory = Files::Resources() / "translations" / languageCode;
	error_code ec;
	if(!filesystem::exists(directory, ec) || !filesystem::is_directory(directory, ec))
		return false;

	bool first = true;
	bool loaded = false;
	try
	{
		for(const filesystem::path &path : Files::List(directory))
		{
			if(path.extension() != ".po")
				continue;
			if(MergeFile(path, languageCode, first))
				loaded = true;
		}
	}
	catch(const exception &)
	{
		Reset();
		return false;
	}

	if(loaded)
		language = languageCode;
	else
		Reset();
	return loaded;
}



bool Translation::LoadFile(const filesystem::path &path)
{
	Reset();
	const string hint = path.stem().string();
	bool first = true;
	if(!MergeFile(path, hint, first))
	{
		Reset();
		return false;
	}

	// If the catalog has no Language header, use the file name as a hint.
	if(language == "en" && hint != "en" && !hint.empty())
		language = hint;
	return true;
}



bool Translation::LoadString(const string &contents, const string &languageCode)
{
	Reset();

	PoCatalog catalog = ParsePo(contents, languageCode);
	if(!catalog.language.empty())
		language = catalog.language;
	else if(!languageCode.empty())
		language = languageCode;

	pluralCount = max(1, catalog.pluralCount);
	pluralExpression = catalog.pluralExpression;
	PluralExpression expression(pluralExpression);
	if(pluralExpression.empty() || !expression.Valid())
	{
		const PluralRule rule = DefaultPluralRule(language);
		pluralExpression = rule.expression;
		if(catalog.pluralExpression.empty())
			pluralCount = rule.count;
	}

	for(auto &[key, entry] : catalog.entries)
		entries[key] = Entry{std::move(entry.translations), entry.plural};
	return true;
}



void Translation::Reset()
{
	entries.clear();
	language = "en";
	pluralCount = 2;
	pluralExpression = "n!=1";
}



const string &Translation::Language()
{
	return language;
}



const vector<string> &Translation::AvailableLanguages()
{
	static vector<string> languages;
	if(!languages.empty())
		return languages;

	languages.push_back("en");
	try
	{
		const filesystem::path root = Files::Resources() / "translations";
		if(filesystem::exists(root) && filesystem::is_directory(root))
		{
			for(const filesystem::path &directory : Files::ListDirectories(root))
			{
				for(const filesystem::path &path : Files::List(directory))
				{
					if(path.extension() == ".po")
					{
						languages.push_back(directory.filename().string());
						break;
					}
				}
			}
			sort(languages.begin() + 1, languages.end());
		}
	}
	catch(const exception &)
	{
		// An unusable resources directory simply means only English is available.
	}
	return languages;
}



string Translation::Get(const string &source)
{
	const auto it = entries.find(source);
	if(it == entries.end() || it->second.translations.empty() || it->second.translations[0].empty())
		return source;
	return it->second.translations[0];
}



string Translation::Get(const char *source)
{
	return source ? Get(string(source)) : string();
}



string Translation::Get(const string &context, const string &source)
{
	if(context.empty())
		return Get(source);

	const auto it = entries.find(Key(context, source));
	if(it == entries.end() || it->second.translations.empty() || it->second.translations[0].empty())
		return Get(source);
	return it->second.translations[0];
}



string Translation::GetPlural(const string &singular, const string &plural, int64_t count)
{
	const auto it = entries.find(singular);
	if(it == entries.end() || it->second.translations.empty())
		return count == 1 ? singular : plural;

	const Entry &entry = it->second;
	if(!entry.plural)
	{
		if(count != 1)
			return plural;
		return entry.translations[0].empty() ? singular : entry.translations[0];
	}

	int index = PluralIndex(count);
	index = max(0, min(index, static_cast<int>(entry.translations.size()) - 1));
	const string &translated = entry.translations[index];
	return translated.empty() ? (count == 1 ? singular : plural) : translated;
}



string Translation::GetPlural(const char *singular, const char *plural, int64_t count)
{
	if(!singular)
		return plural ? plural : string();
	if(!plural)
		return singular;
	return GetPlural(string(singular), string(plural), count);
}



bool Translation::MergeFile(const filesystem::path &path, const string &languageCode, bool &first)
{
	error_code ec;
	if(!filesystem::exists(path, ec))
		return false;

	string contents;
	try
	{
		contents = Files::Read(path);
	}
	catch(const exception &)
	{
		return false;
	}

	PoCatalog catalog = ParsePo(contents, languageCode);
	if(first)
	{
		if(!catalog.language.empty())
			language = catalog.language;
		else if(!languageCode.empty())
			language = languageCode;

		pluralCount = max(1, catalog.pluralCount);
		pluralExpression = catalog.pluralExpression;
		PluralExpression expression(pluralExpression);
		if(pluralExpression.empty() || !expression.Valid())
		{
			const PluralRule rule = DefaultPluralRule(language);
			pluralExpression = rule.expression;
			if(catalog.pluralExpression.empty())
				pluralCount = rule.count;
		}
		first = false;
	}

	for(auto &[key, entry] : catalog.entries)
		entries[key] = Entry{std::move(entry.translations), entry.plural};
	return true;
}



int Translation::PluralIndex(int64_t count)
{
	PluralExpression expression(pluralExpression);
	if(!expression.Valid())
	{
		const PluralRule rule = DefaultPluralRule(language);
		PluralExpression fallback(rule.expression);
		return max(0, min(fallback.Evaluate(count), pluralCount - 1));
	}
	return max(0, min(expression.Evaluate(count), pluralCount - 1));
}



string Translation::Key(const string &context, const string &source)
{
	return context + '\x04' + source;
}
