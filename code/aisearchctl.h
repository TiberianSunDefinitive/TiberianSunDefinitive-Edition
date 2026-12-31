/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "aisearch.h"
#include "keepstate.h"

class Cell;
class FootClass;
class HouseClass;
class TechnoClass;
class TechnoTypeClass;
class TeamClass;

/*
 * The engine side of the search of stage 1a: keeps each "new" computer house's search record (aisearch.h) up to date
 * from its sight (AIVision), saves it in the memory block as record SRCH and answers where a scout looks next and
 * which enemy the house picks. Everything here is simulation: it runs on every machine alike, reads only what the
 * house saw, and does nothing for a house AIFix::New_Search refuses.
 */
namespace AISearchControl
{
	/// Does the search run for the house: AIFix::New_Search and a memory slot (HeapID below AIVision::HOUSE_SLOTS)?
	bool Runs(HouseClass const * house);

	/// Empties every record (new scenario).
	void Reset(void);

	/// The travel table as far as it is filled (keepstate.h). The records are saved.
	std::function<void()> Keep_Table(void);

	/// Start of the house's vision pass. True when the search runs and its record is set up, so that the calls
	/// below until End_Pass count.
	bool Begin_Pass(HouseClass * house);

	/// One of the house's lookers, at cell x,y with this sight range in cells.
	void Note_Looker(HouseClass * house, TechnoClass const * looker, int x, int y, int range);

	/// End of the vision pass: applies the looks, ends a round, updates the guess and the bases.
	void End_Pass(HouseClass * house);

	/// The house's vision saw an enemy building for the first time.
	void Note_Building(HouseClass const * house, TechnoClass const * building);

	/// The house was hit by attacker.
	void Note_Attacker(TechnoClass const * attacker, HouseClass const * victim);

	/// An object is being deleted: a scout of a house dies, or a building dies within a house's sight.
	void Note_Gone(TechnoClass const * object);

	/// A dedicated scout of the house was hit and turns back: a loss for the replacement back-off.
	void Note_Turned_Back(HouseClass const * house, TechnoClass const * scout);

	/// A scout of the house is dying (strength 0) and its team already let go of it: its death is counted now, once;
	/// the deletion of the object later finds no entry.
	void Note_Scout_Died(HouseClass const * house, TechnoClass const * scout);

	/// Where the search sends a dedicated scout of a new house next: a possible start, or a re-check of a found base.
	/// False for any other unit, or when the search has no such place and the caller picks other ground.
	bool Pick_Look(FootClass const * scout, Cell & result);

	/// A dedicated scout's leg to a start ended (standing: it stands) and the start was not looked at: when the start lies
	/// in another zone now (walls, buildings) and the scout stands as near as it got, what it sees from there decides (an
	/// enemy wall: probably taken; else unconfirmed; never empty) and true is returned. A seer standing so settles the
	/// walls with its whole sight if it sees over them and has the start in it, else leaves its need to the round reset.
	/// False for a failed leg.
	bool Leg_Ended(FootClass const * scout, bool standing);

	/// Counts of the match-end summary (output only: kept apart from the saved record, so they count from the last load).
	enum : int
	{
		COUNT_RETRY = 0,
		COUNT_STUCK_SAME_LEG,
		COUNT_STUCK_NOT_MOVING,
		COUNT_STUCK_CANNOT_DEPLOY,
		COUNT_SEER_WANT,
		COUNT_SEER_SENT,
		COUNT_SEER_DEPLOY,
		COUNT_SEER_NONE,
		COUNT_MAX
	};

	/// Adds one to a count of the house's summary.
	void Count(HouseClass const * house, int what);

	/// A dedicated scout of the house is stuck (why: "same_leg" or "not_moving"; stood: frames on one cell): logged
	/// (SCOUTSTUCK) and counted as a scout that turned back without news. The caller lets it go.
	void Note_Stuck(HouseClass const * house, TechnoClass const * scout, char const * why, int stood);

	/// The radius in cells of the sensor array a unit type deploys into, 0 for a type that is no mobile sensor.
	int Sensor_Radius(TechnoTypeClass const * type);

	/// The NEED_ bits (aisearch.h) a unit of the type settles as a second look: an aircraft or a type whose sight walls
	/// do not stop settles walls, a mobile sensor a cloak. Found by the types' properties, never by name.
	int Seer_Does(TechnoTypeClass const * type);

	/// The pick of HouseClass::Expert_AI for a house the search runs for: the owner of the found base nearest home
	/// once one is found (the anger toward it raised just past the current enemy's when the find changes); until
	/// then the first house that is still an enemy. False for a house the search does not run for.
	bool Pick_Enemy(HouseClass * house);

	/// The enemy the search picks for the house: the owner of the found base nearest home, else -1 (none found).
	int Found_Enemy(HouseClass const * house);

	/// The start spot of the best guess, -1 when none. Read only.
	int Guess(HouseClass const * house);

	/// The house's record, NULL when it has none. Read only.
	AISearch::Record const * Record_Of(HouseClass const * house);

	/// The house's record for a change (its digest is recomputed), NULL when it has none.
	AISearch::Record * Edit_Record(HouseClass const * house);

	/// The cell the house calls home (its start, or its centre when it holds none). False without a record.
	bool Home_Cell(HouseClass const * house, Cell & result);

	/// Is an enemy house that still plays not found yet (no base of it found)?
	bool Enemy_Unfound(HouseClass const * house);

	/// Where an attack team (team, with its leader unit) or a hunter (team NULL) of a new house that knows of
	/// nothing goes: the found base nearest home, else the best guess; a team takes the best guess no other team of
	/// the house claimed lately, and claims it. False when there is no such place, or when the unit already stands
	/// at it (at_goal), so the caller picks other ground or ends the step.
	bool Follow_Goal(FootClass const * unit, TeamClass const * team, Cell & result, bool & at_goal);

	/// Is the cell within the reach of a base the house found and has not seen gone (its scout keeps off it)?
	bool Near_Found_Base(HouseClass const * house, Cell const & cell);

	// --- tactics-2441: Stage 1b Tiberium field list (saved in TACT) and secondary search ---
	int Field_Count(HouseClass const * house);
	bool Field_At(HouseClass const * house, int index, Cell & cell);
	bool Pick_Secondary(FootClass const * scout, Cell & result, bool (*avoid)(HouseClass const * house, Cell const & cell));

	/// The SEARCHSUM line of the match summary for a house with a record ("" without one).
	void Summary(HouseClass const * house, char * buffer, int size);
}
