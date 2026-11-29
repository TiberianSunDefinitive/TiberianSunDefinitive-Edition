/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The Musical Chairs random stream, swap permutation and shrinking swap gap.

#include "musicalchairsmath.h"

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


bool Is_Permutation(int const * perm, int count)
{
	bool seen[MusicalChairsMath::MAX_SEATS] = {};
	for (int seat = 0; seat < count; seat++) {
		if (perm[seat] < 0 || perm[seat] >= count || seen[perm[seat]]) return(false);
		seen[perm[seat]] = true;
	}
	return(true);
}

}	// namespace


int main(void)
{
	using namespace MusicalChairsMath;

	// The stream.
	std::uint32_t a = 12345u;
	std::uint32_t b = 12345u;
	bool same = true;
	for (int step = 0; step < 100; step++) {
		same = same && Next(a) == Next(b);
	}
	Check(same, "two streams from one seed agree");
	bool inside = true;
	std::uint32_t r = 7u;
	for (int step = 0; step < 1000; step++) {
		int const value = Range(r, 1800, 2700);
		inside = inside && value >= 1800 && value <= 2700;
	}
	Check(inside, "a range draw stays inside its ends");
	Check(Range(r, 5, 5) == 5 && Range(r, 9, 3) == 9, "an empty or reversed range gives its low end");

	// The permutation.
	bool all_good = true;
	for (int count = 2; count <= 8 && all_good; count++) {
		for (std::uint32_t seed = 1; seed < 200 && all_good; seed++) {
			std::uint32_t state = seed;
			int perm[MAX_SEATS];
			Derange(state, count, perm);
			all_good = Is_Permutation(perm, count) && Is_Derangement(perm, count);
		}
	}
	Check(all_good, "2 to 8 seats: every draw moves every seat exactly once");

	std::uint32_t pair = 99u;
	int two[MAX_SEATS];
	Derange(pair, 2, two);
	Check(two[0] == 1 && two[1] == 0, "two seats trade places");

	std::uint32_t lone = 3u;
	int one[MAX_SEATS] = {5};
	Derange(lone, 1, one);
	Check(one[0] == 0 && lone == 3u, "one seat stays and draws nothing");

	std::uint32_t s1 = 42u;
	std::uint32_t s2 = 42u;
	int p1[MAX_SEATS];
	int p2[MAX_SEATS];
	Derange(s1, 6, p1);
	Derange(s2, 6, p2);
	bool match = s1 == s2;
	for (int seat = 0; seat < 6; seat++) match = match && p1[seat] == p2[seat];
	Check(match, "one seed gives one permutation on every machine");

	// The gap.
	GapType const floor = {45 * 15, 90 * 15};
	GapType gap = {120 * 15, 300 * 15};
	gap = Shrink(gap, 850, floor);
	Check(gap.Lo == 1530 && gap.Hi == 3825, "a swap shrinks both ends by 15%");
	for (int swap = 0; swap < 30; swap++) {
		gap = Shrink(gap, 850, floor);
	}
	Check(gap.Lo == floor.Lo && gap.Hi == floor.Hi, "the range settles on the floor");
	GapType const low = Shrink({300, 600}, 850, floor);
	Check(low.Lo == 300 && low.Hi == 600, "a range already under the floor never grows");
	GapType const flat = Shrink({1000, 1200}, 1000, floor);
	Check(flat.Lo == 1000 && flat.Hi == 1200, "no shrink leaves the range as it is");

	std::printf("%s\n", Failures == 0 ? "All checks passed." : "Some checks FAILED.");
	return(Failures == 0 ? 0 : 1);
}
