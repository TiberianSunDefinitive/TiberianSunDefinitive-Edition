/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

/*
**	Tiberium flora (modernization batch 14).
**
**	Trees and bushes standing near Tiberium soak up exposure and, after a randomized amount
**	of it, mutate in place into a Tiberium-infested type and later a crystallized type. The
**	mutation chain is data: a terrain type section names its successor with
**	TiberiumMutatesTo= and the mutated types carry TiberiumFloraStage=1 or 2 (YRPARITY.INI).
**	Tuning lives in the [TiberiumFlora] section. All simulation work is lockstep-safe:
**	integer maths, Scen->RandomNumber in a fixed order, a fixed slice of the terrain list per
**	frame, state saved in TerrainClass::TiberiumExposure / TiberiumThreshold.
*/
#pragma once

class CellClass;
class ConvertClass;
class TerrainTypeClass;

namespace TiberiumFlora
{
	struct SettingsStruct
	{
		bool Enabled;
		int VisitInterval;			// Frames between two visits of the same terrain object.
		int Radius;					// Cells scanned around the object (Chebyshev).
		int MinSample;				// Weighted Tiberium below this per visit does not count.
		int VeinExposure;			// Tiberium amount a vein cell counts as (1-12 scale).
		int InfestMin, InfestMax;	// Randomized threshold range, normal -> infested.
		int CrystalMin, CrystalMax;	// Randomized threshold range, infested -> crystallized.
		int BlossomMin, BlossomMax;	// Randomized threshold range, crystallized -> Riparius blossom tree.
		int InfestedSelfExposure;	// Exposure an infested object adds to itself per visit.
		int CrystalSelfExposure;	// Exposure a crystallized object adds to itself per visit.
		int InfestedSeedChance;		// Per-mille per visit to seed Tiberium next to an infested object.
		int CrystalSeedChance;		// Per-mille per visit for a crystallized object.
	};

	SettingsStruct const & Settings(void);

	/*
	**	Drops the table made from the rules. Called whenever rules were read or a saved game brought its own types: a map
	**	may change the terrain types, and neither their number nor the rules database tells that it did.
	*/
	void Rules_Changed(void);
	int Revision(void);			// One more with every such change, for tables made after the same rules.

	/*
	**	0 = not Tiberium flora, 1 = infested, 2 = crystallized. Safe to call from the
	**	renderer and from the simulation (the table is built from the rules and the types).
	*/
	int Stage(TerrainTypeClass const * type);

	/*
	**	The type an object of this type mutates into, or NULL.
	*/
	TerrainTypeClass * Next(TerrainTypeClass const * type);

	/*
	**	The healthy type at the start of the chain this type stands in (of several the first in the list), or the type itself.
	*/
	TerrainTypeClass const * First(TerrainTypeClass const * type);

	/*
	**	Does the rule set define any Tiberium flora at all?
	*/
	bool Any(void);

	/*
	**	The drawer mutated vegetation uses: the Riparius colour scheme tinted to the cell.
	*/
	ConvertClass * Drawer(CellClass const & cell);

	// Forgets the table, which is built from the terrain types of one scenario.
	void Reset(void);

	/*
	**	Per-frame simulation entry point (LogicClass::AI). Visits the slice of the terrain
	**	list whose index matches Frame modulo VisitInterval.
	*/
	void AI(void);
}
