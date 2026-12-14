/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "aisight.h"

class Cell;
class FootClass;
class HouseClass;
class TeamClass;
class TechnoClass;
class TechnoTypeClass;

/*
 * Stage 5 of the computer-player overhaul, "knowing only what it found" (plan-ai-overhaul-v2.md), with the sightings
 * list of part 1b. For a "new" house where the search runs (AIFix::New_Search) and AINewKnow= is on, the computer
 * decides from what it saw instead of what the game knows:
 * - the sightings list (aisight.h), saved as the memory record SGHT;
 * - the places it last saw each enemy object, and the places it was fired on from (record KNOW);
 * - what it has seen each enemy own, for the "enemy owns at least N" AI triggers (record KNOW);
 * - power and money evidence it saw (a powered structure seen dark, a power plant seen destroyed, storage seen),
 *   for the power and money AI triggers (record KNOW).
 * Every other house decides as before. Simulation code: whole numbers, no random numbers, fixed order. Every
 * decision writes a KNOW line to the decision log.
 */
namespace AIKnowControl
{
	/// Does stage 5 run for the house?
	bool Runs(HouseClass const * house);

	/// The house's sightings list, nullptr when stage 5 does not run for it. Read only; stage 6 reads it.
	AISight::List const * Sightings(HouseClass const * house);

	/*
	 * The vision pass of a house (aivision.cpp), every few frames: Begin_Look, Note_Seen for every object of another
	 * house in its sight (stealth that hides it excluded), End_Look.
	 */
	void Begin_Look(HouseClass const * house);
	void Note_Seen(HouseClass const * house, TechnoClass const * object);
	void End_Look(HouseClass const * house);

	/// The attacker hit the victim house (AIVision::Note_Attacker). True when stage 5 handled it: a unit that fired
	/// is not marked as known wherever it goes; its place becomes a sighting and it stays known only near that place.
	bool Note_Attacker(TechnoClass const * attacker, HouseClass const * victim);

	/// Is the object known to the house only because it fired on it from near where it stands now?
	bool Fired_Known(TechnoClass const * object, HouseClass const * by);

	/// An object is being deleted (TechnoClass destructor, through AIVision::Forget_Object): members only.
	void Note_Gone(TechnoClass const * object);

	/// One of the house's scouts died at the cell (the search's scout record).
	void Note_Scout_Died(HouseClass const * house, int x, int y, int object);

	/*
	 * The AI trigger conditions (aitrig.cpp). Each returns true when stage 5 answered for the house, from what it saw,
	 * with the answer in result; false (result untouched) when the game's own test applies.
	 */
	bool Enemy_Owns(HouseClass const * house, HouseClass const * enemy, TechnoTypeClass const * type, int condition, int number, bool & result);
	bool Enemy_Power(HouseClass const * house, HouseClass const * enemy, bool red, bool & result);
	bool Enemy_Money(HouseClass const * house, HouseClass const * enemy, int condition, int number, bool & result);

	/// Where the house last saw a unit (the later of its last sighting and its last shot, AISight::Latest), without a
	/// log line. False when stage 5 with AIKnowLastSeen= does not decide for the house, or the object is a structure
	/// (use where it is); true with cell CELL_NONE when the house has no place for it (it does not know where it is).
	bool Last_Seen_Cell(HouseClass const * house, TechnoClass const * object, Cell & cell);

	/// Where a superweapon of the house aims at target: the cell it last saw the object at (Last_Seen_Cell), with a
	/// log line. False when stage 5 does not decide (aim at the object); true with cell CELL_NONE when the house has
	/// no place for it (the caller does not fire).
	bool Aim_Cell(HouseClass const * house, TechnoClass const * target, Cell & cell);

	/// The danger the house knows of at a cell (its own decisions only; harvester routes keep the game's threat map).
	/// False when stage 5 does not run (use the game's map).
	bool Danger(HouseClass const * house, Cell const & cell, int & danger);

	/// The middle of the enemy structures the house has found. False when stage 5 does not run for it; true with
	/// found false when it has found none.
	bool Found_Base_Center(HouseClass const * house, HouseClass const * enemy, Cell & cell, bool & found);

	/*
	 * The team's attack step holds team.MissionTarget: picked this frame (picked true, right after the pick) or held
	 * from an earlier frame (picked false, before the pick). A unit the house does not have in sight now is aimed at
	 * where it was last seen. The team keeps the unit as its target while it walks there (true: the step waits, no
	 * re-pick, no Coordinate_Attack); move orders are given once, when the walk starts, never again while the leader
	 * is under way. The target is given up (cleared, false) when the leader is at the place, when the leader stopped
	 * short of it, or when the house has no place for the unit; a place given up at is forgotten. In sight again:
	 * false, the step attacks as before. False with nothing done for any other team or target.
	 */
	bool Team_Target(TeamClass & team, FootClass const * leader, bool picked);

	/// The counts for the match-end summary line of the house.
	void Log_Match_End(HouseClass const * house);
}
