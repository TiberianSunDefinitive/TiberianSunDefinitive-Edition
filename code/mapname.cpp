// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "mapname.h"
#include "maptext.h"

#include <cstdint>
#include <vector>

namespace MapName {

namespace {

constexpr char32_t CP1252_HIGH[32] = {
	0x20AC, 0x0000, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
	0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x0000, 0x017D, 0x0000,
	0x0000, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
	0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x0000, 0x017E, 0x0178,
};


char Ascii_Lower(char ch) noexcept
{
	return (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch;
}


bool Same_Ascii_CI(std::string_view a, std::string_view b) noexcept
{
	if (a.size() != b.size()) return false;
	for (std::size_t i = 0; i < a.size(); ++i) {
		if (Ascii_Lower(a[i]) != Ascii_Lower(b[i])) return false;
	}
	return true;
}


bool Ends_With_CI(std::string_view s, std::string_view suffix) noexcept
{
	if (s.size() < suffix.size()) return false;
	return Same_Ascii_CI(s.substr(s.size() - suffix.size()), suffix);
}


bool Decode_Utf8(std::string_view text, std::vector<char32_t> & out)
{
	out.clear();
	out.reserve(text.size());
	std::size_t i = 0;
	while (i < text.size()) {
		unsigned char const b0 = static_cast<unsigned char>(text[i]);
		if (b0 < 0x80u) {
			out.push_back(b0);
			++i;
			continue;
		}
		if (b0 >= 0xC2u && b0 <= 0xDFu) {
			if (i + 1 >= text.size()) return false;
			unsigned char const b1 = static_cast<unsigned char>(text[i + 1]);
			if ((b1 & 0xC0u) != 0x80u) return false;
			out.push_back((static_cast<char32_t>(b0 & 0x1Fu) << 6) | static_cast<char32_t>(b1 & 0x3Fu));
			i += 2;
			continue;
		}
		if (b0 >= 0xE0u && b0 <= 0xEFu) {
			if (i + 2 >= text.size()) return false;
			unsigned char const b1 = static_cast<unsigned char>(text[i + 1]);
			unsigned char const b2 = static_cast<unsigned char>(text[i + 2]);
			if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u) return false;
			char32_t const cp = (static_cast<char32_t>(b0 & 0x0Fu) << 12)
				| (static_cast<char32_t>(b1 & 0x3Fu) << 6)
				| static_cast<char32_t>(b2 & 0x3Fu);
			if (cp < 0x800u || (cp >= 0xD800u && cp <= 0xDFFFu)) return false;
			out.push_back(cp);
			i += 3;
			continue;
		}
		if (b0 >= 0xF0u && b0 <= 0xF4u) {
			if (i + 3 >= text.size()) return false;
			unsigned char const b1 = static_cast<unsigned char>(text[i + 1]);
			unsigned char const b2 = static_cast<unsigned char>(text[i + 2]);
			unsigned char const b3 = static_cast<unsigned char>(text[i + 3]);
			if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u || (b3 & 0xC0u) != 0x80u) return false;
			char32_t const cp = (static_cast<char32_t>(b0 & 0x07u) << 18)
				| (static_cast<char32_t>(b1 & 0x3Fu) << 12)
				| (static_cast<char32_t>(b2 & 0x3Fu) << 6)
				| static_cast<char32_t>(b3 & 0x3Fu);
			if (cp < 0x10000u || cp > 0x10FFFFu) return false;
			out.push_back(cp);
			i += 4;
			continue;
		}
		return false;
	}
	return true;
}


// Accepts UTF-8 (from UI/tests) or Windows-1252 (from Keyboard::To_ASCII / existing INI files).
bool Decode_Title_Text(std::string_view text, std::vector<char32_t> & out, bool strict_cp1252)
{
	if (Decode_Utf8(text, out)) return true;
	out.clear();
	out.reserve(text.size());
	for (char ch : text) {
		unsigned char const u = static_cast<unsigned char>(ch);
		if (u < 0x80u) {
			out.push_back(u);
		} else if (u < 0xA0u) {
			char32_t const cp = CP1252_HIGH[u - 0x80u];
			if (cp == 0) {
				if (strict_cp1252) return false;
				continue;
			}
			out.push_back(cp);
		} else {
			out.push_back(u);
		}
	}
	return true;
}


std::optional<char> Encode_Cp1252(char32_t cp) noexcept
{
	if (cp >= 0x20u && cp <= 0x7Eu) return static_cast<char>(cp);
	if (cp >= 0xA0u && cp <= 0xFFu) return static_cast<char>(static_cast<unsigned char>(cp));
	for (std::size_t i = 0; i < 32; ++i) {
		if (CP1252_HIGH[i] != 0 && CP1252_HIGH[i] == cp) {
			return static_cast<char>(static_cast<unsigned char>(0x80u + i));
		}
	}
	return std::nullopt;
}


char const * Fold_To_Ascii(char32_t cp) noexcept
{
	switch (cp) {
	case 0x00C4: return "Ae";
	case 0x00E4: return "ae";
	case 0x00D6: return "Oe";
	case 0x00F6: return "oe";
	case 0x00DC: return "Ue";
	case 0x00FC: return "ue";
	case 0x00DF: return "ss";
	case 0x1E9E: return "SS";
	case 0x00C0: case 0x00C1: case 0x00C2: case 0x00C3: case 0x00C5: return "A";
	case 0x00E0: case 0x00E1: case 0x00E2: case 0x00E3: case 0x00E5: return "a";
	case 0x00C6: return "AE";
	case 0x00E6: return "ae";
	case 0x00C7: return "C";
	case 0x00E7: return "c";
	case 0x00C8: case 0x00C9: case 0x00CA: case 0x00CB: return "E";
	case 0x00E8: case 0x00E9: case 0x00EA: case 0x00EB: return "e";
	case 0x00CC: case 0x00CD: case 0x00CE: case 0x00CF: return "I";
	case 0x00EC: case 0x00ED: case 0x00EE: case 0x00EF: return "i";
	case 0x00D0: return "D";
	case 0x00F0: return "d";
	case 0x00D1: return "N";
	case 0x00F1: return "n";
	case 0x00D2: case 0x00D3: case 0x00D4: case 0x00D5: case 0x00D8: return "O";
	case 0x00F2: case 0x00F3: case 0x00F4: case 0x00F5: case 0x00F8: return "o";
	case 0x0152: return "OE";
	case 0x0153: return "oe";
	case 0x00D9: case 0x00DA: case 0x00DB: return "U";
	case 0x00F9: case 0x00FA: case 0x00FB: return "u";
	case 0x00DD: case 0x0178: return "Y";
	case 0x00FD: case 0x00FF: return "y";
	case 0x0160: return "S";
	case 0x0161: return "s";
	case 0x017D: return "Z";
	case 0x017E: return "z";
	case 0x00DE: return "Th";
	case 0x00FE: return "th";
	case 0x0192: return "f";
	case 0x2013: case 0x2014: return "-";
	case 0x2018: case 0x2019: return "'";
	case 0x00A0: return " ";
	default: return nullptr;
	}
}


bool Is_Forbidden_File_Char(char ch) noexcept
{
	unsigned char const u = static_cast<unsigned char>(ch);
	if (u < 0x20u || u == 0x7Fu) return true;
	return ch == '<' || ch == '>' || ch == ':' || ch == '"' || ch == '/' || ch == '\\' || ch == '|' || ch == '?' || ch == '*';
}


void Trim_Edge_Dots_And_Spaces(std::string & s)
{
	std::size_t start = 0;
	while (start < s.size() && (s[start] == ' ' || s[start] == '.')) ++start;
	if (start > 0) s.erase(0, start);
	while (!s.empty() && (s.back() == ' ' || s.back() == '.')) s.pop_back();
}


std::string_view Base_Name(std::string_view path) noexcept
{
	std::size_t const sep = path.find_last_of("\\/");
	return sep == std::string_view::npos ? path : path.substr(sep + 1);
}


std::string_view Map_Stem(std::string_view name) noexcept
{
	if (name.size() > 4 && (Ends_With_CI(name, ".map") || Ends_With_CI(name, ".mpr"))) {
		return name.substr(0, name.size() - 4);
	}
	return name;
}


bool Matches_Stock_Entry(std::string_view target_base, std::string_view target_stem, std::string_view entry) noexcept
{
	std::string_view const entry_base = Base_Name(entry);
	if (entry_base.empty()) return false;
	if (Same_Ascii_CI(target_base, entry_base)) return true;
	return Same_Ascii_CI(target_stem, Map_Stem(entry_base));
}


bool Match_Folder_Prefix(std::string_view path, std::string_view folder, std::string_view & rest) noexcept
{
	if (path.size() <= folder.size()) return false;
	for (std::size_t i = 0; i < folder.size(); ++i) {
		char const a = (path[i] == '/') ? '\\' : Ascii_Lower(path[i]);
		char const b = Ascii_Lower(folder[i]);
		if (a != b) return false;
	}
	rest = path.substr(folder.size());
	return true;
}


bool Is_Safe_Map_File_Name(std::string_view name) noexcept
{
	if (name.size() <= 4 || name.size() > 255) return false;
	if (name.back() == ' ' || name.back() == '.') return false;
	if (!Ends_With_CI(name, ".map") && !Ends_With_CI(name, ".mpr")) return false;
	for (char ch : name) {
		if (Is_Forbidden_File_Char(ch)) return false;
	}
	std::string_view const stem = name.substr(0, name.size() - 4);
	if (stem.empty() || stem == "." || stem == ".." || stem.back() == ' ' || stem.back() == '.') return false;
	return !Is_Reserved_Device(name);
}

}


bool Is_Reserved_Device(std::string_view name) noexcept
{
	std::size_t const dot = name.find('.');
	std::string_view stem = (dot == std::string_view::npos) ? name : name.substr(0, dot);
	while (!stem.empty() && stem.back() == ' ') stem.remove_suffix(1);
	if (stem.empty()) return false;

	for (std::string_view const dev : {"CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$"}) {
		if (Same_Ascii_CI(stem, dev)) return true;
	}
	if (stem.size() == 4 && (Same_Ascii_CI(stem.substr(0, 3), "COM") || Same_Ascii_CI(stem.substr(0, 3), "LPT"))) {
		char const d = stem[3];
		if ((d >= '0' && d <= '9') || d == '\xB9' || d == '\xB2' || d == '\xB3') return true;
	}
	return false;
}


std::string File_Name(std::string_view title)
{
	std::vector<char32_t> cps;
	Decode_Title_Text(title, cps, false);

	std::string stem;
	stem.reserve(cps.size());
	auto push_space = [&]() {
		if (!stem.empty() && stem.back() != ' ') stem.push_back(' ');
	};

	for (char32_t const cp : cps) {
		if (cp == ' ' || cp == '\t' || cp == '\r' || cp == '\n') {
			push_space();
			continue;
		}
		if (cp < 0x20u || cp == 0x7Fu) continue;
		if (cp <= 0x7Eu) {
			char const ch = static_cast<char>(cp);
			if (Is_Forbidden_File_Char(ch)) {
				push_space();
			} else {
				stem.push_back(ch);
			}
			continue;
		}
		if (char const * folded = Fold_To_Ascii(cp)) {
			for (char const * p = folded; *p != '\0'; ++p) {
				if (*p == ' ') push_space();
				else stem.push_back(*p);
			}
		}
	}

	// Strip an explicit .map suffix before removing leading dots so bare ".map" becomes empty.
	while (!stem.empty() && stem.front() == ' ') stem.erase(stem.begin());
	while (!stem.empty() && (stem.back() == ' ' || stem.back() == '.')) stem.pop_back();
	if (Ends_With_CI(stem, ".map")) {
		stem.resize(stem.size() - 4);
	}
	Trim_Edge_Dots_And_Spaces(stem);
	if (stem.size() > MAX_STEM_LEN) {
		stem.resize(MAX_STEM_LEN);
		Trim_Edge_Dots_And_Spaces(stem);
	}
	if (stem.empty() || Is_Reserved_Device(stem)) return {};

	stem.append(".map");
	return stem;
}


std::optional<std::string> Encode_Title(std::string_view title)
{
	std::vector<char32_t> cps;
	if (!Decode_Title_Text(title, cps, true)) return std::nullopt;

	std::size_t first = 0;
	while (first < cps.size() && cps[first] == U' ') ++first;
	std::size_t last = cps.size();
	while (last > first && cps[last - 1] == U' ') --last;
	if (first == last) return std::nullopt;

	std::string encoded;
	encoded.reserve(last - first);
	for (std::size_t i = first; i < last; ++i) {
		char32_t const cp = cps[i];
		if (cp < 0x20u || cp == 0x7Fu || cp == U';') return std::nullopt;
		auto const byte = Encode_Cp1252(cp);
		if (!byte.has_value()) return std::nullopt;
		encoded.push_back(*byte);
		if (encoded.size() > MAX_TITLE_LEN) return std::nullopt;
	}
	return encoded;
}


bool Is_Stock_Name(std::string_view file_name, std::span<std::string const> stock_names) noexcept
{
	std::string_view const base = Base_Name(file_name);
	if (base.empty()) return false;
	std::string_view const stem = Map_Stem(base);
	for (std::string const & entry : stock_names) {
		if (Matches_Stock_Entry(base, stem, entry)) return true;
	}
	return false;
}


bool Is_Stock_Name(std::string_view file_name, std::span<std::string_view const> stock_names) noexcept
{
	std::string_view const base = Base_Name(file_name);
	if (base.empty()) return false;
	std::string_view const stem = Map_Stem(base);
	for (std::string_view const entry : stock_names) {
		if (Matches_Stock_Entry(base, stem, entry)) return true;
	}
	return false;
}


std::optional<std::string_view> Own_File_Name(std::string_view scenario_name) noexcept
{
	std::string_view rest;
	if (Match_Folder_Prefix(scenario_name, MISSION_FOLDER, rest)
		|| Match_Folder_Prefix(scenario_name, BATTLE_FOLDER, rest)) {
		if (Is_Safe_Map_File_Name(rest)) return rest;
	}
	return std::nullopt;
}


bool Is_Own_Path(std::string_view scenario_name, std::span<std::string const> stock_names) noexcept
{
	auto const bare = Own_File_Name(scenario_name);
	return bare.has_value() && !Is_Stock_Name(*bare, stock_names);
}


bool Is_Own_Path(std::string_view scenario_name, std::span<std::string_view const> stock_names) noexcept
{
	auto const bare = Own_File_Name(scenario_name);
	return bare.has_value() && !Is_Stock_Name(*bare, stock_names);
}


std::optional<std::string> Prepare_Text(std::string_view bytes, std::string_view title)
{
	auto const encoded = Encode_Title(title);
	if (!encoded.has_value()) return std::nullopt;
	if (bytes.empty() || bytes.find('\0') != std::string_view::npos) return std::nullopt;

	// INIClass::Is_A_Section rejects leading UTF-8 BOM bytes, dropping the first section (ini.cpp:2197).
	if (bytes.size() >= 3 && bytes[0] == '\xEF' && bytes[1] == '\xBB' && bytes[2] == '\xBF') {
		bytes.remove_prefix(3);
	}
	if (bytes.empty()) return std::nullopt;

	MapText::Document doc{std::string(bytes)};
	if (!doc.Has("Basic") || !doc.Has("Map") || doc.Entries("Map").empty()) return std::nullopt;

	doc.Set("Basic", "Name", *encoded);
	doc.Set("Basic", "Official", "no");
	doc.Remove_Section("Digest");

	if (doc.Get("Basic", "Name") != *encoded || doc.Get("Basic", "Official") != "no" || doc.Has("Digest")) {
		return std::nullopt;
	}
	return doc.Bytes();
}

}
