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
// environment atmosphere of a map that names none (ion.cpp Atmo_Env). Every function here is pure.
namespace MutatedMap
{
	// Cells of the map as it was read, by what stands on them.
	struct Counts
	{
		int Cells = 0;			// Every cell of the map.
		int Crystal = 0;		// Crystal ground, its blend with clear ground and crystal cliff pieces.
		int Swamp = 0;			// Swamp and its blend with water.
		int Mold = 0;			// Blue mold and its blend with clear ground.
		int Flora = 0;			// Tiberium flora (FONA plants, mutated trees).
		int Veins = 0;			// Veins, the veinhole and its dummy cells.
	};

	// The mutated share at which a map counts as a mutated land: 1 cell in 100.
	constexpr int MUTATED_PERMILLE = 10;

	constexpr int Mutated_Cells(Counts const & c)
	{
		return(c.Crystal + c.Swamp + c.Mold + c.Flora + c.Veins);
	}

	// The mutated cells per thousand cells of the map.
	constexpr int Share_Permille(Counts const & c)
	{
		return((c.Cells > 0) ? static_cast<int>((static_cast<long long>(Mutated_Cells(c)) * 1000) / c.Cells) : 0);
	}

	// Mutated lands lie on the temperate theatre only; a snow map stays a snow land whatever it holds.
	constexpr bool Is_Mutated(Counts const & c, bool snow_theatre)
	{
		return(!snow_theatre && c.Cells > 0 && static_cast<long long>(Mutated_Cells(c)) * 1000 >= static_cast<long long>(MUTATED_PERMILLE) * c.Cells);
	}
}
