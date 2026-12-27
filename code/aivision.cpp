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
#include "aiblock.h"
#include "aifix.h"
#include "aiknowctl.h"	// know-2430
#include "ailog.h"
#include "aiscoutctl.h"
#include "aisearchctl.h"
#include "aitacticsctl.h"	// tactics-2441
#include "aitarget.h"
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

	// The width of the sector table, which numbers the sectors. It follows the map's table side, so a map keeps its numbers
	// in the saves, in the frame check and in the scouting scores whatever the width of the cell array.
	inline int Across(void)
	{
		return((Map.Table_Side() + SECTOR - 1) / SECTOR);
	}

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

	// Running digests of each house's memory (aivision.h).
	enum { KIND_SEEN = 1, KIND_SENT = 2, KIND_MARK = 3, KIND_EVER = 4 };
	unsigned SumSeen[AIVision::HOUSE_SLOTS];
	unsigned SumSent[AIVision::HOUSE_SLOTS];
	unsigned SumMarks[AIVision::HOUSE_SLOTS];
	unsigned SumEver[AIVision::HOUSE_SLOTS];

	inline unsigned short Stamp(void)
	{
		unsigned short value = (unsigned short)(Frame & 0xFFFF);
		return(value == 0 ? (unsigned short)1 : value);
	}

	inline void Set_Sector(std::vector<int> & grid, unsigned & sum, int kind, int sector, int value)
	{
		int & entry = grid[sector];
		if (entry == value) {
			return;
		}
		if (entry != 0) {
			sum ^= AIBlock::Entry_Hash(kind, sector, entry);
		}
		entry = value;
		if (value != 0) {
			sum ^= AIBlock::Entry_Hash(kind, sector, value);
		}
	}

	inline void Set_Mark(TechnoClass * techno, int slot, unsigned short value)
	{
		unsigned short & mark = techno->AISeenFrame[slot];
		if (mark == value) {
			return;
		}
		if (mark != 0) {
			SumMarks[slot] ^= AIBlock::Entry_Hash(KIND_MARK, techno->ID, mark);
		}
		mark = value;
		if (value != 0) {
			SumMarks[slot] ^= AIBlock::Entry_Hash(KIND_MARK, techno->ID, value);
		}
	}

	inline void Set_Ever_Seen(TechnoClass * techno, int slot)
	{
		if (((techno->AIEverSeen >> slot) & 1u) == 0) {
			techno->AIEverSeen |= (1u << slot);
			SumEver[slot] ^= AIBlock::Entry_Hash(KIND_EVER, techno->ID, 1);
		}
	}

	void Ensure_Grid(int slot)
	{
		const size_t count = (size_t)Across() * Across();
		if (SeenSector[slot].size() != count) {
			SeenSector[slot].assign(count, 0);
			ClaimedSector[slot].assign(count, 0);
		}
	}

	inline int Sector_Index(int cellx, int celly)
	{
		int sx = cellx / SECTOR;
		int sy = celly / SECTOR;
		int const across = Across();
		if (sx < 0 || sy < 0 || sx >= across || sy >= across) {
			return(-1);
		}
		return(sy * across + sx);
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
		return(AISearch::Slot_Knows_All(AIFix::New_Search(by)));
	}
	if (object->RTTI == RTTI_BUILDING && ((object->AIEverSeen >> slot) & 1u) != 0) {
		return(true);
	}
	const unsigned short seen = object->AISeenFrame[slot];
	if (seen != 0 && (unsigned short)(Stamp() - seen) <= UNIT_MEMORY_FRAMES) {
		return(true);
	}
	return(AIKnowControl::Fired_Known(object, by));	// know-2430: a "new" house knows a shooter only near where it fired.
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
	// know-2430: for a "new" house a unit's shot is a sighting where it fired, not a mark that follows it.
	if (!AIKnowControl::Note_Attacker(attacker, victim)) {
		Set_Mark(mutable_attacker, slot, Stamp());
	}
	if (attacker->RTTI == RTTI_BUILDING) {
		bool const first = ((attacker->AIEverSeen >> slot) & 1u) == 0;
		Set_Ever_Seen(mutable_attacker, slot);
		if (first) {
			AISearchControl::Note_Building(victim, attacker);
		}
	}
	AISearchControl::Note_Attacker(attacker, victim);
}

void AIVision::Reset(void)
{
	for (int slot = 0; slot < HOUSE_SLOTS; slot++) {
		SeenSector[slot].clear();
		ClaimedSector[slot].clear();
		SumSeen[slot] = 0;
		SumSent[slot] = 0;
		SumMarks[slot] = 0;
		SumEver[slot] = 0;
	}
	// The marks are memory too; objects still standing (a scenario being cleared) must not carry them into the digests.
	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass * techno = Technos[index];
		if (techno != NULL) {
			std::fill(std::begin(techno->AISeenFrame), std::end(techno->AISeenFrame), (unsigned short)0);
			techno->AIEverSeen = 0;
		}
	}
	VisionGrid.Reset();
	WallSight::Reset();
	AISearchControl::Reset();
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
	bool const searching = AISearchControl::Begin_Pass(house);
	AIKnowControl::Begin_Look(house);	// know-2430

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
		if (searching) {
			AISearchControl::Note_Looker(house, techno, cell.X, cell.Y, range);
		}

		/*
		**	Ground covered by real sight counts as seen for scouting.
		*/
		const int minx = std::max(0, (cell.X - range) / SECTOR);
		const int maxx = std::min(Across() - 1, (cell.X + range) / SECTOR);
		const int miny = std::max(0, (cell.Y - range) / SECTOR);
		const int maxy = std::min(Across() - 1, (cell.Y + range) / SECTOR);
		for (int sy = miny; sy <= maxy; sy++) {
			for (int sx = minx; sx <= maxx; sx++) {
				const int cx = sx * SECTOR + SECTOR / 2;
				const int cy = sy * SECTOR + SECTOR / 2;
				if (::Distance(cell, Cell(cx, cy)) <= range + SECTOR / 2) {
					Set_Sector(SeenSector[slot], SumSeen[slot], KIND_SEEN, sy * Across() + sx, Frame + 1);
				}
			}
		}
	}

	// tactics-2441: an active Radar Scan reveal of the house (or an ally sharing sight) sees over walls honestly.
	if (AITacticsControl::Runs_Powers(house)) {
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * src = Houses[index];
			if (src == NULL || (src != house && (!Rule->IsAllyReveal || !house->Is_Ally(src)))) {
				continue;
			}
			int scan_x = -1;
			int scan_y = -1;
			int scan_range = 0;
			if (!AITacticsControl::Active_Scan_Looker(src, scan_x, scan_y, scan_range)) {
				continue;
			}
			if (use_stamp_grid) {
				VisionGrid.Add_Looker(scan_x, scan_y, scan_range, false);
			} else {
				Lookers.push_back(Looker{ scan_x, scan_y, scan_range, false });
			}
			if (searching) {
				AISearchControl::Note_Looker(house, NULL, scan_x, scan_y, scan_range);
			}
			Cell const sc((short)scan_x, (short)scan_y);
			int const minx = std::max(0, (scan_x - scan_range) / SECTOR);
			int const maxx = std::min(Across() - 1, (scan_x + scan_range) / SECTOR);
			int const miny = std::max(0, (scan_y - scan_range) / SECTOR);
			int const maxy = std::min(Across() - 1, (scan_y + scan_range) / SECTOR);
			for (int sy = miny; sy <= maxy; sy++) {
				for (int sx = minx; sx <= maxx; sx++) {
					int const cx = sx * SECTOR + SECTOR / 2;
					int const cy = sy * SECTOR + SECTOR / 2;
					if (::Distance(sc, Cell(cx, cy)) <= scan_range + SECTOR / 2) {
						Set_Sector(SeenSector[slot], SumSeen[slot], KIND_SEEN, sy * Across() + sx, Frame + 1);
					}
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
			Set_Mark(techno, slot, 0);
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
		Set_Mark(techno, slot, now);
		AIKnowControl::Note_Seen(house, techno);	// know-2430
		if (techno->RTTI == RTTI_BUILDING) {
			bool const first = ((techno->AIEverSeen >> slot) & 1u) == 0;
			Set_Ever_Seen(techno, slot);
			AI_Log_First_Building(house, techno);
			if (first && searching) {
				AISearchControl::Note_Building(house, techno);
			}
		}
		AI_Log_First_Sight(house, techno);
	}
	AIKnowControl::End_Look(house);	// know-2430
	if (searching) {
		AISearchControl::End_Pass(house);
		AIScoutControl::Update(house, UPDATE_PERIOD);
	}
}

// The sectors holding the start positions of the house's enemies (none in campaign, where no house has a spawn).
static void Enemy_Start_Sectors(HouseClass const * house, std::vector<int> & starts)
{
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * other = Houses[index];
		if (other == NULL || other == house || house->Is_Ally(other) || other->SpawnWaypoint < 0) {
			continue;
		}
		Cell startcell = Scen->Get_Waypoint_Cell((WAYPOINT)other->SpawnWaypoint);
		int sector = Sector_Index(startcell.X, startcell.Y);
		if (sector >= 0) {
			starts.push_back(sector);
		}
	}
}


// The sectors a scout of the house looks at first. In a match whose players stand on numbered starts, that is
// every start the map declares except the house's own and its allies', whoever took it; elsewhere it is each
// enemy's own start as before (none in campaign, Sole Survivor or Horde Defence co-op).
static void Scout_Start_Sectors(HouseClass const * house, std::vector<int> & starts)
{
	GameModeType const & mode = GameModes::Active();
	bool const campaign = Session.Type == GAME_NORMAL;
	bool const horde = !campaign && mode.Horde;
	if (!AITarget::Scout_All_Starts(AIFix::Scout_Enemy_Starts_First(), campaign, !campaign && mode.SoleSurvivor, horde, horde && Horde::Is_Versus())) {
		Enemy_Start_Sectors(house, starts);
		return;
	}
	unsigned declared = 0;
	for (int spot = 0; spot < AITarget::START_POSITIONS; spot++) {
		if (Scen->Is_Valid_Waypoint((WAYPOINT)spot)) {
			declared |= 1u << spot;
		}
	}
	unsigned allied = 0;
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass const * other = Houses[index];
		if (other != NULL && other != house && house->Is_Ally(other) && other->SpawnWaypoint >= 0 && other->SpawnWaypoint < AITarget::START_POSITIONS) {
			allied |= 1u << other->SpawnWaypoint;
		}
	}
	unsigned const mask = AITarget::Possible_Start_Mask(declared, house->SpawnWaypoint, allied);
	for (int spot = 0; spot < AITarget::START_POSITIONS; spot++) {
		if ((mask >> spot) & 1u) {
			Cell startcell = Scen->Get_Waypoint_Cell((WAYPOINT)spot);
			int sector = Sector_Index(startcell.X, startcell.Y);
			if (sector >= 0) {
				starts.push_back(sector);
			}
		}
	}
}


int AIVision::Unseen_Enemy_Starts(HouseClass const * house)
{
	if (house == NULL) {
		return(0);
	}
	const int slot = (int)house->HeapID;
	if (slot < 0 || slot >= HOUSE_SLOTS || SeenSector[slot].empty()) {
		return(0);
	}
	std::vector<int> starts;
	Scout_Start_Sectors(house, starts);
	int count = 0;
	for (size_t i = 0; i < starts.size(); i++) {
		if (SeenSector[slot][starts[i]] == 0) {
			count++;
		}
	}
	return(count);
}


bool AIVision::Pick_Scout_Cell(FootClass const * scout, Cell & result, bool (*avoid)(HouseClass const * house, Cell const & cell))
{
	if (scout == NULL || scout->House == NULL || !Governs(scout->House)) {
		return(false);
	}
	const int slot = (int)scout->House->HeapID;
	if (slot < 0 || slot >= HOUSE_SLOTS) {
		return(false);
	}
	Ensure_Grid(slot);

	// A new house's search sends the unit to a possible start or a re-check first (aisearchctl.h).
	bool const searching = AISearchControl::Runs(scout->House);
	if (searching && (AISearchControl::Pick_Look(scout, result) || AISearchControl::Pick_Secondary(scout, result, avoid))) {
		const int sector = Sector_Index(result.X, result.Y);
		if (sector >= 0) {
			Set_Sector(ClaimedSector[slot], SumSent[slot], KIND_SENT, sector, Frame + 1);
		}
		return(true);
	}

	const Cell mine = scout->Center_Coord().As_Cell();
	const bool flying = (scout->RTTI == RTTI_AIRCRAFT);
	int zone = -1;
	if (!flying) {
		zone = Map.Get_Cell_Zone(mine, scout->TClass->MZone, scout->IsOnBridge);
	}

	/*
	**	The map's start positions other than the house's own and its allies' are the first
	**	places worth looking until they have actually been seen. A new house's search keeps
	**	its own record of the starts, so for it they are ground like any other.
	*/
	std::vector<int> starts;
	if (!searching) {
		Scout_Start_Sectors(scout->House, starts);
	}

	// One synchronised draw per pick for a new house, spread over the sectors by a hash; one per sector otherwise.
	uint32_t const seed = searching ? (uint32_t)Random_Pick(0, 0x7FFF) : 0;

	int bestscore = 0x7FFFFFFF;
	int bestindex = -1;
	Cell bestcell(0, 0);
	int const across = Across();
	for (int sy = 0; sy * SECTOR < Map.Cell_Extent(); sy++) {
		for (int sx = 0; sx * SECTOR < Map.Cell_Extent(); sx++) {
			const int sector = sy * across + sx;
			Cell center(sx * SECTOR + SECTOR / 2, sy * SECTOR + SECTOR / 2);
			if (!Map.In_Local_Radar(center, false)) {
				continue;
			}
			const int seen = SeenSector[slot][sector];
			if (seen != 0 && (Frame + 1 - seen) < REVISIT_FRAMES) {
				continue;
			}
			bool const start = std::find(starts.begin(), starts.end(), sector) != starts.end();
			const int claimed = ClaimedSector[slot][sector];
			if (AITarget::Scout_Claim_Blocks(claimed != 0 && (Frame + 1 - claimed) < CLAIM_FRAMES, seen != 0, start,
				AIFix::Scout_Enemy_Starts_First())) {
				continue;
			}
			if (zone != -1 && Map.Get_Cell_Zone(center, scout->TClass->MZone, false) != zone) {
				continue;
			}
			// The caller's own ground to keep off (a new house's scout keeps away from the bases it found).
			if (avoid != NULL && avoid(scout->House, center)) {
				continue;
			}
			int const jitter = searching ? (int)(AISearch::Jitter(seed, (uint32_t)sector) % 41u) : Random_Pick(0, 40);
			int const score = AITarget::Scout_Score(::Distance(mine, center), seen != 0, start, jitter,
				AIFix::Scout_Enemy_Starts_First());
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
	Set_Sector(ClaimedSector[slot], SumSent[slot], KIND_SENT, bestindex, Frame + 1);
	result = bestcell;
	return(true);
}


int AIVision::Sector_Count(void)
{
	return(Across() * Across());
}

int AIVision::Sectors_Across(void)
{
	return(Across());
}

int AIVision::Sector_At(int cellx, int celly)
{
	return(Sector_Index(cellx, celly));
}

int AIVision::Sector_Size(void)
{
	return(SECTOR);
}

int AIVision::Sector_Seen(int slot, int sector)
{
	if (slot < 0 || slot >= HOUSE_SLOTS || sector < 0 || (size_t)sector >= SeenSector[slot].size()) {
		return(-1);
	}
	return(SeenSector[slot][sector] - 1);
}

int AIVision::Sector_Sent(int slot, int sector)
{
	if (slot < 0 || slot >= HOUSE_SLOTS || sector < 0 || (size_t)sector >= ClaimedSector[slot].size()) {
		return(-1);
	}
	return(ClaimedSector[slot][sector] - 1);
}

void AIVision::Restore_Sector(int slot, int sector, int seen_frame, int sent_frame)
{
	if (slot < 0 || slot >= HOUSE_SLOTS || sector < 0 || sector >= Sector_Count()) {
		return;
	}
	Ensure_Grid(slot);
	SeenSector[slot][sector] = seen_frame >= 0 ? seen_frame + 1 : 0;
	ClaimedSector[slot][sector] = sent_frame >= 0 ? sent_frame + 1 : 0;
}

int AIVision::Mark_Frame(TechnoClass const * object, int slot)
{
	if (object == NULL || slot < 0 || slot >= HOUSE_SLOTS || object->AISeenFrame[slot] == 0) {
		return(-1);
	}
	return(AIBlock::Mark_To_Frame(Frame, Stamp(), object->AISeenFrame[slot]));
}

bool AIVision::Mark_Ever_Seen(TechnoClass const * object, int slot)
{
	return(object != NULL && slot >= 0 && slot < HOUSE_SLOTS && ((object->AIEverSeen >> slot) & 1u) != 0);
}

// The mark put back is the very 16-bit stamp the object carried when the game was saved.
void AIVision::Restore_Mark(TechnoClass * object, int slot, int frame)
{
	if (object == NULL || slot < 0 || slot >= HOUSE_SLOTS) {
		return;
	}
	object->AISeenFrame[slot] = frame < 0 ? (unsigned short)0 : AIBlock::Frame_To_Mark(Frame, Stamp(), frame);
}

void AIVision::Restore_Ever_Seen(TechnoClass * object, int slot, bool seen)
{
	if (object != NULL && slot >= 0 && slot < HOUSE_SLOTS) {
		if (seen) {
			object->AIEverSeen |= (1u << slot);
		} else {
			object->AIEverSeen &= ~(1u << slot);
		}
	}
}

unsigned AIVision::Digest_Seen(int slot) { return(slot >= 0 && slot < HOUSE_SLOTS ? SumSeen[slot] : 0); }
unsigned AIVision::Digest_Sent(int slot) { return(slot >= 0 && slot < HOUSE_SLOTS ? SumSent[slot] : 0); }
unsigned AIVision::Digest_Marks(int slot) { return(slot >= 0 && slot < HOUSE_SLOTS ? SumMarks[slot] : 0); }
unsigned AIVision::Digest_Ever_Seen(int slot) { return(slot >= 0 && slot < HOUSE_SLOTS ? SumEver[slot] : 0); }

void AIVision::Rebuild_Digests(void)
{
	for (int slot = 0; slot < HOUSE_SLOTS; slot++) {
		SumSeen[slot] = 0;
		SumSent[slot] = 0;
		SumMarks[slot] = 0;
		SumEver[slot] = 0;
		for (size_t sector = 0; sector < SeenSector[slot].size(); sector++) {
			if (SeenSector[slot][sector] != 0) {
				SumSeen[slot] ^= AIBlock::Entry_Hash(KIND_SEEN, (unsigned)sector, SeenSector[slot][sector]);
			}
			if (ClaimedSector[slot][sector] != 0) {
				SumSent[slot] ^= AIBlock::Entry_Hash(KIND_SENT, (unsigned)sector, ClaimedSector[slot][sector]);
			}
		}
	}
	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass const * techno = Technos[index];
		if (techno == NULL) {
			continue;
		}
		for (int slot = 0; slot < HOUSE_SLOTS; slot++) {
			if (techno->AISeenFrame[slot] != 0) {
				SumMarks[slot] ^= AIBlock::Entry_Hash(KIND_MARK, techno->ID, techno->AISeenFrame[slot]);
			}
			if (((techno->AIEverSeen >> slot) & 1u) != 0) {
				SumEver[slot] ^= AIBlock::Entry_Hash(KIND_EVER, techno->ID, 1);
			}
		}
	}
}

void AIVision::Forget_Object(TechnoClass const * object)
{
	if (object == NULL) {
		return;
	}
	AISearchControl::Note_Gone(object);
	AIKnowControl::Note_Gone(object);	// know-2430
	TechnoClass * techno = const_cast<TechnoClass *>(object);
	for (int slot = 0; slot < HOUSE_SLOTS; slot++) {
		Set_Mark(techno, slot, 0);
		if (((techno->AIEverSeen >> slot) & 1u) != 0) {
			SumEver[slot] ^= AIBlock::Entry_Hash(KIND_EVER, techno->ID, 1);
		}
	}
	techno->AIEverSeen = 0;
}
