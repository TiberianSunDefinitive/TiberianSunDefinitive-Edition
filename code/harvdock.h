/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "backout.h"
#include "facing.hh"

#include <algorithm>

/*
 * How a harvester comes onto the pad of its refinery with its tail first (DriveLocomotionClass::Docks_Backwards). It drives to a cell in
 * front of the dock, comes round there and backs in along the row of the pad, which lies at the west end of it.
 *
 * That way stands in the route itself, as the swing of backout.h does: nothing else has to be kept or saved.
 *
 * Pure route arithmetic without engine types. Spots are cells from the pad, x east and y south; the building ends mouth cells east of it.
 * open(from, step) tells whether a harvester can take that step from there now.
 */
namespace HarvDock
{

inline constexpr int NEAREST = 1;			// It comes round so many cells in front of the building at the least,
inline constexpr int FARTHEST = 2;			// and at the most.
inline constexpr int BACKS_IN = 6;			// Its tail to the dock already, it backs in from this far.
inline constexpr int LOOKS_AHEAD = 10;		// So many steps before the pad it settles on a way.
inline constexpr int GOES_ROUND = 2;		// So many steps it leaves its route for.

// What a way costs, in hundredths of the time it takes to drive over a cell.
inline constexpr int STRAIGHT = 100;
inline constexpr int SLANT = 141;
inline constexpr int BACKED = 133;
inline constexpr int EIGHTH = 32;			// Coming round an eighth of a circle.
inline constexpr int GEAR = 40;				// Stopping to change gear.
inline constexpr int TOLD_TO_TURN = 75;		// On the pad the refinery has to tell it to turn first.
inline constexpr int LONGER = 60;			// Backing in from farther out may take so much more,
inline constexpr int MOST = 210;			// and any way of backing in this much more than driving straight onto the pad.

struct Spot
{
	int X = 0;
	int Y = 0;
	constexpr bool operator==(Spot const & other) const { return(X == other.X && Y == other.Y); }
};


constexpr Spot Next(Spot at, FacingType step)
{
	return(Spot{ at.X + ((step >= FACING_NE && step <= FACING_SE) ? 1 : (step >= FACING_SW && step <= FACING_NW) ? -1 : 0),
		at.Y + ((step >= FACING_SE && step <= FACING_SW) ? 1 : (step == FACING_NW || step == FACING_N || step == FACING_NE) ? -1 : 0) });
}


constexpr FacingType Step_Toward(Spot from, Spot to)
{
	int const x = (to.X > from.X) - (to.X < from.X);
	int const y = (to.Y > from.Y) - (to.Y < from.Y);
	constexpr FacingType steps[3][3] = {
		{ FACING_NW, FACING_N, FACING_NE }, { FACING_W, FACING_NONE, FACING_E }, { FACING_SW, FACING_S, FACING_SE } };
	return(steps[y + 1][x + 1]);
}


// The direction of the eight a hull points in.
constexpr FacingType Points_To(int heading16)
{
	return(static_cast<FacingType>((((heading16 & 0xFFFF) + 0x1000) >> 13) & 7));
}


/*
 * Can a hull that points that way come round to the east there? It rolls backward out of the dock's front and to one side (driveturn.h).
 * side: the one it takes, -1 north or 1 south; a hull that has less than half a turn to go has no choice.
 */
template<class Open>
constexpr bool Has_Room(Spot at, FacingType hull, Open && open, int & side)
{
	side = (hull == FACING_NW) ? 1 : -1;
	if (BackOut::Bend(hull, FACING_E) <= BackOut::SMOOTH) {
		return(true);
	}
	if (!open(at, FACING_E)) {
		return(false);
	}
	auto const clear_side = [&](int to) {
		return(open(at, (to < 0) ? FACING_N : FACING_S) && open(at, (to < 0) ? FACING_NE : FACING_SE));
	};
	if (clear_side(side)) {
		return(true);
	}
	side = 1;
	return(hull == FACING_W && clear_side(side));
}


// Nothing but steps to the west, onto the pad.
constexpr bool Runs_In(Spot at, FacingType const * path, int capacity)
{
	if (at.Y != 0 || at.X < 1 || at.X > BACKS_IN || BackOut::Length(path, capacity) != at.X || (at.X < capacity && path[at.X] != FACING_NONE)) {
		return(false);
	}
	return(std::all_of(path, path + at.X, [](FacingType step) { return(step == FACING_W); }));
}


// Does it back in from there, where it arrives with that heading?
template<class Open>
constexpr bool Backs_From(Spot at, int mouth, int heading16, FacingType const * path, int capacity, Open && open)
{
	if (!Runs_In(at, path, capacity)) {
		return(false);
	}
	// Whatever has come into its way since it began, it waits for as any other vehicle does.
	if (BackOut::Off(heading16, FACING_W) >= BackOut::BEHIND) {
		return(true);
	}
	int side = 0;
	if (at.X < mouth + NEAREST || at.X > mouth + FARTHEST || !Has_Room(at, Points_To(heading16), open, side)) {
		return(false);
	}
	for (Spot spot = at; spot.X > 0; spot.X--) {
		if (!open(spot, FACING_W)) {
			return(false);
		}
	}
	return(true);
}


/*
 * Leads a route that ends on the pad over the cell where the harvester comes round, unless it does so anyway, no such cell is free or it
 * would take too long. Returns whether the route was changed.
 */
template<class Open>
constexpr bool Lay(FacingType * path, int capacity, Spot at, int mouth, int heading16, Open && open)
{
	int const length = BackOut::Length(path, capacity);
	if (length == 0 || length > LOOKS_AHEAD || length >= capacity || path[length] != FACING_NONE || BackOut::Swing_At(path, length) >= 0
		|| Backs_From(at, mouth, heading16, path, capacity, open)) {
		return(false);
	}
	Spot spots[LOOKS_AHEAD + 1] = { at };
	int spent[LOOKS_AHEAD + 1] = {};
	for (int i = 0; i < length; i++) {
		spots[i + 1] = Next(spots[i], path[i]);
		spent[i + 1] = spent[i] + ((path[i] & 1) ? SLANT : STRAIGHT);
	}
	if (!(spots[length] == Spot{})) {
		return(false);
	}

	int const plain = spent[length] + TOLD_TO_TURN + EIGHTH * BackOut::Bend(path[length - 1], FACING_E);
	int least = plain + MOST + 1;
	int best_at = -1;
	int best_steps = 0;
	int best_out = 0;
	FacingType best[GOES_ROUND] = {};
	for (int out = mouth + FARTHEST; out >= mouth + NEAREST; out--) {
		Spot const turn{ out, 0 };
		int const allows = (out - mouth - NEAREST) * LONGER;
		bool runs = true;
		for (Spot spot = turn; spot.X > 0 && runs; spot.X--) {
			runs = open(spot, FACING_W);
		}
		if (!runs) {
			continue;
		}
		for (int leaves = 0; leaves < length; leaves++) {
			for (bool slants_first : { true, false }) {
				Spot spot = spots[leaves];
				FacingType last = (leaves > 0) ? path[leaves - 1] : Points_To(heading16);
				bool const from_rest = (leaves == 0);
				FacingType way[GOES_ROUND] = {};
				int steps = 0;
				int cost = spent[leaves];
				bool good = true;
				while (good && !(spot == turn)) {
					// Slanting toward the row until it is level with it, or straight until it is as far along as aside.
					int const along = (turn.X > spot.X) ? turn.X - spot.X : spot.X - turn.X;
					int const aside = (turn.Y > spot.Y) ? turn.Y - spot.Y : spot.Y - turn.Y;
					Spot goal = turn;
					if (!slants_first && along > aside) {
						goal.Y = spot.Y;
					} else if (!slants_first && aside > along) {
						goal.X = spot.X;
					}
					FacingType const step = Step_Toward(spot, goal);
					good = steps < GOES_ROUND && open(spot, step) && ((from_rest && steps == 0) || BackOut::Bend(last, step) <= BackOut::SMOOTH);
					if (good) {
						way[steps++] = step;
						cost += (step & 1) ? SLANT : STRAIGHT;
						spot = Next(spot, step);
						last = step;
					}
				}
				int side = 0;
				if (!good || leaves + steps + out >= capacity || (steps == 0 && leaves == 0) || last == FACING_E || !Has_Room(turn, last, open, side)) {
					continue;
				}
				cost += GEAR + EIGHTH * BackOut::Bend(last, FACING_E) + BACKED * out;
				if (cost > plain + MOST || cost - allows >= least) {
					continue;
				}
				least = cost - allows;
				best_at = leaves;
				best_steps = steps;
				best_out = out;
				std::copy(std::begin(way), std::end(way), std::begin(best));
			}
		}
	}
	if (best_at < 0) {
		return(false);
	}

	bool changed = false;
	for (int i = best_at; i < capacity; i++) {
		int const along = i - best_at;
		FacingType const step = (along < best_steps) ? best[along] : (along < best_steps + best_out) ? FACING_W : FACING_NONE;
		changed = changed || (i <= length && path[i] != step);
		path[i] = step;
	}
	return(changed);
}

}	// namespace HarvDock
