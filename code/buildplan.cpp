/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "buildplan.h"

#include "_keyboar.h"
#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_tactica.h"
#include "_xmouse.h"
#include "building.h"
#include "buildgrid.h"
#include "buildlevelplan.h"
#include "builtype.h"
#include "cell.h"
#include "dialog.h"
#include "event.h"
#include "factory.h"
#include "foot.h"
#include "gamemode.h"
#include "globals.h"
#include "horde.h"
#include "house.h"
#include "hud.h"
#include "mouse.h"
#include "msglist.h"
#include "observerzoom.h"
#include "overtype.h"
#include "queue.h"
#include "ramp.hh"
#include "rulegate.h"
#include "rules.h"
#include "savestream.h"
#include "scheme.h"
#include "session.h"
#include "allybuild.h"
#include "smartdeform.h"
#include "surface.h"
#include "tactical.h"
#include "techno.h"
#include "terrain.h"
#include "unit.h"
#include "unittype.h"
#include "video.h"
#include "voc.h"
#include "vox.h"
#include "wallcost.h"
#include "wallreach.h"
#include "wallrise.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <vector>


namespace
{
	int const WALLPLAN_RETRY_FRAMES = 5;		// A cell held by units is put back and the next one tried this soon.
	int const WALLPLAN_WAVE_FRAMES = 3;			// Frames between one planned wall section and the next.
	int const WALLPLAN_MAX_JOBS = 400;			// Cells one house may have queued.
	int const WALLPLAN_MAX_TRIES = 40;			// Times a cell held by units is put back before it is dropped.
	int const WALLPLAN_NUDGE_TRIES = 9;			// The house's own units on a held cell are ordered off at the first try and every this many.
	int const SENT_FRAMES = 60;					// A sent plan's cells stay marked on the sender's screen this long at most.
	int const DROP_SAY_FRAMES = 150;			// "Cannot deploy here" for dropped cells at most this often.
	int const WALLPLAN_MAX_SPAN = 64;			// Cells along one axis of a path or box.
	int const DEFER_FRAMES = 300;				// A deferred placement waits 20 seconds for its cells to clear.
	int const DEFER_NUDGE_FRAMES = 45;			// Units still on the cells are ordered off again this often.
	int const DEFER_FREE_REACH = 5;				// Rings of cells round the footprint searched for somewhere to send them.
	int const PERIMETER_REFRESH_FRAMES = 8;
	int const PERIMETER_GAP_REACH = 1;			// Ring cells this near the ring cell nearest the click are left open.

	// WallJob::Tries holds the times the cell was put back in its low bits and these flags above them.
	int const WALLJOB_TRIES = 0xFFFF;
	int const WALLJOB_LEAD = 0x10000;			// The first cell of a paid line (WallCost::Split_Lines).
	int const WALLJOB_PAID = 0x20000;			// Its line is paid for; the cell goes up free when it can.
	int const WALLJOB_HOLD = 0x40000;			// Held from the cameo (WALLPLAN_HOLD); only unpaid jobs carry it.

	struct WallJob {
		int House;
		int Type;
		short X;
		short Y;
		int Tries;

		void Serialize(SaveStreamClass & stream)
		{
			stream.Serialize(House);
			stream.Serialize(Type);
			stream.Serialize(X);
			stream.Serialize(Y);
			stream.Serialize(Tries);
		}
	};

	struct DeferredPlace {
		int House;
		int Rtti;
		int Type;
		short X;
		short Y;
		int Deadline;
		int NextNudge;

		void Serialize(SaveStreamClass & stream)
		{
			stream.Serialize(House);
			stream.Serialize(Rtti);
			stream.Serialize(Type);
			stream.Serialize(X);
			stream.Serialize(Y);
			stream.Serialize(Deadline);
			stream.Serialize(NextNudge);
		}
	};

	std::vector<WallJob> _Jobs;
	std::vector<int> _NextBuild;			// Per house heap index: the frame its next wall may go up.
	std::vector<DeferredPlace> _Deferred;

	enum Verdict : unsigned char {
		VERDICT_OK,
		VERDICT_TAKEN,		// A wall or structure stands there already, or it is queued: left as a gap.
		VERDICT_BLOCKED		// Cannot take a wall, or out of the base's reach.
	};

	struct PlanCell {
		Cell Where;
		Verdict State;
	};


	HouseClass * House_At(int heap)
	{
		if (heap < 0 || heap >= Houses.Count()) {
			return(NULL);
		}
		return(Houses[heap]);
	}


	BuildingTypeClass * Type_At(int heap)
	{
		if (heap < 0 || heap >= BuildingTypes.Count()) {
			return(NULL);
		}
		return(BuildingTypes[heap]);
	}


	bool Is_Base_Source(CellClass const & cellref, HouseClass const * house)
	{
		BuildingClass const * building = cellref.Cell_Building();
		return(building != NULL && BuildPlan::Is_Build_Anchor_For(building, house));
	}


	// The proximity test of DisplayClass::Passes_Proximity_Check for one cell, on synced state only.
	bool Near_Base(Cell const & cell, HouseClass const * house, BuildingTypeClass const * type)
	{
		bool const walls_not_base = RuleGate::Walls_Not_Base();
		int const adj = std::clamp(type->Adjacent, -1, MAP_CELL_W) + 1;
		for (int dy = -adj; dy <= adj; dy++) {
			for (int dx = -adj; dx <= adj; dx++) {
				if (dx == 0 && dy == 0) {
					continue;
				}
				Cell const around((short)(cell.X + dx), (short)(cell.Y + dy));
				if (!Map.In_Radar(around)) {
					continue;
				}
				CellClass const & cellref = Map[around];
				if (WallReach::Is_Source(type->IsWall, cellref.Owner == house->HeapID, Is_Base_Source(cellref, house), walls_not_base)) {
					return(true);
				}
			}
		}
		return(false);
	}


	bool Is_Queued(HouseClass const * house, Cell const & cell)
	{
		for (WallJob const & job : _Jobs) {
			if (job.House == house->HeapID && job.X == cell.X && job.Y == cell.Y) {
				return(true);
			}
		}
		return(false);
	}


	int Queued_Count(HouseClass const * house)
	{
		int count = 0;
		for (WallJob const & job : _Jobs) {
			if (job.House == house->HeapID) {
				count++;
			}
		}
		return(count);
	}


	Verdict Wall_Cell_Verdict(HouseClass * house, BuildingTypeClass * type, Cell const & cell)
	{
		if (!Map.In_Radar(cell)) {
			return(VERDICT_BLOCKED);
		}
		CellClass & cellref = Map[cell];
		if (cellref.Overlay != OVERLAY_NONE && OverlayTypes[cellref.Overlay]->IsWall) {
			return(VERDICT_TAKEN);
		}
		if (cellref.Cell_Building() != NULL) {
			return(VERDICT_TAKEN);
		}
		if (cellref.Is_Clear_To_Build(type->Speed, type, house)) {
			return(VERDICT_OK);
		}

		// Units standing there are waited for and low growth goes with the wall; anything else refuses it.
		if (Horde::Blocks_Build(cell) || !cellref.Is_Clear_To_Build(type->Speed, NULL, house)) {
			return(VERDICT_BLOCKED);
		}
		for (ObjectClass const * object = cellref.Cell_Occupier(false); object != NULL; object = object->Next) {
			if (!object->Is_Foot() && !Is_Ground_Cover(object)) {
				return(VERDICT_BLOCKED);
			}
		}
		return(VERDICT_OK);
	}


	void Add_Run(std::vector<Cell> & out, Cell from, int dx, int dy, int steps)
	{
		for (int i = 1; i <= steps; i++) {
			out.push_back(Cell((short)(from.X + dx * i), (short)(from.Y + dy * i)));
		}
	}


	// A path from a to b as two straight runs: along the axis the flags name first, else the longer one.
	void Path_Cells(Cell a, Cell b, std::vector<Cell> & out, int flags = 0)
	{
		int dx = std::clamp(b.X - a.X, -WALLPLAN_MAX_SPAN, WALLPLAN_MAX_SPAN);
		int dy = std::clamp(b.Y - a.Y, -WALLPLAN_MAX_SPAN, WALLPLAN_MAX_SPAN);
		out.push_back(a);
		bool const x_first = (flags & BuildPlan::WALLPLAN_X_FIRST) ? true : (flags & BuildPlan::WALLPLAN_Y_FIRST) ? false : std::abs(dx) >= std::abs(dy);
		if (x_first) {
			Add_Run(out, a, dx > 0 ? 1 : -1, 0, std::abs(dx));
			Add_Run(out, Cell((short)(a.X + dx), a.Y), 0, dy > 0 ? 1 : -1, std::abs(dy));
		} else {
			Add_Run(out, a, 0, dy > 0 ? 1 : -1, std::abs(dy));
			Add_Run(out, Cell(a.X, (short)(a.Y + dy)), dx > 0 ? 1 : -1, 0, std::abs(dx));
		}
	}


	// The outline of the box with corners a and b, clockwise from the top left corner.
	void Box_Cells(Cell a, Cell b, std::vector<Cell> & out)
	{
		int const x0 = std::min(a.X, b.X);
		int const y0 = std::min(a.Y, b.Y);
		int const x1 = std::min((int)std::max(a.X, b.X), x0 + WALLPLAN_MAX_SPAN);
		int const y1 = std::min((int)std::max(a.Y, b.Y), y0 + WALLPLAN_MAX_SPAN);
		if (x0 == x1 || y0 == y1) {
			Path_Cells(Cell((short)x0, (short)y0), Cell((short)x1, (short)y1), out);
			return;
		}
		Cell const top_left((short)x0, (short)y0);
		out.push_back(top_left);
		Add_Run(out, top_left, 1, 0, x1 - x0);
		Add_Run(out, Cell((short)x1, (short)y0), 0, 1, y1 - y0);
		Add_Run(out, Cell((short)x1, (short)y1), -1, 0, x1 - x0);
		Add_Run(out, Cell((short)x0, (short)y1), 0, -1, y1 - y0 - 1);
	}


	/*
	 * The edge of the house's build area for the type: every cell within the type's reach
	 * (Adjacent + 1, as the proximity check) of one of the house's base structures, that touches
	 * ground outside the area reachable from the edge of the surrounding box (so enclosed pockets
	 * are not ringed). The ring is walked from its top left cell, neighbour to neighbour, so the
	 * walls go up in order round the base.
	 */
	void Perimeter_Cells(HouseClass const * house, BuildingTypeClass const * type, std::vector<Cell> & out)
	{
		// The reach is at least none and at most the map.
		int const reach = std::clamp(type->Adjacent, -1, MAP_CELL_W) + 1;
		std::vector<Cell> feet;
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * building = Buildings[index];
			if (building == NULL || building->IsInLimbo || building->Class == NULL) {
				continue;
			}
			if (!BuildPlan::Is_Build_Anchor_For(building, house)) {
				continue;
			}
			Cell const * occupy = building->Occupy_List();
			if (occupy == NULL) {
				continue;
			}
			for (; *occupy != REFRESH_EOL; occupy++) {
				feet.push_back(building->PositionCell + *occupy);
			}
		}
		if (feet.empty()) {
			return;
		}

		int x0 = MAP_CELL_W, y0 = MAP_CELL_H, x1 = 0, y1 = 0;
		for (Cell const & foot : feet) {
			x0 = std::min(x0, (int)foot.X);
			y0 = std::min(y0, (int)foot.Y);
			x1 = std::max(x1, (int)foot.X);
			y1 = std::max(y1, (int)foot.Y);
		}
		x0 = std::max(x0 - reach - 1, 0);
		y0 = std::max(y0 - reach - 1, 0);
		x1 = std::min(x1 + reach + 1, MAP_CELL_W - 1);
		y1 = std::min(y1 + reach + 1, MAP_CELL_H - 1);
		int const w = x1 - x0 + 1;
		int const h = y1 - y0 + 1;

		std::vector<unsigned char> area((size_t)w * h, 0);
		for (Cell const & foot : feet) {
			for (int y = std::max(foot.Y - reach, y0); y <= std::min(foot.Y + reach, y1); y++) {
				for (int x = std::max(foot.X - reach, x0); x <= std::min(foot.X + reach, x1); x++) {
					area[(size_t)(y - y0) * w + (x - x0)] = 1;
				}
			}
		}

		std::vector<unsigned char> outside((size_t)w * h, 0);
		std::vector<int> stack;
		auto seed = [&](int x, int y) {
			size_t const at = (size_t)y * w + x;
			if (!area[at] && !outside[at]) {
				outside[at] = 1;
				stack.push_back((int)at);
			}
		};
		for (int x = 0; x < w; x++) {
			seed(x, 0);
			seed(x, h - 1);
		}
		for (int y = 0; y < h; y++) {
			seed(0, y);
			seed(w - 1, y);
		}
		while (!stack.empty()) {
			int const at = stack.back();
			stack.pop_back();
			int const x = at % w;
			int const y = at / w;
			if (x > 0) seed(x - 1, y);
			if (x < w - 1) seed(x + 1, y);
			if (y > 0) seed(x, y - 1);
			if (y < h - 1) seed(x, y + 1);
		}

		std::vector<unsigned char> ring((size_t)w * h, 0);
		int ring_count = 0;
		for (int y = 0; y < h; y++) {
			for (int x = 0; x < w; x++) {
				if (!area[(size_t)y * w + x]) {
					continue;
				}
				bool edge = false;
				for (int dy = -1; dy <= 1 && !edge; dy++) {
					for (int dx = -1; dx <= 1; dx++) {
						int const nx = x + dx;
						int const ny = y + dy;
						if (nx < 0 || ny < 0 || nx >= w || ny >= h || outside[(size_t)ny * w + nx]) {
							edge = true;
							break;
						}
					}
				}
				if (edge && Map.In_Radar(Cell((short)(x + x0), (short)(y + y0)))) {
					ring[(size_t)y * w + x] = 1;
					ring_count++;
				}
			}
		}

		static int const step_x[8] = { 0, 1, 0, -1, 1, 1, -1, -1 };
		static int const step_y[8] = { -1, 0, 1, 0, -1, 1, 1, -1 };
		int scan = 0;
		int current = -1;
		while (ring_count > 0) {
			int next = -1;
			if (current >= 0) {
				int const cx = current % w;
				int const cy = current / w;
				for (int k = 0; k < 8 && next < 0; k++) {
					int const nx = cx + step_x[k];
					int const ny = cy + step_y[k];
					if (nx >= 0 && ny >= 0 && nx < w && ny < h && ring[(size_t)ny * w + nx]) {
						next = ny * w + nx;
					}
				}
			}
			if (next < 0) {
				while (!ring[scan]) {
					scan++;
				}
				next = scan;
			}
			ring[next] = 0;
			ring_count--;
			current = next;
			out.push_back(Cell((short)(next % w + x0), (short)(next / w + y0)));
		}
	}


	// Laser fence posts link up along straight runs, so only the ends, the turns and every reach-th cell get one.
	void Thin_For_Posts(BuildingTypeClass const * type, std::vector<Cell> & cells)
	{
		int const reach = std::max(1, type->ThreatRange >> 8);
		std::vector<Cell> posts;
		int since = 0;
		for (size_t i = 0; i < cells.size(); i++) {
			bool keep = (i == 0 || i + 1 == cells.size() || since >= reach);
			if (!keep && i > 0 && i + 1 < cells.size()) {
				int const ax = cells[i].X - cells[i - 1].X;
				int const ay = cells[i].Y - cells[i - 1].Y;
				int const bx = cells[i + 1].X - cells[i].X;
				int const by = cells[i + 1].Y - cells[i].Y;
				keep = (ax != bx || ay != by);
			}
			if (keep) {
				posts.push_back(cells[i]);
				since = 0;
			}
			since++;
		}
		cells.swap(posts);
	}


	/*
	 * The cells a plan of the mode gives, each with its verdict, in build order. Reads only the
	 * house, the map and the queues, so the simulation and the local preview agree. A cell is in
	 * reach when it passes the proximity check, or, for a type that joins its own walls (IsWall) where
	 * walls still count as base (WallReach::Plan_Chains, not Definitive), lies within reach of a cell
	 * accepted before it in the same plan or of a cell the house has queued. Cells past the house's queue
	 * limit are refused, so the preview never shows a cell the plan will not queue. The local
	 * preview passes extra, the cells of plans sent and not yet run, which count as queued; the
	 * simulation passes none.
	 */
	void Plan_Cells(HouseClass * house, BuildingTypeClass * type, int mode, Cell const & from, Cell const & to, std::vector<PlanCell> & out, std::vector<Cell> const * extra = NULL)
	{
		out.clear();
		int const flags = mode & ~BuildPlan::WALLPLAN_MODE_MASK;
		mode &= BuildPlan::WALLPLAN_MODE_MASK;
		std::vector<Cell> cells;
		if (mode == BuildPlan::WALLPLAN_LINE) {
			Path_Cells(from, to, cells, flags);
		} else if (mode == BuildPlan::WALLPLAN_BOX) {
			Box_Cells(from, to, cells);
		} else if (mode == BuildPlan::WALLPLAN_PERIMETER) {
			Perimeter_Cells(house, type, cells);
		}

		// The opening goes where the ring passes nearest the clicked cell, so a click anywhere leaves one.
		Cell opening = CELL_NONE;
		if (mode == BuildPlan::WALLPLAN_PERIMETER) {
			int best = 0x7FFFFFFF;
			for (Cell const & cell : cells) {
				int const distance = std::max(std::abs(cell.X - from.X), std::abs(cell.Y - from.Y));
				if (distance < best) {
					best = distance;
					opening = cell;
				}
			}
		}

		if (type->IsLaserFencePost) {
			Thin_For_Posts(type, cells);
		}

		// Wide enough that fence posts either side of the opening do not link.
		if (opening != CELL_NONE) {
			int const gap = type->IsLaserFencePost ? std::max(1, type->ThreatRange >> 8) : PERIMETER_GAP_REACH;
			cells.erase(std::remove_if(cells.begin(), cells.end(), [&opening, gap](Cell const & cell) {
				return(std::abs(cell.X - opening.X) <= gap && std::abs(cell.Y - opening.Y) <= gap);
			}), cells.end());
		}

		int const adj = type->Adjacent + 1;
		bool const chains = WallReach::Plan_Chains(type->IsWall, RuleGate::Walls_Not_Base());
		std::vector<Cell> accepted;
		if (chains) {
			for (WallJob const & job : _Jobs) {
				if (job.House == house->HeapID) {
					accepted.push_back(Cell(job.X, job.Y));
				}
			}
			if (extra != NULL) {
				accepted.insert(accepted.end(), extra->begin(), extra->end());
			}
		}
		int room = WALLPLAN_MAX_JOBS - Queued_Count(house) - (extra != NULL ? (int)extra->size() : 0);
		for (Cell const & cell : cells) {
			PlanCell item;
			item.Where = cell;
			if (Is_Queued(house, cell) || (extra != NULL && std::find(extra->begin(), extra->end(), cell) != extra->end())) {
				item.State = VERDICT_TAKEN;
			} else {
				item.State = Wall_Cell_Verdict(house, type, cell);
			}
			if (item.State == VERDICT_OK && !Near_Base(cell, house, type)) {
				bool chained = false;
				if (chains) {
					for (Cell const & prior : accepted) {
						if (std::abs(prior.X - cell.X) <= adj && std::abs(prior.Y - cell.Y) <= adj) {
							chained = true;
							break;
						}
					}
				}
				if (!chained) {
					item.State = VERDICT_BLOCKED;
				}
			}
			if (item.State == VERDICT_OK && room <= 0) {
				item.State = VERDICT_BLOCKED;
			}
			if (item.State == VERDICT_OK) {
				accepted.push_back(cell);
				room--;
			}
			out.push_back(item);
		}
	}


	// A wall is paid by the cell (BuildingTypeClass::Cost_Of), so each section is its own purchase.
	int Line_Length(BuildingTypeClass const *)
	{
		return(1);
	}


	// Marks the first cell of each paid line of the plan and returns how many lines (purchases) it costs.
	int Plan_Lines(BuildingTypeClass const * type, std::vector<PlanCell> const & cells, std::vector<char> & lead)
	{
		std::vector<WallCost::Step> steps;
		steps.reserve(cells.size());
		for (PlanCell const & item : cells) {
			steps.push_back(WallCost::Step{ item.Where.X, item.Where.Y, item.State == VERDICT_OK });
		}
		std::unique_ptr<bool[]> marks(new bool[cells.size() + 1]);
		int const lines = WallCost::Split_Lines(steps.data(), (int)steps.size(), Line_Length(type), marks.get());
		lead.assign(cells.size(), 0);
		for (size_t i = 0; i < cells.size(); i++) {
			lead[i] = marks[i] ? 1 : 0;
		}
		return(lines);
	}


	// What the house's queued, unpaid sections will cost: the credits already spoken for.
	int Queued_Credits(HouseClass const * house)
	{
		int credits = 0;
		for (WallJob const & job : _Jobs) {
			if (job.House != house->HeapID || (job.Tries & WALLJOB_PAID) != 0) {
				continue;
			}
			BuildingTypeClass const * queued = Type_At(job.Type);
			credits += queued != NULL ? queued->Cost_Of((HouseClass *)house) : 0;
		}
		return(credits);
	}


	// With allies false only the house's own units are movers.
	bool Will_Move(ObjectClass const * object, HouseClass const * house, bool allies = true)
	{
		if (object == NULL || !object->Is_Foot() || object->RTTI == RTTI_AIRCRAFT) {
			return(false);
		}
		FootClass const * foot = (FootClass const *)object;
		if (foot->House == NULL || (foot->House != house && (!allies || !house->Is_Ally(foot->House)))) {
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


	// The cell holds nothing but units that will move off (or the occupation marks of units passing) and low growth.
	bool Units_Only(CellClass const & cellref, HouseClass const * house, BuildingTypeClass const * type, bool hide)
	{
		if (cellref.Cell_Building() != NULL || Horde::Blocks_Build(cellref.CellID)) {
			return(false);
		}
		if (!cellref.Is_Clear_To_Build(type->Speed, NULL, (HouseClass *)house) || cellref.Is_Set_Closed_To_Building()) {
			return(false);
		}
		for (ObjectClass const * object = cellref.Cell_Occupier(false); object != NULL; object = object->Next) {
			if (Will_Move(object, house) || Is_Ground_Cover(object)) {
				continue;
			}
			// The cursor does not give away an object the player cannot see.
			if (hide && object->Is_Techno() && object->Owner_HouseClass() != house && object->Visual_Character(false, (HouseClass *)house) == VISUAL_HIDDEN) {
				continue;
			}
			return(false);
		}
		return(true);
	}


	// 0: every cell takes the structure; 1: some are held only by units that will move; 2: blocked.
	int Footprint_State(HouseClass const * house, BuildingTypeClass const * type, Cell const & cell)
	{
		if (BuildLevelPlan::Can_Use(house, type)) {
			return(BuildLevelPlan::Footprint_State(house, type, cell));
		}
		Cell const * occupy = type->Occupy_List(true);
		if (occupy == NULL) {
			return(2);
		}
		int state = 0;
		for (; *occupy != REFRESH_EOL; occupy++) {
			Cell const at = cell + *occupy;
			if (!Map.In_Radar(at)) {
				return(2);
			}
			CellClass const & cellref = Map[at];
			if (cellref.Is_Clear_To_Build(type->Speed, (BuildingTypeClass *)type, (HouseClass *)house)) {
				continue;
			}
			if (!Units_Only(cellref, house, type, false)) {
				return(2);
			}
			state = 1;
		}
		return(state);
	}


	bool Free_For(FootClass const * foot, Cell const & cell, std::vector<Cell> const & reserved)
	{
		if (!Map.In_Radar(cell)) {
			return(false);
		}
		if (std::find(reserved.begin(), reserved.end(), cell) != reserved.end()) {
			return(false);
		}
		CellClass const & cellref = Map[cell];
		if (cellref.Cell_Object() != NULL || cellref.IsUnderBridge) {
			return(false);
		}
		return(cellref.Is_Clear_To_Build(foot->Techno_Type_Class()->Speed, NULL, foot->House));
	}


	/*
	 * Orders every unit that will move off the cells to the nearest free cell outside them, a
	 * ring at a time round the box x0,y0 to x1,y1, the cells of a ring in a fixed order. Each
	 * order is a move given in the unit owner's name, as the player's own move order would be.
	 * With allies false only the house's own units are ordered.
	 */
	void Move_Units_Off_Cells(HouseClass const * house, std::vector<Cell> const & foot_cells, int x0, int y0, int x1, int y1, bool allies)
	{
		std::vector<FootClass *> movers;
		for (Cell const & at : foot_cells) {
			if (!Map.In_Radar(at)) {
				continue;
			}
			for (ObjectClass * object = Map[at].Cell_Occupier(false); object != NULL; object = object->Next) {
				if (!Will_Move(object, house, allies) || std::find(movers.begin(), movers.end(), object) != movers.end()) {
					continue;
				}
				// A unit already on its way to somewhere outside keeps its own orders.
				FootClass * foot = (FootClass *)object;
				if (foot->NavCom != NULL && std::find(foot_cells.begin(), foot_cells.end(), foot->NavCom->Center_Coord().As_Cell()) == foot_cells.end()) {
					continue;
				}
				movers.push_back(foot);
			}
		}

		std::vector<Cell> reserved;
		for (FootClass * foot : movers) {
			Cell const from = foot->Get_Cell();
			Cell best = CELL_NONE;
			int best_distance = 0x7FFFFFFF;
			for (int r = 1; r <= DEFER_FREE_REACH && best == CELL_NONE; r++) {
				for (int y = y0 - r; y <= y1 + r; y++) {
					for (int x = x0 - r; x <= x1 + r; x++) {
						if (x != x0 - r && x != x1 + r && y != y0 - r && y != y1 + r) {
							continue;
						}
						Cell const at((short)x, (short)y);
						if (!Free_For(foot, at, reserved)) {
							continue;
						}
						int const distance = std::abs(at.X - from.X) + std::abs(at.Y - from.Y);
						if (distance < best_distance) {
							best = at;
							best_distance = distance;
						}
					}
				}
			}
			if (best == CELL_NONE) {
				continue;
			}
			reserved.push_back(best);
			EventClass move(foot->House->HeapID, TargetClass(foot), MISSION_MOVE, TargetClass(), TargetClass(&Map[best]));
			move.Execute();
		}
	}


	void Move_Units_Off(HouseClass const * house, BuildingTypeClass const * type, Cell const & cell)
	{
		Cell const * occupy = type->Occupy_List(true);
		if (occupy == NULL) {
			return;
		}
		std::vector<Cell> foot_cells;
		int x0 = cell.X, y0 = cell.Y, x1 = cell.X, y1 = cell.Y;
		for (; *occupy != REFRESH_EOL; occupy++) {
			Cell const at = cell + *occupy;
			foot_cells.push_back(at);
			x0 = std::min(x0, (int)at.X);
			y0 = std::min(y0, (int)at.Y);
			x1 = std::max(x1, (int)at.X);
			y1 = std::max(y1, (int)at.Y);
		}
		Move_Units_Off_Cells(house, foot_cells, x0, y0, x1, y1, true);
	}


	// A wall cell held by units: the house's own movers are ordered off at the first try and every WALLPLAN_NUDGE_TRIES.
	void Nudge_Wall_Cell(HouseClass const * house, int tries, Cell const & cell)
	{
		if ((tries % WALLPLAN_NUDGE_TRIES) != 0) {
			return;
		}
		std::vector<Cell> const cells(1, cell);
		Move_Units_Off_Cells(house, cells, cell.X, cell.Y, cell.X, cell.Y, false);
	}


	bool Deferred_Still_Ready(HouseClass * house, DeferredPlace const & place, BuildingTypeClass const * type)
	{
		FactoryClass * factory = NULL;
		if (place.Rtti == RTTI_BUILDINGTYPE) {
			factory = house->DefenseFactory;
		} else {
			factory = house->Fetch_Factory(RTTI_BUILDING);
			if ((factory == NULL || !factory->Has_Completed()) && house->DefenseFactory != NULL && house->DefenseFactory->Has_Completed()) {
				factory = house->DefenseFactory;
			}
		}
		if (factory == NULL || !factory->Has_Completed()) {
			return(false);
		}
		TechnoClass const * tech = factory->Get_Object();
		return(tech != NULL && tech->RTTI == RTTI_BUILDING && ((BuildingClass const *)tech)->Class == type);
	}


	bool Lay_Wall(HouseClass * house, BuildingTypeClass * type, Cell const & cell)
	{
		ObjectClass * wall = type->Create_One_Of(house);
		if (wall == NULL) {
			return(false);
		}
		if (wall->Unlimbo(cell)) {
			return(true);
		}
		delete wall;
		return(false);
	}


	// Puts a cell held by units back at the end of the queue, or drops it once it has waited too often.
	bool Put_Back(WallJob held, int flags)
	{
		int const tries = (held.Tries & WALLJOB_TRIES) + 1;
		if (tries >= WALLPLAN_MAX_TRIES) {
			return(false);
		}
		held.Tries = tries | flags;
		_Jobs.push_back(held);
		return(true);
	}


	/*
	 * Frames from one planned section to the next: the wave for a type laid in lines (each section
	 * is drawn rising, wallrise.h), the stock purchase time of the type by the house now for a
	 * fence post.
	 */
	int Step_Frames(HouseClass const * house, BuildingTypeClass const * type)
	{
		if (!type->IsLaserFencePost) {
			return(WALLPLAN_WAVE_FRAMES);
		}
		return(WallCost::Purchase_Frames(TechnoClass::Time_To_Build_For(*type, *house)));
	}


	/*
	 * The house's front job, its first job that is paid or not held, and for an unpaid one the rest
	 * of its line: the house's next queued jobs of the same type up to the next line's first cell
	 * or a held job, at most Line_Length of them. Indexes into _Jobs in queue order; empty when
	 * the house has nothing it may work.
	 */
	void Front_Line(int heap, std::vector<size_t> & line)
	{
		line.clear();
		size_t front = 0;
		for (; front < _Jobs.size(); front++) {
			WallJob const & item = _Jobs[front];
			if (item.House == heap && ((item.Tries & WALLJOB_PAID) != 0 || (item.Tries & WALLJOB_HOLD) == 0)) {
				break;
			}
		}
		if (front >= _Jobs.size()) {
			return;
		}
		line.push_back(front);
		if (_Jobs[front].Tries & WALLJOB_PAID) {
			return;
		}
		BuildingTypeClass const * type = Type_At(_Jobs[front].Type);
		int const length = type != NULL ? Line_Length(type) : 1;
		for (size_t at = front + 1; at < _Jobs.size() && (int)line.size() < length; at++) {
			WallJob const & item = _Jobs[at];
			if (item.House != heap) {
				continue;
			}
			if (item.Type != _Jobs[front].Type || (item.Tries & (WALLJOB_LEAD | WALLJOB_PAID | WALLJOB_HOLD)) != 0) {
				break;
			}
			line.push_back(at);
		}
	}


	// Local player only, never read by the simulation: the said-once state of the queue's voices.
	bool _SaidNoCash = false;
	int _SaidDropFrame = -100000;

	// Local player only, never read by the simulation. Per wall type heap index, the most unpaid
	// lines its cameo has shown since it last had none (the clock sweeps once over them).
	std::map<int, int> _CameoPeak;

	// A HOLD sent from the cameo that may not have run yet, so a quick second right click cancels.
	BuildingTypeClass const * _HoldSent = NULL;
	int _HoldSentFrame = 0;
	int const HOLD_SENT_FRAMES = 150;


	void Say_Dropped(void)
	{
		if (Frame - _SaidDropFrame >= DROP_SAY_FRAMES || Frame < _SaidDropFrame) {
			_SaidDropFrame = Frame;
			Speak(VOX_DEPLOY);
		}
	}


	/*
	 * Each house works the front of its queue (Front_Line). A cell of a paid line goes up free.
	 * Otherwise the front line is paid once (one purchase, as by hand) when its first cell that
	 * can go up now does; the line's other free cells go back to the front of the queue, paid, and
	 * go up one per step, so the line rises as a wave; cells held by units wait at the back of the
	 * queue, already paid, and the house's own units on them are ordered off. While credits are
	 * short the line waits. Each section is followed by one step of its type (Step_Frames), kept
	 * when the queue empties, so no way of cutting up the plans beats the pace. The voices are for
	 * the local player's own house only.
	 */
	void Wall_AI(void)
	{
		std::vector<size_t> line;
		for (int heap = 0; heap < Houses.Count(); heap++) {
			HouseClass * house = Houses[heap];
			bool const any = std::any_of(_Jobs.begin(), _Jobs.end(), [heap](WallJob const & item) { return(item.House == heap); });
			if (!any) {
				if (house != NULL && house == PlayerPtr) {
					_SaidNoCash = false;
				}
				continue;
			}
			if (house == NULL || house->IsDefeated) {
				_Jobs.erase(std::remove_if(_Jobs.begin(), _Jobs.end(), [heap](WallJob const & item) { return(item.House == heap); }), _Jobs.end());
				continue;
			}
			if ((int)_NextBuild.size() <= heap) {
				_NextBuild.resize(heap + 1, 0);
			}
			if (Frame < _NextBuild[heap]) {
				continue;
			}
			Front_Line(heap, line);
			if (line.empty()) {
				continue;
			}
			auto job = _Jobs.begin() + line[0];
			BuildingTypeClass * type = Type_At(job->Type);
			if (type == NULL) {
				_Jobs.erase(job);
				continue;
			}
			bool const local = (house == PlayerPtr);

			if (job->Tries & WALLJOB_PAID) {
				Cell const cell(job->X, job->Y);
				if (Wall_Cell_Verdict(house, type, cell) != VERDICT_OK) {
					_Jobs.erase(job);
					continue;
				}
				WallJob const held = *job;
				_Jobs.erase(job);
				if (!Map[cell].Is_Clear_To_Build(type->Speed, type, house)) {
					Nudge_Wall_Cell(house, held.Tries & WALLJOB_TRIES, cell);
					if (!Put_Back(held, WALLJOB_PAID) && local) {
						Say_Dropped();
					}
					_NextBuild[heap] = Frame + WALLPLAN_RETRY_FRAMES;
					continue;
				}
				_NextBuild[heap] = Frame + (Lay_Wall(house, type, cell) ? Step_Frames(house, type) : WALLPLAN_RETRY_FRAMES);
				continue;
			}

			// A line whose type the house can no longer build is dropped, so no plan waits for ever.
			if (house->Can_Build(type, false, false) != 1) {
				_Jobs.erase(job);
				continue;
			}

			std::vector<WallJob> lay;
			std::vector<WallJob> held;
			for (size_t at : line) {
				Cell const cell(_Jobs[at].X, _Jobs[at].Y);
				if (Wall_Cell_Verdict(house, type, cell) != VERDICT_OK) {
					continue;
				}
				if (Map[cell].Is_Clear_To_Build(type->Speed, type, house)) {
					lay.push_back(_Jobs[at]);
				} else {
					held.push_back(_Jobs[at]);
				}
			}

			int const cost = type->Cost_Of(house);
			if (!lay.empty() && house->Available_Money() < cost) {
				if (local && !_SaidNoCash) {
					_SaidNoCash = true;
					Speak(VOX_NO_CASH);
				}
				continue;
			}
			size_t const front = line[0];
			for (size_t index = line.size(); index-- > 0; ) {
				_Jobs.erase(_Jobs.begin() + line[index]);
			}

			// The first cell that goes up is paid for; the rest of the line follows it, paid, from the front.
			int laid = 0;
			size_t first = 0;
			for (; first < lay.size(); first++) {
				if (Lay_Wall(house, type, Cell(lay[first].X, lay[first].Y))) {
					laid = 1;
					break;
				}
			}
			if (laid > 0) {
				house->Spend_Money(cost);
				if (local) {
					_SaidNoCash = false;
				}
				std::vector<WallJob> rest;
				for (size_t at = first + 1; at < lay.size(); at++) {
					WallJob item = lay[at];
					item.Tries = (item.Tries & WALLJOB_TRIES) | WALLJOB_PAID;
					rest.push_back(item);
				}
				_Jobs.insert(_Jobs.begin() + std::min(front, _Jobs.size()), rest.begin(), rest.end());
			}
			bool lead = true;
			for (WallJob const & item : held) {
				Nudge_Wall_Cell(house, item.Tries & WALLJOB_TRIES, Cell(item.X, item.Y));
				if (Put_Back(item, laid > 0 ? WALLJOB_PAID : (lead ? WALLJOB_LEAD : 0))) {
					lead = false;
				} else if (local) {
					Say_Dropped();
				}
			}
			_NextBuild[heap] = Frame + (laid > 0 ? Step_Frames(house, type) : WALLPLAN_RETRY_FRAMES);
		}
	}


	void Defer_AI(void)
	{
		for (size_t index = 0; index < _Deferred.size(); ) {
			DeferredPlace const place = _Deferred[index];
			HouseClass * house = House_At(place.House);
			BuildingTypeClass * type = Type_At(place.Type);
			if (house == NULL || type == NULL || house->IsDefeated || !Deferred_Still_Ready(house, place, type)) {
				_Deferred.erase(_Deferred.begin() + index);
				continue;
			}
			Cell const cell(place.X, place.Y);
			int const state = Footprint_State(house, type, cell);
			if (state == 0) {
				_Deferred.erase(_Deferred.begin() + index);
				house->Place_Object((RTTIType)place.Rtti, cell);
				continue;
			}
			if (state == 2 || Frame >= place.Deadline) {
				// The finished structure stays ready on the sidebar, paid for; nothing is lost.
				_Deferred.erase(_Deferred.begin() + index);
				if (house == PlayerPtr) {
					Speak(VOX_DEPLOY);
				}
				continue;
			}
			if (Frame >= place.NextNudge) {
				_Deferred[index].NextNudge = Frame + DEFER_NUDGE_FRAMES;
				Move_Units_Off(house, type, cell);
			}
			index++;
		}
	}


	/*
	 * The local player's side: the drag in progress, the preview of the frame (worked out in
	 * Draw_Ground, read by Draw_Cursor), the plans sent and not yet run, and whether the carried
	 * wall has planned anything. Nothing here is simulation state.
	 */
	struct SentCell {
		Cell Where;
		int Type;
		int Frame;
	};

	bool _Dragging = false;
	Cell _Anchor;
	bool _CtrlAtPress = false;
	bool _Planned = false;						// A plan was sent since the carried wall was picked up.
	ObjectClass const * _PlannedFor = NULL;		// The carried object (Map.PendingObjectPtr) _Planned belongs to.
	std::vector<SentCell> _Sent;
	std::vector<PlanCell> _Preview;
	int _PreviewFrame = -1000;
	BuildingTypeClass const * _PreviewType = NULL;
	Cell _PreviewCell;
	bool _PreviewShown = false;
	int _ShownMode = -1;
	std::vector<Cell> _SentCells;				// _Sent's cells for Plan_Cells, rebuilt with the preview.


	bool Local_Player_May_Plan(void)
	{
		if (PlayerPtr == NULL || !ScenarioActive || !GameActive || Debug_Map || Session.Play) {
			return(false);
		}
		return(!PlayerPtr->IsObserver && !PlayerPtr->IsDefeated && PlayerPtr->Is_Human_Player());
	}


	BuildingTypeClass * Wall_Cursor_Type(void)
	{
		if (!RuleGate::Smart_Walls() || !Local_Player_May_Plan()) {
			return(NULL);
		}
		if (Map.PendingObject == NULL || Map.PendingObject->RTTI != RTTI_BUILDINGTYPE || Map.PendingHouse != PlayerPtr->HeapID) {
			return(NULL);
		}
		BuildingTypeClass * type = (BuildingTypeClass *)Map.PendingObject;
		return(BuildPlan::Is_Wall_Type(type) ? type : NULL);
	}


	// The cell under the pointer, read from the mouse so the drag does not depend on Map.ZoneCell.
	bool Mouse_Cell(Cell & out)
	{
		out = CELL_NONE;
		if (MouseCursor == NULL) {
			return(false);
		}
		Point2D mouse;
		if (!Camera_Zoom_Mouse(mouse)) {
			return(false);
		}
		out = Map.Click_Cell_Calc(mouse);
		return(out != CELL_NONE && Map.In_Radar(out));
	}


	bool Ctrl_Down(void)
	{
		return(::Keyboard->Down(KN_LCTRL) || ::Keyboard->Down(KN_RCTRL));
	}


	void Send_Wall_Plan(int type, int mode, Cell const & from, Cell const & to)
	{
		EventClass event;
		std::memset(&event, 0, sizeof(event));
		event.Type = (unsigned char)EventClass::WALL_PLAN;
		event.ID = PlayerPtr->HeapID;
		event.Frame = Frame;
		event.IsExecuted = false;
		event.Data.WallPlan.Type = (short)type;
		event.Data.WallPlan.Mode = (unsigned char)mode;
		event.Data.WallPlan.From = from;
		event.Data.WallPlan.To = to;
		OutList.push_back(event);
	}


	// The stock click would refuse the cell: out of the proximity check, or the ground or what stands there refuses the wall.
	bool Stock_Refuses(BuildingTypeClass * type, Cell const & cell)
	{
		return(!Map.ProximityCheck || !Map[cell].Is_Clear_To_Build(type->Speed, type, PlayerPtr));
	}


	/*
	 * The shape the pointer gives now: a run or a box while a drag is out of its first cell, the
	 * ring while Ctrl is held with no button, or the pointer's cell as a run of one where the stock
	 * click would refuse it (the caller shows it only when the plan accepts the cell).
	 */
	bool Shape_Now(BuildingTypeClass * type, int & mode, Cell & from, Cell & to)
	{
		Cell here;
		if (!Mouse_Cell(here)) {
			return(false);
		}
		// A press still on its first cell shows what a release there would send.
		if (_Dragging && ::Keyboard->Down(KN_LMOUSE) && here != _Anchor) {
			from = _Anchor;
			if (Ctrl_Down()) {
				mode = BuildPlan::WALLPLAN_BOX;
				to = here;
			} else {
				int tx = 0;
				int ty = 0;
				WallCost::Snap_Straight(_Anchor.X, _Anchor.Y, here.X, here.Y, tx, ty);
				mode = BuildPlan::WALLPLAN_LINE;
				to = Cell((short)tx, (short)ty);
			}
			return(true);
		}
		if (Ctrl_Down()) {
			mode = BuildPlan::WALLPLAN_PERIMETER;
			from = here;
			to = here;
			return(true);
		}
		if (Stock_Refuses(type, here)) {
			mode = BuildPlan::WALLPLAN_LINE;
			from = here;
			to = here;
			return(true);
		}
		return(false);
	}


	bool Any_Ok(std::vector<PlanCell> const & cells)
	{
		return(std::any_of(cells.begin(), cells.end(), [](PlanCell const & item) { return(item.State == VERDICT_OK); }));
	}


	// The cells of the local player's plans sent and not yet run, for Plan_Cells.
	std::vector<Cell> const & Sent_Cells(void)
	{
		_SentCells.clear();
		for (SentCell const & sent : _Sent) {
			_SentCells.push_back(sent.Where);
		}
		return(_SentCells);
	}


	void Push_Mark(std::vector<BuildGridMark> & marks, Cell const & cell, int r, int g, int b, float fill, float edge, bool cross, int level)
	{
		BuildGridMark mark;
		mark.X = cell.X;
		mark.Y = cell.Y;
		mark.Red = (unsigned char)r;
		mark.Green = (unsigned char)g;
		mark.Blue = (unsigned char)b;
		mark.Cross = cross;
		mark.FillAlpha = fill;
		mark.EdgeAlpha = edge;
		mark.Level = level;
		marks.push_back(mark);
	}
}


bool BuildPlan::Is_Wall_Type(BuildingTypeClass const * type)
{
	if (type == NULL) {
		return(false);
	}
	return(type->IsFirestormWall || type->IsLaserFencePost || (type->ToOverlay != NULL && type->ToOverlay->IsWall));
}


bool BuildPlan::Is_Base_Structure(BuildingClass const * building)
{
	BuildingTypeClass const * type = building->Class;
	bool const wall_kind = Is_Wall_Type(type) || type->IsWall || type->IsGate || type->IsLaserFence;
	return(WallReach::Counts_As_Base(type->IsBase, type->CanBeOccupied, wall_kind, RuleGate::Walls_Not_Base()));
}


bool BuildPlan::Is_Build_Anchor_For(BuildingClass const * building, HouseClass const * house)
{
	if (building == NULL || building->Class == NULL || building->House == NULL || house == NULL) {
		return(false);
	}
	bool const same_house = (building->House == house);
	bool const is_base_struct = Is_Base_Structure(building);
	bool const mutual_ally = !same_house && house->Is_Ally(building->House) && building->House->Is_Ally(house);
	return(AllyBuild::Can_Build_Off_Structure(
		same_house,
		is_base_struct,
		Session.Type != GAME_NORMAL && Session.Options.BuildOffAlly,
		mutual_ally,
		building->Class->IsConstructionYard,
		building->Class->IsBase,
		building->Class->CanBeOccupied,
		AllyBuild::From_Raw(building->Class->EligibleForAllyBuilding)));
}


bool BuildPlan::Is_Near_Base(HouseClass const * house, BuildingTypeClass const * type, Cell const & cell)
{
	if (house == NULL || type == NULL) {
		return(false);
	}

	// A levelling pad may pave under the player's structures, so its own cells count too (paveplan.h).
	bool const inside_counts = type->ToTile != NULL && type->IsPaveLevels && RuleGate::Pavement_Levels();
	bool const walls_not_base = RuleGate::Walls_Not_Base();
	int const reach = std::clamp(type->Adjacent, -MAP_CELL_W, MAP_CELL_W) + 1;
	return(WallReach::Any_Cell_In_Reach(cell.X, cell.Y, type->Width(), type->Height(), reach, inside_counts, MAP_CELL_W, MAP_CELL_H,
		[house, type, walls_not_base](int x, int y) {
			Cell const around(x, y);
			if (!Map.Is_Valid(around)) {
				return(false);
			}
			CellClass const & cellref = Map[around];
			return(WallReach::Is_Source(type->IsWall, cellref.Owner == house->HeapID, Is_Base_Source(cellref, house), walls_not_base));
		}));
}


/// <summary>
/// The WALL_PLAN event: queues the cells of the plan that can take a wall for the house; with
/// WALLPLAN_CANCEL clears its queue; with WALLPLAN_HOLD, _RESUME or _CANCEL_TYPE holds, releases
/// or erases its unpaid jobs of the type. Refused outside the Definitive rules, for a computer
/// house, for a type that is not a wall type, and for a plan of a type the house cannot build now.
/// </summary>
void BuildPlan::Wall_Plan_Event(HouseClass * house, int type, int mode, Cell const & from, Cell const & to)
{
	if (house == NULL || !RuleGate::Smart_Walls() || !house->Is_Human_Player() || house->IsDefeated) {
		return;
	}
	int const heap = house->HeapID;
	int const base_mode = mode & WALLPLAN_MODE_MASK;
	if (mode < 0 || base_mode >= WALLPLAN_MODE_COUNT) {
		return;
	}
	if (base_mode == WALLPLAN_CANCEL) {
		_Jobs.erase(std::remove_if(_Jobs.begin(), _Jobs.end(), [heap](WallJob const & item) { return(item.House == heap); }), _Jobs.end());
		return;
	}
	BuildingTypeClass * btype = Type_At(type);
	if (!Is_Wall_Type(btype)) {
		return;
	}
	auto unpaid_of_type = [heap, type](WallJob const & item) { return(item.House == heap && item.Type == type && (item.Tries & WALLJOB_PAID) == 0); };
	if (base_mode == WALLPLAN_HOLD || base_mode == WALLPLAN_RESUME) {
		for (WallJob & job : _Jobs) {
			if (unpaid_of_type(job)) {
				job.Tries = (base_mode == WALLPLAN_HOLD) ? (job.Tries | WALLJOB_HOLD) : (job.Tries & ~WALLJOB_HOLD);
			}
		}
		return;
	}
	if (base_mode == WALLPLAN_CANCEL_TYPE) {
		_Jobs.erase(std::remove_if(_Jobs.begin(), _Jobs.end(), unpaid_of_type), _Jobs.end());
		return;
	}
	if (house->Can_Build(btype, false, false) != 1) {
		return;
	}

	// A new plan of a held type releases the hold first.
	for (WallJob & job : _Jobs) {
		if (unpaid_of_type(job)) {
			job.Tries &= ~WALLJOB_HOLD;
		}
	}

	std::vector<PlanCell> cells;
	Plan_Cells(house, btype, mode, from, to, cells);
	std::vector<char> lead;
	Plan_Lines(btype, cells, lead);
	int count = Queued_Count(house);

	// Only the sections the house can pay for, in plan order, after what is already queued.
	int const price = btype->Cost_Of(house);
	int affordable = WallCost::Affordable_Cells(house->Available_Money() - Queued_Credits(house), price, (int)cells.size());
	for (size_t index = 0; index < cells.size(); index++) {
		PlanCell const & item = cells[index];
		if (item.State != VERDICT_OK) {
			continue;
		}
		if (count >= WALLPLAN_MAX_JOBS || affordable <= 0) {
			break;
		}
		affordable--;
		_Jobs.push_back(WallJob{ heap, type, item.Where.X, item.Where.Y, lead[index] ? WALLJOB_LEAD : 0 });
		count++;
	}
}


/// <summary>
/// Reports whether a placement of the type at the cell should wait for units: the rule is on, the
/// house is human, the type is an ordinary structure, and its foundation is held only by the
/// house's own or allied mobile units.
/// </summary>
bool BuildPlan::Units_Block_Only(HouseClass const * house, BuildingTypeClass const * type, Cell const & cell)
{
	if (house == NULL || type == NULL || !RuleGate::Place_Over_Units() || !house->Is_Human_Player()) {
		return(false);
	}
	if (Is_Wall_Type(type) || type->ToTile != NULL || !type->PowersUpBuilding.empty() || type->IsGate || type->IsLaserFence) {
		return(false);
	}
	return(Footprint_State(house, type, cell) == 1);
}


void BuildPlan::Defer_Place(HouseClass * house, RTTIType rtti, BuildingTypeClass const * type, Cell const & cell)
{
	Forget_Deferred(house, rtti);
	DeferredPlace place;
	place.House = house->HeapID;
	place.Rtti = (int)rtti;
	place.Type = type->HeapID;
	place.X = cell.X;
	place.Y = cell.Y;
	place.Deadline = Frame + DEFER_FRAMES;
	place.NextNudge = Frame + DEFER_NUDGE_FRAMES;
	_Deferred.push_back(place);
	Move_Units_Off(house, type, cell);
}


/// <summary>
/// Drops the house's waiting placement for the factory the event RTTI names; a new placement
/// order from the same factory replaces it.
/// </summary>
void BuildPlan::Forget_Deferred(HouseClass const * house, RTTIType rtti)
{
	if (house == NULL) {
		return;
	}
	int const heap = house->HeapID;
	_Deferred.erase(std::remove_if(_Deferred.begin(), _Deferred.end(), [heap, rtti](DeferredPlace const & item) {
		return(item.House == heap && item.Rtti == (int)rtti);
	}), _Deferred.end());
}


void BuildPlan::AI(void)
{
	if (!_Jobs.empty()) {
		Wall_AI();
	}
	if (!_Deferred.empty()) {
		Defer_AI();
	}
}


void BuildPlan::Clear(void)
{
	_Jobs.clear();
	_NextBuild.clear();
	_Deferred.clear();
	_Dragging = false;
	_Preview.clear();
	_PreviewType = NULL;
	_PreviewShown = false;
	_Sent.clear();
	_Planned = false;
	_PlannedFor = NULL;
	_SaidNoCash = false;
	_SaidDropFrame = -100000;
	_CameoPeak.clear();
	_HoldSent = NULL;
	WallRise::Clear();
}


void BuildPlan::Serialize(SaveStreamClass & stream)
{
	stream.Serialize(_Jobs);
	stream.Serialize(_NextBuild);
	stream.Serialize(_Deferred);
}


bool BuildPlan::Is_Active(void)
{
	if (!_Jobs.empty() || !_Deferred.empty()) {
		return(true);
	}
	for (int next : _NextBuild) {
		if (next > Frame) {
			return(true);
		}
	}
	return(false);
}


unsigned BuildPlan::CRC(void)
{
	unsigned crc = 0;
	for (WallJob const & job : _Jobs) {
		Add_CRC(&crc, (unsigned)job.House);
		Add_CRC(&crc, (unsigned)job.Type);
		Add_CRC(&crc, ((unsigned)(unsigned short)job.X << 16) | (unsigned short)job.Y);
		Add_CRC(&crc, (unsigned)job.Tries);
	}
	for (int next : _NextBuild) {
		Add_CRC(&crc, (unsigned)next);
	}
	for (DeferredPlace const & place : _Deferred) {
		Add_CRC(&crc, (unsigned)place.House);
		Add_CRC(&crc, (unsigned)place.Rtti);
		Add_CRC(&crc, (unsigned)place.Type);
		Add_CRC(&crc, ((unsigned)(unsigned short)place.X << 16) | (unsigned short)place.Y);
		Add_CRC(&crc, (unsigned)place.Deadline);
		Add_CRC(&crc, (unsigned)place.NextNudge);
	}
	return(crc);
}


/// <summary>
/// Reports whether the placement cursor should show the cell as held by units that will move off
/// for the local player (the amber footprint cell). Render only.
/// </summary>
bool BuildPlan::Cell_Waits_For_Units(CellClass const & cell, BuildingTypeClass const * type)
{
	if (PlayerPtr == NULL || type == NULL || !RuleGate::Place_Over_Units() || !PlayerPtr->Is_Human_Player()) {
		return(false);
	}
	if (Is_Wall_Type(type) || type->ToTile != NULL || !type->PowersUpBuilding.empty() || type->IsGate || type->IsLaserFence) {
		return(false);
	}
	return(Units_Only(cell, PlayerPtr, type, true));
}


void BuildPlan::Mouse_Press(Cell const & cell)
{
	_Dragging = false;
	_CtrlAtPress = false;
	if (Wall_Cursor_Type() != NULL) {
		Cell here;
		_Dragging = true;
		_Anchor = Mouse_Cell(here) ? here : cell;
		_CtrlAtPress = Ctrl_Down();
	}
}


/// <summary>
/// Offered the left release of a placement click while a wall type is carried under the
/// Definitive rules. A drag sends a run (a box with Ctrl), Ctrl held at the press and the release
/// sends the ring, and a click the stock placement would refuse but a plan would take sends a
/// plan of that cell; each returns true and leaves the wall on the cursor. A release off the map
/// view, or on the pressed cell with Ctrl down only at the release, sends nothing and returns
/// true. Anything else returns false: the stock click. The cell
/// is read from the pointer as the preview reads it, so the plan sent is the plan shown.
/// </summary>
bool BuildPlan::Mouse_Release(Cell const &)
{
	bool const dragged = _Dragging;
	bool const ctrl_at_press = _CtrlAtPress;
	_Dragging = false;
	_CtrlAtPress = false;
	BuildingTypeClass * type = Wall_Cursor_Type();
	if (type == NULL) {
		return(false);
	}
	Cell here;
	if (!Mouse_Cell(here)) {
		return(true);
	}

	bool const ctrl = Ctrl_Down();
	int mode = WALLPLAN_LINE;
	Cell from = here;
	Cell to = here;
	bool single = false;
	if (dragged && here != _Anchor) {
		from = _Anchor;
		if (ctrl) {
			mode = WALLPLAN_BOX;
		} else {
			int tx = 0;
			int ty = 0;
			WallCost::Snap_Straight(_Anchor.X, _Anchor.Y, here.X, here.Y, tx, ty);
			to = Cell((short)tx, (short)ty);
		}
	} else if (dragged && ctrl_at_press && ctrl) {
		mode = WALLPLAN_PERIMETER;
	} else if (ctrl) {
		// The ring is on screen while Ctrl is held, so a click that did not start with Ctrl places nothing under it.
		return(true);
	} else if (Stock_Refuses(type, here)) {
		single = true;
	} else {
		return(false);
	}

	std::vector<PlanCell> cells;
	Plan_Cells(PlayerPtr, type, mode, from, to, cells, &Sent_Cells());
	if (!Any_Ok(cells)) {
		if (single) {
			return(false);
		}
		Speak(VOX_DEPLOY);
		return(true);
	}
	Send_Wall_Plan(type->HeapID, mode, from, to);
	for (PlanCell const & item : cells) {
		if (item.State == VERDICT_OK) {
			_Sent.push_back(SentCell{ item.Where, type->HeapID, Frame });
		}
	}
	_Planned = true;
	_PlannedFor = Map.PendingObjectPtr;
	return(true);
}


bool BuildPlan::Is_Dragging(void)
{
	return(_Dragging && Wall_Cursor_Type() != NULL);
}


/// <summary>
/// Drops a wall drag in progress (a right click while the left button is down) and returns true;
/// the wall stays on the cursor. False when there is no such drag.
/// </summary>
bool BuildPlan::Cancel_Drag(void)
{
	if (_Dragging && Wall_Cursor_Type() != NULL && ::Keyboard->Down(KN_LMOUSE)) {
		_Dragging = false;
		_CtrlAtPress = false;
		return(true);
	}
	return(false);
}


void BuildPlan::Abort_Drag(void)
{
	_Dragging = false;
	_CtrlAtPress = false;
}


/// <summary>
/// Called as a right click puts the cursor away. When the carried wall planned something since it
/// was picked up and the factory holds no queued copy of the type, sends the stock ABANDON for it,
/// so its price comes back and the cameo is free to show the plan.
/// </summary>
void BuildPlan::Cursor_Put_Away(void)
{
	BuildingTypeClass * type = Wall_Cursor_Type();
	if (type != NULL && _Planned && _PlannedFor != NULL && Map.PendingObjectPtr == _PlannedFor) {
		FactoryClass * factory = PlayerPtr->Fetch_Factory(RTTI_BUILDINGTYPE, type->HeapID);
		if (factory != NULL && factory->Has_Completed() && factory->Get_Object() == _PlannedFor && !factory->Is_Queued(type)) {
			OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::ABANDON, RTTI_BUILDINGTYPE, type->HeapID));
		}
	}
	_Planned = false;
	_PlannedFor = NULL;
}


void BuildPlan::Place_Sent(void)
{
	_Planned = false;
	_PlannedFor = NULL;
}


bool BuildPlan::Run_Shown(void)
{
	return(_PreviewShown);
}


/// <summary>
/// What the local player's cameo of the wall type shows for its plan: the unpaid lines, the clock
/// stage (0 to 53, one sweep over the whole plan) and whether it is held. False when the player
/// has no unpaid job of the type or may not plan. Render only.
/// </summary>
bool BuildPlan::Cameo_State(BuildingTypeClass const * type, int & lines, int & stage, bool & hold)
{
	lines = 0;
	stage = 0;
	hold = false;
	if (type == NULL || !RuleGate::Smart_Walls() || !Local_Player_May_Plan()) {
		return(false);
	}
	int const heap = PlayerPtr->HeapID;
	int const id = type->HeapID;
	int unpaid = 0;
	int leads = 0;
	for (WallJob const & job : _Jobs) {
		if (job.House != heap || job.Type != id || (job.Tries & WALLJOB_PAID) != 0) {
			continue;
		}
		unpaid++;
		leads += (job.Tries & WALLJOB_LEAD) ? 1 : 0;
		hold = hold || (job.Tries & WALLJOB_HOLD) != 0;
	}
	if (unpaid == 0) {
		_CameoPeak.erase(id);
		if (_HoldSent == type) {
			_HoldSent = NULL;
		}
		return(false);
	}
	int const length = Line_Length(type);
	lines = leads > 0 ? leads : (unpaid + length - 1) / length;

	int & peak = _CameoPeak[id];
	peak = std::max(peak, lines);
	stage = WallCost::Plan_Stage(lines, peak);
	return(true);
}


/// <summary>
/// A press on the wall type's cameo when the factory holds no copy of the type. Right: holds the
/// plan, or cancels it when held. Left: resumes a held plan. Returns true when it took the press.
/// </summary>
bool BuildPlan::Cameo_Click(BuildingTypeClass const * type, bool right)
{
	int lines = 0;
	int stage = 0;
	bool hold = false;
	if (!Cameo_State(type, lines, stage, hold)) {
		return(false);
	}
	// A HOLD still on its way counts as held, so two quick right clicks hold and then cancel.
	if (_HoldSent != NULL && ((_HoldSent == type && hold) || Frame < _HoldSentFrame || Frame - _HoldSentFrame >= HOLD_SENT_FRAMES)) {
		_HoldSent = NULL;
	}
	bool const held = hold || _HoldSent == type;
	if (right) {
		if (!held) {
			Send_Wall_Plan(type->HeapID, WALLPLAN_HOLD, Cell(0, 0), Cell(0, 0));
			Speak(VOX_SUSPENDED);
			_HoldSent = type;
			_HoldSentFrame = Frame;
		} else {
			Send_Wall_Plan(type->HeapID, WALLPLAN_CANCEL_TYPE, Cell(0, 0), Cell(0, 0));
			Speak(VOX_CANCELED);
			_HoldSent = NULL;
		}
		return(true);
	}
	if (held) {
		Send_Wall_Plan(type->HeapID, WALLPLAN_RESUME, Cell(0, 0), Cell(0, 0));
		_HoldSent = NULL;
		return(true);
	}
	return(false);
}


/// <summary>
/// A number that changes whenever what the local player's wall cameos show for the plans
/// changes, so the old sidebar knows to redraw. Render only.
/// </summary>
unsigned BuildPlan::Cameo_Key(void)
{
	if (!RuleGate::Smart_Walls() || !Local_Player_May_Plan()) {
		return(0);
	}
	unsigned key = 2166136261u;
	auto add = [&key](unsigned value) { key = (key ^ value) * 16777619u; };
	int const heap = PlayerPtr->HeapID;
	for (WallJob const & job : _Jobs) {
		if (job.House == heap && (job.Tries & WALLJOB_PAID) == 0) {
			add((unsigned)job.Type);
			add((unsigned)(job.Tries & (WALLJOB_LEAD | WALLJOB_HOLD)));
		}
	}
	// The plan clock (Cameo_State) moves only when the unpaid jobs above change.
	return(key);
}


/// <summary>
/// Draws the planning marks on the ground, under the objects: the player's queued walls (the line
/// worked next stronger) and the plans it sent that have not run yet, its structures waiting for
/// units to move. Works out the wall cursor's shape for the frame (Draw_Cursor draws it). Render
/// only.
/// </summary>
void BuildPlan::Draw_Ground(Surface & composite)
{
	_PreviewShown = false;
	if (PlayerPtr == NULL || Debug_Map || !ScenarioActive) {
		return;
	}
	std::vector<BuildGridMark> marks;
	int const heap = PlayerPtr->HeapID;

	_Sent.erase(std::remove_if(_Sent.begin(), _Sent.end(), [](SentCell const & sent) {
		if (Frame - sent.Frame >= SENT_FRAMES || Frame < sent.Frame || !Map.In_Radar(sent.Where) || Is_Queued(PlayerPtr, sent.Where)) {
			return(true);
		}
		CellClass const & cellref = Map[sent.Where];
		return((cellref.Overlay != OVERLAY_NONE && OverlayTypes[cellref.Overlay]->IsWall) || cellref.Cell_Building() != NULL);
	}), _Sent.end());

	std::vector<size_t> front;
	Front_Line(heap, front);
	for (size_t at = 0; at < _Jobs.size(); at++) {
		WallJob const & job = _Jobs[at];
		if (job.House != heap) {
			continue;
		}
		bool const next = std::find(front.begin(), front.end(), at) != front.end();
		Push_Mark(marks, Cell(job.X, job.Y), 206, 255, 218, next ? 0.22f : 0.08f, next ? 0.90f : 0.45f, false, -1);
	}
	for (SentCell const & sent : _Sent) {
		Push_Mark(marks, sent.Where, 206, 255, 218, 0.08f, 0.45f, false, -1);
	}

	for (DeferredPlace const & place : _Deferred) {
		BuildingTypeClass const * type = Type_At(place.Type);
		if (place.House != PlayerPtr->HeapID || type == NULL) {
			continue;
		}
		Cell const * occupy = type->Occupy_List(true);
		for (; occupy != NULL && *occupy != REFRESH_EOL; occupy++) {
			Push_Mark(marks, Cell(place.X, place.Y) + *occupy, 255, 176, 40, 0.20f, 0.80f, false, -1);
		}
	}

	BuildingTypeClass * type = Wall_Cursor_Type();
	if (type == NULL) {
		_Planned = false;
		_PlannedFor = NULL;
	}
	int mode = -1;
	Cell from;
	Cell to;
	if (type != NULL && Shape_Now(type, mode, from, to)) {
		if (mode == WALLPLAN_PERIMETER) {
			if (_PreviewType != type || _ShownMode != mode || _PreviewCell != from || Frame - _PreviewFrame >= PERIMETER_REFRESH_FRAMES || Frame < _PreviewFrame) {
				Plan_Cells(PlayerPtr, type, mode, from, to, _Preview, &Sent_Cells());
				_PreviewType = type;
				_PreviewCell = from;
				_PreviewFrame = Frame;
			}
		} else {
			Plan_Cells(PlayerPtr, type, mode, from, to, _Preview, &Sent_Cells());
			_PreviewType = NULL;
		}
		_ShownMode = mode;

		// The pointer's cell alone is shown only where a plan would take it; else the stock cursor says no.
		_PreviewShown = (mode != WALLPLAN_LINE || from != to) || Any_Ok(_Preview);
	} else {
		_ShownMode = -1;
	}

	if (!marks.empty()) {
		BuildGrid_Draw_Marks(composite, marks.data(), (int)marks.size());
	}
}


/// <summary>
/// Draws the wall cursor's shape as the placement cursor's own cells, over the objects, with one
/// short label: the walls a plan queues and their price. Interface. Render only.
/// </summary>
void BuildPlan::Draw_Cursor(Surface & composite)
{
	if (!_PreviewShown || PlayerPtr == NULL || MouseCursor == NULL || Debug_Map) {
		return;
	}
	BuildingTypeClass * type = Wall_Cursor_Type();
	Point2D const mouse = MouseCursor->Get_Mouse_Point();
	if (type == NULL || !Tactical_Screen_Rect().Is_Point_Within(mouse)) {
		return;
	}

	// Sections are paid in plan order: those the credits do not reach are shown red and are not laid.
	int const price = type->Cost_Of(PlayerPtr);
	int wanted = 0;
	for (PlanCell const & item : _Preview) {
		wanted += (item.State == VERDICT_OK) ? 1 : 0;
	}
	int paid = WallCost::Affordable_Cells(PlayerPtr->Available_Money() - Queued_Credits(PlayerPtr), price, wanted);

	std::vector<BuildGridRunCell> run;
	run.reserve(_Preview.size());
	int ok = 0;
	for (PlanCell const & item : _Preview) {
		if (item.State == VERDICT_TAKEN) {
			continue;
		}
		bool valid = (item.State == VERDICT_OK);

		// The ring leaves out ground that refuses a wall: the player did not draw it there.
		if (!valid && _ShownMode == WALLPLAN_PERIMETER && Wall_Cell_Verdict(PlayerPtr, type, item.Where) != VERDICT_OK) {
			continue;
		}
		if (valid) {
			ok++;
			if (paid > 0) {
				paid--;
			} else {
				valid = false;
			}
		}
		run.push_back(BuildGridRunCell{ item.Where.X, item.Where.Y, valid });
	}
	if (!run.empty()) {
		BuildGrid_Draw_Run(composite, run.data(), (int)run.size());
	}
	if (ok == 0) {
		return;
	}

	char const * noun = type->IsLaserFencePost ? (ok == 1 ? "post" : "posts") : (ok == 1 ? "wall" : "walls");
	char text[96];
	int const total = ok * price;
	int const shortfall = total - (PlayerPtr->Available_Money() - Queued_Credits(PlayerPtr));
	if (shortfall > 0) {
		std::snprintf(text, sizeof(text), "%d %s  $%d  need $%d more", ok, noun, total, shortfall);
	} else {
		std::snprintf(text, sizeof(text), "%d %s  $%d", ok, noun, total);
	}

	VideoUiScope scope;
	Point2D const at = Observer_Zoom_Screen_To_View(mouse);	// The label beside the cursor in the drawn view.
	if (Hud_Label(text, at.X + 28, at.Y + 24)) {
		return;
	}
	int const x = at.X - TacticalRect.X + 28;
	int const y = at.Y - TacticalRect.Y + 24;
	Video_Ui_Scope_Rect(TacticalRect.X + x - 4, TacticalRect.Y + y - 4, 340, 24);
	Fancy_Text_Print("%s", composite, TacticalRect, Point2D(x, y), Fetch_Scheme_By_Name("LightGrey"), TBLACK, TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW), text);
}
