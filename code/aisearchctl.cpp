/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "aichatterctl.h"

#include "aisearchctl.h"

#include "_map.h"
#include "_rules.h"
#include "aibase.h"
#include "aifix.h"
#include "aiknowctl.h"	// know-2430
#include "airctype.h"
#include "ailog.h"
#include "aimemory.h"
#include "aipersonality.h"	// styles-2432: the re-check rhythm per style and level
#include "aitacticsctl.h"
#include "aitarget.h"
#include "aivision.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "foot.h"
#include "globals.h"
#include "halfcliff.h"
#include "house.h"
#include "houstype.h"
#include "isotype.h"
#include "map.h"
#include "narrowhigh.h"
#include "overtype.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "sun.h"
#include "techno.h"
#include "team.h"
#include "teamtype.h"
#include "techtype.h"
#include "wallsight.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace
{
	bool Is_Rail_Only_Cell(Cell const & cell)
	{
		if (!Map.In_Radar(cell)) {
			return(false);
		}
		CellClass const & c = Map[cell];
		int const further = IsometricTileTypeClass::Further_Set(c.ITType);
		NarrowHigh::SpanStruct span;
		bool const narrow_rail_span = NarrowHigh::Span_From(c, span) && span.IsRail;
		return(AIBase::Is_Rail_Only_Endpoint(
			c.Land_Type() == LAND_RAILROAD,
			c.Is_Overlay_Elevated_Rail(),
			c.Is_Overlay_Rail_Bridge(),
			HalfCliff::Is_ElevRail_Tunnel(further) || c.Is_Tile_Rail_Tunnel(),
			further == HalfCliff::FURTHER_STONE_RAIL_TUNNELS || further == HalfCliff::FURTHER_LIT_RAIL_TUNNELS,
			NarrowHigh::Is_Rail_Deck(c),
			narrow_rail_span,
			c.Is_Tile_Train_Bridge()));
	}

	bool Is_Rail_Only_Connection(ZoneConnectionClass const & conn)
	{
		bool const from_rail = Is_Rail_Only_Cell(conn.From);
		bool const to_rail = Is_Rail_Only_Cell(conn.To);
		bool deck_rail = false;
		if (!from_rail && !to_rail && conn.Type == 0) {
			int const dx = conn.To.X - conn.From.X;
			int const dy = conn.To.Y - conn.From.Y;
			if ((dx == 0 && std::abs(dy) >= 2) || (dy == 0 && std::abs(dx) >= 2)) {
				Cell const deck(
					(short)(conn.From.X + (dx > 0 ? 1 : (dx < 0 ? -1 : 0))),
					(short)(conn.From.Y + (dy > 0 ? 1 : (dy < 0 ? -1 : 0))));
				if (Map.In_Radar(deck)) {
					CellClass const & dc = Map[deck];
					deck_rail = NarrowHigh::Is_Rail_Deck(dc) || dc.Is_Overlay_Rail_Bridge() || dc.Is_Overlay_Elevated_Rail();
				}
			}
		}
		return(AIBase::Is_Rail_Only_Crossing(from_rail, to_rail, deck_rail));
	}

	/// Elevated-rail-safe movement zone lookup for ground units (mirrors aiarmyctl / ailearnctl / aiscoutctl).
	int Foot_Movement_Zone(FootClass const * foot)
	{
		if (foot == NULL || foot->TClass == NULL) {
			return(-1);
		}
		bool const is_train = foot->TClass->IsTrain;
		bool const water_only = foot->Uses_Water_Surface_Only();
		Cell const dest = foot->Destination_Coord().As_Cell();
		if (Map.In_Radar(dest)) {
			bool const dest_bridge = foot->Is_Moving_Onto_Bridge()
				&& AIBase::Is_Walkable_Bridge_For(Map[dest].IsUnderBridge, Map[dest].Is_Overlay_Elevated_Rail(), is_train, water_only);
			int const zone = Map.Get_Cell_Zone(dest, foot->TClass->MZone, dest_bridge);
			if (zone >= 0) {
				return(zone);
			}
		}
		Cell const here = foot->Center_Coord().As_Cell();
		if (!Map.In_Radar(here)) {
			return(-1);
		}
		bool const here_bridge = foot->IsOnBridge
			&& AIBase::Is_Walkable_Bridge_For(Map[here].IsUnderBridge, Map[here].Is_Overlay_Elevated_Rail(), is_train, water_only);
		return(Map.Get_Cell_Zone(here, foot->TClass->MZone, here_bridge));
	}

	// The cloak frame at this match's build speed (aisearch.h Cloak_Frame), whole thousandths of the rules' build speed.
	int Cloak_Frame_Now(void)
	{
		return(AISearch::Cloak_Frame(Rule->AISearch.CloakFrame, Rule->BuildSpeedPermille, Rule->AISearch.CloakSpeed));
	}

	using namespace AISearch;

	constexpr int SLOTS = AIVision::HOUSE_SLOTS;

	// A building that dies with a mark this fresh died in the house's sight (the vision pass runs every 6 frames).
	constexpr int SEEN_DYING_FRAMES = 12;

	// How often (frames) a house checks whether its found bases still have buildings it knows.
	constexpr int BASE_CHECK_PERIOD = 90;

	Record Records[SLOTS];
	bool Dirty[SLOTS];
	uint32_t Digests[SLOTS];
	// The summary's counts (output only, never read by a decision, not saved).
	int Counts[SLOTS][AISearchControl::COUNT_MAX];

	// Looks gathered during a vision pass, per start index.
	struct PendingLook
	{
		bool Covered = false;
		bool Clear = false;
		int Settles = 0;		// NEED_ bits the looks of this pass settled
		int Leaves = 0;			// NEED_ bits they left
		bool WallScanned = false;
		bool Wall = false;
		int WallX = 0;
		int WallY = 0;
	};
	PendingLook Pending[MAX_STARTS];
	int PendingSlot = -1;

	// Ground travel between the map's declared starts, shared by every house (the preview shows the map's shape),
	// filled one start per frame and copied into each record when its search starts.
	std::array<std::array<int, MAX_STARTS>, MAX_STARTS> Table;
	unsigned TableDone = 0;
	unsigned TableDeclared = 0;
	bool TableKnown = false;
	int TableFrame = -1;
	std::vector<int> ZoneMemo;
	std::vector<unsigned char> WalkGround;	// The heights the walk of a row goes over.

	uint32_t Allied_Start_Claims(HouseClass const * house, int slot, int does)
	{
		uint32_t mask = 0;
		if (!Rule->Tactics.SearchFields) {
			return(0);
		}
		for (int other_slot = 0; other_slot < SLOTS && other_slot < Houses.Count(); other_slot++) {
			if (other_slot == slot) {
				continue;
			}
			HouseClass const * ally = Houses[other_slot];
			if (ally == NULL || ally->IsDefeated || !house->Is_Ally(ally) || !ally->Is_Ally(house)
				|| !AISearchControl::Runs(ally) || !Records[other_slot].Started) {
				continue;
			}
			Record const & other = Records[other_slot];
			for (Scout const & sc : other.Scouts) {
				if (sc.Kind == SCOUT_DEDICATED && sc.Back < 0 && sc.Does == does && sc.Target >= 0 && sc.Target < 32
					&& Frame - sc.Sent < Rule->AISearch.ScoutClaimFrames) {
					mask |= (1u << sc.Target);
				}
			}
			for (Start const & st : other.Starts) {
				if (st.Spot >= 0 && st.Spot < 32 && (st.State == START_EMPTY || st.State == START_TAKEN)) {
					mask |= (1u << st.Spot);
				}
			}
		}
		return(mask);
	}

	int Slot_Of(HouseClass const * house)
	{
		return(house != NULL ? (int)house->HeapID : -1);
	}

	Record & Edit(int slot)
	{
		Dirty[slot] = true;
		return(Records[slot]);
	}

	// The search learned something at this frame (a start changed, a base was found): the scout back-off resets.
	void News(int slot, bool learned)
	{
		if (learned) {
			Edit(slot).News = Frame;
		}
	}

	char const * House_Name(int slot)
	{
		return((slot >= 0 && slot < Houses.Count()) ? (char const *)Houses[slot]->IniName : "none");
	}

	char const * Object_Name(TechnoClass const * object)
	{
		return((object != NULL && object->Class_Of() != NULL) ? object->Class_Of()->Name() : "?");
	}

	void Log_Start(HouseClass const * house, Start const & start, int was, char const * by)
	{
		AI_Log(house, "START spot=%d state=%s was=%s by=%s at=%d,%d owner=%s need=%d", start.Spot, State_Name(start.State),
			State_Name(was), by, start.X, start.Y, start.Owner >= 0 ? House_Name(start.Owner) : "none", start.Need);
	}

	void Log_Changes(HouseClass const * house, Record const & record, unsigned changed, int const * was, char const * by)
	{
		for (size_t index = 0; index < record.Starts.size(); index++) {
			if ((changed >> index) & 1u) {
				Log_Start(house, record.Starts[index], was[index], by);
			}
		}
	}

	void Snapshot(Record const & record, int * was)
	{
		for (size_t index = 0; index < record.Starts.size() && index < MAX_STARTS; index++) {
			was[index] = record.Starts[index].State;
		}
	}

	/*
	 * A scout of the house in slot died at cell, its entry already taken off the list: the starts near it are
	 * probably taken, and a dedicated scout still out counts as lost (back-off and means). Every death is counted
	 * once: by the deletion of the object, or earlier by the scout control when the dying unit left its team (when
	 * the entry is already gone, the deletion finds nothing). when says which of the two counted it.
	 */
	void Scout_Died(int slot, Scout const & scout, Cell const & cell, int sight, char const * when)
	{
		HouseClass const * house = Houses[slot];
		Record const & record = Records[slot];
		Record & edit = Edit(slot);
		int was[MAX_STARTS];
		Snapshot(record, was);
		unsigned const changed = Note_Probable(edit, cell.X, cell.Y, Rule->AISearch.StartReach, Frame);
		News(slot, changed != 0);
		AIKnowControl::Note_Scout_Died(house, cell.X, cell.Y, scout.ID);	// know-2430: the death joins the sightings list.
		if (scout.Kind == SCOUT_DEDICATED && scout.Back < 0) {
			bool const news = Loss_Is_News(record, scout, cell.X, cell.Y, sight);
			int const wait = Note_Dedicated_Loss(edit, scout, cell.X, cell.Y, Frame, LOSS_DIED, news, Rule->AISearch.ScoutBackoff1,
				Rule->AISearch.ScoutBackoff2, Rule->AISearch.ScoutBackoff3, Rule->AISearch.ScoutLossesForMeans);
			AI_Log(house, "SCOUTLOST id=%d at=%d,%d target=%d role=%d kind=died dedicated=1 news=%d wait=%d backoff=%d means=%d lost=%d when=%s",
				scout.ID, cell.X, cell.Y, scout.Target, scout.Role, news ? 1 : 0, wait, record.Backoff, record.Means, record.Lost, when);
		} else if (scout.Kind == SCOUT_DEDICATED) {
			// Hit, turning back and then killed: the loss was counted when it turned back.
			AI_Log(house, "SCOUTLOST id=%d at=%d,%d target=%d role=%d kind=died_turning_back dedicated=1 when=%s", scout.ID, cell.X, cell.Y,
				scout.Target, scout.Role, when);
		} else {
			Note_Loss(edit, cell.X, cell.Y, Frame, LOSS_DIED);
			AI_Log(house, "SCOUTLOST id=%d at=%d,%d target=%d role=%d kind=died dedicated=0 when=%s", scout.ID,
				cell.X, cell.Y, scout.Target, scout.Role, when);
		}
		Log_Changes(house, record, changed, was, "scout_died");
	}

	int Zone_At(int x, int y)
	{
		int const side = Map.Cell_Extent();
		if (x < 0 || y < 0 || x >= side || y >= side) {
			return(-1);
		}
		size_t const at = (size_t)y * side + x;
		if (ZoneMemo[at] == INT_MIN) {
			Cell const cell(x, y);
			ZoneMemo[at] = Map.In_Radar(cell) ? Map.Get_Cell_Zone(cell, MZONE_NORMAL, false) : -1;
		}
		return(ZoneMemo[at]);
	}

	// Fills one row of the travel table per frame; true once every declared start has its row.
	bool Fill_Table(void)
	{
		if (!TableKnown) {
			TableDeclared = 0;
			for (int spot = 0; spot < MAX_STARTS; spot++) {
				if (Scen->Is_Valid_Waypoint((WAYPOINT)spot)) {
					TableDeclared |= 1u << spot;
				}
				for (int other = 0; other < MAX_STARTS; other++) {
					Table[spot][other] = -1;
				}
			}
			TableDone = 0;
			TableKnown = true;
		}
		if ((TableDone & TableDeclared) == TableDeclared) {
			return(true);
		}
		if (TableFrame == Frame) {
			return(false);
		}
		TableFrame = Frame;
		int spot = 0;
		while (spot < MAX_STARTS && (((TableDeclared >> spot) & 1u) == 0 || ((TableDone >> spot) & 1u) != 0)) {
			spot++;
		}
		if (spot >= MAX_STARTS) {
			return(true);
		}
		int const side = Map.Cell_Extent();
		if (ZoneMemo.size() != (size_t)side * side) {
			ZoneMemo.assign((size_t)side * side, INT_MIN);
		}
		Cell const from = Scen->Get_Waypoint_Cell((WAYPOINT)spot);
		int const zone = Zone_At(from.X, from.Y);
		if (zone > 0) {
			int const stride = side + 2;
			WalkGround.assign((size_t)stride * stride, NO_GROUND);
			for (int y = 0; y < side; y++) {
				for (int x = 0; x < side; x++) {
					if (Zone_At(x, y) == zone) {
						WalkGround[(size_t)(y + 1) * stride + x + 1] = Ground_Level(Map[Cell(x, y)].Height);
					}
				}
			}
			std::vector<int> spots;
			std::vector<int> cells;
			for (int other = 0; other < MAX_STARTS; other++) {
				if ((TableDeclared >> other) & 1u) {
					Cell const to = Scen->Get_Waypoint_Cell((WAYPOINT)other);
					if (to.X >= 0 && to.Y >= 0 && to.X < side && to.Y < side) {
						spots.push_back(other);
						cells.push_back((to.Y + 1) * stride + to.X + 1);
					}
				}
			}
			std::vector<int> steps;
			Travel_Steps(stride, WalkGround, (from.Y + 1) * stride + from.X + 1, cells, steps);
			for (size_t index = 0; index < spots.size(); index++) {
				Table[spot][spots[index]] = steps[index];
			}
		}
		Table[spot][spot] = 0;
		TableDone |= 1u << spot;
		return((TableDone & TableDeclared) == TableDeclared);
	}

	// The start the seat of an enemy fixed in the match setup and holds, or -1.
	int Fixed_Start(HouseClass const * house)
	{
		if (Session.Type == GAME_NORMAL || Frame > 0) {
			return(-1);
		}
		auto check = [house](DynamicVectorClass<NodeNameType *> const & seats) {
			for (int index = 0; index < seats.Count(); index++) {
				if (seats[index] != NULL && seats[index]->Player.ID == house->HeapID && seats[index]->Player.SpawnChoice >= 0
					&& seats[index]->Player.SpawnChoice == house->SpawnWaypoint) {
					return(house->SpawnWaypoint);
				}
			}
			return(-1);
		};
		int const human = check(Session.Players);
		return(human >= 0 ? human : check(Session.Computers));
	}

	bool Is_Enemy(HouseClass const * house, HouseClass const * other)
	{
		return(other != NULL && other != house && !house->Is_Ally(other) && !other->IsObserver
			&& !other->Class->IsMultiplayPassive);
	}

	// A team's key in the claims: teams carry no object ID, so the frame it was made and its type (a house makes at most
	// one team per frame); both are saved with the team. Unsigned, so a long match wraps instead of overflowing; keys are
	// only compared for equality.
	int Team_Key(TeamClass const * team)
	{
		uint32_t const key = (uint32_t)team->CreationFrame * 1024u + (uint32_t)(team->Class != NULL ? (team->Class->HeapID & 1023) : 0);
		return((int)key);
	}

	/*
	 * May the house own a stealth generator, as far as the match setup shows? A computer seat that left its side to
	 * chance (Player.House -1) may; any other seat's side is shown in the setup: it may when a stealth generator is
	 * a building of that side. A house no seat names counts as may.
	 */
	bool May_Cloak(HouseClass const * other)
	{
		if (Session.Type == GAME_NORMAL || Frame > 0) {
			return(true);
		}
		bool random = true;
		bool named = false;
		auto check = [&](DynamicVectorClass<NodeNameType *> const & seats, bool computer) {
			for (int index = 0; index < seats.Count(); index++) {
				if (seats[index] != NULL && seats[index]->Player.ID == (int)other->HeapID) {
					named = true;
					random = computer && seats[index]->Player.House < 0;
				}
			}
		};
		check(Session.Players, false);
		check(Session.Computers, true);
		if (!named || random) {
			return(true);
		}
		for (int index = 0; index < BuildingTypes.Count(); index++) {
			BuildingTypeClass const * type = BuildingTypes[index];
			if (type != NULL && type->IsCloakGenerator && other->ActLike >= 0 && other->ActLike < 32 && ((type->Get_Ownable() >> other->ActLike) & 1) != 0) {
				return(true);
			}
		}
		return(false);
	}

	void Start_Search(HouseClass * house, int slot)
	{
		Record & record = Edit(slot);
		record = Record();
		record.Started = true;
		record.Home = house->SpawnWaypoint;
		Cell home(0, 0);
		if (house->SpawnWaypoint >= 0 && Scen->Is_Valid_Waypoint((WAYPOINT)house->SpawnWaypoint)) {
			home = Scen->Get_Waypoint_Cell((WAYPOINT)house->SpawnWaypoint);
		} else if (house->Center != COORD_NONE) {
			home = house->Center.As_Cell();
			record.Home = -1;
		}
		record.HomeX = home.X;
		record.HomeY = home.Y;
		record.Begun = Frame;

		unsigned allied = 0;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * other = Houses[index];
			if (other == NULL || other == house) {
				continue;
			}
			if (house->Is_Ally(other) && other->SpawnWaypoint >= 0 && other->SpawnWaypoint < MAX_STARTS) {
				allied |= 1u << other->SpawnWaypoint;
			}
			if (Is_Enemy(house, other) && !other->IsDefeated) {
				record.Enemies++;
				record.CloakPossible = record.CloakPossible || May_Cloak(other);
			}
		}
		unsigned const mask = AITarget::Possible_Start_Mask(TableDeclared, record.Home, allied);
		for (int spot = 0; spot < MAX_STARTS; spot++) {
			if ((mask >> spot) & 1u) {
				Start start;
				start.Spot = spot;
				Cell const cell = Scen->Get_Waypoint_Cell((WAYPOINT)spot);
				start.X = cell.X;
				start.Y = cell.Y;
				record.Starts.push_back(start);
			}
		}
		for (int a = 0; a < MAX_STARTS; a++) {
			for (int b = 0; b < MAX_STARTS; b++) {
				record.Travel[a][b] = Table[a][b];
			}
		}
		AI_Log(house, "SEARCH begin starts=%d enemies=%d home=%d at=%d,%d cloak_possible=%d cloak_frame=%d build_speed=%d", (int)record.Starts.size(), record.Enemies,
			record.Home, record.HomeX, record.HomeY, record.CloakPossible ? 1 : 0, Cloak_Frame_Now(), Rule->BuildSpeedPermille);
		for (Start const & start : record.Starts) {
			AI_Log(house, "SEARCHSTART spot=%d at=%d,%d travel=%d", start.Spot, start.X, start.Y,
				record.Home >= 0 ? record.Travel[record.Home][start.Spot] : -1);
		}

		// What the setup showed: a start an enemy's seat fixed (decision 3; known by default since stage 5, know-2430).
		if (Rule->AISearch.FixedStartsKnown) {
			for (int index = 0; index < Houses.Count(); index++) {
				HouseClass const * other = Houses[index];
				if (!Is_Enemy(house, other)) {
					continue;
				}
				int const at = Find_Start(record, Fixed_Start(other));
				if (at >= 0) {
					Start & start = record.Starts[at];
					int const was = start.State;
					Set_State(start, START_PROBABLY, Frame);
					start.Owner = (int)other->HeapID;
					Log_Start(house, start, was, "setup");
				}
			}
		}
	}

	/*
	 * Scans the cells near a start that the looker has in range for a wall of a playing enemy: only walls within reach of
	 * the start by the same measure Note_Probable uses (a corner of the scanned square lies farther), the one nearest the
	 * start first (ties: the first in row order).
	 */
	bool Enemy_Wall_Near(HouseClass const * house, Start const & start, int lx, int ly, int range, int reach, int & wx, int & wy)
	{
		int best = reach + 1;
		for (int y = start.Y - reach; y <= start.Y + reach; y++) {
			for (int x = start.X - reach; x <= start.X + reach; x++) {
				Cell const cell(x, y);
				if (x < 0 || y < 0 || x >= MAP_CELL_W || y >= MAP_CELL_H || !Map.In_Radar(cell)) {
					continue;
				}
				int const distance = Cell_Distance(x, y, start.X, start.Y);
				if (distance >= best || ::Distance(cell, Cell(lx, ly)) > range) {
					continue;
				}
				CellClass const & cellclass = Map[cell];
				if (cellclass.Overlay == OVERLAY_NONE || !OverlayTypes[cellclass.Overlay]->IsWall) {
					continue;
				}
				int const owner = (int)cellclass.Owner;
				if (owner < 0 || owner >= Houses.Count() || !Is_Enemy(house, Houses[owner])) {
					continue;
				}
				wx = x;
				wy = y;
				best = distance;
			}
		}
		return(best <= reach);
	}

	// An enemy wall seen at wx,wy near the start of index: the starts within reach are probably taken, and that start
	// wants a look over walls.
	void Note_Wall(HouseClass const * house, int slot, int index, int wx, int wy)
	{
		Record const & record = Records[slot];
		int was[MAX_STARTS];
		Snapshot(record, was);
		unsigned const changed = Note_Probable(Edit(slot), wx, wy, Rule->AISearch.StartReach, Frame);
		Start & start = Edit(slot).Starts[index];
		if (start.State != START_TAKEN && (start.Need & NEED_OVER_WALLS) == 0) {
			start.Need |= NEED_OVER_WALLS;
			if (((changed >> index) & 1u) == 0) {
				Log_Start(house, start, was[index], "wall");
			}
		}
		Log_Changes(house, record, changed, was, "wall");
		News(slot, changed != 0);
	}

	// The reach in cells of the defences the house has seen at a base: the farthest distance from the base at
	// which one of them can fire.
	int Seen_Defence_Reach(HouseClass const * house, Base const & base)
	{
		int const slot = Slot_Of(house);
		int reach = 0;
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * building = Buildings[index];
			if (building == NULL || building->IsInLimbo || building->House == NULL || (int)building->House->HeapID != base.Owner
				|| !AIVision::Mark_Ever_Seen(building, slot)) {
				continue;
			}
			int const range = building->Weapon_Range(0) / CELL_LEPTON_W;
			if (range <= 0) {
				continue;
			}
			Cell const cell = building->Center_Coord().As_Cell();
			int const distance = Cell_Distance(cell.X, cell.Y, base.X, base.Y);
			if (distance <= Rule->AISearch.BaseReach) {
				reach = std::max(reach, distance + range);
			}
		}
		return(reach);
	}

	// Does the house know a live building of the base's owner near it?
	bool Base_Has_Known_Building(int slot, Base const & base)
	{
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * building = Buildings[index];
			if (building == NULL || building->IsInLimbo || building->House == NULL || (int)building->House->HeapID != base.Owner
				|| !AIVision::Mark_Ever_Seen(building, slot) || building->Class->Level < 0) {
				continue;
			}
			Cell const cell = building->Center_Coord().As_Cell();
			if (Cell_Distance(cell.X, cell.Y, base.X, base.Y) <= Rule->AISearch.BaseReach) {
				return(true);
			}
		}
		return(false);
	}

	// The sectors whose middle lies within the base's reach: the oldest last-seen frame among them (INT_MAX when none),
	// and in where the middle of that sector, the one nearest the cell from on a tie (fixed scan order after that).
	int Area_Oldest_Seen(int slot, Base const & base, int fromx, int fromy, Cell * where)
	{
		int const size = AIVision::Sector_Size();
		int const reach = Rule->AISearch.BaseReach;
		int oldest = INT_MAX;
		int nearest = INT_MAX;
		for (int sy = std::max(0, (base.Y - reach) / size); sy <= (base.Y + reach) / size; sy++) {
			for (int sx = std::max(0, (base.X - reach) / size); sx <= (base.X + reach) / size; sx++) {
				int const cx = sx * size + size / 2;
				int const cy = sy * size + size / 2;
				int const sector = AIVision::Sector_At(cx, cy);
				if (sector < 0 || !Map.Is_Valid(Cell((short)cx, (short)cy)) || Cell_Distance(cx, cy, base.X, base.Y) > reach) {
					continue;
				}
				int const seen = AIVision::Sector_Seen(slot, sector);
				int const distance = Cell_Distance(cx, cy, fromx, fromy);
				if (seen < oldest || (seen == oldest && distance < nearest)) {
					oldest = seen;
					nearest = distance;
					if (where != NULL) {
						*where = Cell((short)cx, (short)cy);
					}
				}
			}
		}
		return(oldest);
	}

	// The known live building of the base's owner within the base's reach nearest the cell, or NULL.
	BuildingClass const * Nearest_Known_Building(int slot, Base const & base, int fromx, int fromy)
	{
		BuildingClass const * best = NULL;
		int bestdistance = INT_MAX;
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * building = Buildings[index];
			if (building == NULL || building->IsInLimbo || building->House == NULL || (int)building->House->HeapID != base.Owner
				|| !AIVision::Mark_Ever_Seen(building, slot) || building->Class->Level < 0) {
				continue;
			}
			Cell const cell = building->Center_Coord().As_Cell();
			if (Cell_Distance(cell.X, cell.Y, base.X, base.Y) > Rule->AISearch.BaseReach) {
				continue;
			}
			int const distance = Cell_Distance(cell.X, cell.Y, fromx, fromy);
			if (distance < bestdistance) {
				best = building;
				bestdistance = distance;
			}
		}
		return(best);
	}

	void Check_Bases(HouseClass * house, int slot)
	{
		Record & record = Records[slot];
		for (size_t index = 0; index < record.Bases.size(); index++) {
			Base const & base = record.Bases[index];
			if (base.State == BASE_GONE) {
				continue;
			}
			if (Base_Has_Known_Building(slot, base)) {
				continue;
			}
			int state = base.State;
			if (base.Killed >= 0) {
				// A building of it was seen destroyed: gone once its whole area was seen since (an unseen building may stand;
				// a sensor over the middle does not show the edge of the area).
				int const oldest = Area_Oldest_Seen(slot, base, base.X, base.Y, NULL);
				if (Gone_After_Kill(base.Killed, oldest, Frame, Rule->AISearch.GoneWait)) {
					state = BASE_GONE;
					AI_Log(house, "BASEGONE owner=%s at=%d,%d killed=%d oldest_seen=%d why=%s", House_Name(base.Owner), base.X, base.Y, base.Killed,
						oldest == INT_MAX ? -1 : oldest, (oldest != INT_MAX && oldest >= base.Killed) ? "area_seen" : "waited");
				} else if (AI_Log_Due(house, 3, 900)) {
					AI_Log(house, "BASEHELD owner=%s at=%d,%d killed=%d oldest_seen=%d why=area_unseen", House_Name(base.Owner), base.X, base.Y,
						base.Killed, oldest == INT_MAX ? -1 : oldest);
				}
			} else if (WallSight::Sensor_Covers(Cell(base.X, base.Y), house)) {
				state = BASE_GONE;
			} else {
				state = BASE_CLOAKED;
			}
			if (state != base.State) {
				Edit(slot).Bases[index].State = state;
				AI_Log(house, "BASE owner=%s at=%d,%d state=%s", House_Name(base.Owner), base.X, base.Y,
					state == BASE_GONE ? "gone" : "possibly_cloaked");
			}
		}
	}

	// Can the scout's ground (zone, mzone; zone -1 for a flier) reach the start? Yes when the travel table of the match
	// start says so (walls put up later never take a start away) or when the unit's own zone reaches it now (a hover unit
	// crosses water, a soldier ground only soldiers pass, which the table of ordinary ground does not know).
	bool Ground_Reaches(Record const & record, Start const & start, int zone, MZoneType mzone)
	{
		if (zone == -1 || Ground_Reach(record, start.Spot) == 1) {
			return(true);
		}
		return(Map.Get_Cell_Zone(Cell(start.X, start.Y), mzone, false) == zone);
	}

	// Is a found base the unit's ground cannot reach now one it could reach at the match start (a start near it that the
	// travel table reaches)? Then walls or buildings closed it off later.
	bool Base_Walled_Off(Record const & record, Base const & base, int zone)
	{
		if (zone == -1) {
			return(false);
		}
		for (Start const & start : record.Starts) {
			if (Cell_Distance(start.X, start.Y, base.X, base.Y) <= Rule->AISearch.BaseReach && Ground_Reach(record, start.Spot) == 1) {
				return(true);
			}
		}
		return(false);
	}

	// Cells a sensor stops short of the start: its array, once deployed, still covers the start and the cells around it.
	constexpr int SENSOR_SPARE = 8;

	/*
	 * The cell a scout heads for to look at a start: an aircraft flies to the start; a ground unit goes to the free cell of
	 * its own zone nearest the start (the start itself when it can stand there; outside the walls when a ring closes it
	 * off); a sensor stops at its array's reach on the line from the start toward itself.
	 */
	Cell Look_Cell(FootClass const * scout, Start const & start, int does, int zone)
	{
		Cell goal(start.X, start.Y);
		if (scout->RTTI == RTTI_AIRCRAFT) {
			return(goal);
		}
		int const radius = AISearchControl::Sensor_Radius(scout->TClass);
		if ((does & NEED_SENSOR) != 0 && radius > SENSOR_SPARE) {
			Cell const at = scout->Center_Coord().As_Cell();
			int x = start.X;
			int y = start.Y;
			Standoff_Point(start.X, start.Y, at.X, at.Y, radius - SENSOR_SPARE, x, y);
			goal = Cell(x, y);
		}
		Cell const free_cell = Map.Nearby_Location(goal, scout->TClass->Speed, zone, scout->TClass->MZone);
		return(free_cell != CELL_NONE ? free_cell : goal);
	}

	void Write_Search(HouseClass const * house, AIBlock::Writer & out)
	{
		Write_Record(Records[Slot_Of(house)], out);
	}

	void Read_Search(HouseClass * house, AIBlock::Reader & in)
	{
		int const slot = Slot_Of(house);
		Read_Record(in, Records[slot]);
		Dirty[slot] = true;
	}

	void Clear_Search(HouseClass * house)
	{
		int const slot = Slot_Of(house);
		Records[slot] = Record();
		Dirty[slot] = true;
	}

	uint32_t Digest_Search(HouseClass const * house)
	{
		int const slot = Slot_Of(house);
		if (Dirty[slot]) {
			Digests[slot] = AISearch::Digest(Records[slot]);
			Dirty[slot] = false;
		}
		return(Digests[slot]);
	}

	bool const Registered = AIMemory::Register({ AIBlock::Tag('S', 'R', 'C', 'H'), Write_Search, Read_Search, Clear_Search, Digest_Search });
}


bool AISearchControl::Runs(HouseClass const * house)
{
	int const slot = Slot_Of(house);
	return(slot >= 0 && slot < SLOTS && AIFix::New_Search(house));
}


void AISearchControl::Reset(void)
{
	for (int slot = 0; slot < SLOTS; slot++) {
		Records[slot] = Record();
		Dirty[slot] = false;
		Digests[slot] = 0;
		for (int what = 0; what < COUNT_MAX; what++) {
			Counts[slot][what] = 0;
		}
	}
	PendingSlot = -1;
	TableKnown = false;
	TableDone = 0;
	TableDeclared = 0;
	TableFrame = -1;
	ZoneMemo.clear();
	WalkGround.clear();
	(void)Registered;
}


std::function<void()> AISearchControl::Keep_Table(void)
{
	return(Keep_State(Table, TableDone, TableDeclared, TableKnown, TableFrame, ZoneMemo));
}


bool AISearchControl::Begin_Pass(HouseClass * house)
{
	PendingSlot = -1;
	if (!Runs(house)) {
		return(false);
	}
	int const slot = Slot_Of(house);
	if (!Records[slot].Started) {
		if (!Fill_Table()) {
			return(false);
		}
		Start_Search(house, slot);
	}
	if (Rule->Tactics.SearchFields) {
		AITacticsControl::Ensure_Fields(house);
	}
	for (int index = 0; index < MAX_STARTS; index++) {
		Pending[index] = PendingLook();
	}
	PendingSlot = slot;
	return(true);
}


void AISearchControl::Note_Looker(HouseClass * house, TechnoClass const * looker, int x, int y, int range)
{
	int const slot = Slot_Of(house);
	if (slot != PendingSlot || slot < 0) {
		return;
	}
	Record const & record = Records[slot];
	int const reach = Look_Reach(range, Rule->AISearch.LookMargin);
	bool const walls_stop = WallSight::Applies(looker);
	bool const cloak_now = Cloak_Now(record.CloakPossible, Frame, Cloak_Frame_Now());
	for (size_t index = 0; index < record.Starts.size(); index++) {
		Start const & start = record.Starts[index];
		PendingLook & look = Pending[index];
		if (Cell_Distance(x, y, start.X, start.Y) > reach) {
			continue;
		}
		Cell const cell(start.X, start.Y);
		bool const sensor = WallSight::Sensor_Covers(cell, house);
		// Walls stop this looker's sight of the start only where a wall stands on its line to it.
		bool const blocked = walls_stop && !sensor && WallSight::Blocked(Cell(x, y), cell, house);
		int const leaves = Look_Leaves(blocked, sensor, Rule->AISearch.EmptyNeedsSensor, cloak_now);
		bool const clear = leaves == 0;
		look.Covered = true;
		look.Clear = look.Clear || clear;
		look.Settles |= Look_Settles(blocked, sensor);
		look.Leaves |= leaves;
		if (!look.WallScanned && (!start.Looked || (clear && !start.LookedClear))) {
			look.WallScanned = true;
			look.Wall = Enemy_Wall_Near(house, start, x, y, range, Rule->AISearch.StartReach, look.WallX, look.WallY);
		}
	}
}


void AISearchControl::End_Pass(HouseClass * house)
{
	int const slot = Slot_Of(house);
	if (slot != PendingSlot || slot < 0) {
		return;
	}
	PendingSlot = -1;
	Record & record = Records[slot];

	for (size_t index = 0; index < record.Starts.size(); index++) {
		PendingLook const & look = Pending[index];
		if (look.Wall) {
			Note_Wall(house, slot, (int)index, look.WallX, look.WallY);
		}
	}
	for (size_t index = 0; index < record.Starts.size(); index++) {
		PendingLook const & look = Pending[index];
		if (!look.Covered) {
			continue;
		}
		Start const & start = record.Starts[index];
		int const settles = look.Settles;
		int const leaves = look.Leaves & ~look.Settles;
		if (start.Looked && (start.Need & settles) == 0 && (leaves & ~start.Need) == 0 && (start.LookedClear || leaves != 0)) {
			continue;	// nothing new for the record
		}
		int const before = start.State;
		int const need_before = start.Need;
		Record probe = record;
		bool state_changed = false;
		if (!Apply_Look(probe, (int)index, settles, leaves, Frame, state_changed)) {
			continue;
		}
		Edit(slot) = probe;
		if (state_changed || need_before != record.Starts[index].Need) {
			Log_Start(house, record.Starts[index], before, leaves == 0 ? "clear_look" : "look");
		}
		News(slot, state_changed);
	}

	if (End_Round(record, Frame, Rule->AISearch.ScoutLegFrames)) {
		Dirty[slot] = true;
		AI_Log(house, "ROUND n=%d every start unconfirmed again, nobody found", record.Rounds);
	}

	if (((Frame + slot * 7) % BASE_CHECK_PERIOD) < 6) {
		Check_Bases(house, slot);
	}

	int const guess = Live_Bases(record) > 0 ? -1 : Best_Guess(record);
	if (guess != record.Guess) {
		Edit(slot).Guess = guess;
		int remaining = 0;
		for (Start const & start : record.Starts) {
			remaining += start.State != START_EMPTY ? 1 : 0;
		}
		AI_Log(house, "GUESS spot=%d by=%s", guess, remaining == 1 ? "elimination" : "nearest");
	}
}


void AISearchControl::Note_Building(HouseClass const * house, TechnoClass const * building)
{
	if (building == NULL || building->House == NULL || !Runs(house)) {
		return;
	}
	int const slot = Slot_Of(house);
	Record & record = Records[slot];
	TechnoTypeClass const * type = building->Techno_Type_Class();
	if (!record.Started || type == NULL || type->Level < 0 || !Is_Enemy(house, building->House)) {
		return;
	}
	Cell const cell = building->Center_Coord().As_Cell();
	int was[MAX_STARTS];
	Snapshot(record, was);
	int base_index = -1;
	bool new_base = false;
	int const wait = Recheck_Wait(AIPersonality::Recheck(house, Rule->AISearch.RecheckMin), AIPersonality::Recheck(house, Rule->AISearch.RecheckMax), (uint32_t)Frame * 31u + (uint32_t)slot);	// styles-2432
	unsigned const changed = AISearch::Note_Building(Edit(slot), cell.X, cell.Y, (int)building->House->HeapID, Frame,
		Rule->AISearch.StartReach, Rule->AISearch.BaseReach, wait, base_index, new_base);
	Log_Changes(house, record, changed, was, "building");
	News(slot, changed != 0 || new_base);
	if (new_base && base_index >= 0) {
		int checked = 0;
		for (Start const & start : record.Starts) {
			checked += start.Looked || start.State == START_EMPTY ? 1 : 0;
		}
		if (record.Bases[base_index].Checked < 0) {
			Edit(slot).Bases[base_index].Checked = checked;
		}
		Base const & base = record.Bases[base_index];
		AI_Log(house, "BASE owner=%s at=%d,%d state=found by=%s found=%d starts_checked=%d", House_Name(base.Owner), base.X,
			base.Y, Object_Name(building), base.Found, checked);
		AIChatterControl::Notify(house, AIChatter::EV_BASE_FOUND);
	}
}


void AISearchControl::Note_Attacker(TechnoClass const * attacker, HouseClass const * victim)
{
	if (attacker == NULL || attacker->House == NULL || !Runs(victim) || !Is_Enemy(victim, attacker->House)) {
		return;
	}
	int const slot = Slot_Of(victim);
	Record & record = Records[slot];
	if (!record.Started) {
		return;
	}
	Cell const cell = attacker->Center_Coord().As_Cell();
	bool close_by = false;
	for (Start const & start : record.Starts) {
		close_by = close_by || (start.State != START_TAKEN && start.State != START_PROBABLY
			&& Cell_Distance(cell.X, cell.Y, start.X, start.Y) <= Rule->AISearch.StartReach);
	}
	if (!close_by) {
		return;
	}
	int was[MAX_STARTS];
	Snapshot(record, was);
	unsigned const changed = Note_Probable(Edit(slot), cell.X, cell.Y, Rule->AISearch.StartReach, Frame);
	Log_Changes(victim, record, changed, was, "shot");
	News(slot, changed != 0);
}


void AISearchControl::Note_Gone(TechnoClass const * object)
{
	if (object == NULL || !AIVision::Active()) {
		return;
	}
	// Called from the TechnoClass destructor: only members, no virtual calls (RTTI is one).
	Cell const cell = object->Position.As_Cell();
	for (int slot = 0; slot < SLOTS && slot < Houses.Count(); slot++) {
		Record & record = Records[slot];
		if (!record.Started) {
			continue;
		}
		Scout const scout = Remove_Scout(record, object->ID);
		if (scout.ID >= 0) {
			Scout_Died(slot, scout, cell, object->TClass != NULL ? object->TClass->SightRange : 0, "deleted");
		}
		// Only buildings carry the ever-seen mark.
		if (AIVision::Mark_Ever_Seen(object, slot) && object->House != NULL && (int)object->House->HeapID != slot) {
			int const mark = AIVision::Mark_Frame(object, slot);
			if (mark >= 0 && Frame - mark <= SEEN_DYING_FRAMES) {
				for (size_t index = 0; index < record.Bases.size(); index++) {
					Base const & base = record.Bases[index];
					if (base.Owner == (int)object->House->HeapID && base.State != BASE_GONE
						&& Cell_Distance(cell.X, cell.Y, base.X, base.Y) <= Rule->AISearch.BaseReach) {
						Edit(slot).Bases[index].Killed = Frame;
					}
				}
			}
		}
	}
}


void AISearchControl::Note_Turned_Back(HouseClass const * house, TechnoClass const * scout)
{
	if (scout == NULL || !Runs(house)) {
		return;
	}
	int const slot = Slot_Of(house);
	Record & record = Records[slot];
	if (!record.Started) {
		return;
	}
	for (Scout & entry : record.Scouts) {
		if (entry.ID != scout->ID || entry.Kind != SCOUT_DEDICATED || entry.Back >= 0) {
			continue;
		}
		Cell const cell = scout->Center_Coord().As_Cell();
		Scout const copy = entry;
		Edit(slot);
		entry.Back = Frame;
		bool const news = Loss_Is_News(record, copy, cell.X, cell.Y, scout->TClass->SightRange);
		int const wait = Note_Dedicated_Loss(record, copy, cell.X, cell.Y, Frame, LOSS_TURNED_BACK, news, Rule->AISearch.ScoutBackoff1,
			Rule->AISearch.ScoutBackoff2, Rule->AISearch.ScoutBackoff3, Rule->AISearch.ScoutLossesForMeans);
		AI_Log(house, "SCOUTLOST unit=%s id=%d at=%d,%d target=%d role=%d kind=turned_back dedicated=1 news=%d wait=%d backoff=%d means=%d turned=%d",
			Object_Name(scout), scout->ID, cell.X, cell.Y, copy.Target, copy.Role, news ? 1 : 0, wait, record.Backoff, record.Means,
			record.TurnedBack);
		return;
	}
}


void AISearchControl::Note_Scout_Died(HouseClass const * house, TechnoClass const * scout)
{
	if (scout == NULL || !Runs(house)) {
		return;
	}
	int const slot = Slot_Of(house);
	if (!Records[slot].Started) {
		return;
	}
	Scout const entry = Remove_Scout(Edit(slot), scout->ID);
	if (entry.ID >= 0) {
		Scout_Died(slot, entry, scout->Center_Coord().As_Cell(), scout->TClass != NULL ? scout->TClass->SightRange : 0, "dying");
	}
}


bool AISearchControl::Pick_Look(FootClass const * scout, Cell & result)
{
	if (scout == NULL || !Runs(scout->House)) {
		return(false);
	}
	HouseClass const * house = scout->House;
	int const slot = Slot_Of(house);
	if (!Records[slot].Started) {
		return(false);
	}
	Record const & record = Records[slot];
	Cell const mine = scout->Center_Coord().As_Cell();
	bool const flying = scout->RTTI == RTTI_AIRCRAFT;
	bool const clear_scout = !WallSight::Applies(scout);
	int zone = -1;
	if (!flying) {
		zone = Foot_Movement_Zone(scout);
	}

	// Only the house's own scouts (aiscoutctl.h) look at starts; they are in the list with their role.
	int role = -1;
	int does = 0;
	int target = TARGET_REST;
	for (Scout const & entry : record.Scouts) {
		if (entry.ID == scout->ID && entry.Kind == SCOUT_DEDICATED) {
			role = entry.Role;
			does = entry.Does;
			target = entry.Target;
		}
	}
	if (role < 0) {
		return(false);
	}

	int const from_spot = Spot_At(record, mine.X, mine.Y, Rule->AISearch.StartReach);
	uint32_t const allied_claims = Allied_Start_Claims(house, slot, does);
	auto pick_with = [&](uint32_t excluded_spots) {
		auto allowed = [&](int index) {
			Start const & start = record.Starts[index];
			if (start.Spot >= 0 && start.Spot < 32 && ((excluded_spots >> start.Spot) & 1u) != 0) {
				return(false);
			}
			if (does == 0 && start.Spot == target && start.Looked) {
				// The start this scout has just looked at: never given straight back to it (plan line 377).
				return(false);
			}
			for (Scout const & other : record.Scouts) {
				if (other.ID != scout->ID && other.Target == start.Spot && other.Does == does && Frame - other.Sent < Rule->AISearch.ScoutClaimFrames) {
					return(false);
				}
			}
			return(Ground_Reaches(record, start, zone, scout->TClass->MZone));
		};
		return(does != 0
			? Next_Seer_Start(record, does, from_spot, mine.X, mine.Y, Rule->AISearch.StartReach, flying, allowed)
			: Next_Start(record, from_spot, mine.X, mine.Y, role, clear_scout, flying, allowed));
	};
	int pick = pick_with(allied_claims);
	if (pick < 0 && allied_claims != 0) {
		pick = pick_with(0);
	}
	if (pick >= 0) {
		Start const & start = record.Starts[pick];
		Cell const goal = Look_Cell(scout, start, does, zone);
		bool const again = target == start.Spot;
		Record & edit = Edit(slot);
		role = AISearch::Note_Scout(edit, scout->ID, start.Spot, Frame, SCOUT_DEDICATED);
		Scout * entry = Find_Scout(edit, scout->ID);
		entry->Repeat = again ? entry->Repeat + 1 : 0;
		result = goal;
		if (again) {
			// The same start once more: the last leg ended short of it (a retry, not a new look).
			Counts[slot][COUNT_RETRY]++;
			AI_Log(house, "SCOUTRETRY unit=%s id=%d spot=%d repeat=%d pos=%d,%d at=%d,%d", Object_Name(scout), scout->ID, start.Spot,
				entry->Repeat, mine.X, mine.Y, goal.X, goal.Y);
		} else {
			AI_Log(house, "LOOKPICK unit=%s id=%d role=%d target=start spot=%d state=%s from=%d at=%d,%d travel=%d need=%d does=%d pos=%d,%d",
				Object_Name(scout), scout->ID, role, start.Spot, State_Name(start.State), from_spot, goal.X, goal.Y,
				Start_Travel(record, from_spot, mine.X, mine.Y, start, flying), start.Need, does, mine.X, mine.Y);
		}
		return(true);
	}
	if (does != 0) {
		// A seer looks at starts only; with none left it goes home (aiscoutctl.cpp lets it go).
		return(false);
	}

	int const due = Due_Recheck(record, Frame);
	if (due >= 0) {
		Record & edit = Edit(slot);
		Base & base = edit.Bases[due];
		int const standoff = std::max(Seen_Defence_Reach(house, base) + Rule->AISearch.RecheckMargin, scout->Look_Range() / 2);
		int x = base.X;
		int y = base.Y;
		Standoff_Point(base.X, base.Y, record.HomeX, record.HomeY, standoff, x, y);
		if (zone != -1) {
			// A ground scout looks from a free cell of its own zone, so the leg does not end in a path failure.
			Cell const spot_cell = Map.Nearby_Location(Cell(x, y), scout->TClass->Speed, zone, scout->TClass->MZone);
			if (spot_cell != CELL_NONE) {
				x = spot_cell.X;
				y = spot_cell.Y;
			}
		}
		base.NextRecheck = Frame + Recheck_Wait(AIPersonality::Recheck(house, Rule->AISearch.RecheckMin), AIPersonality::Recheck(house, Rule->AISearch.RecheckMax),	// styles-2432
			(uint32_t)Frame * 31u + (uint32_t)slot);
		bool const again = target == TARGET_RECHECK;
		AISearch::Note_Scout(edit, scout->ID, TARGET_RECHECK, Frame, SCOUT_DEDICATED);
		Scout * entry = Find_Scout(edit, scout->ID);
		entry->Repeat = again ? entry->Repeat + 1 : 0;
		result = Cell(x, y);
		if (again) {
			// A re-check given while the last one is still under way (its leg ended short): a retry, not a new look.
			Counts[slot][COUNT_RETRY]++;
			AI_Log(house, "SCOUTRETRY unit=%s id=%d spot=%d repeat=%d pos=%d,%d at=%d,%d", Object_Name(scout), scout->ID, TARGET_RECHECK,
				entry->Repeat, mine.X, mine.Y, x, y);
		} else {
			AI_Log(house, "LOOKPICK unit=%s id=%d role=%d target=recheck owner=%s base=%d,%d at=%d,%d standoff=%d next=%d",
				Object_Name(scout), scout->ID, role, House_Name(base.Owner), base.X, base.Y, x, y, standoff, base.NextRecheck);
		}
		return(true);
	}

	// Other ground: a unit that is not heading for a start no longer holds one.
	for (Scout const & entry : record.Scouts) {
		if (entry.ID == scout->ID && (entry.Target != TARGET_REST || entry.Repeat != 0)) {
			AISearch::Note_Scout(Edit(slot), scout->ID, TARGET_REST, Frame, SCOUT_DEDICATED);
			Find_Scout(Edit(slot), scout->ID)->Repeat = 0;
			break;
		}
	}
	return(false);
}


int AISearchControl::Sensor_Radius(TechnoTypeClass const * type)
{
	if (type == NULL || type->DeploysInto == NULL || !type->DeploysInto->IsSensorArray) {
		return(0);
	}
	return((int)type->DeploysInto->CloakRadiusInCells);
}


int AISearchControl::Seer_Does(TechnoTypeClass const * type)
{
	if (type == NULL) {
		return(0);
	}
	// An aircraft that carries others (a dropship, a carryall) is no seer, as the order (Cheapest_Seer) has it.
	bool const air = type->RTTI == RTTI_AIRCRAFTTYPE;
	bool const aircraft = air && !((AircraftTypeClass const *)type)->IsDropship && !((AircraftTypeClass const *)type)->IsCarryall;
	bool const over = !air && type->IsSeesOverWalls;
	return(AISearch::Seer_Does(aircraft, over, Sensor_Radius(type) > 0));
}


bool AISearchControl::Leg_Ended(FootClass const * scout, bool standing)
{
	if (scout == NULL || scout->RTTI == RTTI_AIRCRAFT || !Runs(scout->House)) {
		return(false);
	}
	HouseClass const * house = scout->House;
	int const slot = Slot_Of(house);
	Record const & record = Records[slot];
	if (!record.Started) {
		return(false);
	}
	int target = TARGET_REST;
	int does = 0;
	for (Scout const & entry : record.Scouts) {
		if (entry.ID == scout->ID && entry.Kind == SCOUT_DEDICATED) {
			target = entry.Target;
			does = entry.Does;
		}
	}
	int const index = target >= 0 ? Find_Start(record, target) : -1;
	if (index < 0) {
		return(false);
	}
	Start const & start = record.Starts[index];
	Cell const mine = scout->Center_Coord().As_Cell();
	int const sight = scout->Look_Range();
	int const zone = Foot_Movement_Zone(scout);
	if (does != 0) {
		// A seer that stands as near as it got to a start it cannot stand on (walls closed it off) and still wants what
		// it was sent for: from there it settles the walls with its whole sight if it sees over them, else it leaves that
		// need to the round reset. Either way it is not sent there again, and no loss is counted.
		if (!standing || (start.Need & does) == 0 || !Wants_Seer(record, start, Rule->AISearch.StartReach)
			|| Map.Get_Cell_Zone(Cell(start.X, start.Y), scout->TClass->MZone, false) == zone) {
			return(false);
		}
		int const distance = Cell_Distance(mine.X, mine.Y, start.X, start.Y);
		int const before = start.State;
		if (Seer_Outside(does, distance, sight) == SEER_OUTSIDE_SETTLES) {
			int wx = 0;
			int wy = 0;
			if (Enemy_Wall_Near(house, start, mine.X, mine.Y, sight, Rule->AISearch.StartReach, wx, wy)) {
				Note_Wall(house, slot, index, wx, wy);
			}
			int const leaves = Cloak_Now(record.CloakPossible, Frame, Cloak_Frame_Now()) ? NEED_SENSOR : 0;
			Record probe = record;
			bool state_changed = false;
			if (Apply_Look(probe, index, NEED_OVER_WALLS, leaves & ~NEED_OVER_WALLS, Frame, state_changed)) {
				Edit(slot) = probe;
			}
			Log_Start(house, record.Starts[index], before, "seer_outside");
			News(slot, state_changed);
		} else {
			Drop_Need(Edit(slot), index, does);
			Log_Start(house, record.Starts[index], before, "seer_cannot_reach");
		}
		return(true);
	}
	if (start.Looked) {
		return(false);
	}
	// Only a start the scout cannot stand on (another zone now: walls, gates, buildings) is looked at from outside, and
	// only once the scout stands as near as it got (within the start's reach and its own sight).
	if (Map.Get_Cell_Zone(Cell(start.X, start.Y), scout->TClass->MZone, false) == zone
		|| Cell_Distance(mine.X, mine.Y, start.X, start.Y) > Rule->AISearch.StartReach + sight) {
		return(false);
	}
	int wx = 0;
	int wy = 0;
	if (Enemy_Wall_Near(house, start, mine.X, mine.Y, sight, Rule->AISearch.StartReach, wx, wy)) {
		Note_Wall(house, slot, index, wx, wy);
	}
	// What it saw from there decides; it never makes the start empty: walls stand between, and a cloak may too.
	int const before = record.Starts[index].State;
	int const leaves = NEED_OVER_WALLS | (Cloak_Now(record.CloakPossible, Frame, Cloak_Frame_Now()) ? NEED_SENSOR : 0);
	Record probe = record;
	bool state_changed = false;
	if (Apply_Look(probe, index, 0, leaves, Frame, state_changed)) {
		Edit(slot) = probe;
	}
	Log_Start(house, record.Starts[index], before, "look_outside");
	News(slot, state_changed);
	return(true);
}


void AISearchControl::Note_Stuck(HouseClass const * house, TechnoClass const * scout, char const * why, int stood)
{
	if (scout == NULL || !Runs(house)) {
		return;
	}
	int const slot = Slot_Of(house);
	Record & record = Records[slot];
	if (!record.Started) {
		return;
	}
	for (Scout & entry : record.Scouts) {
		if (entry.ID != scout->ID || entry.Kind != SCOUT_DEDICATED || entry.Back >= 0) {
			continue;
		}
		Cell const cell = scout->Center_Coord().As_Cell();
		Scout const copy = entry;
		Edit(slot);
		entry.Back = Frame;
		// A scout that turned back without news: toward the back-off, never news.
		int const wait = Note_Dedicated_Loss(record, copy, cell.X, cell.Y, Frame, LOSS_TURNED_BACK, false, Rule->AISearch.ScoutBackoff1,
			Rule->AISearch.ScoutBackoff2, Rule->AISearch.ScoutBackoff3, Rule->AISearch.ScoutLossesForMeans);
		Counts[slot][strcmp(why, "same_leg") == 0 ? COUNT_STUCK_SAME_LEG : (strcmp(why, "cannot_deploy") == 0 ? COUNT_STUCK_CANNOT_DEPLOY
			: COUNT_STUCK_NOT_MOVING)]++;
		AI_Log(house, "SCOUTSTUCK unit=%s id=%d at=%d,%d target=%d role=%d does=%d why=%s repeat=%d stood=%d wait=%d backoff=%d means=%d",
			Object_Name(scout), scout->ID, cell.X, cell.Y, copy.Target, copy.Role, copy.Does, why, copy.Repeat, stood, wait, record.Backoff,
			record.Means);
		return;
	}
}


void AISearchControl::Count(HouseClass const * house, int what)
{
	int const slot = Slot_Of(house);
	if (slot >= 0 && slot < SLOTS && what >= 0 && what < COUNT_MAX) {
		Counts[slot][what]++;
	}
}


bool AISearchControl::Pick_Enemy(HouseClass * house)
{
	if (!Runs(house) || Session.Type == GAME_NORMAL || house->Class->IsMultiplayPassive) {
		return(false);
	}
	int const slot = Slot_Of(house);
	Record const & record = Records[slot];
	HouseClass * want = NULL;
	char const * by = "found";
	int const found = Found_Enemy(house);
	if (found >= 0 && found < Houses.Count() && (found != record.Enemy || house->Enemy == HOUSE_NONE) && !Houses[found]->IsDefeated
		&& !house->Is_Ally(Houses[found])) {
		want = Houses[found];
	} else if (house->Enemy == HOUSE_NONE) {
		// Nobody found yet: the first house that is still an enemy, in house order. No position is read.
		by = "unfound";
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * other = Houses[index];
			if (other != house && !other->Class->IsMultiplayPassive && !other->IsDefeated
				&& AITarget::Enemy_Candidate(false, false, false, house->Is_Ally(other), other->IsObserver,
					other->CurBuildings + other->CurUnits + other->CurInfantry + other->CurAircraft, true)) {
				want = other;
				break;
			}
		}
	}
	if (want == NULL) {
		return(true);
	}
	int top = 0;
	int mine = 0;
	for (int index = 0; index < house->AngerNodes.Count(); index++) {
		top = std::max(top, house->AngerNodes[index].Level);
		if (house->AngerNodes[index].House == want) {
			mine = house->AngerNodes[index].Level;
		}
	}
	if (house->Enemy != want->HeapID) {
		house->Add_Anger(top - mine + 1, want);
	}
	if (house->Enemy == want->HeapID) {
		Edit(slot).Enemy = (int)want->HeapID;
		AI_Log(house, "ENEMYPICK house=%s by=%s guess=%d bases=%d", (char const *)want->IniName, by, record.Guess, Live_Bases(record));
	}
	return(true);
}


int AISearchControl::Found_Enemy(HouseClass const * house)
{
	if (!Runs(house)) {
		return(-1);
	}
	Record const & record = Records[Slot_Of(house)];
	if (!record.Started) {
		return(-1);
	}
	int const base = Nearest_Base(record);
	return(base >= 0 ? record.Bases[base].Owner : -1);
}


int AISearchControl::Guess(HouseClass const * house)
{
	AISearch::Record const * record = Record_Of(house);
	return(record != NULL ? record->Guess : -1);
}


AISearch::Record const * AISearchControl::Record_Of(HouseClass const * house)
{
	int const slot = Slot_Of(house);
	if (slot < 0 || slot >= SLOTS || !Records[slot].Started) {
		return(NULL);
	}
	return(&Records[slot]);
}


AISearch::Record * AISearchControl::Edit_Record(HouseClass const * house)
{
	int const slot = Slot_Of(house);
	if (slot < 0 || slot >= SLOTS || !Records[slot].Started) {
		return(NULL);
	}
	return(&Edit(slot));
}


bool AISearchControl::Home_Cell(HouseClass const * house, Cell & result)
{
	AISearch::Record const * record = Record_Of(house);
	if (record == NULL) {
		return(false);
	}
	result = Cell(record->HomeX, record->HomeY);
	return(true);
}


bool AISearchControl::Enemy_Unfound(HouseClass const * house)
{
	AISearch::Record const * record = Record_Of(house);
	if (record == NULL) {
		return(false);
	}
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass const * other = Houses[index];
		if (Is_Enemy(house, other) && !other->IsDefeated && (int)other->HeapID < HOUSE_BITS
			&& ((record->Found >> other->HeapID) & 1u) == 0) {
			return(true);
		}
	}
	return(false);
}


bool AISearchControl::Follow_Goal(FootClass const * unit, TeamClass const * team, Cell & result, bool & at_goal)
{
	at_goal = false;
	if (unit == NULL || !Runs(unit->House)) {
		return(false);
	}
	HouseClass const * house = unit->House;
	int const slot = Slot_Of(house);
	if (!Records[slot].Started) {
		return(false);
	}
	Record const & record = Records[slot];
	Cell const mine = unit->Center_Coord().As_Cell();
	// A ground unit only takes a goal in its own movement zone (as Pick_Look does for the scout's starts).
	int const zone = unit->RTTI == RTTI_AIRCRAFT ? -1 : Foot_Movement_Zone(unit);
	auto reaches = [&](int cx, int cy) {
		return(zone == -1 || Map.Get_Cell_Zone(Cell(cx, cy), unit->TClass->MZone, false) == zone);
	};
	int x = 0;
	int y = 0;
	int spot = -1;
	char const * what = "base";
	int const base = Nearest_Base(record);
	if (base >= 0) {
		x = record.Bases[base].X;
		y = record.Bases[base].Y;
		if (!reaches(x, y) && !Base_Walled_Off(record, record.Bases[base], zone)) {
			// The base is out of the unit's ground reach since the match start: as good as reached (a hunter takes other
			// ground, a team's step ends), so nobody parks at the nearest cell of its own zone for good.
			if (AI_Log_Due(house, 6, 450)) {
				AI_Log(house, "GOALSKIP unit=%s id=%d goal=base at=%d,%d why=unreachable", Object_Name(unit), unit->ID, x, y);
			}
			at_goal = true;
			return(false);
		}
		// A base walled off since the match start is not reached from outside: the unit goes to the nearest cell it can
		// reach, where computer units fire on the walls in range and destroyer units path through them.
		//
		// At the base's middle, a base one of whose buildings was seen destroyed: on to its nearest known building still
		// standing, else to the part of its area seen longest ago (before that kill), so no building is left unseen.
		Base const & found = record.Bases[base];
		if (found.Killed >= 0 && Cell_Distance(mine.X, mine.Y, x, y) <= Rule->AISearch.StartReach / 2) {
			BuildingClass const * left = Nearest_Known_Building(slot, found, mine.X, mine.Y);
			Cell unseen;
			if (left != NULL) {
				Cell const cell = left->Center_Coord().As_Cell();
				if (Cell_Distance(mine.X, mine.Y, cell.X, cell.Y) > Rule->AISearch.StartReach / 2 && reaches(cell.X, cell.Y)) {
					x = cell.X;
					y = cell.Y;
					what = "base_building";
				}
			} else if (Area_Oldest_Seen(slot, found, mine.X, mine.Y, &unseen) < found.Killed
				&& Cell_Distance(mine.X, mine.Y, unseen.X, unseen.Y) > Rule->AISearch.StartReach / 2) {
				x = unseen.X;
				y = unseen.Y;
				what = "base_unseen";
			}
		}
	} else {
		unsigned unreachable = 0;
		for (Start const & start : record.Starts) {
			// Ground reach of the match start: walls and buildings put up later never take a start out of the guesses.
			if (start.Spot >= 0 && start.Spot < 32 && !Ground_Reaches(record, start, zone, unit->TClass->MZone)) {
				unreachable |= 1u << start.Spot;
			}
		}
		if (team != NULL) {
			if (!record.Goals.empty()) {
				Record probe = record;
				if (Prune_Goals(probe, Frame, Rule->AISearch.TeamClaimFrames)) {
					Prune_Goals(Edit(slot), Frame, Rule->AISearch.TeamClaimFrames);
				}
			}
			spot = Team_Guess(record, Team_Key(team), Frame, Rule->AISearch.TeamClaimFrames, unreachable);
			what = "team_guess";
		} else {
			// The best guess, or (when ground cannot get there) the next one ground can.
			spot = unreachable == 0 ? record.Guess : Guess_Excluding(record, unreachable);
			what = "guess";
		}
		int const index = Find_Start(record, spot);
		if (index < 0) {
			return(false);
		}
		x = record.Starts[index].X;
		y = record.Starts[index].Y;
	}
	if (Cell_Distance(mine.X, mine.Y, x, y) <= Rule->AISearch.StartReach / 2) {
		at_goal = true;
		return(false);
	}
	// Ground units go to a free cell of their own zone next to the goal (a base's middle or a start is often built over).
	Cell goal(x, y);
	if (unit->RTTI != RTTI_AIRCRAFT) {
		goal = Map.Nearby_Location(goal, unit->TClass->Speed, zone, unit->TClass->MZone);
		if (goal == CELL_NONE) {
			return(false);
		}
	}
	// A team's claim is renewed when it changes or has run half its time, so the record changes rarely.
	bool fresh = true;
	if (team != NULL && spot >= 0) {
		int const key = Team_Key(team);
		bool renew = true;
		for (TeamGoal const & claim : record.Goals) {
			if (claim.Team == key && claim.Spot == spot) {
				fresh = false;
				renew = Frame - claim.Frame >= Rule->AISearch.TeamClaimFrames / 2;
			}
		}
		if (renew) {
			Claim_Goal(Edit(slot), key, spot, Frame);
		}
	}
	result = goal;
	if (team != NULL) {
		if (fresh ? (spot >= 0 || AI_Log_Due(house, 5, 450)) : false) {
			AI_Log(house, "TEAMGOAL team=%s id=%d goal=%s spot=%d at=%d,%d from=%d,%d", team->Class != NULL ? team->Class->Name() : "-", Team_Key(team), what, spot,
				goal.X, goal.Y, mine.X, mine.Y);
		}
	} else if (AI_Log_Due(house, 4, 450)) {
		AI_Log(house, "HUNTGOAL unit=%s id=%d goal=%s spot=%d at=%d,%d", Object_Name(unit), unit->ID, what, spot, x, y);
	}
	return(true);
}


bool AISearchControl::Near_Found_Base(HouseClass const * house, Cell const & cell)
{
	AISearch::Record const * record = Record_Of(house);
	if (record == NULL) {
		return(false);
	}
	for (AISearch::Base const & base : record->Bases) {
		if (base.State != AISearch::BASE_GONE && Cell_Distance(cell.X, cell.Y, base.X, base.Y) <= Rule->AISearch.BaseReach) {
			return(true);
		}
	}
	return(false);
}


// --- tactics-2441: Stage 1b Tiberium field list (saved in TACT) and secondary search ---

int AISearchControl::Field_Count(HouseClass const * house)
{
	return(AITacticsControl::Field_Count(house));
}


bool AISearchControl::Field_At(HouseClass const * house, int index, Cell & cell)
{
	return(AITacticsControl::Field_At(house, index, cell));
}


bool AISearchControl::Pick_Secondary(FootClass const * scout, Cell & result, bool (*avoid)(HouseClass const * house, Cell const & cell))
{
	if (scout == NULL || scout->House == NULL || !Runs(scout->House) || !Rule->Tactics.SearchFields) {
		return(false);
	}
	HouseClass const * house = scout->House;
	int const slot = Slot_Of(house);
	if (!Records[slot].Started) {
		return(false);
	}
	AITacticsControl::Ensure_Fields(house);
	Record const & record = Records[slot];
	Cell const mine = scout->Center_Coord().As_Cell();
	bool const flying = scout->RTTI == RTTI_AIRCRAFT;
	int const zone = flying ? -1 : Foot_Movement_Zone(scout);

	constexpr int CLAIM_WINDOW = 900;
	constexpr int REVISIT_WINDOW = 1800;

	std::vector<int> allies;
	for (int other_slot = 0; other_slot < SLOTS && other_slot < Houses.Count(); other_slot++) {
		if (other_slot == slot) {
			continue;
		}
		HouseClass const * ally = Houses[other_slot];
		if (ally != NULL && !ally->IsDefeated && house->Is_Ally(ally) && ally->Is_Ally(house) && Runs(ally)) {
			allies.push_back(other_slot);
		}
	}

	auto sector_claimed_own = [&](int sec) {
		int const sent = sec >= 0 ? AIVision::Sector_Sent(slot, sec) : -1;
		return(sent >= 0 && (int)Frame - sent < CLAIM_WINDOW);
	};
	auto sector_claimed_ally = [&](int sec) {
		if (sec < 0) {
			return(false);
		}
		for (int ally_slot : allies) {
			int const sent = AIVision::Sector_Sent(ally_slot, sec);
			if (sent >= 0 && (int)Frame - sent < CLAIM_WINDOW) {
				return(true);
			}
		}
		return(false);
	};
	auto near_own_or_ally_home = [&](int cx, int cy) {
		if (Cell_Distance(cx, cy, record.HomeX, record.HomeY) <= Rule->AISearch.StartReach) {
			return(true);
		}
		for (int ally_slot : allies) {
			if (Records[ally_slot].Started
				&& Cell_Distance(cx, cy, Records[ally_slot].HomeX, Records[ally_slot].HomeY) <= Rule->AISearch.StartReach) {
				return(true);
			}
		}
		return(false);
	};
	auto reachable_goal = [&](int cx, int cy, Cell & out_cell) {
		Cell want((short)cx, (short)cy);
		if (!Map.In_Local_Radar(want, false)) {
			return(false);
		}
		if (avoid != NULL && avoid(house, want)) {
			return(false);
		}
		if (flying) {
			out_cell = want;
			return(true);
		}
		if (Map.Get_Cell_Zone(want, scout->TClass->MZone, false) == zone) {
			out_cell = want;
			return(true);
		}
		Cell const near_free = Map.Nearby_Location(want, scout->TClass->Speed, zone, scout->TClass->MZone);
		if (near_free == CELL_NONE || Cell_Distance(near_free.X, near_free.Y, cx, cy) > 6) {
			return(false);
		}
		if (avoid != NULL && avoid(house, near_free)) {
			return(false);
		}
		out_cell = near_free;
		return(true);
	};

	// Anchors for "between the bases": live found bases, or before anything is found, possible starts not ruled out.
	std::vector<std::pair<int, int>> anchors;
	for (Base const & base : record.Bases) {
		if (base.State != BASE_GONE) {
			anchors.emplace_back(base.X, base.Y);
		}
	}
	if (anchors.empty()) {
		for (Start const & start : record.Starts) {
			if (start.State != START_EMPTY) {
				anchors.emplace_back(start.X, start.Y);
			}
		}
	}

	std::vector<AISearch::Landmark> landmarks;
	std::vector<Cell> landmark_goals;
	auto add_landmark = [&](int kind, int cx, int cy) {
		if (near_own_or_ally_home(cx, cy) || Cell_Distance(mine.X, mine.Y, cx, cy) <= 4) {
			return;
		}
		Cell goal;
		if (!reachable_goal(cx, cy, goal)) {
			return;
		}
		int const sec = AIVision::Sector_At(goal.X, goal.Y);
		if (sec < 0) {
			return;
		}
		AISearch::Landmark lm;
		lm.Kind = kind;
		lm.X = goal.X;
		lm.Y = goal.Y;
		lm.SeenFrame = AIVision::Sector_Seen(slot, sec);
		lm.ClaimedByOwn = sector_claimed_own(sec);
		lm.ClaimedByAlly = sector_claimed_ally(sec);
		landmarks.push_back(lm);
		landmark_goals.push_back(goal);
	};

	int const field_count = AITacticsControl::Field_Count(house);
	for (int f = 0; f < field_count; f++) {
		Cell fc;
		if (AITacticsControl::Field_At(house, f, fc)) {
			add_landmark(AISearch::LANDMARK_FIELD, fc.X, fc.Y);
		}
	}
	for (int index = 0; index < Map.ZoneConnections.Count(); index++) {
		ZoneConnectionClass const & conn = Map.ZoneConnections[index];
		if (!conn.IsPassable || Is_Rail_Only_Connection(conn)) {
			continue;
		}
		add_landmark(AISearch::LANDMARK_CROSSING, conn.From.X, conn.From.Y);
		if (Cell_Distance(conn.From.X, conn.From.Y, conn.To.X, conn.To.Y) > 6) {
			add_landmark(AISearch::LANDMARK_CROSSING, conn.To.X, conn.To.Y);
		}
	}
	for (auto const & [ax, ay] : anchors) {
		add_landmark(AISearch::LANDMARK_MIDDLE, (record.HomeX + ax) / 2, (record.HomeY + ay) / 2);
	}

	int const lm_pick = AISearch::Pick_Secondary_Landmark(landmarks, mine.X, mine.Y, record.HomeX, record.HomeY, anchors,
		(int)Frame, REVISIT_WINDOW, Rule->Tactics.SearchAgeFramesPerCell);
	if (lm_pick >= 0) {
		result = landmark_goals[lm_pick];
		bool dedicated = false;
		for (Scout const & sc : record.Scouts) {
			dedicated = dedicated || (sc.ID == scout->ID && sc.Kind == SCOUT_DEDICATED);
		}
		if (dedicated) {
			char const * kind_name = landmarks[lm_pick].Kind == AISearch::LANDMARK_FIELD ? "field"
				: (landmarks[lm_pick].Kind == AISearch::LANDMARK_CROSSING ? "crossing" : "middle");
			AI_Log(house, "LOOKPICK unit=%s id=%d target=%s at=%d,%d seen=%d pos=%d,%d", Object_Name(scout), scout->ID,
				kind_name, result.X, result.Y, landmarks[lm_pick].SeenFrame, mine.X, mine.Y);
		}
		return(true);
	}

	// Age-weighed unseen/stale sectors across the rest of the map, splitting claims with allied computers.
	int const sec_size = std::max(1, AIVision::Sector_Size());
	int const across = AIVision::Sectors_Across();
	uint32_t const seed = (uint32_t)Frame * 31u + (uint32_t)(slot * 17 + scout->ID);
	for (int pass = 0; pass < 2; pass++) {
		int best_score = 0x7FFFFFFF;
		Cell best_cell(0, 0);
		bool any = false;
		for (int sy = 0; sy * sec_size < Map.Cell_Extent(); sy++) {
			for (int sx = 0; sx * sec_size < Map.Cell_Extent(); sx++) {
				int const sector = sy * across + sx;
				Cell const center((short)(sx * sec_size + sec_size / 2), (short)(sy * sec_size + sec_size / 2));
				if (!Map.In_Local_Radar(center, false)) {
					continue;
				}
				int const seen = AIVision::Sector_Seen(slot, sector);
				if (seen >= 0 && (int)Frame - seen < REVISIT_WINDOW) {
					continue;
				}
				if (sector_claimed_own(sector) || (pass == 0 && sector_claimed_ally(sector))) {
					continue;
				}
				if (zone != -1 && Map.Get_Cell_Zone(center, scout->TClass->MZone, false) != zone) {
					continue;
				}
				if (avoid != NULL && avoid(house, center)) {
					continue;
				}
				int const jitter = (int)(AISearch::Jitter(seed, (uint32_t)sector) % 41u);
				int const score = AISearch::Sector_Age_Score(::Distance(mine, center), seen, (int)Frame,
					Rule->Tactics.SearchAgeFramesPerCell, jitter);
				if (!any || score < best_score) {
					best_score = score;
					best_cell = center;
					any = true;
				}
			}
		}
		if (any) {
			result = best_cell;
			return(true);
		}
	}
	return(false);
}


void AISearchControl::Summary(HouseClass const * house, char * buffer, int size)
{
	if (buffer == NULL || size <= 0) {
		return;
	}
	buffer[0] = '\0';
	AISearch::Record const * record = Record_Of(house);
	if (record == NULL) {
		return;
	}
	int const * counts = Counts[Slot_Of(house)];
	int used = snprintf(buffer, (size_t)size, "SEARCHSUM sent=%d lost=%d turned=%d noscout=%d rounds=%d retries=%d stuck_same_leg=%d"
		" stuck_not_moving=%d stuck_cannot_deploy=%d seer_want=%d seer_sent=%d seer_deploy=%d seer_none=%d bases=%d",
		record->Sent, record->Lost, record->TurnedBack, record->NoScout, record->Rounds, counts[COUNT_RETRY], counts[COUNT_STUCK_SAME_LEG],
		counts[COUNT_STUCK_NOT_MOVING], counts[COUNT_STUCK_CANNOT_DEPLOY], counts[COUNT_SEER_WANT], counts[COUNT_SEER_SENT],
		counts[COUNT_SEER_DEPLOY], counts[COUNT_SEER_NONE], (int)record->Bases.size());
	for (AISearch::Base const & base : record->Bases) {
		if (used <= 0 || used >= size) {
			break;
		}
		used += snprintf(buffer + used, (size_t)(size - used), " base=%s@%d,%d:first=%d:checked=%d", House_Name(base.Owner), base.X,
			base.Y, base.Found, base.Checked);
	}
}
