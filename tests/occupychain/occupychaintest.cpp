/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The chain of a cell's objects with one in it that stands in several cells (occupychain.h).

#include "occupychain.h"

#include <cstdio>
#include <vector>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

struct Thing
{
	Thing * Next = nullptr;
};

// What comes into a cell alone goes in front, and whatever leaves is unlinked, as CellClass::Occupy_Down and Occupy_Up do it.
static void Enter(Thing *& first, Thing * thing)
{
	thing->Next = first;
	first = thing;
}

static void Leave(Thing *& first, Thing * thing)
{
	for (Thing ** at = &first; *at != nullptr; at = &(*at)->Next) {
		if (*at == thing) {
			*at = thing->Next;
			thing->Next = nullptr;
			return;
		}
	}
}

static std::vector<Thing *> In(Thing * first)
{
	std::vector<Thing *> all;
	for (Thing * at = first; at != nullptr && all.size() < 10; at = at->Next) {
		all.push_back(at);
	}
	return all;
}

int main()
{
	typedef std::vector<Thing *> Things;
	Thing boat, soldier, bush, tank;
	Thing * cells[3] = {};

	Enter(cells[0], &soldier);
	Enter(cells[1], &bush);
	for (Thing *& cell : cells) {
		OccupyChain::Put_Last(cell, &boat);
	}
	Check(In(cells[0]) == Things{ &soldier, &boat } && In(cells[1]) == Things{ &bush, &boat } && In(cells[2]) == Things{ &boat },
		"An object of several cells lies behind what stands in each of them, and no cell shows what is in another");

	Enter(cells[2], &tank);
	Check(In(cells[2]) == Things{ &tank, &boat } && In(cells[0]) == Things{ &soldier, &boat }, "What comes into one of its cells stays there");
	OccupyChain::Put_Last(cells[2], &boat);
	Check(In(cells[2]) == Things{ &tank, &boat }, "Put into a cell twice, it is in it once");

	Leave(cells[0], &soldier);
	Check(In(cells[0]) == Things{ &boat } && In(cells[1]) == Things{ &bush, &boat }, "What leaves takes nothing with it");
	for (Thing *& cell : cells) {
		Leave(cell, &boat);
	}
	Check(cells[0] == nullptr && In(cells[1]) == Things{ &bush } && In(cells[2]) == Things{ &tank }, "When it goes, each cell keeps its own");

	std::printf("%s\n", Failures == 0 ? "occupychain: all checks passed" : "occupychain: FAILURES");
	return Failures == 0 ? 0 : 1;
}
