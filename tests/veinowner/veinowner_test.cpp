/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Which veinhole patch a vein cell is drawn as part of (veinowner.h): the thin fringe that Place_Veins lays outside the
// local map joins its claimed neighbours' patch instead of being drawn as a dead orphan. And the frame and quad a vein on a
// slope is drawn with when the GPU lays it onto the slope (veinramp.h).

#include "veinowner.h"
#include "veinramp.h"

#include <cstdio>
#include <map>
#include <utility>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

struct Monster
{
	bool Dead;
};

// A map of claims: cell (x, y) -> the monster whose GrowthState holds it.
using Claims = std::map<std::pair<int, int>, Monster const *>;

Monster const * Owner(Claims const & claims, int x, int y, bool is_vein)
{
	auto at = [&](int cx, int cy) -> Monster const * {
		auto it = claims.find({ cx, cy });
		return it == claims.end() ? nullptr : it->second;
	};
	return VeinOwnerRule::Pick<Monster>(at(x, y), is_vein,
		[&](int dx, int dy) { return at(x + dx, y + dy); },
		[](Monster const * m) { return m->Dead; });
}

}

int main()
{
	Monster const live{ false };
	Monster const live2{ false };
	Monster const dead{ true };

	{
		Claims c;
		c[{ 5, 5 }] = &live;
		Check(Owner(c, 5, 5, true) == &live, "a claimed vein cell keeps its own owner");
		c[{ 6, 5 }] = &live2;
		Check(Owner(c, 5, 5, true) == &live, "its own claim wins over a neighbour's");
	}
	{
		// Grand Canyon's north field: the row just outside the local map is unclaimed; its E (x+1) and S (y+1) neighbours,
		// the solid cells that made it a vein, are claimed by the living monster.
		Claims c;
		c[{ 51, 92 }] = &live;
		c[{ 50, 93 }] = &live;
		Check(Owner(c, 50, 92, true) == &live, "an unclaimed fringe cell joins its claimed neighbours' living patch");
		Check(Owner(c, 50, 92, false) == nullptr, "a cell that is not a vein takes no neighbour's owner");
	}
	{
		Claims c;
		c[{ 11, 10 }] = &dead;
		c[{ 10, 11 }] = &live;
		Check(Owner(c, 10, 10, true) == &live, "a living neighbour's patch is preferred over a dead one");
		c.erase({ 10, 11 });
		Check(Owner(c, 10, 10, true) == &dead, "with only a dead neighbour the cell withers with that patch");
	}
	{
		Claims c;
		c[{ 12, 10 }] = &live;	// Two cells away: not a neighbour.
		c[{ 11, 11 }] = &live;	// Diagonal: not a cardinal neighbour.
		Check(Owner(c, 10, 10, true) == nullptr, "a vein cell with no claimed cardinal neighbour stays an orphan");
		Check(Owner(Claims{}, 0, 0, true) == nullptr, "an empty map has only orphans");
	}
	{
		namespace V = VeinRampLook;
		Check(!V::Warps(0) && V::Warps(1) && V::Warps(4) && V::Warps(5) && V::Warps(16) && !V::Warps(17) && !V::Warps(20),
			"straight, corner, mid and steep ramps are laid onto the slope; flat and double ramps are not");
		bool solid = true;
		for (int data = V::FIRST_RAMP; data <= V::LAST_RAMP; ++data) {
			for (int c = 0; c < 6; ++c) {
				int const f = V::Draw_Frame(1 + (data % 4), data, 40 + c, 17 + 2 * c);
				solid = solid && f >= V::FIRST_SOLID && f < V::FIRST_RAMP;
			}
		}
		Check(solid, "the thin stock ramp frames 51-60 are drawn as a solid frame 48-50");
		Check(V::Draw_Frame(1, 53, 10, 10) == V::Draw_Frame(1, 54, 10, 10), "the solid variant follows the cell, not the simulation's coin");
		Check(V::Draw_Frame(6, 49, 3, 4) == 49 && V::Draw_Frame(0, 12, 3, 4) == 12 && V::Draw_Frame(0, 55, 3, 4) == 55,
			"solid frames, flat cells and unwarped cells keep their frame");
		Check(V::Raise_Pixels(0) == 0 && V::Raise_Pixels(1) == 12 && V::Raise_Pixels(9) == 12 && V::Raise_Pixels(13) == 24,
			"the quad grows by one level, two on steep ramps");
		Check(V::Effect_Ramp(3, true) == (3 | V::WARP_FLAG) && V::Effect_Ramp(3, false) == 3 && V::Effect_Ramp(0, true) == 0,
			"the effect carries the warp flag only for a warped ramp");
		// Pack_Vein (spritefx.cpp) stores the ramp field times 2048 over wither * 8 + agitation (under 2048): the flag survives.
		int const field = V::Effect_Ramp(16, true);
		float const p2 = float(255 * 8 + 7 + field * 2048);
		Check(int(p2 / 2048.0f) == field && (int(p2 / 2048.0f) & ~V::WARP_FLAG) == 16, "the ramp and the flag read back from the record");
	}

	std::printf("%s\n", Failures == 0 ? "All vein owner tests passed." : "Some vein owner tests FAILED.");
	return Failures == 0 ? 0 : 1;
}
