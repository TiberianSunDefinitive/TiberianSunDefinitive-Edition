/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Tests RMGCliffTile::HistoryPicker anti-repetition, irregular straight cadence,
// unlocked sheer pools {1, 3, 4} / {19, 20, 21}, and determinism.

#include "rmgclifftile.h"
#include "rmgslopes.h"

#include <cstdint>
#include <cstdio>
#include <vector>

using namespace RMGCliffTile;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

struct Source
{
	std::uint32_t State;
	int operator()(int lo, int hi)
	{
		State ^= State << 13;
		State ^= State >> 17;
		State ^= State << 5;
		return(lo + static_cast<int>(State % static_cast<std::uint32_t>(hi - lo + 1)));
	}
};

}


int main(void)
{
	// Verify CLIFF01/03/04 and CLIFF19/20/21 footprint/anchor invariants in RMGSlopes::SHAPES.
	{
		RMGSlopes::Shape const & s1 = RMGSlopes::SHAPES[0];
		RMGSlopes::Shape const & s3 = RMGSlopes::SHAPES[2];
		RMGSlopes::Shape const & s4 = RMGSlopes::SHAPES[3];
		bool const match01 = s1.Width == 2 && s1.Height == 3
			&& s3.Width == s1.Width && s3.Height == s1.Height && s3.High == s1.High && s3.Low == s1.Low
			&& s4.Width == s1.Width && s4.Height == s1.Height && s4.High == s1.High && s4.Low == s1.Low;
		Check(match01, "CLIFF03 and CLIFF04 match exact 2x3 shape of CLIFF01");

		RMGSlopes::Shape const & s19 = RMGSlopes::SHAPES[18];
		RMGSlopes::Shape const & s20 = RMGSlopes::SHAPES[19];
		RMGSlopes::Shape const & s21 = RMGSlopes::SHAPES[20];
		bool const match21 = s21.Width == 3 && s21.Height == 2
			&& s19.Width == s21.Width && s19.Height == s21.Height && s19.High == s21.High && s19.Low == s21.Low
			&& s20.Width == s21.Width && s20.Height == s21.Height && s20.High == s21.High && s20.Low == s21.Low;
		Check(match21, "CLIFF19 and CLIFF20 match exact 3x2 shape of CLIFF21");
	}

	// Pool size 2: 0 adjacent repeats over 10,000 picks.
	{
		Source rng{0x12345678u};
		HistoryPicker picker;
		int adj_repeats = 0;
		int prev = -1;
		int counts[2] = {};
		for (int i = 0; i < 10000; i++) {
			int const idx = picker.Pick_Index(2, rng);
			if (idx < 0 || idx >= 2) adj_repeats++;
			if (idx == prev) adj_repeats++;
			counts[idx]++;
			prev = idx;
		}
		Check(adj_repeats == 0 && counts[0] == 5000 && counts[1] == 5000, "pool size 2 has 0 adjacent repeats over 10000 picks");
	}

	// Pool size 3 and 5: 0 repeats within 2 steps over 10,000 picks.
	for (int pool_size : {3, 4, 5}) {
		Source rng{0x9E3779B9u + static_cast<std::uint32_t>(pool_size * 17)};
		HistoryPicker picker;
		int window_repeats = 0;
		int prev1 = -1;
		int prev2 = -1;
		std::vector<int> counts(static_cast<std::size_t>(pool_size), 0);
		for (int i = 0; i < 10000; i++) {
			int const idx = picker.Pick_Index(pool_size, rng);
			if (idx < 0 || idx >= pool_size || idx == prev1 || idx == prev2) {
				window_repeats++;
			}
			counts[static_cast<std::size_t>(idx)]++;
			prev2 = prev1;
			prev1 = idx;
		}
		bool all_used = true;
		for (int c : counts) {
			if (c < 1000) all_used = false;
		}
		char label[96];
		std::snprintf(label, sizeof(label), "pool size %d has 0 repeats within 2 steps over 10000 picks", pool_size);
		Check(window_repeats == 0 && all_used, label);
	}

	// Irregular straight cadence: mix of 2-1 and 2-2-1, never 1-1, never 2-2-2.
	{
		Source rng{0xCAFEBABEu};
		HistoryPicker picker;
		int ones = 0;
		int twos = 0;
		int consec_ones = 0;
		int max_consec_ones = 0;
		int consec_twos = 0;
		int max_consec_twos = 0;
		int run_of_one_two = 0;
		int run_of_two_twos = 0;
		for (int i = 0; i < 10000; i++) {
			int const span = picker.Pick_Straight_Span(rng);
			if (span == 1) {
				ones++;
				if (consec_twos == 1) run_of_one_two++;
				if (consec_twos == 2) run_of_two_twos++;
				consec_twos = 0;
				consec_ones++;
				if (consec_ones > max_consec_ones) max_consec_ones = consec_ones;
			} else if (span == 2) {
				twos++;
				consec_ones = 0;
				consec_twos++;
				if (consec_twos > max_consec_twos) max_consec_twos = consec_twos;
			}
		}
		Check(ones > 2000 && twos > 5000 && max_consec_ones == 1 && max_consec_twos == 2,
			"irregular straight cadence mixes 2-cell and 1-cell without 1-1 or 2-2-2");
		Check(run_of_one_two > 500 && run_of_two_twos > 500,
			"straight cadence alternates irregularly between 2-1 and 2-2-1 runs");
	}

	// Pick_Straight preserves anti-repetition across inserted 1-cell pieces.
	{
		Source rng{0x51A7E123u};
		HistoryPicker picker;
		int prev1 = -1;
		int prev2 = -1;
		int repeats = 0;
		int singles = 0;
		int doubles = 0;
		for (int i = 0; i < 5000; i++) {
			int const v = Pick_Straight(picker, NORTH_TWO_POOL, NORTH_ONE, true, rng);
			if (v == NORTH_ONE) {
				singles++;
			} else {
				doubles++;
				if (v == prev1 || v == prev2) repeats++;
				prev2 = prev1;
				prev1 = v;
			}
		}
		Check(repeats == 0 && singles > 1000 && doubles > 2500,
			"Pick_Straight keeps 2-cell anti-repetition across 1-cell inserts");
	}

	// Unlocked sheer pools {1, 3, 4} and {19, 20, 21} vs plain feature pools {1} and {21}.
	{
		Source rng{0xABCD0001u};
		HistoryPicker p01_sheer;
		HistoryPicker p01_plain;
		HistoryPicker p21_sheer;
		HistoryPicker p21_plain;
		int c1 = 0, c3 = 0, c4 = 0;
		int c19 = 0, c20 = 0, c21 = 0;
		int prev01_1 = -1, prev01_2 = -1, bad01 = 0;
		int prev21_1 = -1, prev21_2 = -1, bad21 = 0;
		bool plain_ok = true;
		for (int i = 0; i < 3000; i++) {
			int const v01 = Pick_Cliff01(p01_sheer, true, rng);
			if (v01 == 1) c1++; else if (v01 == 3) c3++; else if (v01 == 4) c4++; else bad01++;
			if (v01 == prev01_1 || v01 == prev01_2) bad01++;
			prev01_2 = prev01_1; prev01_1 = v01;

			int const v21 = Pick_Cliff21(p21_sheer, true, rng);
			if (v21 == 19) c19++; else if (v21 == 20) c20++; else if (v21 == 21) c21++; else bad21++;
			if (v21 == prev21_1 || v21 == prev21_2) bad21++;
			prev21_2 = prev21_1; prev21_1 = v21;

			if (Pick_Cliff01(p01_plain, false, rng) != 1) plain_ok = false;
			if (Pick_Cliff21(p21_plain, false, rng) != 21) plain_ok = false;
		}
		Check(bad01 == 0 && c1 == 1000 && c3 == 1000 && c4 == 1000,
			"sheer Pick_Cliff01 unlocks {1, 3, 4} with 0 repeats in window of 2");
		Check(bad21 == 0 && c19 == 1000 && c20 == 1000 && c21 == 1000,
			"sheer Pick_Cliff21 unlocks {19, 20, 21} with 0 repeats in window of 2");
		Check(plain_ok, "feature/plain Pick_Cliff01 and Pick_Cliff21 stay on {1} and {21}");
	}

	// Determinism: identical seeds yield identical sequences.
	{
		Source rngA{0x77777777u};
		Source rngB{0x77777777u};
		HistoryPicker pA;
		HistoryPicker pB;
		bool identical = true;
		for (int i = 0; i < 2000; i++) {
			int const a = Pick_Straight(pA, WEST_TWO_POOL, WEST_ONE, true, rngA);
			int const b = Pick_Straight(pB, WEST_TWO_POOL, WEST_ONE, true, rngB);
			if (a != b) identical = false;
		}
		Check(identical, "identical seeds produce bit-identical variant and cadence streams");
	}

	return(Failures == 0 ? 0 : 1);
}
