/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The random map generator's regional civilian airports: reads [Airports] from
// the theater control file, lays flat municipal, bush, or closed strips with
// neutral garrisonable buildings and road spurs, and finishes props and
// derelict aircraft after trees and undergrowth.

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "building.h"
#include "builtype.h"
#include "ccini.h"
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
#include "overtype.h"
#include "ramp.hh"
#include "rmgairport.h"
#include "rmgcity.h"
#include "rmgplace.h"
#include "rmgroadlay.h"
#include "rmgsymmetry.h"
#include "session.h"
#include "smudge.hh"
#include "terrain.h"
#include "terrtype.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>


namespace {

using RMGAirport::Archetype;
using RMGAirport::Axis;
using RMGAirport::Blueprint;
using RMGAirport::Config;
using RMGAirport::PlacedCopy;
using RMGAirport::PropSpec;
using RMGAirport::TilePiece;

struct LaidSite
{
	Archetype Kind = Archetype::MUNICIPAL;
	int Level = 0;
	std::vector<PlacedCopy> Copies;
};

struct Candidate
{
	int Score = 0;
	int X0 = 0;
	int Y0 = 0;
	int Level = 0;
	Axis RunwayAxis = Axis::X;
	std::vector<PlacedCopy> Copies;
};

Config Cfg;
std::vector<unsigned char> IsOnAirport;
std::vector<LaidSite> Laid;

bool Are_Tiles_There(void)
{
	return(IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_AIRPORT_RUNWAY] >= RMGAirport::RUNWAY_MIN_TILES
		&& IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_AIRPORT_TAXIWAY] >= RMGAirport::TAXIWAY_MIN_TILES
		&& IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_AIRPORT_APRON] >= RMGAirport::APRON_MIN_TILES);
}

bool Is_Passable_Ground(Cell const & cell)
{
	if (!My_In_Radar(cell) || !Map.In_Local_Radar(cell)) {
		return(false);
	}
	LandType const land = Map[cell].Land_Type();
	return(land == LAND_CLEAR || land == LAND_ROAD || land == LAND_ROUGH || land == LAND_WEEDS);
}

bool Is_Safe_Pad_Cell(Cell const & cell, std::vector<unsigned char> const & blocked_near)
{
	if (!Is_Passable_Ground(cell) || RMG_Is_Tokyo_Park_Cell(cell.X, cell.Y)) {
		return(false);
	}
	CellClass const & g = Map[cell];
	if (g.Overlay != OVERLAY_NONE || g.IsUnderBridge || g.IsBridgeDeck || g.Is_Tile_High_Bridge()
		|| Overlay_Is_Any_Low_Bridge(g.Overlay) || g.Has_Tunnel() || RMG_Is_Planned_Rail(cell)
		|| g.Cell_Building() != NULL) {
		return(false);
	}
	if (blocked_near[RMGPlace::Index(cell)] != 0) {
		return(false);
	}
	int const fset = IsometricTileTypeClass::Further_Set(g.ITType);
	if (fset == HalfCliff::FURTHER_WIDE_ROADS) {
		return(false);
	}
	return(true);
}

void Mark_Box_Mask(std::vector<unsigned char> & mask, Cell const & center, int reach)
{
	for (int dy = -reach; dy <= reach; dy++) {
		for (int dx = -reach; dx <= reach; dx++) {
			Cell const c = center + Cell(dx, dy);
			if (My_In_Radar(c)) {
				mask[RMGPlace::Index(c)] = 1;
			}
		}
	}
}

void Guard_Pad_Cell(Cell const & cell)
{
	if (!My_In_Radar(cell)) {
		return;
	}
	MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(cell);
	data.HillFlat = true;
	data.TilePlaced = true;
	data.Forested = true;
	data.ForestChance = 0.0;
	data.Inviolate = true;
	IsOnAirport[RMGPlace::Index(cell)] = 1;
	RMG_Keep_Beach_Bare(cell);
}

void Place_Flank_Barrier_Cap(char const * name, Cell const & at, int level)
{
	TerrainType const id = TerrainTypeClass::From_Name(name);
	if (id == TERRAIN_NONE || !My_In_Radar(at)) {
		return;
	}
	CellClass const & g = Map[at];
	if (g.Height != level || g.Overlay != OVERLAY_NONE || g.Cell_Occupier() != NULL || g.Cell_Terrain(false) != NULL) {
		return;
	}
	if (!RMGPlace::Is_Way_Left(at, RMGPlace::Single_Rock(), true)) {
		return;
	}
	new TerrainClass(TerrainTypes[id], at);
}

int Connect_Road_Spur(PlacedCopy const & primary, std::vector<Cell> const & pad_cells)
{
	RMGRoads::Offset const step = RMGRoads::Step(primary.ThroatSide);
	Cell const outside(primary.ThroatX + step.X, primary.ThroatY + step.Y);
	if (!My_In_Radar(outside)) {
		return(0);
	}
	int const reach = 45;
	std::vector<Cell> const roads = RMGRoads::Roads_In(Rect(outside.X - reach, outside.Y - reach, reach * 2 + 1, reach * 2 + 1));
	if (roads.empty()) {
		return(0);
	}
	RMGRoads::Order order;
	order.Is = RMGRoads::Kind::NARROW;
	order.Least = 1;
	order.Most = 60;
	order.KeepOff = pad_cells;
	RMGRoads::Add_Open(order.From, outside, primary.ThroatSide);
	RMGRoads::Add_Joints(order.To, RMGRoads::Kind::NARROW, roads);
	RMGRoads::Add_Beside_Roads(order.To, RMGRoads::Kind::NARROW, roads);
	if (order.To.empty()) {
		return(0);
	}
	RMGRoads::Plan plan;
	if (!RMGRoads::Plan_Road(order, plan)) {
		return(0);
	}
	std::vector<Cell> const laid = RMGRoads::Lay_Road(plan);
	return((int)laid.size());
}

}


void RMG_Read_Airports(CCINIClass const & ini, char const * theater)
{
	Cfg = Config();
	if (!ini.Is_Present("Airports")) {
		return;
	}
	Cfg.PerMap = std::clamp(ini.Get_Int("Airports", "PerMap", 0), 0, 2);
	Cfg.Chance = std::clamp(ini.Get_Int("Airports", "Chance", 100), 0, 100);
	Cfg.MunicipalWeight = std::max(0, ini.Get_Int("Airports", "MunicipalWeight", 50));
	Cfg.BushWeight = std::max(0, ini.Get_Int("Airports", "BushWeight", 25));
	Cfg.ClosedWeight = std::max(0, ini.Get_Int("Airports", "ClosedWeight", 25));
	Cfg.Theme = RMGAirport::Parse_Style(ini.Get_String("Airports", "Style"));
	DebugString("[AIRPORT] %s: PerMap=%d Chance=%d weights=%d/%d/%d style=%d\n",
		theater, Cfg.PerMap, Cfg.Chance, Cfg.MunicipalWeight, Cfg.BushWeight, Cfg.ClosedWeight, (int)Cfg.Theme);
}


void RMG_Prepare_Airports(void)
{
	Laid.clear();
	IsOnAirport.clear();
}


bool RMG_Is_On_Airport(Cell const & cell)
{
	return(!IsOnAirport.empty() && My_In_Radar(cell) && IsOnAirport[RMGPlace::Index(cell)] != 0);
}


void RMG_Lay_Airports(unsigned terrain_seed)
{
	Laid.clear();
	IsOnAirport.clear();
	if (!Rulesets::Is_Definitive() || !RandomMapGen.SeedData.Is_Mended() || Session.IsWDT
		|| Cfg.PerMap <= 0 || Cfg.Chance <= 0 || RandomMapGen.SeedData.Cities <= 0 || !Are_Tiles_There()) {
		return;
	}

	Random2Class stream(terrain_seed ^ 0x41495250u);
	auto roll = [&](int lo, int hi) { return(stream(lo, hi)); };

	size_t const total_cells = (size_t)MapCellStride * MapCellStride;
	IsOnAirport.assign(total_cells, 0);
	std::vector<unsigned char> tib_near(total_cells, 0);
	std::vector<unsigned char> blocked_near(total_cells, 0);
	std::vector<Cell> const starts = RMGPlace::Start_Cells();

	int min_x = MapCellStride, max_x = 0, min_y = MapCellStride, max_y = 0;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const c = cptr->CellID;
		if (!My_In_Radar(c)) {
			continue;
		}
		if (Map.In_Local_Radar(c)) {
			min_x = std::min(min_x, (int)c.X);
			max_x = std::max(max_x, (int)c.X);
			min_y = std::min(min_y, (int)c.Y);
			max_y = std::max(max_y, (int)c.Y);
		}
		if (cptr->Overlay != OVERLAY_NONE && (OverlayTypes[cptr->Overlay]->IsTiberium || OverlayTypes[cptr->Overlay]->IsVeins || OverlayTypes[cptr->Overlay]->IsVeinholeMonster)) {
			Mark_Box_Mask(tib_near, c, RMGAirport::TIB_ROOM);
		}
		if (cptr->IsUnderBridge || cptr->IsBridgeDeck || cptr->Is_Tile_High_Bridge() || Overlay_Is_Any_Low_Bridge(cptr->Overlay)) {
			Mark_Box_Mask(blocked_near, c, 2);
		}
		if (cptr->Cell_Building() != NULL) {
			Mark_Box_Mask(blocked_near, c, 2);
		}
		if (RMG_Is_Planned_Rail(c)) {
			Mark_Box_Mask(blocked_near, c, 3);
		}
	}
	if (min_x >= max_x || min_y >= max_y) {
		return;
	}

	RMGSymmetry::Mode const mode = RMGPlace::Symmetry();
	int const center_sum = RMGPlace::Symmetry_Sum();
	int const num_copies = RMGSymmetry::Copy_Count(mode);

	// Reject a rectangle in constant time before composing its buildings. Check missed alignments on a second search.
	RMGCity::CellSum const barred(MapCellStride, MapCellStride, [&](int x, int y) {
		return(!Is_Safe_Pad_Cell(Cell(x, y), blocked_near));
	});
	RMGCity::CellSum const occupied(MapCellStride, MapCellStride, [&](int x, int y) {
		Cell const at(x, y);
		return(My_In_Radar(at) && (tib_near[RMGPlace::Index(at)] != 0 || Map[at].Land_Type() == LAND_ROAD));
	});
	for (int slot = 0; slot < Cfg.PerMap; slot++) {
		if (roll(1, 100) > Cfg.Chance) {
			continue;
		}
		Archetype kind = RMGAirport::Choose_Archetype(Cfg, roll);
		Axis const first_axis = roll(0, 1) == 0 ? Axis::X : Axis::Y;
		Axis const axes[2] = {first_axis, first_axis == Axis::X ? Axis::Y : Axis::X};

		std::vector<Candidate> candidates;
		int found = 0;
		auto better = [](Candidate const & a, Candidate const & b) {
			if (a.Score != b.Score) return(a.Score < b.Score);
			if (a.X0 != b.X0) return(a.X0 < b.X0);
			return(a.Y0 < b.Y0);
		};
		auto search = [&](bool gaps, bool compact_tokyo) {
			for (Axis const axis : axes) {
				Blueprint const bp = compact_tokyo
					? RMGAirport::Compose_Tokyo_Compact_Strip(axis)
					: RMGAirport::Compose_Blueprint(kind, axis, Cfg.Theme);
				for (int y0 = min_y + 3; y0 + bp.Height + 3 <= max_y; y0 += gaps ? 1 : 2) {
					for (int x0 = min_x + 3; x0 + bp.Width + 3 <= max_x; x0 += gaps ? 1 : 2) {
						if (gaps && ((x0 - min_x - 3) & 1) == 0 && ((y0 - min_y - 3) & 1) == 0) continue;
						if (barred.In(x0 - 2, y0 - 2, x0 + bp.Width + 2, y0 + bp.Height + 2) != 0
							|| occupied.In(x0, y0, x0 + bp.Width, y0 + bp.Height) != 0) continue;
						std::vector<PlacedCopy> copies;
						copies.reserve(num_copies);
						bool ok = true;
						int road_bonus = 0;
						int slope_cells = 0;
						std::vector<int> levels;
						levels.reserve((size_t)bp.Width * bp.Height * num_copies);

						for (int copy = 0; copy < num_copies && ok; copy++) {
							PlacedCopy pc = RMGAirport::Transform_Blueprint_Copy(bp, x0, y0, center_sum, mode, copy);
							for (PlacedCopy const & prev : copies) {
								if (RMGAirport::Boxes_Overlap_With_Gap(pc.X0, pc.Y0, pc.Width, pc.Height,
									prev.X0, prev.Y0, prev.Width, prev.Height, RMGAirport::COPY_GAP)) {
									ok = false;
									break;
								}
							}
							for (Cell const & st : starts) {
								if (!RMGAirport::Clear_Of_Start(pc.X0, pc.Y0, pc.Width, pc.Height, st.X, st.Y)) {
									ok = false;
									break;
								}
							}
							if (!ok) {
								break;
							}
							for (int yy = pc.Y0 - 2; yy < pc.Y0 + pc.Height + 2 && ok; yy++) {
								for (int xx = pc.X0 - 2; xx < pc.X0 + pc.Width + 2 && ok; xx++) {
									Cell const c(xx, yy);
									if (!Is_Safe_Pad_Cell(c, blocked_near)) {
										ok = false;
										break;
									}
									bool const in_pad = (xx >= pc.X0 && xx < pc.X0 + pc.Width && yy >= pc.Y0 && yy < pc.Y0 + pc.Height);
									if (in_pad) {
										if (Map[c].Land_Type() == LAND_ROAD || tib_near[RMGPlace::Index(c)] != 0 || IsOnAirport[RMGPlace::Index(c)] != 0) {
											ok = false;
											break;
										}
										levels.push_back((int)Map[c].Height);
										if (Map[c].Ramp != RAMP_NONE) {
											slope_cells++;
										}
									} else if (Map[c].Land_Type() == LAND_ROAD) {
										road_bonus++;
									}
								}
							}
							if (ok) {
								copies.push_back(std::move(pc));
							}
						}

						if (!ok || levels.empty()) {
							continue;
						}
						std::sort(levels.begin(), levels.end());
						if (levels.back() - levels.front() > 1) {
							continue;
						}
						int const dom_lvl = levels[levels.size() / 2];

						bool rings_ok = true;
						for (PlacedCopy const & pc : copies) {
							auto pass_fn = [&](int px, int py) {
								Cell const c(px, py);
								return(Is_Passable_Ground(c) && std::abs((int)Map[c].Height - dom_lvl) <= 1);
							};
							if (!RMGAirport::Verify_Open_Two_Cell_Ring(pass_fn, pc.X0, pc.Y0, pc.Width, pc.Height)) {
								rings_ok = false;
								break;
							}
						}
						if (!rings_ok) {
							continue;
						}

						Candidate cand;
						cand.X0 = x0;
						cand.Y0 = y0;
						cand.Level = dom_lvl;
						cand.RunwayAxis = axis;
						cand.Score = slope_cells - road_bonus * 4;
						cand.Copies = std::move(copies);
						found++;
						auto const position = std::upper_bound(candidates.begin(), candidates.end(), cand, better);
						if (position - candidates.begin() < 4) {
							candidates.insert(position, std::move(cand));
							if (candidates.size() > 4) candidates.pop_back();
						}
					}
				}
			}
		};
		search(false, false);
		if (candidates.empty()) search(true, false);
		Archetype const smaller = RMGAirport::Smaller_Strip(Cfg, kind);
		if (candidates.empty() && smaller != kind) {
			kind = smaller;
			search(false, false);
			if (candidates.empty()) search(true, false);
		}
		if (candidates.empty() && Cfg.Theme == RMGAirport::Style::TOKYO) {
			kind = Archetype::BUSH;
			search(false, true);
			if (candidates.empty()) search(true, true);
		}

		if (candidates.empty()) {
			DebugString("[AIRPORT] no valid site for %s (copies=%d)\n", RMGAirport::Archetype_Name(kind), num_copies);
			continue;
		}

		int const pick = roll(0, std::min(3, (int)candidates.size() - 1));
		Candidate const & chosen = candidates[pick];

		// Verify all required buildings exist and leave a way before modifying terrain.
		bool bldgs_ready = true;
		std::vector<std::vector<RMGHouse>> bldg_groups;
		for (size_t bi = 0; bi < chosen.Copies[0].Buildings.size(); bi++) {
			std::vector<RMGHouse> group;
			for (PlacedCopy const & pc : chosen.Copies) {
				std::string const nm = pc.Buildings[bi].Full_Name();
				StructType const stype = BuildingTypeClass::From_Name(nm.c_str());
				if (stype == STRUCT_NONE) {
					DebugString("[AIRPORT] missing building type %s, aborting site\n", nm.c_str());
					bldgs_ready = false;
					break;
				}
				group.push_back({stype, Cell(pc.Buildings[bi].X, pc.Buildings[bi].Y)});
			}
			if (!bldgs_ready) break;
			bldg_groups.push_back(std::move(group));
		}
		if (!bldgs_ready) {
			continue;
		}

		std::vector<Cell> pad_cells;
		for (PlacedCopy const & pc : chosen.Copies) {
			for (int yy = pc.Y0 - 2; yy < pc.Y0 + pc.Height + 2; yy++) {
				for (int xx = pc.X0 - 2; xx < pc.X0 + pc.Width + 2; xx++) {
					Cell const c(xx, yy);
					if (My_In_Radar(c)) {
						MapRegionClass::Get_Cell_Data(c).HillFlat = true;
						RMG_Keep_Beach_Bare(c);
					}
				}
			}
			for (int yy = pc.Y0; yy < pc.Y0 + pc.Height; yy++) {
				for (int xx = pc.X0; xx < pc.X0 + pc.Width; xx++) {
					Cell const c(xx, yy);
					CellClass & g = Map[c];
					g.Height = (unsigned char)chosen.Level;
					g.Ramp = RAMP_NONE;
					g.Smudge = SMUDGE_NONE;
					Guard_Pad_Cell(c);
					pad_cells.push_back(c);
				}
			}
			for (TilePiece const & t : pc.Tiles) {
				int const first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_AIRPORT_RUNWAY + t.SetOffset].FirstTile;
				RMGPlace::Set_Tile(Cell(t.X, t.Y), first + (t.Piece - 1), 0);
			}
		}

		int raised = 0;
		for (std::vector<RMGHouse> const & group : bldg_groups) {
			if (RMG_Is_Way_Left_By(group) && RMG_Raise_Houses(group)) {
				raised += (int)group.size();
			}
		}

		int const spur = Connect_Road_Spur(chosen.Copies[0], pad_cells);
		DebugString("[AIRPORT] %s axis=%c at %d,%d %dx%d level=%d copies=%d buildings=%d spur=%d candidates=%d\n",
			RMGAirport::Archetype_Name(kind), chosen.RunwayAxis == Axis::X ? 'X' : 'Y',
			chosen.X0, chosen.Y0, chosen.Copies[0].Width, chosen.Copies[0].Height,
			chosen.Level, num_copies, raised, spur, found);

		Laid.push_back({kind, chosen.Level, chosen.Copies});
	}
}


void RMG_Finish_Airports(void)
{
	if (Laid.empty() || !Rulesets::Is_Definitive() || !RandomMapGen.SeedData.Is_Mended() || Session.IsWDT) {
		Laid.clear();
		return;
	}
	int props = 0;
	int skipped = 0;
	for (LaidSite const & site : Laid) {
		for (PlacedCopy const & pc : site.Copies) {
			for (PropSpec const & pr : pc.Props) {
				TerrainType const id = TerrainTypeClass::From_Name(pr.Name.c_str());
				if (id == TERRAIN_NONE) {
					skipped++;
					continue;
				}
				Cell const at(pr.X, pr.Y);
				bool free = true;
				for (int dy = 0; dy < pr.Height && free; dy++) {
					for (int dx = 0; dx < pr.Width && free; dx++) {
						Cell const c = at + Cell(dx, dy);
						if (!My_In_Radar(c)) {
							free = false;
							break;
						}
						CellClass const & g = Map[c];
						if (g.Height != site.Level || g.Overlay != OVERLAY_NONE || g.Smudge != SMUDGE_NONE
							|| g.Cell_Occupier() != NULL || g.Cell_Terrain(false) != NULL) {
							free = false;
						}
					}
				}
				if (!free) {
					skipped++;
					continue;
				}
				if (pr.Bits != 0) {
					RMGPlace::Piece rock = RMGPlace::Single_Rock();
					rock.Width = pr.Width;
					rock.Height = pr.Height;
					rock.Ground.assign((size_t)pr.Width * pr.Height, LAND_ROCK);
					if (!RMGPlace::Is_Way_Left(at, rock, true)) {
						skipped++;
						continue;
					}
				}
				new TerrainClass(TerrainTypes[id], at);
				props++;

				if (site.Kind == Archetype::CLOSED) {
					if (pr.Name == "PNWBARR01") {
						Place_Flank_Barrier_Cap("PNWBAR11", at + Cell(-1, 0), site.Level);
						Place_Flank_Barrier_Cap("PNWBAR09", at + Cell(1, 0), site.Level);
					} else if (pr.Name == "PNWBARR02") {
						Place_Flank_Barrier_Cap("PNWBAR10", at + Cell(0, -1), site.Level);
						Place_Flank_Barrier_Cap("PNWBAR12", at + Cell(0, 1), site.Level);
					} else if (pr.Name == "TKABARR1") {
						Place_Flank_Barrier_Cap("TKAAFC01", at + Cell(-1, 0), site.Level);
						Place_Flank_Barrier_Cap("TKAAFC01", at + Cell(1, 0), site.Level);
					} else if (pr.Name == "TKABARR2") {
						Place_Flank_Barrier_Cap("TKAAFC02", at + Cell(0, -1), site.Level);
						Place_Flank_Barrier_Cap("TKAAFC02", at + Cell(0, 1), site.Level);
					}
				}
			}
		}
	}
	DebugString("[AIRPORT] finished: airfields=%d props=%d skipped=%d\n", (int)Laid.size(), props, skipped);
	Laid.clear();
}
