// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "landbrush.h"

#include "halfcliff.h"
#include "isotype.hh"
#include "overlay.hh"
#include "ramp.hh"
#include "rmgramps.h"
#include "tunnelset.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace LandBrush {

namespace {

using LandPlan::Book;
using LandPlan::SubShape;
using LandPlan::TileSet;
using LandPlan::TileShape;

constexpr int SIDE_DX[4] = {0, 1, 0, -1};		// N, E, S, W
constexpr int SIDE_DY[4] = {-1, 0, 1, 0};

// Matches CellClass::Recalc_Attributes (cell.cpp:1575-1580).
constexpr int FULL_BACK_DX[6] = {0, -1, 2, 1, -1, 1};
constexpr int FULL_BACK_DY[6] = {-1, 0, 2, 1, 1, -1};

constexpr int LATGEN_CASES = 16;

// Matches MapClass::IceSetLut (map.cpp:7533-7569).
constexpr signed char ICE_SET_LUT[256] = {
	-1, 33,  2,  2, 34, 37,  2,  2,  4, 26,  6,  6,  4, 26,  6,  6,
	35, 45, 17, 17, 38, 41, 17, 17,  4, 26,  6,  6,  4, 26,  6,  6,
	 8, 21, 10, 10, 27, 31, 10, 10, 12, 23, 14, 14, 12, 23, 14, 14,
	 8, 21, 10, 10, 27, 31, 10, 10, 12, 23, 14, 14, 12, 23, 14, 14,
	32, 36, 25, 25, 44, 40, 25, 25, 19, 30, 20, 20, 19, 30, 20, 20,
	39, 43, 29, 29, 42, 46, 29, 29, 19, 30, 20, 20, 19, 30, 20, 20,
	 8, 21, 10, 10, 27, 31, 10, 10, 12, 23, 14, 14, 12, 23, 14, 14,
	 8, 21, 10, 10, 27, 31, 10, 10, 12, 23, 14, 14, 12, 23, 14, 14,
	 1,  1,  3,  3, 16, 16,  3,  3,  5,  5,  7,  7,  5,  5,  7,  7,
	24, 24, 18, 18, 28, 28, 18, 18,  5,  5,  7,  7,  5,  5,  7,  7,
	 9,  9, 11, 11, 22, 22, 11, 11, 13, 13, -2, -2, 13, 13, -2, -2,
	 9,  9, 11, 11, 22, 22, 11, 11, 13, 13, -2, -2, 13, 13, -2, -2,
	 1,  1,  3,  3, 16, 16,  3,  3,  5,  5,  7,  7,  5,  5,  7,  7,
	24, 24, 18, 18, 28, 28, 18, 18,  5,  5,  7,  7,  5,  5,  7,  7,
	 9,  9, 11, 11, 22, 22, 11, 11, 13, 13, -2, -2, 13, 13, -2, -2,
	 9,  9, 11, 11, 22, 22, 11, 11, 13, 13, -2, -2, 13, 13, -2, -2,
};

// Matches MapClass::Smoothen_Ice_Shore bit order (map.cpp:7593-7627, facing.hh:49-56).
constexpr int ICE_NB_DX[8] = {1, 1, 1, 0, -1, -1, -1, 0};
constexpr int ICE_NB_DY[8] = {-1, 0, 1, 1, 1, 0, -1, -1};

enum GroundChoiceId {
	GROUND_CLEAR = 0,
	GROUND_ROUGH = 1,
	GROUND_SAND = 2,
	GROUND_GREEN = 3,
	GROUND_PAVE = 4,
	GROUND_WATER = 5,
	GROUND_SWAMP = 6,
	GROUND_CRYSTAL = 7,
	GROUND_MOLD = 8,
	GROUND_ICE = 9,
	GROUND_LATGEN_BASE = 100,
	SET_CHOICE_BASE = 1000,
};

enum StandingBits : std::uint8_t {
	STAND_NONE = 0,
	STAND_BUILDING = 1u << 0,
	STAND_TREE = 1u << 1,
	STAND_UNIT = 1u << 2,
	STAND_OTHER = 1u << 3,
};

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

bool Contains_NoCase(std::string_view hay, std::string_view needle) noexcept
{
	if (needle.empty()) return true;
	if (needle.size() > hay.size()) return false;
	for (std::size_t i = 0; i + needle.size() <= hay.size(); ++i) {
		bool ok = true;
		for (std::size_t j = 0; j < needle.size(); ++j) {
			if (Lower_Ascii(hay[i + j]) != Lower_Ascii(needle[j])) {
				ok = false;
				break;
			}
		}
		if (ok) return true;
	}
	return false;
}

bool Starts_With_NoCase(std::string_view s, std::string_view prefix) noexcept
{
	if (prefix.size() > s.size()) return false;
	return Equals_NoCase(s.substr(0, prefix.size()), prefix);
}

std::string To_Lower(std::string_view s)
{
	std::string out(s.size(), '\0');
	for (std::size_t i = 0; i < s.size(); ++i) out[i] = static_cast<char>(Lower_Ascii(s[i]));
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
			cur = &ini.Sections[To_Lower(Trim(line.substr(1, close - 1)))];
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

std::string Clean_LatGen_Label(std::string_view raw)
{
	raw = Trim(raw);
	if (raw.size() > 9 && Equals_NoCase(raw.substr(raw.size() - 9), " LAT tile")) {
		raw.remove_suffix(9);
	} else if (raw.size() > 4 && Equals_NoCase(raw.substr(raw.size() - 4), " LAT")) {
		raw.remove_suffix(4);
	}
	raw = Trim(raw);
	return raw.empty() ? std::string("Ground") : std::string(raw);
}

bool In_Set(TileSet const * set, int tile) noexcept
{
	return set != nullptr && set->First >= 0 && set->Count > 0 && tile >= set->First && tile < set->First + set->Count;
}

int Set_First_Existing(Book const & base, TileSet const * set)
{
	if (set == nullptr || set->First < 0 || set->Count <= 0) return -1;
	for (int i = 0; i < set->Count; ++i) {
		if (base.Shape(set->First + i).Exists()) return set->First + i;
	}
	return -1;
}

int Set_Existing_Count(Book const & base, TileSet const * set)
{
	if (set == nullptr || set->First < 0 || set->Count <= 0) return 0;
	int n = 0;
	for (int i = 0; i < set->Count; ++i) {
		if (base.Shape(set->First + i).Exists()) ++n;
	}
	return n;
}

TileSet const * Set_Of_Tile(Book const & base, int tile) noexcept
{
	if (tile < 0 || tile == MapLand::TILE_NONE) return nullptr;
	for (TileSet const & ts : base.Sets) {
		if (ts.First >= 0 && ts.Count > 0 && tile >= ts.First && tile < ts.First + ts.Count) {
			return &ts;
		}
	}
	return nullptr;
}

int Key_Number(Book const & base, std::string_view key)
{
	auto const it = base.Keys.find(std::string(key));
	if (it != base.Keys.end()) return it->second;
	for (auto const & kv : base.Keys) {
		if (Equals_NoCase(kv.first, key)) return kv.second;
	}
	return -1;
}

bool Has_Snow_Ice(Book const & base)
{
	int const ice2 = Key_Number(base, "Ice2Set");
	int const shore = Key_Number(base, "IceShoreSet");
	if (ice2 < 0 || shore < 0 || shore == ice2) return false;
	TileSet const * const s1 = base.Set("Ice1Set");
	TileSet const * const ss = base.Set("IceShoreSet");
	return s1 != nullptr && s1->Count >= 1 && base.Shape(s1->First).Exists()
		&& ss != nullptr && ss->Count >= ICE_SHORE_COUNT && Set_First_Existing(base, ss) >= 0;
}

int Further_Set_Of(Book const & base, int tile) noexcept
{
	int const f = HalfCliff::Further_Of_Tile(tile);
	if (f < 0) return -1;
	TileSet const * const ts = base.Set(HalfCliff::FURTHER_SETS[f].Set);
	if (ts == nullptr || tile < ts->First || tile >= ts->First + ts->Count) return -1;
	return f;
}

SubShape Sub_Of(Book const & base, int tile, std::uint8_t subtile)
{
	if (tile == MapLand::TILE_NONE || tile < 0) return SubShape{true, 0, Ground::CLEAR, 0};
	TileShape const & sh = base.Shape(tile);
	if (!sh.Exists() || subtile >= sh.Subs.size() || !sh.Subs[subtile].Present) {
		return SubShape{true, 0, Ground::CLEAR, 0};
	}
	return sh.Subs[subtile];
}

int Clear_Tile_Id(Book const & base)
{
	TileSet const * const cs = base.Set("ClearTile");
	return (cs != nullptr && cs->First >= 0) ? cs->First : 0;
}

bool Is_Tiberium_Overlay(std::int32_t ov) noexcept
{
	return (ov >= OVERLAY_LARGE_TIBERIUM01 && ov <= OVERLAY_LARGE_TIBERIUM12)
		|| (ov >= OVERLAY_TIBERIUM01 && ov <= OVERLAY_TIBERIUM20)
		|| (ov >= OVERLAY_TIBERIUM2_01 && ov <= OVERLAY_TIBERIUM2_20)
		|| (ov >= OVERLAY_TIBERIUM3_01 && ov <= OVERLAY_TIBERIUM3_20);
}

bool Is_Bridge_Overlay(std::int32_t ov) noexcept
{
	if (ov == MapLand::OVERLAY_NONE) return false;
	OverlayType const t = static_cast<OverlayType>(ov);
	return Overlay_Is_High_Deck(t) || Overlay_Is_Any_Low_Bridge(t) || Low_Bridge_End_Index(t) != 0;
}

bool Is_Rail_Overlay(std::int32_t ov) noexcept
{
	return (ov >= OVERLAY_TRAIN_01 && ov <= OVERLAY_TRAIN_16)
		|| (ov >= OVERLAY_TRAIN_TUNNEL_01 && ov <= OVERLAY_TRAIN_TUNNEL_04);
}

bool Is_Wall_Overlay(std::int32_t ov) noexcept
{
	return (ov >= OVERLAY_SANDBAG_WALL && ov <= OVERLAY_WOOD_WALL)
		|| ov == OVERLAY_FENCE || ov == OVERLAY_NOD_WALL;
}

bool Is_Under_High_Bridge_Deck(Land const & land, int x, int y) noexcept
{
	auto check_ew = [&](int dy, int min_lanes) -> bool {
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
	auto check_ns = [&](int dx, int min_lanes) -> bool {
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
	// Matches CellClass::Set_Under_Bridge (cell.cpp:1663-1790): across1 (dy=+1/dx=+1), across2 (lanes>=2), back (lanes==3).
	if (check_ew(1, 1) || check_ew(2, 2) || check_ew(-1, 3)) return true;
	if (check_ns(1, 1) || check_ns(2, 2) || check_ns(-1, 3)) return true;
	return false;
}

bool Has_Tube_At(Land const & land, int x, int y) noexcept
{
	Place const p{x, y};
	for (MapLand::Tube const & t : land.Tubes()) {
		if (t.Enter == p || t.Exit == p) return true;
	}
	return false;
}

// Fast lookup table for fixed/keyed tile sets of a theatre.
struct TheatreSets {
	TileSet const * Clear = nullptr;
	TileSet const * Rough = nullptr;
	TileSet const * ClearToRough = nullptr;
	TileSet const * Sand = nullptr;
	TileSet const * ClearToSand = nullptr;
	TileSet const * Green = nullptr;
	TileSet const * ClearToGreen = nullptr;
	TileSet const * Pave = nullptr;
	TileSet const * MiscPave = nullptr;
	TileSet const * ClearToPave = nullptr;
	TileSet const * Medians = nullptr;
	TileSet const * PavedRoads = nullptr;
	TileSet const * PavedRoadEnds = nullptr;
	TileSet const * PavedRoadSlopes = nullptr;
	TileSet const * DirtRoadCurve = nullptr;
	TileSet const * DirtRoadJunction = nullptr;
	TileSet const * DirtRoadStraight = nullptr;
	TileSet const * DirtRoadSlopes = nullptr;
	TileSet const * RampBase = nullptr;
	TileSet const * RampSmooth = nullptr;
	TileSet const * Water = nullptr;
	TileSet const * Swamp = nullptr;
	TileSet const * WaterToSwamp = nullptr;
	TileSet const * Crystal = nullptr;
	TileSet const * ClearToCrystal = nullptr;
	TileSet const * CrystalCliff = nullptr;
	TileSet const * BlueMold = nullptr;
	TileSet const * ClearToBlueMold = nullptr;
	TileSet const * BeachPiece = nullptr;
	TileSet const * Ice1 = nullptr;
	TileSet const * Ice2 = nullptr;
	TileSet const * Ice3 = nullptr;
	TileSet const * IceShore = nullptr;
	TileSet const * Cliff = nullptr;
	TileSet const * HalfCliff = nullptr;
	TileSet const * HalfCliffRamps = nullptr;
	TileSet const * WaterCliffs = nullptr;
	TileSet const * WaterCaves = nullptr;
	TileSet const * DestroyableCliffs = nullptr;
	TileSet const * SlopeSetPieces = nullptr;
	TileSet const * CliffRamps = nullptr;
	TileSet const * WaterfallN = nullptr;
	TileSet const * WaterfallE = nullptr;
	TileSet const * WaterfallS = nullptr;
	TileSet const * WaterfallW = nullptr;
	TileSet const * Shore = nullptr;
	TileSet const * DryShore = nullptr;
	TileSet const * Bridge = nullptr;
	TileSet const * TrainBridge = nullptr;
	TileSet const * NarrowBridge = nullptr;
	TileSet const * MonorailSlopes = nullptr;
	TileSet const * Tunnels = nullptr;
	TileSet const * TrackTunnels = nullptr;
	TileSet const * DirtTunnels = nullptr;
	TileSet const * DirtTrackTunnels = nullptr;
	bool SnowIce = false;

	static TheatreSets From(Book const & base)
	{
		TheatreSets s;
		s.Clear = base.Set("ClearTile");
		s.Rough = base.Set("RoughTile");
		s.ClearToRough = base.Set("ClearToRoughLat");
		s.Sand = base.Set("SandTile");
		s.ClearToSand = base.Set("ClearToSandLat");
		s.Green = base.Set("GreenTile");
		s.ClearToGreen = base.Set("ClearToGreenLat");
		s.Pave = base.Set("PaveTile");
		s.MiscPave = base.Set("MiscPaveTile");
		s.ClearToPave = base.Set("ClearToPaveLat");
		s.Medians = base.Set("Medians");
		s.PavedRoads = base.Set("PavedRoads");
		s.PavedRoadEnds = base.Set("PavedRoadEnds");
		s.PavedRoadSlopes = base.Set("PavedRoadSlopes");
		s.DirtRoadCurve = base.Set("DirtRoadCurve");
		s.DirtRoadJunction = base.Set("DirtRoadJunction");
		s.DirtRoadStraight = base.Set("DirtRoadStraight");
		s.DirtRoadSlopes = base.Set("DirtRoadSlopes");
		s.RampBase = base.Set("RampBase");
		s.RampSmooth = base.Set("RampSmooth");
		s.Water = base.Set("WaterSet");
		s.Swamp = base.Set("SwampTile");
		s.WaterToSwamp = base.Set("WaterToSwampLat");
		s.Crystal = base.Set("CrystalTile");
		s.ClearToCrystal = base.Set("ClearToCrystalLat");
		s.CrystalCliff = base.Set("CrystalCliff");
		s.BlueMold = base.Set("BlueMoldTile");
		s.ClearToBlueMold = base.Set("ClearToBlueMoldLat");
		s.BeachPiece = base.Set("BeachPieceSet");
		s.Ice1 = base.Set("Ice1Set");
		s.Ice2 = base.Set("Ice2Set");
		s.Ice3 = base.Set("Ice3Set");
		s.IceShore = base.Set("IceShoreSet");
		s.Cliff = base.Set("CliffSet");
		s.HalfCliff = base.Set("HalfCliffSet") ? base.Set("HalfCliffSet") : base.Set(HalfCliff::CLIFF_SET);
		s.HalfCliffRamps = base.Set("HalfCliffRamps") ? base.Set("HalfCliffRamps") : base.Set(HalfCliff::RAMP_SET);
		s.WaterCliffs = base.Set("WaterCliffs");
		s.WaterCaves = base.Set("WaterCaves");
		s.DestroyableCliffs = base.Set("DestroyableCliffs");
		s.SlopeSetPieces = base.Set("SlopeSetPieces");
		s.CliffRamps = base.Set("CliffRamps");
		s.WaterfallN = base.Set("WaterfallNorth");
		s.WaterfallE = base.Set("WaterfallEast");
		s.WaterfallS = base.Set("WaterfallSouth");
		s.WaterfallW = base.Set("WaterfallWest");
		s.Shore = base.Set("ShorePieces");
		s.DryShore = base.Set("DryShoreSet");
		s.Bridge = base.Set("BridgeSet");
		s.TrainBridge = base.Set("TrainBridgeSet");
		s.NarrowBridge = base.Set("NarrowBridgeSet") ? base.Set("NarrowBridgeSet") : base.Set(102);
		s.MonorailSlopes = base.Set("MonorailSlopes");
		s.Tunnels = base.Set("Tunnels");
		s.TrackTunnels = base.Set("TrackTunnels");
		s.DirtTunnels = base.Set("DirtTunnels");
		s.DirtTrackTunnels = base.Set("DirtTrackTunnels");
		s.SnowIce = Has_Snow_Ice(base);
		return s;
	}
};

bool Is_Bridge_Tile(Book const & base, TheatreSets const & ts, int tile) noexcept
{
	if (In_Set(ts.Bridge, tile) || In_Set(ts.TrainBridge, tile) || In_Set(ts.NarrowBridge, tile)) return true;
	int const f = Further_Set_Of(base, tile);
	return f == HalfCliff::FURTHER_SMALL_BRIDGES || f == HalfCliff::FURTHER_SUSPENSION_BRIDGES;
}

bool Is_Tunnel_Tile(Book const & base, TheatreSets const & ts, int tile, SubShape const & sub) noexcept
{
	if (sub.Kind == Ground::TUNNEL) return true;
	if (In_Set(ts.Tunnels, tile) || In_Set(ts.TrackTunnels, tile)
		|| In_Set(ts.DirtTunnels, tile) || In_Set(ts.DirtTrackTunnels, tile)) return true;
	int const f = Further_Set_Of(base, tile);
	if (f >= 0) {
		if (f == HalfCliff::FURTHER_LIT_ROAD_TUNNELS || f == HalfCliff::FURTHER_ROCK_ROAD_TUNNELS
			|| f == HalfCliff::FURTHER_STONE_RAIL_TUNNELS || f == HalfCliff::FURTHER_LIT_RAIL_TUNNELS
			|| HalfCliff::Is_ElevRail_Tunnel(f)) return true;
	}
	if (TileSet const * const set = Set_Of_Tile(base, tile)) {
		if (Equals_NoCase(set->Name, "Tunnel Side")) return true;
	}
	return false;
}

bool Is_Road_Tile(Book const & base, TheatreSets const & ts, int tile) noexcept
{
	if (In_Set(ts.PavedRoads, tile) || In_Set(ts.PavedRoadEnds, tile)
		|| In_Set(ts.PavedRoadSlopes, tile) || In_Set(ts.Medians, tile)
		|| In_Set(ts.DirtRoadCurve, tile) || In_Set(ts.DirtRoadJunction, tile)
		|| In_Set(ts.DirtRoadStraight, tile) || In_Set(ts.DirtRoadSlopes, tile)) {
		return true;
	}
	int const f = Further_Set_Of(base, tile);
	if (f == HalfCliff::FURTHER_WIDE_ROADS || f == HalfCliff::FURTHER_NARROW_ROADS
		|| f == HalfCliff::FURTHER_FOOTPATHS || HalfCliff::Is_Walk_Path(f)
		|| HalfCliff::Is_Crosswalk_Set(f)) {
		return true;
	}
	// SNOW.INI omits PavedRoadSlopes key in [General]; check set name fallback for road slope sets.
	if (ts.PavedRoadSlopes == nullptr) {
		if (TileSet const * const set = Set_Of_Tile(base, tile)) {
			if (Equals_NoCase(set->Name, "Paved Road Slopes")) return true;
		}
	}
	return false;
}

bool Is_Cliff_Tile(Book const & base, LandBrush::Book const & book, TheatreSets const & ts, int tile) noexcept
{
	if (tile == MapLand::TILE_NONE || tile < 0) return false;
	if (In_Set(ts.Cliff, tile) || In_Set(ts.HalfCliff, tile) || In_Set(ts.HalfCliffRamps, tile)
		|| In_Set(ts.WaterCliffs, tile) || In_Set(ts.WaterCaves, tile)
		|| In_Set(ts.DestroyableCliffs, tile) || In_Set(ts.SlopeSetPieces, tile)
		|| In_Set(ts.CliffRamps, tile) || In_Set(ts.CrystalCliff, tile)
		|| In_Set(ts.WaterfallN, tile) || In_Set(ts.WaterfallE, tile)
		|| In_Set(ts.WaterfallS, tile) || In_Set(ts.WaterfallW, tile)) {
		return true;
	}
	int const f = Further_Set_Of(base, tile);
	if (f >= 0) {
		if (f == HalfCliff::FURTHER_RETAINING_WALLS || HalfCliff::Is_Slope_Rock(f)
			|| f == HalfCliff::FURTHER_CURVED_RAMPS || f == HalfCliff::FURTHER_BREAKABLE_SLOPES
			|| f == HalfCliff::FURTHER_SLOPE_FLANKS) {
			return true;
		}
		if (f == HalfCliff::FURTHER_CREEKS) {
			int const piece = tile - HalfCliff::FURTHER_SETS[f].FirstTile;
			if (HalfCliff::Plain_Piece(f, piece).Set == HalfCliff::PlainSet::CLIFF) return true;
		}
	}
	if (book.Cliff_Of(tile) != nullptr) return true;
	return false;
}

bool Is_Shore_Tile(Book const & base, LandBrush::Book const & book, TheatreSets const & ts, int tile) noexcept
{
	if (tile == MapLand::TILE_NONE || tile < 0) return false;
	// IceShoreSet is managed dynamically by Ice/Clear painting, not a structural coastal shore.
	if (ts.SnowIce && In_Set(ts.IceShore, tile)) return false;
	if (In_Set(ts.Shore, tile) || In_Set(ts.DryShore, tile)) return true;
	int const f = Further_Set_Of(base, tile);
	if (f == HalfCliff::FURTHER_SEA_WALLS || f == HalfCliff::FURTHER_SEA_PATHS
		|| f == HalfCliff::FURTHER_QUAYS || f == HalfCliff::FURTHER_CREEKS) {
		return true;
	}
	if (book.Shore_Of(tile) != nullptr) return true;
	return false;
}

bool Is_Half_Cliff_Rock(Book const & base, TheatreSets const & ts, int tile, std::uint8_t subtile, SubShape const & sub) noexcept
{
	if (sub.Kind != Ground::ROCK || tile == MapLand::TILE_NONE || tile < 0) return false;
	if (In_Set(ts.HalfCliff, tile) || In_Set(ts.HalfCliffRamps, tile)) return true;
	int const f = Further_Set_Of(base, tile);
	if (f < 0) return false;
	int const piece = tile - HalfCliff::FURTHER_SETS[f].FirstTile;
	if (f == HalfCliff::FURTHER_RETAINING_WALLS || HalfCliff::Is_Half_Slope(f)) return true;
	if (f == HalfCliff::FURTHER_CURVED_RAMPS) return RMGRamps::Is_Half_Bank_Cell(piece, subtile);
	if (f == HalfCliff::FURTHER_BREAKABLE_SLOPES) {
		return piece >= 0 && piece < HalfCliff::BREAKABLE_USED_COUNT && !HalfCliff::Is_Breakable_Full(piece);
	}
	if (f == HalfCliff::FURTHER_SLOPE_FLANKS) {
		return piece >= 0 && piece < HalfCliff::BREAKABLE_USED_COUNT && !HalfCliff::Is_Flank_Full(piece);
	}
	if (HalfCliff::Slide_Face_Levels(f, piece, subtile) == HalfCliff::LEVELS) return true;
	return false;
}

char const * Protected_Cell_Reason(Land const & land, Book const & base, LandBrush::Book const & book,
	TheatreSets const & ts, int x, int y) noexcept
{
	MapLand::Cell const * const c = land.Get(x, y);
	if (c == nullptr) return "Stay inside the map.";
	if (Is_Bridge_Overlay(c->Overlay) || Is_Under_High_Bridge_Deck(land, x, y) || Is_Bridge_Tile(base, ts, c->Tile)) {
		return "A bridge is in the way.";
	}
	SubShape const sub = Sub_Of(base, c->Tile, c->SubTile);
	if (Has_Tube_At(land, x, y) || Is_Tunnel_Tile(base, ts, c->Tile, sub)) {
		return "A tunnel is in the way.";
	}
	if (Is_Wall_Overlay(c->Overlay)) return "A wall is in the way.";
	if (Is_Rail_Overlay(c->Overlay) || In_Set(ts.MonorailSlopes, c->Tile) || sub.Kind == Ground::RAIL) {
		return "A railway is in the way.";
	}
	if (c->Overlay != MapLand::OVERLAY_NONE && !Is_Tiberium_Overlay(c->Overlay)) {
		return "Something is in the way.";
	}
	if (Is_Cliff_Tile(base, book, ts, c->Tile)) return "A cliff is in the way.";
	if (Is_Shore_Tile(base, book, ts, c->Tile)) return "A shore is in the way.";
	if (Is_Road_Tile(base, ts, c->Tile)) return "A road is in the way.";
	return nullptr;
}

std::uint8_t Classify_Standing(std::string_view section) noexcept
{
	if (Equals_NoCase(section, "Structures")) return STAND_BUILDING;
	if (Equals_NoCase(section, "Terrain")) return STAND_TREE;
	if (Equals_NoCase(section, "Units") || Equals_NoCase(section, "Infantry") || Equals_NoCase(section, "Aircraft")) {
		return STAND_UNIT;
	}
	return STAND_OTHER;
}

// Local box standing mask (zero whole-map allocation for brushes and single tiles).
struct LocalStanding {
	int X0 = 0, Y0 = 0, W = 0, H = 0;
	std::vector<std::uint8_t> Bits;

	void Build(std::vector<Standing> const & list, int x0, int y0, int x1, int y1)
	{
		X0 = x0;
		Y0 = y0;
		W = std::max(0, x1 - x0 + 1);
		H = std::max(0, y1 - y0 + 1);
		Bits.clear();
		if (list.empty() || W <= 0 || H <= 0) return;
		Bits.assign(static_cast<std::size_t>(W * H), STAND_NONE);
		for (Standing const & s : list) {
			std::uint8_t const b = Classify_Standing(s.Section);
			for (Place const & p : s.Cells) {
				if (p.X >= x0 && p.X <= x1 && p.Y >= y0 && p.Y <= y1) {
					Bits[static_cast<std::size_t>((p.Y - Y0) * W + (p.X - X0))] |= b;
				}
			}
		}
	}

	std::uint8_t At(int x, int y) const noexcept
	{
		if (Bits.empty() || x < X0 || y < Y0 || x >= X0 + W || y >= Y0 + H) return STAND_NONE;
		return Bits[static_cast<std::size_t>((y - Y0) * W + (x - X0))];
	}
};

bool Is_Building_Passable(Ground g) noexcept
{
	return g == Ground::CLEAR || g == Ground::ROUGH || g == Ground::ROAD || g == Ground::ICE || g == Ground::WEEDS;
}

bool Is_Unit_Passable(Ground g) noexcept
{
	return g == Ground::CLEAR || g == Ground::ROUGH || g == Ground::ROAD || g == Ground::BEACH || g == Ground::ICE || g == Ground::WEEDS;
}

bool Tile_Allows_Building(Book const & base, LandBrush::Book const & book, int tile) noexcept
{
	if (tile == MapLand::TILE_NONE || tile < 0) return true;
	int const f = Further_Set_Of(base, tile);
	if (f >= 0 && HalfCliff::Is_Closed_To_Building(f)) return false;
	TileSet const * const set = Set_Of_Tile(base, tile);
	if (set == nullptr) return true;
	SetMeta const * const meta = book.Meta(set->Number);
	return meta == nullptr || meta->AllowBuilding;
}

char const * Check_Standing_For_Cell(std::uint8_t bits, Book const & base, LandBrush::Book const & book,
	TheatreSets const & ts, SubShape const & old_sub, int old_h,
	int new_tile, SubShape const & new_sub, int new_h, bool multi_cell) noexcept
{
	if (bits == STAND_NONE) return nullptr;
	if ((bits & STAND_BUILDING) != 0) {
		if (multi_cell || new_h != old_h || old_sub.Ramp != 0 || new_sub.Ramp != 0
			|| !Is_Building_Passable(new_sub.Kind)
			|| Is_Cliff_Tile(base, book, ts, new_tile)
			|| Is_Shore_Tile(base, book, ts, new_tile)
			|| !Tile_Allows_Building(base, book, new_tile)) {
			return "A building is in the way.";
		}
	}
	if ((bits & STAND_TREE) != 0) {
		if (multi_cell || new_h != old_h || old_sub.Ramp != 0 || new_sub.Ramp != 0
			|| (new_sub.Kind != Ground::CLEAR && new_sub.Kind != Ground::ROUGH)
			|| Is_Cliff_Tile(base, book, ts, new_tile)
			|| Is_Shore_Tile(base, book, ts, new_tile)) {
			return "A tree is in the way.";
		}
	}
	if ((bits & STAND_UNIT) != 0) {
		if (!Is_Unit_Passable(new_sub.Kind) || Is_Cliff_Tile(base, book, ts, new_tile)) {
			return "A unit is in the way.";
		}
	}
	if ((bits & STAND_OTHER) != 0) {
		return "Something is in the way.";
	}
	return nullptr;
}

// Finds the stock LatFamily whose PlainSet underlies a Generated LATGEN family.
LatFamily const * Stock_Plain_Of_Generated(LandBrush::Book const & book, LatFamily const & gen) noexcept
{
	if (!gen.Generated) return &gen;
	if (gen.SlopeSet >= 0) {
		for (LatFamily const & s : book.LatFamilies) {
			if (!s.Generated && s.SlopeSet == gen.SlopeSet) return &s;
		}
	}
	for (LatFamily const & s : book.LatFamilies) {
		if (s.Generated || s.Name.empty()) continue;
		if (Starts_With_NoCase(gen.Name, s.Name) && gen.Name.size() > s.Name.size()) {
			char const sep = gen.Name[s.Name.size()];
			if (sep == '/' || sep == ' ' || sep == '-') return &s;
		}
	}
	return nullptr;
}

// Matches LatGen_Same_Ground (latgensets.cpp:544-556).
bool LatGen_Same_Ground(Book const & base, LandBrush::Book const & book, LatFamily const & fam, int nb) noexcept
{
	if (fam.LatFirst >= 0 && nb >= fam.LatFirst && nb < fam.LatFirst + LATGEN_CASES) return true;
	if (fam.SlopeSet >= 0) {
		if (In_Set(base.Set(fam.SlopeSet), nb)) return true;
	}
	LatFamily const * const stock = Stock_Plain_Of_Generated(book, fam);
	if (stock != nullptr) {
		if (nb == stock->PlainTile) return true;
		if (stock->LatFirst >= 0 && nb >= stock->LatFirst && nb < stock->LatFirst + LATGEN_CASES) return true;
		if (stock->SlopeSet >= 0 && In_Set(base.Set(stock->SlopeSet), nb)) return true;
	}
	return false;
}

// Matches LatGen_Joins (latgensets.cpp:559-565).
bool LatGen_Joins(Book const & base, LandBrush::Book const & book, int tile, int plain_tile) noexcept
{
	if (plain_tile < 0 || tile < 0 || tile == MapLand::TILE_NONE) return false;
	for (LatFamily const & f : book.LatFamilies) {
		if (!f.Generated) {
			if (f.PlainTile == plain_tile && f.SlopeSet >= 0 && In_Set(base.Set(f.SlopeSet), tile)) {
				return true;
			}
		} else {
			if (f.LatFirst >= 0 && tile >= f.LatFirst && tile < f.LatFirst + LATGEN_CASES) {
				if (TileSet const * const bs = base.Set(f.BaseSet)) {
					if (bs->First == plain_tile) return true;
				}
				LatFamily const * const stock = Stock_Plain_Of_Generated(book, f);
				if (stock != nullptr && stock->PlainTile == plain_tile) return true;
			}
		}
	}
	return false;
}

// Exact replica of CellClass::Fixup_LAT (cell.cpp:1004-1356).
template<typename GetCell>
bool Compute_Fixup_LAT(Book const & base, LandBrush::Book const & book, TheatreSets const & ts,
	GetCell const & get_cell, int x, int y, std::int32_t & out_tile)
{
	MapLand::Cell const cur_cell = get_cell(x, y);
	if (!cur_cell.Present && cur_cell.Tile == MapLand::TILE_NONE) return false;
	std::int32_t const old = cur_cell.Tile;
	if (old == MapLand::TILE_NONE || old < 0) return false;

	// Walk paths (sets 200..204) are never overwritten by LAT fixups.
	if (HalfCliff::Is_Walk_Path(Further_Set_Of(base, old))) return false;

	std::int32_t cur = old;

	auto nb_cell = [&](int i) -> MapLand::Cell {
		return get_cell(x + SIDE_DX[i], y + SIDE_DY[i]);
	};

	// Rough LAT (cell.cpp:1090-1109).
	if (ts.Rough != nullptr && ts.ClearToRough != nullptr && ts.ClearToRough->Count >= 16) {
		int const rt = ts.Rough->First;
		int const r1 = ts.ClearToRough->First;
		int const r2 = r1 + 15;
		if (cur == rt || (cur >= r1 && cur <= r2)) {
			int off = 0;
			for (int i = 0; i < 4; ++i) {
				int const nb = nb_cell(i).Tile;
				if (nb != rt && (nb < r1 || nb > r2)
					&& HalfCliff::Path_Ground(Further_Set_Of(base, nb)) != HalfCliff::PathGround::ROUGH
					&& !LatGen_Joins(base, book, nb, rt)) {
					off |= 1 << i;
				}
			}
			cur = off != 0 ? (r1 + off) : rt;
		}
	}

	// Sand LAT (cell.cpp:1114-1138).
	if (ts.Sand != nullptr && ts.ClearToSand != nullptr && ts.ClearToSand->Count >= 16) {
		int const st = ts.Sand->First;
		int const s1 = ts.ClearToSand->First;
		int const s2 = s1 + 15;
		int const b1 = (ts.BeachPiece != nullptr && ts.BeachPiece->Count > 0) ? ts.BeachPiece->First : -1;
		int const b2 = (b1 >= 0) ? (b1 + ts.BeachPiece->Count - 1) : -1;
		if (cur == st || (cur >= s1 && cur <= s2)) {
			int off = 0;
			for (int i = 0; i < 4; ++i) {
				int const nb = nb_cell(i).Tile;
				int const nf = Further_Set_Of(base, nb);
				if (nb != st && (nb < s1 || nb > s2)
					&& (b1 < 0 || nb < b1 || nb > b2)
					&& nf != HalfCliff::FURTHER_BEACH
					&& HalfCliff::Path_Ground(nf) != HalfCliff::PathGround::SAND
					&& !LatGen_Joins(base, book, nb, st)) {
					off |= 1 << i;
				}
			}
			cur = off != 0 ? (s1 + off) : st;
		}
	}

	// Green LAT (cell.cpp:1143-1164).
	if (ts.Green != nullptr && ts.ClearToGreen != nullptr && ts.ClearToGreen->Count >= 16) {
		int const gt = ts.Green->First;
		int const g1 = ts.ClearToGreen->First;
		int const g2 = g1 + 15;
		if (cur == gt || (cur >= g1 && cur <= g2)) {
			int off = 0;
			for (int i = 0; i < 4; ++i) {
				int const nb = nb_cell(i).Tile;
				if (nb != gt && (nb < g1 || nb > g2)
					&& HalfCliff::Path_Ground(Further_Set_Of(base, nb)) != HalfCliff::PathGround::GREEN
					&& !LatGen_Joins(base, book, nb, gt)) {
					off |= 1 << i;
				}
			}
			cur = off != 0 ? (g1 + off) : gt;
		}
	}

	// Pavement LAT (cell.cpp:1170-1196).
	if (ts.Pave != nullptr && ts.ClearToPave != nullptr && ts.ClearToPave->Count >= 16) {
		int const pt = ts.Pave->First;
		int const p1 = ts.ClearToPave->First;
		int const p2 = p1 + 15;
		int const mp1 = (ts.MiscPave != nullptr && ts.MiscPave->Count > 0) ? ts.MiscPave->First : -1;
		int const mp2 = (mp1 >= 0) ? (mp1 + MISC_PAVE_TILE_COUNT - 1) : -1;
		int const pr1 = (ts.PavedRoads != nullptr && ts.PavedRoads->Count > 0) ? ts.PavedRoads->First : -1;
		int const pr2 = (pr1 >= 0) ? (pr1 + 7) : -1;
		int const md1 = (ts.Medians != nullptr && ts.Medians->Count > 0) ? ts.Medians->First : -1;
		int const md2 = (md1 >= 0) ? (md1 + 13) : -1;
		if (cur == pt || (cur >= p1 && cur <= p2)) {
			int off = 0;
			for (int i = 0; i < 4; ++i) {
				int const nb = nb_cell(i).Tile;
				if (nb != pt && (nb < p1 || nb > p2)
					&& (mp1 < 0 || nb < mp1 || nb > mp2)
					&& (md1 < 0 || nb < md1 || nb > md2)
					&& (pr1 < 0 || nb < pr1 || nb > pr2)) {
					off |= 1 << i;
				}
			}
			cur = off != 0 ? (p1 + off) : pt;
		}
	}

	// Crystal LAT (cell.cpp:1202-1228).
	if (ts.Crystal != nullptr && ts.ClearToCrystal != nullptr && ts.ClearToCrystal->Count >= 16) {
		int const ct = ts.Crystal->First;
		int const c1 = ts.ClearToCrystal->First;
		int const c2 = c1 + 15;
		int const cc1 = (ts.CrystalCliff != nullptr && ts.CrystalCliff->Count > 0) ? ts.CrystalCliff->First : -1;
		if (cur == ct || (cur >= c1 && cur <= c2)) {
			int off = 0;
			for (int i = 0; i < 4; ++i) {
				MapLand::Cell const nbc = nb_cell(i);
				int const nb = nbc.Tile;
				int const sub = nbc.SubTile;
				bool const crystal_cliff_match = cc1 >= 0 && (
					(nb == cc1 && sub < 2) ||
					(nb == cc1 + 1 && sub >= 2) ||
					(nb == cc1 + 4 && (sub & 1) == 0) ||
					(nb == cc1 + 5 && (sub & 1) != 0));
				if (nb != ct && (nb < c1 || nb > c2)
					&& !crystal_cliff_match
					&& !LatGen_Joins(base, book, nb, ct)) {
					off |= 1 << i;
				}
			}
			cur = off != 0 ? (c1 + off) : ct;
		}
	}

	// Swamp LAT (cell.cpp:1233-1250).
	if (ts.Swamp != nullptr && ts.WaterToSwamp != nullptr && ts.WaterToSwamp->Count >= 16) {
		int const sw1 = ts.Swamp->First;
		int const sw2 = sw1 + std::max(ts.Swamp->Count, SWAMP_COUNT) - 1;
		int const ws1 = ts.WaterToSwamp->First;
		int const ws2 = ws1 + 15;
		if (cur == sw1 || (cur >= ws1 && cur <= ws2)) {
			int off = 0;
			for (int i = 0; i < 4; ++i) {
				int const nb = nb_cell(i).Tile;
				if ((nb < sw1 || nb > sw2) && (nb < ws1 || nb > ws2)) {
					off |= 1 << i;
				}
			}
			cur = off != 0 ? (ws1 + off) : sw1;
		}
	}

	// Blue mold LAT (cell.cpp:1255-1273).
	if (ts.BlueMold != nullptr && ts.ClearToBlueMold != nullptr && ts.ClearToBlueMold->Count >= 16) {
		int const mt = ts.BlueMold->First;
		int const m1 = ts.ClearToBlueMold->First;
		int const m2 = m1 + 15;
		if (cur == mt || (cur >= m1 && cur <= m2)) {
			int off = 0;
			for (int i = 0; i < 4; ++i) {
				int const nb = nb_cell(i).Tile;
				if (nb != mt && (nb < m1 || nb > m2)
					&& !LatGen_Joins(base, book, nb, mt)) {
					off |= 1 << i;
				}
			}
			cur = off != 0 ? (m1 + off) : mt;
		}
	}

	// Generated LATGEN families (cell.cpp:1279-1293).
	for (LatFamily const & fam : book.LatFamilies) {
		if (!fam.Generated || fam.LatFirst < 0) continue;
		if (cur >= fam.LatFirst && cur < fam.LatFirst + LATGEN_CASES) {
			int off = 0;
			for (int i = 0; i < 4; ++i) {
				if (!LatGen_Same_Ground(base, book, fam, nb_cell(i).Tile)) {
					off |= 1 << i;
				}
			}
			cur = fam.LatFirst + off;
		}
	}

	// RampSmooth (cell.cpp:1298-1346).
	if (ts.RampBase != nullptr && ts.RampBase->Count >= 4
		&& ts.RampSmooth != nullptr && ts.RampSmooth->Count >= RAMP_SMOOTH_COUNT) {
		int const r1 = ts.RampBase->First;
		int const r2 = r1 + 3;
		int const rs1 = ts.RampSmooth->First;
		int const rs2 = rs1 + RAMP_SMOOTH_COUNT - 1;
		if ((cur >= r1 && cur <= r2) || (cur >= rs1 && cur <= rs2)) {
			int const ramp = Sub_Of(base, cur, cur_cell.SubTile).Ramp;
			auto nb_ramp = [&](int dir) -> int {
				MapLand::Cell const c = nb_cell(dir);
				return Sub_Of(base, c.Tile, c.SubTile).Ramp;
			};
			int off = 0;
			if (ramp == RAMP_WEST) {
				if (nb_ramp(3) == RAMP_NONE) off |= 1;
				if (nb_ramp(1) == RAMP_NONE) off |= 2;
				if (off != 0) cur = rs1 + off - 1;
			} else if (ramp == RAMP_NORTH) {
				if (nb_ramp(0) == RAMP_NONE) off |= 1;
				if (nb_ramp(2) == RAMP_NONE) off |= 2;
				if (off != 0) cur = rs1 + off + 2;
			} else if (ramp == RAMP_EAST) {
				if (nb_ramp(1) == RAMP_NONE) off |= 1;
				if (nb_ramp(3) == RAMP_NONE) off |= 2;
				if (off != 0) cur = rs1 + off + 5;
			} else if (ramp == RAMP_SOUTH) {
				if (nb_ramp(2) == RAMP_NONE) off |= 1;
				if (nb_ramp(0) == RAMP_NONE) off |= 2;
				if (off != 0) cur = rs1 + off + 8;
			}
			if (off == 0 && ramp >= RAMP_WEST && ramp <= RAMP_SOUTH) {
				cur = r1 + ramp - 1;
			}
		}
	}

	out_tile = cur;
	return cur != old;
}

bool Is_Ice_Sheet_Tile(TheatreSets const & ts, int tile) noexcept
{
	return In_Set(ts.Ice1, tile) || In_Set(ts.Ice2, tile) || In_Set(ts.Ice3, tile);
}

// Resolves a GROUND choice to its tile, optional LatFamily, and properties.
struct ResolvedGround {
	bool Valid = false;
	int ChoiceId = -1;
	int PlainTile = -1;
	int TargetSet = -1;
	LatFamily const * Family = nullptr;
	bool IsClear = false;
	bool IsWater = false;
	bool IsIce = false;
};

ResolvedGround Resolve_Ground_Choice(Book const & base, LandBrush::Book const & book, TheatreSets const & ts, int choice)
{
	ResolvedGround r;
	r.ChoiceId = choice;

	auto find_stock = [&](TileSet const * plain, TileSet const * lat) -> LatFamily const * {
		if (plain == nullptr || lat == nullptr) return nullptr;
		for (LatFamily const & f : book.LatFamilies) {
			if (!f.Generated && f.PlainSet == plain->Number && f.LatSet == lat->Number) return &f;
		}
		return nullptr;
	};

	if (choice == GROUND_CLEAR) {
		if (ts.Clear != nullptr && ts.Clear->Count >= 1 && base.Shape(ts.Clear->First).Exists()) {
			r.Valid = true;
			r.PlainTile = ts.Clear->First;
			r.TargetSet = ts.Clear->Number;
			r.IsClear = true;
		}
		return r;
	}
	if (choice == GROUND_WATER) {
		if (ts.Water != nullptr && ts.Water->Count >= 1 && base.Shape(ts.Water->First).Exists()) {
			r.Valid = true;
			r.PlainTile = ts.Water->First;
			r.TargetSet = ts.Water->Number;
			r.IsWater = true;
		}
		return r;
	}
	if (choice == GROUND_ICE) {
		if (ts.SnowIce && ts.Ice1 != nullptr && base.Shape(ts.Ice1->First).Exists()) {
			r.Valid = true;
			r.PlainTile = ts.Ice1->First;
			r.TargetSet = ts.Ice1->Number;
			r.IsIce = true;
		}
		return r;
	}
	if (choice >= GROUND_LATGEN_BASE && choice < SET_CHOICE_BASE) {
		int const fam_id = choice - GROUND_LATGEN_BASE;
		for (LatFamily const & f : book.LatFamilies) {
			if (f.Generated && f.Id == fam_id && f.PlainTile >= 0 && base.Shape(f.PlainTile).Exists()) {
				r.Valid = true;
				r.PlainTile = f.PlainTile;
				r.TargetSet = f.PlainSet;
				r.Family = &f;
				return r;
			}
		}
		return r;
	}

	TileSet const * plain = nullptr;
	TileSet const * lat = nullptr;
	switch (choice) {
	case GROUND_ROUGH:   plain = ts.Rough;    lat = ts.ClearToRough; break;
	case GROUND_SAND:    plain = ts.Sand;     lat = ts.ClearToSand; break;
	case GROUND_GREEN:   plain = ts.Green;    lat = ts.ClearToGreen; break;
	case GROUND_PAVE:    plain = ts.Pave;     lat = ts.ClearToPave; break;
	case GROUND_SWAMP:   plain = ts.Swamp;    lat = ts.WaterToSwamp; break;
	case GROUND_CRYSTAL: plain = ts.Crystal;  lat = ts.ClearToCrystal; break;
	case GROUND_MOLD:    plain = ts.BlueMold; lat = ts.ClearToBlueMold; break;
	default: return r;
	}
	if (plain != nullptr && plain->Count >= 1 && base.Shape(plain->First).Exists()) {
		r.Valid = true;
		r.PlainTile = plain->First;
		r.TargetSet = plain->Number;
		r.Family = find_stock(plain, lat);
	}
	return r;
}

// Smooth 1x1 ramp detection (RampBase, RampSmooth, or any LatFamily SlopeSet).
int Smooth_Slope_Ramp_Of(Book const & base, LandBrush::Book const & book, TheatreSets const & ts, int tile, std::uint8_t subtile) noexcept
{
	if (tile == MapLand::TILE_NONE || tile < 0) return 0;
	if (In_Set(ts.RampBase, tile)) {
		int const r = Sub_Of(base, tile, subtile).Ramp;
		return r > 0 ? r : (tile - ts.RampBase->First + 1);
	}
	if (In_Set(ts.RampSmooth, tile)) {
		return Sub_Of(base, tile, subtile).Ramp;
	}
	for (LatFamily const & fam : book.LatFamilies) {
		if (fam.SlopeSet < 0) continue;
		TileSet const * const ss = base.Set(fam.SlopeSet);
		if (In_Set(ss, tile)) {
			int const r = Sub_Of(base, tile, subtile).Ramp;
			return r > 0 ? r : (tile - ss->First + 1);
		}
	}
	return 0;
}

std::uint8_t Water_Subtile(Book const & base, int water_tile, int x, int y) noexcept
{
	TileShape const & sh = base.Shape(water_tile);
	if (sh.Width == 2 && sh.Height == 2 && sh.Subs.size() == 4
		&& sh.Subs[0].Present && sh.Subs[1].Present && sh.Subs[2].Present && sh.Subs[3].Present
		&& sh.Subs[0].Kind == Ground::WATER && sh.Subs[1].Kind == Ground::WATER
		&& sh.Subs[2].Kind == Ground::WATER && sh.Subs[3].Kind == Ground::WATER) {
		return static_cast<std::uint8_t>(((y & 1) << 1) | (x & 1));
	}
	return 0;
}

void Apply_Tiberium_Rule(MapLand::Cell & c, SubShape const & sub) noexcept
{
	if (Is_Tiberium_Overlay(c.Overlay)
		&& (sub.Kind == Ground::WATER || sub.Kind == Ground::ROCK || sub.Ramp > RAMP_SOUTH)) {
		c.Overlay = MapLand::OVERLAY_NONE;
		c.OverlayData = 0;
	}
}

bool Is_Cell_Behind_Cliff(Book const & base, TheatreSets const & ts,
	auto const & get_cell, int x, int y)
{
	MapLand::Cell const c = get_cell(x, y);
	SubShape const sub = Sub_Of(base, c.Tile, c.SubTile);
	bool const sensitive = sub.Kind == Ground::CLEAR || sub.Kind == Ground::WATER
		|| sub.Kind == Ground::BEACH || sub.Kind == Ground::ICE;
	if (!sensitive) return false;
	for (int k = 0; k < 6; ++k) {
		MapLand::Cell const n = get_cell(x + FULL_BACK_DX[k], y + FULL_BACK_DY[k]);
		if (!n.Present && n.Tile == MapLand::TILE_NONE) continue;
		if (n.Height >= c.Height + 4) return true;
	}
	if (sub.Ramp == RAMP_NONE) {
		HalfCliff::BackNeighbour nb[HalfCliff::BACK_NEIGHBOURS];
		for (int k = 0; k < HalfCliff::BACK_NEIGHBOURS; ++k) {
			MapLand::Cell const n = get_cell(x + HalfCliff::BACK_DX[k], y + HalfCliff::BACK_DY[k]);
			SubShape const nsub = Sub_Of(base, n.Tile, n.SubTile);
			nb[k].Height = n.Height;
			nb[k].HalfRock = (n.Present || n.Tile != MapLand::TILE_NONE)
				&& n.Height >= c.Height + HalfCliff::LEVELS
				&& Is_Half_Cliff_Rock(base, ts, n.Tile, n.SubTile, nsub);
		}
		if (HalfCliff::Back_Row_Closed(c.Height, false, nb)) return true;
	}
	return false;
}

bool Is_Transition_Only_Set(Book const & base, LandBrush::Book const & book, int set_num, bool snow_ice)
{
	static constexpr char const * TRANS_KEYS[] = {
		"ClearToRoughLat", "ClearToSandLat", "ClearToGreenLat", "ClearToPaveLat",
		"ClearToCrystalLat", "WaterToSwampLat", "ClearToBlueMoldLat",
		"RampSmooth", "HeightBase", "MMRampBase", "SlopeSetPieces2",
	};
	for (char const * k : TRANS_KEYS) {
		if (Key_Number(base, k) == set_num) return true;
	}
	if (snow_ice && Key_Number(base, "IceShoreSet") == set_num) return true;
	for (LatFamily const & fam : book.LatFamilies) {
		if (fam.LatSet == set_num) return true;
	}
	return false;
}

// Local cell buffer covering a padded box for O(1) edits and Fixup_LAT without copying Land.
struct LocalPatchBox {
	int X0 = 0, Y0 = 0, W = 0, H = 0;
	Land const * Source = nullptr;
	std::vector<MapLand::Cell> Cells;
	std::vector<std::uint8_t> Dirty;

	void Init(Land const & land, int x0, int y0, int x1, int y1)
	{
		Source = &land;
		X0 = x0;
		Y0 = y0;
		W = std::max(0, x1 - x0 + 1);
		H = std::max(0, y1 - y0 + 1);
		Cells.assign(static_cast<std::size_t>(W * H), MapLand::Cell{});
		Dirty.assign(static_cast<std::size_t>(W * H), 0);
		for (int y = y0; y <= y1; ++y) {
			for (int x = x0; x <= x1; ++x) {
				if (MapLand::Cell const * const c = land.Get(x, y)) {
					Cells[static_cast<std::size_t>((y - Y0) * W + (x - X0))] = *c;
				}
			}
		}
	}

	bool Inside(int x, int y) const noexcept
	{
		return x >= X0 && y >= Y0 && x < X0 + W && y < Y0 + H;
	}

	MapLand::Cell Get(int x, int y) const noexcept
	{
		if (Inside(x, y)) return Cells[static_cast<std::size_t>((y - Y0) * W + (x - X0))];
		if (MapLand::Cell const * const c = Source->Get(x, y)) return *c;
		return MapLand::Cell{};
	}

	void Set(int x, int y, MapLand::Cell const & val) noexcept
	{
		if (!Inside(x, y)) return;
		std::size_t const idx = static_cast<std::size_t>((y - Y0) * W + (x - X0));
		Cells[idx] = val;
		Cells[idx].Present = true;
		Dirty[idx] = 1;
	}

	void Emit_Changes(Plan & plan) const
	{
		for (int y = Y0; y < Y0 + H; ++y) {
			for (int x = X0; x < X0 + W; ++x) {
				std::size_t const idx = static_cast<std::size_t>((y - Y0) * W + (x - X0));
				if (!Dirty[idx]) continue;
				MapLand::Cell const * const before = Source->Get(x, y);
				if (before == nullptr) continue;
				MapLand::Cell const & after = Cells[idx];
				if (!(after == *before)) {
					plan.Cells.Edits.push_back(MapLand::CellEdit{x, y, *before, after});
				}
			}
		}
	}
};

// Updates Snow IceShoreSet cells around touched ice/clear cells (map.cpp:7572-7655).
void Smooth_Snow_Ice_In_Box(Land const & land, Book const & base, LandBrush::Book const & book,
	TheatreSets const & ts, LocalStanding const & stand, LocalPatchBox & box,
	std::vector<Place> const & seeds)
{
	if (!ts.SnowIce || ts.Ice1 == nullptr || ts.IceShore == nullptr) return;
	int const clear_tile = Clear_Tile_Id(base);
	int const ice1_tile = ts.Ice1->First;
	int const shore_first = ts.IceShore->First;
	int const shore_end = shore_first + ICE_SHORE_COUNT;

	std::vector<Place> queue;
	std::vector<std::uint8_t> queued(static_cast<std::size_t>(box.W * box.H), 0);
	std::vector<std::uint8_t> promoted(static_cast<std::size_t>(box.W * box.H), 0);

	auto push = [&](int x, int y) {
		if (!land.In_Bounds(x, y) || !box.Inside(x, y)) return;
		std::size_t const idx = static_cast<std::size_t>((y - box.Y0) * box.W + (x - box.X0));
		if (!queued[idx]) {
			queued[idx] = 1;
			queue.push_back({x, y});
		}
	};

	for (Place const & s : seeds) {
		push(s.X, s.Y);
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				push(s.X + dx, s.Y + dy);
			}
		}
	}

	auto get_cell = [&](int x, int y) -> MapLand::Cell { return box.Get(x, y); };

	for (std::size_t head = 0; head < queue.size(); ++head) {
		int const x = queue[head].X;
		int const y = queue[head].Y;
		std::size_t const idx = static_cast<std::size_t>((y - box.Y0) * box.W + (x - box.X0));
		queued[idx] = 0;

		MapLand::Cell c = box.Get(x, y);
		int const old = c.Tile;
		if (old != MapLand::TILE_NONE && old != clear_tile && (old < shore_first || old >= shore_end)) {
			continue;
		}
		if (Protected_Cell_Reason(land, base, book, ts, x, y) != nullptr) continue;
		SubShape const old_sub = Sub_Of(base, old, c.SubTile);
		if (old_sub.Ramp != RAMP_NONE) continue;

		int mask = 0;
		bool same_height_ice = false;
		for (int k = 0; k < 8; ++k) {
			MapLand::Cell const nb = get_cell(x + ICE_NB_DX[k], y + ICE_NB_DY[k]);
			if (Is_Ice_Sheet_Tile(ts, nb.Tile)) {
				mask |= 1 << k;
				if (nb.Height == c.Height) same_height_ice = true;
			}
		}

		int const lut = ICE_SET_LUT[mask];
		if (lut == -1) {
			// Revert stale IceShoreSet cell to clear ground once no adjacent ice remains.
			if (old >= shore_first && old < shore_end) {
				c.Tile = clear_tile;
				c.SubTile = 0;
				box.Set(x, y, c);
			}
			continue;
		}
		if (!same_height_ice && old == clear_tile) continue;

		std::uint8_t const st_bits = stand.At(x, y);
		if (lut == -2) {
			if (promoted[idx]) continue;
			SubShape const ice_sub = Sub_Of(base, ice1_tile, 0);
			if (Check_Standing_For_Cell(st_bits, base, book, ts, old_sub, c.Height, ice1_tile, ice_sub, c.Height, false) != nullptr) {
				continue;
			}
			promoted[idx] = 1;
			c.Tile = ice1_tile;
			c.SubTile = 0;
			Apply_Tiberium_Rule(c, ice_sub);
			box.Set(x, y, c);
			for (int dy = -1; dy <= 1; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					if (dx != 0 || dy != 0) push(x + dx, y + dy);
				}
			}
		} else {
			int const target = shore_first + lut;
			if (old == target) continue;
			SubShape const shore_sub = Sub_Of(base, target, 0);
			if (Check_Standing_For_Cell(st_bits, base, book, ts, old_sub, c.Height, target, shore_sub, c.Height, false) != nullptr) {
				continue;
			}
			c.Tile = target;
			c.SubTile = 0;
			Apply_Tiberium_Rule(c, shore_sub);
			box.Set(x, y, c);
		}
	}
}

Plan Fail_Plan(std::string why, std::vector<Place> shown)
{
	Plan p;
	p.Why = std::move(why);
	p.Shown = std::move(shown);
	return p;
}

// Ground family tag used by Tile_Fill to identify matching flat ground.
struct FillTag {
	int Kind = -1;			// 0=Clear, 1=Rough, 2=Sand, 3=Green, 4=Pave, 5=Water, 6=Swamp, 7=Crystal, 8=Mold, 9=Ice, 100+fam=LATGEN, 1000+tile=exact
	int TargetChoice = -1;	// Matching GROUND choice id, or -1.

	bool operator==(FillTag const &) const = default;
};

FillTag Classify_Fill_Cell(Book const & base, LandBrush::Book const & book, TheatreSets const & ts, MapLand::Cell const & c)
{
	int const t = c.Tile;
	int const clear_tile = Clear_Tile_Id(base);
	if (t == MapLand::TILE_NONE || t == clear_tile) return {GROUND_CLEAR, GROUND_CLEAR};
	if (ts.Rough != nullptr && (t == ts.Rough->First || In_Set(ts.ClearToRough, t))) return {GROUND_ROUGH, GROUND_ROUGH};
	if (ts.Sand != nullptr && (t == ts.Sand->First || In_Set(ts.ClearToSand, t))) return {GROUND_SAND, GROUND_SAND};
	if (ts.Green != nullptr && (t == ts.Green->First || In_Set(ts.ClearToGreen, t))) return {GROUND_GREEN, GROUND_GREEN};
	if (ts.Pave != nullptr && (t == ts.Pave->First || In_Set(ts.ClearToPave, t))) return {GROUND_PAVE, GROUND_PAVE};
	if (ts.Swamp != nullptr && (In_Set(ts.Swamp, t) || In_Set(ts.WaterToSwamp, t))) return {GROUND_SWAMP, GROUND_SWAMP};
	if (ts.Crystal != nullptr && (t == ts.Crystal->First || In_Set(ts.ClearToCrystal, t))) return {GROUND_CRYSTAL, GROUND_CRYSTAL};
	if (ts.BlueMold != nullptr && (t == ts.BlueMold->First || In_Set(ts.ClearToBlueMold, t))) return {GROUND_MOLD, GROUND_MOLD};
	if (In_Set(ts.Water, t) && Sub_Of(base, t, c.SubTile).Kind == Ground::WATER) return {GROUND_WATER, GROUND_WATER};
	for (LatFamily const & fam : book.LatFamilies) {
		if (fam.Generated && fam.LatFirst >= 0 && t >= fam.LatFirst && t < fam.LatFirst + LATGEN_CASES) {
			return {GROUND_LATGEN_BASE + fam.Id, GROUND_LATGEN_BASE + fam.Id};
		}
	}
	if (ts.SnowIce && Is_Ice_Sheet_Tile(ts, t)) return {GROUND_ICE, GROUND_ICE};
	return {SET_CHOICE_BASE + t, -1};
}

} // namespace

bool Read_Ground_Meta(LandPlan::Book const & base, std::string_view control_ini, std::string_view latgen_ini, LandBrush::Book & out)
{
	IniData const ini = Parse_Ini(control_ini);
	IniSection const * const gen = ini.Find("General");
	IniSection const * const first_sec = ini.Find("TileSet0000");
	if (gen == nullptr && first_sec == nullptr) {
		return false;
	}

	out.Sets.clear();
	out.LatFamilies.clear();

	// Count contiguous theatre sets to align LATGEN appended set numbers (isotype.cpp:1116-1255, landbook.cpp:271-357).
	int next_set = 0;
	int next_tile = 0;
	while (true) {
		IniSection const * const sec = ini.Find(Set_Section_Name(next_set));
		if (sec == nullptr || !sec->Has("TilesInSet")) break;
		int const cnt = sec->Get_Int("TilesInSet", -1);
		if (cnt < 0) break;
		next_tile += cnt;
		++next_set;
	}

	struct InheritedFlags {
		bool Morphable = false;
		bool AllowBuilding = true;
		bool AllowTiberium = false;
	};
	struct AppendedFlat {
		int SetNumber = -1;
		std::string SetName;
		int OrigPlainSet = -1;
		int BaseSet = -1;
	};

	auto read_ini_flags = [&](int set_num) -> InheritedFlags {
		InheritedFlags f;
		if (IniSection const * const sec = ini.Find(Set_Section_Name(set_num))) {
			f.Morphable = sec->Get_Bool("Morphable", false);
			f.AllowBuilding = sec->Get_Bool("AllowBuilding", true);
			f.AllowTiberium = sec->Get_Bool("AllowTiberium", false);
		}
		return f;
	};

	std::unordered_map<int, InheritedFlags> latgen_flags;
	std::unordered_map<int, int> slope_set_for_plain;
	std::vector<AppendedFlat> appended_flats;

	if (!latgen_ini.empty() && !base.Theatre.empty()) {
		IniData const lg = Parse_Ini(latgen_ini);
		if (IniSection const * const tsec = lg.Find(base.Theatre)) {
			struct LgEntry {
				std::string Name;
				IniSection const * Sec = nullptr;
			};
			std::vector<LgEntry> appends;
			for (IniEntry const & e : tsec->Entries) {
				if (e.Key.empty() || e.Key[0] < '0' || e.Key[0] > '9') continue;
				IniSection const * const fsec = lg.Find(e.Value);
				if (fsec != nullptr && fsec->Get_Int("Stock", -1) < 0) {
					appends.push_back({e.Value, fsec});
				}
			}
			if (!appends.empty()) {
				int setid = next_set;
				int const wset = tsec->Get_Int("FirstSet", -1);
				int const wtile = tsec->Get_Int("FirstTile", -1);
				if ((wset >= 0 || wtile >= 0) && wset >= next_set && wtile >= next_tile) {
					setid = wset;
				}
				int ramp_set = Key_Number(base, "RampBase");
				if (ramp_set < 0 && gen != nullptr) ramp_set = gen->Get_Int("RampBase", -1);
				TileSet const * const ramp_ts = base.Set(ramp_set);

				for (LgEntry const & fam : appends) {
					bool const is_slopes = fam.Sec->Get_Bool("Slopes", false);
					int const plain_set = fam.Sec->Get_Int("Plain", -1);
					TileSet const * const plain_ts = base.Set(plain_set);
					std::string const set_name(fam.Sec->Get("SetName", fam.Name));

					if (is_slopes) {
						if (plain_ts == nullptr || plain_ts->Count <= 0 || ramp_ts == nullptr || ramp_ts->Count <= 0) continue;
						// isotype.cpp:1179: LATGEN slopes inherit RampBase flags.
						latgen_flags[setid] = read_ini_flags(ramp_set);
						slope_set_for_plain[plain_set] = setid;
						++setid;
					} else {
						int const base_set = fam.Sec->Get_Int("Base", 0);
						TileSet const * const base_ts = base.Set(base_set);
						if (plain_ts == nullptr || plain_ts->Count <= 0 || base_ts == nullptr || base_ts->Count <= 0) continue;
						// isotype.cpp:1236: flat LATGEN sets inherit PlainSet flags.
						latgen_flags[setid] = read_ini_flags(plain_set);
						appended_flats.push_back(AppendedFlat{setid, set_name, plain_set, base_set});
						++setid;
					}
				}
			}
		}
	}

	// Build SetMeta for every TileSet in base.Sets.
	out.Sets.reserve(base.Sets.size());
	for (TileSet const & ts : base.Sets) {
		SetMeta m;
		m.Number = ts.Number;
		m.HasTiles = Set_First_Existing(base, &ts) >= 0;
		if (IniSection const * const sec = ini.Find(Set_Section_Name(ts.Number))) {
			m.Morphable = sec->Get_Bool("Morphable", false);
			m.AllowBuilding = sec->Get_Bool("AllowBuilding", true);
			m.AllowTiberium = sec->Get_Bool("AllowTiberium", false);
			m.MarbleMadness = sec->Get_Int("NonMarbleMadness", -1) >= 0;
		} else {
			auto const it = latgen_flags.find(ts.Number);
			if (it != latgen_flags.end()) {
				m.Morphable = it->second.Morphable;
				m.AllowBuilding = it->second.AllowBuilding;
				m.AllowTiberium = it->second.AllowTiberium;
			}
		}
		out.Sets.push_back(m);
	}

	auto valid_slope_set = [&](int plain_set) -> int {
		auto const it = slope_set_for_plain.find(plain_set);
		if (it == slope_set_for_plain.end()) return -1;
		TileSet const * const ss = base.Set(it->second);
		return (ss != nullptr && ss->Count > 0 && Set_First_Existing(base, ss) >= 0) ? it->second : -1;
	};

	// Build stock LatFamilies from Keys.
	struct StockDef {
		char const * PlainKey;
		char const * LatKey;
		char const * BaseKey;
		char const * DefaultName;
	};
	constexpr StockDef STOCK_DEFS[] = {
		{"RoughTile",    "ClearToRoughLat",    "ClearTile", "Rough"},
		{"SandTile",     "ClearToSandLat",     "ClearTile", "Sand"},
		{"GreenTile",    "ClearToGreenLat",    "ClearTile", "Green"},
		{"PaveTile",     "ClearToPaveLat",     "ClearTile", "Pavement"},
		{"SwampTile",    "WaterToSwampLat",    "WaterSet",  "Swamp"},
		{"CrystalTile",  "ClearToCrystalLat",  "ClearTile", "Crystal"},
		{"BlueMoldTile", "ClearToBlueMoldLat", "ClearTile", "Blue mold"},
	};

	int next_fam_id = 0;
	for (StockDef const & d : STOCK_DEFS) {
		TileSet const * const plain_ts = base.Set(d.PlainKey);
		TileSet const * const lat_ts = base.Set(d.LatKey);
		if (plain_ts == nullptr || lat_ts == nullptr) continue;
		if (plain_ts->Count < 1 || lat_ts->Count < LATGEN_CASES) continue;
		if (!base.Shape(plain_ts->First).Exists() || Set_First_Existing(base, lat_ts) < 0) continue;

		std::string name = d.DefaultName;
		if (Equals_NoCase(d.PlainKey, "SandTile") && Contains_NoCase(plain_ts->Name, "rock")) {
			name = "Rock";
		} else if (Equals_NoCase(d.PlainKey, "GreenTile")
			&& (Contains_NoCase(plain_ts->Name, "grey") || Contains_NoCase(plain_ts->Name, "gray"))) {
			name = "Grey";
		}

		LatFamily fam;
		fam.Id = next_fam_id++;
		fam.Name = std::move(name);
		fam.PlainSet = plain_ts->Number;
		fam.PlainTile = plain_ts->First;
		fam.LatSet = lat_ts->Number;
		fam.LatFirst = lat_ts->First;
		fam.BaseSet = Key_Number(base, d.BaseKey);
		fam.SlopeSet = valid_slope_set(plain_ts->Number);
		fam.Morphable = out.Morphable(plain_ts->Number);
		fam.Generated = false;
		out.LatFamilies.push_back(std::move(fam));
	}

	// Append LATGEN flat families.
	for (AppendedFlat const & af : appended_flats) {
		TileSet const * const ts = base.Set(af.SetNumber);
		if (ts == nullptr || ts->Count < LATGEN_CASES || Set_First_Existing(base, ts) < 0) continue;

		LatFamily fam;
		fam.Id = next_fam_id++;
		fam.Name = Clean_LatGen_Label(af.SetName);
		fam.PlainSet = ts->Number;
		fam.PlainTile = ts->First;
		fam.LatSet = ts->Number;
		fam.LatFirst = ts->First;
		fam.BaseSet = af.BaseSet;
		fam.SlopeSet = valid_slope_set(af.OrigPlainSet);
		fam.Morphable = out.Morphable(ts->Number);
		fam.Generated = true;
		out.LatFamilies.push_back(std::move(fam));
	}

	return true;
}

std::vector<TileChoice> Tile_Choices(LandPlan::Book const & base, LandBrush::Book const & book)
{
	std::vector<TileChoice> out;
	TheatreSets const ts = TheatreSets::From(base);

	auto tile_drives = [&](int tile) -> bool {
		TileShape const & sh = base.Shape(tile);
		if (!sh.Exists()) return false;
		for (SubShape const & sub : sh.Subs) {
			if (sub.Present && Is_Unit_Passable(sub.Kind)) return true;
		}
		return false;
	};

	auto add_ground = [&](int id, std::string name, int tile, int set_num, bool drives) {
		if (tile < 0 || !base.Shape(tile).Exists()) return;
		TileChoice tc;
		tc.Card = Choice{id, std::move(name), tile, -1, drives};
		tc.Kind = TileChoiceKind::GROUND;
		tc.SetNumber = set_num;
		tc.PieceCount = 1;
		out.push_back(std::move(tc));
	};

	// 1. Ground kinds: Clear, Rough, Sand/Rock, Green/Grey, Pavement, Water, Swamp, Crystal, Blue mold, LATGEN, Snow Ice.
	if (ts.Clear != nullptr && ts.Clear->Count >= 1) {
		add_ground(GROUND_CLEAR, "Clear", ts.Clear->First, ts.Clear->Number, true);
	}

	auto add_stock_lat = [&](int id, TileSet const * plain, TileSet const * lat, char const * fallback_name) {
		if (plain == nullptr || lat == nullptr || plain->Count < 1 || lat->Count < LATGEN_CASES) return;
		if (!base.Shape(plain->First).Exists() || Set_First_Existing(base, lat) < 0) return;
		std::string name = fallback_name;
		for (LatFamily const & f : book.LatFamilies) {
			if (!f.Generated && f.PlainSet == plain->Number && f.LatSet == lat->Number) {
				name = f.Name;
				break;
			}
		}
		if (id == GROUND_SAND && name == fallback_name && Contains_NoCase(plain->Name, "rock")) name = "Rock";
		if (id == GROUND_GREEN && name == fallback_name
			&& (Contains_NoCase(plain->Name, "grey") || Contains_NoCase(plain->Name, "gray"))) name = "Grey";
		add_ground(id, std::move(name), plain->First, plain->Number, tile_drives(plain->First));
	};

	add_stock_lat(GROUND_ROUGH, ts.Rough, ts.ClearToRough, "Rough");
	add_stock_lat(GROUND_SAND, ts.Sand, ts.ClearToSand, "Sand");
	add_stock_lat(GROUND_GREEN, ts.Green, ts.ClearToGreen, "Green");
	add_stock_lat(GROUND_PAVE, ts.Pave, ts.ClearToPave, "Pavement");

	if (ts.Water != nullptr && ts.Water->Count >= 1) {
		add_ground(GROUND_WATER, "Water", ts.Water->First, ts.Water->Number, false);
	}

	add_stock_lat(GROUND_SWAMP, ts.Swamp, ts.WaterToSwamp, "Swamp");
	add_stock_lat(GROUND_CRYSTAL, ts.Crystal, ts.ClearToCrystal, "Crystal");
	add_stock_lat(GROUND_MOLD, ts.BlueMold, ts.ClearToBlueMold, "Blue mold");

	for (LatFamily const & fam : book.LatFamilies) {
		if (!fam.Generated || fam.PlainTile < 0) continue;
		add_ground(GROUND_LATGEN_BASE + fam.Id, fam.Name, fam.PlainTile, fam.PlainSet, tile_drives(fam.PlainTile));
	}

	if (ts.SnowIce && ts.Ice1 != nullptr) {
		add_ground(GROUND_ICE, "Ice", ts.Ice1->First, ts.Ice1->Number, true);
	}

	// 2. Every placeable non-Marble-Madness set with existing tiles (skipping BlackTile and transition-only sets).
	int const black_set = Key_Number(base, "BlackTile");
	for (TileSet const & set : base.Sets) {
		if (!set.Placeable) continue;
		if (set.Number == black_set) continue;
		SetMeta const * const meta = book.Meta(set.Number);
		if (meta != nullptr && (meta->MarbleMadness || !meta->HasTiles)) continue;
		if (Is_Transition_Only_Set(base, book, set.Number, ts.SnowIce)) continue;

		int const first_tile = Set_First_Existing(base, &set);
		int const piece_count = Set_Existing_Count(base, &set);
		if (first_tile < 0 || piece_count <= 0) continue;

		std::string name(Trim(set.Name));
		if (name.empty()) name = "Tile set " + std::to_string(set.Number);

		TileChoice tc;
		tc.Card = Choice{SET_CHOICE_BASE + set.Number, std::move(name), first_tile, -1, tile_drives(first_tile)};
		tc.Kind = TileChoiceKind::SET;
		tc.SetNumber = set.Number;
		tc.PieceCount = piece_count;
		out.push_back(std::move(tc));
	}

	return out;
}

int Tile_Variant(LandPlan::Book const & base, LandBrush::Book const & book, int choice, int variant, std::string * out_label)
{
	if (out_label != nullptr) out_label->clear();
	std::vector<TileChoice> const choices = Tile_Choices(base, book);
	TileChoice const * found = nullptr;
	for (TileChoice const & tc : choices) {
		if (tc.Card.Id == choice) {
			found = &tc;
			break;
		}
	}
	if (found == nullptr) return -1;

	if (found->Kind == TileChoiceKind::GROUND) {
		if (out_label != nullptr) *out_label = found->Card.Name;
		return found->Card.CardTile;
	}

	TileSet const * const set = base.Set(found->SetNumber);
	if (set == nullptr || set->First < 0 || set->Count <= 0) return -1;

	std::vector<int> existing;
	existing.reserve(static_cast<std::size_t>(set->Count));
	for (int i = 0; i < set->Count; ++i) {
		if (base.Shape(set->First + i).Exists()) {
			existing.push_back(set->First + i);
		}
	}
	if (existing.empty()) return -1;

	int const n = static_cast<int>(existing.size());
	int const idx = ((variant % n) + n) % n;
	if (out_label != nullptr) {
		if (n == 1) {
			*out_label = found->Card.Name;
		} else {
			*out_label = found->Card.Name + " " + std::to_string(idx + 1) + "/" + std::to_string(n);
		}
	}
	return existing[static_cast<std::size_t>(idx)];
}

Plan Tile_Stamp(Land const & land, LandPlan::Book const & base, LandBrush::Book const & book, int choice, Place at,
	int brush_size, int variant, std::vector<Standing> const & standing)
{
	if (!land.In_Bounds(at.X, at.Y)) {
		return Fail_Plan("Stay inside the map.", {at});
	}

	TheatreSets const ts = TheatreSets::From(base);

	// ---- SET stamp (one multi-cell piece atomically) ----
	if (choice >= SET_CHOICE_BASE) {
		int const tile = Tile_Variant(base, book, choice, variant);
		if (tile < 0) return Fail_Plan("This theatre does not have that tile.", {at});
		TileShape const & shape = base.Shape(tile);
		if (!shape.Exists()) return Fail_Plan("That tile has no shape.", {at});

		MapLand::Cell const * const anchor = land.Get(at.X, at.Y);
		if (anchor == nullptr) return Fail_Plan("Stay inside the map.", {at});
		int const base_h = anchor->Height;
		bool const multi_cell = shape.Width > 1 || shape.Height > 1;

		std::vector<Place> footprint;
		std::vector<Place> out_of_bounds;
		footprint.reserve(static_cast<std::size_t>(shape.Width * shape.Height));
		for (int sy = 0; sy < shape.Height; ++sy) {
			for (int sx = 0; sx < shape.Width; ++sx) {
				SubShape const * const sub = shape.At(sx, sy);
				if (sub == nullptr || !sub->Present) continue;
				Place const p{at.X + sx, at.Y + sy};
				footprint.push_back(p);
				if (!land.In_Bounds(p.X, p.Y)) out_of_bounds.push_back(p);
			}
		}
		if (footprint.empty()) return Fail_Plan("That tile has no shape.", {at});
		if (!out_of_bounds.empty()) return Fail_Plan("Stay inside the map.", std::move(out_of_bounds));

		int const x0 = at.X - 2;
		int const y0 = at.Y - 2;
		int const x1 = at.X + shape.Width + 1;
		int const y1 = at.Y + shape.Height + 1;
		LocalStanding stand;
		stand.Build(standing, x0, y0, x1, y1);

		LocalPatchBox box;
		box.Init(land, x0, y0, x1, y1);

		std::string first_why;
		std::vector<Place> blocked;
		bool touched_ice = false;

		for (int sy = 0; sy < shape.Height; ++sy) {
			for (int sx = 0; sx < shape.Width; ++sx) {
				SubShape const * const sub = shape.At(sx, sy);
				if (sub == nullptr || !sub->Present) continue;
				int const cx = at.X + sx;
				int const cy = at.Y + sy;
				int const target_h = std::clamp(base_h + sub->Height, 0, MAX_HEIGHT);

				if (char const * const why = Protected_Cell_Reason(land, base, book, ts, cx, cy)) {
					if (first_why.empty()) first_why = why;
					blocked.push_back({cx, cy});
					continue;
				}
				MapLand::Cell const old_c = box.Get(cx, cy);
				SubShape const old_sub = Sub_Of(base, old_c.Tile, old_c.SubTile);
				if (char const * const why = Check_Standing_For_Cell(stand.At(cx, cy), base, book, ts,
						old_sub, old_c.Height, tile, *sub, target_h, multi_cell)) {
					if (first_why.empty()) first_why = why;
					blocked.push_back({cx, cy});
					continue;
				}

				if (ts.SnowIce && (Is_Ice_Sheet_Tile(ts, old_c.Tile) || In_Set(ts.IceShore, old_c.Tile)
					|| Is_Ice_Sheet_Tile(ts, tile) || In_Set(ts.IceShore, tile))) {
					touched_ice = true;
				}

				MapLand::Cell next = old_c;
				next.Tile = tile;
				next.SubTile = static_cast<std::uint8_t>(sy * shape.Width + sx);
				next.Height = static_cast<std::int8_t>(target_h);
				Apply_Tiberium_Rule(next, *sub);
				box.Set(cx, cy, next);
			}
		}

		if (!blocked.empty()) {
			return Fail_Plan(std::move(first_why), std::move(blocked));
		}

		// Verify standing units on the footprint did not become behind-cliff closed or stranded on an unwalkable step.
		auto get_after = [&](int x, int y) -> MapLand::Cell { return box.Get(x, y); };
		auto get_before = [&](int x, int y) -> MapLand::Cell {
			MapLand::Cell const * const c = land.Get(x, y);
			return c != nullptr ? *c : MapLand::Cell{};
		};
		for (Place const & p : footprint) {
			if ((stand.At(p.X, p.Y) & STAND_UNIT) == 0) continue;
			MapLand::Cell const after_c = box.Get(p.X, p.Y);
			SubShape const after_sub = Sub_Of(base, after_c.Tile, after_c.SubTile);
			if (Is_Cell_Behind_Cliff(base, ts, get_after, p.X, p.Y)) {
				blocked.push_back(p);
				continue;
			}
			// Check whether any previously reachable neighbor became unreachable by height/ramp step.
			MapLand::Cell const before_c = get_before(p.X, p.Y);
			SubShape const before_sub = Sub_Of(base, before_c.Tile, before_c.SubTile);
			for (int d = 0; d < 4; ++d) {
				int const nx = p.X + SIDE_DX[d];
				int const ny = p.Y + SIDE_DY[d];
				if (!land.In_Bounds(nx, ny)) continue;
				MapLand::Cell const bn = get_before(nx, ny);
				SubShape const bns = Sub_Of(base, bn.Tile, bn.SubTile);
				if (!Is_Unit_Passable(bns.Kind)) continue;
				bool const was_ok = RMGRamps::Can_Reach(before_c.Height, before_sub.Ramp, bn.Height, bns.Ramp);
				MapLand::Cell const an = get_after(nx, ny);
				SubShape const ans = Sub_Of(base, an.Tile, an.SubTile);
				if (was_ok && Is_Unit_Passable(ans.Kind)
					&& !RMGRamps::Can_Reach(after_c.Height, after_sub.Ramp, an.Height, ans.Ramp)) {
					blocked.push_back(p);
					break;
				}
			}
		}
		if (!blocked.empty()) {
			return Fail_Plan("A unit is in the way.", std::move(blocked));
		}

		if (touched_ice) {
			Smooth_Snow_Ice_In_Box(land, base, book, ts, stand, box, footprint);
		}

		// Fixup_LAT on footprint + 1-cell border.
		for (int y = at.Y - 1; y <= at.Y + shape.Height; ++y) {
			for (int x = at.X - 1; x <= at.X + shape.Width; ++x) {
				if (!land.In_Bounds(x, y)) continue;
				std::int32_t fixed = 0;
				if (Compute_Fixup_LAT(base, book, ts, get_after, x, y, fixed)) {
					MapLand::Cell c = box.Get(x, y);
					c.Tile = fixed;
					c.SubTile = 0;
					box.Set(x, y, c);
				}
			}
		}

		Plan plan;
		box.Emit_Changes(plan);
		plan.Shown = std::move(footprint);
		return plan;
	}

	// ---- GROUND brush stamp ----
	ResolvedGround const g = Resolve_Ground_Choice(base, book, ts, choice);
	if (!g.Valid) return Fail_Plan("This theatre does not have that ground.", {at});

	int const size = std::max(1, brush_size);
	int const lo = -((size - 1) / 2);
	int const hi = lo + size - 1;
	bool const atomic = (size == 1);

	std::vector<Place> brush;
	brush.reserve(static_cast<std::size_t>(size * size));
	for (int dy = lo; dy <= hi; ++dy) {
		for (int dx = lo; dx <= hi; ++dx) {
			int const cx = at.X + dx;
			int const cy = at.Y + dy;
			if (land.In_Bounds(cx, cy)) brush.push_back({cx, cy});
		}
	}
	if (brush.empty()) return Fail_Plan("Stay inside the map.", {at});

	int const bx0 = at.X + lo - 3;
	int const by0 = at.Y + lo - 3;
	int const bx1 = at.X + hi + 3;
	int const by1 = at.Y + hi + 3;

	LocalStanding stand;
	stand.Build(standing, bx0, by0, bx1, by1);

	LocalPatchBox box;
	box.Init(land, bx0, by0, bx1, by1);

	int const slope_set_num = (g.Family != nullptr) ? g.Family->SlopeSet : -1;
	TileSet const * const slope_set = (slope_set_num >= 0) ? base.Set(slope_set_num) : nullptr;

	std::string first_why;
	std::vector<Place> blocked;
	std::vector<Place> painted;
	int unblocked_count = 0;
	bool touched_ice = false;

	for (Place const & p : brush) {
		if (char const * const why = Protected_Cell_Reason(land, base, book, ts, p.X, p.Y)) {
			if (first_why.empty()) first_why = why;
			blocked.push_back(p);
			continue;
		}

		MapLand::Cell const old_c = box.Get(p.X, p.Y);
		SubShape const old_sub = Sub_Of(base, old_c.Tile, old_c.SubTile);
		int const slope_ramp = Smooth_Slope_Ramp_Of(base, book, ts, old_c.Tile, old_c.SubTile);

		int new_tile = g.PlainTile;
		std::uint8_t new_sub_idx = g.IsWater ? Water_Subtile(base, g.PlainTile, p.X, p.Y) : 0;
		bool leave_intact = false;

		if (slope_ramp > 0) {
			// On RampBase/RampSmooth/SlopeSet ramps: Sand/Green swap to matching SlopeSet, Clear restores RampBase, others leave intact.
			if (slope_set != nullptr && slope_ramp - 1 < slope_set->Count
				&& base.Shape(slope_set->First + slope_ramp - 1).Exists()) {
				new_tile = slope_set->First + slope_ramp - 1;
				new_sub_idx = 0;
			} else if (g.IsClear && ts.RampBase != nullptr && slope_ramp - 1 < ts.RampBase->Count
				&& base.Shape(ts.RampBase->First + slope_ramp - 1).Exists()) {
				new_tile = ts.RampBase->First + slope_ramp - 1;
				new_sub_idx = 0;
			} else {
				leave_intact = true;
			}
		} else if (old_sub.Ramp != RAMP_NONE) {
			// Non-morphable sloped tile (e.g. water slope): leave intact if multi-cell, refuse if 1x1.
			if (atomic) {
				if (first_why.empty()) first_why = "A slope is in the way.";
				blocked.push_back(p);
				continue;
			}
			leave_intact = true;
		}

		if (leave_intact) {
			++unblocked_count;
			continue;
		}

		SubShape const new_sub = Sub_Of(base, new_tile, new_sub_idx);
		std::uint8_t const st_bits = stand.At(p.X, p.Y);
		if (char const * const why = Check_Standing_For_Cell(st_bits, base, book, ts,
				old_sub, old_c.Height, new_tile, new_sub, old_c.Height, false)) {
			if (first_why.empty()) first_why = why;
			blocked.push_back(p);
			continue;
		}
		if ((st_bits & STAND_UNIT) != 0) {
			MapLand::Cell probe = old_c;
			probe.Tile = new_tile;
			probe.SubTile = new_sub_idx;
			auto get_probe = [&](int x, int y) -> MapLand::Cell {
				return (x == p.X && y == p.Y) ? probe : box.Get(x, y);
			};
			if (Is_Cell_Behind_Cliff(base, ts, get_probe, p.X, p.Y)) {
				if (first_why.empty()) first_why = "A unit is in the way.";
				blocked.push_back(p);
				continue;
			}
		}

		if (ts.SnowIce && (g.IsIce || g.IsClear || Is_Ice_Sheet_Tile(ts, old_c.Tile) || In_Set(ts.IceShore, old_c.Tile))) {
			touched_ice = true;
		}

		MapLand::Cell next = old_c;
		next.Tile = new_tile;
		next.SubTile = new_sub_idx;
		Apply_Tiberium_Rule(next, new_sub);
		box.Set(p.X, p.Y, next);
		painted.push_back(p);
		++unblocked_count;
	}

	// Atomic 1x1 refuses on any block; multi-cell (> 1x1) skips blocked cells and refuses only when every cell is blocked.
	if (atomic && !blocked.empty()) {
		return Fail_Plan(std::move(first_why), std::move(blocked));
	}
	if (!atomic && unblocked_count == 0 && !blocked.empty()) {
		return Fail_Plan(std::move(first_why), std::move(blocked));
	}

	if (painted.empty()) {
		Plan noop;
		noop.Shown = std::move(brush);
		return noop;
	}

	if (touched_ice) {
		Smooth_Snow_Ice_In_Box(land, base, book, ts, stand, box, painted);
	}

	// Fixup_LAT on painted cells and their +-1 ring.
	auto get_after = [&](int x, int y) -> MapLand::Cell { return box.Get(x, y); };
	std::vector<std::uint8_t> lat_done(static_cast<std::size_t>(box.W * box.H), 0);
	for (Place const & p : painted) {
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				int const lx = p.X + dx;
				int const ly = p.Y + dy;
				if (!land.In_Bounds(lx, ly) || !box.Inside(lx, ly)) continue;
				std::size_t const idx = static_cast<std::size_t>((ly - box.Y0) * box.W + (lx - box.X0));
				if (lat_done[idx]) continue;
				lat_done[idx] = 1;
				std::int32_t fixed = 0;
				if (Compute_Fixup_LAT(base, book, ts, get_after, lx, ly, fixed)) {
					MapLand::Cell c = box.Get(lx, ly);
					c.Tile = fixed;
					c.SubTile = 0;
					box.Set(lx, ly, c);
				}
			}
		}
	}

	Plan plan;
	box.Emit_Changes(plan);
	plan.Shown = std::move(brush);
	return plan;
}

Plan Tile_Fill(Land const & land, LandPlan::Book const & base, LandBrush::Book const & book, int choice, Place at,
	std::vector<Standing> const & standing)
{
	if (!land.In_Bounds(at.X, at.Y)) {
		return Fail_Plan("Stay inside the map.", {at});
	}
	if (choice >= SET_CHOICE_BASE) {
		return Fail_Plan("Pick a ground type to fill.", {at});
	}

	TheatreSets const ts = TheatreSets::From(base);
	ResolvedGround const g = Resolve_Ground_Choice(base, book, ts, choice);
	if (!g.Valid) return Fail_Plan("This theatre does not have that ground.", {at});

	if (char const * const why = Protected_Cell_Reason(land, base, book, ts, at.X, at.Y)) {
		return Fail_Plan(why, {at});
	}

	MapLand::Cell const * const start_c = land.Get(at.X, at.Y);
	if (start_c == nullptr) return Fail_Plan("Stay inside the map.", {at});
	SubShape const start_sub = Sub_Of(base, start_c->Tile, start_c->SubTile);
	if (start_sub.Ramp != RAMP_NONE) {
		return Fail_Plan("Pick flat ground to fill.", {at});
	}

	int const target_height = start_c->Height;
	FillTag const source_tag = Classify_Fill_Cell(base, book, ts, *start_c);
	if (source_tag.TargetChoice == g.ChoiceId) {
		Plan empty;
		empty.Shown.push_back(at);
		return empty;
	}

	int const ext = std::max(1, land.Extent());
	std::size_t const grid_n = static_cast<std::size_t>(ext) * static_cast<std::size_t>(ext);

	// Fast O(1) standing mask over map extent (allocated only when standing is non-empty).
	std::vector<std::uint8_t> stand_mask;
	if (!standing.empty()) {
		stand_mask.assign(grid_n, STAND_NONE);
		for (Standing const & s : standing) {
			std::uint8_t const b = Classify_Standing(s.Section);
			for (Place const & p : s.Cells) {
				if (p.X >= 0 && p.Y >= 0 && p.X < ext && p.Y < ext) {
					stand_mask[static_cast<std::size_t>(p.Y) * static_cast<std::size_t>(ext) + static_cast<std::size_t>(p.X)] |= b;
				}
			}
		}
	}
	auto stand_at = [&](int x, int y) -> std::uint8_t {
		if (stand_mask.empty() || x < 0 || y < 0 || x >= ext || y >= ext) return STAND_NONE;
		return stand_mask[static_cast<std::size_t>(y) * static_cast<std::size_t>(ext) + static_cast<std::size_t>(x)];
	};

	std::vector<std::uint8_t> visited(grid_n, 0);
	std::vector<Place> filled;
	filled.reserve(1024);

	std::string block_why;
	std::vector<Place> blocked_standing;

	auto idx_of = [&](int x, int y) -> std::size_t {
		return static_cast<std::size_t>(y) * static_cast<std::size_t>(ext) + static_cast<std::size_t>(x);
	};

	visited[idx_of(at.X, at.Y)] = 1;
	filled.push_back(at);

	int min_x = at.X, max_x = at.X, min_y = at.Y, max_y = at.Y;
	bool touched_ice = ts.SnowIce && (g.IsIce || g.IsClear || source_tag.TargetChoice == GROUND_ICE);

	for (std::size_t head = 0; head < filled.size(); ++head) {
		Place const cur = filled[head];
		MapLand::Cell const * const c = land.Get(cur.X, cur.Y);
		SubShape const cur_sub = Sub_Of(base, c->Tile, c->SubTile);
		int const new_tile = g.PlainTile;
		std::uint8_t const new_sub_idx = g.IsWater ? Water_Subtile(base, g.PlainTile, cur.X, cur.Y) : 0;
		SubShape const new_sub = Sub_Of(base, new_tile, new_sub_idx);

		std::uint8_t const st_bits = stand_at(cur.X, cur.Y);
		if (char const * const why = Check_Standing_For_Cell(st_bits, base, book, ts,
				cur_sub, c->Height, new_tile, new_sub, c->Height, false)) {
			if (block_why.empty()) block_why = why;
			blocked_standing.push_back(cur);
		} else if ((st_bits & STAND_UNIT) != 0) {
			MapLand::Cell probe = *c;
			probe.Tile = new_tile;
			probe.SubTile = new_sub_idx;
			auto get_probe = [&](int x, int y) -> MapLand::Cell {
				if (x == cur.X && y == cur.Y) return probe;
				MapLand::Cell const * const lc = land.Get(x, y);
				return lc != nullptr ? *lc : MapLand::Cell{};
			};
			if (Is_Cell_Behind_Cliff(base, ts, get_probe, cur.X, cur.Y)) {
				if (block_why.empty()) block_why = "A unit is in the way.";
				blocked_standing.push_back(cur);
			}
		}

		min_x = std::min(min_x, cur.X);
		max_x = std::max(max_x, cur.X);
		min_y = std::min(min_y, cur.Y);
		max_y = std::max(max_y, cur.Y);

		for (int d = 0; d < 4; ++d) {
			int const nx = cur.X + SIDE_DX[d];
			int const ny = cur.Y + SIDE_DY[d];
			if (!land.In_Bounds(nx, ny)) continue;
			std::size_t const nidx = idx_of(nx, ny);
			if (visited[nidx]) continue;

			MapLand::Cell const * const nc = land.Get(nx, ny);
			if (nc == nullptr || nc->Height != target_height) continue;
			SubShape const nsub = Sub_Of(base, nc->Tile, nc->SubTile);
			if (nsub.Ramp != RAMP_NONE) continue;
			if (!(Classify_Fill_Cell(base, book, ts, *nc) == source_tag)) continue;
			// Walls, bridges, tunnels, roads, rail overlays act as natural region boundaries.
			if (Protected_Cell_Reason(land, base, book, ts, nx, ny) != nullptr) continue;

			visited[nidx] = 1;
			filled.push_back({nx, ny});
		}
	}

	if (!blocked_standing.empty()) {
		return Fail_Plan(std::move(block_why), std::move(blocked_standing));
	}

	// Apply filled cells in a tight local box covering [min_x-3..max_x+3, min_y-3..max_y+3].
	int const bx0 = min_x - 3;
	int const by0 = min_y - 3;
	int const bx1 = max_x + 3;
	int const by1 = max_y + 3;

	LocalPatchBox box;
	box.Init(land, bx0, by0, bx1, by1);

	for (Place const & p : filled) {
		MapLand::Cell c = box.Get(p.X, p.Y);
		c.Tile = g.PlainTile;
		c.SubTile = g.IsWater ? Water_Subtile(base, g.PlainTile, p.X, p.Y) : 0;
		SubShape const sub = Sub_Of(base, c.Tile, c.SubTile);
		Apply_Tiberium_Rule(c, sub);
		box.Set(p.X, p.Y, c);
	}

	if (touched_ice) {
		LocalStanding local_stand;
		local_stand.Build(standing, bx0, by0, bx1, by1);
		Smooth_Snow_Ice_In_Box(land, base, book, ts, local_stand, box, filled);
	}

	// Collect boundary + filled cells for Fixup_LAT (only touches filled cells and their 4-neighbors).
	std::vector<std::uint8_t> lat_mark(static_cast<std::size_t>(box.W * box.H), 0);
	std::vector<Place> lat_cells;
	lat_cells.reserve(filled.size() + 256);
	auto mark_lat = [&](int x, int y) {
		if (!land.In_Bounds(x, y) || !box.Inside(x, y)) return;
		std::size_t const i = static_cast<std::size_t>((y - box.Y0) * box.W + (x - box.X0));
		if (!lat_mark[i]) {
			lat_mark[i] = 1;
			lat_cells.push_back({x, y});
		}
	};
	for (Place const & p : filled) {
		mark_lat(p.X, p.Y);
		for (int d = 0; d < 4; ++d) mark_lat(p.X + SIDE_DX[d], p.Y + SIDE_DY[d]);
	}

	auto get_after = [&](int x, int y) -> MapLand::Cell { return box.Get(x, y); };
	for (Place const & p : lat_cells) {
		std::int32_t fixed = 0;
		if (Compute_Fixup_LAT(base, book, ts, get_after, p.X, p.Y, fixed)) {
			MapLand::Cell c = box.Get(p.X, p.Y);
			c.Tile = fixed;
			c.SubTile = 0;
			box.Set(p.X, p.Y, c);
		}
	}

	Plan plan;
	box.Emit_Changes(plan);
	plan.Shown = std::move(filled);
	return plan;
}

}
