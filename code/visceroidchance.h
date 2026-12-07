/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The warhead key VisceroidChance=: whether a kill on an infantryman may leave a baby visceroid
// behind, using the same rule as the stock death in Tiberium.

#pragma once

namespace VisceroidChance {

/// <summary>
/// Is the victim open to the roll? The key must be set, the scenario must allow Tiberium deaths to
/// become visceroids, the victim must not be Tiberium proof (the stock death spares those) and must
/// be on the map rather than inside a building or transport.
/// </summary>
inline bool Eligible(int chance_percent, bool scenario_allows, bool victim_tiberium_proof, bool victim_in_limbo)
{
	return(chance_percent > 0 && scenario_allows && !victim_tiberium_proof && !victim_in_limbo);
}


/// <summary>
/// The roll itself: a number drawn from zero to ninety-nine by the synced generator succeeds when it
/// is below the percentage, so zero never succeeds and one hundred or more always does.
/// </summary>
inline bool Succeeds(int chance_percent, int roll_0_to_99)
{
	return(roll_0_to_99 < chance_percent);
}


/// <summary>
/// Does a destroyed object count as crewed for gas-particle visceroid spawning? Soldiers and
/// crewed non-building objects qualify; buildings never leave a visceroid behind.
/// </summary>
inline bool Gas_Victim_Crewed(bool is_infantry, bool is_building, bool has_crew)
{
	return(is_infantry || (!is_building && has_crew));
}

}
