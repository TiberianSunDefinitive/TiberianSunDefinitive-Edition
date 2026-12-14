/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How veins grow on sloped cells (simulation; CellClass::Place_Veins, Redraw_Veins and Trigger_Veins in cell.cpp).
//
// The original rule treats slopes as second-class ground: a straight ramp (types 1-4) that gets veins gives its neighbours
// nothing and never sets them on whoever stands there, and a ramp whose veins are reduced (a weed eater harvests it) loses
// them outright, where a flat cell keeps an edge piece and is queued to grow back. Harvested slopes therefore stay bare and
// leave bands and loose patches through a field. With [General] VeinsGrowOnSlopes the ramps veins can stand on (1-16)
// follow the flat rule. Integer only, the same on every machine; the original rule is kept when the key is off.

#pragma once

namespace VeinSlope {

inline constexpr int RAMP_FLAT = 0;				// RAMP_NONE
inline constexpr int RAMP_LAST_STRAIGHT = 4;	// RAMP_SOUTH: types 1-4 take the ramp frames 51-60.
inline constexpr int RAMP_LAST_VEINED = 16;		// RAMP_STEEP_SW: the last type veins may stand on.

// Does a straight ramp (1-4) take the ramp frames instead of a solid frame? (Unchanged by the rule.)
constexpr bool Takes_Ramp_Frame(int ramp)
{
	return ramp > RAMP_FLAT && ramp <= RAMP_LAST_STRAIGHT;
}

// May veins stand on a cell of this ramp type at all?
constexpr bool Holds_Veins(int ramp)
{
	return ramp >= RAMP_FLAT && ramp <= RAMP_LAST_VEINED;
}

// Is the cell treated as flat ground by the growth rule: it hands veins on to its neighbours when it gets them, keeps an
// edge piece when reduced, and sets the veins on whoever stands on it?
constexpr bool Grows_As_Flat(int ramp, bool slopes)
{
	return ramp == RAMP_FLAT || (slopes && Holds_Veins(ramp));
}

// Place_Veins: does a cell that has just got veins hand them on to its four neighbours? The original lets every cell but
// the straight ramps do it.
constexpr bool Passes_On(int ramp, bool slopes)
{
	return !Takes_Ramp_Frame(ramp) || Grows_As_Flat(ramp, slopes);
}

// Redraw_Veins: may a reduced cell keep an edge piece (and so be queued to grow back), and is a neighbour's edge piece
// re-picked? The original allows both only on flat ground.
constexpr bool Keeps_Edge(int ramp, bool slopes)
{
	return Grows_As_Flat(ramp, slopes);
}

// Trigger_Veins: do full veins on this cell attack a unit standing on it? The original: flat ground only.
constexpr bool Attacks(int ramp, bool slopes)
{
	return Grows_As_Flat(ramp, slopes);
}

}
