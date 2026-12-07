/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The unit stances of a human player's armed ground units (FootClass::Stance, Definitive rules). The
// decisions are kept free of game state so they can be tested.
enum StanceType : unsigned char {
	STANCE_GUARD,			// The default: fires at what comes into range, answers fire, keeps a leash.
	STANCE_AGGRESSIVE,		// Attacks any enemy unit or structure in sight, then walks back to its post.
	STANCE_HOLD_GROUND,		// Fires at what is in weapon range and never leaves its spot.
	STANCE_HOLD_FIRE,		// Never fires on its own; an ordered attack still works.

	STANCE_COUNT
};

namespace Stance
{
	constexpr bool Is_Valid(int value)
	{
		return(value >= 0 && value < STANCE_COUNT);
	}


	// Pressed again while every eligible unit already has the stance, the units return to Guard.
	constexpr StanceType Pressed(StanceType wanted, int eligible, int already)
	{
		return((wanted != STANCE_GUARD && eligible > 0 && already == eligible) ? STANCE_GUARD : wanted);
	}


	constexpr StanceType After_Stop(StanceType)
	{
		return(STANCE_GUARD);
	}


	// Does a unit with this stance pick targets by itself (scans, route fire, return fire)?
	constexpr bool Acquires_Targets(StanceType stance)
	{
		return(stance != STANCE_HOLD_FIRE);
	}


	// Does it also fire on structures that cannot shoot back, and look out to its sight range?
	constexpr bool Hunts_In_Sight(StanceType stance)
	{
		return(stance == STANCE_AGGRESSIVE);
	}


	// Does this stance auto-target enemy structures in weapon range? Definitive Guard and Hold
	// Ground engage any enemy in range, structures included; Classic and campaign (GAME_NORMAL)
	// Guard and Hold Ground leave unarmed structures to direct orders unless Aggressive.
	constexpr bool Engages_Buildings(StanceType stance, bool definitive, bool campaign = false)
	{
		return(stance == STANCE_AGGRESSIVE || (definitive && !campaign && (stance == STANCE_GUARD || stance == STANCE_HOLD_GROUND)));
	}


	// Hold ground answers only a shooter already in weapon range, since it never walks to one.
	constexpr bool Answers_Fire(StanceType stance, bool shooter_in_range)
	{
		return(stance == STANCE_HOLD_FIRE ? false : (stance == STANCE_HOLD_GROUND ? shooter_in_range : true));
	}


	// Is a human player's unit free to answer fire? It is while it guards (area guard, patrol, holding a spot,
	// ambush, or an attack it took up by itself) or once its move order has ended. With a target it switches
	// to the shooter only when that target is neither ordered nor in reach.
	constexpr bool Free_To_Answer(bool guarding, bool move_ended, bool has_target, bool target_engaged)
	{
		return((guarding || move_ended) && !(has_target && target_engaged));
	}


	// Does a human player's crusher drive over the crushable soldier it targets instead of shooting it? Only with
	// PlayerAutoCrush on, while attacking or attack-moving, on an enemy combatant (never a friend, a neutral or a
	// civilian), and never holding ground or holding fire.
	constexpr bool Drives_Over(bool auto_crush, StanceType stance, bool attacking, bool enemy_combatant)
	{
		return(auto_crush && attacking && enemy_combatant && stance != STANCE_HOLD_GROUND && stance != STANCE_HOLD_FIRE);
	}


	// Does the stance forbid stepping aside when hit?
	constexpr bool Stays_Put(StanceType stance)
	{
		return(stance == STANCE_HOLD_GROUND);
	}


	// The attack order frame outlives the order, so an ordered attack also needs the attack mission still running.
	constexpr bool Is_Ordered_Attack(bool attack_order_frame_set, bool on_attack_mission)
	{
		return(attack_order_frame_set && on_attack_mission);
	}


	// Does the unit keep its place? Hold ground does, and so does a human player's unit on the map's sticky
	// (stay still) mission, also while it answers fire from that post.
	constexpr bool Holds_Place(StanceType stance, bool sticky_post)
	{
		return(Stays_Put(stance) || sticky_post);
	}


	// Does a unit hit from beyond its weapon range walk to the shooter? Never holding fire or holding its place.
	constexpr bool Walks_To_Shooter(StanceType stance, bool sticky_post)
	{
		return(Answers_Fire(stance, false) && !sticky_post);
	}


	constexpr bool Drops_Far_Target(StanceType stance, bool ordered_attack, bool sticky_post = false)
	{
		return(Holds_Place(stance, sticky_post) && !ordered_attack);
	}


	// An aggressive unit looks as far as its sight when that is beyond the usual area scan (any one unit of length).
	constexpr int Scan_Range(StanceType stance, int usual, int sight)
	{
		return((stance == STANCE_AGGRESSIVE && sight > usual) ? sight : usual);
	}


	// How an aggressive unit ranks a target it could attack: higher goes first. Vehicles, aircraft and armed
	// structures come before infantry, infantry before other structures, and a target the unit's weapon
	// cannot hurt comes last.
	enum TargetTier : int {
		TIER_UNHURTABLE,
		TIER_STRUCTURE,
		TIER_INFANTRY,
		TIER_UNIT_OR_DEFENSE
	};


	constexpr TargetTier Target_Tier(bool vehicle_or_aircraft, bool infantry, bool armed_structure, bool can_damage)
	{
		return(!can_damage ? TIER_UNHURTABLE : ((vehicle_or_aircraft || armed_structure) ? TIER_UNIT_OR_DEFENSE : (infantry ? TIER_INFANTRY : TIER_STRUCTURE)));
	}


	// Added to the threat score so a better tier always beats a worse one and the score orders targets within a tier.
	constexpr int Target_Tier_Bonus(TargetTier tier)
	{
		return((int)tier * 50000000);
	}


	// The letter the owner sees under a unit, or zero for none. Guard and aggressive show none: the
	// aggressive stance shows in what the unit does.
	constexpr char Mark(StanceType stance)
	{
		return(stance == STANCE_HOLD_GROUND ? 'H' : (stance == STANCE_HOLD_FIRE ? 'F' : 0));
	}


	constexpr bool Shows_Mark(char mark, bool own_unit, bool alive, bool on_ground)
	{
		return(mark != 0 && own_unit && alive && on_ground);
	}
}
