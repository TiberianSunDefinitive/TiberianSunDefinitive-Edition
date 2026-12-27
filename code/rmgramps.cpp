/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Exchanges eligible straight full-cliff ramps for curved ramps (set 128, rmgramps.h) at the end of
// MapRegionClass::Make_Regions, immediately before Map.Build_All_Cliffs(0, -1).
//
// Strictly gated on Pacific Northwest, set 128 having all 48 earth pieces loaded and validated,
// and Rulesets::Is_Definitive() && RandomMapGen.SeedData.Is_Mended() && !Session.IsWDT.
// Uses its own Random2Class stream from the terrain seed so no other map output shifts.

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "cell.h"
#include "dbgprint.h"
#include "gamemode.h"
#include "globals.h"
#include "halfcliff.h"
#include "isotype.h"
#include "random.h"
#include "rmgramps.h"
#include "scenario.h"
#include "session.h"

#include "isotype.hh"
#include "ramp.hh"

#include <algorithm>
#include <map>
#include <utility>
#include <vector>


namespace {

struct StraightRampEntry
{
	RMGSymmetry::RampSpec Spec;
	RMGRamps::GridRect OldRect;
	int HiID = -1;
	int LoID = -1;
};

struct StraightRampGroup
{
	std::vector<StraightRampEntry> Copies;
};

std::vector<StraightRampGroup> RecordedGroups;
std::map<std::pair<int, int>, int> PairRampCounts;


bool Is_Curved_Ramps_Active(void)
{
	return(RandomMapGen.SeedData.Biome == BIOME_PACIFICNW
		&& Scen != NULL && Scen->Theater == THEATER_PACIFICNW
		&& Rulesets::Is_Definitive()
		&& RandomMapGen.SeedData.Is_Mended()
		&& !Session.IsWDT);
}


bool Is_Replaceable_Old_Ramp_Cell(CellClass const & cell)
{
	if (cell.Is_Tile_Clear()) {
		return(true);
	}
	int const tile = (int)cell.ITType;
	if (IsometricTileTypeClass::RampStart != ISOTILE_INVALID
		&& tile >= (int)IsometricTileTypeClass::RampStart
		&& tile < (int)IsometricTileTypeClass::RampStart + RAMP_BASE_COUNT) {
		return(true);
	}
	if (IsometricTileTypeClass::SlopeSetPieces != ISOTILE_INVALID
		&& tile >= (int)IsometricTileTypeClass::SlopeSetPieces
		&& tile < (int)IsometricTileTypeClass::SlopeSetPieces + 10) {
		return(true);
	}
	return(false);
}


bool Is_Region_Pair_Ok(int hi_id, int lo_id, MapRegionClass * & out_hi, MapRegionClass * & out_lo)
{
	out_hi = NULL;
	out_lo = NULL;
	if (hi_id <= 0 || lo_id <= 0) {
		return(false);
	}
	out_hi = MapRegionClass::From_ID(hi_id);
	out_lo = MapRegionClass::From_ID(lo_id);
	if (out_hi == NULL || out_lo == NULL || out_hi->ContainsWater || out_lo->ContainsWater) {
		return(false);
	}
	return(out_hi->CellHeight - out_lo->CellHeight == 4);
}


bool Validate_Old_Rect(StraightRampEntry const & entry, std::vector<RMGRamps::GridRect> const & placed_rooms)
{
	if (!entry.OldRect.Is_Valid()) {
		return(false);
	}
	for (RMGRamps::GridRect const & taken : placed_rooms) {
		if (entry.OldRect.Overlaps(taken)) {
			return(false);
		}
	}
	for (int y = entry.OldRect.Y; y < entry.OldRect.Y + entry.OldRect.H; y++) {
		for (int x = entry.OldRect.X; x < entry.OldRect.X + entry.OldRect.W; x++) {
			Cell const c(x, y);
			if (!Map.In_Local_Radar(c)) {
				return(false);
			}
			int const rid = MapRegionClass::CellData::Get_Region(c);
			if (rid != entry.HiID && rid != entry.LoID) {
				return(false);
			}
			if (!Is_Replaceable_Old_Ramp_Cell(Map[c])) {
				return(false);
			}
		}
	}
	return(true);
}


bool Can_Place_Copy(
	StraightRampEntry const & entry,
	RMGRamps::PieceInfo const & piece,
	int ox,
	int oy,
	int hi_h,
	int lo_h,
	std::vector<RMGRamps::GridRect> const & placed_rooms)
{
	int side_check = -1;
	int anchor_check = 0;
	int mid_check = 0;
	if (!RMGRamps::Anchor_From_Ramp_Spec(entry.Spec, side_check, anchor_check, mid_check) || side_check != piece.Side) {
		return(false);
	}
	int const expected_anchor = (piece.Side == RMGRamps::SIDE_S || piece.Side == RMGRamps::SIDE_N) ? (oy + piece.AnchorY) : (ox + piece.AnchorX);
	if (expected_anchor != anchor_check) {
		return(false);
	}

	RMGRamps::GridRect const room = RMGRamps::Piece_Room_Rect(piece, ox, oy);
	RMGRamps::GridRect const box = RMGRamps::Piece_Box_Rect(piece, ox, oy);
	for (RMGRamps::GridRect const & taken : placed_rooms) {
		if (room.Overlaps(taken) || box.Overlaps(taken)) {
			return(false);
		}
	}

	// Room must be inside the playable map, not on a planned sea cliff, only the two regions,
	// clear (or inside the straight ramp being replaced), and match the straight height split.
	for (int y = room.Y; y < room.Y + room.H; y++) {
		for (int x = room.X; x < room.X + room.W; x++) {
			Cell const c(x, y);
			if (!Map.In_Local_Radar(c)) {
				return(false);
			}
			int const rid = MapRegionClass::CellData::Get_Region(c);
			if (rid != entry.HiID && rid != entry.LoID) {
				return(false);
			}
			bool const in_old = entry.OldRect.Contains(x, y);
			if (!in_old) {
				if (!Map[c].Is_Tile_Clear()) {
					return(false);
				}
				int const expected_h = RMGRamps::Is_Map_High_Side(piece, ox, oy, x, y) ? hi_h : lo_h;
				if (Map[c].Height != expected_h) {
					return(false);
				}
			}
		}
	}
	if (RMG_Is_On_Sea_Cliff(Rect(room.X, room.Y, room.W, room.H))) {
		return(false);
	}

	// Keep the height edge of any other cliff at least two cells outside the room.
	RMGRamps::GridRect const halo = room.Expanded(2);
	for (int y = halo.Y; y < halo.Y + halo.H; y++) {
		for (int x = halo.X; x < halo.X + halo.W; x++) {
			Cell const c(x, y);
			if (!My_In_Radar(c)) {
				return(false);
			}
			if (entry.OldRect.Contains(x, y)) {
				continue;
			}
			int const rid = MapRegionClass::CellData::Get_Region(c);
			MapRegionClass const * const reg = MapRegionClass::From_ID(rid);
			if (reg != NULL && reg->ContainsWater) {
				return(false);
			}
			int const expected_h = RMGRamps::Is_Map_High_Side(piece, ox, oy, x, y) ? hi_h : lo_h;
			if (Map[c].Height != expected_h) {
				return(false);
			}
		}
	}

	// Every cell of the stamped piece itself must also lie inside the playable map.
	for (int i = 0; i < (int)piece.CellCount; i++) {
		RMGRamps::CellEntry const & e = RMGRamps::CELLS[piece.CellFirst + i];
		if (!Map.In_Local_Radar(Cell(ox + e.X, oy + e.Y))) {
			return(false);
		}
	}

	return(true);
}


void Stamp_Curved_Ramp(
	StraightRampEntry const & entry,
	RMGRamps::PieceInfo const & piece,
	int ox,
	int oy,
	int hi_h,
	int lo_h)
{
	// 1. Restore the entire old straight ramp rectangle back to its two flat heights with a straight edge at high_until.
	for (int y = entry.OldRect.Y; y < entry.OldRect.Y + entry.OldRect.H; y++) {
		for (int x = entry.OldRect.X; x < entry.OldRect.X + entry.OldRect.W; x++) {
			Cell const c(x, y);
			bool const high = RMGRamps::Is_Map_High_Side(piece, ox, oy, x, y);
			CellClass & cell = Map[c];
			cell.ITType = ISOTILE_CLEAR;
			cell.SubTile = 0;
			cell.Ramp = RAMP_NONE;
			cell.Height = (char)(high ? hi_h : lo_h);
			MapRegionClass::CellData::Set_Region(c, high ? entry.HiID : entry.LoID);
		}
	}

	// 2. Stamp the curved ramp piece. Every cell receives lo_id (> 0) so Build_All_Cliffs skips it cleanly.
	for (int i = 0; i < (int)piece.CellCount; i++) {
		RMGRamps::CellEntry const & e = RMGRamps::CELLS[piece.CellFirst + i];
		Cell const c(ox + e.X, oy + e.Y);
		CellClass & cell = Map[c];
		cell.ITType = (IsometricTileType)piece.Tile;
		cell.SubTile = e.Sub;
		cell.Height = (char)(lo_h + e.Height);
		cell.Ramp = e.Ramp;
		MapRegionClass::CellData::Set_Region(c, entry.LoID);
		MapRegionClass::Get_Cell_Data(c).Inviolate = true;
	}

	// 3. Mark piece + 1 cell around as HillFlat so the hill walk never bends ground under or beside it.
	for (int y = oy - 1; y <= oy + (int)piece.Down; y++) {
		for (int x = ox - 1; x <= ox + (int)piece.Across; x++) {
			Cell const c(x, y);
			if (My_In_Radar(c)) {
				MapRegionClass::Get_Cell_Data(c).HillFlat = true;
			}
		}
	}

	// 4. Keep ground cover and starts off the immediate approaches before both ends.
	for (int i = 0; i < (int)piece.FootCount; i++) {
		Cell const c(ox + piece.Foot[i].X, oy + piece.Foot[i].Y);
		if (My_In_Radar(c)) {
			MapRegionClass::Get_Cell_Data(c).Inviolate = true;
		}
	}
	for (int i = 0; i < (int)piece.TopCount; i++) {
		Cell const c(ox + piece.Top[i].X, oy + piece.Top[i].Y);
		if (My_In_Radar(c)) {
			MapRegionClass::Get_Cell_Data(c).Inviolate = true;
		}
	}
}

}


/// <summary>
/// Checks whether set 128 holds all 48 earth curved ramp pieces (tiles 2700..2747) with valid images,
/// dimensions, ramp types and land types matching rmgramps_tables.h.
/// </summary>
bool RMG_Are_Curved_Ramps_Loaded(void)
{
	int const loaded = IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_CURVED_RAMPS];
	if (!RMGRamps::Are_Earth_Pieces_Populated(loaded)) {
		return(false);
	}
	int const first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_CURVED_RAMPS].FirstTile;
	for (int piece = 0; piece < RMGRamps::EARTH_PIECE_COUNT; piece++) {
		RMGRamps::PieceInfo const & info = RMGRamps::PIECES[piece];
		int const tile = first + piece;
		if (tile < 0 || tile >= IsometricTileTypes.Count() || IsometricTileTypes[tile] == NULL) {
			DebugString("[CVRAMP] ERROR tile %d missing: curved ramps disabled\n", tile);
			return(false);
		}
		IsometricTileTypeClass * const type = IsometricTileTypes[tile];
		if (!type->Load_Tile_Image() || type->Width != info.Across || type->Height != info.Down) {
			DebugString("[CVRAMP] ERROR tile %d failed to load or size mismatch (%dx%d != %dx%d): curved ramps disabled\n",
				tile, type->Width, type->Height, (int)info.Across, (int)info.Down);
			return(false);
		}
		for (int i = 0; i < (int)info.CellCount; i++) {
			RMGRamps::CellEntry const & e = RMGRamps::CELLS[info.CellFirst + i];
			LandType const want_land = (e.Land == RMGRamps::LAND_ROCK) ? LAND_ROCK : LAND_ROAD;
			if (!type->Is_Tile_Index_Valid(e.Sub, true)
				|| type->Ramp_Type(e.Sub) != e.Ramp
				|| type->Land_Type(e.Sub) != want_land) {
				DebugString("[CVRAMP] ERROR tile %d sub %d does not match table (ramp=%d want=%d land=%d want=%d): curved ramps disabled\n",
					tile, (int)e.Sub, type->Ramp_Type(e.Sub), (int)e.Ramp, (int)type->Land_Type(e.Sub), (int)want_land);
				return(false);
			}
		}
	}
	return(true);
}


void RMG_Clear_Straight_Ramps(void)
{
	RecordedGroups.clear();
	PairRampCounts.clear();
}


void RMG_Note_Region_Ramp(int hi_id, int lo_id)
{
	if (!Is_Curved_Ramps_Active() || hi_id <= 0 || lo_id <= 0) {
		return;
	}
	std::pair<int, int> const key(std::min(hi_id, lo_id), std::max(hi_id, lo_id));
	PairRampCounts[key]++;
}


void RMG_Record_Straight_Ramp_Group(RMGSymmetry::RampSpec const * specs, Rect const * bounds, int const * hi_ids, int const * lo_ids, int count)
{
	if (!Is_Curved_Ramps_Active() || specs == NULL || bounds == NULL || hi_ids == NULL || lo_ids == NULL || count <= 0) {
		return;
	}
	StraightRampGroup group;
	group.Copies.reserve((std::size_t)count);
	for (int i = 0; i < count; i++) {
		if (!RMGRamps::Ramp_Kind_Is_Straight(specs[i].Kind)) {
			return;
		}
		StraightRampEntry entry;
		entry.Spec = specs[i];
		entry.OldRect = RMGRamps::GridRect{bounds[i].X, bounds[i].Y, bounds[i].Width, bounds[i].Height};
		entry.HiID = hi_ids[i];
		entry.LoID = lo_ids[i];
		group.Copies.push_back(entry);
	}
	RecordedGroups.push_back(std::move(group));
}


/// <summary>
/// Exchanges eligible straight full-cliff ramps for curved ramps before Build_All_Cliffs runs.
/// </summary>
void RMG_Lay_Curved_Ramps(unsigned terrain_seed)
{
	std::vector<StraightRampGroup> groups = std::move(RecordedGroups);
	std::map<std::pair<int, int>, int> pair_counts = std::move(PairRampCounts);
	RecordedGroups.clear();
	PairRampCounts.clear();

	if (groups.empty() || !Is_Curved_Ramps_Active()) {
		return;
	}
	if (!RMG_Are_Curved_Ramps_Loaded()) {
		return;
	}

	int const loaded_count = IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_CURVED_RAMPS];
	RMGSymmetry::Mode const sym = RMGSymmetry::Clamp_Mode(RandomMapGen.SeedData.Symmetry);
	int const expected_copies = RMGSymmetry::Copy_Count(sym);
	int const center_sum = RMGSymmetry::Center_Sum(RandomMapGen.LocalWidth, RandomMapGen.LocalHeight, Map.LocalRect.X, Map.LocalRect.Y);
	Random2Class stream(terrain_seed ^ 0x4356524Du);

	std::vector<RMGRamps::GridRect> placed_rooms;
	int last_shape = -1;
	int placed_groups = 0;
	int placed_copies = 0;
	int skipped_jog = 0;
	int skipped_room = 0;
	int skipped_roll = 0;

	for (StraightRampGroup const & group : groups) {
		if ((int)group.Copies.size() != expected_copies) {
			skipped_room++;
			continue;
		}

		// Validate every copy's endpoints, jog, regions, and old rectangle first.
		bool ok = true;
		int pair_min_ramps = 9999;
		for (int k = 0; k < expected_copies; k++) {
			StraightRampEntry const & entry = group.Copies[(std::size_t)k];
			if (!RMGRamps::Has_No_Jog(entry.Spec)) {
				ok = false;
				skipped_jog++;
				break;
			}
			MapRegionClass * hi_reg = NULL;
			MapRegionClass * lo_reg = NULL;
			if (!Is_Region_Pair_Ok(entry.HiID, entry.LoID, hi_reg, lo_reg)) {
				ok = false;
				skipped_room++;
				break;
			}
			if (k > 0) {
				RMGSymmetry::RampSpec const expected = RMGSymmetry::Transform_Ramp(group.Copies[0].Spec, center_sum, sym, k);
				if (expected.Kind != entry.Spec.Kind
					|| expected.C1 != entry.Spec.C1
					|| expected.C2 != entry.Spec.C2) {
					ok = false;
					skipped_room++;
					break;
				}
			}
			std::pair<int, int> const key(std::min(entry.HiID, entry.LoID), std::max(entry.HiID, entry.LoID));
			auto it = pair_counts.find(key);
			int const ramps_on_pair = (it != pair_counts.end()) ? it->second : 1;
			pair_min_ramps = std::min(pair_min_ramps, ramps_on_pair);
		}
		if (!ok) {
			continue;
		}

		for (int k = 0; k < expected_copies && ok; k++) {
			if (!Validate_Old_Rect(group.Copies[(std::size_t)k], placed_rooms)) {
				ok = false;
			}
		}
		if (!ok) {
			skipped_room++;
			continue;
		}

		// Proposal: one in three eligible straight ramps stays straight.
		if (RMGRamps::Should_Stay_Straight(stream(0, 2))) {
			skipped_roll++;
			continue;
		}

		int side0 = -1;
		int anchor0 = 0;
		int mid0 = 0;
		if (!RMGRamps::Anchor_From_Ramp_Spec(group.Copies[0].Spec, side0, anchor0, mid0)) {
			skipped_jog++;
			continue;
		}

		int const mirrored0 = stream(0, 1);
		bool fits[4] = {};
		int ox0_for[4] = {};
		int oy0_for[4] = {};
		for (int shape = 0; shape < 4; shape++) {
			if (!RMGRamps::Shape_Allowed(shape, pair_min_ramps, loaded_count)) {
				continue;
			}
			int const p0 = RMGRamps::Piece_Index(shape, side0, mirrored0);
			if (!RMGRamps::Is_Piece_Populated(p0, loaded_count)) {
				continue;
			}
			RMGRamps::PieceInfo const & info0 = RMGRamps::PIECES[p0];
			int ox0 = 0;
			int oy0 = 0;
			RMGRamps::Compute_Origin(info0, anchor0, mid0, ox0, oy0);

			bool all_fit = true;
			for (int k = 0; k < expected_copies && all_fit; k++) {
				int const pk = RMGRamps::Transform_Piece(p0, k);
				if (!RMGRamps::Is_Piece_Populated(pk, loaded_count)) {
					all_fit = false;
					break;
				}
				int ox_k = 0;
				int oy_k = 0;
				RMGRamps::Transform_Origin(info0, ox0, oy0, center_sum, sym, k, ox_k, oy_k);
				StraightRampEntry const & ek = group.Copies[(std::size_t)k];
				MapRegionClass * hi_reg = MapRegionClass::From_ID(ek.HiID);
				MapRegionClass * lo_reg = MapRegionClass::From_ID(ek.LoID);
				all_fit = Can_Place_Copy(ek, RMGRamps::PIECES[pk], ox_k, oy_k, hi_reg->CellHeight, lo_reg->CellHeight, placed_rooms);
			}
			if (all_fit) {
				fits[shape] = true;
				ox0_for[shape] = ox0;
				oy0_for[shape] = oy0;
			}
		}

		int const picked = RMGRamps::Pick_Shape(fits, last_shape, [&](int lo, int hi) { return(stream(lo, hi)); });
		if (picked < 0) {
			skipped_room++;
			continue;
		}

		int const p0 = RMGRamps::Piece_Index(picked, side0, mirrored0);
		RMGRamps::PieceInfo const & info0 = RMGRamps::PIECES[p0];
		for (int k = 0; k < expected_copies; k++) {
			int const pk = RMGRamps::Transform_Piece(p0, k);
			RMGRamps::PieceInfo const & infok = RMGRamps::PIECES[pk];
			int ox_k = 0;
			int oy_k = 0;
			RMGRamps::Transform_Origin(info0, ox0_for[picked], oy0_for[picked], center_sum, sym, k, ox_k, oy_k);
			StraightRampEntry const & ek = group.Copies[(std::size_t)k];
			MapRegionClass * hi_reg = MapRegionClass::From_ID(ek.HiID);
			MapRegionClass * lo_reg = MapRegionClass::From_ID(ek.LoID);
			Stamp_Curved_Ramp(ek, infok, ox_k, oy_k, hi_reg->CellHeight, lo_reg->CellHeight);
			placed_rooms.push_back(RMGRamps::Piece_Room_Rect(infok, ox_k, oy_k));
			placed_rooms.push_back(ek.OldRect);
		}
		last_shape = picked;
		placed_groups++;
		placed_copies += expected_copies;
	}

	DebugString("[CVRAMP] %d curved ramp groups (%d ramps) placed from %d straight groups (skipped_jog=%d skipped_room=%d skipped_roll=%d)\n",
		placed_groups, placed_copies, (int)groups.size(), skipped_jog, skipped_room, skipped_roll);
}
