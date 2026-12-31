// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "landbook.h"

#include "halfcliff.h"
#include "rampcorners.h"
#include "tiledigest.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <unordered_map>

namespace LandPlan {

namespace {

// Matches IsometricTileTypeClass::Land_Type _land[16] (code/isotype.cpp:415-434).
constexpr Ground TILE_GROUND[16] = {
	Ground::CLEAR,		// 0: LAND_CLEAR
	Ground::ICE,		// 1: LAND_ICE
	Ground::ICE,		// 2: LAND_ICE
	Ground::ICE,		// 3: LAND_ICE
	Ground::ICE,		// 4: LAND_ICE
	Ground::TUNNEL,		// 5: LAND_TUNNEL
	Ground::RAIL,		// 6: LAND_RAILROAD
	Ground::ROCK,		// 7: LAND_ROCK
	Ground::ROCK,		// 8: LAND_ROCK
	Ground::WATER,		// 9: LAND_WATER
	Ground::BEACH,		// 10: LAND_BEACH
	Ground::ROAD,		// 11: LAND_ROAD
	Ground::ROAD,		// 12: LAND_ROAD
	Ground::CLEAR,		// 13: LAND_CLEAR
	Ground::ROUGH,		// 14: LAND_ROUGH
	Ground::ROCK,		// 15: LAND_ROCK
};

constexpr int LATGEN_CASES = 16;
constexpr int RAMP_BASE_MAX = 20;
constexpr int NARROW_BRIDGE_ROOM = HalfCliff::FURTHER_SETS[0].FirstTile - HalfCliff::FIXED_END;

unsigned char Lower_Ascii(char ch) noexcept
{
	unsigned char const u = static_cast<unsigned char>(ch);
	return (u >= 'A' && u <= 'Z') ? static_cast<unsigned char>(u + ('a' - 'A')) : u;
}

bool Equals_NoCase(std::string_view a, std::string_view b) noexcept
{
	if (a.size() != b.size()) return false;
	for (std::size_t i = 0; i < a.size(); ++i) {
		if (Lower_Ascii(a[i]) != Lower_Ascii(b[i])) return false;
	}
	return true;
}

std::string To_Lower(std::string_view s)
{
	std::string out(s.size(), '\0');
	for (std::size_t i = 0; i < s.size(); ++i) {
		out[i] = static_cast<char>(Lower_Ascii(s[i]));
	}
	return out;
}

std::string_view Trim(std::string_view s) noexcept
{
	while (!s.empty() && static_cast<unsigned char>(s.front()) <= 32) s.remove_prefix(1);
	while (!s.empty() && static_cast<unsigned char>(s.back()) <= 32) s.remove_suffix(1);
	return s;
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

bool Parse_Bool(std::string_view s, bool fallback) noexcept
{
	s = Trim(s);
	if (s.empty()) return fallback;
	char const c = static_cast<char>(Lower_Ascii(s.front()));
	if (c == 'y' || c == 't' || c == '1') return true;
	if (c == 'n' || c == 'f' || c == '0') return false;
	if (Equals_NoCase(s, "on")) return true;
	if (Equals_NoCase(s, "off")) return false;
	return fallback;
}

bool Is_Non_Key_General(std::string_view key) noexcept
{
	return Equals_NoCase(key, "IsGenerateVeinholesInRMG")
		|| Equals_NoCase(key, "ArchBridgeShare")
		|| Equals_NoCase(key, "SuspensionBridgeShare")
		|| Equals_NoCase(key, "TreeFudge");
}

struct IniEntry {
	std::string Key;
	std::string Value;
};

struct IniSection {
	std::vector<IniEntry> Entries;
	std::unordered_map<std::string, std::size_t> Index;

	std::string_view Get(std::string_view key, std::string_view fallback = {}) const
	{
		auto const it = Index.find(To_Lower(key));
		return it == Index.end() ? fallback : std::string_view(Entries[it->second].Value);
	}

	bool Has(std::string_view key) const
	{
		return Index.find(To_Lower(key)) != Index.end();
	}

	int Get_Int(std::string_view key, int fallback) const
	{
		auto const it = Index.find(To_Lower(key));
		if (it == Index.end()) return fallback;
		int v = fallback;
		return Parse_Int(Entries[it->second].Value, v) ? v : fallback;
	}

	bool Get_Bool(std::string_view key, bool fallback) const
	{
		auto const it = Index.find(To_Lower(key));
		if (it == Index.end()) return fallback;
		return Parse_Bool(Entries[it->second].Value, fallback);
	}
};

struct IniData {
	std::unordered_map<std::string, IniSection> Sections;

	IniSection const * Find(std::string_view name) const
	{
		auto const it = Sections.find(To_Lower(name));
		return it == Sections.end() ? nullptr : &it->second;
	}
};

IniData Parse_Ini(std::string_view text)
{
	IniData ini;
	IniSection * cur = nullptr;
	std::size_t pos = 0;
	while (pos < text.size()) {
		std::size_t nl = text.find('\n', pos);
		if (nl == std::string_view::npos) nl = text.size();
		std::string_view line = text.substr(pos, nl - pos);
		pos = nl + 1;
		std::size_t const semi = line.find(';');
		if (semi != std::string_view::npos) line = line.substr(0, semi);
		line = Trim(line);
		if (line.empty()) continue;
		if (line.front() == '[') {
			std::size_t const close = line.find(']');
			if (close == std::string_view::npos) continue;
			std::string_view const name = Trim(line.substr(1, close - 1));
			cur = &ini.Sections[To_Lower(name)];
			continue;
		}
		if (cur == nullptr) continue;
		std::size_t const eq = line.find('=');
		if (eq == std::string_view::npos) continue;
		std::string_view const key = Trim(line.substr(0, eq));
		std::string_view const val = Trim(line.substr(eq + 1));
		if (key.empty()) continue;
		std::string low = To_Lower(key);
		auto const it = cur->Index.find(low);
		if (it != cur->Index.end()) {
			cur->Entries[it->second].Key = std::string(key);
			cur->Entries[it->second].Value = std::string(val);
		} else {
			cur->Index.emplace(std::move(low), cur->Entries.size());
			cur->Entries.push_back(IniEntry{std::string(key), std::string(val)});
		}
	}
	return ini;
}

std::string Set_Section_Name(int setid)
{
	char buf[32];
	std::snprintf(buf, sizeof(buf), "TileSet%04d", setid);
	return std::string(buf);
}

bool Fetch_Tile(TheatreSpec const & spec, FileReader const & read_file, std::string_view stem, int non_marble_madness, std::vector<unsigned char> & buf)
{
	if (!read_file) return false;
	auto try_ext = [&](std::string_view ext) -> bool {
		std::string name(stem);
		if (!ext.empty()) {
			name.push_back('.');
			name.append(ext);
		}
		buf.clear();
		return read_file(name, buf) && !buf.empty();
	};
	if (try_ext(spec.Suffix)) return true;
	if (!spec.BaseSuffix.empty() && try_ext(spec.BaseSuffix)) return true;
	if (non_marble_madness != 0 && !spec.MarbleSuffix.empty() && try_ext(spec.MarbleSuffix)) return true;
	return false;
}

} // namespace

TileShape const & Book::Shape(int tile) const
{
	static TileShape const empty;
	if (tile < 0 || static_cast<std::size_t>(tile) >= Shapes.size()) {
		return empty;
	}
	return Shapes[static_cast<std::size_t>(tile)];
}

TileSet const * Book::Set(int number) const
{
	for (TileSet const & s : Sets) {
		if (s.Number == number) return &s;
	}
	return nullptr;
}

TileSet const * Book::Set(std::string_view key) const
{
	auto it = Keys.find(std::string(key));
	if (it != Keys.end()) {
		return Set(it->second);
	}
	for (auto const & kv : Keys) {
		if (Equals_NoCase(kv.first, key)) {
			return Set(kv.second);
		}
	}
	return nullptr;
}

bool Read_Shape(std::span<unsigned char const> file, TileShape & out)
{
	out = TileShape{};
	if (file.size() < TileDigest::OFFSETS) {
		return false;
	}
	unsigned int const width = TileDigest::Word(file.data());
	unsigned int const height = TileDigest::Word(file.data() + 4);
	if (width == 0 || height == 0 || width > TileDigest::MAX_CELLS || height > TileDigest::MAX_CELLS) {
		return false;
	}
	std::uint64_t const count64 = static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height);
	if (count64 > TileDigest::MAX_CELLS) {
		return false;
	}
	std::size_t const count = static_cast<std::size_t>(count64);
	std::size_t const header_end = TileDigest::OFFSETS + count * 4;
	if (header_end > file.size()) {
		return false;
	}

	std::vector<SubShape> subs(count);
	bool any_present = false;
	for (std::size_t i = 0; i < count; ++i) {
		std::size_t const off = static_cast<std::size_t>(TileDigest::Word(file.data() + TileDigest::OFFSETS + i * 4));
		if (off == 0) {
			continue;
		}
		if (off < header_end || off > file.size() || file.size() - off <= TileDigest::RECORD_RAMP) {
			return false;
		}
		unsigned char const h = file[off + TileDigest::RECORD_HEIGHT];
		unsigned char const land = file[off + TileDigest::RECORD_LAND];
		int const ramp = static_cast<int>(static_cast<signed char>(file[off + TileDigest::RECORD_RAMP]));
		if (land >= 16 || ramp < 0 || ramp >= RampCorners::COUNT) {
			return false;
		}
		subs[i] = SubShape{true, static_cast<int>(h), TILE_GROUND[land], ramp};
		any_present = true;
	}
	if (!any_present) {
		return false;
	}
	out.Width = static_cast<int>(width);
	out.Height = static_cast<int>(height);
	out.Subs = std::move(subs);
	return true;
}

bool Read_Book(TheatreSpec const & spec, std::string_view control_ini, std::string_view latgen_ini, FileReader const & read_file, Book & out)
{
	out = Book{};
	out.Theatre = spec.Theatre;

	IniData const ini = Parse_Ini(control_ini);
	IniSection const * const gen = ini.Find("General");
	IniSection const * const first_sec = ini.Find("TileSet0000");
	if (gen == nullptr && first_sec == nullptr) {
		return false;
	}

	if (gen != nullptr) {
		for (IniEntry const & entry : gen->Entries) {
			if (Is_Non_Key_General(entry.Key)) continue;
			int val = 0;
			if (Parse_Int(entry.Value, val)) {
				out.Keys[entry.Key] = val;
			}
		}
	}

	std::vector<unsigned char> buf;
	buf.reserve(65536);

	int setid = 0;
	int heapid = 0;
	std::unordered_map<int, std::pair<int, int>> set_ranges;

	auto load_set = [&](int sid, IniSection const & sec) -> bool {
		if (!sec.Has("TilesInSet")) return false;
		int const count = sec.Get_Int("TilesInSet", -1);
		if (count < 0) return false;
		std::string const set_name(sec.Get("SetName", "No Name"));
		std::string const file_name(sec.Get("FileName", "TILE"));
		bool const allow_place = sec.Get_Bool("AllowToPlace", true);
		int const non_mm = sec.Get_Int("NonMarbleMadness", -1);

		int const first = heapid;
		out.Sets.push_back(TileSet{sid, set_name, first, count, allow_place});
		set_ranges[sid] = {first, count};

		if (static_cast<std::size_t>(first + count) > out.Shapes.size()) {
			out.Shapes.resize(static_cast<std::size_t>(first + count));
		}
		for (int i = 0; i < count; ++i) {
			char num[16];
			std::snprintf(num, sizeof(num), "%02d", i + 1);
			std::string stem = file_name + num;
			if (Fetch_Tile(spec, read_file, stem, non_mm, buf)) {
				Read_Shape(buf, out.Shapes[static_cast<std::size_t>(first + i)]);
			}
		}
		heapid += count;
		return true;
	};

	// 1. Contiguous tile sets starting at TileSet0000.
	while (true) {
		IniSection const * const sec = ini.Find(Set_Section_Name(setid));
		if (sec == nullptr || !load_set(setid, *sec)) break;
		++setid;
	}

	// 2. LATGEN appended sets (matching code/isotype.cpp:1116-1255).
	if (!latgen_ini.empty() && !spec.Theatre.empty()) {
		IniData const lg = Parse_Ini(latgen_ini);
		IniSection const * const tsec = lg.Find(spec.Theatre);
		if (tsec != nullptr) {
			struct LgFamily {
				std::string Name;
				IniSection const * Sec;
			};
			std::vector<LgFamily> appends;
			for (IniEntry const & e : tsec->Entries) {
				if (e.Key.empty() || e.Key[0] < '0' || e.Key[0] > '9') continue;
				IniSection const * const fsec = lg.Find(e.Value);
				if (fsec != nullptr && fsec->Get_Int("Stock", -1) < 0) {
					appends.push_back(LgFamily{e.Value, fsec});
				}
			}
			if (!appends.empty()) {
				int const wset = tsec->Get_Int("FirstSet", -1);
				int const wtile = tsec->Get_Int("FirstTile", -1);
				if ((wset >= 0 || wtile >= 0) && wset >= setid && wtile >= heapid) {
					setid = wset;
					heapid = wtile;
				}
				int const ramp_set_num = gen != nullptr ? gen->Get_Int("RampBase", -1) : -1;
				auto const ramp_it = set_ranges.find(ramp_set_num);
				int const ramp_first = (ramp_it != set_ranges.end() && ramp_it->second.second > 0) ? ramp_it->second.first : -1;
				int const ramp_cnt = (ramp_it != set_ranges.end()) ? std::min(ramp_it->second.second, RAMP_BASE_MAX) : 0;

				for (LgFamily const & fam : appends) {
					bool const is_slopes = fam.Sec->Get_Bool("Slopes", false);
					int const plain_set = fam.Sec->Get_Int("Plain", -1);
					auto const plain_it = set_ranges.find(plain_set);
					int const plain_first = (plain_it != set_ranges.end() && plain_it->second.second > 0) ? plain_it->second.first : -1;
					std::string const set_name(fam.Sec->Get("SetName", fam.Name));

					if (is_slopes) {
						if (plain_first < 0 || ramp_first < 0 || ramp_cnt <= 0) continue;
						int const first = heapid;
						out.Sets.push_back(TileSet{setid, set_name, first, ramp_cnt, true});
						set_ranges[setid] = {first, ramp_cnt};
						if (static_cast<std::size_t>(first + ramp_cnt) > out.Shapes.size()) {
							out.Shapes.resize(static_cast<std::size_t>(first + ramp_cnt));
						}
						TileShape const & plain_shape = out.Shape(plain_first);
						Ground const plain_kind = (!plain_shape.Subs.empty() && plain_shape.Subs[0].Present)
							? plain_shape.Subs[0].Kind : Ground::CLEAR;
						for (int k = 0; k < ramp_cnt; ++k) {
							TileShape copy = out.Shape(ramp_first + k);
							if (copy.Exists()) {
								for (SubShape & sub : copy.Subs) {
									if (sub.Present) sub.Kind = plain_kind;
								}
								out.Shapes[static_cast<std::size_t>(first + k)] = std::move(copy);
							}
						}
						heapid += ramp_cnt;
						++setid;
					} else {
						int const base_set = fam.Sec->Get_Int("Base", 0);
						auto const base_it = set_ranges.find(base_set);
						int const base_first = (base_it != set_ranges.end() && base_it->second.second > 0) ? base_it->second.first : -1;
						if (plain_first < 0 || base_first < 0) continue;
						int const first = heapid;
						out.Sets.push_back(TileSet{setid, set_name, first, LATGEN_CASES, true});
						set_ranges[setid] = {first, LATGEN_CASES};
						if (static_cast<std::size_t>(first + LATGEN_CASES) > out.Shapes.size()) {
							out.Shapes.resize(static_cast<std::size_t>(first + LATGEN_CASES));
						}
						TileShape const plain_shape = out.Shape(plain_first);
						if (plain_shape.Exists()) {
							for (int k = 0; k < LATGEN_CASES; ++k) {
								out.Shapes[static_cast<std::size_t>(first + k)] = plain_shape;
							}
						}
						heapid += LATGEN_CASES;
						++setid;
					}
				}
			}
		}
	}

	// 3. Fixed sets: HalfCliffSet (1300), HalfCliffRamps (1340), NarrowBridgeSet (1380).
	struct FixedDef {
		char const * Key;
		int FirstTile;
		int Room;
	};
	constexpr FixedDef FIXED_SETS[] = {
		{"HalfCliffSet", HalfCliff::CLIFF_FIRST_TILE, HalfCliff::CLIFF_TILES},
		{"HalfCliffRamps", HalfCliff::RAMP_FIRST_TILE, HalfCliff::FIXED_END - HalfCliff::RAMP_FIRST_TILE},
		{"NarrowBridgeSet", HalfCliff::FIXED_END, NARROW_BRIDGE_ROOM},
	};
	if (gen != nullptr) {
		for (FixedDef const & fixed : FIXED_SETS) {
			int const wanted = gen->Get_Int(fixed.Key, -1);
			if (wanted < 0 || set_ranges.find(wanted) != set_ranges.end()) continue;
			IniSection const * const sec = ini.Find(Set_Section_Name(wanted));
			if (sec == nullptr || !sec->Has("TilesInSet")) continue;
			int const count = sec->Get_Int("TilesInSet", -1);
			HalfCliff::Placement const place = HalfCliff::Place(setid, heapid, wanted, fixed.FirstTile, count, fixed.Room);
			if (place.Result != HalfCliff::Fit::OK) continue;
			setid += place.EmptySets;
			heapid += place.EmptyTiles;
			if (load_set(setid, *sec)) {
				++setid;
			}
		}
	}

	// 4. Further sets (halfcliff.h FURTHER_SETS).
	for (int n = 0; n < HalfCliff::FURTHER_COUNT; ++n) {
		HalfCliff::FurtherSet const & further = HalfCliff::FURTHER_SETS[n];
		if (setid > further.Set || set_ranges.find(further.Set) != set_ranges.end()) continue;
		IniSection const * const sec = ini.Find(Set_Section_Name(further.Set));
		if (sec == nullptr) continue;
		int const count = sec->Get_Int("TilesInSet", 0);
		HalfCliff::Placement const place = HalfCliff::Place_Further(setid, heapid, further, count);
		if (place.Result != HalfCliff::Fit::OK) continue;
		setid += place.EmptySets;
		heapid += place.EmptyTiles;
		if (load_set(setid, *sec)) {
			++setid;
		}
	}

	return true;
}

bool Read_Book(TheatreSpec const & spec, std::string_view control_ini, FileReader const & read_file, Book & out)
{
	return Read_Book(spec, control_ini, std::string_view{}, read_file, out);
}

}
