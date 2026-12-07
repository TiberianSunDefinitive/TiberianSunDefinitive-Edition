/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The decisions of the unit stances (stance.h) and the objectives the aggressive stance leaves alone (objective.h).

#include "objective.h"
#include "stance.h"

#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int main()
{
	Check(STANCE_GUARD == 0, "guard is the zero default");
	Check(Stance::Is_Valid(0) && Stance::Is_Valid(3) && !Stance::Is_Valid(4) && !Stance::Is_Valid(-1), "only the four stances are valid");

	Check(Stance::Pressed(STANCE_HOLD_GROUND, 3, 1) == STANCE_HOLD_GROUND, "a command sets its stance when some units lack it");
	Check(Stance::Pressed(STANCE_HOLD_GROUND, 3, 3) == STANCE_GUARD, "pressed again with all holding it returns to guard");
	Check(Stance::Pressed(STANCE_AGGRESSIVE, 0, 0) == STANCE_AGGRESSIVE, "an empty selection does not toggle");
	Check(Stance::Pressed(STANCE_GUARD, 2, 2) == STANCE_GUARD, "the guard command always gives guard");

	Check(Stance::After_Stop(STANCE_HOLD_GROUND) == STANCE_GUARD && Stance::After_Stop(STANCE_HOLD_FIRE) == STANCE_GUARD
		&& Stance::After_Stop(STANCE_AGGRESSIVE) == STANCE_GUARD, "stop puts every stance on guard");

	Check(!Stance::Acquires_Targets(STANCE_HOLD_FIRE), "hold fire picks no targets");
	Check(Stance::Acquires_Targets(STANCE_GUARD) && Stance::Acquires_Targets(STANCE_AGGRESSIVE) && Stance::Acquires_Targets(STANCE_HOLD_GROUND),
		"the other stances pick targets");
	Check(Stance::Hunts_In_Sight(STANCE_AGGRESSIVE) && !Stance::Hunts_In_Sight(STANCE_GUARD) && !Stance::Hunts_In_Sight(STANCE_HOLD_GROUND),
		"only aggressive hunts what it sees");
	Check(Stance::Engages_Buildings(STANCE_GUARD, true) && Stance::Engages_Buildings(STANCE_HOLD_GROUND, true)
		&& Stance::Engages_Buildings(STANCE_AGGRESSIVE, true) && !Stance::Engages_Buildings(STANCE_HOLD_FIRE, true),
		"definitive guard, hold ground and aggressive engage structures; hold fire does not");
	Check(!Stance::Engages_Buildings(STANCE_GUARD, false) && !Stance::Engages_Buildings(STANCE_HOLD_GROUND, false)
		&& Stance::Engages_Buildings(STANCE_AGGRESSIVE, false),
		"classic guard and hold ground leave structures alone");
	Check(!Stance::Engages_Buildings(STANCE_GUARD, true, true) && !Stance::Engages_Buildings(STANCE_HOLD_GROUND, true, true)
		&& Stance::Engages_Buildings(STANCE_AGGRESSIVE, true, true) && !Stance::Engages_Buildings(STANCE_HOLD_FIRE, true, true),
		"campaign (GAME_NORMAL) guard and hold ground leave unarmed structures alone even under definitive rules");

	Check(!Stance::Answers_Fire(STANCE_HOLD_FIRE, true), "hold fire does not return fire in range");
	Check(Stance::Answers_Fire(STANCE_HOLD_GROUND, true) && !Stance::Answers_Fire(STANCE_HOLD_GROUND, false), "hold ground answers only a shooter in range");
	Check(Stance::Answers_Fire(STANCE_GUARD, false) && Stance::Answers_Fire(STANCE_AGGRESSIVE, false), "guard and aggressive answer fire from afar");

	// Fighting back (item 35): a unit answers in every stance but hold fire whenever it is free to.
	using Stance::Free_To_Answer;
	Check(Free_To_Answer(true, false, false, false), "a guarding unit with no target answers fire");
	Check(Free_To_Answer(false, true, false, false), "a unit whose move just ended answers fire");
	Check(!Free_To_Answer(false, false, false, false), "a unit carrying out a move keeps to it");
	Check(Free_To_Answer(true, false, true, false), "a unit busy with a target it cannot reach turns to the shooter");
	Check(!Free_To_Answer(true, false, true, true), "a unit firing on a target in reach keeps it");
	for (int stance = 0; stance < STANCE_COUNT; stance++) {
		bool const free = Free_To_Answer(true, false, false, false);
		bool const near = free && Stance::Answers_Fire((StanceType)stance, true);
		bool const far = free && Stance::Answers_Fire((StanceType)stance, false);
		bool const want_near = stance != STANCE_HOLD_FIRE;
		bool const want_far = stance == STANCE_GUARD || stance == STANCE_AGGRESSIVE;
		char what[96];
		std::snprintf(what, sizeof(what), "stance %d answers a shooter in range %s, out of range %s", stance, want_near ? "yes" : "no", want_far ? "yes" : "no");
		Check(near == want_near && far == want_far, what);
	}

	// Crushing (item 38).
	using Stance::Drives_Over;
	Check(Drives_Over(true, STANCE_GUARD, true, true) && Drives_Over(true, STANCE_AGGRESSIVE, true, true), "an attacking crusher drives over enemy infantry");
	Check(!Drives_Over(false, STANCE_GUARD, true, true), "not with PlayerAutoCrush off");
	Check(!Drives_Over(true, STANCE_HOLD_GROUND, true, true) && !Drives_Over(true, STANCE_HOLD_FIRE, true, true), "never holding ground or holding fire");
	Check(!Drives_Over(true, STANCE_GUARD, false, true), "not when only guarding");
	Check(!Drives_Over(true, STANCE_GUARD, true, false), "never a friend, neutral or civilian");

	Check(Stance::Stays_Put(STANCE_HOLD_GROUND) && !Stance::Stays_Put(STANCE_GUARD) && !Stance::Stays_Put(STANCE_HOLD_FIRE), "only hold ground refuses to step aside");
	Check(Stance::Drops_Far_Target(STANCE_HOLD_GROUND, false), "hold ground drops a target out of range");
	Check(!Stance::Drops_Far_Target(STANCE_HOLD_GROUND, true), "an ordered attack is still carried out");
	Check(!Stance::Drops_Far_Target(STANCE_AGGRESSIVE, false), "aggressive keeps its target");
	Check(Stance::Holds_Place(STANCE_GUARD, true) && Stance::Holds_Place(STANCE_HOLD_GROUND, false) && !Stance::Holds_Place(STANCE_GUARD, false), "hold ground and a sticky post keep their place");
	Check(Stance::Drops_Far_Target(STANCE_GUARD, false, true) && Stance::Drops_Far_Target(STANCE_AGGRESSIVE, false, true), "a unit answering from a sticky post drops a shooter that leaves range");
	Check(!Stance::Drops_Far_Target(STANCE_GUARD, true, true), "an ordered attack from a sticky post is carried out");
	Check(Stance::Walks_To_Shooter(STANCE_GUARD, false) && Stance::Walks_To_Shooter(STANCE_AGGRESSIVE, false), "guard and aggressive walk to a shooter out of range");
	Check(!Stance::Walks_To_Shooter(STANCE_GUARD, true) && !Stance::Walks_To_Shooter(STANCE_AGGRESSIVE, true), "never from a sticky post");
	Check(!Stance::Walks_To_Shooter(STANCE_HOLD_GROUND, false) && !Stance::Walks_To_Shooter(STANCE_HOLD_FIRE, false), "never holding ground or holding fire");
	Check(Stance::Is_Ordered_Attack(true, true), "an attack order being carried out is ordered");
	Check(!Stance::Is_Ordered_Attack(true, false), "a target taken up in guard after an attack order is not ordered");
	Check(!Stance::Is_Ordered_Attack(false, true), "an attack taken up by itself is not ordered");

	Check(Stance::Scan_Range(STANCE_AGGRESSIVE, 8, 10) == 10, "aggressive looks as far as its sight");
	Check(Stance::Scan_Range(STANCE_AGGRESSIVE, 12, 10) == 12, "it never looks less far than the usual scan");
	Check(Stance::Scan_Range(STANCE_GUARD, 8, 10) == 8, "guard keeps the usual scan");

	Check(Stance::Mark(STANCE_HOLD_GROUND) == 'H' && Stance::Mark(STANCE_HOLD_FIRE) == 'F', "hold ground and hold fire have a letter");
	Check(Stance::Mark(STANCE_GUARD) == 0 && Stance::Mark(STANCE_AGGRESSIVE) == 0, "guard and aggressive have none");

	// Objectives (item 39): what a trigger on an object's own tag watches, and which events count a house's losses.
	Check(Objective::Event_Watches_Object(TEVENT_DESTROYED, false) && Objective::Event_Watches_Object(TEVENT_SPIED, true), "a tag watching its object's loss marks an objective");
	Check(Objective::Event_Watches_Object(TEVENT_PLAYER_ENTERED, true) && !Objective::Event_Watches_Object(TEVENT_PLAYER_ENTERED, false), "entering counts for a structure only");
	Check(!Objective::Event_Watches_Object(TEVENT_TIME, false) && !Objective::Event_Watches_Object(TEVENT_DISCOVERED, false), "a timer or discovery is no objective");
	Check(Objective::Event_Counts_Losses(TEVENT_ALL_DESTROYED) && Objective::Event_Counts_Losses(TEVENT_NBUILDINGS_DESTROYED), "loss counts protect a house");
	Check(Objective::Event_Names_House(TEVENT_UNITS_DESTROYED) && !Objective::Event_Names_House(TEVENT_NUNITS_DESTROYED), "the all-destroyed kinds name the house");
	Check(Stance::Shows_Mark('H', true, true, true), "the owner sees the mark");
	Check(!Stance::Shows_Mark('H', false, true, true), "others do not see the mark");
	Check(!Stance::Shows_Mark(0, true, true, true), "no mark on guard");
	Check(!Stance::Shows_Mark('H', true, false, true), "no mark on a dead unit");
	Check(!Stance::Shows_Mark('H', true, true, false), "no mark underground");
	using Stance::Target_Tier;
	using Stance::Target_Tier_Bonus;
	Check(Target_Tier(true, false, false, true) == Stance::TIER_UNIT_OR_DEFENSE, "a vehicle or aircraft is top tier");
	Check(Target_Tier(false, false, true, true) == Stance::TIER_UNIT_OR_DEFENSE, "an armed structure is top tier");
	Check(Target_Tier(false, true, false, true) == Stance::TIER_INFANTRY, "infantry is the second tier");
	Check(Target_Tier(false, false, false, true) == Stance::TIER_STRUCTURE, "an unarmed structure is the third tier");
	Check(Target_Tier(true, false, false, false) == Stance::TIER_UNHURTABLE && Target_Tier(false, true, false, false) == Stance::TIER_UNHURTABLE,
		"a target the weapon cannot hurt falls to the last tier");
	Check(Target_Tier_Bonus(Stance::TIER_UNIT_OR_DEFENSE) > Target_Tier_Bonus(Stance::TIER_INFANTRY)
		&& Target_Tier_Bonus(Stance::TIER_INFANTRY) > Target_Tier_Bonus(Stance::TIER_STRUCTURE)
		&& Target_Tier_Bonus(Stance::TIER_STRUCTURE) > Target_Tier_Bonus(Stance::TIER_UNHURTABLE), "the bonus follows the tier order");
	Check(Target_Tier_Bonus(Stance::TIER_INFANTRY) + 0 - Target_Tier_Bonus(Stance::TIER_STRUCTURE) > 1000000
		&& Target_Tier_Bonus(Stance::TIER_UNIT_OR_DEFENSE) < 2000000000, "a tier gap outweighs any threat score and fits an int");
	// A near infantry unit (high threat) against a far tank (low threat): the tank still ranks first.
	Check(Target_Tier_Bonus(Stance::TIER_UNIT_OR_DEFENSE) + 100000 > Target_Tier_Bonus(Stance::TIER_INFANTRY) + 9000000,
		"a far tank outranks a near infantry unit");
	return(Failures == 0 ? 0 : 1);
}
