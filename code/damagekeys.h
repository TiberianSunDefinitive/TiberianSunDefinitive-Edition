/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The arithmetic behind the warhead keys MinDamage=, InfantryModifier= and its siblings, and
// AffectsAllies=. Each function returns the original game's answer when its key is unset.

#pragma once

namespace DamageKeys {

/// <summary>
/// Scales damage that has already been through armor and distance by a warhead's modifier for
/// the kind of object hit. A modifier of one returns the damage untouched; zero spares the
/// object; anything else deals at least one point. Healing (negative damage) is never scaled.
/// </summary>
inline int Apply_Kind_Modifier(int damage, double modifier)
{
	if (damage <= 0 || modifier == 1.0) {
		return(damage);
	}
	if (modifier <= 0.0) {
		return(0);
	}
	int const scaled = (int)(damage * modifier);
	return(scaled > 0 ? scaled : 1);
}


/// <summary>
/// The least damage a close hit deals: the warhead's own MinDamage= when it sets one (zero or
/// more), otherwise the rules' [CombatDamage] MinDamage=.
/// </summary>
inline int Minimum_Damage(int warhead_minimum, int rules_minimum)
{
	return(warhead_minimum >= 0 ? warhead_minimum : rules_minimum);
}


/// <summary>
/// Whether a blast skips an object. Only a warhead with AffectsAllies=no, fired by a known
/// source, spares an object that belongs to the source's side.
/// </summary>
inline bool Spares_Ally(bool affects_allies, bool has_source, bool is_ally)
{
	return(!affects_allies && has_source && is_ally);
}


/// <summary>
/// A per-type switch that falls back to the rules value when the type sets none (negative).
/// </summary>
inline bool Flag_Or_Default(int type_flag, bool rules_flag)
{
	return(type_flag >= 0 ? type_flag != 0 : rules_flag);
}


/// <summary>
/// A per-type rate that falls back to the rules value when the type sets none (negative).
/// </summary>
inline double Rate_Or_Default(double type_rate, double rules_rate)
{
	return(type_rate >= 0.0 ? type_rate : rules_rate);
}


/// <summary>
/// A per-type sound that falls back to the rules sound when the type sets none.
/// </summary>
inline int Sound_Or_Default(int type_sound, int none, int rules_sound)
{
	return(type_sound != none ? type_sound : rules_sound);
}


/// <summary>
/// The refund when an object is sold: the type's Soylent= when set (zero or more), else the normal refund.
/// </summary>
inline int Refund_Or_Default(int soylent, int normal_refund)
{
	return(soylent >= 0 ? soylent : normal_refund);
}

}
