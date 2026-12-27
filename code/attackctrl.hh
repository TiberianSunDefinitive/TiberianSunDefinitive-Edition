/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cctype>

// How an aircraft attacks, as set by AttackController=.
enum AttackControllerType {
	ATTACKCTRL_AUTO,		// The projectile and CurleyShuffle= decide.
	ATTACKCTRL_HOVER,		// Fires successive salvos from one position.
	ATTACKCTRL_SHUFFLE,		// Picks a new firing position for each salvo.
	ATTACKCTRL_STRAFE,		// Fires while flying over the target.

	ATTACKCTRL_COUNT
};

namespace AttackCtrl {

inline char const * Name(AttackControllerType type)
{
	static char const * const _names[ATTACKCTRL_COUNT] = {
		"Auto",
		"Hover",
		"Shuffle",
		"Strafe",
	};
	return((type >= ATTACKCTRL_AUTO && type < ATTACKCTRL_COUNT) ? _names[type] : _names[ATTACKCTRL_AUTO]);
}

inline bool Equals_Ignore_Case(char const * a, char const * b)
{
	if (a == nullptr || b == nullptr) {
		return(false);
	}
	while (*a != '\0' && *b != '\0') {
		if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b))) {
			return(false);
		}
		++a;
		++b;
	}
	return(*a == '\0' && *b == '\0');
}

inline AttackControllerType Parse_Name(char const * value, AttackControllerType defvalue)
{
	if (value == nullptr || value[0] == '\0') {
		return(defvalue);
	}
	for (int index = 0; index < ATTACKCTRL_COUNT; ++index) {
		if (Equals_Ignore_Case(value, Name(static_cast<AttackControllerType>(index)))) {
			return(static_cast<AttackControllerType>(index));
		}
	}
	return(defvalue);
}

inline bool Is_Valid_Name(char const * value)
{
	if (value == nullptr || value[0] == '\0') {
		return(false);
	}
	for (int index = 0; index < ATTACKCTRL_COUNT; ++index) {
		if (Equals_Ignore_Case(value, Name(static_cast<AttackControllerType>(index)))) {
			return(true);
		}
	}
	return(false);
}

/// <summary>
/// Resolves whether an aircraft attacks by strafing. Fixed-wing HTOL aircraft cannot hover,
/// so Hover and Shuffle fall back to projectile_strafes instead of forcing a hover state.
/// </summary>
inline bool Resolve_Strafe(AttackControllerType ctrl, bool has_weapon, bool projectile_strafes, bool is_htol)
{
	if (!has_weapon) {
		return(false);
	}
	if (is_htol) {
		return(ctrl == ATTACKCTRL_STRAFE ? true : projectile_strafes);
	}
	if (ctrl != ATTACKCTRL_AUTO) {
		return(ctrl == ATTACKCTRL_STRAFE);
	}
	return(projectile_strafes);
}

/// <summary>
/// Resolves whether a non-strafing aircraft shuffles position between salvos. Explicit
/// AttackController= values override both per-aircraft CurleyShuffle= and [General] CurleyShuffle=.
/// </summary>
inline bool Resolve_Shuffle(AttackControllerType ctrl, int type_curley_override, bool rules_curley_shuffle)
{
	if (ctrl != ATTACKCTRL_AUTO) {
		return(ctrl == ATTACKCTRL_SHUFFLE);
	}
	return(type_curley_override >= 0 ? (type_curley_override != 0) : rules_curley_shuffle);
}

}
