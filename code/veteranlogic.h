/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The veterancy ladder (veteran.h) as pure decisions: how a kill adds experience, which rank an
// experience value is, and which rank a match's starting army begins at. Simulation code; the
// arithmetic is the same double maths VeterancyClass has always done, so every client agrees.

#pragma once

#include "ability.hh"

#include <algorithm>

namespace VeteranLogic
{
	enum RankType {
		RANK_NONE,			// NaN experience: none of the four tests holds.
		RANK_DUMBASS,
		RANK_ROOKIE,
		RANK_VETERAN,
		RANK_ELITE
	};

	/// <summary>
	/// Experience after a kill: the victim's value over the killer's cost times the ratio, held
	/// at the cap. One rank is one whole unit of experience.
	/// </summary>
	inline double Add_Kill(double experience, int cost, int value, double ratio, double cap)
	{
		experience += value / (cost * ratio);
		return std::min(experience, cap);
	}

	/// <summary>
	/// The rank thresholds VeterancyClass asks (Is_Dumbass, Is_Rookie, Is_Veteran, Is_Elite). The
	/// ranks are exclusive. A NaN experience answers false to all four: no rank.
	/// </summary>
	inline bool Is_Dumbass(double experience) { return experience < 0; }
	inline bool Is_Rookie(double experience) { return experience >= 0 && experience < 1; }
	inline bool Is_Veteran(double experience) { return experience >= 1 && experience < 2; }
	inline bool Is_Elite(double experience) { return experience >= 2; }

	/// <summary>
	/// The rank an experience value stands for, from the same four tests the game asks: below 0
	/// dumbass, [0,1) rookie, [1,2) veteran, 2 and above elite; RANK_NONE for NaN.
	/// </summary>
	inline RankType Rank_Of(double experience)
	{
		if (Is_Dumbass(experience)) return RANK_DUMBASS;
		if (Is_Rookie(experience)) return RANK_ROOKIE;
		if (Is_Veteran(experience)) return RANK_VETERAN;
		if (Is_Elite(experience)) return RANK_ELITE;
		return RANK_NONE;
	}

	/// <summary>
	/// The rank a match's starting army begins at. A map that asks for [SpecialFlags]
	/// InitialVeteran=yes gets elite in every mode, as it always has; otherwise a mode with a veteran
	/// start (MODES.INI VeteranStart=yes) gives veteran, one rank, over the map's no; otherwise rookie.
	/// </summary>
	inline RankType Start_Rank(bool mode_veteran_start, bool map_initial_veteran)
	{
		if (map_initial_veteran) return RANK_ELITE;
		return mode_veteran_start ? RANK_VETERAN : RANK_ROOKIE;
	}

	/// <summary>
	/// The rank granted veterancy buildings (GrantsVeterancy=, the Armory) give a newly produced unit.
	/// Their levels count up to the rules' GrantedVeterancyCap; a full cap of two or more gives elite,
	/// fewer levels veteran, none rookie, and never above the experience ceiling (VeteranCap). A cap of
	/// two is the engine's old ladder (one level veteran, two elite); the Definitive rules' three make
	/// one or two Armories veteran and three elite.
	/// </summary>
	inline int Granted_Rank(int levels, int cap, int veteran_cap)
	{
		levels = std::clamp(levels, 0, std::max(cap, 0));
		int rank = levels >= 1 ? 1 : 0;
		if (cap >= 2 && levels >= cap) {
			rank = 2;
		}
		return std::max(0, std::min(rank, veteran_cap));
	}

	/// <summary>
	/// The rank shown as a cameo overlay for an object's experience: 2 elite, 1 veteran,
	/// 0 for rookie, below-rookie, or NaN (no overlay).
	/// </summary>
	inline int Cameo_Rank_Of(double experience)
	{
		if (Is_Elite(experience)) return 2;
		if (Is_Veteran(experience)) return 1;
		return 0;
	}

	/// <summary>
	/// The rank a production cameo shows from the house's granted veterancy (such as captured
	/// Armories). Buildings and untrainable types never receive granted veterancy.
	/// </summary>
	inline int Production_Cameo_Rank(bool is_building, bool trainable, int granted_rank)
	{
		if (is_building || !trainable || granted_rank <= 0) return 0;
		return std::min(granted_rank, 2);
	}

	/// <summary>
	/// Folds a represented member's cameo rank into a selection or control-group summary
	/// (start at -1). Keeps the lowest rank shared across all represented members.
	/// </summary>
	inline int Combine_Selection_Rank(int current, int member_rank)
	{
		member_rank = std::clamp(member_rank, 0, 2);
		return (current < 0) ? member_rank : std::min(current, member_rank);
	}

	/// <summary>
	/// Whether a match plays with rank bonuses: the rules' [General] RankBonuses= and the mode's
	/// (MODES.INI RankBonuses=, no in Horde Defence) must both say yes.
	/// </summary>
	inline bool Bonuses_On(bool rules_on, bool mode_on) { return rules_on && mode_on; }

	/// <summary>
	/// The Armory ladder a match plays (the GrantedVeterancyCap it keeps): with rank bonuses on, the
	/// rules' RankBonusesGrantedVeterancyCap when they set one (the Definitive rules' three);
	/// otherwise GrantedVeterancyCap, whose two is the ladder of 26.12.12 (two Armories elite).
	/// </summary>
	inline int Granted_Cap(bool bonuses_on, int cap, int bonus_cap)
	{
		return (bonuses_on && bonus_cap >= 0) ? bonus_cap : cap;
	}

	/// <summary>
	/// Whether an object holds an ability (TechnoClass::Has_Ability): a veteran when its type's
	/// veteran list names it, an elite when either list does, every other rank never.
	/// </summary>
	inline bool Rank_Has(bool is_veteran, bool is_elite, bool in_veteran_list, bool in_elite_list)
	{
		if (is_veteran && in_veteran_list) return true;
		if (is_elite && (in_veteran_list || in_elite_list)) return true;
		return false;
	}

	/// <summary>
	/// Adds the rank bonuses of the rules ([General] RankBonuses=) to a type's own ability lists, once
	/// at the start of a scenario. Nothing happens when the bonuses are off (by the rules or by the
	/// mode) or when the type cannot earn a rank (Trainable=no); otherwise each list becomes the union
	/// of the type's own and the bonus list, so the stock abilities stay and a second call changes
	/// nothing.
	/// </summary>
	inline void Fold_Bonuses(bool enabled, bool trainable, AbilityFlagsType & veteran, AbilityFlagsType & elite, AbilityFlagsType const & add_veteran, AbilityFlagsType const & add_elite)
	{
		if (!enabled || !trainable) return;
		for (int index = ABILITY_FIRST; index < ABILITY_COUNT; index++) {
			AbilityType const ability = AbilityType(index);
			if (add_veteran[ability]) veteran[ability] = true;
			if (add_elite[ability]) elite[ability] = true;
		}
	}

	/// <summary>
	/// The bonus list a type takes: its own (VeteranBonuses= or EliteBonuses=, where "none" is an empty
	/// list) when its section names one, otherwise its class's from the rules.
	/// </summary>
	inline AbilityFlagsType const & Bonus_List(bool own_set, AbilityFlagsType const & own, AbilityFlagsType const & class_list)
	{
		return own_set ? own : class_list;
	}

	/*
	 * The gains of the five stat abilities, each the expression its game site has always used (the
	 * same double maths and the same truncation to int), so every client agrees.
	 */

	/// <summary>ROF: the reload delay divided by VeteranROF plus one, truncated.</summary>
	inline int Rof_Delay(int delay, double veteran_rof) { return (int)((1.0 / (veteran_rof + 1.0)) * delay); }

	/// <summary>FIREPOWER: damage multiplied by VeteranCombat plus one, truncated.</summary>
	inline int Firepower(int damage, double veteran_combat) { return (int)((veteran_combat + 1.0) * damage); }

	/// <summary>FIREPOWER of a garrisoned soldier: the building's firepower bias times VeteranCombat plus one.</summary>
	inline double Firepower_Bias(double bias, double veteran_combat) { return bias * (veteran_combat + 1.0); }

	/// <summary>STRONGER: damage taken divided by VeteranArmor plus one, truncated.</summary>
	inline int Armor_Damage(int damage, double veteran_armor) { return (int)(1.0 / (veteran_armor + 1.0) * (double)damage); }

	/// <summary>STRONGER of a garrisoned soldier: its share of the building's damage divided by VeteranArmor plus one.</summary>
	inline double Armor_Share(double share, double veteran_armor) { return share / (veteran_armor + 1.0); }

	/// <summary>SIGHT: the sight range multiplied by VeteranSight plus one, truncated.</summary>
	inline int Sight_Range(int sight, double veteran_sight) { return (int)(sight * (veteran_sight + 1)); }

	/// <summary>The type's sight for a rank, before height and the SIGHT ability: EliteSight= for an elite, else
	/// VeteranSight= for a veteran or better, else Sight=. A key of zero or less is unset.</summary>
	inline int Rank_Sight(int sight, int veteran_sight, int elite_sight, bool is_veteran, bool is_elite)
	{
		if (is_elite && elite_sight > 0) return elite_sight;
		if ((is_elite || is_veteran) && veteran_sight > 0) return veteran_sight;
		return sight;
	}

	/// <summary>FASTER: the speed multiplied by VeteranSpeed plus one, truncated.</summary>
	inline int Speed(int speed, double veteran_speed) { return (int)(speed * (1 + veteran_speed)); }
}
