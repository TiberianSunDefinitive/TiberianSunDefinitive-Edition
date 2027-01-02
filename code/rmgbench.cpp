/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Bench only: builds the random maps of a list in one run and shows what the generator made of each, as a plan in plain
// colors and as counts read from the finished map, so that two versions of the generator can be laid side by side.

#include "always.h"

#include "rmgbench.h"

#include "_map.h"
#include "building.h"
#include "builtype.h"
#include "ccini.h"
#include "cell.h"
#include "conquer.h"
#include "dbgprint.h"
#include "frameprof.h"
#include "globals.h"
#include "halfcliff.h"
#include "inline.h"
#include "isotype.h"
#include "land.hh"
#include "mapgen.h"
#include "overlay.h"
#include "overlay.hh"
#include "preview.h"
#include "rawfile.h"
#include "rmgroadlay.h"
#include "rmgshore.h"
#include "scenario.h"
#include "spawner.h"
#include "terrain.h"
#include "terrtype.h"
#include "xsurface.h"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>


namespace {

using namespace RMGRoads;

struct Rgb
{
	unsigned char R;
	unsigned char G;
	unsigned char B;
};

constexpr Rgb DEEP = {28, 62, 112};
constexpr Rgb SHORE = {196, 180, 126};
constexpr Rgb SHORE_CUT = {255, 0, 255};
constexpr Rgb CREEK = {70, 128, 170};
constexpr Rgb GROUND = {112, 128, 84};
constexpr Rgb ROUGH = {98, 104, 70};
constexpr Rgb FULL_CLIFF = {74, 50, 40};
constexpr Rgb HALF_CLIFF = {142, 96, 62};
constexpr Rgb RAMP = {160, 158, 112};
constexpr Rgb ROAD = {34, 34, 38};
constexpr Rgb PATH = {208, 190, 150};
constexpr Rgb PAVEMENT = {150, 150, 152};
constexpr Rgb QUARANTINE_PAD = {184, 168, 72};
constexpr Rgb BRIDGE = {238, 238, 238};
constexpr Rgb TUNNEL = {246, 160, 40};
constexpr Rgb RAIL = {190, 40, 190};
constexpr Rgb HOUSE = {206, 60, 44};
constexpr Rgb QUAY = {128, 88, 160};
constexpr Rgb FARM = {214, 200, 74};
constexpr Rgb LOGGED = {120, 84, 44};
constexpr Rgb TREE = {40, 84, 40};
constexpr Rgb TIBERIUM = {70, 220, 70};
constexpr Rgb START = {255, 255, 0};
constexpr Rgb LOOSE_END = {255, 96, 0};

bool Is_Any(int set, int first, int last)
{
	return(set >= first && set <= last);
}


bool Is_Quay_Set(int set)
{
	return(set == HalfCliff::FURTHER_SEA_WALLS || set == HalfCliff::FURTHER_SEA_PATHS || Is_Any(set, HalfCliff::FURTHER_QUAYS, HalfCliff::FURTHER_BREAKWATERS));
}


bool Is_Bridge_Cell(CellClass const & cell)
{
	return(Overlay_Is_Any_Low_Bridge(cell.Overlay) || cell.IsBridgeDeck || cell.Is_Tile_High_Bridge()
		|| IsometricTileTypeClass::Further_Set(cell.ITType) == HalfCliff::FURTHER_SUSPENSION_BRIDGES);
}


bool Is_Tunnel_Cell(CellClass const & cell)
{
	return(cell.Has_Tunnel() || Is_Any(IsometricTileTypeClass::Further_Set(cell.ITType), HalfCliff::FURTHER_LIT_ROAD_TUNNELS, HalfCliff::FURTHER_LIT_RAIL_TUNNELS));
}


// Anything a vehicle takes for a road, whatever it is made of. Footpaths are none.
bool Is_Road_Cell(CellClass const & cell)
{
	int const set = IsometricTileTypeClass::Further_Set(cell.ITType);
	return(set == HalfCliff::FURTHER_WIDE_ROADS || set == HalfCliff::FURTHER_NARROW_ROADS || set == HalfCliff::FURTHER_SMALL_BRIDGES
		|| set == HalfCliff::FURTHER_SEA_WALLS || set == HalfCliff::FURTHER_WIDE_CROSSWALKS || set == HalfCliff::FURTHER_NARROW_CROSSWALKS
		|| set == HalfCliff::FURTHER_CURVED_RAMPS || set == HalfCliff::FURTHER_FARM_TRACKS
		|| cell.Is_Tile_Dirt_Road() || cell.Is_Tile_Paved_Road() || cell.Is_Tile_Paved_Road_End() || cell.Is_Tile_Paved_Road_Slope()
		|| cell.Is_Tile_Road_Median() || Is_Bridge_Cell(cell) || (cell.Land_Type() == LAND_ROAD && !cell.Is_Tile_Footpath()));
}


Rgb Color_Of(CellClass & cell)
{
	int const set = IsometricTileTypeClass::Further_Set(cell.ITType);
	if (cell.Cell_Building() != NULL) return(HOUSE);
	if (Is_Bridge_Cell(cell)) return(BRIDGE);
	if (Is_Tunnel_Cell(cell)) return(TUNNEL);
	if (cell.Land_Type() == LAND_RAILROAD || cell.Is_Overlay_Elevated_Rail()) return(RAIL);
	if (cell.Is_Tile_Footpath() || set == HalfCliff::FURTHER_SEA_PATHS || Is_Any(set, HalfCliff::FURTHER_PATH_CLEAR, HalfCliff::FURTHER_PATH_RIM)) return(PATH);
	if (Is_Quay_Set(set)) return(QUAY);
	if (Is_Any(set, HalfCliff::FURTHER_PLOUGH_X, HalfCliff::FURTHER_CRANBERRIES)) return(FARM);
	if (Is_Any(set, HalfCliff::FURTHER_LOG_CUT, HalfCliff::FURTHER_LOG_RUT)) return(LOGGED);
	if (set == HalfCliff::FURTHER_QUARANTINE_PAD) return(QUARANTINE_PAD);
	if (cell.Is_Tile_Pavement() || cell.Is_Tile_Misc_Pavement()) return(PAVEMENT);
	if (Is_Road_Cell(cell)) return(ROAD);
	if (cell.Is_Tile_Shore()) return(SHORE);
	if (cell.Is_Tile_Water()) return(DEEP);
	if (cell.Is_Tile_Creek()) return(CREEK);
	if (cell.Land_Type() == LAND_TIBERIUM) return(TIBERIUM);
	if (cell.Is_Half_Cliff_Rock()) return(HALF_CLIFF);
	if (cell.Is_Tile_Cliff() || cell.Land_Type() == LAND_ROCK) return(FULL_CLIFF);
	if (cell.Cell_Terrain(false) != NULL) return(TREE);
	if (cell.Is_Tile_Ramp()) return(RAMP);
	return(cell.Land_Type() == LAND_ROUGH ? ROUGH : GROUND);
}


struct Counts
{
	int RoadPieces = 0;
	int Ends = 0;			// pieces of road that stop
	int LooseEnds = 0;		// of them, with nothing there to stop at
	int Broken = 0;			// open sides of a road with no road beyond
	int Nets = 0;			// parts of the road net that do not join, of three cells or more
	int Rails = 0;
	int Tracks = 0;
	int Viaduct = 0;
	int ErailRamps = 0;
	int ElevTunnels = 0;
	int Piers = 0;
	int RailBldgs = 0;
	int Crossings = 0;
	int Bridges = 0;
	int Tunnels = 0;
	int Quays = 0;
	int Farms = 0;
	int Logged = 0;
	int ShoreCells = 0;
	int ShoreCuts = 0;
	int FullWall = 0;		// the longest straight wall
	int FullWalls = 0;		// straight walls of LONG_WALL cells or more
	int HalfWall = 0;
	int HalfWalls = 0;
};

constexpr int LONG_WALL = 12;


// Does a road have a reason to stop here?
bool Is_End_Anchored(Cell const & at)
{
	int const HOUSE_REACH = 4;
	int const REACH = 3;
	for (int y = -HOUSE_REACH; y <= HOUSE_REACH; y++) {
		for (int x = -HOUSE_REACH; x <= HOUSE_REACH; x++) {
			Cell const cell = at + Cell(x, y);
			int const away = std::max(abs(x), abs(y));
			if (!My_In_Radar(cell) || !Map.In_Local_Radar(cell)) {
				if (away <= 2) return(true);
				continue;
			}
			CellClass & ground = Map[cell];
			if (ground.Cell_Building() != NULL) return(true);
			if (away <= REACH && (Is_Bridge_Cell(ground) || Is_Tunnel_Cell(ground) || Is_Quay_Set(IsometricTileTypeClass::Further_Set(ground.ITType))
				|| RMG_Is_On_Farm(cell) || RMG_Is_On_Airport(cell))) {
				return(true);
			}
		}
	}
	return(false);
}


void Count_Roads(Counts & counts, std::vector<Cell> & loose)
{
	for (int y = 0; y < (int)MapCellStride; y++) {
		for (int x = 0; x < (int)MapCellStride; x++) {
			Cell const cell(x, y);
			Road road;
			if (!My_In_Radar(cell) || !Map.In_Local_Radar(cell) || !Find_Road(cell, road) || road.At != cell || road.Is == Kind::PATH || road.IsAtBridge) {
				continue;
			}
			counts.RoadPieces++;
			Size const size = road.Extent;
			int open = 0;
			int beyond = 0;
			bool is_beside_road = false;
			for (int side = 0; side < SIDES; side++) {
				Cell const next = cell + Cell(Step(side).X * (side == EAST ? size.Width : 1), Step(side).Y * (side == SOUTH ? size.Height : 1));
				if ((road.Open & Bit(side)) == 0) {
					is_beside_road |= My_In_Radar(next) && Is_Road_Cell(Map[next]);
					continue;
				}
				open++;
				if (!My_In_Radar(next) || !Map.In_Local_Radar(next) || Is_Road_Cell(Map[next]) || Is_Tunnel_Cell(Map[next]) || Map[next].Is_Tile_Pavement()
					|| Map[next].Is_Tile_Misc_Pavement() || Map[next].Cell_Building() != NULL) {
					beyond++;
				}
			}
			if (open > beyond) {
				counts.Broken += open - beyond;
				loose.push_back(cell);
			}
			if (open <= 1) {
				counts.Ends++;
				if (!is_beside_road && !Is_End_Anchored(cell)) {
					counts.LooseEnds++;
					loose.push_back(cell);
				}
			}
		}
	}
}


void Count_Nets(Counts & counts)
{
	std::vector<unsigned char> seen((size_t)MapCellStride * MapCellStride);
	std::vector<Cell> open;
	for (int y = 1; y < (int)MapCellStride - 1; y++) {
		for (int x = 1; x < (int)MapCellStride - 1; x++) {
			int size = 0;
			auto visit = [&](Cell const & cell) {
				size_t const at = (size_t)cell.Y * MapCellStride + cell.X;
				if (seen[at] == 0 && My_In_Radar(cell) && (Is_Road_Cell(Map[cell]) || Is_Tunnel_Cell(Map[cell]))) {
					seen[at] = 1;
					size++;
					open.push_back(cell);
				}
			};
			visit(Cell(x, y));
			while (!open.empty()) {
				Cell const cell = open.back();
				open.pop_back();
				for (int side = 0; side < SIDES; side++) {
					visit(cell + Cell(Step(side).X, Step(side).Y));
				}
			}
			if (size >= 3) counts.Nets++;
		}
	}
}


// The straight walls: rock cells in a row whose neighbors on one side are none.
template<class IsWall>
void Count_Walls(int & longest, int & walls, IsWall && is_wall)
{
	for (int along = 0; along < 2; along++) {
		for (int face = -1; face <= 1; face += 2) {
			for (int line = 1; line < (int)MapCellStride - 1; line++) {
				int run = 0;
				for (int i = 1; i < (int)MapCellStride; i++) {
					Cell const cell = along == 0 ? Cell(i, line) : Cell(line, i);
					Cell const beside = along == 0 ? Cell(i, line + face) : Cell(line + face, i);
					if (My_In_Radar(cell) && My_In_Radar(beside) && is_wall(Map[cell]) && !is_wall(Map[beside])) {
						run++;
						continue;
					}
					longest = std::max(longest, run);
					if (run >= LONG_WALL) walls++;
					run = 0;
				}
			}
		}
	}
}


bool Write_Bitmap(std::string const & path, int width, int height, std::vector<Rgb> const & pixels)
{
	int const stride = (width * 3 + 3) & ~3;
	unsigned char head[54] = {'B', 'M'};
	auto put = [&head](int at, int value) {
		for (int i = 0; i < 4; i++) head[at + i] = (unsigned char)((unsigned)value >> (8 * i));
	};
	put(2, 54 + stride * height);
	put(10, 54);
	put(14, 40);
	put(18, width);
	put(22, height);
	head[26] = 1;
	head[28] = 24;
	put(34, stride * height);

	FILE * file = fopen(path.c_str(), "wb");
	if (file == NULL) return(false);
	bool is_written = fwrite(head, sizeof(head), 1, file) == 1;
	std::vector<unsigned char> row((size_t)stride);
	for (int y = height - 1; y >= 0 && is_written; y--) {
		for (int x = 0; x < width; x++) {
			Rgb const & pixel = pixels[(size_t)y * width + x];
			row[(size_t)x * 3] = pixel.B;
			row[(size_t)x * 3 + 1] = pixel.G;
			row[(size_t)x * 3 + 2] = pixel.R;
		}
		is_written = fwrite(row.data(), row.size(), 1, file) == 1;
	}
	return(fclose(file) == 0 && is_written);
}


// The preview as the menu shows it, from the file the generator wrote.
void Write_Preview(std::string const & raw, std::string const & path)
{
	MapPreviewClass preview;
	if (!preview.Read_Raw(raw.c_str())) return;
	XSurface * const surface = preview.Get_Preview_Surface();
	int const width = surface->Get_Width();
	int const height = surface->Get_Height();
	unsigned char const * const base = (unsigned char const *)surface->Lock();
	if (base == NULL) return;
	std::vector<Rgb> pixels((size_t)width * height);
	for (int y = 0; y < height; y++) {
		unsigned short const * const row = (unsigned short const *)(base + y * surface->Stride());
		for (int x = 0; x < width; x++) {
			unsigned const value = row[x];
			pixels[(size_t)y * width + x] = {(unsigned char)((value >> 11) * 255 / 31), (unsigned char)(((value >> 5) & 63) * 255 / 63), (unsigned char)((value & 31) * 255 / 31)};
		}
	}
	surface->Unlock();
	Write_Bitmap(path, width, height, pixels);
}


// Every cell a diamond as in the battlefield, brighter the higher it lies.
bool Write_Plan(std::string const & path, std::vector<RMGShoreFit::Cut> const & cuts, std::vector<Cell> const & loose)
{
	int left = INT_MAX;
	int right = INT_MIN;
	int top = INT_MAX;
	int bottom = INT_MIN;
	std::vector<Cell> cells;
	for (int y = 0; y < (int)MapCellStride; y++) {
		for (int x = 0; x < (int)MapCellStride; x++) {
			if (My_In_Radar(Cell(x, y)) && Map.In_Local_Radar(Cell(x, y), false)) {
				cells.push_back(Cell(x, y));
				left = std::min(left, x - y);
				right = std::max(right, x - y);
				top = std::min(top, x + y);
				bottom = std::max(bottom, x + y);
			}
		}
	}
	if (cells.empty()) return(false);

	int const half = (right - left > 500) ? 2 : 4;		// of a diamond's height; it is twice as wide
	int const width = (right - left + 2) * half * 2;
	int const height = (bottom - top + 2) * half;
	std::vector<Rgb> pixels((size_t)width * height, Rgb{0, 0, 0});
	auto diamond = [&](Cell const & cell, Rgb const & color, int size) {
		int const middle_x = (cell.X - cell.Y - left + 1) * half * 2;
		int const middle_y = (cell.X + cell.Y - top + 1) * half;
		for (int y = -size; y < size; y++) {
			int const reach = 2 * (y < 0 ? size + y + 1 : size - y);
			for (int x = -reach; x < reach; x++) {
				int const at_x = middle_x + x;
				int const at_y = middle_y + y;
				if (at_x >= 0 && at_y >= 0 && at_x < width && at_y < height) pixels[(size_t)at_y * width + at_x] = color;
			}
		}
	};
	for (Cell const & cell : cells) {
		CellClass & ground = Map[cell];
		Rgb color = Color_Of(ground);
		int const light = 82 + 6 * std::min((int)ground.Height, 16);		// percent
		auto lit = [light](unsigned char value) { return((unsigned char)std::min(255, value * light / 100)); };
		color = {lit(color.R), lit(color.G), lit(color.B)};
		diamond(cell, color, half);
	}
	for (RMGShoreFit::Cut const & cut : cuts) diamond(Cell(cut.X, cut.Y), SHORE_CUT, half);
	for (Cell const & cell : loose) diamond(cell, LOOSE_END, half);
	for (int i = 0; i < RandomMapGen.SeedData.Start_Count(); i++) diamond(Scen->Get_Waypoint_Cell(i), START, half * 3);
	return(Write_Bitmap(path, width, height, pixels));
}


bool Apply(RMGBench::Entry const & entry, MapSeedClass & data, std::string & fault)
{
	data.Biome = entry.Theater;
	data.Width = entry.Width;
	data.Height = entry.Height;
	data.NumPlayers = entry.Players;
	data.Seed = entry.Seed;
	data.Symmetry = MapSeedClass::Default_Symmetry_For_Players(entry.Players);
	data.Hills = 50;
	data.Cliffs = 50;
	data.WaterAmount = 50;
	data.Tiberium = 50;
	data.TiberiumLayout = 50;
	data.Vegetation = 50;
	data.Cities = 50;
	data.Accessibility = 50;
	data.Time = TIME_OF_DAY_AFTERNOON;
	data.VeinholeMonsters = 0;
	data.TiberiumWildlife = 0;
	data.TechStructures = 4;
	data.UseTechStructures = true;
	data.UseIonStorms = false;
	data.UseBlueTiberium = true;
	data.UseTransitions = false;

	struct Name
	{
		char const * Is;
		int * Value;
	};
	Name const numbers[] = {
		{"Time", &data.Time}, {"RegionSize", &data.Cliffs}, {"Ruggedness", &data.Hills}, {"Accessibility", &data.Accessibility}, {"WaterAmount", &data.WaterAmount},
		{"Tiberium", &data.Tiberium}, {"TiberiumLayout", &data.TiberiumLayout}, {"Vegetation", &data.Vegetation},
		{"UrbanPresence", &data.Cities}, {"VeinholeMonsters", &data.VeinholeMonsters}, {"TiberiumWildlife", &data.TiberiumWildlife},
		{"TechStructures", &data.TechStructures}, {"Symmetry", &data.Symmetry}, {"Cliffs", &data.Cliffs}
	};
	struct Switch
	{
		char const * Is;
		bool * Value;
	};
	Switch const switches[] = {
		{"UseTechStructures", &data.UseTechStructures}, {"UseIonStorms", &data.UseIonStorms}, {"UseBlueTiberium", &data.UseBlueTiberium},
		{"UseTransitions", &data.UseTransitions}
	};
	for (auto const & [name, value] : entry.Settings) {
		bool is_known = false;
		for (Name const & number : numbers) {
			if (RMGBench::Is_Same(name, number.Is)) {
				*number.Value = value;
				is_known = true;
			}
		}
		for (Switch const & setting : switches) {
			if (RMGBench::Is_Same(name, setting.Is)) {
				*setting.Value = value != 0;
				is_known = true;
			}
		}
		if (!is_known) {
			fault = "unknown setting " + name;
			return(false);
		}
	}
	data.Fixup_Settings();
	return(true);
}


// Builds the map, reporting an access violation instead of ending the process.
bool Build(char const * path, bool & is_built)
{
	__try {
		is_built = Render_Random_Map_Preview(path, MapGen_Call_Back);
	} __except (GetExceptionCode() == EXCEPTION_ACCESS_VIOLATION ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
		is_built = false;
		return(false);
	}
	return(true);
}


bool Is_Tokyo_Rail_Building_Name(char const * name)
{
	if (name == NULL) return(false);
	static char const * const PREFIXES[] = {
		"TKSTNH", "TKTERM", "TKDEPO", "JPSTNG", "JPDEPO", "JPFRGT", "JPGATE", "JPSIGT", "JPTRAC"
	};
	for (char const * pfx : PREFIXES) {
		if (_strnicmp(name, pfx, std::strlen(pfx)) == 0) {
			return(true);
		}
	}
	return(false);
}


bool Show(int number, std::string const & folder, bool write_full_map)
{
	Counts counts;
	int sets[HalfCliff::FURTHER_COUNT] = {};
	int footbridges = 0;
	int low = 0;
	int high = 0;
	int elev_tunnel_mouths = 0;
	std::vector<Cell> loose;
	Count_Roads(counts, loose);
	Count_Nets(counts);
	Count_Walls(counts.FullWall, counts.FullWalls, [](CellClass const & cell) { return(cell.Is_Tile_Cliff() && !cell.Is_Half_Cliff_Rock()); });
	Count_Walls(counts.HalfWall, counts.HalfWalls, [](CellClass const & cell) { return(cell.Is_Half_Cliff_Rock()); });

	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		int const set = IsometricTileTypeClass::Further_Set(cptr->ITType);
		if (set >= 0 && set < HalfCliff::FURTHER_COUNT) {
			sets[set]++;
			if (set == HalfCliff::FURTHER_SMALL_BRIDGES) {
				int const piece = (int)cptr->ITType - HalfCliff::FURTHER_SETS[set].FirstTile;
				if (HalfCliff::Road_Over_Bridge(piece) == HalfCliff::FURTHER_FOOTPATHS) footbridges++;
			}
			if (HalfCliff::Is_ElevRail_Tunnel(set) && cptr->SubTile == 4) {
				elev_tunnel_mouths++;
			}
		}
		if (Overlay_Is_Any_Low_Bridge(cptr->Overlay)) low++;
		if (cptr->Is_Tile_High_Bridge()) high++;
		if (cptr->Overlay >= OVERLAY_TRAIN_01 && cptr->Overlay <= OVERLAY_TRAIN_16) {
			counts.Tracks++;
			if ((cptr->Overlay == OVERLAY_TRAIN_03 || cptr->Overlay == OVERLAY_TRAIN_04)
				&& (set == HalfCliff::FURTHER_WIDE_ROADS || set == HalfCliff::FURTHER_NARROW_ROADS
					|| HalfCliff::Is_Crosswalk_Set(set) || cptr->Is_Tile_Paved_Road() || cptr->Is_Tile_Dirt_Road())) {
				counts.Crossings++;
			}
		}
		if (cptr->Overlay == OVERLAY_ELEVRAIL_HALF || cptr->Overlay == OVERLAY_ELEVRAIL_MAX) {
			counts.Viaduct++;
		} else if (cptr->Overlay == OVERLAY_ELEVRAIL_RAMP) {
			counts.ErailRamps++;
		}
		counts.Rails += (cptr->Land_Type() == LAND_RAILROAD || cptr->Is_Overlay_Elevated_Rail()) ? 1 : 0;
		counts.Bridges += Is_Bridge_Cell(*cptr) ? 1 : 0;
		counts.Tunnels += Is_Tunnel_Cell(*cptr) ? 1 : 0;
		counts.Quays += Is_Quay_Set(set) ? 1 : 0;
		counts.Farms += Is_Any(set, HalfCliff::FURTHER_PLOUGH_X, HalfCliff::FURTHER_CRANBERRIES) ? 1 : 0;
		counts.Logged += Is_Any(set, HalfCliff::FURTHER_LOG_CUT, HalfCliff::FURTHER_LOG_RUT) ? 1 : 0;
		counts.ShoreCells += cptr->Is_Tile_Shore() ? 1 : 0;
	}
	counts.ElevTunnels = elev_tunnel_mouths / 2;
	for (int i = 0; i < Terrains.Count(); i++) {
		TerrainClass const * t = Terrains[i];
		if (t != NULL && t->Class != NULL && t->Class->IsRailPillar) {
			counts.Piers++;
		}
	}
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const * b = Buildings[i];
		if (b != NULL && b->Class != NULL && Is_Tokyo_Rail_Building_Name(b->Class->Name())) {
			counts.RailBldgs++;
		}
	}
	std::vector<RMGShoreFit::Cut> const cuts = RMG_Shore_Cuts();
	counts.ShoreCuts = (int)cuts.size();

	std::string const name = folder + "RANDOMMAP_" + std::to_string(number);
	bool const is_drawn = Write_Plan(name + "_PLAN.BMP", cuts, loose);
	Write_Preview(name + ".pv4", name + "_PREVIEW.BMP");
	remove((name + ".pv4").c_str());

	// The map as it stands, for a search outside the game (or full playable scenario when WriteFullMap=yes).
	if (write_full_map) {
		Write_Scenario_INI((name + ".MAP").c_str(), true);
	} else {
		CCINIClass map;
		Map.Write_INI(map);
		OverlayClass::Write_INI(map);
		RawFileClass file((name + ".MAP").c_str());
		map.Save(file, true);
	}

	DebugString("[RANDOMMAP] roads n=%d pieces=%d nets=%d ends=%d loose=%d broken=%d\n",
		number, counts.RoadPieces, counts.Nets, counts.Ends, counts.LooseEnds, counts.Broken);
	DebugString("[RANDOMMAP] ground n=%d shore=%d cuts=%d full_wall=%d full_walls=%d half_wall=%d half_walls=%d\n",
		number, counts.ShoreCells, counts.ShoreCuts, counts.FullWall, counts.FullWalls, counts.HalfWall, counts.HalfWalls);
	// Count the retained map once, after retries and pruning. Keys are theater set numbers.
	std::string used;
	for (int i = 0; i < HalfCliff::FURTHER_COUNT; i++) {
		if (sets[i]) used += " s" + std::to_string(HalfCliff::FURTHER_SETS[i].Set) + "=" + std::to_string(sets[i]);
	}
	DebugString("[RANDOMMAP] features n=%d low=%d high=%d footbridges=%d%s\n", number, low, high, footbridges, used.c_str());
	DebugString("[RANDOMMAP] rails n=%d tracks=%d viaduct=%d erail_ramps=%d elev_tunnels=%d piers=%d rail_bldgs=%d crossings=%d\n",
		number, counts.Tracks, counts.Viaduct, counts.ErailRamps, counts.ElevTunnels, counts.Piers, counts.RailBldgs, counts.Crossings);
	DebugString("[RANDOMMAP] works n=%d rails=%d bridges=%d tunnels=%d quays=%d farms=%d logged=%d houses=%d trees=%d plan=%d\n",
		number, counts.Rails, counts.Bridges, counts.Tunnels, counts.Quays, counts.Farms, counts.Logged, Buildings.Count(), Terrains.Count(), is_drawn ? 1 : 0);
	return(counts.Tracks + counts.Viaduct + counts.ErailRamps > 0);
}

}


bool RMGBench::Run(CCINIClass const & ini)
{
	auto value_of = [&ini](std::string const & key) {
		std::string const value = ini.Get_String("Bench", key.c_str());
		return(value.empty() ? std::string(ini.Get_String("Benchmark", key.c_str())) : value);
	};

	std::string folder = value_of("ShotDir");
	if (!folder.empty() && folder.back() != '/' && folder.back() != '\\') folder += '\\';

	bool is_any = false;
	bool const write_full_map = Is_Same(value_of("WriteFullMap"), "yes");
	int built = 0;
	int asked = 0;
	int rail_survived = 0;
	for (int number = 0; number < MOST; number++) {
		std::string const text = value_of("RandomMap" + std::to_string(number));
		if (text.empty()) continue;
		is_any = true;
		asked++;
		Entry entry;
		std::string fault;
		MapSeedClass & data = RandomMapGen.SeedData;
		if (!Read_Entry(text, entry, fault) || !Apply(entry, data, fault)) {
			DebugString("[RANDOMMAP] unreadable n=%d '%s': %s\n", number, text.c_str(), fault.c_str());
			continue;
		}
		DebugString("[RANDOMMAP] begin n=%d theater=%s size=%d,%d players=%d seed=%d revision=%d ruggedness=%d access=%d water=%d tiberium=%d layout=%d vegetation=%d cities=%d hills=%d symmetry=%d tech=%d\n",
			number, THEATERS[data.Biome], data.Width, data.Height, data.NumPlayers, data.Seed, RMG_OUTPUT_REVISION, data.Cliffs, data.Accessibility, data.WaterAmount,
			data.Tiberium, data.TiberiumLayout, data.Vegetation, data.Cities, data.Hills, data.Symmetry, data.TechStructures);

		// Each map as from a fresh start, so that the order of the list does not matter.
		RandomMapGen.Forget_Kept_Map();
		int const scenario_init = ScenarioInit;
		RMGProgressPercent = 0;
		FrameProf::Cycles_To_Ms(0);
		unsigned long long const cycles = FrameProf::Thread_Cycles();
		unsigned const began = Spawner_Render_Clock_Ms();
		bool is_built = false;
		bool const survived = Build((folder + "RANDOMMAP_" + std::to_string(number) + ".pv4").c_str(), is_built);
		unsigned const took = Spawner_Render_Clock_Ms() - began;
		double const cpu = FrameProf::Cycles_To_Ms(FrameProf::Thread_Cycles() - cycles);
		if (!survived) {
			ScenarioInit = scenario_init;
			RandomMapGen.Cleanup();
		}
		if (is_built) {
			built++;
			if (Show(number, folder, write_full_map)) {
				rail_survived++;
			}
		}
		DebugString("[RANDOMMAP] end n=%d result=%s starts=%d/%d joined=%d bare=%d ms=%u cpu=%.0f map=%016llX\n",
			number, !survived ? "crashed" : is_built ? "built" : "failed", RandomMapGen.StartsPlaced, data.Start_Count(), is_built ? RMG_Joined_Starts() : 0,
			RMGHoleCount.LeftPixels, took, cpu, is_built ? RMG_Map_Checksum() : 0ull);
	}
	if (is_any) {
		DebugString("[RANDOMMAP] done asked=%d built=%d rail_survival=%d/%d\n", asked, built, rail_survived, built);
	}
	return(is_any && !Is_Same(value_of("RandomMapThenPlay"), "yes"));
}
