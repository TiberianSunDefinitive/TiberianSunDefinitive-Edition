/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The lobby option "Friendly fire". With it off, damage dealt by a known source that belongs to the
// victim's own house or to a house allied with the victim's does nothing. The decision is a pure
// function of values the simulation already holds, so every machine reaches the same answer.

#pragma once

namespace FriendlyFire {

/// <summary>
/// Whether one hit is turned away.
/// </summary>
/// <param name="friendly_fire">The match option: on is the original game.</param>
/// <param name="damage">The damage as it arrives. Zero and negative amounts (healing, repair) are never turned away.</param>
/// <param name="has_source_house">The hit names a source whose house is known. Tiberium, veins, storms and
/// timed or scripted damage name none and always land.</param>
/// <param name="source_is_victim">The source is the victim itself: a unit that destroys itself on purpose still dies.</param>
/// <param name="same_house">The source's house is the victim's house.</param>
/// <param name="allied">The victim's house is allied with the source's house at the moment of the hit.</param>
inline bool Spares(bool friendly_fire, int damage, bool has_source_house, bool source_is_victim, bool same_house, bool allied)
{
	if (friendly_fire || damage <= 0 || !has_source_house || source_is_victim) {
		return(false);
	}
	return(same_house || allied);
}

}
