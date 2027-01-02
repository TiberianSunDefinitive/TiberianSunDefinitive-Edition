/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Engine-integrated passes for cohesive RMG vehicular road networks: compact RMGRoads hamlets,
// post-tunnel road stitching, DRSLPE dirt-road slope stamping, and vehicular dead-end stitch & prune.
// Every pass is gated behind Rulesets::Is_Definitive() && RandomMapGen.SeedData.Is_Mended() && !Session.IsWDT
// and uses its own deterministic Random2Class stream so Scen->RandomNumber and WDT/Classic seeds stay unchanged.

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "dbgprint.h"
#include "gamemode.h"
#include "globals.h"
#include "halfcliff.h"
#include "house.h"
#include "houstype.h"
#include "inline.h"
#include "isotype.h"
#include "overlay.hh"
#include "ramp.hh"
#include "rmghut.h"
#include "rmgnearcells.h"
#include "rmgplace.h"
#include "rmgroadlay.h"
#include "rmgroadnet.h"
#include "rmgtunnels.h"
#include "session.h"
#include "smudge.hh"
#include "tube.h"
#include "tunnelset.h"

#include <algorithm>
#include <climits>
#include <map>
#include <queue>
#include <vector>


bool RMG_Dirt_Road_Connects(CellClass const & cell, FacingType facing);


namespace {

using namespace RMGPlace;
using namespace RMGRoads;

bool Is_RoadNet_Active(void)
{
	return(Rulesets::Is_Definitive() && RandomMapGen.SeedData.Is_Mended() && !Session.IsWDT);
}


int Copies(void)
{
	return(RMGSymmetry::Copy_Count(Symmetry()));
}


Cell Beside(Cell const & cell, int side, int cells = 1)
{
	return(cell + Cell(Step(side).X * cells, Step(side).Y * cells));
}


bool Is_Dirt_Road_Or_Slope(CellClass const & cell)
{
	if (cell.Is_Tile_Dirt_Road()) {
		return(true);
	}
	IsometricTileType const slopes = IsometricTileTypeClass::DirtRoadSlopes;
	return(slopes != ISOTILE_INVALID && cell.ITType >= slopes && cell.ITType < slopes + DIRT_ROAD_SLOPES_COUNT);
}


bool Is_Aligned_Dirt_Road(Road const & road, int dx, int dy, CellClass const & cell)
{
	if (abs(dx) + abs(dy) != 1 || !Is_Dirt_Road_Or_Slope(cell) || cell.Land_Type() != LAND_ROAD) return(false);
	int const side = dx ? (dx > 0 ? EAST : WEST) : (dy > 0 ? SOUTH : NORTH);
	return ((road.Open & Bit(side)) != 0 || road.Open == Bit(Opposite(side)))
		&& RMG_Dirt_Road_Connects(cell, FacingType(2 * Opposite(side)));
}


// Is this cell a vehicular RMGRoads piece (Set 103 WIDE or Set 104 NARROW)? Never matches footpaths (105) or other further sets.
bool Find_Vehicular_Road(Cell const & cell, Road & road, int & piece_out)
{
	piece_out = NO_PIECE;
	if (!My_In_Radar(cell)) {
		return(false);
	}
	CellClass const & ground = Map[cell];
	int const set = IsometricTileTypeClass::Further_Set(ground.ITType);
	if (set != HalfCliff::FURTHER_WIDE_ROADS && set != HalfCliff::FURTHER_NARROW_ROADS) {
		return(false);
	}
	if (!Find_Road(cell, road) || road.IsAtBridge) {
		return(false);
	}
	if (road.Is != Kind::WIDE && road.Is != Kind::NARROW) {
		return(false);
	}
	piece_out = (int)ground.ITType - HalfCliff::FURTHER_SETS[set].FirstTile;
	return(piece_out >= 0 && piece_out < MEETS);
}


bool Is_On_Planned_Rail(Road const & road, int piece)
{
	int const wide = Cells_Wide(road.Is);
	Size const sz = Piece_Size(piece, wide);
	for (int dy = 0; dy < sz.Height; dy++) {
		for (int dx = 0; dx < sz.Width; dx++) {
			if (RMG_Is_Planned_Rail(Cell(road.At.X + dx, road.At.Y + dy))) {
				return(true);
			}
		}
	}
	return(false);
}


// Is this vehicular road piece sitting at a valid terminal anchor (map edge, building/hamlet, bridge, tunnel mouth, coast way, or another vehicular road)?
bool Is_Vehicular_Anchor(Road const & road, int piece, NearCells const & by_building)
{
	int const wide = Cells_Wide(road.Is);
	Size const sz = Piece_Size(piece, wide);
	for (int dy = 0; dy < sz.Height; dy++) {
		for (int dx = 0; dx < sz.Width; dx++) {
			Cell const cell(road.At.X + dx, road.At.Y + dy);
			if (!Map.In_Local_Radar(cell) || RMG_Is_On_Farm(cell) || RMG_Is_On_Airport(cell)) {
				return(true);
			}
			// Within 2 cells of playable map edge.
			for (int side = 0; side < SIDES; side++) {
				if (!Map.In_Local_Radar(Beside(cell, side, 2))) {
					return(true);
				}
			}
			// Near a building/hamlet (Chebyshev <= 4).
			if (by_building.Is_Near(cell)) {
				return(true);
			}
			// Adjacent/near a bridge, tunnel mouth, coast way, or cross-system vehicular road.
			for (int ny = -3; ny <= 3; ny++) {
				for (int nx = -3; nx <= 3; nx++) {
					Cell const nb = cell + Cell(nx, ny);
					if (!My_In_Radar(nb)) continue;
					int const dist = std::max(abs(nx), abs(ny));
					CellClass const & g = Map[nb];
					int const fset = IsometricTileTypeClass::Further_Set(g.ITType);
					if (dist <= 3) {
						if (fset == HalfCliff::FURTHER_LIT_ROAD_TUNNELS || fset == HalfCliff::FURTHER_ROCK_ROAD_TUNNELS || g.Has_Tunnel()) {
							return(true);
						}
					}
					if (dist <= 2) {
						if (RMG_Is_On_Farm(nb) || RMG_Is_On_Airport(nb)
							|| Overlay_Is_Any_Low_Bridge(g.Overlay) || g.Is_Tile_High_Bridge() || g.IsBridgeDeck || g.IsUnderBridge
							|| RMGRoadNet::Is_Road_Terminal(fset, (int)g.ITType)) {
							return(true);
						}
					}
					if (dist == 1) {
						if (g.Is_Tile_Paved_Road() || g.Is_Tile_Paved_Road_End() || g.Is_Tile_Paved_Road_Slope() || Is_Aligned_Dirt_Road(road, nx, ny, g)) {
							return(true);
						}
						Road other;
						int other_piece = NO_PIECE;
						if (Find_Vehicular_Road(nb, other, other_piece) && other.Is != road.Is) {
							return(true);
						}
					}
				}
			}
		}
	}
	return(false);
}


std::vector<Cell> Gather_NonHut_Building_Cells(void)
{
	std::vector<Cell> cells;
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const * b = Buildings[i];
		if (b == NULL || b->IsInLimbo || b->Class == NULL || b->Class->IsBridgeRepairHut) {
			continue;
		}
		Cell const base = b->Get_Coord().As_Cell();
		for (Cell const * off = b->Class->Occupy_List(true); *off != REFRESH_EOL; off++) {
			Cell const c = base + *off;
			if (My_In_Radar(c)) {
				cells.push_back(c);
			}
		}
	}
	return(cells);
}


struct PieceRecord
{
	Road Info;
	int Piece = NO_PIECE;
};


void Build_RMGRoads_Graph(
	std::vector<PieceRecord> & records,
	std::vector<RMGRoadNet::RoadNode> & nodes,
	std::map<std::pair<int, int>, int> & cell_to_node,
	NearCells const & by_building)
{
	records.clear();
	nodes.clear();
	cell_to_node.clear();

	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		Road road;
		int piece = NO_PIECE;
		if (!Find_Vehicular_Road(cell, road, piece) || road.At != cell) {
			continue;
		}
		int const id = (int)records.size();
		records.push_back({road, piece});

		RMGRoadNet::RoadNode node;
		node.X = road.At.X;
		node.Y = road.At.Y;
		node.System = (road.Is == Kind::WIDE) ? RMGRoadNet::RoadSystem::WIDE : RMGRoadNet::RoadSystem::NARROW;
		node.OpenSides = road.Open;
		node.IsTerminalAnchor = Is_Vehicular_Anchor(road, piece, by_building);
		node.CanPrune = !(RandomMapGen.SeedData.Biome == BIOME_TOKYO && piece <= 1 && Is_On_Planned_Rail(road, piece));
		nodes.push_back(node);

		Size const sz = Piece_Size(piece, Cells_Wide(road.Is));
		for (int dy = 0; dy < sz.Height; dy++) {
			for (int dx = 0; dx < sz.Width; dx++) {
				cell_to_node[{road.At.X + dx, road.At.Y + dy}] = id;
			}
		}
	}

	for (int i = 0; i < (int)records.size(); i++) {
		Road const & road = records[i].Info;
		int const wide = Cells_Wide(road.Is);
		Size const sz = Piece_Size(records[i].Piece, wide);
		for (int side = 0; side < SIDES; side++) {
			if ((road.Open & Bit(side)) == 0) continue;
			int const probe_x = (side == EAST) ? road.At.X + sz.Width : (side == WEST) ? road.At.X - 1 : road.At.X;
			int const probe_y = (side == SOUTH) ? road.At.Y + sz.Height : (side == NORTH) ? road.At.Y - 1 : road.At.Y;
			auto it = cell_to_node.find({probe_x, probe_y});
			if (it == cell_to_node.end() || it->second == i) continue;
			int const nb = it->second;
			if (records[nb].Info.Is != road.Is) continue;
			if ((records[nb].Info.Open & Bit(Opposite(side))) == 0) continue;
			if (std::find(nodes[i].Neighbors.begin(), nodes[i].Neighbors.end(), nb) == nodes[i].Neighbors.end()) {
				nodes[i].Neighbors.push_back(nb);
			}
		}
	}
}


int Distance_To_Playable_Edge(Cell const & cell, int max_dist)
{
	int best = INT_MAX;
	for (int side = 0; side < SIDES; side++) {
		for (int d = 1; d <= max_dist; d++) {
			Cell const at = Beside(cell, side, d);
			if (!Map.In_Local_Radar(at)) {
				if (My_In_Radar(Beside(cell, side, d + 2))) {
					best = std::min(best, d);
				}
				break;
			}
		}
	}
	return(best == INT_MAX ? -1 : best);
}


void Add_Nearby_Edge_Gates(std::vector<Gate> & gates, Kind kind, Cell const & center, int reach)
{
	int const wide = Cells_Wide(kind);
	int const min_x = std::max(0, center.X - reach);
	int const max_x = std::min((int)MapCellStride - 1, center.X + reach);
	int const min_y = std::max(0, center.Y - reach);
	int const max_y = std::min((int)MapCellStride - 1, center.Y + reach);
	for (int y = min_y; y <= max_y; y++) {
		for (int x = min_x; x <= max_x; x++) {
			Cell const cell(x, y);
			if (!Map.In_Local_Radar(cell)) continue;
			for (int side = 0; side < SIDES; side++) {
				Cell const out = Beside(cell, side, 3);
				if (!Map.In_Local_Radar(Beside(cell, side)) && My_In_Radar(out)) {
					if (wide == 1 || My_In_Radar(out + Cell(1, 1))) {
						Add_Ends(gates, out, Bit(Opposite(side)));
					}
				}
			}
		}
	}
}


bool Should_Keep_Inviolate(Cell const & cell)
{
	CellClass const & g = Map[cell];
	if (g.Overlay != OVERLAY_NONE || g.Cell_Occupier() != NULL || g.Is_Tile_Cliff() || g.Is_Tile_Shore() || g.Is_Tile_With_Water()
		|| g.IsUnderBridge || g.IsBridgeDeck || g.Is_Tile_High_Bridge()) {
		return(true);
	}
	return(false);
}


bool Is_Near_Remaining_Road_Or_Feature(Cell const & cell)
{
	for (int dy = -1; dy <= 1; dy++) {
		for (int dx = -1; dx <= 1; dx++) {
			Cell const nb = cell + Cell(dx, dy);
			if (!My_In_Radar(nb)) continue;
			CellClass const & g = Map[nb];
			if (g.Land_Type() == LAND_ROAD || g.Cell_Building() != NULL || g.Is_Tile_Cliff() || g.Is_Tile_Shore()) {
				return(true);
			}
		}
	}
	return(false);
}

bool Is_Piece_Externally_Linked(Road const & road, int piece)
{
	int const wide = Cells_Wide(road.Is);
	Size const sz = Piece_Size(piece, wide);
	for (int dy = 0; dy < sz.Height; dy++) {
		for (int dx = 0; dx < sz.Width; dx++) {
			Cell const cell(road.At.X + dx, road.At.Y + dy);
			if (!Map.In_Local_Radar(cell) || RMG_Is_On_Farm(cell) || RMG_Is_On_Airport(cell)) {
				return(true);
			}
			for (int side = 0; side < SIDES; side++) {
				if (!Map.In_Local_Radar(Beside(cell, side, 2))) {
					return(true);
				}
			}
			for (int ny = -2; ny <= 2; ny++) {
				for (int nx = -2; nx <= 2; nx++) {
					Cell const nb = cell + Cell(nx, ny);
					if (!My_In_Radar(nb)) continue;
					int const dist = std::max(abs(nx), abs(ny));
					CellClass const & g = Map[nb];
					int const fset = IsometricTileTypeClass::Further_Set(g.ITType);
					if (dist <= 2) {
						if (RMG_Is_On_Farm(nb) || RMG_Is_On_Airport(nb)
							|| Overlay_Is_Any_Low_Bridge(g.Overlay) || g.Is_Tile_High_Bridge() || g.IsBridgeDeck || g.IsUnderBridge
							|| g.Has_Tunnel()
							|| RMGRoadNet::Is_Road_Terminal(fset, (int)g.ITType)) {
							return(true);
						}
					}
					if (dist == 1) {
						if (g.Is_Tile_Paved_Road() || g.Is_Tile_Paved_Road_End() || g.Is_Tile_Paved_Road_Slope() || Is_Aligned_Dirt_Road(road, nx, ny, g)) {
							return(true);
						}
					}
				}
			}
		}
	}
	return(false);
}


// Does a road that is open towards this cell go on there, be it only up to a house or out of the map? On bare ground it does not.
bool Leads_On(Cell const & cell)
{
	if (!My_In_Radar(cell) || !Map.In_Local_Radar(cell) || RMG_Is_On_Farm(cell) || RMG_Is_On_Airport(cell)) {
		return(true);
	}
	CellClass const & ground = Map[cell];
	return((ground.Land_Type() == LAND_ROAD && !ground.Is_Tile_Footpath()) || ground.Is_Tile_Pavement() || ground.Is_Tile_Misc_Pavement() || ground.Cell_Building() != NULL
		|| ground.Is_Bridge_Here() || ground.IsUnderBridge || ground.Is_Tile_High_Bridge() || Overlay_Is_Any_Low_Bridge(ground.Overlay)
		|| ground.Has_Tunnel() || RMGRoadNet::Is_Road_Terminal(IsometricTileTypeClass::Further_Set(ground.ITType), (int)ground.ITType));
}


void Clear_Record_Tiles(PieceRecord const & rec, std::vector<Cell> & cleared_cells)
{
	Size const sz = Piece_Size(rec.Piece, Cells_Wide(rec.Info.Is));
	for (int dy = 0; dy < sz.Height; dy++) {
		for (int dx = 0; dx < sz.Width; dx++) {
			Cell const c(rec.Info.At.X + dx, rec.Info.At.Y + dy);
			if (My_In_Radar(c)) {
				int const ramp = Map[c].Ramp;
				Set_Tile(c, Is_Slope(rec.Piece) && ramp != RAMP_NONE ? IsometricTileTypeClass::RampStart + ramp - 1 : ISOTILE_NONE, 0);
				cleared_cells.push_back(c);
			}
		}
	}
}


}


bool RMG_Build_Compact_Hamlet(Cell const & center, unsigned hamlet_seed)
{
	if (!Is_RoadNet_Active() || !RMGRoads::Sets::From_Theater().Ready()) {
		return(false);
	}
	if (!My_In_Radar(center) || !Map.In_Local_Radar(center)) {
		return(false);
	}

	Random2Class rng(hamlet_seed);
	int const copies = Copies();
	std::vector<Cell> const starts = Start_Cells();
	int const base_height = Map[center].Height;

	// Build a compact crossroads (4 arms) or T-junction (3 arms) of Kind::NARROW (10..21 cells total).
	bool const is_cross = (rng(0, 1) == 0);
	int const missing = is_cross ? NO_SIDE : rng(0, 3);
	unsigned const center_open = is_cross ? ALL_SIDES : (ALL_SIDES & ~Bit(missing));

	Plan plan;
	plan.Is = Kind::NARROW;
	plan.Pieces.push_back({center.X, center.Y, Piece_For(center_open)});
	for (int side = 0; side < SIDES; side++) {
		if ((center_open & Bit(side)) == 0) continue;
		int const arm_len = rng(3, 5);
		int const straight = Piece_For(Bit(side) | Bit(Opposite(side)));
		for (int step = 1; step < arm_len; step++) {
			Cell const at = Beside(center, side, step);
			plan.Pieces.push_back({at.X, at.Y, straight});
		}
		Cell const tip = Beside(center, side, arm_len);
		int const end_cap = Piece_For(Bit(Opposite(side)));
		if (end_cap != NO_PIECE) {
			plan.Pieces.push_back({tip.X, tip.Y, end_cap});
		}
	}

	std::vector<Cell> const road_cells = Cells_Of(plan);
	size_t const own_count = road_cells.size() / (size_t)copies;
	for (Cell const & c : road_cells) {
		if (!My_In_Radar(c) || !Map.In_Local_Radar(c)) return(false);
		CellClass const & g = Map[c];
		MapRegionClass::CellData const & data = MapRegionClass::Get_Cell_Data(c);
		if (!g.Is_Tile_Clear() || g.Ramp != RAMP_NONE || g.Height != base_height
			|| g.Overlay != OVERLAY_NONE || g.Smudge != SMUDGE_NONE || g.Cell_Occupier() != NULL
			|| g.IsUnderBridge || g.IsBridgeDeck || data.Inviolate || data.StartGround
			|| Nearest(c, starts) <= 6) {
			return(false);
		}
	}
	// Keep symmetric copies separated.
	for (size_t i = 0; i < own_count; i++) {
		for (size_t k = own_count; k < road_cells.size(); k++) {
			if (abs(road_cells[i].X - road_cells[k].X) + abs(road_cells[i].Y - road_cells[k].Y) <= 2) {
				return(false);
			}
		}
	}

	static char const * const _rural_names[] = {
		"ABAN01", "ABAN02", "ABAN03", "ABAN04", "ABAN05",
		"ABAN06", "ABAN07", "ABAN08", "ABAN09", "ABAN10",
		"ABAN11", "ABAN12", "ABAN13", "ABAN14", "ABAN15",
		"CA0001", "CA0002", "CA0003", "CA0004", "CA0005",
		"CA0006", "CA0007", "CA0008", "CA0009", "CA0010",
		"CA0011", "CA0012", "CA0013", "CA0014", "CA0015",
		"CA0016", "CA0017", "CA0018", "CA0019", "CA0020",
		"CA0021", "CACHUR"
	};

	HouseClass * const neutral = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
	if (neutral == NULL) {
		return(false);
	}

	bool const is_arctic = (RandomMapGen.SeedData.Biome == BIOME_TUNDRA || RandomMapGen.SeedData.Biome == BIOME_TAIGA);
	int const first_name = is_arctic ? 0 : 15;
	int const total_names = (int)ARRAY_SIZE(_rural_names);
	RMGSymmetry::Mode const sym = Symmetry();

	std::vector<StructType> pool;
	for (int i = first_name; i < total_names; i++) {
		StructType const st = BuildingTypeClass::From_Name(_rural_names[i]);
		if (st == STRUCT_NONE) continue;
		BuildingTypeClass const * bt = BuildingTypes[st];
		if (bt == NULL || !RMGHut::Allowed_In_Town_Dressing(bt->IsBridgeRepairHut, false)) continue;
		if (bt->Width() > 3 || bt->Height() > 3) continue;
		if (sym == RMGSymmetry::Mode::FourWay && bt->Width() != bt->Height()) continue;
		pool.push_back(st);
	}
	if (pool.empty()) {
		return(false);
	}

	struct PlannedHouse
	{
		StructType Type;
		Cell At;
		int Width;
		int Height;
	};
	std::vector<PlannedHouse> houses;
	std::vector<Cell> taken_cells = road_cells;

	int const wanted_buildings = rng(3, 6);
	int const attempts = 48;
	for (int attempt = 0; attempt < attempts && (int)houses.size() < wanted_buildings && !pool.empty(); attempt++) {
		int const pick = rng(0, (int)pool.size() - 1);
		StructType const st = pool[pick];
		BuildingTypeClass const * bt = BuildingTypes[st];
		int const bw = bt->Width();
		int const bh = bt->Height();

		bool placed_one = false;
		for (int tries = 0; tries < 24 && !placed_one; tries++) {
			Cell const cand(center.X + rng(-6, 6), center.Y + rng(-6, 6));
			bool ok = true;
			std::vector<Cell> footprint_all;

			for (int copy = 0; copy < copies && ok; copy++) {
				Cell const anchor = Copy_Of(cand, bw, bh, copy);
				for (Cell const * off = bt->Occupy_List(true); *off != REFRESH_EOL && ok; off++) {
					Cell const occ = anchor + *off;
					if (!My_In_Radar(occ) || !Map.In_Local_Radar(occ)) {
						ok = false;
						break;
					}
					CellClass const & g = Map[occ];
					MapRegionClass::CellData const & data = MapRegionClass::Get_Cell_Data(occ);
					if (!g.Is_Tile_Clear() || g.Ramp != RAMP_NONE || g.Height != base_height
						|| g.Overlay != OVERLAY_NONE || g.Smudge != SMUDGE_NONE || g.Cell_Occupier() != NULL
						|| g.Land_Type() == LAND_ROCK || data.Inviolate || data.StartGround
						|| Nearest(occ, starts) <= 6) {
						ok = false;
						break;
					}
					if (Nearest(occ, taken_cells) <= 0) {
						ok = false;
						break;
					}
					footprint_all.push_back(occ);
				}
				// Ensure a 1-cell clearance from already planned houses and road cells so streets stay open.
				if (ok && Nearest(anchor, road_cells) > 3) {
					ok = false;
				}
				for (Cell const & f : footprint_all) {
					if (Nearest(f, road_cells) == 0) {
						ok = false;
						break;
					}
				}
			}
			// Keep building copies from overlapping each other.
			if (ok && copies > 1) {
				size_t const per_copy = footprint_all.size() / (size_t)copies;
				for (size_t i = 0; i < per_copy && ok; i++) {
					for (size_t k = per_copy; k < footprint_all.size(); k++) {
						if (abs(footprint_all[i].X - footprint_all[k].X) + abs(footprint_all[i].Y - footprint_all[k].Y) <= 1) {
							ok = false;
							break;
						}
					}
				}
			}
			if (ok) {
				RMGPlace::Piece rock;
				rock.Width = bw;
				rock.Height = bh;
				rock.Ground.assign((size_t)bw * bh, LAND_ROCK);
				if (!Is_Way_Left(cand, rock, true)) {
					ok = false;
				}
			}
			if (ok) {
				houses.push_back({st, cand, bw, bh});
				taken_cells.insert(taken_cells.end(), footprint_all.begin(), footprint_all.end());
				pool.erase(pool.begin() + pick);
				placed_one = true;
			}
		}
	}

	if ((int)houses.size() < 3) {
		return(false);
	}

	// Commit the hamlet road and its symmetric buildings.
	if (Lay_Road(plan).empty()) return(false);
	int unlimboed = 0;
	for (PlannedHouse const & h : houses) {
		BuildingTypeClass * const bt = BuildingTypes[h.Type];
		std::vector<Cell> emitted;
		for (int copy = 0; copy < copies; copy++) {
			Cell const anchor = Copy_Of(h.At, h.Width, h.Height, copy);
			if (std::find(emitted.begin(), emitted.end(), anchor) != emitted.end()) continue;
			emitted.push_back(anchor);
			BuildingClass * b = new BuildingClass(bt, neutral);
			if (b != NULL && b->Unlimbo(Coord(anchor, 0))) {
				b->Strength = b->Class->MaxStrength;
				b->Mark(MARK_CHANGE);
				for (Cell const * off = bt->Occupy_List(true); *off != REFRESH_EOL; off++) {
					Cell const occ = anchor + *off;
					if (My_In_Radar(occ)) {
						MapRegionClass::CellData::Set_Inviolate(occ);
						MapRegionClass::Get_Cell_Data(occ).HillFlat = true;
					}
				}
				unlimboed++;
			} else {
				delete b;
			}
		}
	}
	DebugString("[ROADNET] compact hamlet at %d,%d: %s (%d road cells), %d buildings (%d total with copies)\n",
		center.X, center.Y, is_cross ? "crossroads" : "T-junction", (int)own_count, (int)houses.size(), unlimboed);
	return(true);
}


void RMG_Stitch_Tunnel_Roads(unsigned terrain_seed)
{
	if (!Is_RoadNet_Active() || !RMGRoads::Sets::From_Theater().Ready()) {
		return;
	}
	(void)terrain_seed;
	int const REACH = 20;
	int const MOST = 26;

	std::vector<Cell> handled_mouths;
	int stitched = 0;

	for (int i = 0; i < Tubes.Count(); i++) {
		TubeClass const * tube = Tubes[i];
		if (tube == NULL || !My_In_Radar(tube->Enter)) continue;
		Cell const enter = tube->Enter;
		int const fset = IsometricTileTypeClass::Further_Set(Map[enter].ITType);
		if (fset != HalfCliff::FURTHER_LIT_ROAD_TUNNELS && fset != HalfCliff::FURTHER_ROCK_ROAD_TUNNELS) {
			continue;
		}
		if (Copies() > 1 && !Is_Own_Half(enter)) continue;
		if (Nearest(enter, handled_mouths) <= 3) continue;
		handled_mouths.push_back(enter);

		int const floor = IsometricTileTypeClass::Tunnel_At(Map[enter].ITType).Piece;
		if (floor < 0) continue;
		int side = 0;
		while (side < SIDES && RMGTunnels::Floor_Of(side) != floor) side++;
		if (side >= SIDES) continue;

		// Find road cells connected to this tunnel mouth within a short walk (its own approach stub).
		std::vector<Cell> stub;
		for (int dist = 1; dist <= 4; dist++) {
			Cell const probe = Beside(enter, side, dist);
			for (int lat = -1; lat <= 1; lat++) {
				Cell const c = probe + (Is_Along_X(side) ? Cell(0, lat) : Cell(lat, 0));
				Road road;
				int piece = NO_PIECE;
				if (Find_Vehicular_Road(c, road, piece)) {
					if (std::find(stub.begin(), stub.end(), c) == stub.end()) {
						stub.push_back(c);
					}
				}
			}
		}
		// BFS over vehicular roads connected to the mouth approach.
		for (size_t qi = 0; qi < stub.size() && stub.size() < 28; qi++) {
			Cell const cur = stub[qi];
			for (int s = 0; s < SIDES; s++) {
				Cell const nb = Beside(cur, s);
				Road road;
				int piece = NO_PIECE;
				if (Find_Vehicular_Road(nb, road, piece) && std::find(stub.begin(), stub.end(), nb) == stub.end()) {
					stub.push_back(nb);
				}
			}
		}
		// Already connected into a full vehicular network.
		if (stub.size() >= 24) continue;

		// Search for nearest external WIDE/NARROW road within 20 cells of the mouth or its stub.
		std::vector<Cell> targets;
		std::vector<Cell> const seeds = stub.empty() ? std::vector<Cell>{Beside(enter, side, 2)} : stub;
		int min_x = MapCellStride;
		int min_y = MapCellStride;
		int max_x = 0;
		int max_y = 0;
		for (Cell const & s : seeds) {
			min_x = std::min(min_x, std::max(0, s.X - REACH));
			min_y = std::min(min_y, std::max(0, s.Y - REACH));
			max_x = std::max(max_x, std::min((int)MapCellStride - 1, s.X + REACH));
			max_y = std::max(max_y, std::min((int)MapCellStride - 1, s.Y + REACH));
		}
		for (int y = min_y; y <= max_y; y++) {
			for (int x = min_x; x <= max_x; x++) {
				Cell const c(x, y);
				Road road;
				int piece = NO_PIECE;
				if (!Find_Vehicular_Road(c, road, piece)) continue;
				if (std::find(stub.begin(), stub.end(), c) != stub.end()) continue;
				if (Nearest(c, seeds) <= REACH) {
					targets.push_back(c);
				}
			}
		}
		if (targets.empty()) continue;

		Kind const preferred = (fset == HalfCliff::FURTHER_LIT_ROAD_TUNNELS) ? Kind::WIDE : Kind::NARROW;
		Kind const kinds[2] = {preferred, preferred == Kind::WIDE ? Kind::NARROW : Kind::WIDE};
		int const tries = (preferred == Kind::WIDE) ? 2 : 1;
		for (int t = 0; t < tries; t++) {
			Kind const kind = kinds[t];
			if (!Is_Kind_There(kind)) continue;
			Order order;
			order.Is = kind;
			order.Least = 2;
			order.Most = MOST;
			order.AllowWaterBridges = true;
			if (!stub.empty()) {
				Add_Joints(order.From, kind, stub);
				Add_Beside_Roads(order.From, kind, stub);
			} else {
				Add_Open(order.From, Beside(enter, side, 2), side);
			}
			Add_Joints(order.To, kind, targets);
			Add_Beside_Roads(order.To, kind, targets);
			Plan plan;
			if (!order.From.empty() && !order.To.empty() && Plan_Road(order, plan) && !Lay_Road(plan).empty()) {
				stitched++;
				DebugString("[ROADNET] stitched tunnel mouth at %d,%d (%d cells)\n", enter.X, enter.Y, plan.Length);
				break;
			}
		}
	}
	if (stitched > 0) {
		DebugString("[ROADNET] post-tunnel stitch: %d tunnel mouth(s) stitched\n", stitched);
	}
}


void RMG_Stamp_Dirt_Road_Slopes(unsigned terrain_seed)
{
	if (!Is_RoadNet_Active() || IsometricTileTypeClass::DirtRoadSlopes == ISOTILE_INVALID) {
		return;
	}

	Random2Class rng(terrain_seed ^ 0x4452534Cu);
	int const copies = Copies();
	int stamped = 0;

	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!My_In_Radar(cell) || !Map.In_Local_Radar(cell)) continue;
		if (copies > 1 && !Is_Own_Half(cell)) continue;
		if (!cptr->Is_Tile_Ramp() || cptr->Overlay != OVERLAY_NONE || cptr->Cell_Occupier() != NULL) continue;

		int const ramp = (int)cptr->Ramp;
		int const slope_idx = RMGRoadNet::Dirt_Slope_Index(ramp, rng(0, 1));
		if (slope_idx < 0) continue;

		bool const along_x = RMGRoadNet::Dirt_Slope_Is_Along_X(ramp);
		int const w = along_x ? 1 : 2;
		int const h = along_x ? 2 : 1;
		Cell const second = cell + (along_x ? Cell(0, 1) : Cell(1, 0));
		if (!My_In_Radar(second) || !Map.In_Local_Radar(second)) continue;
		CellClass const & c2 = Map[second];
		if (!c2.Is_Tile_Ramp() || (int)c2.Ramp != ramp || c2.Height != cptr->Height
			|| c2.Overlay != OVERLAY_NONE || c2.Cell_Occupier() != NULL) {
			continue;
		}

		// Require aligned legacy DirtRoads on both sides of the cardinal ramp (so we only stamp where a dirt road crosses it).
		bool has_low_side = false;
		bool has_high_side = false;
		if (along_x) {
			Cell const w0 = cell + Cell(-1, 0);
			Cell const w1 = cell + Cell(-1, 1);
			Cell const e0 = cell + Cell(1, 0);
			Cell const e1 = cell + Cell(1, 1);
			has_low_side = My_In_Radar(w0) && My_In_Radar(w1) && (Is_Dirt_Road_Or_Slope(Map[w0]) || Is_Dirt_Road_Or_Slope(Map[w1]));
			has_high_side = My_In_Radar(e0) && My_In_Radar(e1) && (Is_Dirt_Road_Or_Slope(Map[e0]) || Is_Dirt_Road_Or_Slope(Map[e1]));
		} else {
			Cell const n0 = cell + Cell(0, -1);
			Cell const n1 = cell + Cell(1, -1);
			Cell const s0 = cell + Cell(0, 1);
			Cell const s1 = cell + Cell(1, 1);
			has_low_side = My_In_Radar(n0) && My_In_Radar(n1) && (Is_Dirt_Road_Or_Slope(Map[n0]) || Is_Dirt_Road_Or_Slope(Map[n1]));
			has_high_side = My_In_Radar(s0) && My_In_Radar(s1) && (Is_Dirt_Road_Or_Slope(Map[s0]) || Is_Dirt_Road_Or_Slope(Map[s1]));
		}
		if (!has_low_side || !has_high_side) continue;

		// Validate all symmetry copies fit before stamping.
		std::vector<std::pair<IsometricTileType, Cell>> placements;
		bool all_ok = true;
		for (int copy = 0; copy < copies && all_ok; copy++) {
			int const c_idx = RMGRoadNet::Turned_Dirt_Slope_Index(slope_idx, copy);
			if (c_idx < 0) {
				all_ok = false;
				break;
			}
			IsometricTileType const tile = (IsometricTileType)(IsometricTileTypeClass::DirtRoadSlopes + c_idx);
			Cell const at = Copy_Of(cell, w, h, copy);
			bool seen = false;
			for (auto const & p : placements) {
				if (p.second == at) {
					seen = true;
					break;
				}
			}
			if (seen) continue;
			if (!MapGeneratorClass::Can_Place_Tile(tile, at, false, true)) {
				all_ok = false;
				break;
			}
			placements.push_back({tile, at});
		}
		if (!all_ok) continue;

		for (auto const & p : placements) {
			MapGeneratorClass::Place_Tile(p.first, p.second);
			IsometricTileTypeClass const * itype = IsometricTileTypes[p.first];
			if (itype != NULL) {
				for (int dy = 0; dy < itype->Height; dy++) {
					for (int dx = 0; dx < itype->Width; dx++) {
						Cell const c = p.second + Cell(dx, dy);
						if (My_In_Radar(c)) {
							Map[c].Recalc_Attributes();
							MapRegionClass::CellData::Set_Inviolate(c);
							MapRegionClass::Get_Cell_Data(c).HillFlat = true;
						}
					}
				}
			}
			stamped++;
		}
	}
	if (stamped > 0) {
		DebugString("[ROADNET] DRSLPE dirt-road slopes stamped: %d\n", stamped);
	}
}


void RMG_Mend_Vehicular_Road_Ends(unsigned terrain_seed)
{
	if (!Is_RoadNet_Active()) {
		return;
	}

	int const copies = Copies();
	bool const guard_rail = (RandomMapGen.SeedData.Biome == BIOME_TOKYO);
	NearCells const by_building(Gather_NonHut_Building_Cells(), 4);

	// Part A: RMGRoads (Set 103 WIDE and Set 104 NARROW ONLY — footpaths Set 105 and other sets are untouched).
	if (RMGRoads::Sets::From_Theater().HasWide || RMGRoads::Sets::From_Theater().HasNarrow) {
		std::vector<PieceRecord> records;
		std::vector<RMGRoadNet::RoadNode> nodes;
		std::map<std::pair<int, int>, int> cell_to_node;
		Build_RMGRoads_Graph(records, nodes, cell_to_node, by_building);

		// Pass 1: Stitch degree-1 unanchored ends within 3..16 cells of same-system road or <= 20 cells of map edge.
		int stitched = 0;
		std::vector<int> const dead_ends = RMGRoadNet::Find_Dead_Ends(nodes);
		for (int const u : dead_ends) {
			Cell const at = records[u].Info.At;
			if (copies > 1 && !Is_Own_Half(at)) continue;

			int const edge_dist = Distance_To_Playable_Edge(at, RMGRoadNet::STITCH_EDGE_MAX_DIST);
			RMGRoadNet::StitchChoice const choice = RMGRoadNet::Find_Stitch_Target(nodes, u, edge_dist);
			if (choice.Kind == RMGRoadNet::StitchChoice::Mode::NONE) continue;

			Kind const kind = records[u].Info.Is;
			Order order;
			order.Is = kind;
			order.Least = 2;
			order.Most = (choice.Kind == RMGRoadNet::StitchChoice::Mode::TO_EDGE) ? 26 : 24;
			order.MayLeave = (choice.Kind == RMGRoadNet::StitchChoice::Mode::TO_EDGE);
			order.AllowWaterBridges = true;
			Add_Joints(order.From, kind, {at});
			if (order.From.empty()) {
				Add_Beside_Roads(order.From, kind, {at});
			}

			if (choice.Kind == RMGRoadNet::StitchChoice::Mode::TO_ROAD) {
				// Collect all same-system road pieces within 3..16 cells not within STITCH_SELF_HOPS of u.
				std::vector<int> hops(nodes.size(), -1);
				std::queue<int> q;
				hops[u] = 0;
				q.push(u);
				while (!q.empty()) {
					int const cur = q.front();
					q.pop();
					if (hops[cur] >= RMGRoadNet::STITCH_SELF_HOPS) continue;
					for (int nb : nodes[cur].Neighbors) {
						if (hops[nb] < 0) {
							hops[nb] = hops[cur] + 1;
							q.push(nb);
						}
					}
				}
				std::vector<Cell> targets;
				for (int i = 0; i < (int)nodes.size(); i++) {
					if (i == u || hops[i] >= 0 || nodes[i].System != nodes[u].System) continue;
					int const d = RMGRoadNet::Manhattan_Distance(at.X, at.Y, nodes[i].X, nodes[i].Y);
					if (d >= RMGRoadNet::STITCH_MIN_DIST && d <= RMGRoadNet::STITCH_MAX_DIST) {
						targets.push_back(records[i].Info.At);
					}
				}
				Add_Joints(order.To, kind, targets);
				Add_Beside_Roads(order.To, kind, targets);
			} else {
				Add_Nearby_Edge_Gates(order.To, kind, at, RMGRoadNet::STITCH_EDGE_MAX_DIST);
			}

			Plan plan;
			if (!order.From.empty() && !order.To.empty() && Plan_Road(order, plan) && !Lay_Road(plan).empty()) {
				stitched++;
			}
		}

		// Pass 1B: Link any small disconnected RMGRoads component (<= 25 pieces, e.g. isolated compact hamlets)
		// to the nearest external road or map-edge portal within <= 48 cells.
		int linked_islands = 0;
		for (int island_pass = 0; island_pass < 8; island_pass++) {
			Build_RMGRoads_Graph(records, nodes, cell_to_node, by_building);
			int const n = (int)records.size();
			if (n == 0) break;

			// Compute connected components across both WIDE and NARROW vehicular roads (including cross-system touches).
			std::vector<int> comp_id(n, -1);
			std::vector<std::vector<int>> comps;
			for (int i = 0; i < n; i++) {
				if (comp_id[i] >= 0) continue;
				int const cid = (int)comps.size();
				std::vector<int> members;
				std::queue<int> q;
				comp_id[i] = cid;
				q.push(i);
				while (!q.empty()) {
					int const cur = q.front();
					q.pop();
					members.push_back(cur);
					for (int nb : nodes[cur].Neighbors) {
						if (comp_id[nb] < 0) {
							comp_id[nb] = cid;
							q.push(nb);
						}
					}
					// Cross-system WIDE<->NARROW adjacency unites components too.
					Road const & rcur = records[cur].Info;
					Size const csz = Piece_Size(records[cur].Piece, Cells_Wide(rcur.Is));
					for (int dy = -1; dy <= csz.Height; dy++) {
						for (int dx = -1; dx <= csz.Width; dx++) {
							if ((dx == -1 || dx == csz.Width) && (dy == -1 || dy == csz.Height)) continue;
							auto it = cell_to_node.find({rcur.At.X + dx, rcur.At.Y + dy});
							if (it != cell_to_node.end() && comp_id[it->second] < 0) {
								comp_id[it->second] = cid;
								q.push(it->second);
							}
						}
					}
				}
				comps.push_back(std::move(members));
			}

			bool linked_any = false;
			int const ISLAND_MAX_PIECES = 25;
			int const ISLAND_LINK_REACH = 48;
			for (int cid = 0; cid < (int)comps.size() && !linked_any; cid++) {
				std::vector<int> const & members = comps[cid];
				if ((int)members.size() > ISLAND_MAX_PIECES) continue;

				bool ext_linked = false;
				bool has_own_half = (copies <= 1);
				long long sx = 0;
				long long sy = 0;
				std::vector<Cell> comp_cells;
				for (int idx : members) {
					if (Is_Piece_Externally_Linked(records[idx].Info, records[idx].Piece)) {
						ext_linked = true;
						break;
					}
					if (Is_Own_Half(records[idx].Info.At)) {
						has_own_half = true;
					}
					Size const sz = Piece_Size(records[idx].Piece, Cells_Wide(records[idx].Info.Is));
					for (int dy = 0; dy < sz.Height; dy++) {
						for (int dx = 0; dx < sz.Width; dx++) {
							Cell const c(records[idx].Info.At.X + dx, records[idx].Info.At.Y + dy);
							comp_cells.push_back(c);
							sx += c.X;
							sy += c.Y;
						}
					}
				}
				if (ext_linked || !has_own_half || comp_cells.empty()) continue;

				Cell const comp_center((int)(sx / (long long)comp_cells.size()), (int)(sy / (long long)comp_cells.size()));
				Kind const link_kind = Is_Kind_There(Kind::NARROW) ? Kind::NARROW : records[members[0]].Info.Is;

				// 1) Try linking to any external vehicular road within <= 48 cells.
				std::vector<Cell> ext_road_cells;
				for (int j = 0; j < n; j++) {
					if (comp_id[j] == cid) continue;
					Cell const at = records[j].Info.At;
					if (RMGRoadNet::Manhattan_Distance(comp_center.X, comp_center.Y, at.X, at.Y) > ISLAND_LINK_REACH + 16) continue;
					if (Nearest(at, comp_cells) <= ISLAND_LINK_REACH) {
						Size const sz = Piece_Size(records[j].Piece, Cells_Wide(records[j].Info.Is));
						for (int dy = 0; dy < sz.Height; dy++) {
							for (int dx = 0; dx < sz.Width; dx++) {
								ext_road_cells.push_back(Cell(at.X + dx, at.Y + dy));
							}
						}
					}
				}

				if (!ext_road_cells.empty()) {
					Order order;
					order.Is = link_kind;
					order.Least = 2;
					order.Most = ISLAND_LINK_REACH + 16;
					order.AllowWaterBridges = true;
					Add_Joints(order.From, link_kind, comp_cells);
					Add_Beside_Roads(order.From, link_kind, comp_cells);
					Add_Joints(order.To, link_kind, ext_road_cells);
					Add_Beside_Roads(order.To, link_kind, ext_road_cells);
					Plan plan;
					if (!order.From.empty() && !order.To.empty() && Plan_Road(order, plan) && !Lay_Road(plan).empty()) {
						linked_islands++;
						linked_any = true;
						DebugString("[ROADNET] linked disconnected %d-piece road island at %d,%d to network (%d cells)\n",
							(int)members.size(), comp_center.X, comp_center.Y, plan.Length);
					}
				}

				// 2) Fallback: link out to nearest Find_Edge map portal within <= 48 cells.
				if (!linked_any) {
					Order order;
					order.Is = link_kind;
					order.Least = 2;
					order.Most = ISLAND_LINK_REACH + 16;
					order.MayLeave = true;
					order.AllowWaterBridges = true;
					Add_Joints(order.From, link_kind, comp_cells);
					Add_Beside_Roads(order.From, link_kind, comp_cells);
					Add_Nearby_Edge_Gates(order.To, link_kind, comp_center, ISLAND_LINK_REACH);
					Plan plan;
					if (!order.From.empty() && !order.To.empty() && Plan_Road(order, plan) && !Lay_Road(plan).empty()) {
						linked_islands++;
						linked_any = true;
						DebugString("[ROADNET] linked disconnected %d-piece road island at %d,%d to map edge (%d cells)\n",
							(int)members.size(), comp_center.X, comp_center.Y, plan.Length);
					}
				}
			}
			if (!linked_any) break;
		}

		// Pass 2: Rebuild graph and prune any remaining unstitchable open-field degree-1 vehicular stubs back to last degree >= 2 junction.
		Build_RMGRoads_Graph(records, nodes, cell_to_node, by_building);
		std::vector<bool> pruned = RMGRoadNet::Compute_Prune_Set(nodes);

		// Enforce symmetry on the prune mask: only prune a piece when all its symmetry copies are also prunable.
		if (copies > 1) {
			std::vector<bool> sym_pruned = pruned;
			for (int i = 0; i < (int)records.size(); i++) {
				if (!pruned[i]) continue;
				Size const sz = Piece_Size(records[i].Piece, Cells_Wide(records[i].Info.Is));
				bool all_pruned = true;
				for (int copy = 1; copy < copies && all_pruned; copy++) {
					Cell const twin_at = Copy_Of(records[i].Info.At, sz.Width, sz.Height, copy);
					auto it = cell_to_node.find({twin_at.X, twin_at.Y});
					if (it == cell_to_node.end() || !pruned[it->second]) {
						all_pruned = false;
					}
				}
				if (!all_pruned) {
					sym_pruned[i] = false;
				}
			}
			pruned = sym_pruned;
		}

		auto adjacent = [&](int i, int side, int lane) {
			Road const & road = records[i].Info;
			Size const size = Piece_Size(records[i].Piece, Cells_Wide(road.Is));
			int const x = road.At.X + (side == EAST ? size.Width : side == WEST ? -1 : lane);
			int const y = road.At.Y + (side == SOUTH ? size.Height : side == NORTH ? -1 : lane);
			return Cell(x, y);
		};
		auto neighbor = [&](int i, int side, int lane) {
			Cell const at = adjacent(i, side, lane);
			auto const found = cell_to_node.find({at.X, at.Y});
			return found == cell_to_node.end() ? -1 : found->second;
		};
		auto slope_connected = [&](int i, int side, int lane, int next) {
			if (next >= 0) return (records[next].Info.Open & Bit(Opposite(side))) != 0;
			Cell const at = adjacent(i, side, lane);
			if (!Map.In_Local_Radar(at)) return true;
			CellClass const & ground = Map[at];
			return ground.Is_Bridge_Here() || ground.Has_Tunnel() || ground.Land_Type() == LAND_ROAD;
		};

		// Resolve every deletion before stamping caps, since a wide cap consumes two straight pieces.
		std::vector<unsigned> openings(records.size());
		std::vector<int> partners(records.size(), -1);
		for (;;) {
			std::vector<int> remove;
			for (int i = 0; i < int(records.size()); ++i) {
				if (pruned[i]) continue;
				Road const & road = records[i].Info;
				if (guard_rail && records[i].Piece <= 1 && Is_On_Planned_Rail(road, records[i].Piece)) {
					openings[i] = road.Open;
					continue;
				}
				int const wide = Cells_Wide(road.Is);
				unsigned open = road.Open;
				for (int side = 0; side < SIDES; ++side) {
					if (!(open & Bit(side))) continue;
					bool is_joined = Is_Slope(records[i].Piece);
					bool is_bare = false;
					for (int lane = 0; lane < wide; ++lane) {
						is_joined |= neighbor(i, side, lane) >= 0;
						is_bare |= !Leads_On(adjacent(i, side, lane));
					}
					if (is_bare && !is_joined) {
						open &= ~Bit(side);
						continue;
					}
					for (int lane = 0; lane < wide; ++lane) {
						int const next = neighbor(i, side, lane);
						if ((next >= 0 && pruned[next])
							|| (Is_Slope(records[i].Piece) && !slope_connected(i, side, lane, next))) {
							open &= ~Bit(side);
							break;
						}
					}
				}
				openings[i] = open;
				if (!open || (Is_Slope(records[i].Piece) && open != road.Open)) remove.push_back(i);
			}
			std::fill(partners.begin(), partners.end(), -1);
			for (int i = 0; i < int(records.size()); ++i) {
				Road const & road = records[i].Info;
				if (pruned[i] || records[i].Piece > 1 || Cells_Wide(road.Is) != 2
					|| openings[i] == 0 || openings[i] == road.Open) continue;
				int side = 0;
				while (!(openings[i] & Bit(side))) ++side;
				int const next = neighbor(i, side, 0);
				if (next < 0 || pruned[next] || next != neighbor(i, side, 1) || records[next].Info.Is != road.Is
					|| records[next].Piece != records[i].Piece || openings[next] != road.Open
					|| (guard_rail && Is_On_Planned_Rail(records[next].Info, records[next].Piece))) {
					remove.push_back(i);
				} else if (partners[next] >= 0) {
					remove.push_back(i);
					remove.push_back(partners[next]);
				} else {
					partners[i] = next;
					partners[next] = i;
				}
			}
			if (remove.empty()) break;
			for (int i : remove) pruned[i] = true;
		}

		int pruned_pieces = 0;
		std::vector<Cell> cleared_cells;
		for (int i = 0; i < int(records.size()); ++i) {
			if (pruned[i]) {
				Clear_Record_Tiles(records[i], cleared_cells);
				++pruned_pieces;
				continue;
			}
			Road const & road = records[i].Info;
			if (openings[i] == road.Open) continue;
			if (guard_rail && records[i].Piece <= 1 && Is_On_Planned_Rail(road, records[i].Piece)) continue;
			Cell at = road.At;
			if (partners[i] >= 0) {
				Cell const other = records[partners[i]].Info.At;
				at = Cell(std::min(at.X, other.X), std::min(at.Y, other.Y));
			}
			int const wide = Cells_Wide(road.Is);
			int const first = HalfCliff::FURTHER_SETS[int(road.Is)].FirstTile;
			std::vector<RMGRoads::Piece> replacement;
			Add_Block(replacement, at.X, at.Y, openings[i], wide);
			for (RMGRoads::Piece const & part : replacement) {
				Size const size = Piece_Size(part.Number, wide);
				for (int k = 0; k < size.Width * size.Height; ++k) {
					Set_Tile(Cell(part.X + k % size.Width, part.Y + k / size.Width), first + part.Number, k);
				}
			}
		}

		for (Cell const & c : cleared_cells) {
			if (!Should_Keep_Inviolate(c)) {
				MapRegionClass::CellData::Clear_Inviolate(c);
				if (!Is_Near_Remaining_Road_Or_Feature(c)) {
					MapRegionClass::Get_Cell_Data(c).HillFlat = false;
				}
			}
		}

		if (stitched > 0 || linked_islands > 0 || pruned_pieces > 0) {
			DebugString("[ROADNET] RMGRoads dead-end mend: %d stitched, %d islands linked, %d stub pieces pruned\n",
				stitched, linked_islands, pruned_pieces);
		}
	}

	// Part B: Legacy DirtRoads dead-end stitch & prune (implemented in mapgen.cpp with DirtRoadTiles access).
	RMG_Mend_Dirt_Road_Ends(terrain_seed);
}
