/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "paveplan.h"

#include "_keyboar.h"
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
#include "event.h"
#include "factory.h"
#include "globals.h"
#include "gputerrain.h"
#include "house.h"
#include "hud.h"
#include "isotype.h"
#include "mouse.h"
#include "observerzoom.h"
#include "overtype.h"
#include "partsys.h"
#include "paveremove.h"
#include "ramp.hh"
#include "rulegate.h"
#include "rules.h"
#include "scheme.h"
#include "session.h"
#include "shroudsync.h"
#include "smartdeform.h"
#include "surface.h"
#include "tactical.h"
#include "video.h"
#include "wallcost.h"
#include "voc.h"
#include "vox.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>


namespace
{
	int const PREVIEW_REFRESH_FRAMES = 8;
	int const MAX_DUST_CELLS = 24;

	// The placement footprint's colours (buildgrid.cpp), so the plan reads like the stock cursor.
	unsigned char const VALID_R = 64, VALID_G = 232, VALID_B = 112;
	unsigned char const INVALID_R = 236, INVALID_G = 44, INVALID_B = 36;
	unsigned char const CUT_R = 255, CUT_G = 176, CUT_B = 40;
	unsigned char const FILL_R = 72, FILL_G = 160, FILL_B = 255;
	unsigned char const REMOVE_R = 255, REMOVE_G = 112, REMOVE_B = 32;
	float const VALID_ALPHA = 0.22f;
	float const INVALID_ALPHA = 0.30f;
	float const REMOVE_ALPHA = 0.34f;


	bool Is_Pave_Type(BuildingTypeClass const * type)
	{
		return(type != NULL && type->ToTile != NULL && type->IsPaveLevels);
	}


	BuildingTypeClass * Type_At(int heap)
	{
		if (heap < 0 || heap >= BuildingTypes.Count()) {
			return(NULL);
		}
		return(BuildingTypes[heap]);
	}


	// The pad's cell under the pointer, (1, 1) of the 4x4 pad: the level of a click.
	Cell Pointer_Cell(Cell const & footprint, BuildingTypeClass const * type)
	{
		return(footprint + Cell((short)((type->Width() - 1) / 2), (short)((type->Height() - 1) / 2)));
	}


	// The cells of the house's structures that let a pad be placed near them.
	void Base_Feet(HouseClass const * house, std::vector<Cell> & out)
	{
		out.clear();
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * building = Buildings[index];
			if (building == NULL || building->IsInLimbo || building->Class == NULL) {
				continue;
			}
			if (!BuildPlan::Is_Build_Anchor_For(building, house)) {
				continue;
			}
			Cell const * occupy = building->Occupy_List();
			for (; occupy != NULL && *occupy != REFRESH_EOL; occupy++) {
				out.push_back(building->PositionCell + *occupy);
			}
		}
	}


	bool Near_Feet(std::vector<Cell> const & feet, BuildingTypeClass const * type, Cell const & cell)
	{
		int const reach_x = type->Adjacent + type->Width();
		int const reach_y = type->Adjacent + type->Height();
		for (Cell const & foot : feet) {
			if (std::abs(foot.X - cell.X) <= reach_x && std::abs(foot.Y - cell.Y) <= reach_y) {
				return(true);
			}
		}
		return(false);
	}


	bool Is_Paved(CellClass const & cellref, BuildingTypeClass const * type)
	{
		return(cellref.Land_Type() == LAND_ROAD || PavePlan::Is_Pavement(cellref, type));
	}


	// Bare ground again: the cell takes the clear tile, then it and its neighbours take their edge pieces.
	void Unpave_Cell(Cell const & cell)
	{
		CellClass & cellref = Map[cell];
		{
			ShroudSync::TerrainWatch terrain_watch(cellref.ITType, cellref.SubTile, cellref.Height);
			cellref.ITType = TILE_NONE;
			cellref.SubTile = 0;
		}
		cellref.Fixup_LAT();
		static FacingType const _sides[4] = { FACING_N, FACING_E, FACING_S, FACING_W };
		for (FacingType side : _sides) {
			CellClass & next = cellref.Adjacent_Cell(side);
			next.Fixup_LAT();
			next.Recalc_Attributes();
		}
		cellref.Recalc_Attributes();
		if (!ScenarioInit) {
			GpuTerrain_Note_Ground_Change(cell.Y, cell.Y);
		}
	}


	// A cell whose ground may move: the crater's test, and neither road nor pavement.
	bool Levelable(Cell const & cell, BuildingTypeClass const * type)
	{
		if (!Map.In_Radar(cell) || !Can_Level_Cell(cell)) {
			return(false);
		}
		return(!Is_Paved(Map[cell], type));
	}


	void Spawn_Dust(PavePlan::Result const & result)
	{
		int dust = 0;
		for (int y = result.Y0; y <= result.Y1 && dust < MAX_DUST_CELLS; y++) {
			for (int x = result.X0; x <= result.X1 && dust < MAX_DUST_CELLS; x++) {
				if (result.Plan.Verdicts[(size_t)(y - result.Y0) * (result.X1 - result.X0 + 1) + (x - result.X0)] != PaveLevel::LEVEL) {
					continue;
				}
				Coord coord = Cell((short)x, (short)y).As_Coord();
				coord.Z = Map.Get_Height_GL(coord);
				Spawn_Dig_Effects(coord);	// Render only.
				dust++;
			}
		}
	}


	void Write_Ground(PavePlan::Result const & result)
	{
		PaveLevel::Grid const & grid = result.Grid;
		CliffFX::SoilCause const cause(SoilMath::CAUSE_LEVEL);	// Render only.
		Apply_Corner_Levels(Cell((short)grid.X0, (short)grid.Y0), grid.Width, grid.Height, result.Plan.NewLevel.data(), result.Plan.Write.data());
	}


	/*
	 * The local player's side: the press of a drag, the preview worked out in Draw_Ground and read
	 * by the cursor and the hint. Nothing here is simulation state.
	 */
	bool _Pressed = false;
	bool _Cancelled = false;
	Cell _Anchor;
	PavePlan::Result _Preview;
	bool _PreviewValid = false;
	bool _PreviewDrag = false;
	bool _PreviewRemove = false;
	BuildingTypeClass const * _PreviewType = NULL;
	Cell _PreviewFrom;
	Cell _PreviewTo;
	int _PreviewFrame = -1000;
	bool _Shown = false;


	BuildingTypeClass * Pave_Cursor_Type(void)
	{
		if (!RuleGate::Pavement_Levels() || PlayerPtr == NULL || !ScenarioActive || !GameActive || Debug_Map || Session.Play) {
			return(NULL);
		}
		if (PlayerPtr->IsObserver || PlayerPtr->IsDefeated || !PlayerPtr->Is_Human_Player()) {
			return(NULL);
		}
		if (Map.PendingObject == NULL || Map.PendingObject->RTTI != RTTI_BUILDINGTYPE || Map.PendingHouse != PlayerPtr->HeapID) {
			return(NULL);
		}
		BuildingTypeClass * type = (BuildingTypeClass *)Map.PendingObject;
		return(Is_Pave_Type(type) ? type : NULL);
	}


	Cell Current_Footprint(void)
	{
		return(Map.ZoneCell + Map.ZoneOffset);
	}


	// The carried brush clears pavement: Alt is held, or the type only removes (PaveRemove=).
	bool Removing(BuildingTypeClass const * type)
	{
		return(type != NULL && PaveRemove::Brush_Removes(type->IsPaveRemove, ::Keyboard->Down(KN_LALT)));
	}


	// A stroke's plan: laying (PavePlan::Build, levelled to from) or clearing (PavePlan::Build_Remove).
	void Build_Stroke(HouseClass * house, BuildingTypeClass const * type, bool remove, Cell const & from, Cell const & to, PavePlan::Result & out)
	{
		if (remove) {
			PavePlan::Build_Remove(house, type, from, to, out);
		} else {
			PavePlan::Build(house, type, from, to, Map[from].Height, false, out);
		}
	}


	void Send_Pave_Plan(int type, int flags, Cell const & from, Cell const & to)
	{
		EventClass event;
		std::memset(&event, 0, sizeof(event));
		event.Type = (unsigned char)EventClass::PAVE_PLAN;
		event.ID = PlayerPtr->HeapID;
		event.Frame = Frame;
		event.IsExecuted = false;
		event.Data.PavePlan.Type = (short)type;
		event.Data.PavePlan.Flags = (short)flags;
		event.Data.PavePlan.From = from;
		event.Data.PavePlan.To = to;
		OutList.push_back(event);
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


	int Verdict_At(PavePlan::Result const & result, int x, int y)
	{
		if (x < result.X0 || x > result.X1 || y < result.Y0 || y > result.Y1) {
			return(-1);
		}
		return(result.Plan.Verdicts[(size_t)(y - result.Y0) * (result.X1 - result.X0 + 1) + (x - result.X0)]);
	}


	/*
	 * The cells of a plan the credits reach, paid in row order: the level fee comes first and each
	 * paved cell costs the cell price. refund is what the stroke gives back first (a click hands
	 * the pad back).
	 */
	int Cells_Reached(HouseClass * house, BuildingTypeClass const * type, PavePlan::Result const & result, int refund)
	{
		if (result.Plan.Paved <= 0) {
			return(0);
		}
		int const credits = house->Available_Money() + refund - result.Plan.Levelled * type->PaveLevelCost;
		if (credits < 0) {
			return(0);
		}
		return(WallCost::Affordable_Cells(credits, type->Cost_Of(house), result.Plan.Paved));
	}


	int Refused_Count(PavePlan::Result const & result)
	{
		int count = 0;
		for (unsigned char verdict : result.Plan.Verdicts) {
			count += (verdict == PaveLevel::REFUSED_GROUND || verdict == PaveLevel::REFUSED_REACH || verdict == PaveLevel::REFUSED_SLOPE) ? 1 : 0;
		}
		return(count);
	}
}


/// <summary>
/// Reports whether the type clears pavement instead of laying it (PaveRemove=).
/// </summary>
bool PavePlan::Is_Remove_Type(BuildingTypeClass const * type)
{
	return(Is_Pave_Type(type) && type->IsPaveRemove);
}


/// <summary>
/// Reports whether the cell holds the type's pavement: its tile or one of the edge pieces the
/// pavement tile turns into where a neighbour is not paved (CellClass::Fixup_LAT).
/// </summary>
bool PavePlan::Is_Pavement(CellClass const & cell, BuildingTypeClass const * type)
{
	IsometricTileType const tile = cell.ITType;
	if (tile == TILE_NONE) {
		return(false);
	}
	if (type != NULL && type->ToTile != NULL && tile == type->ToTile->HeapID) {
		return(true);
	}
	if (IsometricTileTypeClass::PaveTile != ISOTILE_INVALID && tile == IsometricTileTypeClass::PaveTile) {
		return(true);
	}
	IsometricTileType const lat = IsometricTileTypeClass::ClearToPaveLat;
	return(lat != ISOTILE_INVALID && tile >= lat && tile <= IsometricTileType(lat + 15));
}


/// <summary>
/// Reports whether a cell lies within the reach of a pad of the type for the house: within
/// Adjacent + Width columns and Adjacent + Height rows of a cell of one of its base structures.
/// </summary>
bool PavePlan::In_Reach(HouseClass const * house, BuildingTypeClass const * type, Cell const & cell)
{
	std::vector<Cell> feet;
	Base_Feet(house, feet);
	return(Near_Feet(feet, type, cell));
}


/// <summary>
/// Reports whether a finished pad of the type waits in one of the house's structure factories.
/// </summary>
bool PavePlan::Pad_Ready(HouseClass const * house, BuildingTypeClass const * type)
{
	FactoryClass * const factories[2] = { house->Fetch_Factory(RTTI_BUILDING), house->DefenseFactory };
	for (FactoryClass * factory : factories) {
		if (factory == NULL || !factory->Has_Completed()) {
			continue;
		}
		TechnoClass const * tech = factory->Get_Object();
		if (tech != NULL && tech->RTTI == RTTI_BUILDING && ((BuildingClass const *)tech)->Class == type) {
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Reports whether a pad of the type laid by the house may pave a cell a structure or wall stands on, as
/// it lies: every structure in the cell is the house's own, any wall on it is too, the cell's ground cannot be levelled,
/// it is no ramp, and it passes the stock pavement test with the structure left out. False
/// outside the Definitive rules and for a computer house. Reads synced state only.
/// </summary>
bool PavePlan::Under_Ok(HouseClass const * house, BuildingTypeClass const * type, CellClass const & cell)
{
	if (house == NULL || !RuleGate::Pavement_Levels() || !house->Is_Human_Player() || !Is_Pave_Type(type)) {
		return(false);
	}
	bool standing = false;
	if (cell.Overlay != OVERLAY_NONE) {
		// An overlay other than the house's own wall keeps the cell as it is.
		if (!OverlayTypes[cell.Overlay]->IsWall || cell.Owner < HOUSE_FIRST || Houses[cell.Owner] != house) {
			return(false);
		}
		standing = true;
	}
	for (ObjectClass const * obj = cell.Cell_Occupier(); obj != NULL; obj = obj->Next) {
		if (obj->RTTI != RTTI_BUILDING) {
			continue;
		}
		BuildingClass const * building = (BuildingClass const *)obj;
		if (building->IsInLimbo || building->Class == NULL || building->Class->ToTile != NULL || building->House != house) {
			return(false);
		}
		standing = true;
	}
	if (!standing || cell.Ramp != RAMP_NONE || Can_Level_Cell(cell.CellID)) {
		return(false);
	}
	return(cell.Is_Clear_To_Build(type->Speed, (BuildingTypeClass *)type, (HouseClass *)house, false, true));
}


/// <summary>
/// Works out the plan of a click (the footprint from its top left cell from) or a drag (the
/// rectangle between from and to, cut to PaveMaxSpan) at the target level, and its price. Reads
/// the house and the map only; changes nothing.
/// </summary>
void PavePlan::Build(HouseClass * house, BuildingTypeClass const * type, Cell const & from, Cell const & to, int target, bool click, Result & out)
{
	if (Is_Remove_Type(type)) {
		Build_Remove(house, type, from, to, out);
		return;
	}
	if (click) {
		out.X0 = from.X;
		out.Y0 = from.Y;
		out.X1 = from.X + type->Width() - 1;
		out.Y1 = from.Y + type->Height() - 1;
	} else {
		PaveLevel::Rectangle(from.X, from.Y, to.X, to.Y, type->PaveMaxSpan, out.X0, out.Y0, out.X1, out.Y1);
	}
	out.Target = target;

	PaveLevel::Grid & grid = out.Grid;
	grid.Reset(out.X0, out.Y0, out.X1, out.Y1);

	// One levelable flag per cell, from one column and row before the grid, for the point states.
	int const lw = grid.Width + 1;
	int const lh = grid.Height + 1;
	std::vector<unsigned char> levelable((size_t)lw * lh, 0);
	for (int y = 0; y < lh; y++) {
		for (int x = 0; x < lw; x++) {
			levelable[(size_t)y * lw + x] = Levelable(Cell((short)(grid.X0 - 1 + x), (short)(grid.Y0 - 1 + y)), type) ? 1 : 0;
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

	std::vector<Cell> feet;
	Base_Feet(house, feet);
	std::vector<PaveLevel::CellIn> cells;
	cells.reserve((size_t)(out.X1 - out.X0 + 1) * (out.Y1 - out.Y0 + 1));
	out.UnderCell.clear();
	out.Under = 0;
	for (int y = out.Y0; y <= out.Y1; y++) {
		for (int x = out.X0; x <= out.X1; x++) {
			Cell const cell((short)x, (short)y);
			PaveLevel::CellIn in;
			bool under = false;
			in.OnMap = Map.In_Radar(cell);
			if (in.OnMap) {
				CellClass const & cellref = Map[cell];
				in.Paved = Is_Paved(cellref, type);
				in.GroundOk = cellref.Is_Clear_To_Build(type->Speed, (BuildingTypeClass *)type, house, true);
				under = !in.Paved && !in.GroundOk && Under_Ok(house, type, cellref);
				in.GroundOk = in.GroundOk || under;
				in.InReach = Near_Feet(feet, type, cell);
				in.OwnFlat = cellref.Ramp == RAMP_NONE;
			}
			cells.push_back(in);
			out.UnderCell.push_back(under ? 1 : 0);
		}
	}

	out.Plan = PaveLevel::Solve(grid, out.X0, out.Y0, out.X1, out.Y1, cells, target, type->PaveLevelReach, type->PaveSlopeSpan, Rule->CliffBackImpassability == 2, !click);
	for (size_t at = 0; at < out.UnderCell.size(); at++) {
		out.Under += (out.UnderCell[at] != 0 && out.Plan.Verdicts[at] == PaveLevel::FLAT) ? 1 : 0;
	}
	// Priced by the cell; a whole-pad click's first cell is the pad already bought in the factory.
	out.Price = 0;
	if (out.Plan.Paved > 0) {
		int const total = out.Plan.Paved * type->Cost_Of(house);
		out.Price = (click ? std::max(0, total - type->Cost_Of(house)) : total) + out.Plan.Levelled * type->PaveLevelCost;
	}
}


/// <summary>
/// Works out a stroke of a remove type (PaveRemove=): the cells between from and to, cut to
/// PaveMaxSpan, whose pavement goes back to bare ground, and its price at the cell price. No
/// ground moves. Reads the house and the map only; changes nothing.
/// </summary>
void PavePlan::Build_Remove(HouseClass * house, BuildingTypeClass const * type, Cell const & from, Cell const & to, Result & out)
{
	PaveLevel::Rectangle(from.X, from.Y, to.X, to.Y, type->PaveMaxSpan, out.X0, out.Y0, out.X1, out.Y1);
	out.Target = 0;
	out.Grid.Reset(out.X0, out.Y0, out.X1, out.Y1);
	size_t const points = (size_t)out.Grid.Width * out.Grid.Height;
	out.Plan = PaveLevel::Plan();
	out.Plan.NewLevel.assign(points, 0);
	out.Plan.Changed.assign(points, 0);
	out.Plan.Write.assign(points, 0);

	std::vector<Cell> feet;
	Base_Feet(house, feet);
	std::vector<PaveRemove::CellIn> cells;
	cells.reserve((size_t)(out.X1 - out.X0 + 1) * (out.Y1 - out.Y0 + 1));
	for (int y = out.Y0; y <= out.Y1; y++) {
		for (int x = out.X0; x <= out.X1; x++) {
			Cell const cell((short)x, (short)y);
			PaveRemove::CellIn in;
			in.OnMap = Map.In_Radar(cell);
			if (in.OnMap) {
				CellClass const & cellref = Map[cell];
				in.Pavement = Is_Pavement(cellref, type) && cellref.Ramp == RAMP_NONE;	// The clear tile is flat.
				in.Covered = cellref.Cell_Building() != NULL || (cellref.Overlay != OVERLAY_NONE && OverlayTypes[cellref.Overlay]->IsWall);
				in.InReach = Near_Feet(feet, type, cell);
			}
			cells.push_back(in);
		}
	}
	out.Plan.Paved = PaveRemove::Solve(cells, out.Plan.Verdicts);
	out.Plan.Levelled = 0;
	out.UnderCell.assign(cells.size(), 0);
	out.Under = 0;
	out.Price = out.Plan.Paved * type->Cost_Of(house);
}


/// <summary>
/// Levels the ground under a pad the house places with a click, before the stock placement lays
/// it, and charges the level fee. Returns false, changing nothing, when the house cannot pay the
/// fee; true otherwise, including whenever the rule does not apply.
/// </summary>
bool PavePlan::Level_Pad(HouseClass * house, BuildingTypeClass const * type, Cell const & footprint)
{
	if (house == NULL || !RuleGate::Pavement_Levels() || !house->Is_Human_Player() || !Is_Pave_Type(type)) {
		return(true);
	}
	if (Is_Remove_Type(type)) {
		return(false);	// Laid whole it would pave; it clears only through PAVE_PLAN.
	}
	Cell const pointer = Pointer_Cell(footprint, type);
	if (!Map.In_Radar(pointer)) {
		return(true);
	}
	Result result;
	Build(house, type, footprint, footprint, Map[pointer].Height, true, result);
	if (result.Plan.Paved == 0 || result.Price == 0) {
		return(true);
	}
	if (house->Available_Money() < result.Price) {
		return(false);
	}
	if (result.Plan.Levelled > 0) {
		Write_Ground(result);
	}
	house->Spend_Money(result.Price);
	if (house == PlayerPtr && result.Plan.Levelled > 0) {
		Spawn_Dust(result);
	}
	return(true);
}


/// <summary>
/// Bench only (viewdiag.cpp SoilDemo): levels the rectangle as a drag of the type would, without paving or paying.
/// </summary>
int PavePlan::Bench_Level(HouseClass * house, BuildingTypeClass const * type, Cell const & from, Cell const & to)
{
	if (house == NULL || type == NULL || !Map.In_Radar(from)) {
		return(0);
	}
	Result result;
	Build(house, type, from, to, Map[from].Height, false, result);
	Write_Ground(result);
	return(result.Plan.Levelled);
}


/// <summary>
/// The PAVE_PLAN event: levels and paves the rectangle between the two cells at once, at the
/// height of from. The level fee is paid first, then each paved cell at the cell price in row
/// order as far as the credits reach; the rest stay unpaved. With PLAN_CLICK the stroke is the one
/// cell under the pointer and hands the finished pad back first, which ends the placement. Refused
/// outside the Definitive rules, for a computer or defeated house, for a type without PaveLevels,
/// without a finished pad of the type, and when the credits cannot pay the level fee and one cell;
/// a refusal changes nothing.
/// </summary>
void PavePlan::Plan_Event(HouseClass * house, int type, int flags, Cell const & from, Cell const & to)
{
	if (house == NULL || !RuleGate::Pavement_Levels() || !house->Is_Human_Player() || house->IsDefeated) {
		return;
	}
	BuildingTypeClass * btype = Type_At(type);
	if (!Is_Pave_Type(btype) || house->Can_Build(btype, false, false) != 1 || !Pad_Ready(house, btype) || !Map.In_Radar(from)) {
		return;
	}

	bool const remove = PaveRemove::Flags_Remove(flags, Is_Remove_Type(btype));
	bool const click = PaveRemove::Flags_Click(flags, Is_Remove_Type(btype));
	Result result;
	Build_Stroke(house, btype, remove, from, click ? from : to, result);
	if (result.Plan.Paved == 0) {
		if (house == PlayerPtr) {
			Speak(VOX_DEPLOY);
		}
		return;
	}
	int const reached = Cells_Reached(house, btype, result, click ? btype->Cost_Of(house) : 0);
	if (reached <= 0) {
		if (house == PlayerPtr) {
			Speak(VOX_NO_CASH);
		}
		return;
	}

	// A click spends the pad: the factory gives its price back and the cell is charged below.
	if (click) {
		house->Abandon_Production(RTTI_BUILDING, btype->HeapID, true);
	}

	if (!remove) {
		Write_Ground(result);
	}
	int laid = 0;
	for (int y = result.Y0; y <= result.Y1 && laid < reached; y++) {
		for (int x = result.X0; x <= result.X1 && laid < reached; x++) {
			int const verdict = Verdict_At(result, x, y);
			if (verdict == PaveLevel::LEVEL || verdict == PaveLevel::FLAT) {
				if (remove) {
					Unpave_Cell(Cell((short)x, (short)y));
				} else {
					Pave_Cell(btype, house, Cell((short)x, (short)y));
				}
				laid++;
			}
		}
	}
	for (int y = result.Y0 - 1; y <= result.Y1 + 1; y++) {
		for (int x = result.X0 - 1; x <= result.X1 + 1; x++) {
			Cell const cell((short)x, (short)y);
			if (Map.In_Radar(cell)) {
				Map[cell].Register_For_Redraw();
			}
		}
	}
	house->Spend_Money(laid * btype->Cost_Of(house) + result.Plan.Levelled * btype->PaveLevelCost);

	if (house == PlayerPtr) {
		Sound_Effect(Rule->BuildingSlam);
		Spawn_Dust(result);
	}
}


void PavePlan::Mouse_Press(Cell const & footprint)
{
	_Pressed = false;
	_Cancelled = false;
	BuildingTypeClass * type = Pave_Cursor_Type();
	if (type != NULL) {
		_Pressed = true;
		_Anchor = Pointer_Cell(footprint, type);
	}
}


/// <summary>
/// Reports whether the local player carries a pavement type to place under the Definitive rules,
/// so the brush (one cell, widened by a drag) stands in for the pad's footprint. Render only.
/// </summary>
bool PavePlan::Brush_Active(void)
{
	return(Pave_Cursor_Type() != NULL);
}


/// <summary>
/// Offered the left release of a placement click. While a pavement type is carried under the
/// Definitive rules, a release sends the paint plan and returns true: on another cell than the
/// press the dragged rectangle, on the same cell the one cell under the pointer as a click, which
/// spends the pad. The plan is not sent when the local estimate paves nothing or the credits do not
/// reach one cell and the level fee.
/// </summary>
bool PavePlan::Mouse_Release(Cell const & footprint)
{
	bool const pressed = _Pressed;
	bool const cancelled = _Cancelled;
	_Pressed = false;
	_Cancelled = false;
	BuildingTypeClass * type = Pave_Cursor_Type();
	if (type == NULL) {
		return(false);
	}
	if (cancelled) {
		return(true);
	}
	Cell const here = Pointer_Cell(footprint, type);
	Cell const anchor = pressed ? _Anchor : here;
	bool const remove = Removing(type);
	bool const click = !remove && (anchor == here);
	if (!Map.In_Radar(anchor)) {
		Speak(VOX_DEPLOY);
		return(true);
	}
	if (!Pad_Ready(PlayerPtr, type)) {
		return(true);
	}
	Result estimate;
	Build_Stroke(PlayerPtr, type, remove, anchor, here, estimate);
	if (estimate.Plan.Paved == 0) {
		Speak(VOX_DEPLOY);
		return(true);
	}
	if (Cells_Reached(PlayerPtr, type, estimate, click ? type->Cost_Of(PlayerPtr) : 0) <= 0) {
		Speak(VOX_NO_CASH);
		return(true);
	}
	Send_Pave_Plan(type->HeapID, PaveRemove::Stroke_Flags(remove, click), anchor, here);
	return(true);
}


/// <summary>
/// A right click during a paint drag ends the drag and returns true; the pad stays on the cursor.
/// </summary>
bool PavePlan::Cancel_Drag(void)
{
	if (!Is_Dragging()) {
		return(false);
	}
	_Pressed = false;
	_Cancelled = true;
	_PreviewValid = false;
	return(true);
}


void PavePlan::Abort_Drag(void)
{
	_Pressed = false;
	_Cancelled = false;
	_PreviewValid = false;
}


bool PavePlan::Is_Dragging(void)
{
	if (!_Pressed || !::Keyboard->Down(KN_LMOUSE)) {
		return(false);
	}
	BuildingTypeClass * type = Pave_Cursor_Type();
	return(type != NULL && Pointer_Cell(Current_Footprint(), type) != _Anchor);
}


/// <summary>
/// The placement cursor's verdict for a cell of a carried pad: levelled or paved as it lies by
/// the click's plan. Cells the plan does not cover take the stock test. Render only.
/// </summary>
bool PavePlan::Cursor_Cell_Ok(CellClass const & cell)
{
	BuildingTypeClass const * type = _PreviewType;
	if (type == NULL) {
		type = Pave_Cursor_Type();
	}
	if (type == NULL) {
		return(false);
	}
	bool const stock = (cell.Is_Clear_To_Build(type->Speed, (BuildingTypeClass *)type, PlayerPtr) || Under_Ok(PlayerPtr, type, cell)) && cell.Land_Type() != LAND_ROAD;
	if (!_PreviewValid || _PreviewDrag) {
		return(stock);
	}
	int const verdict = Verdict_At(_Preview, cell.CellID.X, cell.CellID.Y);
	if (verdict < 0 || verdict == PaveLevel::SKIP) {
		return(stock);
	}
	return(verdict == PaveLevel::LEVEL || verdict == PaveLevel::FLAT);
}


/// <summary>
/// Draws the carried pad's plan on the ground, under the objects: amber where ground is cut down
/// to the level, blue where it is filled, with the level drawn flat over them; during a drag also
/// green where a cell is paved as it lies and red with a cross where it is refused; faint amber or
/// blue on ground outside the plan that will slope. Render only.
/// </summary>
void PavePlan::Draw_Ground(Surface & composite)
{
	_Shown = false;
	BuildingTypeClass * type = Pave_Cursor_Type();
	if (type == NULL) {
		_PreviewValid = false;
		_PreviewType = NULL;
		return;
	}
	Point2D mouse;
	if (!Camera_Zoom_Mouse(mouse)) {
		return;
	}

	Cell const footprint = Current_Footprint();
	bool const drag = Is_Dragging();
	Cell const from = drag ? _Anchor : Pointer_Cell(footprint, type);
	Cell const to = Pointer_Cell(footprint, type);
	bool const remove = Removing(type);
	if (!_PreviewValid || _PreviewType != type || _PreviewDrag != drag || _PreviewRemove != remove || _PreviewFrom != from || _PreviewTo != to
		|| Frame - _PreviewFrame >= PREVIEW_REFRESH_FRAMES || Frame < _PreviewFrame) {
		_PreviewValid = false;
		if (!Map.In_Radar(from)) {
			return;
		}
		Build_Stroke(PlayerPtr, type, remove, from, to, _Preview);
		_PreviewValid = true;
		_PreviewType = type;
		_PreviewDrag = drag;
		_PreviewRemove = remove;
		_PreviewFrom = from;
		_PreviewTo = to;
		_PreviewFrame = Frame;
	}
	_Shown = true;

	std::vector<BuildGridMark> marks;
	PaveLevel::Grid const & grid = _Preview.Grid;
	int const target = _Preview.Target;

	for (int cy = grid.Y0; cy + 1 < grid.Y0 + grid.Height; cy++) {
		for (int cx = grid.X0; cx + 1 < grid.X0 + grid.Width; cx++) {
			if (Verdict_At(_Preview, cx, cy) >= 0 || !_Preview.Plan.Write[grid.Index(cx, cy)]) {
				continue;
			}
			int const lowest = std::min(std::min(_Preview.Plan.NewLevel[grid.Index(cx, cy)], _Preview.Plan.NewLevel[grid.Index(cx + 1, cy)]),
				std::min(_Preview.Plan.NewLevel[grid.Index(cx + 1, cy + 1)], _Preview.Plan.NewLevel[grid.Index(cx, cy + 1)]));
			bool const cut = lowest < grid.CellHeight[grid.Index(cx, cy)];
			Push_Mark(marks, cx, cy, cut ? CUT_R : FILL_R, cut ? CUT_G : FILL_G, cut ? CUT_B : FILL_B, 0.12f, 0.0f, false, -1);
		}
	}

	// The cells the credits do not reach, in row order, show red like a refused cell; a click gets its pad's price back.
	int const unpaid = _Preview.Plan.Paved - Cells_Reached(PlayerPtr, type, _Preview, (drag || remove) ? 0 : type->Cost_Of(PlayerPtr));
	int paved_seen = 0;
	for (int y = _Preview.Y0; y <= _Preview.Y1; y++) {
		for (int x = _Preview.X0; x <= _Preview.X1; x++) {
			int const verdict = Verdict_At(_Preview, x, y);
			if (unpaid > 0 && (verdict == PaveLevel::LEVEL || verdict == PaveLevel::FLAT)) {
				paved_seen++;
				if (paved_seen > _Preview.Plan.Paved - unpaid) {
					Push_Mark(marks, x, y, INVALID_R, INVALID_G, INVALID_B, INVALID_ALPHA, 0.60f, true, -1);
					continue;
				}
			}
			if (verdict == PaveLevel::LEVEL) {
				bool const cut = grid.CellHeight[grid.Index(x, y)] >= target;
				Push_Mark(marks, x, y, cut ? CUT_R : FILL_R, cut ? CUT_G : FILL_G, cut ? CUT_B : FILL_B, 0.28f, 0.0f, false, -1);
				Push_Mark(marks, x, y, 236, 244, 255, 0.0f, 0.55f, false, target);
			} else if (verdict == PaveLevel::FLAT && remove) {
				Push_Mark(marks, x, y, REMOVE_R, REMOVE_G, REMOVE_B, REMOVE_ALPHA, 0.95f, false, -1);
			} else if (verdict == PaveLevel::FLAT) {
				Push_Mark(marks, x, y, VALID_R, VALID_G, VALID_B, VALID_ALPHA, 0.90f, false, -1);
			} else if (verdict != PaveLevel::SKIP) {
				Push_Mark(marks, x, y, INVALID_R, INVALID_G, INVALID_B, INVALID_ALPHA, 0.60f, true, -1);
			}
		}
	}

	if (!marks.empty()) {
		BuildGrid_Draw_Marks(composite, marks.data(), (int)marks.size());
	}
}


namespace
{
	/*
	 * The stroke's size and price, then the level work, the cells in the way and the shortfall:
	 * line1 and line2 of the hint, or the explainer's figures. verb leads line1 when given.
	 */
	void Compose_Lines(char const * verb, char * line1, char * line2, size_t size)
	{
		PaveLevel::Plan const & plan = _Preview.Plan;
		BuildingTypeClass const * type = _PreviewType;
		char const * lead = (verb != NULL) ? verb : "";
		char const * gap = (verb != NULL) ? " " : "";
		int const level_fee = plan.Levelled * type->PaveLevelCost;
		int const refund = (_PreviewDrag || _PreviewRemove) ? 0 : type->Cost_Of(PlayerPtr);
		bool const short_cash = plan.Paved > 0 && Cells_Reached(PlayerPtr, (BuildingTypeClass *)type, _Preview, refund) < plan.Paved;
		line1[0] = '\0';
		line2[0] = '\0';
		if (plan.Paved == 0) {
			std::snprintf(line1, size, "%s%s%s", lead, gap, _PreviewRemove ? "no pavement to clear" : "nothing to pave");
			return;
		}
		int const cells_price = plan.Paved * type->Cost_Of(PlayerPtr);
		if (!_PreviewDrag && plan.Paved == 1 && plan.Levelled == 0) {
			std::snprintf(line1, size, "%s%s1 cell  $%d  drag to widen", lead, gap, cells_price);
		} else {
			std::snprintf(line1, size, "%s%s%dx%d  %d %s  $%d", lead, gap, _Preview.X1 - _Preview.X0 + 1, _Preview.Y1 - _Preview.Y0 + 1, plan.Paved, plan.Paved == 1 ? "cell" : "cells", cells_price);
		}
		int const blocked = Refused_Count(_Preview);
		char level_part[48] = "";
		char blocked_part[32] = "";
		char under_part[32] = "";
		if (plan.Levelled > 0) {
			std::snprintf(level_part, sizeof(level_part), "LEVEL %d  +$%d", plan.Levelled, level_fee);
		}
		if (blocked > 0) {
			std::snprintf(blocked_part, sizeof(blocked_part), "%s%d blocked", level_part[0] != '\0' ? "  " : "", blocked);
		}
		if (_Preview.Under > 0) {
			std::snprintf(under_part, sizeof(under_part), "%sUNDER %d", (level_part[0] != '\0' || blocked_part[0] != '\0') ? "  " : "", _Preview.Under);
		}
		if (level_part[0] != '\0' || blocked_part[0] != '\0' || under_part[0] != '\0') {
			std::snprintf(line2, size, "%s%s%s", level_part, blocked_part, under_part);
		}
		if (short_cash) {
			char * last = (line2[0] != '\0') ? line2 : line1;
			size_t const used = std::strlen(last);
			std::snprintf(last + used, size - used, "  needs $%d more", std::max(1, _Preview.Price - PlayerPtr->Available_Money() - refund));
		}
	}


	bool Hint_Ready(void)
	{
		return(_Shown && _PreviewValid && _PreviewType != NULL && PlayerPtr != NULL && Pave_Cursor_Type() != NULL);
	}
}


/// <summary>
/// Draws the short hint beside the cursor while a pad is carried, when the HUD is off: what a
/// click or the drag paves or clears, the level work and the price, and what is missing when
/// credits are short. With the HUD on, Explainer gives the HUD's panel instead. Render only.
/// </summary>
void PavePlan::Draw_Hint(Surface & composite)
{
	if (Hud_Active() || !Hint_Ready() || MouseCursor == NULL) {
		return;
	}
	Point2D mouse;
	if (!Camera_Zoom_Mouse(mouse)) {
		return;
	}
	char line1[96];
	char line2[96];
	Compose_Lines(_PreviewRemove ? "REMOVE PAVEMENT" : "PAVE", line1, line2, sizeof(line1));
	char const * const line3 = _PreviewRemove ? "release Alt to pave" : "hold Alt to remove pavement";

	int const x = mouse.X - TacticalRect.X + 28;
	int const y = mouse.Y - TacticalRect.Y + 24;
	TextPrintType const style = TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW);
	VideoUiScope scope;
	Video_Ui_Scope_Rect(TacticalRect.X + x - 4, TacticalRect.Y + y - 4, 520, 54);
	int line_y = y;
	Fancy_Text_Print("%s", composite, TacticalRect, Point2D(x, line_y), Fetch_Scheme_By_Name(_PreviewRemove ? "Red" : "LightGrey"), TBLACK, style, line1);
	if (line2[0] != '\0') {
		line_y += 14;
		Fancy_Text_Print("%s", composite, TacticalRect, Point2D(x, line_y), Fetch_Scheme_By_Name("LightGrey"), TBLACK, style, line2);
	}
	if (!_PreviewType->IsPaveRemove) {
		Fancy_Text_Print("%s", composite, TacticalRect, Point2D(x, line_y + 14), Fetch_Scheme_By_Name("LightGrey"), TBLACK, style, line3);
	}
}


/// <summary>
/// Reports whether the carried pavement brush clears pavement this frame (Alt held, or a
/// PaveRemove= type). Render only; a stroke carries the mode in its PAVE_PLAN flags.
/// </summary>
bool PavePlan::Brush_Removing(void)
{
	return(Removing(Pave_Cursor_Type()));
}


/// <summary>
/// The pavement type the local player carries as a brush, or NULL. Render only.
/// </summary>
BuildingTypeClass const * PavePlan::Brush_Type(void)
{
	return(Pave_Cursor_Type());
}


/// <summary>
/// The cells the carried brush covers this frame (one cell, or the drag's rectangle), for the build
/// area grid to leave to the brush. False when no brush is shown. Render only.
/// </summary>
bool PavePlan::Brush_Cells(int & x0, int & y0, int & x1, int & y1)
{
	if (!Hint_Ready()) {
		return(false);
	}
	x0 = _Preview.X0;
	y0 = _Preview.Y0;
	x1 = _Preview.X1;
	y1 = _Preview.Y1;
	return(true);
}


/// <summary>
/// The HUD's explainer panel while a pavement brush is carried: the type's name, the stroke's
/// figures and what the brush does and costs. Render only.
/// </summary>
bool PavePlan::Explainer(std::string & title, std::string & stats, std::string & body)
{
	if (!Hint_Ready()) {
		return(false);
	}
	BuildingTypeClass const * type = _PreviewType;
	char line1[128];
	char line2[128];
	Compose_Lines(NULL, line1, line2, sizeof(line1));
	title = _PreviewRemove ? "REMOVE PAVEMENT" : type->Full_Name();
	stats = line1;
	if (line2[0] != '\0') {
		stats += "  ";
		stats += line2;
	}
	int const cell_price = type->Cost_Of(PlayerPtr);
	char text[512];
	if (_PreviewRemove) {
		std::snprintf(text, sizeof(text), "Drag to clear pavement. $%d/cell. A click clears the cell under the pointer, a drag a rectangle up to %d cells a side, back to bare ground; the pad stays on the cursor. Pavement under walls and structures stays.%s Right click ends a drag.",
			cell_price, type->PaveMaxSpan, type->IsPaveRemove ? "" : " Release Alt to pave.");
	} else {
		std::snprintf(text, sizeof(text), "Drag to pave. Hold Alt to remove pavement. $%d/cell. A click paves the cell under the pointer, a drag a rectangle up to %d cells a side, levelled to the first cell at $%d more for each cell levelled. Fast ground that stops Tiberium and burrowing units. Right click ends a drag.",
			cell_price, type->PaveMaxSpan, type->PaveLevelCost);
	}
	body = text;
	return(true);
}


void PavePlan::Clear(void)
{
	_Pressed = false;
	_Cancelled = false;
	_PreviewValid = false;
	_PreviewType = NULL;
	_PreviewRemove = false;
	_Shown = false;
}
