// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"

#include "landbrush.h"

#include "_mixfile.h"
#include "_theater.h"
#include "ccfile.h"
#include "globals.h"
#include "isotype.h"
#include "landbook.h"
#include "mixfile.h"
#include "palette.h"
#include "rawfile.h"
#include "scenario.h"
#include "theatertraits.h"

#include <array>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace LandBrush {

namespace {

std::string Upper_Ascii(std::string_view s)
{
	std::string out(s.size(), '\0');
	for (std::size_t i = 0; i < s.size(); ++i) {
		unsigned char const u = static_cast<unsigned char>(s[i]);
		out[i] = static_cast<char>((u >= 'a' && u <= 'z') ? (u - ('a' - 'A')) : u);
	}
	return out;
}

std::string_view Trim(std::string_view s) noexcept
{
	while (!s.empty() && static_cast<unsigned char>(s.front()) <= 32) s.remove_prefix(1);
	while (!s.empty() && static_cast<unsigned char>(s.back()) <= 32) s.remove_suffix(1);
	return s;
}

bool Equals_NoCase(std::string_view a, std::string_view b) noexcept
{
	if (a.size() != b.size()) return false;
	for (std::size_t i = 0; i < a.size(); ++i) {
		unsigned char ca = static_cast<unsigned char>(a[i]);
		unsigned char cb = static_cast<unsigned char>(b[i]);
		if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca + ('a' - 'A'));
		if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb + ('a' - 'A'));
		if (ca != cb) return false;
	}
	return true;
}

bool Parse_Int(std::string_view s, int & out) noexcept
{
	s = Trim(s);
	if (s.empty()) return false;
	if (s.front() == '+') s.remove_prefix(1);
	if (s.empty()) return false;
	int v = 0;
	auto const [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
	if (ec != std::errc{} || ptr != s.data() + s.size()) return false;
	out = v;
	return true;
}

bool Read_CC_Text(char const * filename, std::string & out)
{
	out.clear();
	CCFileClass file(filename);
	if (!file.Is_Available()) return false;
	int const size = file.Size();
	if (size <= 0) return false;
	out.resize(static_cast<std::size_t>(size));
	return file.Read(out.data(), size) == size;
}

struct MixStreamCache {
	struct Entry {
		MFCD * Mix = nullptr;
		std::unique_ptr<CCFileClass> Stream;
	};
	std::vector<Entry> Entries;

	CCFileClass * Get_Or_Open(MFCD * mixfile)
	{
		if (mixfile == nullptr) return nullptr;
		for (Entry const & e : Entries) {
			if (e.Mix == mixfile) return e.Stream.get();
		}
		auto opened = std::make_unique<CCFileClass>(mixfile->Filename);
		if (!opened->Open(FileClass::READ)) {
			opened.reset();
		} else if (!opened->Is_Resident()) {
			opened->Bias(0);
		}
		CCFileClass * raw = opened.get();
		Entries.push_back({mixfile, std::move(opened)});
		return raw;
	}
};

void Scan_Loose_Dir(std::string const & dir, std::unordered_map<std::string, std::string> & loose)
{
	if (dir.empty()) return;
	std::error_code ec;
	for (auto const & entry : std::filesystem::directory_iterator(dir, ec)) {
		if (ec || !entry.is_regular_file(ec)) continue;
		std::string const name = Upper_Ascii(entry.path().filename().string());
		loose.emplace(name, entry.path().string());
	}
}

std::unordered_map<std::string, std::string> Collect_Loose_Files()
{
	std::unordered_map<std::string, std::string> loose;
	std::error_code ec;
	std::filesystem::path const cwd = std::filesystem::current_path(ec);
	if (!ec) {
		Scan_Loose_Dir(cwd.string(), loose);
	}
	for (int idx = 0; ; ++idx) {
		char const * const sp = CDFileClass::Search_Path(idx);
		if (sp == nullptr) break;
		Scan_Loose_Dir(sp, loose);
	}
	return loose;
}

struct SetFileInfo {
	std::string FileName = "TILE";
	int NonMarbleMadness = -1;
};

// Maps TileSet%04d section number -> FileName / NonMarbleMadness as fallback if IsometricTileTypes lacks Filename.
std::unordered_map<int, SetFileInfo> Parse_Set_File_Names(std::string_view control_ini)
{
	std::unordered_map<int, SetFileInfo> map;
	int cur_set = -1;
	std::size_t pos = 0;
	while (pos < control_ini.size()) {
		std::size_t nl = control_ini.find('\n', pos);
		if (nl == std::string_view::npos) nl = control_ini.size();
		std::string_view line = control_ini.substr(pos, nl - pos);
		pos = nl + 1;
		std::size_t const semi = line.find(';');
		if (semi != std::string_view::npos) line = line.substr(0, semi);
		line = Trim(line);
		if (line.empty()) continue;
		if (line.front() == '[') {
			std::size_t const close = line.find(']');
			if (close == std::string_view::npos) {
				cur_set = -1;
				continue;
			}
			std::string_view const name = Trim(line.substr(1, close - 1));
			if (name.size() > 7 && Equals_NoCase(name.substr(0, 7), "TileSet")) {
				int sid = -1;
				if (Parse_Int(name.substr(7), sid) && sid >= 0) {
					cur_set = sid;
					map.try_emplace(sid, SetFileInfo{});
					continue;
				}
			}
			cur_set = -1;
			continue;
		}
		if (cur_set < 0) continue;
		std::size_t const eq = line.find('=');
		if (eq == std::string_view::npos) continue;
		std::string_view const key = Trim(line.substr(0, eq));
		std::string_view const val = Trim(line.substr(eq + 1));
		if (Equals_NoCase(key, "FileName")) {
			map[cur_set].FileName = std::string(val);
		} else if (Equals_NoCase(key, "NonMarbleMadness")) {
			int nmm = -1;
			if (Parse_Int(val, nmm)) map[cur_set].NonMarbleMadness = nmm;
		}
	}
	return map;
}

void Build_Theater_Brush_Book(TheaterType theater, Book & out)
{
	out = Book{};
	LandPlan::Book const & base = LandPlan::Game_Book();
	TheaterDataType const & data = Theaters[theater];
	TheaterTraitsType const & traits = Theater_Traits(theater);

	char ini_name[32];
	std::snprintf(ini_name, sizeof(ini_name), "%s.INI", data.Root);
	std::string control_text;
	if (!Read_CC_Text(ini_name, control_text)) {
		return;
	}

	std::string latgen_text;
	Read_CC_Text("LATGEN.INI", latgen_text);

	Read_Ground_Meta(base, control_text, latgen_text, out);

	std::unordered_map<std::string, std::string> const loose = Collect_Loose_Files();
	MixStreamCache streams;
	std::unordered_map<int, SetFileInfo> const set_files = Parse_Set_File_Names(control_text);

	std::string const suffix = data.Suffix;
	std::string const base_suffix = (traits.Base != THEATER_NONE) ? std::string(Theaters[traits.Base].Suffix) : std::string{};
	std::string const marble_suffix = traits.MarbleSuffix;

	auto read_file = [&](std::string_view filename, std::vector<unsigned char> & bytes) -> bool {
		bytes.clear();
		if (filename.empty()) return false;
		std::string const upper = Upper_Ascii(filename);

		auto const loose_it = loose.find(upper);
		if (loose_it != loose.end()) {
			RawFileClass raw(loose_it->second.c_str());
			long const size = raw.Size();
			if (size <= 0) return false;
			bytes.resize(static_cast<std::size_t>(size));
			return raw.Read(bytes.data(), size) == size;
		}

		void * pointer = nullptr;
		MFCD * mixfile = nullptr;
		int start = 0;
		int length = 0;
		if (MFCD::Offset(upper.c_str(), &pointer, &mixfile, &start, &length) && length > 0) {
			bytes.resize(static_cast<std::size_t>(length));
			if (pointer != nullptr) {
				std::memcpy(bytes.data(), pointer, static_cast<std::size_t>(length));
				return true;
			}
			CCFileClass * const stream = streams.Get_Or_Open(mixfile);
			if (stream == nullptr) return false;
			stream->Seek(start, SEEK_SET);
			return stream->Read(bytes.data(), length) == length;
		}
		return false;
	};

	ArtProbe art;
	art.SnowTheatre = traits.IsSnow;

	PaletteClass const & pal = IsometricTileTypeClass::Ground_Palette(false);
	bool any_color = false;
	for (int i = 0; i < PaletteClass::COLOR_COUNT; ++i) {
		RGBClass const & c = pal[i];
		unsigned char const r = static_cast<unsigned char>(c.Get_Red());
		unsigned char const g = static_cast<unsigned char>(c.Get_Green());
		unsigned char const b = static_cast<unsigned char>(c.Get_Blue());
		art.PaletteRgb[static_cast<std::size_t>(i) * 3 + 0] = r;
		art.PaletteRgb[static_cast<std::size_t>(i) * 3 + 1] = g;
		art.PaletteRgb[static_cast<std::size_t>(i) * 3 + 2] = b;
		if (r != 0 || g != 0 || b != 0) any_color = true;
	}
	art.HasPalette = any_color;

	art.ReadTile = [&](int tile, std::vector<unsigned char> & out_tmp) -> bool {
		out_tmp.clear();
		if (tile < 0) return false;
		if (tile < IsometricTileTypes.Count() && IsometricTileTypes[tile] != nullptr
			&& IsometricTileTypes[tile]->Filename[0] != '\0') {
			if (read_file(IsometricTileTypes[tile]->Filename, out_tmp) && !out_tmp.empty()) {
				return true;
			}
		}
		for (LandPlan::TileSet const & ts : base.Sets) {
			if (tile < ts.First || tile >= ts.First + ts.Count) continue;
			auto const it = set_files.find(ts.Number);
			if (it == set_files.end()) return false;
			int const slot = tile - ts.First;
			char num[16];
			std::snprintf(num, sizeof(num), "%02d", slot + 1);
			std::string const stem = it->second.FileName + num;
			auto try_ext = [&](std::string const & ext) -> bool {
				if (ext.empty()) return false;
				return read_file(stem + "." + ext, out_tmp) && !out_tmp.empty();
			};
			if (try_ext(suffix)) return true;
			if (try_ext(base_suffix)) return true;
			if (it->second.NonMarbleMadness != 0 && try_ext(marble_suffix)) return true;
			return false;
		}
		return false;
	};

	Build_Edge_Book(base, out, art);
}

} // namespace

Book const & Game_Brush_Book()
{
	static Book const empty;
	static std::array<Book, THEATER_COUNT> books;
	static std::array<bool, THEATER_COUNT> ready{};

	TheaterType theater = (Scen != nullptr) ? Scen->Theater : THEATER_NONE;
	if (theater < THEATER_FIRST || theater >= THEATER_COUNT) {
		theater = LastTheater;
	}
	if (theater < THEATER_FIRST || theater >= THEATER_COUNT) {
		return empty;
	}
	int const idx = static_cast<int>(theater);
	if (!ready[static_cast<std::size_t>(idx)]) {
		Build_Theater_Brush_Book(theater, books[static_cast<std::size_t>(idx)]);
		ready[static_cast<std::size_t>(idx)] = true;
	}
	return books[static_cast<std::size_t>(idx)];
}

}
