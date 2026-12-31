// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include "mapland.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

// Opens the map size page over the held battle and returns when it is closed.
void Shell_Map_Size_Page();

// Pure C++20 rules, preview counts, plan geometry and document resize for the Map Size page.
namespace MapSize {

inline constexpr int MAX_SIZE_SUM = MapLand::MAX_SIZE_SUM;			// MAP_SIZE_SUM_MAX (sun.h:85).
inline constexpr int MARGIN_LEFT = 2;								// MapClass::Clip_Local_Rect (map.cpp:1075).
inline constexpr int MARGIN_RIGHT = 2;								// map.cpp:1077.
inline constexpr int MARGIN_TOP = 2;								// map.cpp:1076.
inline constexpr int MARGIN_BOTTOM = 6;								// map.cpp:1078 (2 * 3).
inline constexpr int MIN_LOCAL_WIDTH = 10;							// Keeps radar >= 1 px at max aspect ratio (radar.cpp:271,1159) and start area playable (scenario.cpp:3952,4665).
inline constexpr int MIN_LOCAL_HEIGHT = 10;							// Keeps radar >= 1 px at max aspect ratio (radar.cpp:272,1145) and start area playable.
inline constexpr int MIN_WIDTH = MARGIN_LEFT + MARGIN_RIGHT + MIN_LOCAL_WIDTH;		// 14.
inline constexpr int MIN_HEIGHT = MARGIN_TOP + MARGIN_BOTTOM + MIN_LOCAL_HEIGHT;	// 18.
inline constexpr int CELL_LEPTONS = 256;							// CELL_LEPTON_W/H (sun.h:91-92).

struct Draft {
	int OldWidth = 0;
	int OldHeight = 0;
	MapLand::Rect OldLocal;

	int Left = 0;
	int Right = 0;
	int Top = 0;
	int Bottom = 0;

	MapLand::Rect Local;
	bool LocalEdited = false;

	int New_Width() const noexcept { return OldWidth + Left + Right; }
	int New_Height() const noexcept { return OldHeight + Top + Bottom; }
	int Shift_X() const noexcept { return Left + Top; }
	int Shift_Y() const noexcept { return Right + Top; }
	bool Sides_Changed() const noexcept { return Left != 0 || Right != 0 || Top != 0 || Bottom != 0; }
	bool Has_Changes() const noexcept { return Sides_Changed() || Local != OldLocal; }

	static Draft From_Land(MapLand::Land const & land) noexcept
	{
		Draft d;
		d.OldWidth = land.Width();
		d.OldHeight = land.Height();
		d.OldLocal = land.Local_Size();
		d.Local = d.OldLocal;
		return d;
	}
};

struct Validation {
	bool Ok = true;
	std::string WidthError;
	std::string HeightError;
	std::string SumError;
	std::string LocalXError;
	std::string LocalYError;
	std::string LocalWError;
	std::string LocalHError;
	MapLand::Rect EffectiveLocal;
};

struct OutsideCounts {
	int MapUnits = 0;			// [Units], [Infantry], [Aircraft]
	int PlacedUnits = 0;		// Units placed by hand in the editor
	int Buildings = 0;			// [Structures]
	int Waypoints = 0;			// [Waypoints]
	int Tunnels = 0;			// [Tubes]
	int Terrain = 0;			// [Terrain] (trees and rocks)
	int Overlays = 0;			// [OverlayPack] (bridges, walls, Tiberium)
	int CellTags = 0;			// [CellTags]
	int Smudges = 0;			// [Smudge]
	int BaseNodes = 0;			// House / Spawn base nodes
	int Triggers = 0;			// Action 40 emptied + script Move-to-cell cleared

	int Units() const noexcept { return MapUnits + PlacedUnits; }
	int Total() const noexcept
	{
		return MapUnits + PlacedUnits + Buildings + Waypoints + Tunnels + Terrain
			+ Overlays + CellTags + Smudges + BaseNodes + Triggers;
	}
	bool Any() const noexcept { return Total() > 0; }
	bool operator==(OutsideCounts const &) const = default;
};

struct PlanRect {
	float X = 0.0f;
	float Y = 0.0f;
	float W = 0.0f;
	float H = 0.0f;

	bool Valid() const noexcept { return W > 0.0f && H > 0.0f; }
};

struct PlanLayout {
	bool Valid = false;
	bool HasCut = false;
	bool HasAdded = false;
	PlanRect Old;
	PlanRect New;
	PlanRect Overlap;
	PlanRect Visible;
};

// Mirrors MapClass::Clip_Local_Rect (map.cpp:1072-1080) with PlayRect(0, 0, map_w, map_h).
inline MapLand::Rect Clip_Local_Size(MapLand::Rect const & local, int map_w, int map_h) noexcept
{
	if (map_w <= 0 || map_h <= 0 || local.Width <= 0 || local.Height <= 0) return {};
	int x = local.X;
	int y = local.Y;
	int w = local.Width;
	int h = local.Height;
	if (x < 0) { w += x; x = 0; }
	if (w < 1) return {};
	if (y < 0) { h += y; y = 0; }
	if (h < 1) return {};
	if (x + w > map_w) w = map_w - x;
	if (w < 1) return {};
	if (y + h > map_h) h = map_h - y;
	if (h < 1) return {};

	x = std::max(x, MARGIN_LEFT);
	y = std::max(y, MARGIN_TOP);
	w = std::min(w, map_w - x - MARGIN_RIGHT);
	h = std::min(h, map_h - y - MARGIN_BOTTOM);
	if (w <= 0 || h <= 0) return {};
	return MapLand::Rect{x, y, w, h};
}

inline MapLand::Rect Full_Local_Size(int map_w, int map_h) noexcept
{
	int const w = map_w - MARGIN_LEFT - MARGIN_RIGHT;
	int const h = map_h - MARGIN_TOP - MARGIN_BOTTOM;
	if (w <= 0 || h <= 0) return {};
	return MapLand::Rect{MARGIN_LEFT, MARGIN_TOP, w, h};
}

// Shifts LocalSize with the old ground (matching MapLand::Resize, mapland.cpp:2627-2644) while the user has not overridden it.
inline void Sync_Default_Local(Draft & d) noexcept
{
	if (d.LocalEdited) return;
	if (!d.Sides_Changed()) {
		d.Local = d.OldLocal;
		return;
	}
	int const nw = d.New_Width();
	int const nh = d.New_Height();
	if (nw <= 0 || nh <= 0) return;

	int const x0 = d.OldLocal.X + d.Left;
	int const y0 = d.OldLocal.Y + d.Top;
	int const cx0 = std::clamp(x0, 0, nw);
	int const cy0 = std::clamp(y0, 0, nh);
	int const cx1 = std::clamp(x0 + d.OldLocal.Width, 0, nw);
	int const cy1 = std::clamp(y0 + d.OldLocal.Height, 0, nh);
	MapLand::Rect shifted{cx0, cy0, cx1 - cx0, cy1 - cy0};
	if (!shifted.Valid()) {
		shifted = Full_Local_Size(nw, nh);
		if (!shifted.Valid()) shifted = MapLand::Rect{0, 0, nw, nh};
	}
	d.Local = shifted;
}

inline void Fit_Local_To_Map(Draft & d) noexcept
{
	MapLand::Rect const full = Full_Local_Size(d.New_Width(), d.New_Height());
	if (!full.Valid()) return;
	d.Local = full;
	d.LocalEdited = true;
}

inline Validation Validate(Draft const & d)
{
	Validation v;
	int const nw = d.New_Width();
	int const nh = d.New_Height();

	if (nw < MIN_WIDTH) {
		v.WidthError = "Width must be at least " + std::to_string(MIN_WIDTH) + ".";
		v.Ok = false;
	} else if (nw > MAX_SIZE_SUM - MIN_HEIGHT) {
		v.WidthError = "Width can be at most " + std::to_string(MAX_SIZE_SUM - MIN_HEIGHT) + ".";
		v.Ok = false;
	}

	if (nh < MIN_HEIGHT) {
		v.HeightError = "Height must be at least " + std::to_string(MIN_HEIGHT) + ".";
		v.Ok = false;
	} else if (nh > MAX_SIZE_SUM - MIN_WIDTH) {
		v.HeightError = "Height can be at most " + std::to_string(MAX_SIZE_SUM - MIN_WIDTH) + ".";
		v.Ok = false;
	}

	if (nw >= MIN_WIDTH && nh >= MIN_HEIGHT && nw + nh > MAX_SIZE_SUM) {
		v.SumError = "Width and height together can be at most " + std::to_string(MAX_SIZE_SUM)
			+ " (now " + std::to_string(nw + nh) + ").";
		v.Ok = false;
	}

	if (nw >= MIN_WIDTH && nh >= MIN_HEIGHT) {
		v.EffectiveLocal = Clip_Local_Size(d.Local, nw, nh);
		int const max_x = nw - MARGIN_RIGHT - MIN_LOCAL_WIDTH;
		int const max_y = nh - MARGIN_BOTTOM - MIN_LOCAL_HEIGHT;

		if (d.Local.X < 0) {
			v.LocalXError = "Left edge must be 0 or more.";
		} else if (d.Local.X > max_x) {
			v.LocalXError = "Left edge can be at most " + std::to_string(max_x) + " for this width.";
		}

		if (d.Local.Y < 0) {
			v.LocalYError = "Top edge must be 0 or more.";
		} else if (d.Local.Y > max_y) {
			v.LocalYError = "Top edge can be at most " + std::to_string(max_y) + " for this height.";
		}

		if (d.Local.Width < MIN_LOCAL_WIDTH) {
			v.LocalWError = "Visible width must be at least " + std::to_string(MIN_LOCAL_WIDTH) + ".";
		} else if (d.Local.X >= 0 && d.Local.X + d.Local.Width > nw) {
			v.LocalWError = "Visible area passes right edge (at most " + std::to_string(std::max(0, nw - d.Local.X)) + ").";
		} else if (v.LocalXError.empty() && v.EffectiveLocal.Width < MIN_LOCAL_WIDTH) {
			v.LocalWError = "Leaves " + std::to_string(v.EffectiveLocal.Width)
				+ " playable columns (need " + std::to_string(MIN_LOCAL_WIDTH) + ").";
		}

		if (d.Local.Height < MIN_LOCAL_HEIGHT) {
			v.LocalHError = "Visible height must be at least " + std::to_string(MIN_LOCAL_HEIGHT) + ".";
		} else if (d.Local.Y >= 0 && d.Local.Y + d.Local.Height > nh) {
			v.LocalHError = "Visible area passes bottom edge (at most " + std::to_string(std::max(0, nh - d.Local.Y)) + ").";
		} else if (v.LocalYError.empty() && v.EffectiveLocal.Height < MIN_LOCAL_HEIGHT) {
			v.LocalHError = "Leaves " + std::to_string(v.EffectiveLocal.Height)
				+ " playable rows (need " + std::to_string(MIN_LOCAL_HEIGHT) + ").";
		}

		if (!v.LocalXError.empty() || !v.LocalYError.empty() || !v.LocalWError.empty() || !v.LocalHError.empty()) {
			v.Ok = false;
		}
	}

	return v;
}

inline MapLand::Place Cell_Of_Leptons(int lx, int ly) noexcept
{
	auto div_floor = [](int v) noexcept {
		return v >= 0 ? (v / CELL_LEPTONS) : -((-v + CELL_LEPTONS - 1) / CELL_LEPTONS);
	};
	return MapLand::Place{div_floor(lx), div_floor(ly)};
}

// Shifts a unit's lepton position by (shift_x, shift_y) cells; returns false if its cell leaves the new map.
inline bool Shift_Lepton_Pos(int new_w, int new_h, int shift_x, int shift_y, int & lx, int & ly) noexcept
{
	MapLand::Place const c = Cell_Of_Leptons(lx, ly);
	if (!MapLand::In_Map(new_w, new_h, c.X + shift_x, c.Y + shift_y)) return false;
	lx += shift_x * CELL_LEPTONS;
	ly += shift_y * CELL_LEPTONS;
	return true;
}

namespace Detail {

inline bool Is_Trim_Byte(char ch) noexcept
{
	unsigned char const u = static_cast<unsigned char>(ch);
	return u != 0 && u <= 32;
}

inline std::string_view Trim(std::string_view s) noexcept
{
	while (!s.empty() && Is_Trim_Byte(s.front())) s.remove_prefix(1);
	while (!s.empty() && Is_Trim_Byte(s.back())) s.remove_suffix(1);
	return s;
}

inline int Parse_Atoi(std::string_view s) noexcept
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

inline std::vector<std::string_view> Split_Fields(std::string_view line)
{
	std::vector<std::string_view> fields;
	std::size_t pos = 0;
	while (pos < line.size()) {
		while (pos < line.size() && line[pos] == ',') ++pos;
		if (pos >= line.size()) break;
		std::size_t const start = pos;
		while (pos < line.size() && line[pos] != ',') ++pos;
		fields.push_back(line.substr(start, pos - start));
	}
	return fields;
}

inline bool Valid_Waypoint_Key(std::string_view key) noexcept
{
	if (key.empty() || (key.size() > 1 && key.front() == '0')) return false;
	for (char ch : key) {
		if (ch < '0' || ch > '9') return false;
	}
	int val = 0;
	auto const [ptr, ec] = std::from_chars(key.data(), key.data() + key.size(), val);
	return ec == std::errc{} && ptr == key.data() + key.size() && val >= 0;
}

inline bool Shift_Cell_Fits(int new_w, int new_h, int nx, int ny, int stride) noexcept
{
	if (!MapLand::In_Map(new_w, new_h, nx, ny)) return false;
	if (stride == 128 && (nx < 0 || ny < 0 || nx >= 128 || ny >= 128)) return false;
	return true;
}

inline bool Tube_Fits(MapLand::Tube const & tube, int width, int height, int dx, int dy) noexcept
{
	if (tube.Steps.size() > static_cast<std::size_t>(MapLand::MAX_TUBE_STEPS)) return false;
	MapLand::Place const enter{tube.Enter.X + dx, tube.Enter.Y + dy};
	MapLand::Place const exit{tube.Exit.X + dx, tube.Exit.Y + dy};
	if (tube.Steps.empty() && enter != exit) return false;
	if (!MapLand::In_Map(width, height, enter.X, enter.Y)) return false;
	if (!MapLand::In_Map(width, height, exit.X, exit.Y)) return false;
	MapLand::Place cur = enter;
	for (int d : tube.Steps) {
		if (d < 0 || d > 7) return false;
		cur = MapLand::Adjacent(cur, d);
		if (!MapLand::In_Map(width, height, cur.X, cur.Y)) return false;
	}
	return true;
}

inline int Count_Object_Section(MapText::Document const & doc, char const * section, int new_w, int new_h, int dx, int dy, bool two_field)
{
	if (!doc.Has(section)) return 0;
	int const stride = two_field ? 1000 : 128;
	std::size_t const min_slots = two_field ? 5u : 4u;
	int count = 0;
	for (MapText::Entry const & e : doc.Entries(section)) {
		std::vector<std::string_view> const fields = Split_Fields(e.Value);
		if (fields.size() < min_slots) continue;
		int x = 0, y = 0;
		if (two_field) {
			x = Parse_Atoi(fields[3]);
			y = Parse_Atoi(fields[4]);
		} else {
			int const c = Parse_Atoi(fields[3]);
			x = c % 128;
			y = c / 128;
		}
		if (!Shift_Cell_Fits(new_w, new_h, x + dx, y + dy, stride)) ++count;
	}
	return count;
}

inline int Count_Cell_Keyed(MapText::Document const & doc, char const * section, int new_w, int new_h, int dx, int dy, int stride)
{
	if (!doc.Has(section)) return 0;
	int count = 0;
	for (MapText::Entry const & e : doc.Entries(section)) {
		int const val = Parse_Atoi(e.Key);
		int const x = val % stride;
		int const y = val / stride;
		if (!Shift_Cell_Fits(new_w, new_h, x + dx, y + dy, stride)) ++count;
	}
	return count;
}

inline std::string Plural(int n, char const * singular, char const * plural)
{
	return std::to_string(n) + " " + (n == 1 ? singular : plural);
}

} // namespace Detail

// Fast read-only preview matching MapLand::Resize (mapland.cpp:2546-2706) plus hand-placed editor units.
inline OutsideCounts Count_Outside(
	MapLand::Land const & land,
	MapText::Document const & doc,
	Draft const & d,
	std::vector<MapLand::Place> const & placed_units = {})
{
	OutsideCounts out;
	if (!d.Sides_Changed()) return out;
	int const nw = d.New_Width();
	int const nh = d.New_Height();
	if (!MapLand::Size_Fits(nw, nh)) return out;

	int const dx = d.Shift_X();
	int const dy = d.Shift_Y();
	bool const two_field = (land.New_INI_Format() >= 4);
	int const stride = two_field ? 1000 : 128;

	// Overlays can only leave In_Map when at least one side is cut.
	if (d.Left < 0 || d.Right < 0 || d.Top < 0 || d.Bottom < 0) {
		int const ext = land.Extent();
		for (int y = 1; y < ext; ++y) {
			for (int x = 1; x < ext; ++x) {
				MapLand::Cell const * c = land.Get(x, y);
				if (!c || c->Overlay == MapLand::OVERLAY_NONE) continue;
				if (!MapLand::In_Map(nw, nh, x + dx, y + dy)) ++out.Overlays;
			}
		}
	}

	for (MapLand::Tube const & t : land.Tubes()) {
		if (!Detail::Tube_Fits(t, nw, nh, dx, dy)) ++out.Tunnels;
	}

	out.MapUnits += Detail::Count_Object_Section(doc, "Units", nw, nh, dx, dy, two_field);
	out.MapUnits += Detail::Count_Object_Section(doc, "Infantry", nw, nh, dx, dy, two_field);
	out.MapUnits += Detail::Count_Object_Section(doc, "Aircraft", nw, nh, dx, dy, two_field);
	out.Buildings += Detail::Count_Object_Section(doc, "Structures", nw, nh, dx, dy, two_field);
	out.CellTags += Detail::Count_Cell_Keyed(doc, "CellTags", nw, nh, dx, dy, stride);
	out.Terrain += Detail::Count_Cell_Keyed(doc, "Terrain", nw, nh, dx, dy, stride);

	if (doc.Has("Waypoints")) {
		for (MapText::Entry const & e : doc.Entries("Waypoints")) {
			if (!Detail::Valid_Waypoint_Key(e.Key)) continue;
			int const val = Detail::Parse_Atoi(e.Value);
			if (val == 0) continue;
			if (!MapLand::In_Map(nw, nh, (val % 1000) + dx, (val / 1000) + dy)) ++out.Waypoints;
		}
	}

	if (doc.Has("Smudge")) {
		for (MapText::Entry const & e : doc.Entries("Smudge")) {
			std::vector<std::string_view> const fields = Detail::Split_Fields(e.Value);
			if (fields.size() < 3u) continue;
			int const x = Detail::Parse_Atoi(fields[1]);
			int const y = Detail::Parse_Atoi(fields[2]);
			if (!MapLand::In_Map(nw, nh, x + dx, y + dy)) ++out.Smudges;
		}
	}

	// Base nodes (houses, Spawn1..8, and any section declaring NodeCount).
	{
		static constexpr char const * SPAWNS[8] = {"Spawn1", "Spawn2", "Spawn3", "Spawn4", "Spawn5", "Spawn6", "Spawn7", "Spawn8"};
		std::unordered_set<std::string> seen;
		std::vector<std::string> houses;
		auto add_house = [&](std::string const & name) {
			if (!name.empty() && doc.Has(name) && seen.insert(name).second) houses.push_back(name);
		};
		for (MapText::Entry const & e : doc.Entries("Houses")) add_house(e.Value);
		for (char const * sp : SPAWNS) add_house(sp);
		for (std::string const & sec : doc.Sections()) {
			if (doc.Get(sec, "NodeCount").has_value()) add_house(sec);
		}
		for (std::string const & house : houses) {
			auto const nc_raw = doc.Get(house, "NodeCount");
			if (!nc_raw) continue;
			int const count = Detail::Parse_Atoi(*nc_raw);
			for (int i = 0; i < count; ++i) {
				char key[16];
				std::snprintf(key, sizeof(key), "%03d", i);
				auto const nv = doc.Get(house, key);
				if (!nv) break;
				std::vector<std::string_view> const fields = Detail::Split_Fields(*nv);
				if (fields.size() < 3u) continue;
				int const x = Detail::Parse_Atoi(fields[1]);
				int const y = Detail::Parse_Atoi(fields[2]);
				if (!MapLand::In_Map(nw, nh, x + dx, y + dy)) ++out.BaseNodes;
			}
		}
	}

	// Trigger action 40 (Resize Player View) emptied by clipping.
	if (doc.Has("Actions")) {
		for (MapText::Entry const & e : doc.Entries("Actions")) {
			std::vector<std::string_view> const fields = Detail::Split_Fields(e.Value);
			if (fields.size() < 8u) continue;
			int const wanted = Detail::Parse_Atoi(fields[0]);
			int const avail = static_cast<int>((fields.size() - 1u + 7u) / 8u);
			int const count = std::clamp(wanted, 0, avail);
			for (int i = 0; i < count; ++i) {
				std::size_t const b = 1u + static_cast<std::size_t>(i) * 8u;
				if (b + 6u >= fields.size()) break;
				if (Detail::Parse_Atoi(fields[b]) != 40) continue;
				int const rx = Detail::Parse_Atoi(fields[b + 3]);
				int const ry = Detail::Parse_Atoi(fields[b + 4]);
				int const rw = Detail::Parse_Atoi(fields[b + 5]);
				int const rh = Detail::Parse_Atoi(fields[b + 6]);
				int const nx0 = rx + d.Left;
				int const ny0 = ry + d.Top;
				int const cx0 = std::clamp(nx0, 0, nw);
				int const cy0 = std::clamp(ny0, 0, nh);
				int const cx1 = std::clamp(nx0 + rw, 0, nw);
				int const cy1 = std::clamp(ny0 + rh, 0, nh);
				if (cx1 - cx0 <= 0 || cy1 - cy0 <= 0) ++out.Triggers;
			}
		}
	}

	// Script step 4 (Move to cell) shifted outside the map.
	{
		std::unordered_set<std::string> seen;
		std::vector<std::string> scripts;
		auto add_script = [&](std::string const & id) {
			if (!id.empty() && doc.Has(id) && seen.insert(id).second) scripts.push_back(id);
		};
		for (MapText::Entry const & e : doc.Entries("ScriptTypes")) add_script(e.Value);
		for (MapText::Entry const & e : doc.Entries("TeamTypes")) {
			if (auto const sc = doc.Get(e.Value, "Script")) add_script(*sc);
		}
		for (std::string const & sid : scripts) {
			for (int step = 0; step < 50; ++step) {
				auto const line = doc.Get(sid, std::to_string(step));
				if (!line) continue;
				std::vector<std::string_view> const fields = Detail::Split_Fields(*line);
				if (fields.size() < 2u || Detail::Parse_Atoi(fields[0]) != 4) continue;
				int const val = Detail::Parse_Atoi(fields[1]);
				if (!Detail::Shift_Cell_Fits(nw, nh, (val % stride) + dx, (val / stride) + dy, stride)) ++out.Triggers;
			}
		}
	}

	for (MapLand::Place const & p : placed_units) {
		if (!MapLand::In_Map(nw, nh, p.X + dx, p.Y + dy)) ++out.PlacedUnits;
	}

	return out;
}

inline std::vector<std::string> Format_Outside_Parts(OutsideCounts const & c)
{
	std::vector<std::string> parts;
	if (c.Units() > 0) {
		if (c.PlacedUnits > 0 && c.MapUnits > 0) {
			parts.push_back(Detail::Plural(c.Units(), "unit", "units") + " (" + std::to_string(c.PlacedUnits) + " placed)");
		} else if (c.PlacedUnits > 0) {
			parts.push_back(Detail::Plural(c.PlacedUnits, "placed unit", "placed units"));
		} else {
			parts.push_back(Detail::Plural(c.MapUnits, "unit", "units"));
		}
	}
	if (c.Buildings > 0) parts.push_back(Detail::Plural(c.Buildings, "building", "buildings"));
	if (c.Waypoints > 0) parts.push_back(Detail::Plural(c.Waypoints, "waypoint", "waypoints"));
	if (c.Tunnels > 0) parts.push_back(Detail::Plural(c.Tunnels, "tunnel", "tunnels"));
	if (c.Terrain > 0) parts.push_back(Detail::Plural(c.Terrain, "tree or rock", "trees and rocks"));
	if (c.Overlays > 0) parts.push_back(Detail::Plural(c.Overlays, "overlay", "overlays"));
	if (c.CellTags > 0) parts.push_back(Detail::Plural(c.CellTags, "cell tag", "cell tags"));
	if (c.Smudges > 0) parts.push_back(Detail::Plural(c.Smudges, "smudge", "smudges"));
	if (c.BaseNodes > 0) parts.push_back(Detail::Plural(c.BaseNodes, "base node", "base nodes"));
	if (c.Triggers > 0) parts.push_back(Detail::Plural(c.Triggers, "script target", "script targets"));
	return parts;
}

inline std::string Format_Outside_Summary(OutsideCounts const & c)
{
	std::vector<std::string> const parts = Format_Outside_Parts(c);
	std::string out;
	for (std::size_t i = 0; i < parts.size(); ++i) {
		if (i > 0) out += ", ";
		out += parts[i];
	}
	return out;
}

// Projects old map, new map, kept overlap and visible area uniformly into [box_x, box_y, box_w, box_h].
inline PlanLayout Compute_Plan(Draft const & d, float box_x, float box_y, float box_w, float box_h) noexcept
{
	PlanLayout out;
	int const nw = d.New_Width();
	int const nh = d.New_Height();
	if (d.OldWidth <= 0 || d.OldHeight <= 0 || nw <= 0 || nh <= 0 || box_w <= 0.0f || box_h <= 0.0f) {
		return out;
	}

	int const min_x = std::min(0, d.Left);
	int const min_y = std::min(0, d.Top);
	int const max_x = std::max(nw, d.Left + d.OldWidth);
	int const max_y = std::max(nh, d.Top + d.OldHeight);
	int const span_x = max_x - min_x;
	int const span_y = max_y - min_y;
	if (span_x <= 0 || span_y <= 0) return out;

	float const scale = std::min(box_w / float(span_x), box_h / float(span_y));
	float const draw_w = float(span_x) * scale;
	float const draw_h = float(span_y) * scale;
	float const ox = box_x + (box_w - draw_w) * 0.5f;
	float const oy = box_y + (box_h - draw_h) * 0.5f;

	auto project = [&](int x, int y, int w, int h) noexcept -> PlanRect {
		if (w <= 0 || h <= 0) return {};
		return PlanRect{
			ox + float(x - min_x) * scale,
			oy + float(y - min_y) * scale,
			float(w) * scale,
			float(h) * scale
		};
	};

	out.Valid = true;
	out.HasCut = d.Left < 0 || d.Right < 0 || d.Top < 0 || d.Bottom < 0;
	out.HasAdded = d.Left > 0 || d.Right > 0 || d.Top > 0 || d.Bottom > 0;
	out.Old = project(d.Left, d.Top, d.OldWidth, d.OldHeight);
	out.New = project(0, 0, nw, nh);

	int const ix0 = std::max(0, d.Left);
	int const iy0 = std::max(0, d.Top);
	int const ix1 = std::min(nw, d.Left + d.OldWidth);
	int const iy1 = std::min(nh, d.Top + d.OldHeight);
	out.Overlap = project(ix0, iy0, ix1 - ix0, iy1 - iy0);

	int const vx0 = std::clamp(d.Local.X, 0, nw);
	int const vy0 = std::clamp(d.Local.Y, 0, nh);
	int const vx1 = std::clamp(d.Local.X + d.Local.Width, 0, nw);
	int const vy1 = std::clamp(d.Local.Y + d.Local.Height, 0, nh);
	out.Visible = project(vx0, vy0, vx1 - vx0, vy1 - vy0);
	return out;
}

// Applies a validated Draft to doc in one pass. Leaves doc untouched if validation or Read fails.
inline bool Apply(MapText::Document & doc, Draft const & d, std::string & error)
{
	error.clear();
	Validation const val = Validate(d);
	if (!val.Ok) {
		error = !val.WidthError.empty() ? val.WidthError
			: !val.HeightError.empty() ? val.HeightError
			: !val.SumError.empty() ? val.SumError
			: !val.LocalXError.empty() ? val.LocalXError
			: !val.LocalYError.empty() ? val.LocalYError
			: !val.LocalWError.empty() ? val.LocalWError
			: val.LocalHError;
		return false;
	}
	if (!d.Has_Changes()) return true;

	MapLand::Land land;
	if (!land.Read(doc, error)) return false;

	if (d.Sides_Changed()) {
		MapLand::ResizeSpec spec;
		spec.Left = d.Left;
		spec.Right = d.Right;
		spec.Top = d.Top;
		spec.Bottom = d.Bottom;
		spec.FillTile = 0;
		spec.FillHeight = 0;
		if (auto const lvl = doc.Get("Map", "Level")) {
			spec.FillHeight = static_cast<std::int8_t>(std::clamp(Detail::Parse_Atoi(*lvl), 0, 14));
		}
		spec.ClearPreview = true;
		MapLand::ResizeReport const rep = land.Resize(doc, spec);
		if (!rep.Ok) {
			error = rep.Error.empty() ? "Could not resize map." : rep.Error;
			return false;
		}
	}

	bool const need_local = (land.Local_Size() != d.Local)
		|| (!doc.Get("Map", "LocalSize").has_value()
			&& d.Local != MapLand::Rect{0, 0, d.New_Width(), d.New_Height()});
	if (need_local) {
		land.Set_Local_Size(d.Local);
		land.Write(doc);
	}
	return true;
}

}
