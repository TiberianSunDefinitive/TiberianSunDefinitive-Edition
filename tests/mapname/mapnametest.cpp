// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "mapname.h"
#include "maptext.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

int Failures = 0;
int Passed = 0;

void Check(bool ok, char const * what)
{
	if (ok) {
		++Passed;
	} else {
		std::printf("FAILED: %s\n", what);
		++Failures;
	}
}


std::string Read_File(std::filesystem::path const & path)
{
	std::ifstream file(path, std::ios::binary);
	if (!file) return {};
	file.seekg(0, std::ios::end);
	std::streamoff const size = file.tellg();
	if (size <= 0) return {};
	file.seekg(0, std::ios::beg);
	std::string bytes(static_cast<std::size_t>(size), '\0');
	file.read(bytes.data(), size);
	return bytes;
}


std::vector<std::string> Split_Lines(std::string_view text)
{
	std::vector<std::string> lines;
	std::size_t pos = 0;
	while (pos < text.size()) {
		std::size_t const lf = text.find('\n', pos);
		std::size_t const end = (lf == std::string_view::npos) ? text.size() : lf + 1;
		lines.emplace_back(text.substr(pos, end - pos));
		pos = end;
	}
	return lines;
}


bool Ends_With_Map(std::filesystem::path const & path)
{
	std::string ext = path.extension().string();
	for (char & ch : ext) {
		if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
	}
	return ext == ".map";
}


bool Has_Utf8_Bom(std::string_view bytes)
{
	return bytes.size() >= 3 && bytes[0] == '\xEF' && bytes[1] == '\xBB' && bytes[2] == '\xBF';
}


bool All_Lines_Crlf(std::string_view bytes)
{
	for (std::size_t i = 0; i < bytes.size(); ++i) {
		if (bytes[i] == '\n' && (i == 0 || bytes[i - 1] != '\r')) return false;
	}
	return true;
}


void File_Names()
{
	// Plain names and redundant .map suffix.
	Check(MapName::File_Name("Red Valley") == "Red Valley.map", "plain title keeps spaces and adds .map");
	Check(MapName::File_Name("Red Valley.map") == "Red Valley.map", "trailing .map is not doubled");
	Check(MapName::File_Name("Red Valley.MAP") == "Red Valley.map", "uppercase trailing .MAP is not doubled");
	Check(MapName::File_Name("  Red   Valley  ") == "Red Valley.map", "outer and repeated spaces collapse");

	// Umlauts and diacritics in both UTF-8 and Windows-1252.
	Check(MapName::File_Name("\xC3\x9C""bung") == "Uebung.map", "UTF-8 capital umlaut folds to ASCII");
	Check(MapName::File_Name("\xDC""bung") == "Uebung.map", "CP-1252 capital umlaut folds to ASCII");
	Check(MapName::File_Name("\xC3\x96""dland & Stra\xC3\x9F""e") == "Oedland & Strasse.map", "UTF-8 umlaut and eszett fold cleanly");
	Check(MapName::File_Name("\xD6""dland & Stra\xDF""e") == "Oedland & Strasse.map", "CP-1252 umlaut and eszett fold cleanly");
	Check(MapName::File_Name("\xC3\x84\xC3\x96\xC3\x9C") == "AeOeUe.map", "umlaut-only title yields usable ASCII name");
	Check(MapName::File_Name("Caf\xC3\xA9") == "Cafe.map", "accented Latin letter folds to ASCII");

	// Slashes and characters Windows forbids.
	Check(MapName::File_Name("North/South") == "North South.map", "forward slash replaced cleanly");
	Check(MapName::File_Name("A\\B/C:D*E?F\"G<H>I|J") == "A B C D E F G H I J.map", "all Windows forbidden chars removed");
	Check(MapName::File_Name("../secret") == "secret.map", "parent traversal prefix stripped");
	Check(MapName::File_Name("..\\..\\windows\\foo") == "windows foo.map", "backslash traversal stripped");
	Check(MapName::File_Name("///\\\\\\").empty(), "slashes alone leave nothing usable");
	Check(MapName::File_Name("<>:\"/\\|?*").empty(), "forbidden characters alone leave nothing usable");

	// Reserved Windows device names in any case or with extensions/spaces.
	Check(MapName::File_Name("CON").empty(), "CON refused");
	Check(MapName::File_Name("con").empty(), "lowercase con refused");
	Check(MapName::File_Name("Con ").empty(), "CON with trailing blank refused");
	Check(MapName::File_Name("CON.").empty(), "CON with trailing dot refused");
	Check(MapName::File_Name("CON.txt").empty(), "CON with extension refused");
	Check(MapName::File_Name("CON.map").empty(), "CON.map refused");
	Check(MapName::File_Name("CON .extra").empty(), "CON with space before dot refused");
	Check(MapName::File_Name("PRN").empty(), "PRN refused");
	Check(MapName::File_Name("aux").empty(), "aux refused");
	Check(MapName::File_Name("NUL").empty(), "NUL refused");
	Check(MapName::File_Name("COM1").empty(), "COM1 refused");
	Check(MapName::File_Name("com9").empty(), "com9 refused");
	Check(MapName::File_Name("LPT1").empty(), "LPT1 refused");
	Check(MapName::File_Name("lpt9").empty(), "lpt9 refused");
	Check(MapName::File_Name("CONIN$").empty(), "CONIN$ refused");
	Check(MapName::File_Name("CONOUT$").empty(), "CONOUT$ refused");
	Check(MapName::File_Name("CONWAY") == "CONWAY.map", "name starting with CON is allowed");
	Check(MapName::File_Name("COM10") == "COM10.map", "COM10 is allowed");
	Check(MapName::File_Name("A.CON") == "A.CON.map", "CON after a dot is allowed");

	// Dots, a..b, blanks, empty.
	Check(MapName::File_Name("a..b") == "a..b.map", "internal double dot a..b stays valid");
	Check(MapName::File_Name("..a..b..") == "a..b.map", "leading and trailing dots stripped around a..b");
	Check(MapName::File_Name("trailing...") == "trailing.map", "trailing dots stripped");
	Check(MapName::File_Name("trailing   ") == "trailing.map", "trailing blanks stripped");
	Check(MapName::File_Name("trailing. . ") == "trailing.map", "mixed trailing dots and blanks stripped");
	Check(MapName::File_Name("").empty(), "empty title yields empty file name");
	Check(MapName::File_Name("   \t\r\n  ").empty(), "blanks alone yield empty file name");
	Check(MapName::File_Name(".").empty(), "single dot yields empty file name");
	Check(MapName::File_Name("..").empty(), "double dot yields empty file name");
	Check(MapName::File_Name("...").empty(), "only dots yield empty file name");
	Check(MapName::File_Name(" . . . ").empty(), "dots and blanks yield empty file name");
	Check(MapName::File_Name(".map").empty(), "bare .map extension yields empty file name");

	// Very long names (200 letters).
	std::string const long_200(200, 'a');
	std::string const long_name = MapName::File_Name(long_200);
	Check(long_name == std::string(MapName::MAX_STEM_LEN, 'a') + ".map", "200-letter name bounded cleanly");

	std::string const long_edge = std::string(MapName::MAX_STEM_LEN - 1, 'x') + "...   " + std::string(150, 'y');
	Check(MapName::File_Name(long_edge) == std::string(MapName::MAX_STEM_LEN - 1, 'x') + ".map",
		"truncation trims trailing dots and spaces at cut boundary");

	std::string long_umlauts;
	for (int i = 0; i < 200; ++i) long_umlauts += "\xC3\xBC";
	std::string const long_umlaut_name = MapName::File_Name(long_umlauts);
	Check(!long_umlaut_name.empty() && long_umlaut_name.size() <= MapName::MAX_STEM_LEN + 4,
		"200 UTF-8 umlauts fold and bound cleanly");
}


void Title_Encoding()
{
	// Length limit: DESCRIP_MAX - 1 == 43.
	std::string const max_ok(MapName::MAX_TITLE_LEN, 'A');
	std::string const too_long(MapName::MAX_TITLE_LEN + 1, 'A');
	Check(MapName::Encode_Title(max_ok) == max_ok, "43-byte ASCII title accepted");
	Check(!MapName::Encode_Title(too_long).has_value(), "44-byte ASCII title refused");
	Check(!MapName::Encode_Title(std::string(200, 'A')).has_value(), "200-letter title refused for Basic Name");

	// Trimming, empty, control characters, semicolon.
	Check(MapName::Encode_Title("  Bridgehead  ") == "Bridgehead", "surrounding spaces trimmed");
	Check(!MapName::Encode_Title("").has_value(), "empty title refused");
	Check(!MapName::Encode_Title("   ").has_value(), "blank title refused");
	Check(!MapName::Encode_Title("Bad;Title").has_value(), "semicolon refused");
	Check(!MapName::Encode_Title("Line1\nLine2").has_value(), "newline refused");
	Check(!MapName::Encode_Title("Tab\tHere").has_value(), "tab refused");

	// UTF-8 -> Windows-1252 and CP-1252 passthrough.
	Check(MapName::Encode_Title("\xC3\x9C""berfall") == "\xDC""berfall", "UTF-8 umlaut converted to Windows-1252");
	Check(MapName::Encode_Title("\xDC""berfall") == "\xDC""berfall", "CP-1252 umlaut accepted as-is");
	Check(MapName::Encode_Title("Stra\xC3\x9F""e") == "Stra\xDF""e", "UTF-8 eszett converted to Windows-1252");

	std::string umlauts_43;
	for (std::size_t i = 0; i < MapName::MAX_TITLE_LEN; ++i) umlauts_43 += "\xC3\x9C";
	auto const enc_43 = MapName::Encode_Title(umlauts_43);
	Check(enc_43.has_value() && enc_43->size() == MapName::MAX_TITLE_LEN, "43 UTF-8 umlauts fit in 43 CP-1252 bytes");
	Check(!MapName::Encode_Title(umlauts_43 + "\xC3\x9C").has_value(), "44 UTF-8 umlauts refused");

	// Characters outside Windows-1252 and BOM refused.
	Check(!MapName::Encode_Title("\xD0\x9A\xD0\xB0\xD1\x80\xD1\x82\xD0\xB0").has_value(), "Cyrillic title refused");
	Check(!MapName::Encode_Title("\xE5\x9C\xB0\xE5\x9B\xB3").has_value(), "CJK title refused");
	Check(!MapName::Encode_Title("\xEF\xBB\xBF""Map").has_value(), "UTF-8 BOM in title refused");
	Check(!MapName::Encode_Title("Bad\x81""Byte").has_value(), "undefined CP-1252 byte 0x81 refused");
}


void Stock_And_Own_Paths()
{
	std::vector<std::string> const stock = {
		"GDI1A",
		"1ICE6.MAP",
		"duel.mpr",
		"Maps\\SEISMIC.MAP",
		"FSNOD09",
		"RULES.INI",
	};

	// Case-insensitive stock checks with caller-supplied list.
	Check(MapName::Is_Stock_Name("gdi1a.map", stock), "lowercase stock mission matches uppercase stem");
	Check(MapName::Is_Stock_Name("GDI1A.MAP", stock), "uppercase stock mission matches");
	Check(MapName::Is_Stock_Name("GdI1a.mPr", stock), "mixed-case .mpr matches stock stem");
	Check(MapName::Is_Stock_Name("1ice6.map", stock), "stock .MAP matches lowercase .map");
	Check(MapName::Is_Stock_Name("DUEL.MAP", stock), "stock .mpr blocks .MAP of same stem");
	Check(MapName::Is_Stock_Name("seismic.map", stock), "stock path entry matches bare file name");
	Check(MapName::Is_Stock_Name("Maps\\Custom\\fsnod09.map", stock), "stock check strips folder prefix");
	Check(MapName::Is_Stock_Name("Maps\\Custom\\Missions\\FSNOD09.map", stock), "stock check catches mission folder too");
	Check(!MapName::Is_Stock_Name("gdi1a_edit.map", stock), "derived custom name is not stock");
	Check(!MapName::Is_Stock_Name("rules.map", stock), "non-map stock entry RULES.INI does not block rules.map");
	Check(!MapName::Is_Stock_Name("", stock), "empty name is not stock");

	// Own-folder rules.
	Check(MapName::Is_Own_Path("Maps\\Custom\\My Battle.map", stock), "battle in Maps\\Custom is own");
	Check(MapName::Is_Own_Path("maps\\custom\\my battle.map", stock), "case-insensitive folder is own");
	Check(MapName::Is_Own_Path("Maps/Custom/My Battle.map", stock), "forward-slash folder is own");
	Check(MapName::Is_Own_Path("Maps\\Custom\\Missions\\My Mission.map", stock), "mission in Maps\\Custom\\Missions is own");
	Check(MapName::Is_Own_Path("Maps\\Custom\\a..b.map", stock), "a..b.map inside Maps\\Custom is own");
	Check(MapName::Is_Own_Path("Maps\\Custom\\My Battle.mpr", stock), ".mpr inside Maps\\Custom is own");

	Check(!MapName::Is_Own_Path("Maps\\Custom\\GDI1A.map", stock), "stock map inside Maps\\Custom is not own");
	Check(!MapName::Is_Own_Path("Maps\\Custom\\Missions\\fsnod09.map", stock), "stock mission inside Missions is not own");
	Check(!MapName::Is_Own_Path("GDI1A.MAP", stock), "root file is not own");
	Check(!MapName::Is_Own_Path("My Battle.map", stock), "bare filename outside folder is not own");
	Check(!MapName::Is_Own_Path("Maps\\My Battle.map", stock), "Maps root is not own");
	Check(!MapName::Is_Own_Path("Maps\\Custom\\Sub\\My Battle.map", stock), "nested subfolder is not own");
	Check(!MapName::Is_Own_Path("Maps\\Custom\\Missions\\Sub\\My.map", stock), "nested mission subfolder is not own");
	Check(!MapName::Is_Own_Path("Maps\\Custom\\..\\My Battle.map", stock), "traversal out of Maps\\Custom is not own");
	Check(!MapName::Is_Own_Path("C:\\Maps\\Custom\\My Battle.map", stock), "drive-letter path is not own");
	Check(!MapName::Is_Own_Path("\\Maps\\Custom\\My Battle.map", stock), "leading slash path is not own");
	Check(!MapName::Is_Own_Path("Maps\\Custom\\CON.map", stock), "reserved device name is not own");
	Check(!MapName::Is_Own_Path("Maps\\Custom\\My Battle.map.bak", stock), "backup file is not own");
	Check(!MapName::Is_Own_Path("Maps\\Custom\\.map", stock), "empty stem .map is not own");
	Check(!MapName::Is_Own_Path("Maps\\Custom\\..map", stock), "dot stem ..map is not own");
	Check(!MapName::Is_Own_Path("Maps\\Custom\\My.map:stream", stock), "alternate data stream is not own");
	Check(!MapName::Is_Own_Path("Cache\\ModeMaps\\foo.map", stock), "mode map cache is not own");
}


void Synthetic_Text_Edits()
{
	// Non-map inputs rejected.
	Check(!MapName::Prepare_Text("", "Valid").has_value(), "empty bytes rejected as not a map");
	Check(!MapName::Prepare_Text("[RandomMap]\r\nSeed=1\r\n", "Valid").has_value(), ".SED file rejected as not a map");
	Check(!MapName::Prepare_Text("[Basic]\r\nName=Only\r\n", "Valid").has_value(), "missing [Map] rejected");
	Check(!MapName::Prepare_Text("[Basic]\r\nName=Only\r\n[Map]\r\n", "Valid").has_value(), "empty [Map] rejected");
	Check(!MapName::Prepare_Text("[Map]\r\nSize=0,0,50,50\r\n", "Valid").has_value(), "missing [Basic] rejected");
	std::string const nul_map = std::string("[Basic]\r\nName=X\r\n[Map]\r\nSize=0,0,10,10\r\n") + '\0';
	Check(!MapName::Prepare_Text(nul_map, "Valid").has_value(), "NUL byte rejected");

	// BOM stripped, LF line endings preserved verbatim.
	std::string const bom_lf =
		"\xEF\xBB\xBF"
		"[Basic]\n"
		"Name=Old\n"
		"Official=yes\n"
		"\n"
		"[Map]\n"
		"Size=0,0,50,50\n"
		"Theater=TEMPERATE\n"
		"\n"
		"[Digest]\n"
		"1=abc=\n";

	auto const edited = MapName::Prepare_Text(bom_lf, "New LF");
	Check(edited.has_value(), "BOM + LF map accepted");
	if (edited.has_value()) {
		Check(!Has_Utf8_Bom(*edited), "UTF-8 BOM stripped");
		Check(edited->find('\r') == std::string::npos, "LF line endings preserved without CR");
		std::string const expected =
			"[Basic]\n"
			"Name=New LF\n"
			"Official=no\n"
			"\n"
			"[Map]\n"
			"Size=0,0,50,50\n"
			"Theater=TEMPERATE\n";
		Check(*edited == expected, "only Basic Name, Basic Official, and Digest changed on LF map");
	}
}


void Verify_Corpus_Map(std::filesystem::path const & path, std::string_view new_title, std::string_view expected_stored)
{
	std::string const orig = Read_File(path);
	Check(!orig.empty(), "corpus map readable");
	if (orig.empty()) return;

	auto const out = MapName::Prepare_Text(orig, new_title);
	Check(out.has_value(), "Prepare_Text succeeds on corpus map");
	if (!out.has_value()) return;

	Check(!Has_Utf8_Bom(*out), "corpus output has no BOM");
	Check(All_Lines_Crlf(*out), "corpus output preserves CRLF line endings");

	MapText::Document const doc(*out);
	Check(doc.Get("Basic", "Name") == expected_stored, "corpus output has new [Basic] Name");
	Check(doc.Get("Basic", "Official") == "no", "corpus output has [Basic] Official=no");
	Check(!doc.Has("Digest"), "corpus output removed [Digest]");

	// Exact line-by-line diff: only Basic Name, Basic Official, and the [Digest] block may differ.
	std::vector<std::string> const orig_lines = Split_Lines(orig);
	std::vector<std::string> const out_lines = Split_Lines(*out);

	std::vector<std::string> expected_orig;
	expected_orig.reserve(orig_lines.size());
	bool in_digest = false;
	for (std::size_t i = 0; i < orig_lines.size(); ++i) {
		std::string const & line = orig_lines[i];
		if (line == "[Digest]\r\n" || line == "[Digest]\n" || line == "[Digest]") {
			// Document::Remove_Section also removes the one blank separator line above a trailing [Digest].
			if (!expected_orig.empty() && (expected_orig.back() == "\r\n" || expected_orig.back() == "\n")) {
				expected_orig.pop_back();
			}
			in_digest = true;
			continue;
		}
		if (in_digest) {
			if (!line.empty() && line[0] == '[') {
				in_digest = false;
			} else {
				continue;
			}
		}
		expected_orig.push_back(line);
	}

	bool same_count = (expected_orig.size() == out_lines.size());
	Check(same_count, "corpus line count matches after removing [Digest]");
	if (!same_count) return;

	int changed = 0;
	bool saw_name = false;
	bool saw_official = false;
	bool unexpected_diff = false;
	std::string current_sec;

	for (std::size_t i = 0; i < out_lines.size(); ++i) {
		std::string const & before = expected_orig[i];
		std::string const & after = out_lines[i];
		if (!before.empty() && before.front() == '[') {
			std::size_t const close = before.find(']');
			if (close != std::string::npos) current_sec = before.substr(1, close - 1);
		}
		if (before == after) continue;
		++changed;
		if (current_sec == "Basic" && after == "Name=" + std::string(expected_stored) + "\r\n") {
			saw_name = true;
		} else if (current_sec == "Basic" && after == "Official=no\r\n") {
			saw_official = true;
		} else {
			unexpected_diff = true;
			std::printf("UNEXPECTED DIFF in %s line %zu: [%s] -> [%s]\n",
				path.filename().string().c_str(), i + 1, before.c_str(), after.c_str());
		}
	}

	Check(!unexpected_diff && changed == 2 && saw_name && saw_official,
		"corpus map differs only in [Basic] Name, [Basic] Official, and removed [Digest]");
}


void Corpus_Five_Maps()
{
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4996)
#endif
	char const * env = std::getenv("MAP_CORPUS");
#ifdef _MSC_VER
#pragma warning(pop)
#endif
	if (env == nullptr || env[0] == '\0') {
		std::printf("Corpus skipped: MAP_CORPUS is not set.\n");
		return;
	}
	std::filesystem::path const root(env);
	std::error_code ec;
	if (!std::filesystem::exists(root, ec) || !std::filesystem::is_directory(root, ec)) {
		std::printf("Corpus skipped: folder not found (%s).\n", env);
		return;
	}

	std::vector<std::filesystem::path> chosen;
	char const * const preferred[] = {
		"firestorm/1ice6.map",
		"missions/fsnod02.map",
		"missions/gdi9a.map",
		"tiberian-sun/access.map",
		"tiberian-sun/tunnel.map",
	};
	for (char const * rel : preferred) {
		std::filesystem::path p = root / rel;
		if (std::filesystem::is_regular_file(p, ec)) chosen.push_back(p);
	}
	if (chosen.size() < 5) {
		chosen.clear();
		for (auto const & entry : std::filesystem::recursive_directory_iterator(root, ec)) {
			if (entry.is_regular_file(ec) && Ends_With_Map(entry.path())) chosen.push_back(entry.path());
		}
		std::sort(chosen.begin(), chosen.end());
		if (chosen.size() > 5) chosen.resize(5);
	}

	Check(chosen.size() == 5, "five corpus maps available");
	for (std::size_t i = 0; i < chosen.size(); ++i) {
		if (i == 4) {
			Verify_Corpus_Map(chosen[i], "\xC3\x9C""berfall Test", "\xDC""berfall Test");
		} else {
			Verify_Corpus_Map(chosen[i], "Edited Copy " + std::to_string(i + 1), "Edited Copy " + std::to_string(i + 1));
		}
	}
	std::printf("Corpus: %zu maps verified.\n", chosen.size());
}

}


int main()
{
	File_Names();
	Title_Encoding();
	Stock_And_Own_Paths();
	Synthetic_Text_Edits();
	Corpus_Five_Maps();
	std::printf("MapName: %d checks passed, %d failed.\n", Passed, Failures);
	return Failures == 0 ? 0 : 1;
}
