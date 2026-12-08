/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "aivision.h"

#include "_map.h"
#include "_rules.h"
#include "aifix.h"
#include "ailog.h"
#include "building.h"
#include "builtype.h"
#include "ccrand.h"
#include "cell.h"
#include "foot.h"
#include "globals.h"
#include "horde.h"
#include "house.h"
#include "houstype.h"
#include "map.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "simopt2.h"
#include "sun.h"
#include "techno.h"
#include "techtype.h"
#include "wallsight.h"

#include <algorithm>
#include <vector>

extern bool Phase2_Optimisations;

namespace
{
	/// Ground is tracked in square sectors this many cells wide.
	constexpr int SECTOR = 6;
	constexpr int SECTORS_ACROSS = (512 + SECTOR - 1) / SECTOR;

	/// How often (frames) each house refreshes its view.
	constexpr int UPDATE_PERIOD = 6;

	/// A sector that someone was sent to is not offered again for this long.
	constexpr int CLAIM_FRAMES = 900;

	/// A sector seen this recently is not worth scouting.
	constexpr int REVISIT_FRAMES = 1800;

	struct Looker
	{
		int X;
		int Y;
		int Range;
		bool IsWallBlocked;
	};

	std::vector<Looker> Lookers;
	SimOpt2::VisionStampGrid<MAP_CELL_W, MAP_CELL_H, 4, 32> VisionGrid;

	// Frame + 1 of the last time real sight covered the sector, 0 for never.
	std::vector<int> SeenSector[AIVision::HOUSE_SLOTS];
	// Frame + 1 of the last time a scout was sent to the sector.
	std::vector<int> ClaimedSector[AIVision::HOUSE_SLOTS];

	int LastFrame = 0;

	inline unsigned short Stamp(void)
	{
		unsigned short value = (unsigned short)(Frame & 0xFFFF);
		return(value == 0 ? (unsigned short)1 : value);
	}

	void Ensure_Grid(int slot)
	{
		const size_t count = (size_t)SECTORS_ACROSS * SECTORS_ACROSS;
		if (SeenSector[slot].size() != count) {
			SeenSector[slot].assign(count, 0);
			ClaimedSector[slot].assign(count, 0);
		}
	}

	inline int Sector_Index(int cellx, int celly)
	{
		int sx = cellx / SECTOR;
		int sy = celly / SECTOR;
		if (sx < 0 || sy < 0 || sx >= SECTORS_ACROSS || sy >= SECTORS_ACROSS) {
			return(-1);
		}
		return(sy * SECTORS_ACROSS + sx);
	}
}

bool AIVision::Active(void)
{
	return(ScenarioActive && !ScenarioInit && !Debug_Map);
}

bool AIVision::Governs(HouseClass const * house)
{
	if (house == NULL || !Active() || !AIFix::Vision_Limits_Targets()) {
		return(false);
	}
	if (house->Is_Human_Player() || house->IsObserver) {
		return(false);
	}
	if (house->Class != NULL && house->Class->IsMultiplayPassive) {
		return(false);
	}
	// The Horde Defence horde knows where the bases are, on every ruleset.
	if (Horde::Is_Horde(house)) {
		return(false);
	}
	return(true);
}

bool AIVision::Is_Known(TechnoClass const * object, HouseClass const * by)
{
	if (object == NULL || by == NULL || !Governs(by)) {
		return(true);
	}
	if (object->House == by || object->House == NULL || by->Is_Ally(object->House)) {
		return(true);
	}
	const int slot = (int)by->HeapID;
	if (slot < 0 || slot >= HOUSE_SLOTS) {
		return(true);
	}
	if (object->RTTI == RTTI_BUILDING && ((object->AIEverSeen >> slot) & 1u) != 0) {
		return(true);
	}
	const unsigned short seen = object->AISeenFrame[slot];
	if (seen == 0) {
		return(false);
	}
	return((unsigned short)(Stamp() - seen) <= UNIT_MEMORY_FRAMES);
}

void AIVision::Note_Attacker(TechnoClass const * attacker, HouseClass const * victim)
{
	if (attacker == NULL || victim == NULL || !Governs(victim)) {
		return;
	}
	if (attacker->House == victim || victim->Is_Ally(attacker->House)) {
		return;
	}
	const int slot = (int)victim->HeapID;
	if (slot < 0 || slot >= HOUSE_SLOTS) {
		return;
	}
	TechnoClass * mutable_attacker = const_cast<TechnoClass *>(attacker);
	mutable_attacker->AISeenFrame[slot] = Stamp();
	if (attacker->RTTI == RTTI_BUILDING) {
		mutable_attacker->AIEverSeen |= (1u << slot);
	}
}

void AIVision::Reset(void)
{
	for (int slot = 0; slot < HOUSE_SLOTS; slot++) {
		SeenSector[slot].clear();
		ClaimedSector[slot].clear();
	}
	VisionGrid.Reset();
	WallSight::Reset();
	LastFrame = 0;
}

void AIVision::Update(HouseClass * house)
{
	if (!Governs(house)) {
		return;
	}
	const int slot = (int)house->HeapID;
	if (slot < 0 || slot >= HOUSE_SLOTS) {
		return;
	}
	if (Frame < LastFrame) {
		Reset();
	}
	LastFrame = Frame;
	if (((Frame + slot * 2) % UPDATE_PERIOD) != 0) {
		return;
	}
	Ensure_Grid(slot);

	const unsigned short now = Stamp();
	const bool use_stamp_grid = Phase2_Optimisations;

	/*
	**	Gather everything that can see for this house: its own objects and its allies'.
	*/
	Lookers.clear();
	if (use_stamp_grid) {
		VisionGrid.Begin_Pass();
	}
	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass * techno = Technos[index];
		if (techno == NULL || !techno->IsActive || techno->IsInLimbo || techno->House == NULL) {
			continue;
		}
		if (techno->House != house && !house->Is_Ally(techno->House)) {
			continue;
		}
		if (techno->RTTI != RTTI_AIRCRAFT && !techno->IsLocked) {
			continue;
		}
		int range = techno->Look_Range();
		if (Rule->SensorArrayReveal && techno->RTTI == RTTI_BUILDING) {
			BuildingClass const * building = static_cast<BuildingClass const *>(techno);
			if (building->Class->IsSensorArray && building->Is_Powered_On()) {
				range = std::max(range, (int)building->Class->CloakRadiusInCells);
			}
		}
		if (range <= 0) {
			continue;
		}
		Cell cell = techno->Center_Coord().As_Cell();
		Looker looker;
		looker.X = cell.X;
		looker.Y = cell.Y;
		looker.Range = range;
		looker.IsWallBlocked = WallSight::Applies(techno) && WallSight::Any_Wall_Near(cell, range);
		if (use_stamp_grid) {
			VisionGrid.Add_Looker(looker.X, looker.Y, looker.Range, looker.IsWallBlocked);
		} else {
			Lookers.push_back(looker);
		}

		/*
		**	Ground covered by real sight counts as seen for scouting.
		*/
		const int minx = std::max(0, (cell.X - range) / SECTOR);
		const int maxx = std::min(SECTORS_ACROSS - 1, (cell.X + range) / SECTOR);
		const int miny = std::max(0, (cell.Y - range) / SECTOR);
		const int maxy = std::min(SECTORS_ACROSS - 1, (cell.Y + range) / SECTOR);
		for (int sy = miny; sy <= maxy; sy++) {
			for (int sx = minx; sx <= maxx; sx++) {
				const int cx = sx * SECTOR + SECTOR / 2;
				const int cy = sy * SECTOR + SECTOR / 2;
				if (::Distance(cell, Cell(cx, cy)) <= range + SECTOR / 2) {
					SeenSector[slot][sy * SECTORS_ACROSS + sx] = Frame + 1;
				}
			}
		}
	}

	/*
	**	Mark every non-allied object that one of those lookers has in sight. Anything
	**	hiding under stealth stays unmarked.
	*/
	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass * techno = Technos[index];
		if (techno == NULL || !techno->IsActive || techno->IsInLimbo || techno->House == NULL) {
			continue;
		}
		if (techno->House == house || house->Is_Ally(techno->House)) {
			continue;
		}

		unsigned short seen = techno->AISeenFrame[slot];
		if (seen != 0 && techno->RTTI != RTTI_BUILDING && (unsigned short)(now - seen) > UNIT_MEMORY_FRAMES) {
			techno->AISeenFrame[slot] = 0;
		}

		Cell cell = techno->Center_Coord().As_Cell();
		bool visible = false;
		if (use_stamp_grid) {
			int sensor_covered = -1;
			visible = VisionGrid.Is_Cell_Visible(cell.X, cell.Y, [&](int lx, int ly, int tx, int ty) {
				if (sensor_covered == 1) {
					return(false);
				}
				if (!WallSight::Line_Crosses_Enemy_Wall(Cell(lx, ly), Cell(tx, ty), house)) {
					return(false);
				}
				if (sensor_covered < 0) {
					sensor_covered = WallSight::Sensor_Covers(Cell(tx, ty), house) ? 1 : 0;
				}
				return(sensor_covered == 0);
			});
		} else {
			for (size_t i = 0; i < Lookers.size(); i++) {
				const Looker & looker = Lookers[i];
				const int dx = cell.X - looker.X;
				const int dy = cell.Y - looker.Y;
				if (dx > looker.Range || dx < -looker.Range || dy > looker.Range || dy < -looker.Range) {
					continue;
				}
				if (::Distance(cell, Cell(looker.X, looker.Y)) <= looker.Range) {
					if (looker.IsWallBlocked && WallSight::Blocked(Cell(looker.X, looker.Y), cell, house)) {
						continue;
					}
					visible = true;
					break;
				}
			}
		}
		if (!visible) {
			continue;
		}
		if (techno->Is_Stealth_Hidden_From(house)) {
			continue;
		}
		techno->AISeenFrame[slot] = now;
		if (techno->RTTI == RTTI_BUILDING) {
			techno->AIEverSeen |= (1u << slot);
		}
		AI_Log_First_Sight(house, techno);
	}
}

bool AIVision::Pick_Scout_Cell(FootClass const * scout, Cell & result)
{
	if (scout == NULL || scout->House == NULL || !Governs(scout->House)) {
		return(false);
	}
	const int slot = (int)scout->House->HeapID;
	if (slot < 0 || slot >= HOUSE_SLOTS) {
		return(false);
	}
	Ensure_Grid(slot);

	const Cell mine = scout->Center_Coord().As_Cell();
	const bool flying = (scout->RTTI == RTTI_AIRCRAFT);
	int zone = -1;
	if (!flying) {
		zone = Map.Get_Cell_Zone(mine, scout->TClass->MZone, scout->IsOnBridge);
	}

	/*
	**	Where the other sides started is public knowledge in a match, so those sectors
	**	are the first places worth looking until they have actually been seen.
	*/
	std::vector<int> starts;
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * other = Houses[index];
		if (other == NULL || other == scout->House || scout->House->Is_Ally(other) || other->SpawnWaypoint < 0) {
			continue;
		}
		Cell startcell = Scen->Get_Waypoint_Cell((WAYPOINT)other->SpawnWaypoint);
		int sector = Sector_Index(startcell.X, startcell.Y);
		if (sector >= 0) {
			starts.push_back(sector);
		}
	}

	int bestscore = 0x7FFFFFFF;
	int bestindex = -1;
	Cell bestcell(0, 0);
	for (int sy = 0; sy < SECTORS_ACROSS; sy++) {
		for (int sx = 0; sx < SECTORS_ACROSS; sx++) {
			const int sector = sy * SECTORS_ACROSS + sx;
			Cell center(sx * SECTOR + SECTOR / 2, sy * SECTOR + SECTOR / 2);
			if (!Map.In_Local_Radar(center, false)) {
				continue;
			}
			const int seen = SeenSector[slot][sector];
			if (seen != 0 && (Frame + 1 - seen) < REVISIT_FRAMES) {
				continue;
			}
			const int claimed = ClaimedSector[slot][sector];
			if (claimed != 0 && (Frame + 1 - claimed) < CLAIM_FRAMES) {
				continue;
			}
			if (zone != -1 && Map.Get_Cell_Zone(center, scout->TClass->MZone, false) != zone) {
				continue;
			}
			int score = ::Distance(mine, center) * 8 + (seen != 0 ? 400 : 0) + Random_Pick(0, 40);
			if (seen == 0 && std::find(starts.begin(), starts.end(), sector) != starts.end()) {
				score -= 600;
			}
			if (score < bestscore) {
				bestscore = score;
				bestindex = sector;
				bestcell = center;
			}
		}
	}

	if (bestindex < 0) {
		return(false);
	}
	ClaimedSector[slot][bestindex] = Frame + 1;
	result = bestcell;
	return(true);
}
