/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How a defence orders its targets, when it changes one, and the explored ground a human house's defences go by.

#include "defencetarget.h"
#include "exploredgrid.h"

#include <cstdio>
#include <vector>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


struct Candidate
{
	int Score;
	bool First;
};


// The scan of TechnoClass::Greatest_Threat in small: candidates in the order met, the first group in the scan's own
// best, the others offered to the spare.
Candidate const * Scan(std::vector<Candidate> const & met, bool keep_best = true)
{
	Candidate const * best = nullptr;
	int bestval = -1;
	DefenceTarget::Spare<Candidate> spare;
	for (Candidate const & candidate : met) {
		if (!candidate.First) {
			spare.Offer(&candidate, candidate.Score, keep_best);
		} else if (bestval < candidate.Score) {
			best = &candidate;
			if (keep_best) {
				bestval = candidate.Score;
			}
		}
	}
	return(DefenceTarget::Choose(best, spare));
}

}


int main(void)
{
	using namespace DefenceTarget;

	Check(Is_First_Group(false, false, false) && Is_First_Group(false, true, false), "a unit is in the first group, armed or not");
	Check(Is_First_Group(true, true, false), "an armed structure is in the first group");
	Check(Is_First_Group(true, true, true) && Is_First_Group(true, false, true), "a deployed vehicle is in the first group");
	Check(!Is_First_Group(true, false, false), "an unarmed structure is not");

	Check(May_Take(false, false), "a unit in range is taken unseen");
	Check(!May_Take(true, false) && May_Take(true, true), "a structure only once it has been seen");

	std::vector<Candidate> met = { { 900000, false }, { 5, true }, { 3, true } };
	Check(Scan(met) == &met[1], "the weakest unit goes before the best power plant");
	met = { { 3, true }, { 900000, false }, { 7, true } };
	Check(Scan(met) == &met[2], "the first group is compared by score alone");
	met = { { 40, false }, { 90, false }, { 60, false } };
	Check(Scan(met) == &met[1], "with no first-group target the best other structure is taken");
	Check(Scan(met, false) == &met[2], "a scan that does not keep the best takes the last, as it always did");
	met.clear();
	Check(Scan(met) == nullptr, "nothing in range, no target");

	Check(Looks_Again(false, false), "a defence shooting at a power plant looks again");
	Check(!Looks_Again(true, false), "one shooting at a unit or a turret does not");
	Check(!Looks_Again(false, true), "one shooting at a power plant on a human's order does not");

	// The attack mission runs on every frame or on every second one: either way a look falls in every period.
	bool every_period = true;
	for (int id = 0; id < 40; id++) {
		for (int step = 1; step <= 2; step++) {
			for (int start = 0; start < 14; start++) {
				int looks = 0;
				for (int frame = start; frame < start + 14; frame += step) {
					looks += Look_Due(frame, id, 14) ? 1 : 0;
				}
				every_period = every_period && looks >= 1 && looks <= 2;
			}
		}
	}
	Check(every_period, "a look falls in every guard period, at most two");
	Check(Look_Due(1, 0, 0) && Look_Due(3, 0, 1), "a guard rate of nothing looks on every frame");

	ExploredGrid ground;
	Check(!ground.Test(10, 10) && ground.Digest() == 0, "no ground is explored at first");
	ground.Set(10, 10);
	ground.Set(511, 511);
	ground.Set(-1, 4);
	ground.Set(512, 4);
	Check(ground.Test(10, 10) && ground.Test(511, 511) && !ground.Test(11, 10) && !ground.Test(0, 5), "the cells set are explored, no others");
	uint32_t const digest = ground.Digest();
	ground.Set(10, 10);
	Check(digest != 0 && ground.Digest() == digest, "seeing the same ground again changes nothing");

	ExploredGrid other;
	other.Set(511, 511);
	other.Set(10, 10);
	Check(other.Digest() == digest, "the digest does not depend on the order");
	ExploredGrid loaded;
	loaded.Set(3, 3);
	loaded.Set_Pairs(ground.Pairs());
	Check(loaded.Digest() == digest && loaded.Test(10, 10) && loaded.Test(511, 511) && !loaded.Test(3, 3), "saved ground comes back as it was");
	ground.Clear();
	Check(ground.Digest() == 0 && !ground.Test(10, 10) && ground.Pairs().empty(), "cleared ground is dark");
	ground.Set_All();
	Check(ground.Test(0, 0) && ground.Test(511, 511) && ground.Test(300, 17), "a revealed map is explored everywhere");

	ExploredGrid small;
	ExploredGrid wide(1024);
	small.Set(300, 17);
	wide.Set(300, 17);
	wide.Set(998, 750);
	Check(wide.Test(998, 750) && !small.Test(998, 750), "the ground of a larger map is explored past 512");
	wide.Fit(1024);
	Check(wide.Test(300, 17), "ground fitted to its own size stays explored");
	wide.Fit(512);
	Check(wide.Digest() == 0 && !wide.Test(300, 17), "ground fitted to another size is dark");
	wide.Set_Pairs(small.Pairs());
	Check(wide.Digest() == small.Digest() && wide.Test(300, 17), "a small map's saved ground and digest do not depend on what came before");

	std::printf("%d failures\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
