/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "buildlevelplan.h"

#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_tactica.h"
#include "_xmouse.h"
#include "building.h"
#include "buildgrid.h"
#include "buildplan.h"
#include "builtype.h"
#include "cell.h"
#include "cliffcollapse.h"
#include "dialog.h"
#include "foot.h"
#include "globals.h"
#include "horde.h"
#include "house.h"
#include "hud.h"
#include "inline.h"
#include "isotype.h"
#include "mouse.h"
#include "observerzoom.h"
#include "partsys.h"
#include "ramp.hh"
#include "rampcorners.h"
#include "rulegate.h"
#include "rules.h"
#include "scheme.h"
#include "session.h"
#include "smartdeform.h"
#include "surface.h"
#include "tactical.h"
#include "terrain.h"
#include "video.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>


namespace
{
	int const PREVIEW_REFRESH_FRAMES = 8;
	int const MAX_DUST_CELLS = 24;

	// Matches paveplan.cpp so building levelling reads with the same visual language as pavement.
	unsigned char const CUT_R = 255, CUT_G = 176, CUT_B = 40;
	unsigned char const FILL_R = 72, FILL_G = 160, FILL_B = 255;


	bool Is_Hidden_From_House(ObjectClass const * object, HouseClass const * house)
	{
		return(object != NULL && house != NULL && object->Is_Techno()
			&& object->Owner_HouseClass() != house
			&& object->Visual_Character(false, (HouseClass *)house) == VISUAL_HIDDEN);
	}


	bool Will_Move_For_Build(ObjectClass const * object, HouseClass const * house)
	{
		if (object == NULL || !object->Is_Foot() || object->RTTI == RTTI_AIRCRAFT) {
			return(false);
		}
		FootClass const * foot = (FootClass const *)object;
		if (foot->House == NULL || (foot->House != house && !house->Is_Ally(foot->House))) {
			return(false);
		}
		if (foot->IsInLimbo || foot->Strength <= 0 || foot->IsDeploying) {
			return(false);
		}
		if (foot->Mission == MISSION_UNLOAD || foot->Mission == MISSION_CONSTRUCTION || foot->Mission == MISSION_DECONSTRUCTION) {
			return(false);
		}
		return(!foot->Is_Immobilized());
	}


	// Terrain and static map features only, never inspecting live occupiers (safe under fog).
	bool Cell_Terrain_Levelable(Cell const & cell)
	{
		if (!Map.In_Radar(cell)) {
			return(false);
		}
		CellClass const & cellref = Map[cell];
		switch (cellref.Land_Type()) {
			case LAND_WATER:
			case LAND_ROCK:
			case LAND_BEACH:
			case LAND_ICE:
			case LAND_TUNNEL:
			case LAND_ROAD:
				return(false);
			default:
				break;
		}
		if (cellref.Is_Tile_Pavement() || cellref.Is_Tile_Misc_Pavement()) {
			return(false);
		}
		for (int face = FACING_FIRST; face < FACING_COUNT; face++) {
			if (!Map.In_Radar(Adjacent_Cell(cell, (FacingType)face))) {
				return(false);
			}
		}
		if (cellref.Cell_Bridge_Occupier() || cellref.IsUnderBridge || cellref.WasUnderBridge) {
			return(false);
		}
		CellClass const & north = Map[Adjacent_Cell(cell, FACING_N)];
		if ((north.WasUnderBridge || north.IsUnderBridge) && north.IsBridgeEastWest) {
			return(false);
		}
		CellClass const & west = Map[Adjacent_Cell(cell, FACING_W)];
		if ((west.WasUnderBridge || west.IsUnderBridge) && !west.IsBridgeEastWest) {
			return(false);
		}
		if (cellref.Overlay != OVERLAY_NONE) {
			return(false);
		}
		IsometricTileType tile_type = cellref.ITType;
		if (tile_type >= IsometricTileTypes.Count()) {
			tile_type = TILE_NONE;
		}
		if (tile_type != TILE_NONE && !IsometricTileTypes[tile_type]->IsMorphable) {
			return(false);
		}
		return(true);
	}


	// Local preview counterpart of Cell_Levelable: hides cloaked enemy structures so hover cannot probe stealth fields.
	bool Cell_Levelable_Preview(Cell const & cell, HouseClass const * house)
	{
		if (!Cell_Terrain_Levelable(cell)) {
			return(false);
		}
		for (ObjectClass const * obj = Map[cell].Cell_Occupier(); obj != NULL; obj = obj->Next) {
			if (!obj->IsActive || obj->RTTI == RTTI_INFANTRY || obj->RTTI == RTTI_UNIT || Is_Ground_Cover(obj)) {
				continue;
			}
			if (Is_Hidden_From_House(obj, house)) {
				continue;
			}
			return(false);
		}
		return(true);
	}


	// Evaluates ground buildability with ramps ignored, optionally permitting own/allied movers and hiding cloaked enemies.
	void Classify_Ground(CellClass const & cellref, HouseClass * house, BuildingTypeClass const * type,
		bool allow_units, bool hide, bool & ground_ok, bool & units_block)
	{
		ground_ok = false;
		units_block = false;
		if (cellref.Is_Clear_To_Build(type->Speed, (BuildingTypeClass *)type, house, true)) {
			ground_ok = true;
			return;
		}
		if (Horde::Blocks_Build(cellref.CellID)
			|| !cellref.Is_Clear_To_Build(type->Speed, NULL, house, true)
			|| cellref.Is_Set_Closed_To_Building()) {
			return;
		}

		// A visible building always blocks; a hidden enemy building is masked only in local preview.
		BuildingClass const * bldg = cellref.Cell_Building();
		if (bldg != NULL && (!hide || !Is_Hidden_From_House(bldg, house))) {
			return;
		}

		bool any_mover = false;
		bool any_hidden = false;
		for (ObjectClass const * obj = cellref.Cell_Occupier(false); obj != NULL; obj = obj->Next) {
			if (Is_Ground_Cover(obj)) {
				continue;
			}
			if (hide && Is_Hidden_From_House(obj, house)) {
				any_hidden = true;
				continue;
			}
			if (allow_units && Will_Move_For_Build(obj, house)) {
				any_mover = true;
				continue;
			}
			return;
		}

		if (any_mover) {
			ground_ok = true;
			units_block = true;
			return;
		}
		if (hide && any_hidden) {
			ground_ok = true;
			return;
		}
		// Occupation flag alone (a unit passing across the cell): movable when deferred placement is allowed.
		if (allow_units && (cellref.Flag.Composite & 0x3F) != 0) {
			ground_ok = true;
			units_block = true;
		}
	}


	void Write_Ground(BuildLevelPlan::Result const & result)
	{
		PaveLevel::Grid const & grid = result.Grid;
		CliffFX::SoilCause const cause(SoilMath::CAUSE_LEVEL);	// Render only.
		Apply_Corner_Levels(Cell((short)grid.X0, (short)grid.Y0), grid.Width, grid.Height, result.Plan.NewLevel.data(), result.Plan.Write.data());
	}


	void Spawn_Dust(BuildLevelPlan::Result const & result)
	{
		int const rw = result.X1 - result.X0 + 1;
		int dust = 0;
		for (int y = result.Y0; y <= result.Y1 && dust < MAX_DUST_CELLS; y++) {
			for (int x = result.X0; x <= result.X1 && dust < MAX_DUST_CELLS; x++) {
				if (result.Plan.Verdicts[(size_t)(y - result.Y0) * rw + (x - result.X0)] != BuildingLevel::LEVEL) {
					continue;
				}
				Coord coord = Cell((short)x, (short)y).As_Coord();
				coord.Z = Map.Get_Height_GL(coord);
				Spawn_Dig_Effects(coord);	// Render only.
				dust++;
			}
		}
	}


	void Push_Mark(std::vector<BuildGridMark> & marks, int x, int y, int r, int g, int b, float fill, float edge, bool cross, int level)
	{
		BuildGridMark mark;
		mark.X = (short)x;
		mark.Y = (short)y;
		mark.Red = (unsigned char)r;
		mark.Green = (unsigned char)g;
		mark.Blue = (unsigned char)b;
		mark.Cross = cross;
		mark.FillAlpha = fill;
		mark.EdgeAlpha = edge;
		mark.Level = level;
		marks.push_back(mark);
	}


	// Local preview cache (render only; never read by simulation).
	BuildLevelPlan::Result _Preview;
	bool _PreviewValid = false;
	BuildingTypeClass const * _PreviewType = NULL;
	Cell _PreviewFootprint;
	int _PreviewFrame = -1000;
	bool _Shown = false;


	BuildingTypeClass * Level_Cursor_Type(void)
	{
		if (PlayerPtr == NULL || !ScenarioActive || !GameActive || Debug_Map || Session.Play) {
			return(NULL);
		}
		if (PlayerPtr->IsObserver || PlayerPtr->IsDefeated) {
			return(NULL);
		}
		if (Map.PendingObject == NULL || Map.PendingObject->RTTI != RTTI_BUILDINGTYPE || Map.PendingHouse != PlayerPtr->HeapID) {
			return(NULL);
		}
		BuildingTypeClass * type = (BuildingTypeClass *)Map.PendingObject;
		return(BuildLevelPlan::Can_Use(PlayerPtr, type) ? type : NULL);
	}


	int Verdict_At(BuildLevelPlan::Result const & result, int x, int y)
	{
		if (x < result.X0 || x > result.X1 || y < result.Y0 || y > result.Y1) {
			return(-1);
		}
		return(result.Plan.Verdicts[(size_t)(y - result.Y0) * (result.X1 - result.X0 + 1) + (x - result.X0)]);
	}


	bool Units_At(BuildLevelPlan::Result const & result, int x, int y)
	{
		if (x < result.X0 || x > result.X1 || y < result.Y0 || y > result.Y1) {
			return(false);
		}
		size_t const at = (size_t)(y - result.Y0) * (result.X1 - result.X0 + 1) + (x - result.X0);
		return(at < result.UnitsCell.size() && result.UnitsCell[at] != 0);
	}


	bool Hint_Ready(void)
	{
		return(_Shown && _PreviewValid && _PreviewType != NULL && PlayerPtr != NULL
			&& Level_Cursor_Type() == _PreviewType
			&& Map.ProximityCheck && Map.ShroudCheck
			&& _Preview.Plan.NeedsLevel && _Preview.Plan.Legal && _Preview.Plan.Levelled > 0);
	}


	void Compose_Label(char * out, size_t size)
	{
		int const cells = _Preview.Plan.Levelled;
		int const price = _Preview.Price;
		int const pct = (Rule != NULL) ? Rule->BuildingLevelCostPercent : BuildingLevel::DEFAULT_COST_PERCENT;
		if (price <= 0) {
			std::snprintf(out, size, "LEVEL %d", cells);
			return;
		}
		int const shortfall = price - PlayerPtr->Available_Money();
		if (shortfall > 0) {
			std::snprintf(out, size, "LEVEL %d  +$%d (+%d%%)  need $%d more", cells, price, pct, shortfall);
		} else {
			std::snprintf(out, size, "LEVEL %d  +$%d (+%d%%)", cells, price, pct);
		}
	}
}


bool BuildLevelPlan::Is_Eligible(BuildingTypeClass const * type)
{
	if (type == NULL) {
		return(false);
	}
	return(BuildingLevel::Type_Eligible(
		type->ToTile != NULL,
		BuildPlan::Is_Wall_Type(type),
		type->IsWall,
		!type->PowersUpBuilding.empty(),
		type->IsGate,
		type->IsLaserFence,
		type->Speed == SPEED_NONE,
		type->IsCanPlaceAnywhere));
}


bool BuildLevelPlan::Can_Use(HouseClass const * house, BuildingTypeClass const * type)
{
	return(house != NULL && Rule != NULL && RuleGate::Building_Levels() && Rule->BuildingLevels
		&& house->Is_Human_Player() && Is_Eligible(type));
}


bool BuildLevelPlan::Cell_Levelable(Cell const & cell)
{
	if (!Map.In_Radar(cell) || !Can_Level_Cell(cell)) {
		return(false);
	}
	CellClass const & cellref = Map[cell];
	return(cellref.Land_Type() != LAND_ROAD && !cellref.Is_Tile_Pavement() && !cellref.Is_Tile_Misc_Pavement());
}


bool BuildLevelPlan::Cell_Levelable_Fog(Cell const & cell)
{
	return(Cell_Terrain_Levelable(cell));
}


/// <summary>
/// Solves the levelling plan and surcharge for placing the structure at footprint. Reads synced
/// state only (unless hide is true for local preview); changes nothing.
/// </summary>
void BuildLevelPlan::Build(HouseClass * house, BuildingTypeClass const * type, Cell const & footprint, bool allow_units, Result & out, bool hide)
{
	out = Result();
	if (house == NULL || type == NULL || Rule == NULL) {
		return;
	}
	Cell const * occupy = type->Occupy_List(true);
	if (occupy == NULL || *occupy == REFRESH_EOL) {
		return;
	}

	int x0 = 32767, y0 = 32767, x1 = -32768, y1 = -32768;
	std::vector<Cell> foot_cells;
	for (; *occupy != REFRESH_EOL; occupy++) {
		Cell const at = footprint + *occupy;
		foot_cells.push_back(at);
		x0 = std::min(x0, (int)at.X);
		y0 = std::min(y0, (int)at.Y);
		x1 = std::max(x1, (int)at.X);
		y1 = std::max(y1, (int)at.Y);
	}
	if (foot_cells.empty()) {
		return;
	}

	out.X0 = x0;
	out.Y0 = y0;
	out.X1 = x1;
	out.Y1 = y1;
	int const rw = x1 - x0 + 1;
	int const rh = y1 - y0 + 1;

	PaveLevel::Grid & grid = out.Grid;
	grid.Reset(x0, y0, x1, y1);

	int const lw = grid.Width + 1;
	int const lh = grid.Height + 1;
	std::vector<unsigned char> levelable((size_t)lw * lh, 0);
	for (int y = 0; y < lh; y++) {
		for (int x = 0; x < lw; x++) {
			Cell const at((short)(grid.X0 - 1 + x), (short)(grid.Y0 - 1 + y));
			bool const ok = hide ? Cell_Levelable_Preview(at, house) : Cell_Levelable(at);
			levelable[(size_t)y * lw + x] = ok ? 1 : 0;
		}
	}
	auto free_cell = [&](int cx, int cy) -> bool {
		return(levelable[(size_t)(cy - grid.Y0 + 1) * lw + (cx - grid.X0 + 1)] != 0);
	};

	for (int py = grid.Y0; py < grid.Y0 + grid.Height; py++) {
		for (int px = grid.X0; px < grid.X0 + grid.Width; px++) {
			int const i = grid.Index(px, py);
			Cell const cell((short)px, (short)py);
			if (!Map.In_Radar(cell)) {
				grid.State[i] = PaveLevel::VOIDPT;
				continue;
			}
			CellClass const & cellref = Map[cell];
			grid.Level[i] = cellref.Height + RampCorners::First(cellref.Ramp);
			grid.CellHeight[i] = cellref.Height;
			grid.HalfCliff[i] = cellref.Is_Half_Cliff_Rock() ? 1 : 0;
			bool const free = free_cell(px, py) && free_cell(px - 1, py) && free_cell(px, py - 1) && free_cell(px - 1, py - 1);
			grid.State[i] = free ? PaveLevel::FREE : PaveLevel::FIXED;
		}
	}

	std::vector<BuildingLevel::CellIn> cells((size_t)rw * rh);
	out.UnitsCell.assign((size_t)rw * rh, 0);
	for (Cell const & at : foot_cells) {
		size_t const idx = (size_t)(at.Y - y0) * rw + (at.X - x0);
		BuildingLevel::CellIn & in = cells[idx];
		in.Occupied = true;
		in.OnMap = Map.In_Radar(at);
		if (in.OnMap) {
			CellClass const & cellref = Map[at];
			Classify_Ground(cellref, house, type, allow_units, hide, in.GroundOk, in.UnitsBlock);
			in.Levelable = free_cell(at.X, at.Y);
			in.OwnFlat = (cellref.Ramp == RAMP_NONE);
			out.UnitsCell[idx] = in.UnitsBlock ? 1 : 0;
		}
	}

	// Primary target height: the footprint's pointer cell, falling back to the first on-map occupied cell.
	Cell pointer = footprint + Cell((short)((std::max(1, type->Width()) - 1) / 2), (short)((std::max(1, type->Height()) - 1) / 2));
	bool pointer_in_foot = std::find(foot_cells.begin(), foot_cells.end(), pointer) != foot_cells.end();
	if (!pointer_in_foot || !Map.In_Radar(pointer)) {
		pointer = foot_cells.front();
		for (Cell const & at : foot_cells) {
			if (Map.In_Radar(at)) {
				pointer = at;
				break;
			}
		}
	}
	int const primary_target = Map.In_Radar(pointer) ? Map[pointer].Height : 0;

	out.Plan = BuildingLevel::Solve_Footprint(grid, x0, y0, x1, y1, cells, primary_target,
		Rule->BuildingLevelReach, Rule->BuildingLevelSlopeSpan, Rule->CliffBackImpassability == 2);
	if (out.Plan.Legal && out.Plan.NeedsLevel && out.Plan.Levelled > 0) {
		out.Price = BuildingLevel::Surcharge(type->Cost_Of(house), Rule->BuildingLevelCostPercent, out.Plan.Levelled);
	}
}


int BuildLevelPlan::Footprint_State(HouseClass const * house, BuildingTypeClass const * type, Cell const & footprint)
{
	if (!Can_Use(house, type)) {
		return(2);
	}
	Result result;
	Build((HouseClass *)house, type, footprint, RuleGate::Place_Over_Units(), result, false);
	if (!result.Plan.Legal) {
		return(2);
	}
	return(result.Plan.HasUnits ? 1 : 0);
}


bool BuildLevelPlan::Can_Afford_Place(HouseClass * house, BuildingTypeClass const * type, Cell const & footprint, bool allow_units)
{
	if (!Can_Use(house, type)) {
		return(true);
	}
	Result result;
	Build(house, type, footprint, allow_units, result, false);
	if (!result.Plan.Legal || !result.Plan.NeedsLevel || result.Price <= 0) {
		return(true);
	}
	return(house->Available_Money() >= result.Price);
}


/// <summary>
/// Levels the foundation of an ordinary structure placed on sloped ground and charges the
/// percentage surcharge before Unlimbo. Returns false without changing terrain or credits when
/// credits are short; returns true otherwise, including whenever the rule does not apply or the
/// footprint is already flat or blocked.
/// </summary>
bool BuildLevelPlan::Level_Footprint(HouseClass * house, BuildingTypeClass const * type, Cell const & footprint)
{
	if (!Can_Use(house, type)) {
		return(true);
	}
	Result result;
	Build(house, type, footprint, false, result, false);
	if (!result.Plan.Legal || !result.Plan.NeedsLevel || result.Plan.Levelled <= 0) {
		return(true);
	}
	if (house->Available_Money() < result.Price) {
		return(false);
	}
	Write_Ground(result);
	if (result.Price > 0) {
		house->Spend_Money(result.Price);
	}
	if (house == PlayerPtr) {
		Spawn_Dust(result);
	}
	return(true);
}


/// <summary>
/// Refreshes the carried building's levelling preview and draws outside slope fills and flat
/// target-height outlines on the ground beneath objects. Render only.
/// </summary>
void BuildLevelPlan::Draw_Ground(Surface & composite)
{
	_Shown = false;
	BuildingTypeClass * type = Level_Cursor_Type();
	if (type == NULL || Map.CursorSize == NULL || Map.ZoneCell == CELL_NONE) {
		_PreviewValid = false;
		_PreviewType = NULL;
		return;
	}
	Point2D mouse;
	if (!Camera_Zoom_Mouse(mouse)) {
		return;
	}

	Cell const footprint = Map.ZoneCell + Map.ZoneOffset;
	if (!_PreviewValid || _PreviewType != type || _PreviewFootprint != footprint
		|| Frame - _PreviewFrame >= PREVIEW_REFRESH_FRAMES || Frame < _PreviewFrame) {
		_PreviewValid = false;
		Build(PlayerPtr, type, footprint, RuleGate::Place_Over_Units(), _Preview, true);
		_PreviewValid = true;
		_PreviewType = type;
		_PreviewFootprint = footprint;
		_PreviewFrame = Frame;
	}
	_Shown = true;

	if (!Map.ProximityCheck || !Map.ShroudCheck || !_Preview.Plan.NeedsLevel) {
		return;
	}

	std::vector<BuildGridMark> marks;
	PaveLevel::Grid const & grid = _Preview.Grid;
	int const target = _Preview.Plan.Target;

	if (_Preview.Plan.Legal) {
		for (int cy = grid.Y0; cy + 1 < grid.Y0 + grid.Height; cy++) {
			for (int cx = grid.X0; cx + 1 < grid.X0 + grid.Width; cx++) {
				int const v = Verdict_At(_Preview, cx, cy);
				if ((v >= 0 && v != BuildingLevel::OUTSIDE) || !_Preview.Plan.Write[grid.Index(cx, cy)]) {
					continue;
				}
				int const lowest = std::min(std::min(_Preview.Plan.NewLevel[grid.Index(cx, cy)], _Preview.Plan.NewLevel[grid.Index(cx + 1, cy)]),
					std::min(_Preview.Plan.NewLevel[grid.Index(cx + 1, cy + 1)], _Preview.Plan.NewLevel[grid.Index(cx, cy + 1)]));
				bool const cut = lowest < grid.CellHeight[grid.Index(cx, cy)];
				Push_Mark(marks, cx, cy, cut ? CUT_R : FILL_R, cut ? CUT_G : FILL_G, cut ? CUT_B : FILL_B, 0.12f, 0.0f, false, -1);
			}
		}

		for (int y = _Preview.Y0; y <= _Preview.Y1; y++) {
			for (int x = _Preview.X0; x <= _Preview.X1; x++) {
				if (Verdict_At(_Preview, x, y) == BuildingLevel::LEVEL) {
					Push_Mark(marks, x, y, 236, 244, 255, 0.0f, 0.55f, false, target);
				}
			}
		}
	}

	if (!marks.empty()) {
		BuildGrid_Draw_Marks(composite, marks.data(), (int)marks.size());
	}
}


/// <summary>
/// Draws the carried building's terrain levelling surcharge beside the cursor when hovering sloped
/// ground that can be levelled. Render only.
/// </summary>
void BuildLevelPlan::Draw_Hint(Surface & composite)
{
	if (!Hint_Ready() || MouseCursor == NULL) {
		return;
	}
	Point2D const mouse = MouseCursor->Get_Mouse_Point();
	if (!Tactical_Screen_Rect().Is_Point_Within(mouse)) {
		return;
	}
	char text[96];
	Compose_Label(text, sizeof(text));

	VideoUiScope scope;
	Point2D const at = Observer_Zoom_Screen_To_View(mouse);
	if (Hud_Label(text, at.X + 28, at.Y + 24)) {
		return;
	}
	int const x = at.X - TacticalRect.X + 28;
	int const y = at.Y - TacticalRect.Y + 24;
	bool const short_cash = _Preview.Price > PlayerPtr->Available_Money();
	Video_Ui_Scope_Rect(TacticalRect.X + x - 4, TacticalRect.Y + y - 4, 400, 24);
	Fancy_Text_Print("%s", composite, TacticalRect, Point2D(x, y),
		Fetch_Scheme_By_Name(short_cash ? "Red" : "LightGrey"), TBLACK,
		TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW), text);
}


bool BuildLevelPlan::Cursor_Active(BuildingTypeClass const * type)
{
	return(_PreviewValid && _PreviewType != NULL && _PreviewType == type
		&& _Preview.Plan.NeedsLevel && Map.ProximityCheck && Map.ShroudCheck);
}


bool BuildLevelPlan::Cursor_Cell_Ok(CellClass const & cell)
{
	if (!_PreviewValid || !_Preview.Plan.NeedsLevel) {
		return(false);
	}
	int const verdict = Verdict_At(_Preview, cell.CellID.X, cell.CellID.Y);
	if (verdict != BuildingLevel::FLAT && verdict != BuildingLevel::LEVEL) {
		return(false);
	}
	return(!Units_At(_Preview, cell.CellID.X, cell.CellID.Y));
}


bool BuildLevelPlan::Cursor_Cell_Waits_For_Units(CellClass const & cell)
{
	if (!_PreviewValid || !_Preview.Plan.NeedsLevel) {
		return(false);
	}
	int const verdict = Verdict_At(_Preview, cell.CellID.X, cell.CellID.Y);
	if (verdict != BuildingLevel::FLAT && verdict != BuildingLevel::LEVEL) {
		return(false);
	}
	return(Units_At(_Preview, cell.CellID.X, cell.CellID.Y));
}


int BuildLevelPlan::Cursor_Cell_Level_Dir(CellClass const & cell)
{
	if (!_PreviewValid || !_Preview.Plan.NeedsLevel) {
		return(0);
	}
	int const x = cell.CellID.X;
	int const y = cell.CellID.Y;
	if (Verdict_At(_Preview, x, y) != BuildingLevel::LEVEL || Units_At(_Preview, x, y)) {
		return(0);
	}
	bool const cut = _Preview.Grid.CellHeight[_Preview.Grid.Index(x, y)] >= _Preview.Plan.Target;
	return(cut ? -1 : 1);
}


bool BuildLevelPlan::Cursor_Affordable(void)
{
	if (!_PreviewValid || !_Preview.Plan.NeedsLevel || !_Preview.Plan.Legal || _Preview.Price <= 0 || PlayerPtr == NULL) {
		return(true);
	}
	return(PlayerPtr->Available_Money() >= _Preview.Price);
}


bool BuildLevelPlan::Explainer(std::string & title, std::string & stats, std::string & body)
{
	if (!Hint_Ready()) {
		return(false);
	}
	char line[96];
	Compose_Label(line, sizeof(line));
	title = _PreviewType->Full_Name();
	stats = line;
	int const cells = _Preview.Plan.Levelled;
	int const price = _Preview.Price;
	int const pct = (Rule != NULL) ? Rule->BuildingLevelCostPercent : BuildingLevel::DEFAULT_COST_PERCENT;
	char text[256];
	if (price > 0) {
		std::snprintf(text, sizeof(text),
			"Placing on sloped ground levels %d %s for +%d%% of the building cost ($%d), paid on placement. Level with Pavement first to avoid the penalty.",
			cells, cells == 1 ? "cell" : "cells", pct, price);
	} else {
		std::snprintf(text, sizeof(text),
			"Placing on sloped ground levels %d %s to flat ground.",
			cells, cells == 1 ? "cell" : "cells");
	}
	body = text;
	return(true);
}


void BuildLevelPlan::Clear(void)
{
	_PreviewValid = false;
	_PreviewType = NULL;
	_Shown = false;
}
