// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "landbook.h"
#include "landbrush.h"
#include "landplan.h"
#include "mapland.h"
#include "maptext.h"

#include "halfcliff.h"
#include "isotype.hh"
#include "overlay.hh"
#include "ramp.hh"
#include "rampcorners.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <string_view>
#include <vector>

using namespace LandBrush;
namespace fs = std::filesystem;

namespace {

int Failed = 0;

void Check(bool ok, char const * msg)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++Failed;
	}
}

void Check_Fmt(bool ok, std::string const & msg)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL: %s\n", msg.c_str());
		++Failed;
	}
}

// ---------------------------------------------------------------------------
// Minimal JSON loader for shapes_<THEATRE>.json and keys_<THEATRE>.json
// ---------------------------------------------------------------------------

struct JsonCursor {
	std::string_view S;
	std::size_t P = 0;

	void Skip_Ws()
	{
		while (P < S.size() && static_cast<unsigned char>(S[P]) <= 32) ++P;
	}
	bool Consume(char ch)
	{
		Skip_Ws();
		if (P < S.size() && S[P] == ch) { ++P; return true; }
		return false;
	}
	bool Read_String(std::string & out)
	{
		Skip_Ws();
		if (P >= S.size() || S[P] != '"') return false;
		++P;
		out.clear();
		while (P < S.size() && S[P] != '"') {
			if (S[P] == '\\' && P + 1 < S.size()) {
				++P;
				out.push_back(S[P++]);
			} else {
				out.push_back(S[P++]);
			}
		}
		if (P >= S.size() || S[P] != '"') return false;
		++P;
		return true;
	}
	bool Read_Int(int & out)
	{
		Skip_Ws();
		bool neg = false;
		if (P < S.size() && S[P] == '-') { neg = true; ++P; }
		if (P >= S.size() || S[P] < '0' || S[P] > '9') return false;
		int v = 0;
		while (P < S.size() && S[P] >= '0' && S[P] <= '9') v = v * 10 + (S[P++] - '0');
		out = neg ? -v : v;
		return true;
	}
	bool Read_Bool(bool & out)
	{
		Skip_Ws();
		if (S.substr(P, 4) == "true") { P += 4; out = true; return true; }
		if (S.substr(P, 5) == "false") { P += 5; out = false; return true; }
		return false;
	}
};

Ground Ground_From_Name(std::string_view n)
{
	if (n == "CLEAR") return Ground::CLEAR;
	if (n == "ROUGH") return Ground::ROUGH;
	if (n == "ROAD") return Ground::ROAD;
	if (n == "WATER") return Ground::WATER;
	if (n == "BEACH") return Ground::BEACH;
	if (n == "ROCK") return Ground::ROCK;
	if (n == "TUNNEL") return Ground::TUNNEL;
	if (n == "RAIL") return Ground::RAIL;
	if (n == "ICE") return Ground::ICE;
	if (n == "WEEDS") return Ground::WEEDS;
	return Ground::CLEAR;
}

std::string Read_Text_File(fs::path const & p)
{
	std::ifstream f(p, std::ios::binary);
	if (!f.is_open()) return {};
	return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

bool Load_Base_From_Json(fs::path const & dir, std::string const & theatre, LandPlan::Book & out)
{
	std::string const shapes_txt = Read_Text_File(dir / ("shapes_" + theatre + ".json"));
	std::string const keys_txt = Read_Text_File(dir / ("keys_" + theatre + ".json"));
	if (shapes_txt.empty() || keys_txt.empty()) return false;

	out = LandPlan::Book{};
	out.Theatre = theatre;

	{
		JsonCursor c{keys_txt, 0};
		if (!c.Consume('{')) return false;
		while (!c.Consume('}')) {
			std::string k;
			int v = 0;
			if (!c.Read_String(k) || !c.Consume(':') || !c.Read_Int(v)) return false;
			out.Keys[k] = v;
			c.Consume(',');
		}
	}

	{
		JsonCursor c{shapes_txt, 0};
		if (!c.Consume('{')) return false;
		while (!c.Consume('}')) {
			std::string top_key;
			if (!c.Read_String(top_key) || !c.Consume(':')) return false;
			if (top_key == "theatre") {
				std::string t;
				if (!c.Read_String(t)) return false;
				out.Theatre = t;
			} else if (top_key == "sets") {
				if (!c.Consume('[')) return false;
				while (!c.Consume(']')) {
					if (!c.Consume('{')) return false;
					LandPlan::TileSet ts;
					while (!c.Consume('}')) {
						std::string k;
						if (!c.Read_String(k) || !c.Consume(':')) return false;
						if (k == "number") c.Read_Int(ts.Number);
						else if (k == "name") c.Read_String(ts.Name);
						else if (k == "first") c.Read_Int(ts.First);
						else if (k == "count") c.Read_Int(ts.Count);
						else if (k == "placeable") c.Read_Bool(ts.Placeable);
						c.Consume(',');
					}
					out.Sets.push_back(std::move(ts));
					c.Consume(',');
				}
			} else if (top_key == "tiles") {
				if (!c.Consume('[')) return false;
				while (!c.Consume(']')) {
					if (!c.Consume('{')) return false;
					int tid = -1;
					LandPlan::TileShape shape;
					while (!c.Consume('}')) {
						std::string k;
						if (!c.Read_String(k) || !c.Consume(':')) return false;
						if (k == "tile") c.Read_Int(tid);
						else if (k == "width") c.Read_Int(shape.Width);
						else if (k == "height") c.Read_Int(shape.Height);
						else if (k == "subs") {
							if (!c.Consume('[')) return false;
							while (!c.Consume(']')) {
								if (!c.Consume('{')) return false;
								LandPlan::SubShape sub;
								while (!c.Consume('}')) {
									std::string sk;
									if (!c.Read_String(sk) || !c.Consume(':')) return false;
									if (sk == "present") c.Read_Bool(sub.Present);
									else if (sk == "height") c.Read_Int(sub.Height);
									else if (sk == "kind") {
										std::string gn;
										c.Read_String(gn);
										sub.Kind = Ground_From_Name(gn);
									} else if (sk == "ramp") c.Read_Int(sub.Ramp);
									c.Consume(',');
								}
								shape.Subs.push_back(sub);
								c.Consume(',');
							}
						}
						c.Consume(',');
					}
					if (tid >= 0) {
						if (static_cast<std::size_t>(tid) >= out.Shapes.size()) {
							out.Shapes.resize(static_cast<std::size_t>(tid) + 1);
						}
						out.Shapes[static_cast<std::size_t>(tid)] = std::move(shape);
					}
					c.Consume(',');
				}
			}
			c.Consume(',');
		}
	}
	return true;
}

int Find_Ground_Choice(std::vector<TileChoice> const & choices, std::string_view name)
{
	for (TileChoice const & c : choices) {
		if (c.Kind == TileChoiceKind::GROUND && c.Card.Name == name) return c.Card.Id;
	}
	return -1;
}

int Find_Set_Choice(std::vector<TileChoice> const & choices, int set_num)
{
	for (TileChoice const & c : choices) {
		if (c.Kind == TileChoiceKind::SET && c.SetNumber == set_num) return c.Card.Id;
	}
	return -1;
}

// ---------------------------------------------------------------------------
// Synthetic theatre builder (runs even when external game files are absent)
// ---------------------------------------------------------------------------

LandPlan::TileShape Make_Box(int w, int h, Ground kind, int height = 0, int ramp = 0)
{
	LandPlan::TileShape ts;
	ts.Width = w;
	ts.Height = h;
	ts.Subs.assign(static_cast<std::size_t>(w * h), LandPlan::SubShape{true, height, kind, ramp});
	return ts;
}

void Ensure_Shapes(LandPlan::Book & b, int n)
{
	if (static_cast<int>(b.Shapes.size()) < n) b.Shapes.resize(static_cast<std::size_t>(n));
}

void Add_Synth_Set(LandPlan::Book & b, int num, std::string name, int first, int count, bool placeable, char const * key = nullptr)
{
	b.Sets.push_back(LandPlan::TileSet{num, std::move(name), first, count, placeable});
	if (key != nullptr) b.Keys[key] = num;
	Ensure_Shapes(b, first + count);
}

void Build_Synthetic_Temperate(LandPlan::Book & base, Book & brush)
{
	base = LandPlan::Book{};
	base.Theatre = "TEMPERATE";

	Add_Synth_Set(base, 0, "Clear", 0, 1, true, "ClearTile");
	base.Shapes[0] = Make_Box(1, 1, Ground::CLEAR);

	Add_Synth_Set(base, 6, "Blank", 12, 1, false, "BlackTile");
	base.Shapes[12] = Make_Box(1, 1, Ground::ROUGH);

	Add_Synth_Set(base, 7, "MM Ramps", 13, 20, true, "MMRampBase");
	// Intentionally no shapes (empty MM set).

	Add_Synth_Set(base, 9, "Ice Ramps", 40, 20, true, "RampBase");
	for (int r = 1; r <= 20; ++r) base.Shapes[static_cast<std::size_t>(40 + r - 1)] = Make_Box(1, 1, Ground::CLEAR, 0, r);

	Add_Synth_Set(base, 10, "Cliff Set", 60, 40, true, "CliffSet");
	for (int i = 0; i < 40; ++i) base.Shapes[static_cast<std::size_t>(60 + i)] = Make_Box(1, 1, Ground::ROCK, 4, 0);

	Add_Synth_Set(base, 12, "Shore Pieces", 108, 42, true, "ShorePieces");
	for (int i = 0; i < 42; ++i) base.Shapes[static_cast<std::size_t>(108 + i)] = Make_Box(1, 1, Ground::BEACH, 0, 0);

	Add_Synth_Set(base, 13, "Rough LAT tile", 150, 1, true, "RoughTile");
	base.Shapes[150] = Make_Box(1, 1, Ground::ROUGH);

	Add_Synth_Set(base, 14, "Clear/Rough LAT", 151, 16, false, "ClearToRoughLat");
	for (int i = 0; i < 16; ++i) base.Shapes[static_cast<std::size_t>(151 + i)] = Make_Box(1, 1, Ground::ROUGH);

	Add_Synth_Set(base, 19, "Bridges", 296, 16, true, "BridgeSet");
	for (int i = 0; i < 16; ++i) base.Shapes[static_cast<std::size_t>(296 + i)] = Make_Box(1, 1, Ground::ROAD, 4, 0);

	Add_Synth_Set(base, 20, "Paved Roads", 312, 15, true, "PavedRoads");
	for (int i = 0; i < 15; ++i) base.Shapes[static_cast<std::size_t>(312 + i)] = Make_Box(1, 1, Ground::ROAD, 0, 0);

	Add_Synth_Set(base, 21, "Water", 333, 14, true, "WaterSet");
	for (int i = 0; i < 6; ++i) base.Shapes[static_cast<std::size_t>(333 + i)] = Make_Box(2, 2, Ground::WATER, 0, 0);
	for (int i = 8; i < 13; ++i) base.Shapes[static_cast<std::size_t>(333 + i)] = Make_Box(1, 1, Ground::WATER, 0, 0);

	Add_Synth_Set(base, 33, "Sand", 535, 1, true, "SandTile");
	base.Shapes[535] = Make_Box(1, 1, Ground::ROUGH);

	Add_Synth_Set(base, 34, "Sand/Clear LAT", 536, 16, false, "ClearToSandLat");
	for (int i = 0; i < 16; ++i) base.Shapes[static_cast<std::size_t>(536 + i)] = Make_Box(1, 1, Ground::ROUGH);

	Add_Synth_Set(base, 38, "Pavement", 582, 14, true, "MiscPaveTile");
	for (int i = 0; i < 14; ++i) base.Shapes[static_cast<std::size_t>(582 + i)] = Make_Box(1, 1, Ground::ROAD);

	Add_Synth_Set(base, 39, "Pavement/Clear LAT", 596, 16, false, "ClearToPaveLat");
	for (int i = 0; i < 16; ++i) base.Shapes[static_cast<std::size_t>(596 + i)] = Make_Box(1, 1, Ground::ROAD);

	Add_Synth_Set(base, 40, "Paved road bits", 612, 14, true, "Medians");
	for (int i = 0; i < 14; ++i) base.Shapes[static_cast<std::size_t>(612 + i)] = Make_Box(1, 1, Ground::ROAD);

	Add_Synth_Set(base, 41, "Green", 626, 1, true, "GreenTile");
	base.Shapes[626] = Make_Box(1, 1, Ground::ROUGH);

	Add_Synth_Set(base, 42, "Green/Clear LAT", 627, 16, false, "ClearToGreenLat");
	for (int i = 0; i < 16; ++i) base.Shapes[static_cast<std::size_t>(627 + i)] = Make_Box(1, 1, Ground::ROUGH);

	Add_Synth_Set(base, 43, "Ramp edge fixup", 643, 12, true, "RampSmooth");
	for (int i = 0; i < 12; ++i) base.Shapes[static_cast<std::size_t>(643 + i)] = Make_Box(1, 1, Ground::CLEAR, 0, (i / 3) + 1);

	Add_Synth_Set(base, 46, "Pavement (Use for LAT)", 671, 1, true, "PaveTile");
	base.Shapes[671] = Make_Box(1, 1, Ground::ROAD);

	Add_Synth_Set(base, 53, "Tunnel Floor", 707, 4, true, "Tunnels");
	for (int i = 0; i < 4; ++i) base.Shapes[static_cast<std::size_t>(707 + i)] = Make_Box(1, 1, Ground::TUNNEL);

	Add_Synth_Set(base, 74, "Crystal LAT tile", 960, 1, true, "CrystalTile");
	base.Shapes[960] = Make_Box(1, 1, Ground::ROUGH);

	Add_Synth_Set(base, 75, "Clear Crystal LAT", 961, 16, false, "ClearToCrystalLat");
	for (int i = 0; i < 16; ++i) base.Shapes[static_cast<std::size_t>(961 + i)] = Make_Box(1, 1, Ground::ROUGH);

	Add_Synth_Set(base, 76, "Swampy", 977, 9, true, "SwampTile");
	base.Shapes[977] = Make_Box(1, 1, Ground::WATER);
	for (int i = 1; i < 9; ++i) base.Shapes[static_cast<std::size_t>(977 + i)] = Make_Box(1, 1, Ground::WATER);

	Add_Synth_Set(base, 77, "Swampy LAT", 986, 16, false, "WaterToSwampLat");
	for (int i = 0; i < 16; ++i) base.Shapes[static_cast<std::size_t>(986 + i)] = Make_Box(1, 1, Ground::WATER);

	Add_Synth_Set(base, 78, "Blue Mold", 1002, 1, true, "BlueMoldTile");
	base.Shapes[1002] = Make_Box(1, 1, Ground::ROCK);

	Add_Synth_Set(base, 79, "Blue Mold LAT", 1003, 16, false, "ClearToBlueMoldLat");
	for (int i = 0; i < 16; ++i) base.Shapes[static_cast<std::size_t>(1003 + i)] = Make_Box(1, 1, Ground::ROCK);

	Add_Synth_Set(base, 80, "Crystal Cliff", 1019, 6, true, "CrystalCliff");
	for (int i = 0; i < 6; ++i) base.Shapes[static_cast<std::size_t>(1019 + i)] = Make_Box(2, 2, Ground::ROCK, 4, 0);

	// Sparse set test: 5 slots, only slots 1 and 3 exist.
	Add_Synth_Set(base, 81, "Sparse Props", 1025, 5, true);
	base.Shapes[1026] = Make_Box(2, 2, Ground::CLEAR, 0, 0);
	base.Shapes[1026].Subs[0].Height = 2;
	base.Shapes[1026].Subs[1].Present = false;
	base.Shapes[1028] = Make_Box(1, 1, Ground::CLEAR, 1, 0);

	// LATGEN appended sets: 87 Sand/Green, 88 SandSlopes, 89 GreenSlopes.
	Add_Synth_Set(base, 87, "Sand/Green LAT", 1050, 16, true);
	for (int i = 0; i < 16; ++i) base.Shapes[static_cast<std::size_t>(1050 + i)] = Make_Box(1, 1, Ground::ROUGH);

	Add_Synth_Set(base, 88, "Sand Slopes", 1066, 20, true);
	for (int r = 1; r <= 20; ++r) base.Shapes[static_cast<std::size_t>(1066 + r - 1)] = Make_Box(1, 1, Ground::ROUGH, 0, r);

	Add_Synth_Set(base, 89, "Green Slopes", 1086, 20, true);
	for (int r = 1; r <= 20; ++r) base.Shapes[static_cast<std::size_t>(1086 + r - 1)] = Make_Box(1, 1, Ground::ROUGH, 0, r);

	// Half cliff set at fixed tile 1300.
	Add_Synth_Set(base, HalfCliff::CLIFF_SET, "Half Cliff Set", HalfCliff::CLIFF_FIRST_TILE, HalfCliff::CLIFF_TILES, true, "HalfCliffSet");
	for (int i = 0; i < HalfCliff::CLIFF_TILES; ++i) {
		base.Shapes[static_cast<std::size_t>(HalfCliff::CLIFF_FIRST_TILE + i)] = Make_Box(1, 1, Ground::ROCK, 2, 0);
	}

	// Walk paths (200..204) for Fixup_LAT walk-path testing.
	int const wp_rough = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_PATH_ROUGH].FirstTile;
	Add_Synth_Set(base, HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_PATH_ROUGH].Set, "Walk Paths Rough", wp_rough, 4, true);
	for (int i = 0; i < 4; ++i) base.Shapes[static_cast<std::size_t>(wp_rough + i)] = Make_Box(1, 1, Ground::ROUGH);

	char const * const synth_ini = R"(
[General]
RampBase=9
ClearTile=0
[TileSet0000]
TilesInSet=1
Morphable=true
AllowTiberium=true
[TileSet0007]
TilesInSet=20
NonMarbleMadness=9
[TileSet0009]
TilesInSet=20
Morphable=true
AllowTiberium=true
[TileSet0010]
TilesInSet=40
Morphable=false
[TileSet0013]
TilesInSet=1
Morphable=true
AllowTiberium=true
[TileSet0014]
TilesInSet=16
Morphable=true
[TileSet0033]
TilesInSet=1
Morphable=true
AllowTiberium=true
[TileSet0034]
TilesInSet=16
Morphable=true
[TileSet0041]
TilesInSet=1
Morphable=true
AllowTiberium=true
[TileSet0042]
TilesInSet=16
Morphable=true
[TileSet0043]
TilesInSet=12
Morphable=true
[TileSet0046]
TilesInSet=1
Morphable=no
AllowBuilding=true
[TileSet0081]
TilesInSet=5
Morphable=false
)";
	char const * const synth_latgen = R"(
[TEMPERATE]
FirstSet=87
FirstTile=1050
1=SandGreen
2=SandSlopes
3=GreenSlopes
[SandGreen]
SetName=Sand/Green LAT
Plain=33
Base=41
[SandSlopes]
SetName=Sand Slopes
Plain=33
Slopes=yes
[GreenSlopes]
SetName=Green Slopes
Plain=41
Slopes=yes
)";

	// Verify Read_Ground_Meta preserves pre-populated Cliffs and Shores in Book.
	{
		Book keep;
		keep.Cliffs.push_back(CliffPiece{60, 10, 0});
		keep.Shores.push_back(ShorePiece{108, 12, 0});
		Check(Read_Ground_Meta(base, synth_ini, synth_latgen, keep), "Read_Ground_Meta preserves Cliffs/Shores");
		Check(keep.Cliffs.size() == 1 && keep.Shores.size() == 1, "Cliffs/Shores untouched by Read_Ground_Meta");
	}
	Check(Read_Ground_Meta(base, synth_ini, synth_latgen, brush), "synthetic Read_Ground_Meta succeeds");
}

// ---------------------------------------------------------------------------
// Core unit tests (synthetic book)
// ---------------------------------------------------------------------------

void Test_Synthetic_Tiles_And_Lat()
{
	LandPlan::Book base;
	Book brush;
	Build_Synthetic_Temperate(base, brush);

	// Verify Read_Ground_Meta did not break LATGEN inheritance.
	Check(brush.Morphable(0), "Clear morphable");
	Check(brush.Morphable(9), "RampBase morphable");
	Check(brush.Morphable(87), "LATGEN Sand/Green inherits PlainSet Morphable");
	Check(brush.Morphable(88), "LATGEN SandSlopes inherits RampBase Morphable");
	Check(brush.Morphable(89), "LATGEN GreenSlopes inherits RampBase Morphable");
	Check(!brush.Morphable(46), "PaveTile not morphable");
	Check(brush.Meta(7) && brush.Meta(7)->MarbleMadness && !brush.Meta(7)->HasTiles, "MM set flagged");

	// Verify Tile_Choices filtering and sparse Tile_Variant.
	auto const choices = Tile_Choices(base, brush);
	int const c_clear = Find_Ground_Choice(choices, "Clear");
	int const c_rough = Find_Ground_Choice(choices, "Rough");
	int const c_sand = Find_Ground_Choice(choices, "Sand");
	int const c_green = Find_Ground_Choice(choices, "Green");
	int const c_pave = Find_Ground_Choice(choices, "Pavement");
	int const c_water = Find_Ground_Choice(choices, "Water");
	int const c_swamp = Find_Ground_Choice(choices, "Swamp");
	int const c_crystal = Find_Ground_Choice(choices, "Crystal");
	int const c_mold = Find_Ground_Choice(choices, "Blue mold");
	int const c_sg = Find_Ground_Choice(choices, "Sand/Green");
	Check(c_clear >= 0 && c_rough >= 0 && c_sand >= 0 && c_green >= 0 && c_pave >= 0
		&& c_water >= 0 && c_swamp >= 0 && c_crystal >= 0 && c_mold >= 0 && c_sg >= 0,
		"all ground kinds present in synthetic TEMPERATE");
	Check(Find_Ground_Choice(choices, "Ice") < 0, "no Ice in TEMPERATE");
	Check(Find_Set_Choice(choices, 6) < 0, "BlackTile skipped");
	Check(Find_Set_Choice(choices, 7) < 0, "MM set skipped");
	Check(Find_Set_Choice(choices, 14) < 0, "ClearToRoughLat skipped");
	Check(Find_Set_Choice(choices, 43) < 0, "RampSmooth skipped");
	Check(Find_Set_Choice(choices, 87) < 0, "LATGEN Sand/Green transition set skipped from SET cards");

	int const c_sparse = Find_Set_Choice(choices, 81);
	Check(c_sparse >= 0, "sparse prop set present");
	std::string label;
	Check(Tile_Variant(base, brush, c_sparse, 0, &label) == 1026 && label == "Sparse Props 1/2", "sparse variant 0 skips empty slot 0");
	Check(Tile_Variant(base, brush, c_sparse, 1, &label) == 1028 && label == "Sparse Props 2/2", "sparse variant 1 skips empty slot 2");
	Check(Tile_Variant(base, brush, c_sparse, 2) == 1026, "sparse variant wraps +");
	Check(Tile_Variant(base, brush, c_sparse, -1) == 1028, "sparse variant wraps -");

	// Brush sizes 1, 2, 3, 5, 7 with Fixup_LAT.
	for (int const sz : BRUSH_SIZES) {
		Land land;
		land.Create(40, 40, "TEMPERATE", 0, 0);
		Plan const p = Tile_Stamp(land, base, brush, c_rough, {40, 40}, sz);
		Check_Fmt(p.Can() && static_cast<int>(p.Cells.Size()) == sz * sz,
			"Rough stamp brush_size=" + std::to_string(sz));
		Check(land.Apply(p.Cells), "apply rough brush");
		if (sz == 1) {
			// Isolated 1x1 rough has all 4 sides clear -> offset 15 -> 151 + 15 = 166.
			Check(land.Get(40, 40)->Tile == 151 + 15, "1x1 Rough gets LAT offset 15");
		} else if (sz >= 3) {
			// Center surrounded on all 4 sides -> plain RoughTile (150).
			Check(land.Get(40, 40)->Tile == 150, "center of >=3x3 Rough is plain RoughTile");
		}
	}

	// Fixup_LAT special rules: WalkPath untouched + counted by Rough, PavedRoads/Medians/MiscPave counted by Pave, CrystalCliff subtiles, LATGEN Joins.
	{
		Land land;
		land.Create(40, 40, "TEMPERATE", 0, 0);
		int const wp_tile = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_PATH_ROUGH].FirstTile;
		land.Get(40, 39)->Tile = wp_tile;	// North of (40,40) is Rough WalkPath
		Plan const p = Tile_Stamp(land, base, brush, c_rough, {40, 40}, 1);
		Check(p.Can() && land.Apply(p.Cells), "Rough next to Rough WalkPath");
		// North matches (bit 0 = 0), E/S/W mismatch (bits 1,2,3 = 14) -> 151 + 14.
		Check(land.Get(40, 40)->Tile == 151 + 14, "Rough counts Rough WalkPath as Rough");
		Check(land.Get(40, 39)->Tile == wp_tile, "WalkPath never overwritten by Fixup_LAT");
	}
	{
		Land land;
		land.Create(40, 40, "TEMPERATE", 0, 0);
		land.Get(40, 39)->Tile = 312;		// PavedRoads + 0 (N)
		land.Get(41, 40)->Tile = 582 + 5;	// MiscPaveTile + 5 (E)
		land.Get(40, 41)->Tile = 612 + 3;	// Medians + 3 (S)
		Plan const p = Tile_Stamp(land, base, brush, c_pave, {40, 40}, 1);
		Check(p.Can() && land.Apply(p.Cells), "Pavement next to road/miscpave/median");
		// Only W mismatches (bit 3 = 8) -> 596 + 8.
		Check(land.Get(40, 40)->Tile == 596 + 8, "Pave counts PavedRoads, MiscPave, Medians");
	}
	{
		Land land;
		land.Create(40, 40, "TEMPERATE", 0, 0);
		land.Get(40, 39)->Tile = 1019;		// CrystalCliff + 0, subtile 1 (< 2 -> counts as Crystal!)
		land.Get(40, 39)->SubTile = 1;
		land.Get(41, 40)->Tile = 1019;		// CrystalCliff + 0, subtile 2 (>= 2 -> NOT crystal!)
		land.Get(41, 40)->SubTile = 2;
		Plan const p = Tile_Stamp(land, base, brush, c_crystal, {40, 40}, 1);
		Check(p.Can() && land.Apply(p.Cells), "Crystal next to CrystalCliff");
		// N matches, E/S/W mismatch -> offset 14 -> 961 + 14.
		Check(land.Get(40, 40)->Tile == 961 + 14, "Crystal checks CrystalCliff subtiles");
	}
	{
		// LATGEN Sand/Green Joins + Same_Ground + RampBase -> SandSlopes -> Clear restore.
		Land land;
		land.Create(40, 40, "TEMPERATE", 0, 0);
		Check(land.Apply(Tile_Stamp(land, base, brush, c_green, {40, 40}, 3).Cells), "paint 3x3 Green");
		Check(land.Apply(Tile_Stamp(land, base, brush, c_sg, {40, 40}, 1).Cells), "paint 1x1 Sand/Green in middle of Green");
		// Center (40,40) is Sand/Green surrounded by Green (all 4 mismatch Sand -> offset 15 -> 1050 + 15).
		Check(land.Get(40, 40)->Tile == 1050 + 15, "Sand/Green transitions against Green");
		// Adjacent Green (40,39) sees Sand/Green as Green via LatGen_Joins (so its S edge stays joined, only N mismatch -> offset 1).
		Check(land.Get(40, 39)->Tile == 627 + 1, "Green joins Sand/Green via LatGen_Joins");

		// RampBase slope swapping: Sand -> SandSlopes, Rough leaves intact, Clear restores RampBase (+ RampSmooth).
		land.Get(45, 45)->Tile = 40;		// RampBase[0] = RAMP_WEST
		Plan const p_rough_ramp = Tile_Stamp(land, base, brush, c_rough, {45, 45}, 1);
		Check(p_rough_ramp.Can() && p_rough_ramp.Cells.Empty(), "Rough leaves RampBase intact");
		Plan const p_sand_ramp = Tile_Stamp(land, base, brush, c_sand, {45, 45}, 1);
		Check(p_sand_ramp.Can() && land.Apply(p_sand_ramp.Cells), "Sand swaps RampBase to SandSlopes");
		Check(land.Get(45, 45)->Tile == 1066, "RampBase[0] swapped to SandSlopes[0]");
		Plan const p_clear_ramp = Tile_Stamp(land, base, brush, c_clear, {45, 45}, 1);
		Check(p_clear_ramp.Can() && land.Apply(p_clear_ramp.Cells), "Clear restores RampBase from SandSlopes");
		// Isolated RAMP_WEST with flat W and E neighbors -> Fixup_LAT smooths to RampSmooth[2] (offset 3 - 1 = 2 -> 645).
		Check(land.Get(45, 45)->Tile == 643 + 2, "Restored RampBase smoothed by RampSmooth Fixup_LAT");
	}

	// SET multi-cell stamp at base_height + sub.Height clamped to 0..MAX_HEIGHT.
	{
		Land land;
		land.Create(40, 40, "TEMPERATE", 0, 11);
		Plan const p = Tile_Stamp(land, base, brush, c_sparse, {40, 40}, 1, 0);
		Check(p.Can() && land.Apply(p.Cells), "SET multi-cell piece stamps cleanly");
		// Sub (0,0) has sub.Height=2 -> 11+2 clamped to MAX_HEIGHT=12; sub (1,0) is hole (untouched!).
		Check(land.Get(40, 40)->Tile == 1026 && land.Get(40, 40)->SubTile == 0 && land.Get(40, 40)->Height == MAX_HEIGHT,
			"SET sub(0,0) height clamped to MAX_HEIGHT");
		Check(land.Get(41, 40)->Tile == 0 && land.Get(41, 40)->Height == 11, "SET hole sub(1,0) left untouched");
		Check(land.Get(40, 41)->Tile == 1026 && land.Get(40, 41)->SubTile == 2 && land.Get(40, 41)->Height == 11,
			"SET sub(0,1) stamped at base_height");
	}

	// Tile_Fill: 4-connected BFS bounded by wall/height/different ground, with boundary Fixup_LAT.
	{
		Land land;
		land.Create(40, 40, "TEMPERATE", 0, 0);
		// Enclose a 3x3 courtyard (39..41, 39..41) with walls.
		for (int x = 38; x <= 42; ++x) {
			land.Get(x, 38)->Overlay = OVERLAY_BRICK_WALL;
			land.Get(x, 42)->Overlay = OVERLAY_BRICK_WALL;
		}
		for (int y = 38; y <= 42; ++y) {
			land.Get(38, y)->Overlay = OVERLAY_BRICK_WALL;
			land.Get(42, y)->Overlay = OVERLAY_BRICK_WALL;
		}
		Plan const fill = Tile_Fill(land, base, brush, c_sand, {40, 40});
		Check(fill.Can() && fill.Cells.Size() == 9, "Tile_Fill fills exact 3x3 walled courtyard");
		Check(land.Apply(fill.Cells), "apply Tile_Fill");
		Check(land.Get(40, 40)->Tile == 535, "Tile_Fill center is plain SandTile");
		Check(land.Get(39, 39)->Tile == 536 + (1 | 8), "Tile_Fill NW corner has N+W transition");
		Check(land.Get(38, 40)->Tile == 0 && land.Get(38, 40)->Overlay == OVERLAY_BRICK_WALL, "Wall boundary untouched");
		// Clicking directly on wall refuses.
		Plan const wall_fill = Tile_Fill(land, base, brush, c_sand, {38, 40});
		Check(!wall_fill.Can() && wall_fill.Why == "A wall is in the way.", "Tile_Fill directly on wall refuses");
	}
}

void Test_Synthetic_Height_And_Standing()
{
	LandPlan::Book base;
	Book brush;
	Build_Synthetic_Temperate(base, brush);
	auto const choices = Tile_Choices(base, brush);
	int const c_clear = Find_Ground_Choice(choices, "Clear");
	int const c_rough = Find_Ground_Choice(choices, "Rough");
	int const c_sand = Find_Ground_Choice(choices, "Sand");
	int const c_pave = Find_Ground_Choice(choices, "Pavement");
	int const c_water = Find_Ground_Choice(choices, "Water");
	int const c_mold = Find_Ground_Choice(choices, "Blue mold");

	auto const hchoices = Height_Choices();
	Check(hchoices.size() == 3 && hchoices[0].Name == "Raise" && hchoices[1].Name == "Lower" && hchoices[2].Name == "Flatten",
		"Height_Choices has Raise/Lower/Flatten");

	// 1. Raise -> Lower round-trip on flat Clear.
	{
		Land land;
		land.Create(40, 40, "TEMPERATE", 0, 0);
		Land const original = land;
		auto const cells = Brush_Cells(land, {40, 40}, 3);
		Check(cells.size() == 9, "Brush_Cells 3x3 returns 9 cells");

		Plan const up = Height(land, base, brush, HeightOp::RAISE, cells);
		Check(up.Can() && !up.Cells.Empty(), "Height RAISE 3x3 on flat Clear succeeds");
		Check(land.Apply(up.Cells), "apply RAISE");
		for (Place const & p : cells) {
			Check(land.Get(p.X, p.Y)->Height == 1 && land.Get(p.X, p.Y)->Tile == 0, "3x3 raised flat to height 1");
		}
		// Rim north (40,38) must be a smooth ramp RAMP_NORTH (RampBase[1] or RampSmooth[3..5]).
		int const rim_t = land.Get(40, 38)->Tile;
		Check(base.Shape(rim_t).Subs[0].Ramp == RAMP_NORTH, "North rim is RAMP_NORTH");

		Plan const down = Height(land, base, brush, HeightOp::LOWER, cells);
		Check(down.Can() && land.Apply(down.Cells), "Height LOWER 3x3 succeeds");
		Check(land.Same_Ground(original), "RAISE -> LOWER on Clear is an exact round-trip");
	}

	// 2. Raise -> Lower round-trip on Sand preserves Sand on flat cells and SandSlopes on rim!
	{
		Land land;
		land.Create(40, 40, "TEMPERATE", 535, 0);
		Land const original = land;
		auto const cells = Brush_Cells(land, {40, 40}, 3);
		Plan const up = Height(land, base, brush, HeightOp::RAISE, cells);
		Check(up.Can() && land.Apply(up.Cells), "Height RAISE on Sand succeeds");
		Check(land.Get(40, 40)->Tile == 535 && land.Get(40, 40)->Height == 1, "Sand flat center preserved");
		int const rim_t = land.Get(40, 38)->Tile;
		Check(rim_t >= 1066 && rim_t < 1086 && base.Shape(rim_t).Subs[0].Ramp == RAMP_NORTH,
			"Sand rim uses SandSlopes");
		Plan const down = Height(land, base, brush, HeightOp::LOWER, cells);
		Check(down.Can() && land.Apply(down.Cells), "Height LOWER on Sand succeeds");
		Check(land.Same_Ground(original), "RAISE -> LOWER on Sand with SandSlopes is an exact round-trip");
	}

	// 3. Multi-level Raise + Flatten round-trip + dragged stroke without double-spiking.
	{
		Land land;
		land.Create(40, 40, "TEMPERATE", 0, 0);
		auto const b3 = Brush_Cells(land, {40, 40}, 3);
		Check(land.Apply(Height(land, base, brush, HeightOp::RAISE, b3).Cells), "raise to 1");
		Check(land.Apply(Height(land, base, brush, HeightOp::RAISE, b3).Cells), "raise to 2");
		Check(land.Get(40, 40)->Height == 2, "center at height 2");

		// Flatten entire 7x7 back to 0.
		auto const b7 = Brush_Cells(land, {40, 40}, 7);
		Plan const flat = Height(land, base, brush, HeightOp::FLATTEN, b7, 0);
		Check(flat.Can() && land.Apply(flat.Cells), "Flatten 7x7 to 0 succeeds");
		Check(land.Get(40, 40)->Height == 0 && land.Get(40, 38)->Height == 0 && land.Get(40, 38)->Tile == 0,
			"Flatten restores level 0");

		// Dragged Raise across 5 overlapping 3x3 positions (planned against start Land): uniform height 1!
		std::vector<Place> drag;
		for (int x = 35; x <= 40; ++x) {
			auto const stamp = Brush_Cells(land, {x, 40}, 3);
			drag.insert(drag.end(), stamp.begin(), stamp.end());
		}
		Plan const dp = Height(land, base, brush, HeightOp::RAISE, drag);
		Check(dp.Can() && land.Apply(dp.Cells), "dragged Raise succeeds");
		bool all_one = true;
		for (Place const & p : drag) {
			if (land.Get(p.X, p.Y)->Height != 1) all_one = false;
		}
		Check(all_one, "dragged Raise raises every touched cell to exactly 1 without double-spiking");
	}

	// 4. Height ceiling (12) and floor (0) refusals.
	{
		Land land;
		land.Create(40, 40, "TEMPERATE", 0, 0);
		Plan const low0 = Height(land, base, brush, HeightOp::LOWER, {{40, 40}});
		Check(!low0.Can() && !low0.Why.empty(), "LOWER at height 0 refuses");

		Land high_land;
		high_land.Create(40, 40, "TEMPERATE", 0, MAX_HEIGHT);
		Plan const hi12 = Height(high_land, base, brush, HeightOp::RAISE, {{40, 40}});
		Check(!hi12.Can() && !hi12.Why.empty(), "RAISE at MAX_HEIGHT refuses");
	}

	// 5. Cliff-pinning refusal (never tears cliffs) and 2-cell distance sloping up to pinned cliff.
	{
		Land land;
		land.Create(40, 40, "TEMPERATE", 0, 0);
		land.Get(40, 40)->Tile = 60;		// CliffSet[0]
		land.Get(40, 40)->Height = 4;

		// Directly on cliff -> refused!
		Plan const on_cliff = Height(land, base, brush, HeightOp::RAISE, {{40, 40}});
		Check(!on_cliff.Can() && on_cliff.Why == "A cliff is in the way." && !on_cliff.Shown.empty(),
			"Height directly on cliff refuses");

		// Immediately adjacent to cliff (north OR south!) -> refused (fixed corner)!
		Plan const adj_s = Height(land, base, brush, HeightOp::RAISE, {{40, 41}});
		Check(!adj_s.Can() && adj_s.Why == "A cliff is in the way.", "Height south-adjacent to cliff refuses");
		Plan const adj_n = Height(land, base, brush, HeightOp::RAISE, {{40, 39}});
		Check(!adj_n.Can() && adj_n.Why == "A cliff is in the way.", "Height north-adjacent to cliff refuses");

		// 2 cells away on the south side (safe distance from cliff): raising from 0 to 1 succeeds smoothly without moving cliff!
		// Wait: note (40, 41) has cliff at (40, 40) (offset (0, -1), height 4 >= 0+4 -> behind cliff!).
		// So test a height-3 non-morphable wall/building at (40, 40) or cliff at height 4 with clear at height 1!
		Land land2;
		land2.Create(40, 40, "TEMPERATE", 0, 1);
		land2.Get(40, 40)->Tile = 60;		// CliffSet[0] at height 4 (4 - 1 = 3 < 4, not behind-cliff)
		land2.Get(40, 40)->Height = 4;
		Plan const far_n = Height(land2, base, brush, HeightOp::RAISE, {{40, 38}});
		Check(far_n.Can() && land2.Apply(far_n.Cells), "Height 2 cells north of cliff slopes smoothly up to cliff edge");
		Check(land2.Get(40, 40)->Tile == 60 && land2.Get(40, 40)->Height == 4, "Cliff left untouched");
	}

	// 6. Behind-cliff refusal (CliffBackImpassability: 6 full offsets and 5 half offsets).
	{
		constexpr int FULL_DX[6] = {0, -1, 2, 1, -1, 1};
		constexpr int FULL_DY[6] = {-1, 0, 2, 1, 1, -1};
		for (int k = 0; k < 6; ++k) {
			Land land;
			land.Create(40, 40, "TEMPERATE", 0, 1);
			// Put a height-4 plateau at (40 + FULL_DX[k], 40 + FULL_DY[k]) (height 4, diff 3 at start -> open).
			// Pin it with a cliff tile so it stays at 4; try lowering (40, 40) from 1 to 0 -> diff becomes 4 -> MUST REFUSE!
			// Note: for adjacent offsets (k != 2), put a morphable flat block or test via distance;
			// wait: for k == 2 (+2, +2), (40, 40) is NOT touching the cliff corner, so ONLY CliffBackImpassability catches it!
			int const cx = 40 + FULL_DX[k];
			int const cy = 40 + FULL_DY[k];
			land.Get(cx, cy)->Tile = 60;
			land.Get(cx, cy)->Height = 4;
			Plan const p = Height(land, base, brush, HeightOp::LOWER, {{40, 40}});
			Check_Fmt(!p.Can(), "Lowering behind full cliff offset k=" + std::to_string(k) + " refuses");
			if (k == 2) {
				Check(p.Why == "Too close behind a cliff.", "Offset (+2,+2) specifically refuses via CliffBackImpassability");
			}
		}

		// Raising a height-3 cell to 4 over a height-0 cell at reverse offset (-2, -2): must refuse!
		{
			Land land;
			land.Create(40, 40, "TEMPERATE", 0, 0);
			// Build a smooth hill of height 3 at (40, 40) except keep (38, 38) at 0? Wait: on smooth terrain diff at (+2,+2) is <= 2.
			// Use a pinned height-0 water cell at (38, 38) and height-3 plateau starting at (40, 40) with a cliff between (39,39).
			for (int y = 39; y <= 50; ++y) {
				for (int x = 39; x <= 50; ++x) {
					land.Get(x, y)->Height = 3;
				}
			}
			land.Get(38, 38)->Tile = 333;	// Water at height 0
			land.Get(39, 39)->Tile = 60;	// Cliff separating them
			land.Get(39, 39)->Height = 3;
			// Lowering or raising (40, 40) from 3 to 4: (40, 40) is (+2, +2) from (38, 38) (height 0 -> 4 >= 0+4!).
			// Ensure (40, 40) doesn't share a corner with (39, 39): (39, 39) shares corner (40, 40) with (40, 40),
			// so put the cliff at (38, 39) / (39, 38) and test (40, 40) with (39, 39) at height 2, (38, 38) at height 0!
			Land land3;
			land3.Create(40, 40, "TEMPERATE", 0, 0);
			for (int y = 39; y <= 46; ++y)
				for (int x = 39; x <= 46; ++x) land3.Get(x, y)->Height = 3;
			// Smooth ring around [39..46]: put water at (38, 38) height 0, pinned cliff at (39, 38) & (38, 39) height 3,
			// wait: for (40, 40) to have free corners, its 4 corners (40,40),(41,40),(41,41),(40,41) must touch only height-3 movable cells!
			// They touch cells [39..41, 39..41]! So (38, 38) is OUTSIDE [39..41, 39..41] -> (40, 40)'s corners ARE all free!
			land3.Get(38, 38)->Tile = 333;	// Water at height 0 (at (-2,-2) from (40,40)!)
			land3.Get(38, 38)->Height = 0;
			Plan const p_raise_back = Height(land3, base, brush, HeightOp::RAISE, {{40, 40}});
			Check(!p_raise_back.Can() && p_raise_back.Why == "Too close behind a cliff.",
				"Raising cell to 4 levels above untouched cell at (-2,-2) refuses via CliffBackImpassability");
		}

		// Half-cliff back check: (+2,+2) is NOT closed by a half cliff (only 5 offsets), while lowering adjacent/ripple behind half cliff refuses!
		{
			Land land;
			land.Create(40, 40, "TEMPERATE", 0, 1);
			// Half-cliff rock at (42, 42) height 2: (+2,+2) from (40, 40). Lowering (40, 40) from 1 to 0 MUST SUCCEED!
			land.Get(42, 42)->Tile = HalfCliff::CLIFF_FIRST_TILE;
			land.Get(42, 42)->Height = 2;
			Plan const ok_half_22 = Height(land, base, brush, HeightOp::LOWER, {{40, 40}});
			Check(ok_half_22.Can(), "Half cliff at (+2,+2) does NOT block lowering (5 offsets, skips +2,+2)");

			// Put half-cliff rock at (42, 40) height 2, and lower (41, 41) (which is at (-1,+1) from (42,40) -> WAIT:
			// from (41, 41), neighbor (42, 40) is offset (+1, -1) which IS one of the 5 half-cliff offsets!).
			// Since (41,41) touches (42,40) only at corner (42,41), try lowering (40, 42) -> wait:
			// Test lowering a 3x3 that makes (41, 40) a flat height-0 cell directly west of half-cliff rock (42, 40) at height 2!
			// Wait: from (41, 40), neighbor at (-1,0) is (40,40), neighbor at (+1,0) is (42,40) (not in BACK_DX!).
			// The 5 half-cliff offsets from C to half-cliff rock N are: N = C + {(0,-1), (-1,0), (+1,+1), (-1,+1), (+1,-1)}.
			// So if N = (40, 40) (height 2, half-cliff rock), and we lower C = (40, 41) to 0:
			// C = (40, 41) shares corner with N, so test C = (40, 41) already at 1? Its corner touching N is pinned at 1!
			// What if N is at (40, 40) height 3, flat morphable at 1 -> wait: corner (40, 41) is pinned at 1 so C=(40,41) can't lower below 1;
			// What if C = (40, 41) is a slope (1, 1, 0, 0) flattened to 0? Corner (40,41) is pinned at 1!
			// What if N is at (41, 39) height 2, half-cliff rock; C = (40, 40) has N at offset (+1, -1) — shares ONLY corner (41, 40)!
			// And if we lower (40, 41), C = (40, 40) becomes a slope (high != low), which half-cliff rule explicitly allows!
			// Verify directly: lowering (40, 41) beside half-cliff rock at (41, 39) height 2 leaves (40, 40) a slope -> succeeds!
			Land land_h;
			land_h.Create(40, 40, "TEMPERATE", 0, 1);
			land_h.Get(41, 39)->Tile = HalfCliff::CLIFF_FIRST_TILE;
			land_h.Get(41, 39)->Height = 2;
			Plan const ok_slope = Height(land_h, base, brush, HeightOp::LOWER, {{39, 41}});
			Check(ok_slope.Can(), "Slope next to half cliff allowed (half-cliff closure applies only to flat cells)");
		}
	}

	// 7. Standing rule uniformly across Tile_Stamp, Tile_Fill, Height:
	//    Units vs Buildings vs Trees vs Roads vs Bridges vs Tunnels vs Walls vs Rails vs Tiberium!
	{
		Land land;
		land.Create(40, 40, "TEMPERATE", 0, 0);

		std::vector<Standing> const unit_st = {{"Units", "0", "MMCH", {{40, 40}}}};
		std::vector<Standing> const bldg_st = {{"Structures", "0", "GAPOWR", {{40, 40}}}};
		std::vector<Standing> const tree_st = {{"Terrain", "40040", "TREE01", {{40, 40}}}};

		// Unit rides flat passable tiles + Height smooth raise, refuses Water/BlueMold/behind-cliff!
		Check(Tile_Stamp(land, base, brush, c_rough, {40, 40}, 1, 0, unit_st).Can(), "Unit allows Rough");
		Check(Tile_Stamp(land, base, brush, c_pave, {40, 40}, 1, 0, unit_st).Can(), "Unit allows Pavement");
		Plan const u_water = Tile_Stamp(land, base, brush, c_water, {40, 40}, 1, 0, unit_st);
		Check(!u_water.Can() && u_water.Why == "A unit is in the way.", "Unit refuses Water");
		Plan const u_mold = Tile_Stamp(land, base, brush, c_mold, {40, 40}, 1, 0, unit_st);
		Check(!u_mold.Can() && u_mold.Why == "A unit is in the way.", "Unit refuses Blue mold (ROCK)");
		Check(Height(land, base, brush, HeightOp::RAISE, {{40, 40}}, 0, unit_st).Can(), "Unit rides Height RAISE");
		Check(Height(land, base, brush, HeightOp::RAISE, {{41, 40}}, 0, unit_st).Can(), "Unit rides smooth rim ramp");
		Plan const u_fill_water = Tile_Fill(land, base, brush, c_water, {38, 40}, unit_st);
		Check(!u_fill_water.Can() && u_fill_water.Why == "A unit is in the way.", "Tile_Fill Water refuses unit inside region");

		// Building allows flat AllowBuilding tiles (Rough, Pave in TEM), refuses Water, multi-cell SET, Height!
		Check(Tile_Stamp(land, base, brush, c_rough, {40, 40}, 1, 0, bldg_st).Can(), "Building allows flat Rough");
		Check(Tile_Stamp(land, base, brush, c_pave, {40, 40}, 1, 0, bldg_st).Can(), "Building allows flat Pavement in TEM");
		Plan const b_water = Tile_Stamp(land, base, brush, c_water, {40, 40}, 1, 0, bldg_st);
		Check(!b_water.Can() && b_water.Why == "A building is in the way.", "Building refuses Water");
		Plan const b_set = Tile_Stamp(land, base, brush, Find_Set_Choice(choices, 81), {40, 40}, 1, 0, bldg_st);
		Check(!b_set.Can() && b_set.Why == "A building is in the way.", "Building refuses multi-cell SET");
		Plan const b_height = Height(land, base, brush, HeightOp::RAISE, {{40, 40}}, 0, bldg_st);
		Check(!b_height.Can() && b_height.Why == "A building is in the way.", "Building refuses Height RAISE");
		// Raising 2 cells away from building succeeds (1 level) and leaves building flat;
		// raising a 2nd level there hits the building's fixed corner and refuses!
		Land b_land = land;
		Plan const b_far1 = Height(b_land, base, brush, HeightOp::RAISE, {{42, 40}}, 0, bldg_st);
		Check(b_far1.Can() && b_land.Apply(b_far1.Cells), "Height 2 cells away from building succeeds");
		Check(b_land.Get(40, 40)->Height == 0 && b_land.Get(40, 40)->Tile == 0, "Building cell stays flat");
		Plan const b_far2 = Height(b_land, base, brush, HeightOp::RAISE, {{42, 40}}, 0, bldg_st);
		Check(!b_far2.Can() && b_far2.Why == "A building is in the way.", "2nd level ripple into building refuses with building reason");

		// Tree allows Clear/Rough, refuses Pavement/Water/Height!
		Check(Tile_Stamp(land, base, brush, c_rough, {40, 40}, 1, 0, tree_st).Can(), "Tree allows flat Rough");
		Check(Tile_Stamp(land, base, brush, c_sand, {40, 40}, 1, 0, tree_st).Can(), "Tree allows flat Sand (ROUGH)");
		Plan const t_pave = Tile_Stamp(land, base, brush, c_pave, {40, 40}, 1, 0, tree_st);
		Check(!t_pave.Can() && t_pave.Why == "A tree is in the way.", "Tree refuses Pavement");
		Plan const t_water = Tile_Stamp(land, base, brush, c_water, {40, 40}, 1, 0, tree_st);
		Check(!t_water.Can() && t_water.Why == "A tree is in the way.", "Tree refuses Water");
		Plan const t_height = Height(land, base, brush, HeightOp::RAISE, {{40, 40}}, 0, tree_st);
		Check(!t_height.Can() && t_height.Why == "A tree is in the way.", "Tree refuses Height RAISE");

		// Roads, Bridges (tile + overlay + under-bridge), Tunnels (tile + tube), Walls, Rails:
		// 1x1 and Height refuse; 3x3 GROUND skips protected cell and paints the other 8!
		auto test_protected = [&](char const * label, auto setup_fn, char const * expect_why) {
			Land pl;
			pl.Create(40, 40, "TEMPERATE", 0, 0);
			setup_fn(pl);
			Plan const p1 = Tile_Stamp(pl, base, brush, c_rough, {40, 40}, 1);
			Check_Fmt(!p1.Can() && p1.Why == expect_why, std::string(label) + ": 1x1 stamp refuses");
			Plan const ph = Height(pl, base, brush, HeightOp::RAISE, {{40, 40}});
			Check_Fmt(!ph.Can() && ph.Why == expect_why, std::string(label) + ": Height refuses");
			Plan const p3 = Tile_Stamp(pl, base, brush, c_rough, {40, 40}, 3);
			Check_Fmt(p3.Can() && p3.Cells.Size() > 0 && p3.Cells.Size() < 9, std::string(label) + ": 3x3 skips protected cell");
			// Ensure protected cell (40,40) was NOT modified in p3!
			bool touched_40 = false;
			for (auto const & e : p3.Cells.Edits) {
				if (e.X == 40 && e.Y == 40) touched_40 = true;
			}
			Check_Fmt(!touched_40, std::string(label) + ": 3x3 leaves (40,40) untouched");
		};

		test_protected("Road", [](Land & l) { l.Get(40, 40)->Tile = 312; }, "A road is in the way.");
		test_protected("Bridge tile", [](Land & l) { l.Get(40, 40)->Tile = 296; }, "A bridge is in the way.");
		test_protected("Bridge overlay", [](Land & l) { l.Get(40, 40)->Overlay = OVERLAY_LOWBRIDGE_01; }, "A bridge is in the way.");
		test_protected("Under high bridge", [](Land & l) {
			l.Get(40, 41)->Overlay = OVERLAY_BRIDGE1;
			l.Get(40, 41)->OverlayData = OVERLAYDATA_BRIDGE_EW_FULL1;
		}, "A bridge is in the way.");
		test_protected("Tunnel tile", [](Land & l) { l.Get(40, 40)->Tile = 707; }, "A tunnel is in the way.");
		test_protected("Tunnel tube", [](Land & l) {
			MapLand::Tube tb;
			tb.Enter = {40, 40};
			tb.Exit = {44, 40};
			tb.Steps = {2, 2, 2, 2};
			l.Tubes().push_back(tb);
		}, "A tunnel is in the way.");
		test_protected("Wall overlay", [](Land & l) { l.Get(40, 40)->Overlay = OVERLAY_BRICK_WALL; }, "A wall is in the way.");
		test_protected("Rail overlay", [](Land & l) { l.Get(40, 40)->Overlay = OVERLAY_TRAIN_01; }, "A railway is in the way.");
		test_protected("Cliff", [](Land & l) { l.Get(40, 40)->Tile = 60; l.Get(40, 40)->Height = 4; }, "A cliff is in the way.");
		test_protected("Shore", [](Land & l) { l.Get(40, 40)->Tile = 108; }, "A shore is in the way.");

		// Tiberium rule: never blocks, preserved on Rough & RAMP_WEST..RAMP_SOUTH, cleared on Water/Rock/Ramp > RAMP_SOUTH!
		{
			Land tl;
			tl.Create(40, 40, "TEMPERATE", 0, 0);
			tl.Get(40, 40)->Overlay = OVERLAY_TIBERIUM05;
			tl.Get(40, 40)->OverlayData = 8;
			Plan const p_rough = Tile_Stamp(tl, base, brush, c_rough, {40, 40}, 1);
			Check(p_rough.Can() && tl.Apply(p_rough.Cells), "Tiberium does not block Rough");
			Check(tl.Get(40, 40)->Overlay == OVERLAY_TIBERIUM05 && tl.Get(40, 40)->OverlayData == 8, "Tiberium preserved on Rough");

			Plan const p_water = Tile_Stamp(tl, base, brush, c_water, {40, 40}, 1);
			Check(p_water.Can() && tl.Apply(p_water.Cells), "Tiberium does not block Water");
			Check(tl.Get(40, 40)->Overlay == MapLand::OVERLAY_NONE && tl.Get(40, 40)->OverlayData == 0, "Tiberium cleared on Water");

			// Height: Tiberium kept on cardinal ramp (<= RAMP_SOUTH), cleared on corner ramp (> RAMP_SOUTH)!
			Land tl2;
			tl2.Create(40, 40, "TEMPERATE", 0, 0);
			tl2.Get(40, 39)->Overlay = OVERLAY_TIBERIUM05;	// North of (40,40) -> becomes RAMP_NORTH (2 <= 4)
			tl2.Get(40, 39)->OverlayData = 7;
			tl2.Get(39, 39)->Overlay = OVERLAY_TIBERIUM05;	// NW of (40,40) -> becomes RAMP_CORNER_NW (5 > 4)
			tl2.Get(39, 39)->OverlayData = 7;
			Plan const h_up = Height(tl2, base, brush, HeightOp::RAISE, {{40, 40}});
			Check(h_up.Can() && tl2.Apply(h_up.Cells), "Tiberium does not block Height RAISE");
			Check(tl2.Get(40, 39)->Overlay == OVERLAY_TIBERIUM05, "Tiberium kept on RAMP_NORTH (<= RAMP_SOUTH)");
			Check(tl2.Get(39, 39)->Overlay == MapLand::OVERLAY_NONE, "Tiberium cleared on RAMP_CORNER (> RAMP_SOUTH)");
		}

		// Unit behind-cliff refusal when changing Rough -> Clear behind a height-4 cliff!
		{
			Land bl;
			bl.Create(40, 40, "TEMPERATE", 0, 0);
			bl.Get(40, 39)->Tile = 60;		// Cliff at height 4
			bl.Get(40, 39)->Height = 4;
			bl.Get(40, 40)->Tile = 150;		// Rough (not affected by CliffBackImpassability)
			Plan const p_clear = Tile_Stamp(bl, base, brush, c_clear, {40, 40}, 1, 0, unit_st);
			Check(!p_clear.Can() && p_clear.Why == "A unit is in the way.",
				"Painting Clear behind cliff under unit refuses (becomes behind-cliff closed)");
		}
	}
}

// ---------------------------------------------------------------------------
// Real 5-theatre tests (using shapes_*.json, keys_*.json, real theatre INIs)
// ---------------------------------------------------------------------------

struct TheatreFiles {
	char const * Name;
	char const * IniFile;
};

constexpr TheatreFiles ALL_THEATRES[5] = {
	{"TEMPERATE", "TEMPERAT.INI"},
	{"SNOW",      "SNOW.INI"},
	{"PACIFICNW", "PACIFNW.INI"},
	{"TOKYO",     "TOKYO.INI"},
	{"BADLANDS",  "BADLANDS.INI"},
};

bool Load_Real_Theatre(fs::path const & land_dir, fs::path const & ini_dir, fs::path const & latgen_path,
	TheatreFiles const & tf, LandPlan::Book & base, Book & brush)
{
	if (!Load_Base_From_Json(land_dir, tf.Name, base)) return false;
	std::string const ctrl = Read_Text_File(ini_dir / tf.IniFile);
	if (ctrl.empty()) return false;
	std::string const latgen = Read_Text_File(latgen_path);
	return Read_Ground_Meta(base, ctrl, latgen, brush);
}

void Test_All_Five_Theatres(fs::path const & land_dir, fs::path const & ini_dir, fs::path const & latgen_path)
{
	int loaded = 0;
	for (TheatreFiles const & tf : ALL_THEATRES) {
		LandPlan::Book base;
		Book brush;
		if (!Load_Real_Theatre(land_dir, ini_dir, latgen_path, tf, base, brush)) {
			std::fprintf(stderr, "NOTE: skipping real theatre %s (files not found)\n", tf.Name);
			continue;
		}
		++loaded;
		std::string const tag = std::string("[") + tf.Name + "] ";
		auto const choices = Tile_Choices(base, brush);
		Check_Fmt(!choices.empty(), tag + "Tile_Choices non-empty");

		bool const is_snow = std::string_view(tf.Name) == "SNOW";
		bool const is_tokyo = std::string_view(tf.Name) == "TOKYO";
		bool const is_pnw = std::string_view(tf.Name) == "PACIFICNW";
		bool const is_bad = std::string_view(tf.Name) == "BADLANDS";

		// Verify ground kinds per theatre.
		Check_Fmt(Find_Ground_Choice(choices, "Clear") >= 0, tag + "has Clear");
		Check_Fmt(Find_Ground_Choice(choices, "Rough") >= 0, tag + "has Rough");
		Check_Fmt(Find_Ground_Choice(choices, "Pavement") >= 0, tag + "has Pavement");
		Check_Fmt(Find_Ground_Choice(choices, "Water") >= 0, tag + "has Water");
		if (is_snow) {
			Check_Fmt(Find_Ground_Choice(choices, "Rock") >= 0, tag + "SNOW has Rock (SandTile)");
			Check_Fmt(Find_Ground_Choice(choices, "Grey") >= 0, tag + "SNOW has Grey (GreenTile)");
			Check_Fmt(Find_Ground_Choice(choices, "Ice") >= 0, tag + "SNOW has Ice (IceShoreSet != Ice2Set)");
			Check_Fmt(Find_Ground_Choice(choices, "Sand") < 0, tag + "SNOW does not call Rock Sand");
			Check_Fmt(brush.LatFamilies.size() == 4, tag + "SNOW has 4 stock LatFamilies");
			Check_Fmt(!brush.Morphable(62) && !brush.Morphable(64), tag + "SNOW Rock/Grey not morphable");
		} else {
			Check_Fmt(Find_Ground_Choice(choices, "Sand") >= 0, tag + "has Sand");
			Check_Fmt(Find_Ground_Choice(choices, "Green") >= 0, tag + "has Green");
			Check_Fmt(Find_Ground_Choice(choices, "Swamp") >= 0, tag + "has Swamp");
			Check_Fmt(Find_Ground_Choice(choices, "Crystal") >= 0, tag + "has Crystal");
			Check_Fmt(Find_Ground_Choice(choices, "Blue mold") >= 0, tag + "has Blue mold");
			Check_Fmt(Find_Ground_Choice(choices, "Sand/Green") >= 0, tag + "has LATGEN Sand/Green");
			Check_Fmt(Find_Ground_Choice(choices, "Ice") < 0, tag + "non-SNOW has no Ice ground brush");
			Check_Fmt(brush.LatFamilies.size() == 8, tag + "has 7 stock + 1 LATGEN LatFamilies");
			Check_Fmt(brush.Morphable(87) && brush.Morphable(88) && brush.Morphable(89),
				tag + "LATGEN sets 87/88/89 inherited Morphable=true");
		}

		// Verify NO MarbleMadness, NO BlackTile, NO transition-only sets, and EVERY SET has existing tiles.
		int const black_num = base.Keys.count("BlackTile") ? base.Keys.at("BlackTile") : -1;
		int const rs_num = base.Keys.count("RampSmooth") ? base.Keys.at("RampSmooth") : -1;
		for (TileChoice const & tc : choices) {
			Check_Fmt(base.Shape(tc.Card.CardTile).Exists(), tag + "CardTile exists: " + tc.Card.Name);
			if (tc.Kind == TileChoiceKind::SET) {
				SetMeta const * m = brush.Meta(tc.SetNumber);
				Check_Fmt(m != nullptr && !m->MarbleMadness && m->HasTiles, tag + "SET non-MM with tiles: " + tc.Card.Name);
				Check_Fmt(tc.SetNumber != black_num, tag + "BlackTile excluded");
				Check_Fmt(tc.SetNumber != rs_num, tag + "RampSmooth excluded");
				Check_Fmt(tc.PieceCount > 0, tag + "PieceCount > 0");
				// Spot-check first and last variant exist.
				int const v0 = Tile_Variant(base, brush, tc.Card.Id, 0);
				int const vlast = Tile_Variant(base, brush, tc.Card.Id, tc.PieceCount - 1);
				Check_Fmt(v0 >= 0 && base.Shape(v0).Exists() && vlast >= 0 && base.Shape(vlast).Exists(),
					tag + "Tile_Variant valid for " + tc.Card.Name);
			}
		}

		// Verify sparse sets specifically (PMount=86 in PNW, CSLOPE=129, SFLANK=130).
		if (is_pnw) {
			int const c_pm = Find_Set_Choice(choices, 86);
			int const c_cs = Find_Set_Choice(choices, 129);
			int const c_sf = Find_Set_Choice(choices, 130);
			Check(c_pm >= 0 && c_cs >= 0 && c_sf >= 0, "PNW sparse sets 86, 129, 130 present");
			for (int cid : {c_pm, c_cs, c_sf}) {
				auto it = std::find_if(choices.begin(), choices.end(), [&](TileChoice const & t) { return t.Card.Id == cid; });
				Check(it != choices.end(), "sparse set found");
				std::set<int> seen;
				for (int v = 0; v < it->PieceCount; ++v) {
					int const tid = Tile_Variant(base, brush, cid, v);
					Check(tid >= 0 && base.Shape(tid).Exists(), "PNW sparse variant exists");
					seen.insert(tid);
				}
				Check(static_cast<int>(seen.size()) == it->PieceCount, "PNW sparse variants all distinct");
			}
		}
		if (is_bad) {
			int const c_cs = Find_Set_Choice(choices, 129);
			Check(c_cs >= 0, "BADLANDS sparse set 129 present");
			for (int v = 0; v < 24; ++v) {
				int const tid = Tile_Variant(base, brush, c_cs, v);
				Check(tid >= 0 && base.Shape(tid).Exists(), "BADLANDS CSLOPE variant exists");
			}
		}

		// Verify TOKYO AllowBuilding=no on Pavement refuses building while TEMPERATE allows it!
		if (is_tokyo) {
			Check(brush.Meta(46) && !brush.Meta(46)->AllowBuilding, "TOKYO PaveTile AllowBuilding=false");
			Land tl;
			tl.Create(30, 30, "TOKYO", 0, 0);
			std::vector<Standing> const bldg = {{"Structures", "0", "GAPOWR", {{30, 30}}}};
			Plan const p = Tile_Stamp(tl, base, brush, Find_Ground_Choice(choices, "Pavement"), {30, 30}, 1, 0, bldg);
			Check(!p.Can() && p.Why == "A building is in the way.", "TOKYO Pavement refuses building (AllowBuilding=false)");
		}

		// Verify SNOW Ice painting updates IceShoreSet (map.cpp:7572-7655) and clearing ice reverts IceShoreSet!
		if (is_snow) {
			Land sl;
			sl.Create(30, 30, "SNOW", 0, 0);
			int const c_ice = Find_Ground_Choice(choices, "Ice");
			int const c_clear = Find_Ground_Choice(choices, "Clear");
			int const c_rock = Find_Ground_Choice(choices, "Rock");
			int const c_rough = Find_Ground_Choice(choices, "Rough");
			Plan const p_ice = Tile_Stamp(sl, base, brush, c_ice, {30, 30}, 3);
			Check(p_ice.Can() && sl.Apply(p_ice.Cells), "SNOW Ice 3x3 stamps cleanly");
			LandPlan::TileSet const * const shore_set = base.Set("IceShoreSet");
			Check(shore_set != nullptr, "SNOW IceShoreSet exists");
			// North neighbor (30, 28) has Ice at S/SE/SW -> should be an IceShoreSet tile!
			int const nb_n = sl.Get(30, 28)->Tile;
			Check(nb_n >= shore_set->First && nb_n < shore_set->First + ICE_SHORE_COUNT,
				"SNOW Ice 3x3 updates north Clear neighbor to IceShoreSet");
			// Paint Rough over (30, 28), then Clear back -> must re-acquire IceShoreSet!
			Check(sl.Apply(Tile_Stamp(sl, base, brush, c_rough, {30, 28}, 1).Cells), "SNOW Rough overwrites IceShoreSet");
			Check(sl.Apply(Tile_Stamp(sl, base, brush, c_clear, {30, 28}, 1).Cells), "SNOW Clear next to Ice re-applies IceShoreSet");
			Check(sl.Get(30, 28)->Tile >= shore_set->First && sl.Get(30, 28)->Tile < shore_set->First + ICE_SHORE_COUNT,
				"SNOW Clear beside Ice gains IceShoreSet");
			// Erase the 3x3 ice back to Clear -> north neighbor reverts to ClearTile (0)!
			Plan const p_erase = Tile_Stamp(sl, base, brush, c_clear, {30, 30}, 3);
			Check(p_erase.Can() && sl.Apply(p_erase.Cells), "SNOW Clear erases Ice 3x3");
			Check(sl.Get(30, 28)->Tile == 0, "SNOW erasing Ice reverts stale IceShoreSet back to Clear");

			// SNOW Rock (SandTile=62) is !Morphable so Height refuses it, while Rough (13) is Morphable!
			Land shl;
			shl.Create(30, 30, "SNOW", 0, 0);
			Check(shl.Apply(Tile_Stamp(shl, base, brush, c_rock, {30, 30}, 1).Cells), "paint SNOW Rock");
			Plan const h_rock = Height(shl, base, brush, HeightOp::RAISE, {{30, 30}});
			Check(!h_rock.Can() && h_rock.Why == "This ground cannot be raised or lowered.", "SNOW Rock refuses Height (!Morphable)");
			Check(shl.Apply(Tile_Stamp(shl, base, brush, c_rough, {35, 35}, 1).Cells), "paint SNOW Rough");
			Check(Height(shl, base, brush, HeightOp::RAISE, {{35, 35}}).Can(), "SNOW Rough allows Height (Morphable)");

			// Surround a Clear cell on N, E, S, W with Ice -> IceSetLut gives -2, promoting center to Ice!
			Land sl2;
			sl2.Create(30, 30, "SNOW", 0, 0);
			Check(sl2.Apply(Tile_Stamp(sl2, base, brush, c_ice, {30, 29}, 1).Cells), "ice N");
			Check(sl2.Apply(Tile_Stamp(sl2, base, brush, c_ice, {31, 30}, 1).Cells), "ice E");
			Check(sl2.Apply(Tile_Stamp(sl2, base, brush, c_ice, {30, 31}, 1).Cells), "ice S");
			Check(sl2.Apply(Tile_Stamp(sl2, base, brush, c_ice, {29, 30}, 1).Cells), "ice W");
			LandPlan::TileSet const * const ice1 = base.Set("Ice1Set");
			Check(sl2.Get(30, 30)->Tile == ice1->First, "SNOW Clear hemmed in by Ice on 4 sides promotes to Ice (-2 LUT)");
		}

		// Print choice breakdown per theatre for auditability.
		int g_cnt = 0, s_cnt = 0;
		for (TileChoice const & tc : choices) {
			if (tc.Kind == TileChoiceKind::GROUND) ++g_cnt;
			else ++s_cnt;
		}
		std::printf("  theatre %-10s: %d GROUND + %d SET choices, %zu LatFamilies\n",
			tf.Name, g_cnt, s_cnt, brush.LatFamilies.size());
	}
	Check(loaded == 5 || loaded == 0, "either all 5 real theatres tested or none present");
	std::printf("real theatres tested: %d/5\n", loaded);
}

// ---------------------------------------------------------------------------
// Corpus stock map Fixup_LAT agreement + Height/Brush sanity on real maps
// ---------------------------------------------------------------------------

void Test_Corpus_Maps(fs::path const & land_dir, fs::path const & ini_dir, fs::path const & latgen_path, fs::path const & corpus_dir)
{
	if (!fs::exists(corpus_dir)) {
		std::fprintf(stderr, "NOTE: corpus directory not found, skipping corpus tests\n");
		return;
	}

	LandPlan::Book tem_base, snow_base;
	Book tem_brush, snow_brush;
	if (!Load_Real_Theatre(land_dir, ini_dir, latgen_path, ALL_THEATRES[0], tem_base, tem_brush)
		|| !Load_Real_Theatre(land_dir, ini_dir, latgen_path, ALL_THEATRES[1], snow_base, snow_brush)) {
		std::fprintf(stderr, "NOTE: theatre data not found, skipping corpus tests\n");
		return;
	}

	auto const tem_choices = Tile_Choices(tem_base, tem_brush);
	auto const snow_choices = Tile_Choices(snow_base, snow_brush);

	int maps_tested = 0;
	int lat_cells_checked = 0;
	int lat_cells_agreed = 0;
	int cliff_refusals = 0;
	int height_invariants = 0;
	int exact_roundtrips = 0;

	for (auto const & entry : fs::recursive_directory_iterator(corpus_dir)) {
		if (!entry.is_regular_file()) continue;
		std::string ext = entry.path().extension().string();
		std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		if (ext != ".map" && ext != ".mpr") continue;

		std::string const txt = Read_Text_File(entry.path());
		if (txt.empty()) continue;

		MapText::Document const doc(txt);
		Land land;
		std::string err;
		if (!land.Read(doc, err)) continue;

		bool const is_snow = (land.Theater() == "SNOW");
		LandPlan::Book const & base = is_snow ? snow_base : tem_base;
		Book const & brush = is_snow ? snow_brush : tem_brush;
		auto const & choices = is_snow ? snow_choices : tem_choices;

		int const c_rough = Find_Ground_Choice(choices, "Rough");
		int const c_sand = Find_Ground_Choice(choices, is_snow ? "Rock" : "Sand");
		int const c_green = Find_Ground_Choice(choices, is_snow ? "Grey" : "Green");
		int const c_pave = Find_Ground_Choice(choices, "Pavement");
		int const c_swamp = Find_Ground_Choice(choices, "Swamp");
		int const c_crystal = Find_Ground_Choice(choices, "Crystal");
		int const c_mold = Find_Ground_Choice(choices, "Blue mold");
		int const c_clear = Find_Ground_Choice(choices, "Clear");

		LandPlan::TileSet const * const s_rough = base.Set("RoughTile");
		LandPlan::TileSet const * const s_rough_lat = base.Set("ClearToRoughLat");
		LandPlan::TileSet const * const s_sand = base.Set("SandTile");
		LandPlan::TileSet const * const s_sand_lat = base.Set("ClearToSandLat");
		LandPlan::TileSet const * const s_green = base.Set("GreenTile");
		LandPlan::TileSet const * const s_green_lat = base.Set("ClearToGreenLat");
		LandPlan::TileSet const * const s_pave = base.Set("PaveTile");
		LandPlan::TileSet const * const s_pave_lat = base.Set("ClearToPaveLat");
		LandPlan::TileSet const * const s_swamp = base.Set("SwampTile");
		LandPlan::TileSet const * const s_swamp_lat = base.Set("WaterToSwampLat");
		LandPlan::TileSet const * const s_crystal = base.Set("CrystalTile");
		LandPlan::TileSet const * const s_crystal_lat = base.Set("ClearToCrystalLat");
		LandPlan::TileSet const * const s_mold = base.Set("BlueMoldTile");
		LandPlan::TileSet const * const s_mold_lat = base.Set("ClearToBlueMoldLat");
		LandPlan::TileSet const * const s_cliff = base.Set("CliffSet");

		auto in_set = [](LandPlan::TileSet const * s, int t) {
			return s != nullptr && t >= s->First && t < s->First + s->Count;
		};

		// Test Fixup_LAT agreement: clear a stock LAT cell to Clear/Water, then re-stamp with its family ->
		// must reproduce the exact tile the stock map already has!
		int sampled_lat = 0;
		bool tested_cliff = false;
		bool tested_height_inv = false;
		bool tested_exact_rt = false;

		int const ext_n = land.Extent();
		for (int y = 4; y < ext_n - 4; ++y) {
			for (int x = 4; x < ext_n - 4; ++x) {
				if (!land.In_Bounds(x, y)) continue;
				MapLand::Cell const * const c = land.Get(x, y);
				if (c == nullptr || c->Overlay != MapLand::OVERLAY_NONE) continue;

				if (sampled_lat < 50) {
					int fam_choice = -1;
					if (s_rough && (c->Tile == s_rough->First || in_set(s_rough_lat, c->Tile))) fam_choice = c_rough;
					else if (s_sand && (c->Tile == s_sand->First || in_set(s_sand_lat, c->Tile))) fam_choice = c_sand;
					else if (s_green && (c->Tile == s_green->First || in_set(s_green_lat, c->Tile))) fam_choice = c_green;
					else if (s_pave && (c->Tile == s_pave->First || in_set(s_pave_lat, c->Tile))) fam_choice = c_pave;
					else if (s_swamp && (c->Tile == s_swamp->First || in_set(s_swamp_lat, c->Tile))) fam_choice = c_swamp;
					else if (s_crystal && (c->Tile == s_crystal->First || in_set(s_crystal_lat, c->Tile))) fam_choice = c_crystal;
					else if (s_mold && (c->Tile == s_mold->First || in_set(s_mold_lat, c->Tile))) fam_choice = c_mold;

					if (fam_choice >= 0) {
						Land copy = land;
						copy.Get(x, y)->Tile = 0;
						copy.Get(x, y)->SubTile = 0;
						Plan const p = Tile_Stamp(copy, base, brush, fam_choice, {x, y}, 1);
						if (p.Can()) {
							++sampled_lat;
							++lat_cells_checked;
							int result_tile = 0;
							for (auto const & e : p.Cells.Edits) {
								if (e.X == x && e.Y == y) result_tile = e.After.Tile;
							}
							if (result_tile == c->Tile) ++lat_cells_agreed;
						}
					}
				}

				if (!tested_cliff && in_set(s_cliff, c->Tile)) {
					Plan const p_cl = Height(land, base, brush, HeightOp::RAISE, {{x, y}});
					Check(!p_cl.Can() && p_cl.Why == "A cliff is in the way.", "corpus cliff refuses Height");
					Plan const p_tc = Tile_Stamp(land, base, brush, c_clear, {x, y}, 1);
					Check(!p_tc.Can() && p_tc.Why == "A cliff is in the way.", "corpus cliff refuses 1x1 Clear");
					tested_cliff = true;
					++cliff_refusals;
				}

				if (!tested_height_inv && c->Tile == 0 && c->Height >= 0 && c->Height <= 8) {
					Land copy = land;
					Plan const up = Height(copy, base, brush, HeightOp::RAISE, {{x, y}});
					if (up.Can() && !up.Cells.Empty()) {
						// Verify every edited cell has valid smooth ramp and height in 0..MAX_HEIGHT.
						bool valid_edits = true;
						for (auto const & e : up.Cells.Edits) {
							if (e.After.Height < 0 || e.After.Height > MAX_HEIGHT) valid_edits = false;
							auto const & sh = base.Shape(e.After.Tile);
							if (!sh.Exists() || e.After.SubTile >= sh.Subs.size()) valid_edits = false;
							else {
								int const r = sh.Subs[e.After.SubTile].Ramp;
								if (r < 0 || (r >= 13 && r <= 16) || r > 18) valid_edits = false;
							}
							if (in_set(s_cliff, e.Before.Tile)) valid_edits = false;
						}
						Check(valid_edits, "corpus Height RAISE edits all valid smooth ramps/heights and touch no cliffs");
						Check(copy.Apply(up.Cells), "corpus height RAISE apply");
						Check(copy.Get(x, y)->Height == c->Height + 1, "corpus center raised by +1");
						Plan const dn = Height(copy, base, brush, HeightOp::LOWER, {{x, y}});
						Check(dn.Can() && copy.Apply(dn.Cells), "corpus height LOWER apply");
						Check(copy.Get(x, y)->Height == c->Height, "corpus center lowered back to original height");
						tested_height_inv = true;
						++height_invariants;
					}
				}

				if (!tested_exact_rt && c->Tile == 0 && c->Height >= 0 && c->Height <= 8) {
					// Check for a clean flat 5x5 of Tile == 0 at uniform height with no overlays.
					bool clean5 = true;
					for (int dy = -2; dy <= 2 && clean5; ++dy) {
						for (int dx = -2; dx <= 2 && clean5; ++dx) {
							MapLand::Cell const * const nc = land.Get(x + dx, y + dy);
							if (nc == nullptr || !nc->Present || nc->Tile != 0 || nc->Height != c->Height
								|| nc->Overlay != MapLand::OVERLAY_NONE) {
								clean5 = false;
							}
						}
					}
					if (clean5) {
						Land copy = land;
						Plan const up = Height(copy, base, brush, HeightOp::RAISE, {{x, y}});
						if (up.Can() && !up.Cells.Empty()) {
							Check(copy.Apply(up.Cells), "corpus exact RT RAISE");
							Plan const dn = Height(copy, base, brush, HeightOp::LOWER, {{x, y}});
							Check(dn.Can() && copy.Apply(dn.Cells), "corpus exact RT LOWER");
							Check(copy.Same_Ground(land), "corpus clean 5x5 RAISE -> LOWER exact round-trip");
							tested_exact_rt = true;
							++exact_roundtrips;
						}
					}
				}

				if (sampled_lat >= 50 && tested_cliff && tested_height_inv && tested_exact_rt) break;
			}
			if (sampled_lat >= 50 && tested_cliff && tested_height_inv && tested_exact_rt) break;
		}
		++maps_tested;
	}

	double const agree_pct = lat_cells_checked > 0 ? (100.0 * lat_cells_agreed / lat_cells_checked) : 100.0;
	std::printf("corpus maps tested: %d, LAT cells checked: %d (agreement: %.2f%%), cliff refusals: %d, height invariants: %d, exact round-trips: %d\n",
		maps_tested, lat_cells_checked, agree_pct, cliff_refusals, height_invariants, exact_roundtrips);
	Check(maps_tested >= 50, "tested at least 50 stock maps from corpus");
	Check(agree_pct >= 99.0, "Fixup_LAT agreement on stock maps >= 99%");
	Check(cliff_refusals == maps_tested, "every corpus map refused cliff Height/Tile");
	Check(height_invariants >= maps_tested * 9 / 10, "height invariants succeeded across corpus maps");
	Check(exact_roundtrips >= 30, "exact clean-ground round-trips succeeded across corpus maps");
}

// ---------------------------------------------------------------------------
// Timing benchmark on a 200x200 map (< 2 ms per mouse move)
// ---------------------------------------------------------------------------

void Test_Timing_200x200(fs::path const & land_dir, fs::path const & ini_dir, fs::path const & latgen_path)
{
	LandPlan::Book base;
	Book brush;
	if (!Load_Real_Theatre(land_dir, ini_dir, latgen_path, ALL_THEATRES[0], base, brush)) {
		Build_Synthetic_Temperate(base, brush);
	}
	auto const choices = Tile_Choices(base, brush);
	int const c_sand = Find_Ground_Choice(choices, "Sand");
	int const c_rough = Find_Ground_Choice(choices, "Rough");
	int const c_set = Find_Set_Choice(choices, 10);	// CliffSet or any multi-cell set

	Land land;
	Check(land.Create(200, 200, "TEMPERATE", 0, 0), "create 200x200 map");

	// Populate 500 standing objects scattered across the map.
	std::vector<Standing> standing;
	standing.reserve(500);
	for (int i = 0; i < 500; ++i) {
		int const x = 40 + (i * 19) % 300;
		int const y = 40 + (i * 31) % 300;
		if (!land.In_Bounds(x, y)) continue;
		char const * sec = (i % 3 == 0) ? "Units" : (i % 3 == 1 ? "Structures" : "Terrain");
		standing.push_back({sec, std::to_string(i), "OBJ", {{x, y}}});
	}

	auto measure_ms = [](int iters, auto && fn) -> double {
		auto const t0 = std::chrono::steady_clock::now();
		for (int i = 0; i < iters; ++i) fn(i);
		auto const t1 = std::chrono::steady_clock::now();
		return std::chrono::duration<double, std::milli>(t1 - t0).count() / static_cast<double>(iters);
	};

	Place const center{200, 200};
	double const ms_stamp7 = measure_ms(100, [&](int) {
		Plan p = Tile_Stamp(land, base, brush, c_sand, center, 7, 0, standing);
		if (!p.Can() && p.Why.empty()) ++Failed;
	});
	double const ms_set = measure_ms(100, [&](int) {
		Plan p = Tile_Stamp(land, base, brush, c_set >= 0 ? c_set : c_rough, center, 1, 0, standing);
		if (!p.Can() && p.Why.empty()) ++Failed;
	});
	auto const b7 = Brush_Cells(land, center, 7);
	double const ms_height7 = measure_ms(100, [&](int) {
		Plan p = Height(land, base, brush, HeightOp::RAISE, b7, 0, standing);
		if (!p.Can() && p.Why.empty()) ++Failed;
	});

	// 40-cell drag stroke for Height.
	std::vector<Place> drag;
	for (int d = 0; d < 12; ++d) {
		auto const s = Brush_Cells(land, {195 + d, 200}, 3);
		drag.insert(drag.end(), s.begin(), s.end());
	}
	double const ms_drag = measure_ms(50, [&](int) {
		Plan p = Height(land, base, brush, HeightOp::RAISE, drag, 0, standing);
		if (!p.Can() && p.Why.empty()) ++Failed;
	});

	// Tile_Fill on a bounded 30x30 courtyard inside the 200x200 map.
	Land fill_land = land;
	for (int k = 185; k <= 215; ++k) {
		fill_land.Get(k, 185)->Overlay = OVERLAY_BRICK_WALL;
		fill_land.Get(k, 215)->Overlay = OVERLAY_BRICK_WALL;
		fill_land.Get(185, k)->Overlay = OVERLAY_BRICK_WALL;
		fill_land.Get(215, k)->Overlay = OVERLAY_BRICK_WALL;
	}
	double const ms_fill = measure_ms(20, [&](int) {
		Plan p = Tile_Fill(fill_land, base, brush, c_rough, center, standing);
		if (!p.Can() && p.Why.empty()) ++Failed;
	});

	std::printf("200x200 timing (avg ms): Tile_Stamp(7x7)=%.3f, Tile_Stamp(SET)=%.3f, Height(7x7)=%.3f, Height(drag)=%.3f, Tile_Fill(30x30)=%.3f\n",
		ms_stamp7, ms_set, ms_height7, ms_drag, ms_fill);
#if defined(NDEBUG)
	bool in_ci = false;
#ifdef _MSC_VER
	char * ci_buf = nullptr;
	std::size_t ci_len = 0;
	if (_dupenv_s(&ci_buf, &ci_len, "CI") == 0 && ci_buf != nullptr) {
		in_ci = (ci_buf[0] != '\0');
		std::free(ci_buf);
	}
#else
	if (char const * env = std::getenv("CI")) in_ci = (env[0] != '\0');
#endif
	double const budget_ms = in_ci ? 8.0 : 2.0;
	Check(ms_stamp7 < budget_ms, "Tile_Stamp 7x7 < budget on 200x200");
	Check(ms_set < budget_ms, "Tile_Stamp SET < budget on 200x200");
	Check(ms_height7 < budget_ms, "Height 7x7 < budget on 200x200");
	Check(ms_drag < budget_ms, "Height drag < budget on 200x200");
	Check(ms_fill < budget_ms, "Tile_Fill 30x30 < budget on 200x200");
#endif
}

} // namespace

int main()
{
	Test_Synthetic_Tiles_And_Lat();
	Test_Synthetic_Height_And_Standing();

	fs::path const land_dir = "F:/SUN-DEV/work/mapeditor/land";
	fs::path const ini_dir = "C:/Westwood/SUN";
	fs::path const latgen_path = "F:/SUN-DEV/game-src/EXPAND99/LATGEN.INI";
	fs::path corpus_dir = "F:/SUN-DEV/work/mapeditor/corpus";
#ifdef _MSC_VER
	char * env_buf = nullptr;
	std::size_t env_len = 0;
	if (_dupenv_s(&env_buf, &env_len, "MAP_CORPUS") == 0 && env_buf != nullptr) {
		corpus_dir = fs::path(env_buf);
		std::free(env_buf);
	}
#else
	if (char const * const env = std::getenv("MAP_CORPUS")) corpus_dir = fs::path(env);
#endif

	Test_All_Five_Theatres(land_dir, ini_dir, latgen_path);
	Test_Corpus_Maps(land_dir, ini_dir, latgen_path, corpus_dir);
	Test_Timing_200x200(land_dir, ini_dir, latgen_path);

	if (Failed > 0) {
		std::fprintf(stderr, "brushgroundtest: %d failure(s)\n", Failed);
		return 1;
	}
	std::printf("brushgroundtest: all passed\n");
	return 0;
}
