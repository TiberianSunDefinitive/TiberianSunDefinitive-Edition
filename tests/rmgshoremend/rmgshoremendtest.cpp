/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks that a straight cut through a shore is mended, with pieces that fit, and that a sound shore is left as it is.

#include "rmgshoremend.h"

#include <cstdio>
#include <vector>

using namespace RMGShoreFit;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

constexpr int SIZE = 16;

struct Ground
{
	std::vector<Spot> Cells = std::vector<Spot>(SIZE * SIZE);
	int Changed = 0;

	Spot & At(int x, int y) { return(Cells[y * SIZE + x]); }
	Spot Look(int x, int y) const { return(x < 0 || y < 0 || x >= SIZE || y >= SIZE ? Spot() : Cells[y * SIZE + x]); }

	// Water to the south, with a shore along the row 5.
	Ground(void)
	{
		for (int y = 0; y < SIZE; y++) {
			for (int x = 0; x < SIZE; x++) {
				At(x, y) = y < 5 ? Spot{OPEN_LAND, 0} : y > 6 ? Spot{OPEN_WATER, 0} : Spot{0, (signed char)((y - 5) * 2 + x % 2)};
			}
		}
	}

	int Cuts(void) const { return((int)Cuts_In(0, 0, SIZE, SIZE, [this](int x, int y) { return(Look(x, y)); }).size()); }

	template<class May>
	int Mended(May && may)
	{
		return(Mend(0, 0, SIZE, SIZE, [this](int x, int y) { return(Look(x, y)); }, [this](int x, int y, Spot const & spot) { At(x, y) = spot; Changed++; }, may));
	}
};

}


int main(void)
{
	auto const anywhere = [](int, int) { return(true); };
	Ground sound;
	Check(sound.Cuts() == 0 && sound.Mended(anywhere) == 0 && sound.Changed == 0, "a sound shore is left as it is");

	Ground bare;
	bare.At(7, 5) = {OPEN_LAND, 0};
	bare.At(7, 6) = {OPEN_LAND, 0};
	Check(bare.Cuts() > 0, "a gap in the shore is a cut");
	Ground twin = bare;
	int const left = bare.Mended(anywhere);
	Check(left == 0 && bare.Cuts() == 0 && bare.Changed > 0 && bare.Changed <= 4, "it is closed with a few cells");
	twin.Mended(anywhere);
	Check(twin.Cells == bare.Cells, "twice alike");

	Ground barred;
	barred.At(7, 6) = {OPEN_LAND, 0};
	int const before = barred.Cuts();
	Check(barred.Mended([](int, int) { return(false); }) == before && barred.Changed == 0, "where nothing may be changed the cuts are counted");

	Ground islet;
	islet.At(8, 11) = {OPEN_LAND, 0};
	Check(islet.Cuts() == 4 && islet.Mended(anywhere) == 0, "a bare cell in the water becomes water");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILED");
	return Failures == 0 ? 0 : 1;
}
