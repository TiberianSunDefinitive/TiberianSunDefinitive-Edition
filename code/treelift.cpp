/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The heights trees are drawn at on slopes and landslides: reads them from the theater's control file and gives them cell by cell.

#include "always.h"

#include "treelift.h"

#include "ccini.h"
#include "cell.h"
#include "dbgprint.h"
#include "halfcliff.h"
#include "isotype.h"

#include <string>


static std::vector<std::vector<std::int8_t>> Lifts[HalfCliff::FURTHER_COUNT];	// by piece of the set and slot of the tile


/// <summary>
/// Reads the [TreeLift] section for the slopes and landslides the theater has.
/// </summary>
/// <param name="ini">The theater's control file.</param>
/// <param name="theater">The name of the theater, for the log.</param>
void TreeLift_Read(CCINIClass const & ini, char const * theater)
{
	int read = 0;
	for (int set = 0; set < HalfCliff::FURTHER_COUNT; set++) {
		Lifts[set].clear();
		if (HalfCliff::Slope_Kind_Of(set) == HalfCliff::SlopeKind::NONE && !HalfCliff::Is_Landslide(set)) continue;
		Lifts[set].resize(static_cast<std::size_t>(IsometricTileTypeClass::FurtherSetCounts[set]));
		for (std::size_t piece = 0; piece < Lifts[set].size(); piece++) {
			int const tile = HalfCliff::FURTHER_SETS[set].FirstTile + static_cast<int>(piece);
			std::string const text = ini.Get_String("TreeLift", std::to_string(tile).c_str());
			if (!TreeLift::Parse(text, Lifts[set][piece])) {
				DebugString("[SLOPES] ERROR [TreeLift] %d of %s is no line of pixels; trees stand on its cells' own height\n", tile, theater);
			}
			read += Lifts[set][piece].empty() ? 0 : 1;
		}
	}
	if (read > 0) {
		DebugString("[SLOPES] %s: heights for the trees on %d tiles\n", theater, read);
	}
}


/// <summary>
/// How far over its cell's own height is a tree drawn here?
/// </summary>
/// <param name="cell">The cell the tree stands in.</param>
/// <returns>Returns with the pixels upward, negative for a lower place, 0 on any ground but a slope's.</returns>
int TreeLift_Pixels(CellClass const & cell)
{
	int const set = IsometricTileTypeClass::Further_Set(cell.ITType);
	if (set < 0) {
		return(0);
	}
	std::size_t const piece = static_cast<std::size_t>(int(cell.ITType) - HalfCliff::FURTHER_SETS[set].FirstTile);
	if (piece >= Lifts[set].size() || cell.SubTile >= Lifts[set][piece].size()) {
		return(0);
	}
	return(Lifts[set][piece][cell.SubTile]);
}
