/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The sight line of the wall sight rule, with own and allied walls left out of it.

#include "wallline.h"

#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


enum { NOBODY = -1, VIEWER = 0, ALLY = 1, ENEMY = 2, NEUTRAL = 3 };

constexpr int Size = 8;


struct Grid
{
	int Owner[Size][Size];

	constexpr Grid() : Owner{}
	{
		for (int x = 0; x < Size; x++) {
			for (int y = 0; y < Size; y++) {
				Owner[x][y] = NOBODY;
			}
		}
	}
};


constexpr bool Friend(int owner) { return(owner == VIEWER || owner == ALLY); }


// One wall on a straight line and a wall pair touching at corners across a diagonal.
constexpr Grid Make(int straight, int corner)
{
	Grid g;
	g.Owner[3][1] = straight;
	g.Owner[5][6] = corner;
	g.Owner[6][5] = corner;
	return(g);
}


constexpr bool Sight_Blocked(Grid const & g, int fx, int fy, int tx, int ty)
{
	return(WallLine::Crosses(fx, fy, tx, ty, [&g](int x, int y) {
		if (x < 0 || y < 0 || x >= Size || y >= Size) {
			return(false);
		}
		int const owner = g.Owner[x][y];
		return(WallLine::Wall_Blocks(owner != NOBODY, Friend(owner)));
	}));
}

}	// namespace


int main()
{
	using namespace WallLine;

	Check(Wall_Blocks(true, false), "an enemy or neutral wall blocks");
	Check(!Wall_Blocks(true, true), "an own or allied wall does not block");
	Check(!Wall_Blocks(false, false), "an empty cell does not block");

	Grid const enemy = Make(ENEMY, ENEMY);
	Grid const neutral = Make(NEUTRAL, NEUTRAL);
	Grid const own = Make(VIEWER, VIEWER);
	Grid const allied = Make(ALLY, ALLY);

	Check(Sight_Blocked(enemy, 1, 1, 5, 1), "enemy wall across a straight line blocks");
	Check(Sight_Blocked(neutral, 1, 1, 5, 1), "neutral wall across a straight line blocks");
	Check(!Sight_Blocked(own, 1, 1, 5, 1), "own wall across a straight line does not block");
	Check(!Sight_Blocked(allied, 1, 1, 5, 1), "allied wall across a straight line does not block");

	Check(Sight_Blocked(enemy, 4, 4, 7, 7), "enemy corner pair closes the diagonal");
	Check(!Sight_Blocked(allied, 4, 4, 7, 7), "allied corner pair leaves the diagonal open");
	Check(!Sight_Blocked(Make(ENEMY, NOBODY), 4, 4, 7, 7), "no corner pair: diagonal open");

	Grid mixed = Make(ENEMY, NOBODY);
	mixed.Owner[5][6] = ALLY;
	mixed.Owner[6][5] = ENEMY;
	Check(!Sight_Blocked(mixed, 4, 4, 7, 7), "a corner pair with one allied half leaves the diagonal open");

	Check(!Sight_Blocked(enemy, 1, 1, 3, 1), "the wall cell itself is seen");
	Check(!Sight_Blocked(enemy, 3, 1, 5, 1), "a line starting on the wall is not blocked by it");
	Check(!Sight_Blocked(enemy, 2, 2, 2, 2), "a cell sees itself");
	Check(Sight_Blocked(enemy, 5, 1, 1, 1), "the block holds in both directions");

	static_assert(Sight_Blocked(Make(ENEMY, ENEMY), 1, 1, 5, 1));
	static_assert(!Sight_Blocked(Make(ALLY, ALLY), 1, 1, 5, 1));

	std::printf("%s\n", Failures == 0 ? "PASSED" : "FAILED");
	return(Failures == 0 ? 0 : 1);
}
