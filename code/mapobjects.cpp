// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "mapobjects.h"

#include "maprules.h"
#include "overlay.hh"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace MapObjects {

namespace {

constexpr char const * SPAWN_SECTIONS[START_COUNT] = {
	"Spawn1", "Spawn2", "Spawn3", "Spawn4", "Spawn5", "Spawn6", "Spawn7", "Spawn8"
};

// Matches CellClass::Tiberium_Adjust _adj table (cell.cpp:4553).
constexpr std::uint8_t TIBERIUM_ADJ_STAGE[13] = {0, 1, 3, 4, 6, 7, 8, 10, 11, 7, 0, 1, 6};

// 8-neighbour offsets matching AdjacentCell (coord.cpp:62-71: N, NE, E, SE, S, SW, W, NW).
constexpr int NB8_DX[8] = {0, 1, 1, 1, 0, -1, -1, -1};
constexpr int NB8_DY[8] = {-1, -1, 0, 1, 1, 1, 0, -1};

// 4 cardinal wall connection offsets matching CellClass::Wall_Update (cell.cpp:3886: N=1, E=2, S=4, W=8).
constexpr int WALL_DX[4] = {0, 1, 0, -1};
constexpr int WALL_DY[4] = {-1, 0, 1, 0};

struct TiberiumRange {
	int First = 0;
	int Variety = 0;
	int FrameCount = 12;
};

constexpr TiberiumRange STOCK_TIBERIUMS[4] = {
	{OVERLAY_TIBERIUM01, 20, 12},
	{OVERLAY_TIBERIUM2_01, 20, 12},
	{OVERLAY_TIBERIUM3_01, 20, 12},
	{OVERLAY_LARGE_TIBERIUM01, 12, 12},
};


unsigned char Lower_Ascii(char ch) noexcept
{
	unsigned char const u = static_cast<unsigned char>(ch);
	return (u >= 'A' && u <= 'Z') ? static_cast<unsigned char>(u + ('a' - 'A')) : u;
}


bool Equals_CI(std::string_view a, std::string_view b) noexcept
{
	if (a.size() != b.size()) return false;
	for (std::size_t i = 0; i < a.size(); ++i) {
		if (Lower_Ascii(a[i]) != Lower_Ascii(b[i])) return false;
	}
	return true;
}


bool Is_Trim_Byte(char ch) noexcept
{
	unsigned char const u = static_cast<unsigned char>(ch);
	return u != 0 && u <= 32;
}


std::string_view Trim(std::string_view s) noexcept
{
	while (!s.empty() && Is_Trim_Byte(s.front())) s.remove_prefix(1);
	while (!s.empty() && Is_Trim_Byte(s.back())) s.remove_suffix(1);
	return s;
}


bool Is_None_Token(std::string_view s) noexcept
{
	s = Trim(s);
	return s.empty() || Equals_CI(s, "None") || Equals_CI(s, "<none>");
}


bool Valid_Ini_Token(std::string_view s) noexcept
{
	if (s.empty()) return false;
	for (char ch : s) {
		if (ch == ',' || ch == ';' || ch == '\r' || ch == '\n' || ch == '\0') return false;
	}
	return true;
}


bool Valid_Ini_Key(std::string_view s) noexcept
{
	if (s.empty() || Is_Trim_Byte(s.front()) || Is_Trim_Byte(s.back())) return false;
	for (char ch : s) {
		if (ch == '=' || ch == ';' || ch == '\r' || ch == '\n' || ch == '\0') return false;
	}
	return true;
}


bool Valid_Ini_Section(std::string_view s) noexcept
{
	if (s.empty()) return false;
	for (char ch : s) {
		if (ch == ']' || ch == '\r' || ch == '\n' || ch == '\0') return false;
	}
	return true;
}


int Parse_Atoi(std::string_view s) noexcept
{
	s = Trim(s);
	if (s.empty()) return 0;
	bool neg = false;
	if (s.front() == '-') {
		neg = true;
		s.remove_prefix(1);
	} else if (s.front() == '+') {
		s.remove_prefix(1);
	}
	long long val = 0;
	for (char ch : s) {
		if (ch < '0' || ch > '9') break;
		val = val * 10 + (ch - '0');
		if (val > 2147483648ll) break;
	}
	if (neg) val = -val;
	if (val < std::numeric_limits<int>::min()) return std::numeric_limits<int>::min();
	if (val > std::numeric_limits<int>::max()) return std::numeric_limits<int>::max();
	return static_cast<int>(val);
}


int Parse_Ini_Int(std::string_view s, int fallback) noexcept
{
	s = Trim(s);
	if (s.empty()) return fallback;
	if (s.front() == '$') {
		s.remove_prefix(1);
		unsigned int hex = 0;
		auto const [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), hex, 16);
		return (ec == std::errc{} && ptr != s.data()) ? static_cast<int>(hex) : fallback;
	}
	if (Lower_Ascii(s.back()) == 'h') {
		s.remove_suffix(1);
		unsigned int hex = 0;
		auto const [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), hex, 16);
		return (ec == std::errc{} && ptr != s.data()) ? static_cast<int>(hex) : fallback;
	}
	return Parse_Atoi(s);
}


bool Parse_Int_Strict(std::string_view s, int & out) noexcept
{
	s = Trim(s);
	if (s.empty()) return false;
	if (s.front() == '+') s.remove_prefix(1);
	if (s.empty()) return false;
	int val = 0;
	auto const [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), val);
	if (ec != std::errc{} || ptr != s.data() + s.size()) return false;
	out = val;
	return true;
}


struct Span {
	std::size_t Start = 0;
	std::size_t End = 0;
};


// Matches strtok(buf, ",") / MapRules::Next_Field (skips consecutive commas).
std::vector<Span> Split_Strtok(std::string_view line)
{
	std::vector<Span> spans;
	std::size_t pos = 0;
	while (pos < line.size()) {
		while (pos < line.size() && line[pos] == ',') ++pos;
		if (pos >= line.size()) break;
		std::size_t const start = pos;
		while (pos < line.size() && line[pos] != ',') ++pos;
		spans.push_back(Span{start, pos});
	}
	return spans;
}


std::string_view Slice(std::string_view line, Span span) noexcept
{
	return line.substr(span.Start, span.End - span.Start);
}


std::string Replace_Span(std::string_view line, Span span, std::string_view replacement)
{
	std::string out;
	out.reserve(line.size() - (span.End - span.Start) + replacement.size());
	out.append(line.substr(0, span.Start));
	out.append(replacement);
	out.append(line.substr(span.End));
	return out;
}


std::uint64_t Pack_Place(int x, int y) noexcept
{
	return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(y)) << 32)
		| static_cast<std::uint32_t>(x);
}


std::uint64_t Pack_Place(Place p) noexcept
{
	return Pack_Place(p.X, p.Y);
}


int Wrap_Facing(int dir) noexcept
{
	int const r = dir % 256;
	return r < 0 ? r + 256 : r;
}


int Clamp_Health(int hp) noexcept
{
	return std::clamp(hp, 1, MAX_HEALTH);
}


std::string Normalize_Tag(std::string_view tag)
{
	std::string_view const t = Trim(tag);
	return Is_None_Token(t) ? std::string("None") : std::string(t);
}


std::string Normalize_Mission(std::string_view mission)
{
	std::string_view const m = Trim(mission);
	return m.empty() ? std::string("Guard") : std::string(m);
}


std::string Normalize_Upgrade(std::string_view upg)
{
	std::string_view const u = Trim(upg);
	return Is_None_Token(u) ? std::string("None") : std::string(u);
}


// Matches BuildingClass::Read_INI (building.cpp:12759) and stock component towers (e.g. ['None', 'GAROCK', 'None'] -> 2).
int Compute_Upgrade_Count(std::array<std::string, MAX_UPGRADES> const & upgrades) noexcept
{
	int count = 0;
	for (int i = 0; i < MAX_UPGRADES; ++i) {
		if (!Is_None_Token(upgrades[static_cast<std::size_t>(i)])) count = i + 1;
	}
	return count;
}


std::string Next_Free_Numeric_Key(MapText::Document const & doc, std::string_view section)
{
	long long next_num = 0;
	std::unordered_set<std::string> used;
	std::vector<MapText::Entry> const entries = doc.Entries(section);
	used.reserve(entries.size() * 2 + 8);

	for (MapText::Entry const & e : entries) {
		used.insert(e.Key);
		int num = -1;
		if (Parse_Int_Strict(e.Key, num) && num >= 0 && static_cast<long long>(num) >= next_num) {
			next_num = static_cast<long long>(num) + 1;
		}
	}

	if (next_num > std::numeric_limits<int>::max()) next_num = 0;
	for (;;) {
		std::string cand = std::to_string(next_num);
		if (used.find(cand) == used.end()) return cand;
		++next_num;
	}
}


bool Valid_Cell_For_Format(Place at, bool two_cell) noexcept
{
	if (at.X < 0 || at.Y < 0) return false;
	if (!two_cell) return at.X < 128 && at.Y < 128;
	return at.X < 1000 && at.Y < 32767;
}


// ---- Parsers & formatters matching unit.cpp, infantry.cpp, aircraft.cpp, building.cpp, terrain.cpp, smudge.cpp ----

bool Parse_Unit(std::string_view key, std::string_view value, bool two_cell, Unit & out)
{
	std::vector<Span> const s = Split_Strtok(value);
	if (static_cast<int>(s.size()) < MapRules::Object_Fields(two_cell)) return false;

	Unit u;
	u.Key = std::string(key);
	u.House = std::string(Trim(Slice(value, s[0])));
	u.Type = std::string(Trim(Slice(value, s[1])));
	u.Health = Parse_Atoi(Slice(value, s[2]));

	std::size_t idx = 3;
	if (two_cell) {
		u.At.X = Parse_Atoi(Slice(value, s[idx++]));
		u.At.Y = Parse_Atoi(Slice(value, s[idx++]));
	} else {
		int const c = Parse_Atoi(Slice(value, s[idx++]));
		u.At.X = c % 128;
		u.At.Y = c / 128;
	}

	if (idx < s.size()) u.Facing = Parse_Atoi(Slice(value, s[idx++]));
	if (idx < s.size()) u.Mission = std::string(Trim(Slice(value, s[idx++])));
	if (idx < s.size()) u.Tag = std::string(Trim(Slice(value, s[idx++])));
	if (idx < s.size()) u.Rank = Parse_Atoi(Slice(value, s[idx++]));
	if (idx < s.size()) u.Group = Parse_Atoi(Slice(value, s[idx++]));
	if (idx < s.size()) u.OnBridge = Parse_Atoi(Slice(value, s[idx++])) != 0;
	if (idx < s.size()) u.Follows = Parse_Atoi(Slice(value, s[idx++]));
	if (idx < s.size()) u.Recruitable = Parse_Atoi(Slice(value, s[idx++])) != 0;
	if (idx < s.size()) u.Autocreate = Parse_Atoi(Slice(value, s[idx++])) != 0;
	while (idx < s.size()) u.Extra.emplace_back(Slice(value, s[idx++]));

	out = std::move(u);
	return true;
}


std::string Format_Unit(Unit const & u, bool two_cell)
{
	std::string out;
	out.reserve(96);
	out.append(u.House);
	out.push_back(',');
	out.append(u.Type);
	out.push_back(',');
	out.append(std::to_string(u.Health));
	out.push_back(',');
	if (two_cell) {
		out.append(std::to_string(u.At.X));
		out.push_back(',');
		out.append(std::to_string(u.At.Y));
	} else {
		out.append(std::to_string(u.At.Y * 128 + u.At.X));
	}
	out.push_back(',');
	out.append(std::to_string(Wrap_Facing(u.Facing)));
	out.push_back(',');
	out.append(Normalize_Mission(u.Mission));
	out.push_back(',');
	out.append(Normalize_Tag(u.Tag));
	out.push_back(',');
	out.append(std::to_string(u.Rank));
	out.push_back(',');
	out.append(std::to_string(u.Group));
	out.push_back(',');
	out.push_back(u.OnBridge ? '1' : '0');
	out.push_back(',');
	out.append(std::to_string(u.Follows));
	out.push_back(',');
	out.push_back(u.Recruitable ? '1' : '0');
	out.push_back(',');
	out.push_back(u.Autocreate ? '1' : '0');
	for (std::string const & ex : u.Extra) {
		if (!ex.empty()) {
			out.push_back(',');
			out.append(ex);
		}
	}
	return out;
}


bool Parse_Infantry(std::string_view key, std::string_view value, bool two_cell, Infantry & out)
{
	std::vector<Span> const s = Split_Strtok(value);
	if (static_cast<int>(s.size()) < MapRules::Infantry_Fields(two_cell)) return false;

	Infantry inf;
	inf.Key = std::string(key);
	inf.House = std::string(Trim(Slice(value, s[0])));
	inf.Type = std::string(Trim(Slice(value, s[1])));
	inf.Health = Parse_Atoi(Slice(value, s[2]));

	std::size_t idx = 3;
	if (two_cell) {
		inf.At.X = Parse_Atoi(Slice(value, s[idx++]));
		inf.At.Y = Parse_Atoi(Slice(value, s[idx++]));
	} else {
		int const c = Parse_Atoi(Slice(value, s[idx++]));
		inf.At.X = c % 128;
		inf.At.Y = c / 128;
	}

	if (idx < s.size()) inf.Spot = MapRules::Sub_Cell(Parse_Atoi(Slice(value, s[idx++])));
	if (idx < s.size()) inf.Mission = std::string(Trim(Slice(value, s[idx++])));
	if (idx < s.size()) inf.Facing = Parse_Atoi(Slice(value, s[idx++]));
	if (idx < s.size()) inf.Tag = std::string(Trim(Slice(value, s[idx++])));
	if (idx < s.size()) inf.Rank = Parse_Atoi(Slice(value, s[idx++]));
	if (idx < s.size()) inf.Group = Parse_Atoi(Slice(value, s[idx++]));
	if (idx < s.size()) inf.OnBridge = Parse_Atoi(Slice(value, s[idx++])) != 0;
	if (idx < s.size()) inf.Recruitable = Parse_Atoi(Slice(value, s[idx++])) != 0;
	if (idx < s.size()) inf.Autocreate = Parse_Atoi(Slice(value, s[idx++])) != 0;
	while (idx < s.size()) inf.Extra.emplace_back(Slice(value, s[idx++]));

	out = std::move(inf);
	return true;
}


std::string Format_Infantry(Infantry const & inf, bool two_cell)
{
	std::string out;
	out.reserve(96);
	out.append(inf.House);
	out.push_back(',');
	out.append(inf.Type);
	out.push_back(',');
	out.append(std::to_string(inf.Health));
	out.push_back(',');
	if (two_cell) {
		out.append(std::to_string(inf.At.X));
		out.push_back(',');
		out.append(std::to_string(inf.At.Y));
	} else {
		out.append(std::to_string(inf.At.Y * 128 + inf.At.X));
	}
	out.push_back(',');
	out.append(std::to_string(MapRules::Sub_Cell(inf.Spot)));
	out.push_back(',');
	out.append(Normalize_Mission(inf.Mission));
	out.push_back(',');
	out.append(std::to_string(Wrap_Facing(inf.Facing)));
	out.push_back(',');
	out.append(Normalize_Tag(inf.Tag));
	out.push_back(',');
	out.append(std::to_string(inf.Rank));
	out.push_back(',');
	out.append(std::to_string(inf.Group));
	out.push_back(',');
	out.push_back(inf.OnBridge ? '1' : '0');
	out.push_back(',');
	out.push_back(inf.Recruitable ? '1' : '0');
	out.push_back(',');
	out.push_back(inf.Autocreate ? '1' : '0');
	for (std::string const & ex : inf.Extra) {
		if (!ex.empty()) {
			out.push_back(',');
			out.append(ex);
		}
	}
	return out;
}


bool Parse_Aircraft(std::string_view key, std::string_view value, bool two_cell, Aircraft & out)
{
	std::vector<Span> const s = Split_Strtok(value);
	if (static_cast<int>(s.size()) < MapRules::Object_Fields(two_cell)) return false;

	Aircraft air;
	air.Key = std::string(key);
	air.House = std::string(Trim(Slice(value, s[0])));
	air.Type = std::string(Trim(Slice(value, s[1])));
	air.Health = Parse_Atoi(Slice(value, s[2]));

	std::size_t idx = 3;
	if (two_cell) {
		air.At.X = Parse_Atoi(Slice(value, s[idx++]));
		air.At.Y = Parse_Atoi(Slice(value, s[idx++]));
	} else {
		int const c = Parse_Atoi(Slice(value, s[idx++]));
		air.At.X = c % 128;
		air.At.Y = c / 128;
	}

	if (idx < s.size()) air.Facing = Parse_Atoi(Slice(value, s[idx++]));
	if (idx < s.size()) air.Mission = std::string(Trim(Slice(value, s[idx++])));
	if (idx < s.size()) air.Tag = std::string(Trim(Slice(value, s[idx++])));
	if (idx < s.size()) air.Rank = Parse_Atoi(Slice(value, s[idx++]));
	if (idx < s.size()) air.Group = Parse_Atoi(Slice(value, s[idx++]));
	if (idx < s.size()) air.Recruitable = Parse_Atoi(Slice(value, s[idx++])) != 0;
	if (idx < s.size()) air.Autocreate = Parse_Atoi(Slice(value, s[idx++])) != 0;
	while (idx < s.size()) air.Extra.emplace_back(Slice(value, s[idx++]));

	out = std::move(air);
	return true;
}


std::string Format_Aircraft(Aircraft const & air, bool two_cell)
{
	std::string out;
	out.reserve(96);
	out.append(air.House);
	out.push_back(',');
	out.append(air.Type);
	out.push_back(',');
	out.append(std::to_string(air.Health));
	out.push_back(',');
	if (two_cell) {
		out.append(std::to_string(air.At.X));
		out.push_back(',');
		out.append(std::to_string(air.At.Y));
	} else {
		out.append(std::to_string(air.At.Y * 128 + air.At.X));
	}
	out.push_back(',');
	out.append(std::to_string(Wrap_Facing(air.Facing)));
	out.push_back(',');
	out.append(Normalize_Mission(air.Mission));
	out.push_back(',');
	out.append(Normalize_Tag(air.Tag));
	out.push_back(',');
	out.append(std::to_string(air.Rank));
	out.push_back(',');
	out.append(std::to_string(air.Group));
	out.push_back(',');
	out.push_back(air.Recruitable ? '1' : '0');
	out.push_back(',');
	out.push_back(air.Autocreate ? '1' : '0');
	for (std::string const & ex : air.Extra) {
		if (!ex.empty()) {
			out.push_back(',');
			out.append(ex);
		}
	}
	return out;
}


bool Parse_Structure(std::string_view key, std::string_view value, bool two_cell, Structure & out)
{
	std::vector<Span> const s = Split_Strtok(value);
	if (static_cast<int>(s.size()) < MapRules::Object_Fields(two_cell)) return false;

	Structure st;
	st.Key = std::string(key);
	st.House = std::string(Trim(Slice(value, s[0])));
	st.Type = std::string(Trim(Slice(value, s[1])));
	st.Health = Parse_Atoi(Slice(value, s[2]));

	std::size_t idx = 3;
	if (two_cell) {
		st.At.X = Parse_Atoi(Slice(value, s[idx++]));
		st.At.Y = Parse_Atoi(Slice(value, s[idx++]));
	} else {
		int const c = Parse_Atoi(Slice(value, s[idx++]));
		st.At.X = c % 128;
		st.At.Y = c / 128;
	}

	if (idx < s.size()) st.Facing = Parse_Atoi(Slice(value, s[idx++]));
	if (idx < s.size()) st.Tag = std::string(Trim(Slice(value, s[idx++])));
	if (idx < s.size()) st.Sellable = Parse_Atoi(Slice(value, s[idx++])) != 0;
	if (idx < s.size()) st.Rebuild = Parse_Atoi(Slice(value, s[idx++])) != 0;
	if (idx < s.size()) st.Powered = Parse_Atoi(Slice(value, s[idx++])) != 0;
	if (idx < s.size()) st.UpgradeCount = std::clamp(Parse_Atoi(Slice(value, s[idx++])), 0, MAX_UPGRADES);
	if (idx < s.size()) st.Spotlight = Parse_Atoi(Slice(value, s[idx++]));
	for (int i = 0; i < MAX_UPGRADES; ++i) {
		if (idx < s.size()) st.Upgrades[static_cast<std::size_t>(i)] = std::string(Trim(Slice(value, s[idx++])));
	}
	if (idx < s.size()) st.AIRepairs = Parse_Atoi(Slice(value, s[idx++])) != 0;
	if (idx < s.size()) st.Nominal = Parse_Atoi(Slice(value, s[idx++])) != 0;
	while (idx < s.size()) st.Extra.emplace_back(Slice(value, s[idx++]));

	out = std::move(st);
	return true;
}


std::string Format_Structure(Structure const & st, bool two_cell)
{
	std::string out;
	out.reserve(112);
	out.append(st.House);
	out.push_back(',');
	out.append(st.Type);
	out.push_back(',');
	out.append(std::to_string(st.Health));
	out.push_back(',');
	if (two_cell) {
		out.append(std::to_string(st.At.X));
		out.push_back(',');
		out.append(std::to_string(st.At.Y));
	} else {
		out.append(std::to_string(st.At.Y * 128 + st.At.X));
	}
	out.push_back(',');
	out.append(std::to_string(Wrap_Facing(st.Facing)));
	out.push_back(',');
	out.append(Normalize_Tag(st.Tag));
	out.push_back(',');
	out.push_back(st.Sellable ? '1' : '0');
	out.push_back(',');
	out.push_back(st.Rebuild ? '1' : '0');
	out.push_back(',');
	out.push_back(st.Powered ? '1' : '0');
	out.push_back(',');
	out.append(std::to_string(std::clamp(st.UpgradeCount, 0, MAX_UPGRADES)));
	out.push_back(',');
	out.append(std::to_string(st.Spotlight));
	for (int i = 0; i < MAX_UPGRADES; ++i) {
		out.push_back(',');
		out.append(Normalize_Upgrade(st.Upgrades[static_cast<std::size_t>(i)]));
	}
	out.push_back(',');
	out.push_back(st.AIRepairs ? '1' : '0');
	out.push_back(',');
	out.push_back(st.Nominal ? '1' : '0');
	for (std::string const & ex : st.Extra) {
		if (!ex.empty()) {
			out.push_back(',');
			out.append(ex);
		}
	}
	return out;
}


bool Parse_Terrain(std::string_view key, std::string_view value, bool two_cell, Terrain & out)
{
	std::string_view const type = Trim(value);
	if (type.empty() || Is_None_Token(type)) return false;
	int val = -1;
	if (!Parse_Int_Strict(key, val) || val < 0) return false;
	int const stride = two_cell ? 1000 : 128;
	out.Key = std::string(key);
	out.At = Place{val % stride, val / stride};
	out.Type = std::string(type);
	return true;
}


bool Parse_Smudge(std::string_view key, std::string_view value, Smudge & out)
{
	std::vector<Span> const s = Split_Strtok(value);
	if (static_cast<int>(s.size()) < MapRules::SMUDGE_FIELDS) return false;
	std::string_view const type = Trim(Slice(value, s[0]));
	if (type.empty() || Is_None_Token(type)) return false;

	out.Key = std::string(key);
	out.Type = std::string(type);
	out.At.X = Parse_Atoi(Slice(value, s[1]));
	out.At.Y = Parse_Atoi(Slice(value, s[2]));
	out.Data = (s.size() > 3) ? Parse_Atoi(Slice(value, s[3])) : 0;
	return true;
}


std::string Format_Smudge(Smudge const & sm)
{
	return sm.Type + "," + std::to_string(sm.At.X) + "," + std::to_string(sm.At.Y) + "," + std::to_string(sm.Data);
}


bool Extra_Tokens_Valid(std::vector<std::string> const & extra) noexcept
{
	for (std::string const & ex : extra) {
		if (!ex.empty() && !Valid_Ini_Token(ex)) return false;
	}
	return true;
}


// ---- Overlay & standing helpers for pure planners ----

bool Is_Bridge_Overlay(std::int32_t ov) noexcept
{
	if (ov == MapLand::OVERLAY_NONE) return false;
	OverlayType const t = static_cast<OverlayType>(ov);
	return Overlay_Is_High_Deck(t) || Overlay_Is_Any_Low_Bridge(t) || Low_Bridge_End_Index(t) != 0;
}


bool Is_Wall_Overlay(std::int32_t ov) noexcept
{
	return (ov >= OVERLAY_SANDBAG_WALL && ov <= OVERLAY_WOOD_WALL)
		|| ov == OVERLAY_FENCE || ov == OVERLAY_NOD_WALL;
}


bool Is_Rail_Overlay(std::int32_t ov) noexcept
{
	return (ov >= OVERLAY_TRAIN_01 && ov <= OVERLAY_TRAIN_16)
		|| (ov >= OVERLAY_TRAIN_TUNNEL_01 && ov <= OVERLAY_TRAIN_TUNNEL_04);
}


bool Is_Any_Tiberium_Overlay(std::int32_t ov) noexcept
{
	for (TiberiumRange const & r : STOCK_TIBERIUMS) {
		if (ov >= r.First && ov < r.First + r.Variety) return true;
	}
	return false;
}


TiberiumRange const * Stock_Tiberium_Of(std::int32_t ov) noexcept
{
	for (TiberiumRange const & r : STOCK_TIBERIUMS) {
		if (ov >= r.First && ov < r.First + r.Variety) return &r;
	}
	return nullptr;
}


bool In_Tiberium_Brush(std::int32_t ov, TiberiumBrush const & tib) noexcept
{
	return tib.FirstOverlay >= 0 && tib.Variety > 0
		&& ov >= tib.FirstOverlay && ov < tib.FirstOverlay + tib.Variety;
}


// Matches CellClass::Set_Under_Bridge (cell.cpp:1663-1790) and plantile.cpp:379-410.
bool Is_Under_High_Bridge_Deck(MapLand::Land const & land, int x, int y) noexcept
{
	auto check_ew = [&](int dy, int min_lanes) noexcept -> bool {
		MapLand::Cell const * const c = land.Get(x, y + dy);
		if (c == nullptr || c->Overlay == MapLand::OVERLAY_NONE) return false;
		OverlayType const ov = static_cast<OverlayType>(c->Overlay);
		if (ov == OVERLAY_BRIDGE1 || ov == OVERLAY_BRIDGE2 || ov == OVERLAY_RAIL_BRIDGE1 || ov == OVERLAY_RAIL_BRIDGE2) {
			return c->OverlayData < OVERLAYDATA_BRIDGE_NS_FULL1 && 3 >= min_lanes;
		}
		if (ov == OVERLAY_HIGHBRIDGE_TWO_EW) return 2 >= min_lanes;
		if (ov == OVERLAY_HIGHBRIDGE_TRUSS_EW) return 1 >= min_lanes;
		return false;
	};
	auto check_ns = [&](int dx, int min_lanes) noexcept -> bool {
		MapLand::Cell const * const c = land.Get(x + dx, y);
		if (c == nullptr || c->Overlay == MapLand::OVERLAY_NONE) return false;
		OverlayType const ov = static_cast<OverlayType>(c->Overlay);
		if (ov == OVERLAY_BRIDGE1 || ov == OVERLAY_BRIDGE2 || ov == OVERLAY_RAIL_BRIDGE1 || ov == OVERLAY_RAIL_BRIDGE2) {
			return c->OverlayData >= OVERLAYDATA_BRIDGE_NS_FULL1 && 3 >= min_lanes;
		}
		if (ov == OVERLAY_HIGHBRIDGE_TWO_NS) return 2 >= min_lanes;
		if (ov == OVERLAY_HIGHBRIDGE_TRUSS_NS) return 1 >= min_lanes;
		return false;
	};
	return check_ew(1, 1) || check_ew(2, 2) || check_ew(-1, 3)
		|| check_ns(1, 1) || check_ns(2, 2) || check_ns(-1, 3);
}


bool Has_Tube_At(MapLand::Land const & land, int x, int y) noexcept
{
	Place const p{x, y};
	for (MapLand::Tube const & t : land.Tubes()) {
		if (t.Enter == p || t.Exit == p) return true;
	}
	return false;
}


enum StandingFlags : std::uint8_t {
	SF_NONE = 0,
	SF_BUILDING = 1u << 0,
	SF_TERRAIN = 1u << 1,
	SF_UNIT = 1u << 2,
	SF_WATER = 1u << 3,
	SF_ROCK = 1u << 4,
	SF_SLOPE = 1u << 5,
};


std::uint8_t Classify_Standing_Section(std::string_view sec) noexcept
{
	if (Equals_CI(sec, "Structures")) return SF_BUILDING;
	if (Equals_CI(sec, "Terrain")) return SF_TERRAIN;
	if (Equals_CI(sec, "Units") || Equals_CI(sec, "Infantry") || Equals_CI(sec, "Aircraft")) return SF_UNIT;
	if (Equals_CI(sec, "Water")) return SF_WATER;
	if (Equals_CI(sec, "Rock") || Equals_CI(sec, "Cliff") || Equals_CI(sec, "Impassable")) return SF_ROCK;
	if (Equals_CI(sec, "Slope")) return SF_SLOPE;
	return SF_NONE;
}


std::unordered_map<std::uint64_t, std::uint8_t> Build_Standing_Map(std::vector<LandPlan::Standing> const & standing)
{
	std::unordered_map<std::uint64_t, std::uint8_t> map;
	if (standing.empty()) return map;
	map.reserve(standing.size() * 2 + 8);
	for (LandPlan::Standing const & s : standing) {
		std::uint8_t const flag = Classify_Standing_Section(s.Section);
		if (flag == SF_NONE) continue;
		for (Place const & p : s.Cells) {
			map[Pack_Place(p)] |= flag;
		}
	}
	return map;
}


std::uint8_t Standing_At(std::unordered_map<std::uint64_t, std::uint8_t> const & map, Place p) noexcept
{
	auto const it = map.find(Pack_Place(p));
	return it == map.end() ? SF_NONE : it->second;
}


std::uint32_t Cell_Hash(int x, int y, std::uint32_t seed) noexcept
{
	std::uint64_t h = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32)
		| static_cast<std::uint32_t>(y);
	h ^= static_cast<std::uint64_t>(seed) * 0x9E3779B97F4A7C15ull;
	h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ull;
	h = (h ^ (h >> 27)) * 0x94D049BB133111EBull;
	h ^= (h >> 31);
	return static_cast<std::uint32_t>(h ^ (h >> 32));
}


std::uint8_t Tiberium_Stage_For_Neighbours(int count, int frame_count) noexcept
{
	int const fc = (frame_count > 0) ? frame_count : 12;
	int const idx = (count % fc) % 13;
	return TIBERIUM_ADJ_STAGE[idx];
}


std::vector<Place> Dedupe_Places(std::vector<Place> const & cells)
{
	std::vector<Place> out;
	out.reserve(cells.size());
	std::unordered_set<std::uint64_t> seen;
	seen.reserve(cells.size() * 2 + 8);
	for (Place const & p : cells) {
		if (seen.insert(Pack_Place(p)).second) out.push_back(p);
	}
	return out;
}


bool Vector_Contains(std::vector<int> const & vec, int v) noexcept
{
	for (int x : vec) {
		if (x == v) return true;
	}
	return false;
}


bool Wall_Connects(WallSpec const & wall, std::int32_t ov) noexcept
{
	if (ov == MapLand::OVERLAY_NONE) return false;
	return ov == wall.OverlayId || Vector_Contains(wall.ConnectWith, ov);
}


bool Is_Known_Wall(std::int32_t ov, std::vector<int> const & extra_walls) noexcept
{
	if (ov == MapLand::OVERLAY_NONE) return false;
	return Is_Wall_Overlay(ov) || Vector_Contains(extra_walls, ov);
}

} // namespace


Section Section_From_Name(std::string_view name) noexcept
{
	if (Equals_CI(name, "Units")) return Section::UNITS;
	if (Equals_CI(name, "Infantry")) return Section::INFANTRY;
	if (Equals_CI(name, "Aircraft")) return Section::AIRCRAFT;
	if (Equals_CI(name, "Structures")) return Section::STRUCTURES;
	if (Equals_CI(name, "Terrain")) return Section::TERRAIN;
	if (Equals_CI(name, "Smudge")) return Section::SMUDGE;
	return Section::NONE;
}


bool Uses_Two_Cell_Format(MapText::Document const & doc) noexcept
{
	auto const fmt = doc.Get("Basic", "NewINIFormat");
	if (!fmt.has_value()) return true;
	return Parse_Ini_Int(*fmt, 4) >= 4;
}


// =============================================================================
// Lossless reading
// =============================================================================

std::vector<Unit> Read_Units(MapText::Document const & doc)
{
	bool const two_cell = Uses_Two_Cell_Format(doc);
	std::vector<MapText::Entry> const entries = doc.Entries("Units");
	std::vector<Unit> out;
	out.reserve(entries.size());
	for (MapText::Entry const & e : entries) {
		Unit u;
		if (Parse_Unit(e.Key, e.Value, two_cell, u)) out.push_back(std::move(u));
	}
	return out;
}


std::vector<Infantry> Read_Infantry(MapText::Document const & doc)
{
	bool const two_cell = Uses_Two_Cell_Format(doc);
	std::vector<MapText::Entry> const entries = doc.Entries("Infantry");
	std::vector<Infantry> out;
	out.reserve(entries.size());
	for (MapText::Entry const & e : entries) {
		Infantry inf;
		if (Parse_Infantry(e.Key, e.Value, two_cell, inf)) out.push_back(std::move(inf));
	}
	return out;
}


std::vector<Aircraft> Read_Aircraft(MapText::Document const & doc)
{
	bool const two_cell = Uses_Two_Cell_Format(doc);
	std::vector<MapText::Entry> const entries = doc.Entries("Aircraft");
	std::vector<Aircraft> out;
	out.reserve(entries.size());
	for (MapText::Entry const & e : entries) {
		Aircraft air;
		if (Parse_Aircraft(e.Key, e.Value, two_cell, air)) out.push_back(std::move(air));
	}
	return out;
}


std::vector<Structure> Read_Structures(MapText::Document const & doc)
{
	bool const two_cell = Uses_Two_Cell_Format(doc);
	std::vector<MapText::Entry> const entries = doc.Entries("Structures");
	std::vector<Structure> out;
	out.reserve(entries.size());
	for (MapText::Entry const & e : entries) {
		Structure st;
		if (Parse_Structure(e.Key, e.Value, two_cell, st)) out.push_back(std::move(st));
	}
	return out;
}


std::vector<Terrain> Read_Terrain(MapText::Document const & doc)
{
	bool const two_cell = Uses_Two_Cell_Format(doc);
	std::vector<MapText::Entry> const entries = doc.Entries("Terrain");
	std::vector<Terrain> out;
	out.reserve(entries.size());
	for (MapText::Entry const & e : entries) {
		Terrain t;
		if (Parse_Terrain(e.Key, e.Value, two_cell, t)) out.push_back(std::move(t));
	}
	return out;
}


std::vector<Smudge> Read_Smudges(MapText::Document const & doc)
{
	std::vector<MapText::Entry> const entries = doc.Entries("Smudge");
	std::vector<Smudge> out;
	out.reserve(entries.size());
	for (MapText::Entry const & e : entries) {
		Smudge sm;
		if (Parse_Smudge(e.Key, e.Value, sm)) out.push_back(std::move(sm));
	}
	return out;
}


std::optional<Unit> Get_Unit(MapText::Document const & doc, std::string_view key)
{
	auto const raw = doc.Get("Units", key);
	if (!raw.has_value()) return std::nullopt;
	Unit u;
	return Parse_Unit(key, *raw, Uses_Two_Cell_Format(doc), u) ? std::optional<Unit>(std::move(u)) : std::nullopt;
}


std::optional<Infantry> Get_Infantry(MapText::Document const & doc, std::string_view key)
{
	auto const raw = doc.Get("Infantry", key);
	if (!raw.has_value()) return std::nullopt;
	Infantry inf;
	return Parse_Infantry(key, *raw, Uses_Two_Cell_Format(doc), inf) ? std::optional<Infantry>(std::move(inf)) : std::nullopt;
}


std::optional<Aircraft> Get_Aircraft(MapText::Document const & doc, std::string_view key)
{
	auto const raw = doc.Get("Aircraft", key);
	if (!raw.has_value()) return std::nullopt;
	Aircraft air;
	return Parse_Aircraft(key, *raw, Uses_Two_Cell_Format(doc), air) ? std::optional<Aircraft>(std::move(air)) : std::nullopt;
}


std::optional<Structure> Get_Structure(MapText::Document const & doc, std::string_view key)
{
	auto const raw = doc.Get("Structures", key);
	if (!raw.has_value()) return std::nullopt;
	Structure st;
	return Parse_Structure(key, *raw, Uses_Two_Cell_Format(doc), st) ? std::optional<Structure>(std::move(st)) : std::nullopt;
}


std::optional<Terrain> Get_Terrain(MapText::Document const & doc, std::string_view key)
{
	auto const raw = doc.Get("Terrain", key);
	if (!raw.has_value()) return std::nullopt;
	Terrain t;
	return Parse_Terrain(key, *raw, Uses_Two_Cell_Format(doc), t) ? std::optional<Terrain>(std::move(t)) : std::nullopt;
}


std::optional<Smudge> Get_Smudge(MapText::Document const & doc, std::string_view key)
{
	auto const raw = doc.Get("Smudge", key);
	if (!raw.has_value()) return std::nullopt;
	Smudge sm;
	return Parse_Smudge(key, *raw, sm) ? std::optional<Smudge>(std::move(sm)) : std::nullopt;
}


// =============================================================================
// Surgical add / put / move / remove / upgrades / Follows
// =============================================================================

std::string Add_Unit(MapText::Document & doc, Unit item)
{
	bool const two_cell = Uses_Two_Cell_Format(doc);
	if (!Valid_Ini_Token(item.House) || !Valid_Ini_Token(item.Type) || !Valid_Cell_For_Format(item.At, two_cell)
		|| (!item.Mission.empty() && !Valid_Ini_Token(item.Mission))
		|| (!item.Tag.empty() && !Valid_Ini_Token(item.Tag))
		|| !Extra_Tokens_Valid(item.Extra)) {
		return {};
	}
	std::string key = item.Key.empty() ? Next_Free_Numeric_Key(doc, "Units") : item.Key;
	if (!Valid_Ini_Key(key)) return {};
	item.Key = key;
	doc.Set("Units", key, Format_Unit(item, two_cell));
	return key;
}


std::string Add_Infantry(MapText::Document & doc, Infantry item)
{
	bool const two_cell = Uses_Two_Cell_Format(doc);
	if (!Valid_Ini_Token(item.House) || !Valid_Ini_Token(item.Type) || !Valid_Cell_For_Format(item.At, two_cell)
		|| (!item.Mission.empty() && !Valid_Ini_Token(item.Mission))
		|| (!item.Tag.empty() && !Valid_Ini_Token(item.Tag))
		|| !Extra_Tokens_Valid(item.Extra)) {
		return {};
	}
	std::string key = item.Key.empty() ? Next_Free_Numeric_Key(doc, "Infantry") : item.Key;
	if (!Valid_Ini_Key(key)) return {};
	item.Key = key;
	doc.Set("Infantry", key, Format_Infantry(item, two_cell));
	return key;
}


std::string Add_Aircraft(MapText::Document & doc, Aircraft item)
{
	bool const two_cell = Uses_Two_Cell_Format(doc);
	if (!Valid_Ini_Token(item.House) || !Valid_Ini_Token(item.Type) || !Valid_Cell_For_Format(item.At, two_cell)
		|| (!item.Mission.empty() && !Valid_Ini_Token(item.Mission))
		|| (!item.Tag.empty() && !Valid_Ini_Token(item.Tag))
		|| !Extra_Tokens_Valid(item.Extra)) {
		return {};
	}
	std::string key = item.Key.empty() ? Next_Free_Numeric_Key(doc, "Aircraft") : item.Key;
	if (!Valid_Ini_Key(key)) return {};
	item.Key = key;
	doc.Set("Aircraft", key, Format_Aircraft(item, two_cell));
	return key;
}


std::string Add_Structure(MapText::Document & doc, Structure item)
{
	bool const two_cell = Uses_Two_Cell_Format(doc);
	if (!Valid_Ini_Token(item.House) || !Valid_Ini_Token(item.Type) || !Valid_Cell_For_Format(item.At, two_cell)
		|| (!item.Tag.empty() && !Valid_Ini_Token(item.Tag))
		|| !Extra_Tokens_Valid(item.Extra)) {
		return {};
	}
	for (std::string const & upg : item.Upgrades) {
		if (!upg.empty() && !Valid_Ini_Token(upg)) return {};
	}
	std::string key = item.Key.empty() ? Next_Free_Numeric_Key(doc, "Structures") : item.Key;
	if (!Valid_Ini_Key(key)) return {};
	item.Key = key;
	doc.Set("Structures", key, Format_Structure(item, two_cell));
	return key;
}


std::string Add_Terrain(MapText::Document & doc, Terrain item)
{
	bool const two_cell = Uses_Two_Cell_Format(doc);
	std::string_view const type = Trim(item.Type);
	if (!Valid_Ini_Token(type) || Is_None_Token(type)) return {};

	int const stride = two_cell ? 1000 : 128;
	std::string key = item.Key;
	if (key.empty()) {
		if (!Valid_Cell_For_Format(item.At, two_cell)) return {};
		key = std::to_string(item.At.Y * stride + item.At.X);
	} else {
		int val = -1;
		if (!Parse_Int_Strict(key, val) || val < 0) return {};
	}
	doc.Set("Terrain", key, type);
	return key;
}


std::string Add_Smudge(MapText::Document & doc, Smudge item)
{
	std::string_view const type = Trim(item.Type);
	if (!Valid_Ini_Token(type) || Is_None_Token(type) || item.At.X < 0 || item.At.Y < 0) return {};
	std::string key = item.Key.empty() ? Next_Free_Numeric_Key(doc, "Smudge") : item.Key;
	if (!Valid_Ini_Key(key)) return {};
	item.Key = key;
	item.Type = std::string(type);
	doc.Set("Smudge", key, Format_Smudge(item));
	return key;
}


bool Put_Unit(MapText::Document & doc, Unit const & item)
{
	if (item.Key.empty()) return false;
	auto const cur = Get_Unit(doc, item.Key);
	if (!cur.has_value()) return false;
	if (*cur == item) return true;
	bool const two_cell = Uses_Two_Cell_Format(doc);
	if (!Valid_Ini_Token(item.House) || !Valid_Ini_Token(item.Type) || !Valid_Cell_For_Format(item.At, two_cell)
		|| (!item.Mission.empty() && !Valid_Ini_Token(item.Mission))
		|| (!item.Tag.empty() && !Valid_Ini_Token(item.Tag))
		|| !Extra_Tokens_Valid(item.Extra)) {
		return false;
	}
	doc.Set("Units", item.Key, Format_Unit(item, two_cell));
	return true;
}


bool Put_Infantry(MapText::Document & doc, Infantry const & item)
{
	if (item.Key.empty()) return false;
	auto const cur = Get_Infantry(doc, item.Key);
	if (!cur.has_value()) return false;
	if (*cur == item) return true;
	bool const two_cell = Uses_Two_Cell_Format(doc);
	if (!Valid_Ini_Token(item.House) || !Valid_Ini_Token(item.Type) || !Valid_Cell_For_Format(item.At, two_cell)
		|| (!item.Mission.empty() && !Valid_Ini_Token(item.Mission))
		|| (!item.Tag.empty() && !Valid_Ini_Token(item.Tag))
		|| !Extra_Tokens_Valid(item.Extra)) {
		return false;
	}
	doc.Set("Infantry", item.Key, Format_Infantry(item, two_cell));
	return true;
}


bool Put_Aircraft(MapText::Document & doc, Aircraft const & item)
{
	if (item.Key.empty()) return false;
	auto const cur = Get_Aircraft(doc, item.Key);
	if (!cur.has_value()) return false;
	if (*cur == item) return true;
	bool const two_cell = Uses_Two_Cell_Format(doc);
	if (!Valid_Ini_Token(item.House) || !Valid_Ini_Token(item.Type) || !Valid_Cell_For_Format(item.At, two_cell)
		|| (!item.Mission.empty() && !Valid_Ini_Token(item.Mission))
		|| (!item.Tag.empty() && !Valid_Ini_Token(item.Tag))
		|| !Extra_Tokens_Valid(item.Extra)) {
		return false;
	}
	doc.Set("Aircraft", item.Key, Format_Aircraft(item, two_cell));
	return true;
}


bool Put_Structure(MapText::Document & doc, Structure const & item)
{
	if (item.Key.empty()) return false;
	auto const cur = Get_Structure(doc, item.Key);
	if (!cur.has_value()) return false;
	if (*cur == item) return true;
	bool const two_cell = Uses_Two_Cell_Format(doc);
	if (!Valid_Ini_Token(item.House) || !Valid_Ini_Token(item.Type) || !Valid_Cell_For_Format(item.At, two_cell)
		|| (!item.Tag.empty() && !Valid_Ini_Token(item.Tag))
		|| !Extra_Tokens_Valid(item.Extra)) {
		return false;
	}
	for (std::string const & upg : item.Upgrades) {
		if (!upg.empty() && !Valid_Ini_Token(upg)) return false;
	}
	doc.Set("Structures", item.Key, Format_Structure(item, two_cell));
	return true;
}


bool Move_Object(MapText::Document & doc, ObjectRef const & ref, Place to, int spot,
	bool on_bridge, ObjectRef * out_new_ref)
{
	if (!ref.Valid()) return false;
	bool const two_cell = Uses_Two_Cell_Format(doc);

	switch (ref.Kind) {
	case Section::UNITS: {
		auto u = Get_Unit(doc, ref.Key);
		if (!u.has_value() || !Valid_Cell_For_Format(to, two_cell)) return false;
		u->At = to;
		u->OnBridge = on_bridge;
		if (!Put_Unit(doc, *u)) return false;
		if (out_new_ref) *out_new_ref = ref;
		return true;
	}
	case Section::INFANTRY: {
		auto inf = Get_Infantry(doc, ref.Key);
		if (!inf.has_value() || !Valid_Cell_For_Format(to, two_cell)) return false;
		inf->At = to;
		if (spot >= 0 && spot < INFANTRY_SPOTS) inf->Spot = spot;
		inf->OnBridge = on_bridge;
		if (!Put_Infantry(doc, *inf)) return false;
		if (out_new_ref) *out_new_ref = ref;
		return true;
	}
	case Section::AIRCRAFT: {
		auto air = Get_Aircraft(doc, ref.Key);
		if (!air.has_value() || !Valid_Cell_For_Format(to, two_cell)) return false;
		air->At = to;
		if (!Put_Aircraft(doc, *air)) return false;
		if (out_new_ref) *out_new_ref = ref;
		return true;
	}
	case Section::STRUCTURES: {
		auto st = Get_Structure(doc, ref.Key);
		if (!st.has_value() || !Valid_Cell_For_Format(to, two_cell)) return false;
		st->At = to;
		if (!Put_Structure(doc, *st)) return false;
		if (out_new_ref) *out_new_ref = ref;
		return true;
	}
	case Section::TERRAIN: {
		if (!doc.Get("Terrain", ref.Key).has_value() || !Valid_Cell_For_Format(to, two_cell)) return false;
		int const stride = two_cell ? 1000 : 128;
		std::string const new_key = std::to_string(to.Y * stride + to.X);
		if (new_key != ref.Key && !doc.Rename("Terrain", ref.Key, new_key)) return false;
		if (out_new_ref) *out_new_ref = ObjectRef{Section::TERRAIN, new_key};
		return true;
	}
	case Section::SMUDGE: {
		auto sm = Get_Smudge(doc, ref.Key);
		if (!sm.has_value() || to.X < 0 || to.Y < 0) return false;
		if (sm->At != to) {
			sm->At = to;
			doc.Set("Smudge", sm->Key, Format_Smudge(*sm));
		}
		if (out_new_ref) *out_new_ref = ref;
		return true;
	}
	default:
		return false;
	}
}


bool Remove_Object(MapText::Document & doc, ObjectRef const & ref)
{
	if (!ref.Valid()) return false;
	if (ref.Kind != Section::UNITS) {
		return doc.Remove(Section_Name(ref.Kind), ref.Key);
	}

	// Remap 0-based positional Follows indices across remaining [Units] entries (unit.cpp:10250).
	std::vector<MapText::Entry> const entries = doc.Entries("Units");
	int removed_idx = -1;
	for (std::size_t i = 0; i < entries.size(); ++i) {
		if (entries[i].Key == ref.Key) {
			removed_idx = static_cast<int>(i);
			break;
		}
	}
	if (removed_idx < 0) return false;
	if (!doc.Remove("Units", ref.Key)) return false;

	bool const two_cell = Uses_Two_Cell_Format(doc);
	std::size_t const follows_slot = two_cell ? 11u : 10u;
	int const total = static_cast<int>(entries.size());

	for (std::size_t i = 0; i < entries.size(); ++i) {
		if (static_cast<int>(i) == removed_idx) continue;
		std::vector<Span> const s = Split_Strtok(entries[i].Value);
		if (s.size() <= follows_slot) continue;
		int const old_f = Parse_Atoi(Slice(entries[i].Value, s[follows_slot]));
		if (old_f < 0) continue;

		int new_f = old_f;
		if (old_f == removed_idx) {
			new_f = -1;
		} else if (old_f > removed_idx && old_f < total) {
			new_f = old_f - 1;
		}
		if (new_f != old_f) {
			doc.Set("Units", entries[i].Key, Replace_Span(entries[i].Value, s[follows_slot], std::to_string(new_f)));
		}
	}
	return true;
}


bool Add_Structure_Upgrade(MapText::Document & doc, std::string_view key, std::string_view upgrade_type, int max_slots)
{
	std::string_view const upg = Trim(upgrade_type);
	if (Is_None_Token(upg) || !Valid_Ini_Token(upg)) return false;
	int const limit = std::clamp(max_slots, 0, MAX_UPGRADES);
	if (limit <= 0) return false;

	auto st = Get_Structure(doc, key);
	if (!st.has_value()) return false;

	int slot = -1;
	for (int i = 0; i < limit; ++i) {
		if (Is_None_Token(st->Upgrades[static_cast<std::size_t>(i)])) {
			slot = i;
			break;
		}
	}
	if (slot < 0) return false;

	st->Upgrades[static_cast<std::size_t>(slot)] = std::string(upg);
	st->UpgradeCount = Compute_Upgrade_Count(st->Upgrades);
	return Put_Structure(doc, *st);
}


bool Set_Structure_Upgrade(MapText::Document & doc, std::string_view key, int slot, std::string_view upgrade_type)
{
	if (slot < 0 || slot >= MAX_UPGRADES) return false;
	std::string const upg = Normalize_Upgrade(upgrade_type);
	if (!Valid_Ini_Token(upg)) return false;

	auto st = Get_Structure(doc, key);
	if (!st.has_value()) return false;

	st->Upgrades[static_cast<std::size_t>(slot)] = upg;
	st->UpgradeCount = Compute_Upgrade_Count(st->Upgrades);
	return Put_Structure(doc, *st);
}


bool Follows_Creates_Cycle(std::vector<Unit> const & units, int entry_index, int target_index) noexcept
{
	int const n = static_cast<int>(units.size());
	if (target_index < 0 || entry_index < 0 || entry_index >= n || target_index >= n) return false;

	int cur = target_index;
	for (int steps = 0; cur >= 0 && cur < n && steps <= n; ++steps) {
		if (cur == entry_index) return true;
		cur = units[static_cast<std::size_t>(cur)].Follows;
	}
	return false;
}


std::optional<ObjectRef> Find_Terrain_At(MapText::Document const & doc, Place at)
{
	bool const two_cell = Uses_Two_Cell_Format(doc);
	if (!Valid_Cell_For_Format(at, two_cell)) return std::nullopt;
	int const stride = two_cell ? 1000 : 128;
	std::string const key = std::to_string(at.Y * stride + at.X);
	if (auto const v = doc.Get("Terrain", key); v.has_value() && !Is_None_Token(*v)) {
		return ObjectRef{Section::TERRAIN, key};
	}
	for (MapText::Entry const & e : doc.Entries("Terrain")) {
		Terrain t;
		if (Parse_Terrain(e.Key, e.Value, two_cell, t) && t.At == at) {
			return ObjectRef{Section::TERRAIN, e.Key};
		}
	}
	return std::nullopt;
}


std::optional<ObjectRef> Find_Smudge_At(MapText::Document const & doc, Place at)
{
	std::optional<ObjectRef> found;
	for (MapText::Entry const & e : doc.Entries("Smudge")) {
		Smudge sm;
		if (Parse_Smudge(e.Key, e.Value, sm) && sm.At == at) {
			found = ObjectRef{Section::SMUDGE, e.Key};
		}
	}
	return found;
}


// =============================================================================
// Start positions ([Waypoints] 0..7)
// =============================================================================

std::vector<StartPos> Read_Starts(MapText::Document const & doc)
{
	std::vector<StartPos> out;
	out.reserve(START_COUNT);
	for (int i = 0; i < START_COUNT; ++i) {
		auto const raw = doc.Get("Waypoints", std::to_string(i));
		if (!raw.has_value()) continue;
		int const val = Parse_Ini_Int(*raw, 0);
		if (val <= 0) continue;
		out.push_back(StartPos{i, Place{val % 1000, val / 1000}});
	}
	return out;
}


bool Set_Start(MapText::Document & doc, int index, Place at)
{
	if (index < 0 || index >= START_COUNT) return false;
	if (at.X < 0 || at.X >= 1000 || at.Y < 0 || at.Y >= 32767) return false;
	int const encoded = at.Y * 1000 + at.X;
	if (encoded <= 0) return false;
	doc.Set("Waypoints", std::to_string(index), std::to_string(encoded));
	return true;
}


bool Remove_Start(MapText::Document & doc, int index)
{
	if (index < 0 || index >= START_COUNT) return false;
	return doc.Remove("Waypoints", std::to_string(index));
}


int Find_Start_At(MapText::Document const & doc, Place at)
{
	for (StartPos const & sp : Read_Starts(doc)) {
		if (sp.At == at) return sp.Index;
	}
	return -1;
}


// =============================================================================
// Base plan nodes ([<House>] / [Spawn1..8])
// =============================================================================

std::vector<std::string> Base_Node_Houses(MapText::Document const & doc)
{
	std::vector<std::string> out;
	std::unordered_set<std::string> seen;

	auto consider = [&](std::string const & name) {
		if (name.empty() || !doc.Has(name) || !seen.insert(name).second) return;
		if (!Read_Base_Nodes(doc, name).empty()) out.push_back(name);
	};

	for (MapText::Entry const & e : doc.Entries("Houses")) consider(e.Value);
	for (char const * sp : SPAWN_SECTIONS) consider(sp);
	for (std::string const & sec : doc.Sections()) {
		if (doc.Get(sec, "NodeCount").has_value()) consider(sec);
	}
	return out;
}


std::vector<BaseNode> Read_Base_Nodes(MapText::Document const & doc, std::string_view house)
{
	std::vector<BaseNode> out;
	if (house.empty() || !doc.Has(house)) return out;
	auto const nc_raw = doc.Get(house, "NodeCount");
	if (!nc_raw.has_value()) return out;

	int const count = Parse_Ini_Int(*nc_raw, 0);
	if (count <= 0) return out;
	out.reserve(static_cast<std::size_t>(std::min(count, 1000)));

	for (int i = 0; i < count; ++i) {
		char key[16];
		std::snprintf(key, sizeof(key), "%03d", i);
		auto const val = doc.Get(house, key);
		if (!val.has_value()) break;		// Matches base.cpp:474: list ends at first missing entry.

		std::vector<Span> const s = Split_Strtok(*val);
		if (static_cast<int>(s.size()) < MapRules::NODE_FIELDS) continue;

		std::string_view const tok = Trim(Slice(*val, s[0]));
		if (tok.empty()) continue;
		if (tok.front() == '-' && Parse_Atoi(tok) < -3) continue;	// Matches base.cpp:483-487.

		BaseNode node;
		node.House = std::string(house);
		node.Index = i;
		node.Type = std::string(tok);
		node.At.X = Parse_Atoi(Slice(*val, s[1]));
		node.At.Y = Parse_Atoi(Slice(*val, s[2]));
		out.push_back(std::move(node));
	}
	return out;
}


int Get_Percent_Built(MapText::Document const & doc, std::string_view house)
{
	if (house.empty()) return 0;
	auto const raw = doc.Get(house, "PercentBuilt");
	return raw.has_value() ? Parse_Ini_Int(*raw, 0) : 0;
}


bool Set_Percent_Built(MapText::Document & doc, std::string_view house, int percent)
{
	if (!Valid_Ini_Section(house)) return false;
	doc.Set(house, "PercentBuilt", std::to_string(std::clamp(percent, 0, 100)));
	return true;
}


int Add_Base_Node(MapText::Document & doc, std::string_view house, std::string_view type, Place at, bool enable_mp_nodes)
{
	std::string_view const clean_type = Trim(type);
	if (!Valid_Ini_Section(house) || !Valid_Ini_Token(clean_type) || at.X < 0 || at.Y < 0) return -1;
	if (clean_type.front() == '-') {
		int num = 0;
		if (!Parse_Int_Strict(clean_type, num) || num < -3 || num > -1) return -1;
	}

	int const count = std::max(0, Parse_Ini_Int(doc.Get(house, "NodeCount").value_or("0"), 0));
	int next_idx = 0;
	while (next_idx < count) {
		char key[16];
		std::snprintf(key, sizeof(key), "%03d", next_idx);
		if (!doc.Get(house, key).has_value()) break;
		++next_idx;
	}

	char key[16];
	std::snprintf(key, sizeof(key), "%03d", next_idx);
	std::string const val = std::string(clean_type) + "," + std::to_string(at.X) + "," + std::to_string(at.Y);
	doc.Set(house, "NodeCount", std::to_string(next_idx + 1));
	doc.Set(house, key, val);
	if (enable_mp_nodes) {
		doc.Set("Basic", "UseMPAIBaseNodes", "yes");
	}
	return next_idx;
}


bool Remove_Base_Node(MapText::Document & doc, std::string_view house, int index)
{
	if (!Valid_Ini_Section(house) || index < 0 || !doc.Has(house)) return false;
	auto const nc_raw = doc.Get(house, "NodeCount");
	if (!nc_raw.has_value()) return false;
	int const count = Parse_Ini_Int(*nc_raw, 0);
	if (count <= 0) return false;

	std::vector<std::string> entries;
	entries.reserve(static_cast<std::size_t>(std::min(count, 1000)));
	for (int i = 0; i < count; ++i) {
		char key[16];
		std::snprintf(key, sizeof(key), "%03d", i);
		auto const val = doc.Get(house, key);
		if (!val.has_value()) break;
		entries.push_back(*val);
	}
	if (index >= static_cast<int>(entries.size())) return false;

	entries.erase(entries.begin() + index);
	for (std::size_t i = static_cast<std::size_t>(index); i < entries.size(); ++i) {
		char key[16];
		std::snprintf(key, sizeof(key), "%03d", static_cast<int>(i));
		doc.Set(house, key, entries[i]);
	}
	char last_key[16];
	std::snprintf(last_key, sizeof(last_key), "%03d", static_cast<int>(entries.size()));
	doc.Remove(house, last_key);
	doc.Set(house, "NodeCount", std::to_string(entries.size()));
	return true;
}


// =============================================================================
// Multi-selection summary & property patch
// =============================================================================

SelectionSummary Summarize_Selection(MapText::Document const & doc, std::vector<ObjectRef> const & refs)
{
	SelectionSummary sum;
	std::unordered_set<std::string> seen;
	seen.reserve(refs.size() * 2 + 8);
	bool type_set = false;
	bool type_mixed = false;

	auto observe_common_meta = [&](Section kind, std::string const & type) {
		if (sum.Count == 0) {
			sum.SameSection = kind;
		} else if (sum.SameSection != kind) {
			sum.SameSection = Section::NONE;
		}
		if (!type_set) {
			type_set = true;
			sum.SameType = type;
		} else if (!type_mixed && sum.SameType != type) {
			type_mixed = true;
			sum.SameType.clear();
		}
		++sum.Count;
	};

	for (ObjectRef const & ref : refs) {
		if (!ref.Valid()) continue;
		std::string const dedupe_key = std::to_string(static_cast<int>(ref.Kind)) + ":" + ref.Key;
		if (!seen.insert(dedupe_key).second) continue;

		switch (ref.Kind) {
		case Section::UNITS: {
			auto const u = Get_Unit(doc, ref.Key);
			if (!u.has_value()) continue;
			observe_common_meta(ref.Kind, u->Type);
			sum.HasUnits = true;
			sum.House.Observe(u->House);
			sum.Facing.Observe(Wrap_Facing(u->Facing));
			sum.Health.Observe(u->Health);
			sum.Rank.Observe(u->Rank);
			sum.Mission.Observe(u->Mission);
			sum.Tag.Observe(Normalize_Tag(u->Tag));
			sum.Group.Observe(u->Group);
			sum.OnBridge.Observe(u->OnBridge);
			sum.Follows.Observe(u->Follows);
			sum.Recruitable.Observe(u->Recruitable);
			sum.Autocreate.Observe(u->Autocreate);
			break;
		}
		case Section::INFANTRY: {
			auto const inf = Get_Infantry(doc, ref.Key);
			if (!inf.has_value()) continue;
			observe_common_meta(ref.Kind, inf->Type);
			sum.HasInfantry = true;
			sum.House.Observe(inf->House);
			sum.Facing.Observe(Wrap_Facing(inf->Facing));
			sum.Health.Observe(inf->Health);
			sum.Rank.Observe(inf->Rank);
			sum.Mission.Observe(inf->Mission);
			sum.Tag.Observe(Normalize_Tag(inf->Tag));
			sum.Group.Observe(inf->Group);
			sum.OnBridge.Observe(inf->OnBridge);
			sum.Recruitable.Observe(inf->Recruitable);
			sum.Autocreate.Observe(inf->Autocreate);
			break;
		}
		case Section::AIRCRAFT: {
			auto const air = Get_Aircraft(doc, ref.Key);
			if (!air.has_value()) continue;
			observe_common_meta(ref.Kind, air->Type);
			sum.HasAircraft = true;
			sum.House.Observe(air->House);
			sum.Facing.Observe(Wrap_Facing(air->Facing));
			sum.Health.Observe(air->Health);
			sum.Rank.Observe(air->Rank);
			sum.Mission.Observe(air->Mission);
			sum.Tag.Observe(Normalize_Tag(air->Tag));
			sum.Group.Observe(air->Group);
			sum.Recruitable.Observe(air->Recruitable);
			sum.Autocreate.Observe(air->Autocreate);
			break;
		}
		case Section::STRUCTURES: {
			auto const st = Get_Structure(doc, ref.Key);
			if (!st.has_value()) continue;
			observe_common_meta(ref.Kind, st->Type);
			sum.HasStructures = true;
			sum.House.Observe(st->House);
			sum.Facing.Observe(Wrap_Facing(st->Facing));
			sum.Health.Observe(st->Health);
			sum.Tag.Observe(Normalize_Tag(st->Tag));
			sum.Sellable.Observe(st->Sellable);
			sum.Rebuild.Observe(st->Rebuild);
			sum.Powered.Observe(st->Powered);
			sum.AIRepairs.Observe(st->AIRepairs);
			sum.Nominal.Observe(st->Nominal);
			sum.Spotlight.Observe(st->Spotlight);
			for (int i = 0; i < MAX_UPGRADES; ++i) {
				sum.Upgrades[static_cast<std::size_t>(i)].Observe(Normalize_Upgrade(st->Upgrades[static_cast<std::size_t>(i)]));
			}
			break;
		}
		case Section::TERRAIN: {
			auto const t = Get_Terrain(doc, ref.Key);
			if (!t.has_value()) continue;
			observe_common_meta(ref.Kind, t->Type);
			break;
		}
		case Section::SMUDGE: {
			auto const sm = Get_Smudge(doc, ref.Key);
			if (!sm.has_value()) continue;
			observe_common_meta(ref.Kind, sm->Type);
			break;
		}
		default:
			break;
		}
	}
	return sum;
}


bool Apply_Property_Patch(MapText::Document & doc, std::vector<ObjectRef> const & refs, PropertyPatch const & patch)
{
	if (refs.empty()) return false;

	// Precompute [Units] positional table only if Follows is being modified.
	std::vector<Unit> unit_table;
	std::unordered_map<std::string, int> unit_index_by_key;
	if (patch.Follows.has_value()) {
		bool const two_cell = Uses_Two_Cell_Format(doc);
		std::vector<MapText::Entry> const entries = doc.Entries("Units");
		unit_table.resize(entries.size());
		unit_index_by_key.reserve(entries.size() * 2 + 8);
		for (std::size_t i = 0; i < entries.size(); ++i) {
			unit_index_by_key.emplace(entries[i].Key, static_cast<int>(i));
			Parse_Unit(entries[i].Key, entries[i].Value, two_cell, unit_table[i]);
		}
	}

	std::unordered_set<std::string> seen;
	seen.reserve(refs.size() * 2 + 8);
	bool any_changed = false;

	for (ObjectRef const & ref : refs) {
		if (!ref.Valid()) continue;
		std::string const dedupe_key = std::to_string(static_cast<int>(ref.Kind)) + ":" + ref.Key;
		if (!seen.insert(dedupe_key).second) continue;

		switch (ref.Kind) {
		case Section::UNITS: {
			auto cur = Get_Unit(doc, ref.Key);
			if (!cur.has_value()) continue;
			Unit next = *cur;
			if (patch.House.has_value() && Valid_Ini_Token(*patch.House)) next.House = *patch.House;
			if (patch.Facing.has_value()) next.Facing = Wrap_Facing(*patch.Facing);
			if (patch.Health.has_value()) next.Health = Clamp_Health(*patch.Health);
			if (patch.Rank.has_value()) next.Rank = *patch.Rank;
			if (patch.Mission.has_value() && Valid_Ini_Token(*patch.Mission)) next.Mission = Normalize_Mission(*patch.Mission);
			if (patch.Tag.has_value()) {
				std::string const tag = Normalize_Tag(*patch.Tag);
				if (Valid_Ini_Token(tag)) next.Tag = tag;
			}
			if (patch.Group.has_value()) next.Group = *patch.Group;
			if (patch.OnBridge.has_value()) next.OnBridge = *patch.OnBridge;
			if (patch.Follows.has_value()) {
				int const target = *patch.Follows;
				auto const it = unit_index_by_key.find(ref.Key);
				if (target < 0) {
					next.Follows = -1;
					if (it != unit_index_by_key.end()) unit_table[static_cast<std::size_t>(it->second)].Follows = -1;
				} else if (it != unit_index_by_key.end() && target < static_cast<int>(unit_table.size())
					&& !Follows_Creates_Cycle(unit_table, it->second, target)) {
					next.Follows = target;
					unit_table[static_cast<std::size_t>(it->second)].Follows = target;
				}
			}
			if (patch.Recruitable.has_value()) next.Recruitable = *patch.Recruitable;
			if (patch.Autocreate.has_value()) next.Autocreate = *patch.Autocreate;
			if (next != *cur && Put_Unit(doc, next)) any_changed = true;
			break;
		}
		case Section::INFANTRY: {
			auto cur = Get_Infantry(doc, ref.Key);
			if (!cur.has_value()) continue;
			Infantry next = *cur;
			if (patch.House.has_value() && Valid_Ini_Token(*patch.House)) next.House = *patch.House;
			if (patch.Facing.has_value()) next.Facing = Wrap_Facing(*patch.Facing);
			if (patch.Health.has_value()) next.Health = Clamp_Health(*patch.Health);
			if (patch.Rank.has_value()) next.Rank = *patch.Rank;
			if (patch.Mission.has_value() && Valid_Ini_Token(*patch.Mission)) next.Mission = Normalize_Mission(*patch.Mission);
			if (patch.Tag.has_value()) {
				std::string const tag = Normalize_Tag(*patch.Tag);
				if (Valid_Ini_Token(tag)) next.Tag = tag;
			}
			if (patch.Group.has_value()) next.Group = *patch.Group;
			if (patch.OnBridge.has_value()) next.OnBridge = *patch.OnBridge;
			if (patch.Recruitable.has_value()) next.Recruitable = *patch.Recruitable;
			if (patch.Autocreate.has_value()) next.Autocreate = *patch.Autocreate;
			if (next != *cur && Put_Infantry(doc, next)) any_changed = true;
			break;
		}
		case Section::AIRCRAFT: {
			auto cur = Get_Aircraft(doc, ref.Key);
			if (!cur.has_value()) continue;
			Aircraft next = *cur;
			if (patch.House.has_value() && Valid_Ini_Token(*patch.House)) next.House = *patch.House;
			if (patch.Facing.has_value()) next.Facing = Wrap_Facing(*patch.Facing);
			if (patch.Health.has_value()) next.Health = Clamp_Health(*patch.Health);
			if (patch.Rank.has_value()) next.Rank = *patch.Rank;
			if (patch.Mission.has_value() && Valid_Ini_Token(*patch.Mission)) next.Mission = Normalize_Mission(*patch.Mission);
			if (patch.Tag.has_value()) {
				std::string const tag = Normalize_Tag(*patch.Tag);
				if (Valid_Ini_Token(tag)) next.Tag = tag;
			}
			if (patch.Group.has_value()) next.Group = *patch.Group;
			if (patch.Recruitable.has_value()) next.Recruitable = *patch.Recruitable;
			if (patch.Autocreate.has_value()) next.Autocreate = *patch.Autocreate;
			if (next != *cur && Put_Aircraft(doc, next)) any_changed = true;
			break;
		}
		case Section::STRUCTURES: {
			auto cur = Get_Structure(doc, ref.Key);
			if (!cur.has_value()) continue;
			Structure next = *cur;
			if (patch.House.has_value() && Valid_Ini_Token(*patch.House)) next.House = *patch.House;
			if (patch.Facing.has_value()) next.Facing = Wrap_Facing(*patch.Facing);
			if (patch.Health.has_value()) next.Health = Clamp_Health(*patch.Health);
			if (patch.Tag.has_value()) {
				std::string const tag = Normalize_Tag(*patch.Tag);
				if (Valid_Ini_Token(tag)) next.Tag = tag;
			}
			if (patch.Sellable.has_value()) next.Sellable = *patch.Sellable;
			if (patch.Rebuild.has_value()) next.Rebuild = *patch.Rebuild;
			if (patch.Powered.has_value()) next.Powered = *patch.Powered;
			if (patch.AIRepairs.has_value()) next.AIRepairs = *patch.AIRepairs;
			if (patch.Nominal.has_value()) next.Nominal = *patch.Nominal;
			if (patch.Spotlight.has_value()) next.Spotlight = std::clamp(*patch.Spotlight, 0, SPOTLIGHT_COUNT - 1);
			bool upg_changed = false;
			for (int i = 0; i < MAX_UPGRADES; ++i) {
				auto const & opt = patch.Upgrades[static_cast<std::size_t>(i)];
				if (!opt.has_value()) continue;
				std::string const upg = Normalize_Upgrade(*opt);
				if (Valid_Ini_Token(upg)) {
					next.Upgrades[static_cast<std::size_t>(i)] = upg;
					upg_changed = true;
				}
			}
			if (upg_changed) next.UpgradeCount = Compute_Upgrade_Count(next.Upgrades);
			if (next != *cur && Put_Structure(doc, next)) any_changed = true;
			break;
		}
		default:
			break;
		}
	}
	return any_changed;
}


// =============================================================================
// Pure overlay planners
// =============================================================================

std::vector<Place> Wall_Line_Cells(Place from, Place to)
{
	std::vector<Place> out;
	int const dx = std::abs(to.X - from.X);
	int const dy = std::abs(to.Y - from.Y);
	int const sx = (to.X >= from.X) ? 1 : -1;
	int const sy = (to.Y >= from.Y) ? 1 : -1;
	out.reserve(static_cast<std::size_t>(dx + dy + 1));

	int x = from.X;
	int y = from.Y;
	out.push_back(Place{x, y});

	if (dx >= dy) {
		while (x != to.X) {
			x += sx;
			out.push_back(Place{x, y});
		}
		while (y != to.Y) {
			y += sy;
			out.push_back(Place{x, y});
		}
	} else {
		while (y != to.Y) {
			y += sy;
			out.push_back(Place{x, y});
		}
		while (x != to.X) {
			x += sx;
			out.push_back(Place{x, y});
		}
	}
	return out;
}


LandPlan::Plan Paint_Tiberium(MapLand::Land const & land, std::vector<Place> const & cells,
	TiberiumBrush const & tib, TiberiumDensity density, std::uint32_t seed,
	std::vector<LandPlan::Standing> const & standing)
{
	LandPlan::Plan plan;
	if (tib.FirstOverlay < 0 || tib.Variety <= 0 || tib.FrameCount <= 0) {
		plan.Why = "Invalid Tiberium brush.";
		return plan;
	}
	std::vector<Place> const unique = Dedupe_Places(cells);
	if (unique.empty()) {
		plan.Why = "No cells to paint.";
		return plan;
	}

	auto const stand = Build_Standing_Map(standing);
	std::vector<Place> valid;
	std::vector<Place> blocked;
	std::string first_reason;
	valid.reserve(unique.size());

	for (Place const & p : unique) {
		auto reject = [&](char const * why) {
			if (first_reason.empty()) first_reason = why;
			blocked.push_back(p);
		};
		MapLand::Cell const * c = land.Get(p.X, p.Y);
		if (c == nullptr) {
			reject("Outside the map.");
			continue;
		}
		if (Is_Bridge_Overlay(c->Overlay) || Is_Under_High_Bridge_Deck(land, p.X, p.Y)) {
			reject("A bridge is in the way.");
			continue;
		}
		if (Has_Tube_At(land, p.X, p.Y)) {
			reject("A tunnel is in the way.");
			continue;
		}
		if (Is_Wall_Overlay(c->Overlay)) {
			reject("A wall is in the way.");
			continue;
		}
		if (Is_Rail_Overlay(c->Overlay)) {
			reject("A railway is in the way.");
			continue;
		}
		if (c->Overlay != MapLand::OVERLAY_NONE && !In_Tiberium_Brush(c->Overlay, tib) && !Is_Any_Tiberium_Overlay(c->Overlay)) {
			reject("An overlay is in the way.");
			continue;
		}
		if (c->Ice != 0) {
			reject("Cannot place Tiberium on ice.");
			continue;
		}
		std::uint8_t const sf = Standing_At(stand, p);
		if ((sf & SF_BUILDING) != 0) {
			reject("A building is in the way.");
			continue;
		}
		if ((sf & SF_TERRAIN) != 0) {
			reject("A tree or rock is in the way.");
			continue;
		}
		if ((sf & SF_WATER) != 0) {
			reject("Cannot place Tiberium on water.");
			continue;
		}
		if ((sf & SF_ROCK) != 0) {
			reject("Cannot place Tiberium on rock.");
			continue;
		}
		valid.push_back(p);
	}

	if (valid.empty()) {
		plan.Why = first_reason.empty() ? "Cannot place Tiberium here." : first_reason;
		plan.Shown = std::move(blocked);
		return plan;
	}

	int const threshold = (density == TiberiumDensity::FULL) ? 100
		: (density == TiberiumDensity::MEDIUM ? 65 : 35);

	std::vector<Place> picked;
	picked.reserve(valid.size());
	if (valid.size() == 1 || threshold >= 100) {
		picked = valid;
	} else {
		Place best_fallback = valid.front();
		std::uint32_t best_roll = 100u;
		for (Place const & p : valid) {
			std::uint32_t const roll = Cell_Hash(p.X, p.Y, seed) % 100u;
			if (roll < best_roll) {
				best_roll = roll;
				best_fallback = p;
			}
			if (static_cast<int>(roll) < threshold) picked.push_back(p);
		}
		if (picked.empty()) picked.push_back(best_fallback);
	}

	// Build updated overlay map for painted cells.
	std::unordered_map<std::uint64_t, std::int32_t> new_ov;
	new_ov.reserve(picked.size() * 2 + 8);
	std::vector<std::pair<Place, TiberiumRange>> displaced_old;

	for (Place const & p : picked) {
		MapLand::Cell const * c = land.Get(p.X, p.Y);
		std::int32_t ov = c->Overlay;
		if (!In_Tiberium_Brush(ov, tib)) {
			if (TiberiumRange const * old_r = Stock_Tiberium_Of(ov)) {
				displaced_old.emplace_back(p, *old_r);
			}
			std::uint32_t const vh = Cell_Hash(p.X, p.Y, seed ^ 0x9E3779B9u);
			ov = tib.FirstOverlay + static_cast<int>((vh >> 8) % static_cast<std::uint32_t>(tib.Variety));
		}
		new_ov[Pack_Place(p)] = ov;
	}

	auto overlay_at = [&](int x, int y) noexcept -> std::int32_t {
		if (!land.In_Bounds(x, y)) return MapLand::OVERLAY_NONE;
		auto const it = new_ov.find(Pack_Place(x, y));
		if (it != new_ov.end()) return it->second;
		MapLand::Cell const * c = land.Get(x, y);
		return c ? c->Overlay : MapLand::OVERLAY_NONE;
	};

	// Collect painted cells and their 8-neighbours for exact CellClass::Tiberium_Adjust(false) stage calculation.
	std::vector<Place> adjust;
	std::unordered_set<std::uint64_t> adjust_seen;
	adjust.reserve(picked.size() * 4);
	adjust_seen.reserve(picked.size() * 8 + 8);
	auto enqueue_adjust = [&](Place p) {
		if (land.In_Bounds(p.X, p.Y) && adjust_seen.insert(Pack_Place(p)).second) {
			adjust.push_back(p);
		}
	};
	for (Place const & p : picked) {
		enqueue_adjust(p);
		for (int d = 0; d < 8; ++d) {
			enqueue_adjust(Place{p.X + NB8_DX[d], p.Y + NB8_DY[d]});
		}
	}

	for (Place const & p : adjust) {
		MapLand::Cell const * orig = land.Get(p.X, p.Y);
		std::int32_t const ov = overlay_at(p.X, p.Y);
		MapLand::Cell after = *orig;
		after.Overlay = ov;

		if (In_Tiberium_Brush(ov, tib)) {
			int nb_count = 0;
			for (int d = 0; d < 8; ++d) {
				if (In_Tiberium_Brush(overlay_at(p.X + NB8_DX[d], p.Y + NB8_DY[d]), tib)) {
					++nb_count;
				}
			}
			after.OverlayData = Tiberium_Stage_For_Neighbours(nb_count, tib.FrameCount);
		} else if (!displaced_old.empty()) {
			if (TiberiumRange const * r = Stock_Tiberium_Of(ov)) {
				int nb_count = 0;
				for (int d = 0; d < 8; ++d) {
					std::int32_t const nov = overlay_at(p.X + NB8_DX[d], p.Y + NB8_DY[d]);
					if (nov >= r->First && nov < r->First + r->Variety) ++nb_count;
				}
				after.OverlayData = Tiberium_Stage_For_Neighbours(nb_count, r->FrameCount);
			}
		}

		if (after != *orig) {
			plan.Cells.Edits.push_back(MapLand::CellEdit{p.X, p.Y, *orig, after});
		}
	}

	plan.Shown = std::move(picked);
	return plan;
}


LandPlan::Plan Clear_Tiberium(MapLand::Land const & land, std::vector<Place> const & cells,
	TiberiumBrush const & tib)
{
	LandPlan::Plan plan;
	std::vector<Place> const unique = Dedupe_Places(cells);
	bool const use_brush = (tib.FirstOverlay >= 0 && tib.Variety > 0);

	std::unordered_set<std::uint64_t> cleared;
	std::vector<Place> cleared_list;
	cleared.reserve(unique.size() * 2 + 8);
	plan.Shown.reserve(unique.size());

	for (Place const & p : unique) {
		MapLand::Cell const * c = land.Get(p.X, p.Y);
		if (c == nullptr) continue;
		plan.Shown.push_back(p);
		bool const match = use_brush ? In_Tiberium_Brush(c->Overlay, tib) : Is_Any_Tiberium_Overlay(c->Overlay);
		if (match) {
			cleared.insert(Pack_Place(p));
			cleared_list.push_back(p);
		}
	}

	if (cleared_list.empty()) return plan;

	auto overlay_at = [&](int x, int y) noexcept -> std::int32_t {
		if (!land.In_Bounds(x, y)) return MapLand::OVERLAY_NONE;
		if (cleared.find(Pack_Place(x, y)) != cleared.end()) return MapLand::OVERLAY_NONE;
		MapLand::Cell const * c = land.Get(x, y);
		return c ? c->Overlay : MapLand::OVERLAY_NONE;
	};

	std::vector<Place> touched;
	std::unordered_set<std::uint64_t> touched_seen;
	touched_seen.reserve(cleared_list.size() * 8 + 8);
	auto enqueue = [&](Place p) {
		if (land.In_Bounds(p.X, p.Y) && touched_seen.insert(Pack_Place(p)).second) touched.push_back(p);
	};
	for (Place const & p : cleared_list) {
		enqueue(p);
		for (int d = 0; d < 8; ++d) enqueue(Place{p.X + NB8_DX[d], p.Y + NB8_DY[d]});
	}

	for (Place const & p : touched) {
		MapLand::Cell const * orig = land.Get(p.X, p.Y);
		MapLand::Cell after = *orig;
		if (cleared.find(Pack_Place(p)) != cleared.end()) {
			after.Overlay = MapLand::OVERLAY_NONE;
			after.OverlayData = 0;
		} else if (use_brush && In_Tiberium_Brush(orig->Overlay, tib)) {
			int nb_count = 0;
			for (int d = 0; d < 8; ++d) {
				if (In_Tiberium_Brush(overlay_at(p.X + NB8_DX[d], p.Y + NB8_DY[d]), tib)) ++nb_count;
			}
			after.OverlayData = Tiberium_Stage_For_Neighbours(nb_count, tib.FrameCount);
		} else if (!use_brush) {
			if (TiberiumRange const * r = Stock_Tiberium_Of(orig->Overlay)) {
				int nb_count = 0;
				for (int d = 0; d < 8; ++d) {
					std::int32_t const nov = overlay_at(p.X + NB8_DX[d], p.Y + NB8_DY[d]);
					if (nov >= r->First && nov < r->First + r->Variety) ++nb_count;
				}
				after.OverlayData = Tiberium_Stage_For_Neighbours(nb_count, r->FrameCount);
			}
		}
		if (after != *orig) {
			plan.Cells.Edits.push_back(MapLand::CellEdit{p.X, p.Y, *orig, after});
		}
	}
	return plan;
}


LandPlan::Plan Paint_Veins(MapLand::Land const & land, std::vector<Place> const & cells,
	int vein_overlay, std::vector<LandPlan::Standing> const & standing)
{
	LandPlan::Plan plan;
	if (vein_overlay < 0 || vein_overlay > MapLand::OVERLAY_MAX_EXTENDED || Is_Bridge_Overlay(vein_overlay)) {
		plan.Why = "Invalid vein overlay.";
		return plan;
	}
	std::vector<Place> const unique = Dedupe_Places(cells);
	if (unique.empty()) {
		plan.Why = "No cells to paint.";
		return plan;
	}

	auto const stand = Build_Standing_Map(standing);
	std::vector<Place> valid;
	std::vector<Place> blocked;
	std::string first_reason;

	for (Place const & p : unique) {
		auto reject = [&](char const * why) {
			if (first_reason.empty()) first_reason = why;
			blocked.push_back(p);
		};
		MapLand::Cell const * c = land.Get(p.X, p.Y);
		if (c == nullptr) {
			reject("Outside the map.");
			continue;
		}
		if (Is_Bridge_Overlay(c->Overlay) || Is_Under_High_Bridge_Deck(land, p.X, p.Y)) {
			reject("A bridge is in the way.");
			continue;
		}
		if (Has_Tube_At(land, p.X, p.Y)) {
			reject("A tunnel is in the way.");
			continue;
		}
		if (Is_Wall_Overlay(c->Overlay)) {
			reject("A wall is in the way.");
			continue;
		}
		if (Is_Rail_Overlay(c->Overlay)) {
			reject("A railway is in the way.");
			continue;
		}
		if (c->Overlay != MapLand::OVERLAY_NONE && c->Overlay != vein_overlay) {
			reject("An overlay is in the way.");
			continue;
		}
		if (c->Ice != 0) {
			reject("Cannot place veins on ice.");
			continue;
		}
		std::uint8_t const sf = Standing_At(stand, p);
		if ((sf & SF_BUILDING) != 0) {
			reject("A building is in the way.");
			continue;
		}
		if ((sf & SF_TERRAIN) != 0) {
			reject("A tree or rock is in the way.");
			continue;
		}
		if ((sf & SF_WATER) != 0) {
			reject("Cannot place veins on water.");
			continue;
		}
		if ((sf & SF_ROCK) != 0) {
			reject("Cannot place veins on rock.");
			continue;
		}
		if ((sf & SF_SLOPE) != 0) {
			reject("Veins need flat ground.");
			continue;
		}
		valid.push_back(p);
	}

	if (valid.empty()) {
		plan.Why = first_reason.empty() ? "Cannot place veins here." : first_reason;
		plan.Shown = std::move(blocked);
		return plan;
	}

	for (Place const & p : valid) {
		MapLand::Cell const * orig = land.Get(p.X, p.Y);
		MapLand::Cell after = *orig;
		after.Overlay = vein_overlay;
		after.OverlayData = static_cast<std::uint8_t>(VEIN_SOLID_DATA);
		if (after != *orig) {
			plan.Cells.Edits.push_back(MapLand::CellEdit{p.X, p.Y, *orig, after});
		}
	}
	plan.Shown = std::move(valid);
	return plan;
}


LandPlan::Plan Plan_Wall_Line(MapLand::Land const & land, WallSpec const & wall,
	Place from, Place to, std::vector<LandPlan::Standing> const & standing)
{
	LandPlan::Plan plan;
	if (wall.OverlayId < 0 || wall.OverlayId > MapLand::OVERLAY_MAX_EXTENDED || Is_Bridge_Overlay(wall.OverlayId)) {
		plan.Why = "Invalid wall type.";
		return plan;
	}

	std::vector<Place> const line = Wall_Line_Cells(from, to);
	auto const stand = Build_Standing_Map(standing);

	std::vector<Place> blocked;
	std::string first_reason;
	for (Place const & p : line) {
		auto reject = [&](char const * why) {
			if (first_reason.empty()) first_reason = why;
			blocked.push_back(p);
		};
		MapLand::Cell const * c = land.Get(p.X, p.Y);
		if (c == nullptr) {
			reject("Outside the map.");
			continue;
		}
		if (Is_Bridge_Overlay(c->Overlay) || Is_Under_High_Bridge_Deck(land, p.X, p.Y)) {
			reject("A bridge is in the way.");
			continue;
		}
		if (Has_Tube_At(land, p.X, p.Y)) {
			reject("A tunnel is in the way.");
			continue;
		}
		if (Is_Rail_Overlay(c->Overlay)) {
			reject("A railway is in the way.");
			continue;
		}
		if (c->Overlay != MapLand::OVERLAY_NONE && c->Overlay != wall.OverlayId && !Is_Any_Tiberium_Overlay(c->Overlay)) {
			reject(Is_Wall_Overlay(c->Overlay) ? "Another wall is in the way." : "An overlay is in the way.");
			continue;
		}
		if (c->Ice != 0) {
			reject("Cannot build walls on ice.");
			continue;
		}
		std::uint8_t const sf = Standing_At(stand, p);
		if ((sf & SF_BUILDING) != 0) {
			reject("A building is in the way.");
			continue;
		}
		if ((sf & SF_TERRAIN) != 0) {
			reject("A tree or rock is in the way.");
			continue;
		}
		if ((sf & SF_UNIT) != 0) {
			reject("A unit is in the way.");
			continue;
		}
		if ((sf & SF_WATER) != 0) {
			reject("Cannot build walls on water.");
			continue;
		}
		if ((sf & SF_ROCK) != 0) {
			reject("Cannot build walls on rock.");
			continue;
		}
		if ((sf & SF_SLOPE) != 0) {
			reject("Walls need flat ground.");
			continue;
		}
	}

	if (!blocked.empty()) {
		plan.Why = first_reason;
		plan.Shown = std::move(blocked);
		return plan;
	}

	std::unordered_set<std::uint64_t> placed;
	placed.reserve(line.size() * 2 + 8);
	for (Place const & p : line) placed.insert(Pack_Place(p));

	auto overlay_at = [&](int x, int y) noexcept -> std::int32_t {
		if (!land.In_Bounds(x, y)) return MapLand::OVERLAY_NONE;
		if (placed.find(Pack_Place(x, y)) != placed.end()) return wall.OverlayId;
		MapLand::Cell const * c = land.Get(x, y);
		return c ? c->Overlay : MapLand::OVERLAY_NONE;
	};

	// Update 4-bit N=1, E=2, S=4, W=8 frames on placed cells and adjacent connecting walls (cell.cpp:3884-3910).
	std::vector<Place> update_cells;
	std::unordered_set<std::uint64_t> seen;
	seen.reserve(line.size() * 6 + 8);
	auto enqueue = [&](Place p) {
		if (land.In_Bounds(p.X, p.Y) && seen.insert(Pack_Place(p)).second) update_cells.push_back(p);
	};
	for (Place const & p : line) {
		enqueue(p);
		for (int d = 0; d < 4; ++d) {
			Place const nb{p.X + WALL_DX[d], p.Y + WALL_DY[d]};
			if (land.In_Bounds(nb.X, nb.Y) && Wall_Connects(wall, overlay_at(nb.X, nb.Y))) {
				enqueue(nb);
			}
		}
	}

	for (Place const & p : update_cells) {
		MapLand::Cell const * orig = land.Get(p.X, p.Y);
		bool const is_new = placed.find(Pack_Place(p)) != placed.end();
		std::int32_t const ov = is_new ? wall.OverlayId : orig->Overlay;

		std::uint8_t mask = 0;
		for (int d = 0; d < 4; ++d) {
			std::int32_t const nov = overlay_at(p.X + WALL_DX[d], p.Y + WALL_DY[d]);
			if (nov == ov || (Wall_Connects(wall, ov) && Wall_Connects(wall, nov))) {
				mask |= static_cast<std::uint8_t>(1u << d);
			}
		}

		MapLand::Cell after = *orig;
		after.Overlay = ov;
		std::uint8_t const high = (orig->Overlay == ov) ? static_cast<std::uint8_t>(orig->OverlayData & ~WALL_FRAME_MASK) : 0u;
		after.OverlayData = static_cast<std::uint8_t>(high | mask);
		if (after != *orig) {
			plan.Cells.Edits.push_back(MapLand::CellEdit{p.X, p.Y, *orig, after});
		}
	}

	// If any wall cell overwrote Tiberium, re-adjust remaining 8-neighbour Tiberium stages.
	std::unordered_set<std::uint64_t> tib_seen;
	for (Place const & p : line) {
		MapLand::Cell const * orig = land.Get(p.X, p.Y);
		if (orig == nullptr) continue;
		TiberiumRange const * r = Stock_Tiberium_Of(orig->Overlay);
		if (r == nullptr) continue;
		for (int d = 0; d < 8; ++d) {
			Place const nb{p.X + NB8_DX[d], p.Y + NB8_DY[d]};
			if (placed.find(Pack_Place(nb)) != placed.end() || !tib_seen.insert(Pack_Place(nb)).second) continue;
			MapLand::Cell const * nbc = land.Get(nb.X, nb.Y);
			if (nbc == nullptr || nbc->Overlay < r->First || nbc->Overlay >= r->First + r->Variety) continue;
			int nb_count = 0;
			for (int k = 0; k < 8; ++k) {
				std::int32_t const nov = overlay_at(nb.X + NB8_DX[k], nb.Y + NB8_DY[k]);
				if (nov >= r->First && nov < r->First + r->Variety) ++nb_count;
			}
			MapLand::Cell nba = *nbc;
			nba.OverlayData = Tiberium_Stage_For_Neighbours(nb_count, r->FrameCount);
			if (nba != *nbc) {
				plan.Cells.Edits.push_back(MapLand::CellEdit{nb.X, nb.Y, *nbc, nba});
			}
		}
	}

	plan.Shown = line;
	return plan;
}


LandPlan::Plan Place_Overlay(MapLand::Land const & land, int overlay_id, std::uint8_t overlay_data,
	Place at, bool allow_on_slope, std::vector<LandPlan::Standing> const & standing)
{
	LandPlan::Plan plan;
	if (overlay_id < 0 || overlay_id > MapLand::OVERLAY_MAX_EXTENDED) {
		plan.Why = "Invalid overlay.";
		plan.Shown.push_back(at);
		return plan;
	}
	if (Is_Bridge_Overlay(overlay_id)) {
		plan.Why = "Use the bridge tool for bridges.";
		plan.Shown.push_back(at);
		return plan;
	}
	MapLand::Cell const * orig = land.Get(at.X, at.Y);
	if (orig == nullptr) {
		plan.Why = "Outside the map.";
		plan.Shown.push_back(at);
		return plan;
	}
	if (Is_Bridge_Overlay(orig->Overlay) || Is_Under_High_Bridge_Deck(land, at.X, at.Y)) {
		plan.Why = "A bridge is in the way.";
		plan.Shown.push_back(at);
		return plan;
	}
	if (Has_Tube_At(land, at.X, at.Y)) {
		plan.Why = "A tunnel is in the way.";
		plan.Shown.push_back(at);
		return plan;
	}

	auto const stand = Build_Standing_Map(standing);
	std::uint8_t const sf = Standing_At(stand, at);
	if ((sf & SF_BUILDING) != 0) {
		plan.Why = "A building is in the way.";
		plan.Shown.push_back(at);
		return plan;
	}
	if ((sf & SF_TERRAIN) != 0) {
		plan.Why = "A tree or rock is in the way.";
		plan.Shown.push_back(at);
		return plan;
	}
	if ((sf & SF_WATER) != 0 && overlay_id != OVERLAY_WATER_CRATE) {
		plan.Why = "Cannot place this on water.";
		plan.Shown.push_back(at);
		return plan;
	}
	if ((sf & SF_ROCK) != 0) {
		plan.Why = "Cannot place this on rock.";
		plan.Shown.push_back(at);
		return plan;
	}
	if (!allow_on_slope && (sf & SF_SLOPE) != 0) {
		plan.Why = "Needs flat ground.";
		plan.Shown.push_back(at);
		return plan;
	}

	if (Is_Wall_Overlay(overlay_id)) {
		return Plan_Wall_Line(land, WallSpec{overlay_id, {}}, at, at, standing);
	}

	MapLand::Cell after = *orig;
	after.Overlay = overlay_id;
	after.OverlayData = overlay_data;
	if (after != *orig) {
		plan.Cells.Edits.push_back(MapLand::CellEdit{at.X, at.Y, *orig, after});
		if (TiberiumRange const * r = Stock_Tiberium_Of(orig->Overlay)) {
			if (overlay_id < r->First || overlay_id >= r->First + r->Variety) {
				auto overlay_at = [&](int x, int y) noexcept -> std::int32_t {
					if (x == at.X && y == at.Y) return overlay_id;
					MapLand::Cell const * c = land.Get(x, y);
					return c ? c->Overlay : MapLand::OVERLAY_NONE;
				};
				for (int d = 0; d < 8; ++d) {
					Place const nb{at.X + NB8_DX[d], at.Y + NB8_DY[d]};
					MapLand::Cell const * nbc = land.Get(nb.X, nb.Y);
					if (nbc == nullptr || nbc->Overlay < r->First || nbc->Overlay >= r->First + r->Variety) continue;
					int nb_count = 0;
					for (int k = 0; k < 8; ++k) {
						std::int32_t const nov = overlay_at(nb.X + NB8_DX[k], nb.Y + NB8_DY[k]);
						if (nov >= r->First && nov < r->First + r->Variety) ++nb_count;
					}
					MapLand::Cell nba = *nbc;
					nba.OverlayData = Tiberium_Stage_For_Neighbours(nb_count, r->FrameCount);
					if (nba != *nbc) {
						plan.Cells.Edits.push_back(MapLand::CellEdit{nb.X, nb.Y, *nbc, nba});
					}
				}
			}
		}
	}
	plan.Shown.push_back(at);
	return plan;
}


LandPlan::Plan Clear_Overlay_At(MapLand::Land const & land, Place at, std::vector<int> const & wall_overlays)
{
	LandPlan::Plan plan;
	plan.Shown.push_back(at);

	MapLand::Cell const * orig = land.Get(at.X, at.Y);
	if (orig == nullptr) {
		plan.Why = "Outside the map.";
		return plan;
	}
	if (orig->Overlay == MapLand::OVERLAY_NONE) {
		plan.Why = "No overlay here.";
		return plan;
	}
	if (Is_Bridge_Overlay(orig->Overlay)) {
		plan.Why = "Remove bridges with the Ground tool.";
		return plan;
	}

	std::int32_t const old_ov = orig->Overlay;
	MapLand::Cell cleared = *orig;
	cleared.Overlay = MapLand::OVERLAY_NONE;
	cleared.OverlayData = 0;
	plan.Cells.Edits.push_back(MapLand::CellEdit{at.X, at.Y, *orig, cleared});

	auto overlay_at = [&](int x, int y) noexcept -> std::int32_t {
		if (x == at.X && y == at.Y) return MapLand::OVERLAY_NONE;
		MapLand::Cell const * c = land.Get(x, y);
		return c ? c->Overlay : MapLand::OVERLAY_NONE;
	};

	if (Is_Known_Wall(old_ov, wall_overlays)) {
		for (int d = 0; d < 4; ++d) {
			Place const nb{at.X + WALL_DX[d], at.Y + WALL_DY[d]};
			MapLand::Cell const * nbc = land.Get(nb.X, nb.Y);
			if (nbc == nullptr || !Is_Known_Wall(nbc->Overlay, wall_overlays)) continue;

			std::uint8_t mask = 0;
			for (int k = 0; k < 4; ++k) {
				std::int32_t const nov = overlay_at(nb.X + WALL_DX[k], nb.Y + WALL_DY[k]);
				if (nov == nbc->Overlay) mask |= static_cast<std::uint8_t>(1u << k);
			}
			MapLand::Cell nba = *nbc;
			nba.OverlayData = static_cast<std::uint8_t>((nbc->OverlayData & ~WALL_FRAME_MASK) | mask);
			if (nba != *nbc) {
				plan.Cells.Edits.push_back(MapLand::CellEdit{nb.X, nb.Y, *nbc, nba});
			}
		}
	} else if (TiberiumRange const * r = Stock_Tiberium_Of(old_ov)) {
		for (int d = 0; d < 8; ++d) {
			Place const nb{at.X + NB8_DX[d], at.Y + NB8_DY[d]};
			MapLand::Cell const * nbc = land.Get(nb.X, nb.Y);
			if (nbc == nullptr || nbc->Overlay < r->First || nbc->Overlay >= r->First + r->Variety) continue;

			int nb_count = 0;
			for (int k = 0; k < 8; ++k) {
				std::int32_t const nov = overlay_at(nb.X + NB8_DX[k], nb.Y + NB8_DY[k]);
				if (nov >= r->First && nov < r->First + r->Variety) ++nb_count;
			}
			MapLand::Cell nba = *nbc;
			nba.OverlayData = Tiberium_Stage_For_Neighbours(nb_count, r->FrameCount);
			if (nba != *nbc) {
				plan.Cells.Edits.push_back(MapLand::CellEdit{nb.X, nb.Y, *nbc, nba});
			}
		}
	}

	return plan;
}

}
