/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The decisions of the unit stances (stance.h).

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

	Check(!Stance::Answers_Fire(STANCE_HOLD_FIRE, true), "hold fire does not return fire in range");
	Check(Stance::Answers_Fire(STANCE_HOLD_GROUND, true) && !Stance::Answers_Fire(STANCE_HOLD_GROUND, false), "hold ground answers only a shooter in range");
	Check(Stance::Answers_Fire(STANCE_GUARD, false) && Stance::Answers_Fire(STANCE_AGGRESSIVE, false), "guard and aggressive answer fire from afar");

	Check(Stance::Stays_Put(STANCE_HOLD_GROUND) && !Stance::Stays_Put(STANCE_GUARD) && !Stance::Stays_Put(STANCE_HOLD_FIRE), "only hold ground refuses to step aside");
	Check(Stance::Drops_Far_Target(STANCE_HOLD_GROUND, false), "hold ground drops a target out of range");
	Check(!Stance::Drops_Far_Target(STANCE_HOLD_GROUND, true), "an ordered attack is still carried out");
	Check(!Stance::Drops_Far_Target(STANCE_AGGRESSIVE, false), "aggressive keeps its target");
	Check(Stance::Is_Ordered_Attack(true, true), "an attack order being carried out is ordered");
	Check(!Stance::Is_Ordered_Attack(true, false), "a target taken up in guard after an attack order is not ordered");
	Check(!Stance::Is_Ordered_Attack(false, true), "an attack taken up by itself is not ordered");

	Check(Stance::Scan_Range(STANCE_AGGRESSIVE, 8, 10) == 10, "aggressive looks as far as its sight");
	Check(Stance::Scan_Range(STANCE_AGGRESSIVE, 12, 10) == 12, "it never looks less far than the usual scan");
	Check(Stance::Scan_Range(STANCE_GUARD, 8, 10) == 8, "guard keeps the usual scan");

	Check(Stance::Mark(STANCE_AGGRESSIVE) == 'A' && Stance::Mark(STANCE_HOLD_GROUND) == 'H' && Stance::Mark(STANCE_HOLD_FIRE) == 'F'
		&& Stance::Mark(STANCE_GUARD) == 0, "each stance but guard has a letter");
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
