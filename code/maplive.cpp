// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"
#include "maplive.h"

#include "_map.h"
#include "_rtti.h"
#include "_rules.h"
#include "_tactica.h"
#include "anim.h"
#include "animtype.h"
#include "archbridge.h"
#include "badlandsfloodruntime.h"
#include "bridge3d.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "crate.h"
#include "creekset.h"
#include "creekway.h"
#include "dbgprint.h"
#include "foot.h"
#include "globals.h"
#include "gpucrowds.h"
#include "gputerrain.h"
#include "groundrail.h"
#include "halfcliff.h"
#include "house.h"
#include "houstype.h"
#include "inline.h"
#include "isotype.h"
#include "light.h"
#include "lightcon.h"
#include "liveplay.h"
#include "lowbridge3d.h"
#include "map.h"
#include "mapobjects.h"
#include "mapsession.h"
#include "narrowbridge3d.h"
#include "narrowhigh.h"
#include "object.h"
#include "overlay.hh"
#include "overtype.h"
#include "ramp.hh"
#include "rulegate.h"
#include "rules.h"
#include "scenario.h"
#include "scheme.h"
#include "session.h"
#include "shroudsync.h"
#include "suspension.h"
#include "tactical.h"
#include "techno.h"
#include "terrain.h"
#include "tiberium.h"
#include "tube.h"
#include "tunnel3d.h"
#include "cliff3d.h"
#include "tunnelroof.h"
#include "urbandirector.h"
#include "wallsight.h"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <unordered_map>
#include <utility>
#include <vector>

namespace MapLive {
namespace {

struct StandingObject {
	ObjectClass * Obj = nullptr;
	bool WasOnBridge = false;
	bool SkipLift = false;
	int OldAGL = 0;
};

struct UniqueEdit {
	int X = 0;
	int Y = 0;
	MapLand::Cell After;
};

struct GroundCellSnapshot {
	int X = 0;
	int Y = 0;
	int Tile = 0;
	unsigned char SubTile = 0;
	signed char Height = 0;
	unsigned char Ramp = 0;
	int Land = 0;
	int Overlay = -1;
	unsigned char OverlayData = 0;
	bool RandomCrate = false;
};

struct GroundSnapshot {
	bool Valid = false;
	bool Checked = false;
	bool Passed = false;
	std::string FirstDiff;
	int PlayWidth = 0;
	int PlayHeight = 0;
	std::vector<GroundCellSnapshot> Cells;
};

bool TouchedBridge = false;
bool TouchedCreek = false;
bool TouchedWater = false;
bool TouchedBadlands = false;
bool HasDirtyBounds = false;
int DirtyMinX = 0;
int DirtyMinY = 0;
int DirtyMaxX = 0;
int DirtyMaxY = 0;

GroundSnapshot Remembered;

bool Can_Edit_Now()
{
	return LivePlay::Active()
		&& LivePlay::Editing()
		&& static_cast<int>(Frame) == 0
		&& TacticalMap != nullptr
		&& Scen != nullptr;
}

uint64_t Pack_Cell(int x, int y)
{
	return (static_cast<uint64_t>(static_cast<uint32_t>(x)) << 32) | static_cast<uint32_t>(y);
}

void Extend_Dirty_Bounds(int x0, int y0, int x1, int y1)
{
	if (!HasDirtyBounds) {
		HasDirtyBounds = true;
		DirtyMinX = x0;
		DirtyMinY = y0;
		DirtyMaxX = x1;
		DirtyMaxY = y1;
	} else {
		DirtyMinX = std::min(DirtyMinX, x0);
		DirtyMinY = std::min(DirtyMinY, y0);
		DirtyMaxX = std::max(DirtyMaxX, x1);
		DirtyMaxY = std::max(DirtyMaxY, y1);
	}
}

void Reset_Stroke_State()
{
	TouchedBridge = false;
	TouchedCreek = false;
	TouchedWater = false;
	TouchedBadlands = false;
	HasDirtyBounds = false;
	DirtyMinX = DirtyMinY = DirtyMaxX = DirtyMaxY = 0;
}

bool Is_Bridge_Cell(CellClass const & cc)
{
	if (cc.IsBridgeDeck || cc.IsUnderBridge || cc.WasUnderBridge) {
		return true;
	}
	if (Overlay_Is_High_Deck(cc.Overlay) || Overlay_Is_Any_Low_Bridge(cc.Overlay) || Low_Bridge_End_Index(cc.Overlay) != 0) {
		return true;
	}
	if (cc.Is_Tile_High_Bridge()) {
		return true;
	}
	int const further = IsometricTileTypeClass::Further_Set(cc.ITType);
	return further == HalfCliff::FURTHER_SUSPENSION_BRIDGES || further == HalfCliff::FURTHER_SMALL_BRIDGES;
}

bool Is_Creek_Cell(CellClass const & cc)
{
	return cc.Is_Tile_Creek() || CreekSet::Is_Running(static_cast<int>(cc.ITType), cc.SubTile);
}

bool Is_Water_Cell(CellClass const & cc)
{
	LandType const land = cc.Land_Type();
	if (land == LAND_WATER || land == LAND_ICE || land == LAND_BEACH) {
		return true;
	}
	if (cc.Is_Tile_Water() || cc.Is_Tile_Shore() || cc.Is_Tile_With_Water()
		|| cc.Is_Tile_Ice() || cc.Is_Tile_Swamp() || cc.Is_Tile_Dry_River()) {
		return true;
	}
	IsometricTileType const it = cc.ITType;
	if (it >= ISOTILE_FIRST && it < IsometricTileTypes.Count()) {
		if (it == IsometricTileTypeClass::WaterfallEast
			|| it == IsometricTileTypeClass::WaterfallWest
			|| it == IsometricTileTypeClass::WaterfallNorth
			|| it == IsometricTileTypeClass::WaterfallSouth) {
			return true;
		}
		if (CreekSet::Is_Running(static_cast<int>(it), cc.SubTile)) {
			return true;
		}
	}
	return false;
}

void Ensure_Tile_Loaded(IsometricTileType it)
{
	if (it < ISOTILE_FIRST || it >= IsometricTileTypes.Count()) {
		return;
	}
	IsometricTileTypeClass * cur = IsometricTileTypes[it];
	for (int guard = 0; cur != nullptr && guard < 64; ++guard) {
		if (cur->ObjectTypeClass::Get_Image_Data() == nullptr && cur->IsFileLoaded) {
			cur->Load_Tile_Image();
		}
		cur = cur->NextTileTypeInSet;
	}
}

void High_Deck_Axis(OverlayType ov, FacingType & facing, int & lanes)
{
	if (ov == OVERLAY_BRIDGE1 || ov == OVERLAY_RAIL_BRIDGE1) {
		facing = FACING_N;
		lanes = 3;
	} else if (ov == OVERLAY_BRIDGE2 || ov == OVERLAY_RAIL_BRIDGE2) {
		facing = FACING_W;
		lanes = 3;
	} else {
		facing = High_Bridge_Facing(ov);
		lanes = High_Bridge_Lanes(ov);
	}
}

// Visits every cell belonging to a high-bridge deck's strip (deck, across1..3, back, back2).
template <typename Fn>
void Visit_High_Deck_Strip(Cell const & deck_cell, OverlayType ov, Fn && fn)
{
	if (!Map.Is_Valid(deck_cell)) {
		return;
	}
	fn(deck_cell);
	if (Overlay_Is_Elevated_Rail(ov)) {
		return;
	}
	FacingType facing = FACING_N;
	int lanes = 3;
	High_Deck_Axis(ov, facing, lanes);

	Cell const c1 = Adjacent_Cell(deck_cell, facing);
	if (Map.Is_Valid(c1)) {
		fn(c1);
	}
	if (lanes == 1) {
		Cell const c2 = Adjacent_Cell(c1, facing);
		if (Map.Is_Valid(c2)) {
			fn(c2);
		}
		return;
	}
	Cell const c2 = Adjacent_Cell(c1, facing);
	if (Map.Is_Valid(c2)) {
		fn(c2);
	}
	Cell const c3 = Adjacent_Cell(c2, facing);
	if (Map.Is_Valid(c3)) {
		fn(c3);
	}
	if (lanes == 2) {
		return;
	}
	Cell const back = Adjacent_Cell(deck_cell, Facing_Sub(facing, FACING_180));
	if (Map.Is_Valid(back)) {
		fn(back);
		if (facing == FACING_W) {
			Cell const back2 = Adjacent_Cell(back, FACING_E);
			if (Map.Is_Valid(back2)) {
				fn(back2);
			}
		}
	}
}

void Clear_Bridge_Flags(CellClass & cc)
{
	cc.IsBridgeDeck = false;
	cc.IsUnderBridge = false;
	cc.IsBridgeTraversable = false;
	cc.IsBridgeSurface = false;
	cc.IsOvershadowed = false;
	cc.WasUnderBridge = false;
	cc.IsBridgeEastWest = false;
	cc.IsBridgeDamaged = false;
	cc.BridgeDeckCell = nullptr;
}

// Clears high-bridge flags directly without invoking Set_Under_Bridge(..., false), which would
// drop wrecks, set WasUnderBridge, kill units, and clobber neighbor OverlayData.
void Clear_High_Deck_Strip(Cell const & deck_cell, OverlayType ov, std::vector<Cell> & shadow_cells)
{
	if (!Map.Is_Valid(deck_cell) || !Map.In_Radar(deck_cell)) {
		return;
	}
	CellClass * const deck = &Map[deck_cell];
	Clear_Bridge_Flags(*deck);
	shadow_cells.push_back(deck_cell);
	if (Overlay_Is_Elevated_Rail(ov)) {
		return;
	}
	FacingType facing = FACING_N;
	int lanes = 3;
	High_Deck_Axis(ov, facing, lanes);

	Cell const c1 = Adjacent_Cell(deck_cell, facing);
	if (Map.Is_Valid(c1) && Map.In_Radar(c1)) {
		Clear_Bridge_Flags(Map[c1]);
		shadow_cells.push_back(c1);
	}
	if (lanes == 1) {
		Cell const c2 = Adjacent_Cell(c1, facing);
		if (Map.Is_Valid(c2) && Map.In_Radar(c2)) {
			Map[c2].IsBridgeSurface = false;
		}
		return;
	}
	Cell const c2 = Adjacent_Cell(c1, facing);
	if (Map.Is_Valid(c2) && Map.In_Radar(c2)) {
		Clear_Bridge_Flags(Map[c2]);
		shadow_cells.push_back(c2);
	}
	Cell const c3 = Adjacent_Cell(c2, facing);
	if (Map.Is_Valid(c3) && Map.In_Radar(c3)) {
		Map[c3].IsBridgeSurface = false;
	}
	if (lanes == 2) {
		return;
	}
	Cell const back = Adjacent_Cell(deck_cell, Facing_Sub(facing, FACING_180));
	if (Map.Is_Valid(back) && Map.In_Radar(back)) {
		Clear_Bridge_Flags(Map[back]);
		shadow_cells.push_back(back);
		if (facing == FACING_W) {
			Cell const back2 = Adjacent_Cell(back, FACING_E);
			if (Map.Is_Valid(back2) && Map.In_Radar(back2)) {
				CellClass & b2 = Map[back2];
				if (!b2.IsUnderBridge) {
					if (b2.BridgeDeckCell == deck) {
						b2.BridgeDeckCell = nullptr;
					}
					b2.IsOvershadowed = false;
					shadow_cells.push_back(back2);
				}
			}
		}
	}
}

// Applies high-bridge flags matching CellClass::Set_Under_Bridge / Set_Under_Rail_Bridge /
// Set_Elevated_Rail (cell.cpp:1663-1934, 7663-7672) while leaving OverlayData untouched so
// [OverlayDataPack] bytes match a fresh text reload verbatim.
void Apply_High_Deck_Strip(Cell const & deck_cell, OverlayType ov)
{
	if (!Map.Is_Valid(deck_cell) || !Map.In_Radar(deck_cell)) {
		return;
	}
	CellClass * const deck = &Map[deck_cell];
	if (Overlay_Is_Elevated_Rail(ov)) {
		deck->IsBridgeDeck = true;
		deck->IsUnderBridge = true;
		deck->IsBridgeTraversable = true;
		deck->IsBridgeSurface = true;
		deck->IsOvershadowed = true;
		deck->WasUnderBridge = false;
		return;
	}
	FacingType facing = FACING_N;
	int lanes = 3;
	High_Deck_Axis(ov, facing, lanes);
	bool const ew = (facing == FACING_N);

	deck->IsBridgeDeck = true;
	deck->IsUnderBridge = true;
	deck->IsBridgeTraversable = true;
	deck->IsBridgeSurface = true;
	deck->IsOvershadowed = true;
	deck->WasUnderBridge = false;
	deck->IsBridgeEastWest = ew;

	Cell const c1 = Adjacent_Cell(deck_cell, facing);
	if (Map.Is_Valid(c1) && Map.In_Radar(c1)) {
		CellClass & a1 = Map[c1];
		a1.BridgeDeckCell = deck;
		a1.IsUnderBridge = true;
		a1.IsBridgeTraversable = (lanes > 1);
		a1.IsBridgeSurface = true;
		a1.IsOvershadowed = true;
		a1.WasUnderBridge = false;
		a1.IsBridgeEastWest = ew;
	}
	if (lanes == 1) {
		Cell const c2 = Adjacent_Cell(c1, facing);
		if (Map.Is_Valid(c2) && Map.In_Radar(c2)) {
			Map[c2].IsBridgeSurface = true;
		}
		return;
	}
	Cell const c2 = Adjacent_Cell(c1, facing);
	if (Map.Is_Valid(c2) && Map.In_Radar(c2)) {
		CellClass & a2 = Map[c2];
		a2.BridgeDeckCell = deck;
		a2.IsUnderBridge = true;
		a2.IsBridgeTraversable = false;
		a2.IsBridgeSurface = true;
		a2.IsOvershadowed = true;
		a2.WasUnderBridge = false;
		a2.IsBridgeEastWest = ew;
	}
	Cell const c3 = Adjacent_Cell(c2, facing);
	if (Map.Is_Valid(c3) && Map.In_Radar(c3)) {
		Map[c3].IsBridgeSurface = true;
	}
	if (lanes == 2) {
		return;
	}
	Cell const back = Adjacent_Cell(deck_cell, Facing_Sub(facing, FACING_180));
	if (Map.Is_Valid(back) && Map.In_Radar(back)) {
		CellClass & bk = Map[back];
		bk.BridgeDeckCell = deck;
		bk.IsUnderBridge = true;
		bk.IsBridgeTraversable = true;
		bk.WasUnderBridge = false;
		bk.IsBridgeSurface = false;
		bk.IsOvershadowed = true;
		bk.IsBridgeEastWest = ew;
		if (facing == FACING_W) {
			Cell const back2 = Adjacent_Cell(back, FACING_E);
			if (Map.Is_Valid(back2) && Map.In_Radar(back2)) {
				CellClass & b2 = Map[back2];
				if (!b2.IsUnderBridge) {
					b2.BridgeDeckCell = deck;
				}
				b2.IsOvershadowed = true;
			}
		}
	}
}

void Remove_Cell_Tile_Anim(CellClass & cc)
{
	if (!cc.IsAnimAttached) {
		return;
	}
	if (cc.ITType >= ISOTILE_FIRST && cc.ITType < IsometricTileTypes.Count()) {
		IsometricTileTypeClass const * const itype = IsometricTileTypes[cc.ITType];
		if (itype != nullptr && itype->Anim != ANIM_NONE && itype->Anim >= ANIM_FIRST && itype->Anim < AnimTypes.Count()) {
			AnimTypeClass const * const target = AnimTypes[itype->Anim];
			Coord const expected = Coord(cc.CellID, LEVEL_LEPTON_H * cc.Height) + TacticalMap->Pixel_To_Coord_Absolute(itype->Offset);
			for (int i = Anims.Count() - 1; i >= 0; --i) {
				AnimClass * const anim = Anims[i];
				if (anim != nullptr && anim->IsAttachedToCell && anim->Class == target
					&& anim->PositionCoord.X == expected.X && anim->PositionCoord.Y == expected.Y) {
					delete anim;
					break;
				}
			}
		}
	}
	cc.IsAnimAttached = false;
}

void Remove_Overlay_Cell_Anim(CellClass & cc)
{
	if (cc.Overlay == OVERLAY_NONE || cc.Overlay < OVERLAY_FIRST || cc.Overlay >= OverlayTypes.Count()) {
		return;
	}
	OverlayTypeClass const * const otype = OverlayTypes[cc.Overlay];
	if (otype == nullptr || otype->CellAnim == nullptr) {
		return;
	}
	Coord const expected_cell = Coord(cc.CellID) + Coord(3 * CELL_LEPTON_W / 2, 3 * CELL_LEPTON_H / 2, 0);
	Coord const expected_center = cc.Center_Coord() + Coord(3 * CELL_LEPTON_W / 2, 3 * CELL_LEPTON_H / 2, 0);
	for (int i = Anims.Count() - 1; i >= 0; --i) {
		AnimClass * const anim = Anims[i];
		if (anim == nullptr || anim->Class != otype->CellAnim) {
			continue;
		}
		bool const match_cell = (anim->PositionCoord.X == expected_cell.X && anim->PositionCoord.Y == expected_cell.Y);
		bool const match_center = (anim->PositionCoord.X == expected_center.X && anim->PositionCoord.Y == expected_center.Y);
		if (match_cell || match_center) {
			delete anim;
			break;
		}
	}
}

void Spawn_Overlay_Cell_Anim(CellClass & cc)
{
	if (cc.Overlay == OVERLAY_NONE || cc.Overlay < OVERLAY_FIRST || cc.Overlay >= OverlayTypes.Count()) {
		return;
	}
	OverlayTypeClass const * const otype = OverlayTypes[cc.Overlay];
	if (otype == nullptr || otype->CellAnim == nullptr) {
		return;
	}
	Coord coord = Coord(cc.CellID);
	coord.Z = Map.Get_Height_GL(coord);
	AnimClass * const aptr = new AnimClass(otype->CellAnim, coord + Coord(3 * CELL_LEPTON_W / 2, 3 * CELL_LEPTON_H / 2, 0));
	TiberiumType const tibtype = cc.Tiberium_Type_Here();
	if (tibtype != TIBERIUM_NONE && tibtype >= TIBERIUM_FIRST && tibtype < Tiberiums.Count() && Tiberiums[tibtype] != nullptr) {
		int const color_idx = Tiberiums[tibtype]->Color;
		if (color_idx >= 0 && color_idx < ColorSchemes.Count() && ColorSchemes[color_idx] != nullptr) {
			aptr->AlternativeDrawer = ColorSchemes[color_idx]->Converter;
			aptr->AlternativeBrightness = cc.TileBrightness;
		}
	}
}

void Attach_Tile_Anim(CellClass & cc, IsometricTileTypeClass const * itype)
{
	if (cc.IsAnimAttached || itype == nullptr || itype->Anim == ANIM_NONE
		|| itype->Anim < ANIM_FIRST || itype->Anim >= AnimTypes.Count()
		|| itype->AttachesTo != cc.SubTile) {
		return;
	}
	Coord const anim_coord = Coord(cc.CellID, LEVEL_LEPTON_H * cc.Height) + TacticalMap->Pixel_To_Coord_Absolute(itype->Offset);
	AnimTypeClass const * const animtype = AnimTypes[itype->Anim];
	if (animtype == nullptr) {
		return;
	}
	ShapeFlags_Type const anim_flags = ShapeFlags_Type(SHAPE_ZREAD | SHAPE_WIN_REL | SHAPE_CENTER);
	int anim_zadjust = itype->ZAdjust;
	if (TunnelRoof::Is_Roof(animtype->Name())) {
		anim_zadjust = -45;
	}
	AnimClass * const anim = new AnimClass(animtype, anim_coord, 0, -1, anim_flags, 0);
	anim->Attach_To_Cell(anim_zadjust);
	cc.IsAnimAttached = true;
}

void Collect_Cell_Occupiers(Cell const & c, std::vector<ObjectClass *> & seen, std::vector<StandingObject> & out)
{
	if (!Map.Is_Valid(c) || !Map.In_Radar(c)) {
		return;
	}
	CellClass const & cc = Map[c];
	for (bool bridge : { false, true }) {
		for (ObjectClass * obj = cc.Cell_Occupier(bridge); obj != nullptr; obj = obj->Next) {
			if (!obj->IsActive || obj->IsInLimbo || !obj->IsDown) {
				continue;
			}
			if (obj->RTTI == RTTI_OVERLAY || obj->RTTI == RTTI_SMUDGE || obj->RTTI == RTTI_ISOTILE) {
				continue;
			}
			if (std::find(seen.begin(), seen.end(), obj) != seen.end()) {
				continue;
			}
			seen.push_back(obj);
			StandingObject rec;
			rec.Obj = obj;
			rec.WasOnBridge = obj->IsOnBridge;
			rec.OldAGL = obj->HeightAGL;
			if (obj->RTTI == RTTI_BUILDING) {
				BuildingClass const * const b = static_cast<BuildingClass const *>(obj);
				// ToTile and IsWall buildings self-destruct inside BuildingClass::Mark(MARK_DOWN_FORCED) (building.cpp:5561-5601).
				rec.SkipLift = (b->Class != nullptr && (b->Class->ToTile != nullptr || b->Class->IsWall));
			}
			out.push_back(rec);
		}
	}
}

void Lift_Standing_Objects(std::vector<StandingObject> const & list)
{
	for (StandingObject const & rec : list) {
		if (!rec.SkipLift) {
			rec.Obj->Mark(MARK_UP);
		}
	}
}

void Reseat_Standing_Objects(std::vector<StandingObject> const & list)
{
	// Re-seat buildings before ground-cover TerrainClass objects so BuildingClass::Mark(MARK_DOWN_FORCED)
	// does not delete any ground cover via Remove_Ground_Cover (building.cpp:5606-5614).
	for (int pass = 0; pass < 2; ++pass) {
		bool const want_buildings = (pass == 0);
		for (StandingObject const & rec : list) {
			ObjectClass * const obj = rec.Obj;
			bool const is_building = (obj->RTTI == RTTI_BUILDING);
			if (is_building != want_buildings) {
				continue;
			}
			if (is_building) {
				BuildingClass * const b = static_cast<BuildingClass *>(obj);
				if (rec.SkipLift) {
					if (b->Class != nullptr) {
						b->PositionCoord = b->Class->Coord_Fixup(b->PositionCell);
					}
					b->Set_Anim_Coords();
					b->Mark(MARK_CHANGE);
				} else {
					b->Mark(MARK_DOWN_FORCED);
				}
				if (b->LightSource != nullptr) {
					b->LightSource->Position = b->Center_Coord();
					if (b->LightSource->Is_Enabled()) {
						b->LightSource->Recalculate_Affected_Cells(false);
					}
				}
				if (Map.Is_Valid(b->PositionCell)) {
					Map[b->PositionCell].Register_For_Redraw();
				}
				b->Update_Radar_Position(true);
				continue;
			}

			Cell const oc = obj->Get_Cell();
			bool const can_bridge = Map.Is_Valid(oc) && Map[oc].IsUnderBridge;
			obj->IsOnBridge = rec.WasOnBridge && can_bridge;

			Coord pos = obj->Get_Coord();
			int z = Map.Get_Height_GL(pos);
			if (obj->IsOnBridge) {
				z += Map[oc].Bridge_Height_Leptons(pos);
			}
			if (rec.OldAGL > 0) {
				z += rec.OldAGL;
			}
			pos.Z = z;
			obj->PositionCoord = pos;
			obj->Mark(MARK_DOWN_FORCED);

			if ((obj->RTTI == RTTI_UNIT || obj->RTTI == RTTI_AIRCRAFT) && Map.Is_Valid(oc)) {
				FootClass * const foot = static_cast<FootClass *>(obj);
				if (foot->Locomotion != nullptr) {
					foot->Locomotion->Force_New_Slope(obj->IsOnBridge ? RAMP_NONE : Map[oc].Ramp);
				}
			}
			if (obj->RTTI == RTTI_TERRAIN) {
				TerrainClass * const t = static_cast<TerrainClass *>(obj);
				if (t->Light_Source() != nullptr) {
					t->Light_Source()->Position = t->Center_Coord();
					if (t->Light_Source()->Is_Enabled()) {
						t->Light_Source()->Recalculate_Affected_Cells(false);
					}
				}
			}
			if (TechnoClass * const tech = Dynamic_Cast<TechnoClass *>(obj)) {
				tech->Update_Radar_Position(true);
			}
		}
	}
}

void Reapply_Shadow_Casters(std::vector<Cell> const & shadow_cells)
{
	if (shadow_cells.empty()) {
		return;
	}
	int sx0 = INT_MAX;
	int sy0 = INT_MAX;
	int sx1 = INT_MIN;
	int sy1 = INT_MIN;
	for (Cell const & sc : shadow_cells) {
		if (!Map.Is_Valid(sc) || !Map.In_Radar(sc)) {
			continue;
		}
		if (!Map[sc].IsUnderBridge) {
			Map[sc].IsOvershadowed = false;
		}
		sx0 = std::min(sx0, static_cast<int>(sc.X));
		sy0 = std::min(sy0, static_cast<int>(sc.Y));
		sx1 = std::max(sx1, static_cast<int>(sc.X));
		sy1 = std::max(sy1, static_cast<int>(sc.Y));
	}
	if (sx1 < sx0 || sy1 < sy0) {
		return;
	}
	for (int y = sy0 - 4; y <= sy1 + 4; ++y) {
		for (int x = sx0 - 4; x <= sx1 + 4; ++x) {
			Cell const c(x, y);
			if (!Map.Is_Valid(c) || !Map.In_Radar(c)) {
				continue;
			}
			CellClass const & cc = Map[c];
			if (cc.ITType >= ISOTILE_FIRST && cc.ITType < IsometricTileTypes.Count()) {
				IsometricTileTypeClass const * const itype = IsometricTileTypes[cc.ITType];
				if (itype != nullptr && itype->IsShadowCaster) {
					Cell const * list = itype->Shadow_Caster_List();
					if (list != nullptr) {
						while (*list != REFRESH_EOL && *list != CELL_NONE) {
							Cell const target = c + *list;
							if (Map.Is_Valid(target) && Map.In_Radar(target)) {
								Map[target].IsOvershadowed = true;
							}
							++list;
						}
					}
				}
			}
			if (Overlay_Is_High_Deck(cc.Overlay)) {
				Apply_High_Deck_Strip(c, cc.Overlay);
			}
		}
	}
}

OverlayType Resolve_Overlay(std::int32_t raw_ov)
{
	if (raw_ov == MapLand::OVERLAY_NONE || raw_ov < OVERLAY_FIRST || raw_ov >= OverlayTypes.Count()) {
		return OVERLAY_NONE;
	}
	OverlayType const ov = static_cast<OverlayType>(raw_ov);
	OverlayTypeClass const * const otype = OverlayTypes[ov];
	if (otype == nullptr) {
		return OVERLAY_NONE;
	}
	if (otype->Get_Image_Data() == nullptr && otype->CellAnim == nullptr) {
		return OVERLAY_NONE;
	}
	if (Session.Type != GAME_NORMAL && otype->IsCrate && !(RuleGate::Map_Crates_Kept() && Rule != nullptr && Rule->MapCratesKept)) {
		return OVERLAY_NONE;
	}
	return ov;
}

} // namespace

void Show(MapLand::Change const & change, bool dragging)
{
	if (!Can_Edit_Now() || change.Empty()) {
		return;
	}

	// Coalesce repeated coordinates (last After wins) and skip cells outside In_Radar.
	std::vector<UniqueEdit> edits;
	edits.reserve(change.Edits.size());
	std::unordered_map<uint64_t, std::size_t> by_cell;
	by_cell.reserve(change.Edits.size());
	int min_x = INT_MAX;
	int min_y = INT_MAX;
	int max_x = INT_MIN;
	int max_y = INT_MIN;

	for (MapLand::CellEdit const & raw : change.Edits) {
		Cell const c(raw.X, raw.Y);
		if (!Map.Is_Valid(c) || !Map.In_Radar(c)) {
			continue;
		}
		uint64_t const key = Pack_Cell(raw.X, raw.Y);
		auto it = by_cell.find(key);
		if (it != by_cell.end()) {
			edits[it->second].After = raw.After;
		} else {
			by_cell.emplace(key, edits.size());
			edits.push_back(UniqueEdit{ raw.X, raw.Y, raw.After });
			min_x = std::min(min_x, raw.X);
			min_y = std::min(min_y, raw.Y);
			max_x = std::max(max_x, raw.X);
			max_y = std::max(max_y, raw.Y);
		}
	}
	if (edits.empty()) {
		return;
	}
	Extend_Dirty_Bounds(min_x, min_y, max_x, max_y);

	bool local_bridge = false;
	bool local_creek = false;
	bool local_water = false;
	bool touched_tiberium = false;

	// Collect standing objects on edited cells and any high-bridge strips being altered,
	// plus old shadow-caster targets and old high-deck cells before mutating the map.
	std::vector<ObjectClass *> seen_objs;
	std::vector<StandingObject> standing;
	std::vector<std::pair<Cell, OverlayType>> old_high_decks;
	std::vector<Cell> cleared_shadow_cells;

	for (UniqueEdit const & e : edits) {
		Cell const c(e.X, e.Y);
		CellClass const & cc = Map[c];
		Collect_Cell_Occupiers(c, seen_objs, standing);
		if (Overlay_Is_High_Deck(cc.Overlay)) {
			old_high_decks.emplace_back(c, cc.Overlay);
			Visit_High_Deck_Strip(c, cc.Overlay, [&](Cell const & sc) {
				Collect_Cell_Occupiers(sc, seen_objs, standing);
			});
		}
		OverlayType const next_ov = (e.After.Overlay >= OVERLAY_FIRST && e.After.Overlay < OverlayTypes.Count())
			? static_cast<OverlayType>(e.After.Overlay)
			: OVERLAY_NONE;
		if (Overlay_Is_High_Deck(next_ov)) {
			Visit_High_Deck_Strip(c, next_ov, [&](Cell const & sc) {
				Collect_Cell_Occupiers(sc, seen_objs, standing);
			});
		}
		if (Is_Bridge_Cell(cc)) {
			local_bridge = true;
		}
		if (Is_Creek_Cell(cc)) {
			local_creek = true;
		}
		if (Is_Water_Cell(cc)) {
			local_water = true;
		}
		if (cc.Tiberium_Type_Here() != TIBERIUM_NONE) {
			touched_tiberium = true;
		}
		if (cc.ITType >= ISOTILE_FIRST && cc.ITType < IsometricTileTypes.Count()) {
			IsometricTileTypeClass const * const itype = IsometricTileTypes[cc.ITType];
			if (itype != nullptr && itype->IsShadowCaster) {
				Cell const * list = itype->Shadow_Caster_List();
				if (list != nullptr) {
					while (*list != REFRESH_EOL && *list != CELL_NONE) {
						Cell const target = c + *list;
						if (Map.Is_Valid(target)) {
							cleared_shadow_cells.push_back(target);
						}
						++list;
					}
				}
			}
		}
	}

	// Lift standing objects before altering cell heights, ramps, or bridge flags.
	Lift_Standing_Objects(standing);

	// Remove old cell-attached anims and clear old high-bridge strips cleanly.
	for (UniqueEdit const & e : edits) {
		CellClass & cc = Map[Cell(e.X, e.Y)];
		Remove_Cell_Tile_Anim(cc);
		Remove_Overlay_Cell_Anim(cc);
	}
	for (auto const & deck : old_high_decks) {
		Clear_High_Deck_Strip(deck.first, deck.second, cleared_shadow_cells);
	}

	// Write new ground values matching MapClass::Read_Binary_5 + OverlayClass::Read_INI.
	for (UniqueEdit const & e : edits) {
		Cell const c(e.X, e.Y);
		CellClass & cc = Map[c];
		OverlayType const old_ov = cc.Overlay;
		MapLand::Cell const & after = e.After;

		if (!after.Present) {
			cc.ITType = ISOTILE_NONE;
			cc.SubTile = 0;
			cc.Height = 0;
			cc.IsIceGrowthAllowed = 0;
		} else {
			IsometricTileType it = (after.Tile == MapLand::TILE_NONE)
				? ISOTILE_NONE
				: static_cast<IsometricTileType>(after.Tile);
			if (it != ISOTILE_NONE) {
				it = IsometricTileTypeClass::Fixup_Tile_Type(it);
				if (it < ISOTILE_FIRST || it >= IsometricTileTypes.Count()) {
					it = ISOTILE_NONE;
				}
			}
			cc.ITType = it;
			cc.SubTile = after.SubTile;
			cc.Height = after.Height;
			cc.IsIceGrowthAllowed = after.Ice;
		}

		Ensure_Tile_Loaded(cc.ITType);
		if (cc.ITType != ISOTILE_NONE && cc.ITType >= ISOTILE_FIRST && cc.ITType < IsometricTileTypes.Count()) {
			IsometricTileTypeClass * const itype = IsometricTileTypes[cc.ITType];
			if (itype != nullptr && itype->Is_Tile_Index_Valid(cc.SubTile, false)) {
				cc.Ramp = static_cast<unsigned char>(itype->Ramp_Type(cc.SubTile));
			} else {
				cc.Ramp = RAMP_NONE;
			}
		} else {
			cc.Ramp = RAMP_NONE;
		}

		cc.Overlay = Resolve_Overlay(after.Overlay);
		cc.OverlayData = after.OverlayData;
		cc.WasUnderBridge = false;
		if (old_ov != cc.Overlay) {
			WallSight::Sync_Cell(c);
		}
	}

	// Re-apply high-bridge strips across the edit neighborhood so surviving adjacent spans keep intact flags.
	for (int y = min_y - 3; y <= max_y + 3; ++y) {
		for (int x = min_x - 3; x <= max_x + 3; ++x) {
			Cell const c(x, y);
			if (Map.Is_Valid(c) && Map.In_Radar(c) && Overlay_Is_High_Deck(Map[c].Overlay)) {
				Apply_High_Deck_Strip(c, Map[c].Overlay);
			}
		}
	}

	// Smooth LAT and ramp tiles on edited cells and their 1-cell border (after all edited Ramp values are set).
	for (int y = min_y - 1; y <= max_y + 1; ++y) {
		for (int x = min_x - 1; x <= max_x + 1; ++x) {
			Cell const c(x, y);
			if (!Map.Is_Valid(c) || !Map.In_Radar(c)) {
				continue;
			}
			CellClass & cc = Map[c];
			cc.Fixup_LAT();
			Ensure_Tile_Loaded(cc.ITType);
		}
	}

	// Recalculate land types, ramps, elevation, tile anims, and behind-cliff impassability on a 2-cell border.
	// Discard any 0-length stub TubeClass that Recalc_Attributes creates so live edits never mutate sim Tubes[].
	int const tubes_before = Tubes.Count();
	for (int y = min_y - 2; y <= max_y + 2; ++y) {
		for (int x = min_x - 2; x <= max_x + 2; ++x) {
			Cell const c(x, y);
			if (!Map.Is_Valid(c) || !Map.In_Radar(c)) {
				continue;
			}
			Ensure_Tile_Loaded(Map[c].ITType);
			Map[c].Recalc_Attributes();
		}
	}
	for (int i = Tubes.Count() - 1; i >= tubes_before; --i) {
		delete Tubes[i];
	}

	// Detect post-edit flags (water, bridge, creek, Tiberium) and check nearby water banks.
	for (UniqueEdit const & e : edits) {
		CellClass const & cc = Map[Cell(e.X, e.Y)];
		if (Is_Bridge_Cell(cc)) {
			local_bridge = true;
		}
		if (Is_Creek_Cell(cc)) {
			local_creek = true;
		}
		if (Is_Water_Cell(cc)) {
			local_water = true;
		}
		if (cc.Tiberium_Type_Here() != TIBERIUM_NONE) {
			touched_tiberium = true;
		}
	}
	if (!local_water) {
		for (int y = min_y - 2; y <= max_y + 2 && !local_water; ++y) {
			for (int x = min_x - 2; x <= max_x + 2; ++x) {
				Cell const c(x, y);
				if (Map.Is_Valid(c) && Map.In_Radar(c) && Is_Water_Cell(Map[c])) {
					local_water = true;
					break;
				}
			}
		}
	}

	// Match MapClass::Overpass Tiberium density smoothing on edited Tiberium and its 8-neighbors.
	if (touched_tiberium) {
		for (int y = min_y - 1; y <= max_y + 1; ++y) {
			for (int x = min_x - 1; x <= max_x + 1; ++x) {
				Cell const c(x, y);
				if (Map.Is_Valid(c) && Map.In_Radar(c)) {
					Map[c].Tiberium_Adjust(false);
				}
			}
		}
	}

	// Restore shadows cast onto cleared shadow cells from remaining cliff casters and bridge strips.
	Reapply_Shadow_Casters(cleared_shadow_cells);

	// Refresh drawers/lighting across the edited neighborhood, spawn overlay cell anims, and set wall ownership.
	for (int y = min_y - 2; y <= max_y + 2; ++y) {
		for (int x = min_x - 2; x <= max_x + 2; ++x) {
			Cell const c(x, y);
			if (Map.Is_Valid(c) && Map.In_Radar(c)) {
				Map[c].Init_Drawer();
			}
		}
	}
	for (UniqueEdit const & e : edits) {
		CellClass & cc = Map[Cell(e.X, e.Y)];
		if (cc.Overlay != OVERLAY_NONE && cc.Overlay < OverlayTypes.Count() && OverlayTypes[cc.Overlay] != nullptr) {
			if (OverlayTypes[cc.Overlay]->CellAnim != nullptr) {
				Spawn_Overlay_Cell_Anim(cc);
			}
			if (OverlayTypes[cc.Overlay]->IsWall) {
				cc.Set_Wall_Owner();
			}
		}
	}

	// Re-seat lifted standing objects onto the updated ground/bridge heights.
	Reseat_Standing_Objects(standing);

	// Refresh radar pixels and dirty screen rectangles across the edited area and relief border.
	for (int y = min_y - 2; y <= max_y + 2; ++y) {
		for (int x = min_x - 2; x <= max_x + 2; ++x) {
			Cell const c(x, y);
			if (Map.Is_Valid(c) && Map.In_Radar(c)) {
				Map[c].Register_For_Redraw();
			}
		}
	}

	TouchedBridge = TouchedBridge || local_bridge;
	TouchedCreek = TouchedCreek || local_creek;
	TouchedWater = TouchedWater || local_water;
	if (Scen->Theater == THEATER_BADLANDS) {
		TouchedBadlands = true;
	}

	ShroudSync::Touch_All();
	Map.Flag_To_Redraw();
	GpuTerrain_Note_Terrain_Edit(min_x, min_y, max_x, max_y, dragging ? false : local_water, dragging ? false : local_bridge);
}

void Finish()
{
	if (!Can_Edit_Now()) {
		Reset_Stroke_State();
		return;
	}
	if (!HasDirtyBounds) {
		return;
	}

	if (TouchedBridge) {
		NarrowHigh::Clear();
		NarrowHigh::Read_Wrecks();
		ArchBridge::Read_Map();
		Suspension::Read_Map();
	}
	// The models stand by the tiles and by the ground under them, so any stroke may change them.
	Bridge3D::Read_Map();
	LowBridge3D::Read_Map();
	NarrowBridge3D::Read_Map();
	Tunnel3D::Read_Map();
	Cliff3D::Read_Map();
	GroundRail::Read_Map();
	UrbanDirector::Invalidate_Static_Geofences();
	GpuCrowds::Clear();
	if (TouchedCreek) {
		CreekWay::Look_At_Map();
	}
	if (TouchedBadlands) {
		BadlandsFlood::Rebuild_Channel_Map();
	}

	// Notify GPU terrain once more after whole-map bridge visuals (Suspension/ArchBridge) finish rebuilding
	// so sun-shadow deck footprints include any newly placed or removed suspension crossings.
	GpuTerrain_Note_Terrain_Edit(DirtyMinX, DirtyMinY, DirtyMaxX, DirtyMaxY, TouchedWater, TouchedBridge);
	ShroudSync::Touch_All();
	Map.Flag_To_Redraw();
	Reset_Stroke_State();
}

void Show_Tubes(std::vector<MapLand::Tube> const & tubes)
{
	if (!Can_Edit_Now()) {
		return;
	}
	bool any = false;
	int min_x = INT_MAX;
	int min_y = INT_MAX;
	int max_x = INT_MIN;
	int max_y = INT_MIN;

	auto touch_mouth = [&](MapLand::Place const & p) {
		Cell const center(p.X, p.Y);
		if (!Map.Is_Valid(center) || !Map.In_Radar(center)) {
			return;
		}
		for (int dy = -2; dy <= 2; ++dy) {
			for (int dx = -2; dx <= 2; ++dx) {
				Cell const nb(p.X + dx, p.Y + dy);
				if (!Map.Is_Valid(nb) || !Map.In_Radar(nb)) {
					continue;
				}
				CellClass & cc = Map[nb];
				if (!cc.IsAnimAttached && cc.ITType >= ISOTILE_FIRST && cc.ITType < IsometricTileTypes.Count()) {
					Attach_Tile_Anim(cc, IsometricTileTypes[cc.ITType]);
				}
				cc.Register_For_Redraw();
			}
		}
		min_x = std::min(min_x, p.X - 2);
		min_y = std::min(min_y, p.Y - 2);
		max_x = std::max(max_x, p.X + 2);
		max_y = std::max(max_y, p.Y + 2);
		any = true;
	};

	for (MapLand::Tube const & tube : tubes) {
		touch_mouth(tube.Enter);
		touch_mouth(tube.Exit);
	}
	if (any) {
		Tunnel3D::Read_Map();
		Cliff3D::Read_Map();
		Map.Flag_To_Redraw();
		GpuTerrain_Note_Terrain_Edit(min_x, min_y, max_x, max_y, false, false);
	}
}

void Sync_Huts(std::vector<HutSpec> const & huts)
{
	if (!Can_Edit_Now()) {
		return;
	}
	if (MapSession::Is_Open()) {
		(void)MapObjects::Sync_Live(MapSession::Project().Text());
		return;
	}

	struct DesiredHut {
		Cell At;
		StructType Type = STRUCT_NONE;
		HouseClass * House = nullptr;
	};

	auto pick_house = [](std::string const & name) -> HouseClass * {
		if (!name.empty()) {
			if (HouseClass * const h = House_From_Name(name.c_str())) {
				return h;
			}
		}
		for (char const * fallback : { "Neutral", "Civilian", "Special" }) {
			if (HouseClass * const h = House_From_Name(fallback)) {
				return h;
			}
		}
		for (int i = 0; i < Houses.Count(); ++i) {
			if (Houses[i] != nullptr && Houses[i]->Class != nullptr && Houses[i]->Class->IsMultiplayPassive) {
				return Houses[i];
			}
		}
		return Houses.Count() > 0 ? Houses[0] : nullptr;
	};

	std::vector<DesiredHut> desired;
	desired.reserve(huts.size());
	for (HutSpec const & spec : huts) {
		StructType sid = BuildingTypeClass::From_Name(spec.Type.c_str());
		if (sid != STRUCT_NONE) {
			StructType const placed = BuildingTypeClass::Scenario_Placed_Type(sid);
			if (placed != STRUCT_NONE) {
				sid = placed;
			}
		}
		if (sid == STRUCT_NONE || sid < STRUCT_FIRST || sid >= BuildingTypes.Count()) {
			continue;
		}
		BuildingTypeClass const * const btype = BuildingTypes[sid];
		if (btype == nullptr || !btype->IsBridgeRepairHut) {
			continue;
		}
		Cell const c(spec.X, spec.Y);
		if (!Map.Is_Valid(c) || !Map.In_Radar(c)) {
			continue;
		}
		HouseClass * const house = pick_house(spec.House);
		if (house == nullptr) {
			continue;
		}
		desired.push_back(DesiredHut{ c, sid, house });
	}

	std::vector<bool> matched(desired.size(), false);
	bool any = false;

	for (int i = Buildings.Count() - 1; i >= 0; --i) {
		BuildingClass * const b = Buildings[i];
		if (b == nullptr || !b->IsActive || b->IsInLimbo || b->Class == nullptr || !b->Class->IsBridgeRepairHut) {
			continue;
		}
		bool keep = false;
		for (std::size_t j = 0; j < desired.size(); ++j) {
			if (!matched[j] && desired[j].Type == b->Class->HeapID && desired[j].At == b->PositionCell) {
				matched[j] = true;
				keep = true;
				break;
			}
		}
		if (keep) {
			continue;
		}
		Cell const at = b->PositionCell;
		int const bh = b->Class->Height();
		if (b->IsSelected) {
			b->Unselect();
		}
		b->Limbo();
		delete b;
		if (Map.Is_Valid(at) && Map.In_Radar(at)) {
			Map[at].Register_For_Redraw();
		}
		GpuTerrain_Note_Ground_Change(at.Y, at.Y + std::max(0, bh - 1));
		any = true;
	}

	for (std::size_t j = 0; j < desired.size(); ++j) {
		if (matched[j]) {
			continue;
		}
		DesiredHut const & d = desired[j];
		if (Map[d.At].Cell_Building() != nullptr) {
			continue;
		}
		++ScenarioInit;
		BuildingClass * const b = new BuildingClass(BuildingTypes[d.Type], d.House);
		bool placed = false;
		if (b != nullptr) {
			b->IsAllowedToSell = false;
			b->IsToRebuild = false;
			b->IsToRepair = false;
			b->IsNominal = false;
			b->Strength = b->Class->MaxStrength;
			placed = b->Unlimbo(Coord(d.At), DIR_N);
			if (placed) {
				b->IsALemon = false;
			} else {
				delete b;
			}
		}
		--ScenarioInit;
		if (placed && b != nullptr) {
			if (PlayerPtr != nullptr) {
				b->Revealed(PlayerPtr);
			}
			b->Update_Radar_Position(true);
			Map[d.At].Register_For_Redraw();
			GpuTerrain_Note_Ground_Change(d.At.Y, d.At.Y + std::max(0, b->Class->Height() - 1));
			any = true;
		}
	}

	if (any) {
		Map.Flag_To_Redraw();
	}
}

bool Is_Battle_Random_Crate(Cell const & c)
{
	if (!Map.Is_Valid(c) || !Map.In_Radar(c)) {
		return false;
	}
	CellClass const & cc = Map[c];
	if (cc.Overlay < OVERLAY_FIRST || cc.Overlay >= OverlayTypes.Count()) {
		return false;
	}
	OverlayTypeClass const * const otype = OverlayTypes[cc.Overlay];
	if (otype == nullptr || !otype->IsCrate) {
		return false;
	}
	for (int i = 0; i < Map.Crate_Count(); ++i) {
		if (Map.Crate_At(i).Is_Here(c)) {
			return true;
		}
	}
	return false;
}

void Remember_Ground()
{
	Remembered.Valid = false;
	Remembered.Checked = false;
	Remembered.Passed = false;
	Remembered.FirstDiff.clear();
	Remembered.Cells.clear();
	Remembered.PlayWidth = Map.PlayRect.Width;
	Remembered.PlayHeight = Map.PlayRect.Height;
	int const extent = Map.Cell_Extent();
	if (Remembered.PlayWidth <= 0 || Remembered.PlayHeight <= 0 || extent <= 1) {
		return;
	}
	Remembered.Cells.reserve(static_cast<std::size_t>(Remembered.PlayHeight) * static_cast<std::size_t>(2 * Remembered.PlayWidth));
	for (int y = 1; y < extent; ++y) {
		for (int x = 1; x < extent; ++x) {
			Cell const c(x, y);
			if (!Map.Is_Valid(c) || !Map.In_Radar(c)) {
				continue;
			}
			CellClass const & cc = Map[c];
			Remembered.Cells.push_back(GroundCellSnapshot{
				x,
				y,
				static_cast<int>(cc.ITType),
				cc.SubTile,
				static_cast<signed char>(cc.Height),
				cc.Ramp,
				static_cast<int>(cc.Land_Type()),
				static_cast<int>(cc.Overlay),
				cc.OverlayData,
				Is_Battle_Random_Crate(c)
			});
		}
	}
	Remembered.Valid = true;
}

namespace {

bool Compare_Ground_Now(std::string & first)
{
	first.clear();
	if (!Remembered.Valid) {
		first = "No ground snapshot was remembered before checking.";
		return false;
	}
	if (Map.PlayRect.Width != Remembered.PlayWidth || Map.PlayRect.Height != Remembered.PlayHeight) {
		char buf[128];
		std::snprintf(buf, sizeof(buf), "Map size changed from %dx%d to %dx%d.",
			Remembered.PlayWidth, Remembered.PlayHeight,
			static_cast<int>(Map.PlayRect.Width), static_cast<int>(Map.PlayRect.Height));
		first = buf;
		return false;
	}
	constexpr int MAX_LOG_DIFFS = 40;
	int diff_count = 0;
	for (GroundCellSnapshot const & s : Remembered.Cells) {
		Cell const c(s.X, s.Y);
		if (!Map.Is_Valid(c) || !Map.In_Radar(c)) {
			char buf[96];
			std::snprintf(buf, sizeof(buf), "Cell (%d,%d) is no longer inside the map.", s.X, s.Y);
			++diff_count;
			if (first.empty()) {
				first = buf;
			}
			if (diff_count <= MAX_LOG_DIFFS) {
				DebugString("MapLive::Same_Ground diff %d: %s\n", diff_count, buf);
			}
			continue;
		}
		CellClass const & cc = Map[c];
		int const tile = static_cast<int>(cc.ITType);
		signed char const height = static_cast<signed char>(cc.Height);
		int const land = static_cast<int>(cc.Land_Type());
		int const ov = static_cast<int>(cc.Overlay);
		bool const skip_ov = s.RandomCrate || Is_Battle_Random_Crate(c);
		bool const base_diff = (tile != s.Tile || cc.SubTile != s.SubTile || height != s.Height
			|| cc.Ramp != s.Ramp || land != s.Land);
		bool const ov_diff = (!skip_ov && (ov != s.Overlay || cc.OverlayData != s.OverlayData));
		if (base_diff || ov_diff) {
			char buf[256];
			std::snprintf(buf, sizeof(buf),
				"Cell (%d,%d) differs: live=(tile=%d sub=%u h=%d ramp=%u land=%d ov=%d ovd=%u) "
				"reloaded=(tile=%d sub=%u h=%d ramp=%u land=%d ov=%d ovd=%u).",
				s.X, s.Y,
				s.Tile, static_cast<unsigned>(s.SubTile), static_cast<int>(s.Height),
				static_cast<unsigned>(s.Ramp), s.Land, s.Overlay, static_cast<unsigned>(s.OverlayData),
				tile, static_cast<unsigned>(cc.SubTile), static_cast<int>(height),
				static_cast<unsigned>(cc.Ramp), land, ov, static_cast<unsigned>(cc.OverlayData));
			++diff_count;
			if (first.empty()) {
				first = buf;
			}
			if (diff_count <= MAX_LOG_DIFFS) {
				DebugString("MapLive::Same_Ground diff %d: %s\n", diff_count, buf);
			}
		}
	}
	if (diff_count > 0) {
		DebugString("MapLive::Same_Ground: %d differing cells in all (logged first %d).\n",
			diff_count, std::min(diff_count, MAX_LOG_DIFFS));
		return false;
	}
	return true;
}

} // namespace

void Check_Remembered_Ground()
{
	if (!Remembered.Valid || Remembered.Checked) {
		return;
	}
	Remembered.Passed = Compare_Ground_Now(Remembered.FirstDiff);
	Remembered.Checked = true;
}

bool Same_Ground(std::string & first)
{
	if (Remembered.Checked) {
		first = Remembered.FirstDiff;
		return Remembered.Passed;
	}
	return Compare_Ground_Now(first);
}

} // namespace MapLive
