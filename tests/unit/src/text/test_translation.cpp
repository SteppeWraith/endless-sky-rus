/* test_translation.cpp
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

// Include only the tested class's header.
#include "../../../../source/text/Translation.h"
#include "../../../../source/Phrase.h"

// ... and any system includes needed for the test file.
#include "datanode-factory.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace { // test namespace

const char *RU_CATALOG = R"PO(msgid ""
msgstr ""
"Language: ru\n"
"Plural-Forms: nplurals=3; plural=(n%10==1 && n%100!=11 ? 0 : n%10>=2 && n%10<=4 && (n%100<10 || n%100>=20) ? 1 : 2);\n"

msgid "credits"
msgstr "кредиты"

msgid "one ship"
msgid_plural "many ships"
msgstr[0] "один корабль"
msgstr[1] "два корабля"
msgstr[2] "много кораблей"

msgctxt "menu"
msgid "Quit"
msgstr "Выход"

#, fuzzy
msgid "fuzzy"
msgstr "нечёткий"

msgid "empty"
msgstr ""

msgid "escaped"
msgstr "line\nnext \"quoted\" \\ slash"
)PO";

} // test namespace



TEST_CASE("Translation loads singular strings and context", "[Translation]")
{
	Translation::Reset();
	REQUIRE(Translation::LoadString(RU_CATALOG, "ru"));
	CHECK(Translation::Language() == "ru");
	CHECK(T("credits") == "кредиты");
	CHECK(T("missing") == "missing");
	CHECK(T("menu", "Quit") == "Выход");
	CHECK(T("Quit") == "Quit");
	Translation::Reset();
}



TEST_CASE("Translation skips fuzzy and empty entries", "[Translation]")
{
	Translation::Reset();
	REQUIRE(Translation::LoadString(RU_CATALOG, "ru"));
	CHECK(T("fuzzy") == "fuzzy");
	CHECK(T("empty") == "empty");
	Translation::Reset();
}



TEST_CASE("Translation decodes PO escapes", "[Translation]")
{
	Translation::Reset();
	REQUIRE(Translation::LoadString(RU_CATALOG, "ru"));
	CHECK(T("escaped") == "line\nnext \"quoted\" \\ slash");
	Translation::Reset();
}



TEST_CASE("Translation selects Russian plural forms", "[Translation]")
{
	Translation::Reset();
	REQUIRE(Translation::LoadString(RU_CATALOG, "ru"));
	CHECK(TN("one ship", "many ships", 1) == "один корабль");
	CHECK(TN("one ship", "many ships", 2) == "два корабля");
	CHECK(TN("one ship", "many ships", 5) == "много кораблей");
	CHECK(TN("one ship", "many ships", 11) == "много кораблей");
	CHECK(TN("one ship", "many ships", 21) == "один корабль");
	Translation::Reset();
}



TEST_CASE("Translation uses the source language when no catalog is loaded", "[Translation]")
{
	Translation::Reset();
	CHECK(T("credits") == "credits");
	CHECK(TN("one ship", "many ships", 1) == "one ship");
	CHECK(TN("one ship", "many ships", 2) == "many ships");
}



TEST_CASE("Translation applies the default Russian plural rule without a header", "[Translation]")
{
	Translation::Reset();
	const char *catalog = R"PO(msgid "one"
msgid_plural "many"
msgstr[0] "один"
msgstr[1] "два"
msgstr[2] "много"
)PO";
	REQUIRE(Translation::LoadString(catalog, "ru"));
	CHECK(TN("one", "many", 1) == "один");
	CHECK(TN("one", "many", 2) == "два");
	CHECK(TN("one", "many", 5) == "много");
	Translation::Reset();
}



TEST_CASE("Translation loads a .po file from disk", "[Translation]")
{
	Translation::Reset();
	const std::filesystem::path path =
		std::filesystem::temp_directory_path() / "endless-sky-translation-test.po";
	{
		std::ofstream out(path, std::ios::binary | std::ios::trunc);
		REQUIRE(out.good());
		out << "msgid \"\"\n"
			"msgstr \"\"\n"
			"\"Language: ru\\n\"\n"
			"\"Plural-Forms: nplurals=3; plural=(n%10==1 && n%100!=11 ? 0 : "
			"n%10>=2 && n%10<=4 && (n%100<10 || n%100>=20) ? 1 : 2);\\n\"\n"
			"\n"
			"msgid \"credits\"\n"
			"msgstr \"кредиты\"\n";
	}
	REQUIRE(Translation::LoadFile(path));
	CHECK(Translation::Language() == "ru");
	CHECK(T("credits") == "кредиты");
	std::error_code ec;
	std::filesystem::remove(path, ec);
	Translation::Reset();
}



TEST_CASE("The Russian catalog is valid and contains UI, cargo, and plural strings", "[Translation]")
{
	Translation::Reset();
	const std::filesystem::path path =
		std::filesystem::path(ES_SOURCE_DIR) / "translations" / "ru" / "ru.po";
	std::ifstream in(path, std::ios::binary);
	REQUIRE(in.good());
	const std::string contents((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	REQUIRE(Translation::LoadString(contents, "ru"));
	CHECK(Translation::Language() == "ru");
	CHECK(T("Language") == "Язык");
	CHECK(T("Graphics") == "Графика");
	CHECK(T("off") == "выкл");
	CHECK(T("Russian") == "Русский");
	CHECK(T("   Show flagship overlay") == "   Показывать наложение флагмана");
	CHECK(T("You have died.") == "Вы погибли.");
	// Commodity names and cargo items are data keys, so every UI that shows
	// them must translate them at draw time.
	CHECK(T("Food") == "Еда");
	CHECK(T("Metal") == "Металл");
	CHECK(T("milk") == "молоко");
	CHECK(T("raw pitchblende") == "сырая настурановая руда");
	// Money and passenger counts are pluralized in code rather than in data.
	CHECK(TN("credit", "credits", 1) == "кредит");
	CHECK(TN("credit", "credits", 2) == "кредита");
	CHECK(TN("credit", "credits", 5) == "кредитов");
	CHECK(TN("passenger", "passengers", 1) == "пассажир");
	CHECK(TN("passenger", "passengers", 2) == "пассажира");
	CHECK(TN("passenger", "passengers", 5) == "пассажиров");
	CHECK(TN("ton", "tons", 1) == "тонна");
	CHECK(TN("ton", "tons", 5) == "тонн");
	CHECK(T("{mass} of {cargo}") == "груз «{cargo}» ({mass})");
	// Ship info tab labels.
	CHECK(T("model:") == "модель:");
	CHECK(T("shields:") == "щиты:");
	CHECK(T("hull:") == "корпус:");
	CHECK(T("max speed:") == "максимальная скорость:");
	CHECK(T("heat") == "тепло");
	CHECK(T("capacity:") == "ёмкость:");
	CHECK(T("[empty]") == "[пусто]");
	CHECK(T("To purchase this <type> you must have <licenses>.")
		== "Чтобы купить <type>, вам нужны лицензии: <licenses>.");
	Translation::Reset();
}



TEST_CASE("Phrase translates literal text when it is emitted", "[Phrase][Translation]")
{
	Translation::Reset();
	REQUIRE(Translation::LoadString("msgid \"Hello\"\nmsgstr \"Привет\"\n", "ru"));
	const Phrase phrase(AsDataNode("phrase\n\tword\n\t\t\"Hello\"\n"));
	CHECK(phrase.Get() == "Привет");
	Translation::Reset();
}



TEST_CASE("Phrase uses the configured translation hook", "[Phrase][Translation]")
{
	Translation::Reset();
	const Phrase phrase(AsDataNode("phrase\n\tword\n\t\t\"Hello\"\n"));
	Phrase::SetTranslator([](const std::string &text) { return "[" + text + "]"; });
	CHECK(phrase.Get() == "[Hello]");
	Phrase::SetTranslator({});
	CHECK(phrase.Get() == "Hello");
	Translation::Reset();
}
