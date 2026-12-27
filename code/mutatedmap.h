/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Does a map's own terrain make it a mutated land (Atmosphere::ENV_MUTATED)? Picture only: the answer picks the
// environment atmosphere of a map that names none (ion.cpp Atmo_Env). ENV_MUTATED derives strictly from Firestorm's
// Mutated terrain option (BIOME_MUTATED: [RandomMap] Biome=4 or its 4 Firestorm terrain sets: Crystal, Swamp, Blue
// Mold, and FONA* flora — never vanilla TS veins/veinholes). Every function here is pure.
namespace MutatedMap
{
	// Cells of the map as it was read, by Firestorm Mutated terrain kind.
	struct Counts
	{
		int Cells = 0;			// Every cell of the map.
		int Crystal = 0;		// Crystal ground, its blend with clear ground, and crystal cliff pieces.
		int Swamp = 0;			// Swamp and its blend with water.
		int Mold = 0;			// Blue mold and its blend with clear ground.
		int Flora = 0;			// Firestorm alien pod flora (FONA*).
	};

	// Threshold at which Firestorm Mutated terrain qualifies as ENV_MUTATED: 5 cells in 1000.
	constexpr int MUTATED_PERMILLE = 5;

	// Mutated cells count only Firestorm's Mutated terrain sets (never vanilla TS veins or veinholes).
	constexpr int Mutated_Cells(Counts const & c)
	{
		return(c.Crystal + c.Swamp + c.Mold + c.Flora);
	}

	// The mutated cells per thousand cells of the map.
	constexpr int Share_Permille(Counts const & c)
	{
		return((c.Cells > 0) ? static_cast<int>((static_cast<long long>(Mutated_Cells(c)) * 1000) / c.Cells) : 0);
	}

	// Mutated lands lie on the temperate theatre only; a theatre with an environment of its own (own_land: snow, the
	// Pacific Northwest) keeps it whatever the map holds.
	// At least one mutated Firestorm ground cell (Crystal, Swamp, or Blue Mold) is required so clear maps
	// with FONA* flora alone stay Temperate; otherwise >= 5 permille of Firestorm mutated terrain qualifies.
	constexpr bool Is_Mutated(Counts const & c, bool own_land)
	{
		if (own_land || c.Cells <= 0) {
			return(false);
		}
		if ((c.Crystal + c.Swamp + c.Mold) <= 0) {
			return(false);
		}
		return(static_cast<long long>(Mutated_Cells(c)) * 1000 >= static_cast<long long>(MUTATED_PERMILLE) * c.Cells);
	}

	// The same rule over the mutated ground only, for decisions the simulation reads (Auto ion storms).
	// Flora can be destroyed during a match and the map is counted again after a load, so counting it
	// could give a loaded game a different verdict from the one that was saved.
	constexpr bool Is_Mutated_Ground(Counts const & c, bool own_land)
	{
		Counts ground = c;
		ground.Flora = 0;
		return(Is_Mutated(ground, own_land));
	}
}
