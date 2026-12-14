/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure deterministic landing-zone selection and approach-handling rules for dropships
// (used by gamemode.cpp, aircraft.cpp, and fly.cpp). Kept free of engine headers so
// unit tests can exercise multi-ship spacing, exit-cell checks, and anti-bobbing rules.

#pragma once

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace DropLZ {

// Minimum Chebyshev cell distance between sibling dropships' landing zones in pass 1,
// so the first ship's disembarking units do not immediately occupy the second ship's LZ.
inline constexpr int PREFERRED_SHIP_SPACING = 3;
inline constexpr int RELAXED_SHIP_SPACING = 2;

// Maximum search radius (in cells) around the requested anchor before giving up.
inline constexpr int MAX_SEARCH_RADIUS = 14;

// Height AGL (leptons) above which an already-airborne dropship can cancel descent and
// slide horizontally to a nearby alternate LZ without triggering a full vertical Take_Off()
// back up to cruise altitude.
inline constexpr int AIRBORNE_SLIDE_HEIGHT = 96;

// Height AGL (leptons) down to which a descending dropship continues scattering friendly
// foot units beneath it instead of immediately aborting its approach.
inline constexpr int LANDING_COMMIT_HEIGHT = 64;

struct CellCoord
{
	int X = 0;
	int Y = 0;

	bool operator == (CellCoord const & other) const
	{
		return(X == other.X && Y == other.Y);
	}
	bool operator != (CellCoord const & other) const
	{
		return(!(*this == other));
	}
};

enum CellStatus {
	CELL_IMPASSABLE = 0,		// Out of playable bounds, cliff, water, building, enemy, or aircraft.
	CELL_FRIENDLY_FOOT_ONLY,	// Passable terrain occupied solely by friendly ground units that can scatter.
	CELL_OPEN_NO_EXIT,			// Completely clear cell, but all 8 neighbours are currently impassable.
	CELL_OPEN_WITH_EXIT,		// Completely clear cell with at least one passable adjacent exit cell.
};

inline int Chebyshev_Distance(CellCoord const & a, CellCoord const & b)
{
	return(std::max(std::abs(a.X - b.X), std::abs(a.Y - b.Y)));
}

inline bool Keeps_Spacing(CellCoord const & cell, std::vector<CellCoord> const & reserved, int min_spacing)
{
	for (CellCoord const & other : reserved) {
		if (Chebyshev_Distance(cell, other) < min_spacing) {
			return(false);
		}
	}
	return(true);
}

// Whether a dropship retargeting while descending can smoothly slide laterally to the new LZ
// instead of climbing all the way back to Flight_Level() via Take_Off().
inline bool Should_Slide_Instead_Of_Takeoff(bool is_dropship, bool is_landing, int height_agl, int landing_altitude)
{
	return(is_dropship && is_landing && height_agl > landing_altitude + AIRBORNE_SLIDE_HEIGHT);
}

// Whether an aircraft landing to unload goes back to looking for a landing zone. Only a blocked zone
// sends it back: with none (a carryall told to drop its vehicle where it is) it lands and unloads,
// because the search hands an aircraft without a zone straight back to landing.
inline bool Land_Must_Search_Again(bool has_lz, bool lz_clear)
{
	return(has_lz && !lz_clear);
}

// Whether a dropship on approach / descent should hold course and give scattered friendly
// ground units time to vacate the LZ instead of immediately aborting to a new cell.
inline bool Should_Wait_For_Friendly_Scatter(bool is_dropship, bool friendly_foot_only, bool scattered_any, int height_agl, bool is_landing)
{
	if (!is_dropship || !friendly_foot_only || !scattered_any) {
		return(false);
	}
	if (!is_landing) {
		return(true);
	}
	return(height_agl > LANDING_COMMIT_HEIGHT);
}

// A delivery ship: an unarmed loaned dropship outside any team (Orbital Drop, Horde, a support
// power's transport). It flies a fixed plan of its own: in, unload, out.
inline bool Is_Delivery_Ship(bool is_dropship, bool is_loaner, bool in_team, bool armed)
{
	return(is_dropship && is_loaner && !in_team && !armed);
}

// Does a house-wide "everybody hunt" order (HouseClass::All_To_Hunt) reach this unit? Not a
// delivery ship: it has nothing to hunt with, and the hunt mission would only drop it into idle,
// which lands it on the nearest open cell and starts its exit again (the up-and-down loop).
inline bool Takes_House_Hunt_Order(bool delivery_ship)
{
	return(!delivery_ship);
}

// The flight level (height above ground, leptons) a dropship heads for. Leaving the map
// (MISSION_RETREAT) it holds its cruise level all the way out; otherwise it eases down along the
// approach glide once within `slowdown` leptons of its destination. Used by
// FlyLocomotionClass::Nearing_Target.
inline int Dropship_Flight_Level(bool leaving, int dist, int cruise, int slowdown)
{
	if (leaving || dist >= slowdown) {
		return(cruise);
	}
	int const low = cruise / 3;
	int const slow = std::max(1, slowdown);
	return(low + static_cast<int>((static_cast<long long>(cruise - low) * std::max(0, dist)) / slow));
}

// Does a flying dropship descend this frame? Above its flight level it does, except when it is
// leaving the map: then it keeps its altitude where the ground falls away below it instead of
// following the terrain down (on a canyon map that read as bobbing). A landing always descends.
// Used by FlyLocomotionClass::Movement_AI.
inline bool Dropship_Descends(bool leaving, bool landing, int height_agl, int flight_level)
{
	if (height_agl <= flight_level) {
		return(false);
	}
	return(landing || !leaving);
}

// Deterministic concentric square-ring search around `anchor`, preferring:
//   Pass 0: completely clear cell with an open exit neighbour and >= PREFERRED_SHIP_SPACING
//   Pass 1: completely clear cell (any open) with >= RELAXED_SHIP_SPACING
//   Pass 2: completely clear cell with >= 1 spacing (not the exact same cell as another ship)
//   Pass 3 (when allow_friendly_fallback is true): passable cell held only by friendly foot
//           units (which will scatter on approach) with >= RELAXED_SHIP_SPACING.
// `probe(x, y)` returns the CellStatus of (x, y). Returns false if no legal cell exists.
template <typename ProbeFn>
inline bool Find_Best_LZ(
	CellCoord anchor,
	std::vector<CellCoord> const & reserved,
	int max_radius,
	bool allow_friendly_fallback,
	ProbeFn && probe,
	CellCoord & out)
{
	struct PassSpec {
		CellStatus MinStatus;
		int MinSpacing;
	};
	PassSpec const passes[4] = {
		{ CELL_OPEN_WITH_EXIT, PREFERRED_SHIP_SPACING },
		{ CELL_OPEN_NO_EXIT, RELAXED_SHIP_SPACING },
		{ CELL_OPEN_NO_EXIT, 1 },
		{ CELL_FRIENDLY_FOOT_ONLY, RELAXED_SHIP_SPACING },
	};
	int const pass_count = allow_friendly_fallback ? 4 : 3;
	int const limit = std::max(0, max_radius);

	for (int pass = 0; pass < pass_count; ++pass) {
		for (int radius = 0; radius <= limit; ++radius) {
			for (int dy = -radius; dy <= radius; ++dy) {
				for (int dx = -radius; dx <= radius; ++dx) {
					if (std::max(std::abs(dx), std::abs(dy)) != radius) {
						continue;
					}
					CellCoord const candidate{ anchor.X + dx, anchor.Y + dy };
					if (!Keeps_Spacing(candidate, reserved, passes[pass].MinSpacing)) {
						continue;
					}
					if (probe(candidate.X, candidate.Y) >= passes[pass].MinStatus) {
						out = candidate;
						return(true);
					}
				}
			}
		}
	}
	return(false);
}

} // namespace DropLZ
