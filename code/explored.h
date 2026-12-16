/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class BuildingClass;
class Coord;
class HouseClass;

/// <summary>
/// The ground each human player's house has explored, as simulation state every machine holds alike. The shroud on
/// screen (CellClass::IsMapped) is the local player's alone and must not decide anything in the simulation; this is
/// worked out from the same sight for every human house, so a player's defences can tell which enemy structures their
/// owner has seen. Kept outside the campaign only. Saved in the AIMEMORY block (aimemory.h) and part of the frame check.
/// </summary>
namespace Explored
{
	/// Adds what the house's own, allied, spied and limpeted objects see now. Called from the house AI every frame,
	/// throttled inside. Does nothing for a computer's house.
	void Update(HouseClass const * house);

	/// Ground shown to a house (and to whoever shares its sight) by something other than an object's sight. Only for
	/// code that runs alike on every machine. by_height: higher ground stays hidden, as from an object's sight.
	void Note_Reveal(HouseClass const * house, Coord const & coord, int radius, bool by_height = true);

	/// An object of the first house fired at something of the second: a shooter in the dark shows itself.
	void Note_Shot(Coord const & shooter, HouseClass const * target_owner);

	/// The reveal and darkness crates.
	void Note_Map_Revealed(HouseClass const * house);
	void Note_Map_Shrouded(HouseClass const * house);

	/// Is any of the ground under the structure explored for this human house? Always true where the match has no shroud.
	bool Has_Seen(HouseClass const * house, BuildingClass const * building);

	/// Forgets everything (new scenario, or a load before the saved ground is read).
	void Reset(void);
}
