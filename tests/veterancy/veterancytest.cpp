/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The veterancy ladder (veteranlogic.h) under both rule sets.

#include "veteranlogic.h"

#include <cstdio>
#include <initializer_list>
#include <limits>

using namespace VeteranLogic;

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

// Kills of the killer's own price until the rank is reached; 0 if it never is within 100.
static int Kills_To(RankType rank, double ratio, double cap)
{
	double experience = 0;
	for (int kill = 1; kill <= 100; kill++) {
		experience = Add_Kill(experience, 120, 120, ratio, cap);
		bool reached = false;
		switch (rank) {
			case RANK_VETERAN: reached = Is_Veteran(experience); break;
			case RANK_ELITE: reached = Is_Elite(experience); break;
			default: reached = Rank_Of(experience) == rank; break;
		}
		if (reached) {
			return kill;
		}
	}
	return 0;
}

static AbilityFlagsType Abilities(std::initializer_list<AbilityType> list)
{
	AbilityFlagsType flags;
	for (AbilityType ability : list) {
		flags[ability] = true;
	}
	return flags;
}

static bool Same(AbilityFlagsType const & a, AbilityFlagsType const & b)
{
	for (int index = ABILITY_FIRST; index < ABILITY_COUNT; index++) {
		if (a[AbilityType(index)] != b[AbilityType(index)]) return false;
	}
	return true;
}

// The rank bonuses (rules [General] RankBonuses=, the class lists of the Definitive rules) and the
// arithmetic of the gain sites, with the Definitive values as the owner set them on 2026-12-11
// (Yuri's Revenge's): VeteranCombat 0.1, VeteranArmor 0.5, VeteranSpeed 0.2, VeteranROF 0.667,
// VeteranSight 0.
static void Rank_Bonus_Tests()
{
	// The gate (TechnoClass::Has_Ability): a veteran its veteran list, an elite either list.
	Check(!Rank_Has(false, false, true, true), "dumbass and rookie hold no ability, whatever the lists say");
	Check(Rank_Has(true, false, true, false) && !Rank_Has(true, false, false, true), "a veteran holds its veteran list only");
	Check(Rank_Has(false, true, true, false) && Rank_Has(false, true, false, true) && !Rank_Has(false, true, false, false), "an elite holds either list");

	// The fold. The vehicle class lists of the Definitive rules, over a stock elite list (TTNK SENSORS).
	AbilityFlagsType const vehicle_veteran = Abilities({ABILITY_FIREPOWER, ABILITY_STRONGER, ABILITY_FASTER});
	AbilityFlagsType const vehicle_elite = Abilities({ABILITY_ROF, ABILITY_SELF_HEAL});
	{
		AbilityFlagsType veteran;
		AbilityFlagsType elite = Abilities({ABILITY_SENSORS});
		Fold_Bonuses(false, true, veteran, elite, vehicle_veteran, vehicle_elite);
		Check(Same(veteran, AbilityFlagsType()) && Same(elite, Abilities({ABILITY_SENSORS})), "RankBonuses=no (rules or mode): the type keeps its own lists");
		Fold_Bonuses(true, false, veteran, elite, vehicle_veteran, vehicle_elite);
		Check(Same(veteran, AbilityFlagsType()) && Same(elite, Abilities({ABILITY_SENSORS})), "a type that cannot earn a rank (Trainable=no) gets no bonuses");
		Fold_Bonuses(true, true, veteran, elite, vehicle_veteran, vehicle_elite);
		Check(Same(veteran, vehicle_veteran), "on: the veteran list becomes the class bonus list");
		Check(Same(elite, Abilities({ABILITY_SENSORS, ABILITY_ROF, ABILITY_SELF_HEAL})), "on: the stock elite ability stays beside the bonuses");
		Fold_Bonuses(true, true, veteran, elite, vehicle_veteran, vehicle_elite);
		Check(Same(veteran, vehicle_veteran) && Same(elite, Abilities({ABILITY_SENSORS, ABILITY_ROF, ABILITY_SELF_HEAL})), "a second fold changes nothing");
		Check(!Rank_Has(false, false, veteran[ABILITY_FIREPOWER], elite[ABILITY_FIREPOWER]), "a folded rookie still holds nothing");
		Check(Rank_Has(true, false, veteran[ABILITY_FIREPOWER], elite[ABILITY_FIREPOWER]) && !Rank_Has(true, false, veteran[ABILITY_ROF], elite[ABILITY_ROF]), "a folded veteran: firepower, not yet rate of fire");
		Check(Rank_Has(false, true, veteran[ABILITY_FIREPOWER], elite[ABILITY_FIREPOWER]) && Rank_Has(false, true, veteran[ABILITY_ROF], elite[ABILITY_ROF]), "a folded elite: firepower and rate of fire");
	}
	{
		// The harvester's own lists (VeteranBonuses=STRONGER, EliteBonuses=none) replace the class's.
		AbilityFlagsType const own_veteran = Abilities({ABILITY_STRONGER});
		AbilityFlagsType const none;
		Check(Same(Bonus_List(true, own_veteran, vehicle_veteran), own_veteran) && Same(Bonus_List(true, none, vehicle_elite), none), "a type's own bonus list replaces its class's, none included");
		Check(Same(Bonus_List(false, own_veteran, vehicle_veteran), vehicle_veteran), "a type without its own list takes its class's");
		AbilityFlagsType veteran;
		AbilityFlagsType elite;
		Fold_Bonuses(true, true, veteran, elite, Bonus_List(true, own_veteran, vehicle_veteran), Bonus_List(true, none, vehicle_elite));
		Check(Same(veteran, own_veteran) && Same(elite, none), "a harvester at rank is only tougher");
	}

	// Each gain site's expression, moved verbatim: the helper equals the old expression for every input tried.
	double const combat = 0.1, armor = 0.5, speed = 0.2, rof = 0.667, sight = 0.0;
	bool verbatim = true;
	for (int value = 0; value <= 2000; value++) {
		int old_delay = value; old_delay = (1.0 / (rof + 1.0)) * old_delay;
		int old_speed = value; old_speed *= (1 + speed);
		int old_sight = value; old_sight *= sight + 1;
		int old_sight_half = value; old_sight_half *= 0.5 + 1;
		verbatim = verbatim && Rof_Delay(value, rof) == old_delay;
		verbatim = verbatim && Firepower(value, combat) == (int)((combat + 1.0) * value) && Firepower(value, 0.25) == (int)((0.25 + 1.0) * value);
		verbatim = verbatim && Armor_Damage(value, armor) == (int)(1.0 / (armor + 1.0) * (double)value);
		verbatim = verbatim && Speed(value, speed) == old_speed;
		verbatim = verbatim && Sight_Range(value, sight) == old_sight && Sight_Range(value, 0.5) == old_sight_half;
		double old_share = value * 0.37; old_share /= armor + 1.0;
		verbatim = verbatim && Armor_Share(value * 0.37, armor) == old_share && Firepower_Bias(value * 0.01, combat) == value * 0.01 * (combat + 1.0);
	}
	Check(verbatim, "every gain helper equals its site's old expression (0 to 2000)");

	// The reference units (design section 5.3, recomputed with the owner's values).
	Check(Firepower(8, combat) == 8 && Firepower(15, combat) == 16, "rifleman: minigun 8 stays 8 (8.8 truncates), elite carbine 15 -> 16");
	Check(Firepower(70, combat) == 77 && Firepower(36, combat) == 39 && Firepower(50, combat) == 55, "Titan 120mm 70 -> 77; Tick Tank 90mm 36 -> 39, elite 120mmx 50 -> 55");
	Check(Firepower(30, combat) == 33 && Firepower(150, combat) == 165, "Orca Hellfire 30 -> 33; artillery 155mm 150 -> 165");
	Check(Armor_Damage(8, armor) == 5 && Armor_Damage(70, armor) == 46 && Armor_Damage(1, armor) == 0, "damage taken: 8 -> 5, 70 -> 46 (the site then raises 0 to 1)");
	Check(Rof_Delay(21, rof) == 12 && Rof_Delay(23, rof) == 13 && Rof_Delay(80, rof) == 47 && Rof_Delay(82, rof) == 49, "elite reload: 21-23 -> 12-13 frames, 80-82 -> 47-49");
	Check(Rof_Delay(50, rof) == 29 && Rof_Delay(110, rof) == 65 && Rof_Delay(112, rof) == 67, "elite reload: 50 -> 29, 110-112 -> 65-67");
	Check(Speed(12, speed) == 14 && Speed(10, speed) == 12 && Speed(15, speed) == 18, "speed: 12 -> 14, 10 -> 12, 15 -> 18");
	Check(Sight_Range(5, sight) == 5 && Sight_Range(8, sight) == 8, "VeteranSight 0: sight unchanged");
	Check(Rank_Sight(6, -1, -1, true, false) == 6 && Rank_Sight(6, -1, -1, false, true) == 6, "unset rank sight keys keep Sight=");
	Check(Rank_Sight(6, 8, 9, false, false) == 6, "a rookie ignores both rank sight keys");
	Check(Rank_Sight(6, 8, 9, true, false) == 8 && Rank_Sight(6, 8, 9, false, true) == 9, "each rank uses its own key");
	Check(Rank_Sight(6, 8, -1, false, true) == 8 && Rank_Sight(6, -1, 9, true, false) == 6, "an elite falls back to the veteran key, never the reverse");
	Check(Rank_Sight(6, 0, 0, true, false) == 6 && Rank_Sight(6, 8, 0, false, true) == 8, "a rank sight of zero is unset");

	// The Armory (GrantsVeterancy=1 each): a cap of 3 (the Definitive rules' with bonuses on) makes one or two veteran and three elite.
	Check(Granted_Rank(0, 3, 2) == 0 && Granted_Rank(1, 3, 2) == 1 && Granted_Rank(2, 3, 2) == 1 && Granted_Rank(3, 3, 2) == 2 && Granted_Rank(5, 3, 2) == 2, "Definitive Armory: one or two veteran, three elite");
	Check(Granted_Rank(1, 2, 2) == 1 && Granted_Rank(2, 2, 2) == 2 && Granted_Rank(3, 2, 2) == 2, "a cap of two is the old ladder: one veteran, two elite");
	Check(Granted_Rank(1, 1, 2) == 1 && Granted_Rank(3, 1, 2) == 1 && Granted_Rank(3, 0, 2) == 0, "a cap of one stops at veteran; zero gives nothing");
	Check(Granted_Rank(3, 3, 1) == 1, "never above the experience ceiling (VeteranCap 1)");

	// The Armory ladder follows the rank bonus switch (Granted_Cap, set at the start of a scenario).
	// Staged Definitive rules: GrantedVeterancyCap=2, RankBonusesGrantedVeterancyCap=3. A house's
	// levels are its Armories (GrantsVeterancy=1 each), clamped to the cap (HouseClass::Granted_Veterancy).
	auto armory = [](bool rules_on, bool mode_on, int armories) {
		int const cap = Granted_Cap(Bonuses_On(rules_on, mode_on), 2, 3);
		return Granted_Rank(std::clamp(armories, 0, cap), cap, 2);
	};
	Check(Bonuses_On(true, true) && !Bonuses_On(false, true) && !Bonuses_On(true, false) && !Bonuses_On(false, false), "bonuses need both the rules and the mode");
	Check(armory(true, true, 1) == 1 && armory(true, true, 2) == 1 && armory(true, true, 3) == 2 && armory(true, true, 4) == 2, "bonuses on: one and two Armories veteran, three elite");
	Check(armory(false, true, 0) == 0 && armory(false, true, 1) == 1 && armory(false, true, 2) == 2 && armory(false, true, 3) == 2, "RankBonuses=no: one Armory veteran, two elite (26.12.12)");
	Check(armory(true, false, 1) == 1 && armory(true, false, 2) == 2 && armory(true, false, 3) == 2, "Horde Defence (the mode's RankBonuses=no): one veteran, two elite (26.12.12)");
	Check(Granted_Cap(true, 2, -1) == 2 && Granted_Cap(false, 2, -1) == 2 && Granted_Cap(true, 1, 3) == 3 && Granted_Cap(false, 1, 3) == 1, "unset bonus cap keeps GrantedVeterancyCap; set, it applies only while on");
	Check(Granted_Cap(true, Granted_Cap(true, 2, 3), 3) == 3 && Granted_Cap(false, Granted_Cap(false, 2, 3), 3) == 2, "a second fold changes nothing");

	// Cameo rank overlay decisions: experience mapping, production grants, and multi-unit selection aggregation.
	double const nan = std::numeric_limits<double>::quiet_NaN();
	Check(Cameo_Rank_Of(-0.25) == 0 && Cameo_Rank_Of(0.0) == 0 && Cameo_Rank_Of(0.99) == 0 && Cameo_Rank_Of(nan) == 0, "cameo rank: rookie, below-rookie and NaN show no overlay");
	Check(Cameo_Rank_Of(1.0) == 1 && Cameo_Rank_Of(1.99) == 1, "cameo rank: veteran experience shows rank 1");
	Check(Cameo_Rank_Of(2.0) == 2 && Cameo_Rank_Of(5.0) == 2, "cameo rank: elite experience shows rank 2");

	Check(Production_Cameo_Rank(false, true, 0) == 0 && Production_Cameo_Rank(false, true, 1) == 1 && Production_Cameo_Rank(false, true, 2) == 2 && Production_Cameo_Rank(false, true, 4) == 2, "production cameo: trainable unit reflects Armory granted rank up to elite");
	Check(Production_Cameo_Rank(true, true, 2) == 0 && Production_Cameo_Rank(true, false, 2) == 0, "production cameo: buildings never show granted veterancy");
	Check(Production_Cameo_Rank(false, false, 1) == 0 && Production_Cameo_Rank(false, false, 2) == 0, "production cameo: untrainable units never show granted veterancy");
	Check(Production_Cameo_Rank(false, true, -1) == 0, "production cameo: negative granted rank clamps to none");

	int sel = -1;
	sel = Combine_Selection_Rank(sel, 2);
	Check(sel == 2, "selection cameo: single elite unit shows elite");
	sel = Combine_Selection_Rank(sel, 2);
	Check(sel == 2, "selection cameo: homogeneous elite group keeps elite");
	sel = Combine_Selection_Rank(sel, 1);
	Check(sel == 1, "selection cameo: elite + veteran group shows veteran");
	sel = Combine_Selection_Rank(sel, 0);
	Check(sel == 0, "selection cameo: any rookie clears the shared rank overlay");
}

int main()
{
	Check(Rank_Of(-0.25) == RANK_DUMBASS && Rank_Of(0) == RANK_ROOKIE && Rank_Of(0.99) == RANK_ROOKIE, "below zero is dumbass, below one rookie");
	Check(Rank_Of(1) == RANK_VETERAN && Rank_Of(1.99) == RANK_VETERAN && Rank_Of(2) == RANK_ELITE, "one is veteran, two is elite");

	// The four tests VeterancyClass asks (veteran.cpp calls these), and Rank_Of agrees with them
	// for every input, NaN included (no rank).
	Check(Is_Dumbass(-0.25) && !Is_Rookie(-0.25) && Is_Rookie(0) && !Is_Dumbass(0) && Is_Rookie(0.99), "Is_Dumbass below zero, Is_Rookie from zero to below one");
	Check(Is_Veteran(1) && !Is_Rookie(1) && Is_Veteran(1.99) && !Is_Elite(1.99), "Is_Veteran from one to below two");
	Check(Is_Elite(2) && !Is_Veteran(2) && Is_Elite(1000), "Is_Elite from two up, and not veteran as well");
	Check(!Is_Elite(1.9999999999999998) && Is_Veteran(1.9999999999999998), "six thirds (1.9999999999999998) is still veteran");
	double const nan = std::numeric_limits<double>::quiet_NaN();
	Check(!Is_Dumbass(nan) && !Is_Rookie(nan) && !Is_Veteran(nan) && !Is_Elite(nan) && Rank_Of(nan) == RANK_NONE, "NaN experience has no rank");
	bool agree = true;
	double const probes[] = { -1e9, -1, -1e-12, 0, 1e-12, 0.5, 0.999999, 1, 1.0000001, 1.5, 1.9999999999999998, 2, 2.0000001, 3, 1e9,
		std::numeric_limits<double>::infinity(), -std::numeric_limits<double>::infinity(), nan };
	for (double e : probes) {
		RankType const r = Rank_Of(e);
		agree = agree && (r == RANK_DUMBASS) == Is_Dumbass(e) && (r == RANK_ROOKIE) == Is_Rookie(e)
			&& (r == RANK_VETERAN) == Is_Veteran(e) && (r == RANK_ELITE) == Is_Elite(e);
	}
	Check(agree, "Rank_Of names exactly the rank whose test holds");

	// Definitive (YRPARITY.INI): VeteranRatio=3, VeteranCap=2.
	Check(Kills_To(RANK_VETERAN, 3.0, 2.0) == 3, "Definitive: veteran after three like-priced kills");
	Check(Kills_To(RANK_ELITE, 3.0, 2.0) != 0, "Definitive: elite is reached by kills");
	// Six thirds sum to 1.9999999999999998 in double precision, so the seventh kill promotes
	// (as the stock engine does). Changing that is an owner question (vet-2219).
	Check(Kills_To(RANK_ELITE, 3.0, 2.0) == 7, "Definitive: elite at the seventh like-priced kill");
	double experience = 0;
	for (int kill = 0; kill < 50; kill++) {
		experience = Add_Kill(experience, 800, 1000, 3.0, 2.0);
	}
	Check(experience == 2.0 && Is_Elite(experience), "Definitive: experience is held at the cap of two");
	Check(Is_Veteran(Add_Kill(0, 120, 360, 3.0, 2.0)), "Definitive: one kill of three times the price makes veteran");
	Check(Is_Elite(Add_Kill(0, 120, 720, 3.0, 2.0)), "Definitive: one kill of six times the price makes elite");

	// Classic: rules.ini VeteranRatio=10 (Firestorm 5), VeteranCap=2.
	Check(Kills_To(RANK_VETERAN, 10.0, 2.0) == 11 && Kills_To(RANK_ELITE, 10.0, 2.0) == 20, "Classic Tiberian Sun: veteran at 11, elite at 20 kills");
	Check(Kills_To(RANK_VETERAN, 5.0, 2.0) == 5 && Kills_To(RANK_ELITE, 5.0, 2.0) == 11, "Classic Firestorm: veteran at 5, elite at 11 kills");
	// A ruleset file that sets no cap falls back to 1 (rules.cpp): no elite by kills.
	Check(Kills_To(RANK_VETERAN, 5.0, 1.0) == 5 && Kills_To(RANK_ELITE, 5.0, 1.0) == 0, "cap of one: veteran is the top rank kills reach");

	// Meat Grinder's starting army: the mode wins over the map's InitialVeteran=no and starts veteran.
	Check(Start_Rank(true, false) == RANK_VETERAN, "a veteran-start mode makes the army veteran on a map that says no");
	Check(Start_Rank(false, false) == RANK_ROOKIE, "a plain match on such a map starts rookie");
	Check(Start_Rank(false, true) == RANK_ELITE && Start_Rank(true, true) == RANK_ELITE, "a map that asks for InitialVeteran=yes still gets elite in every mode");
	// The veteran start is experience 1 (VeterancyClass::Set_Veteran): one chevron, and elite on the fourth
	// like-priced kill, as 1 + 3 x (1/3) is 1.9999999999999998 in double precision.
	{
		double start = 1.0;
		Check(Rank_Of(start) == RANK_VETERAN, "the veteran start is rank veteran");
		int kills = 0;
		while (!Is_Elite(start) && kills < 100) {
			start = Add_Kill(start, 120, 120, 3.0, 2.0);
			kills++;
		}
		Check(kills == 4, "Definitive: a veteran-start unit is elite at its fourth like-priced kill");
	}

	Rank_Bonus_Tests();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
