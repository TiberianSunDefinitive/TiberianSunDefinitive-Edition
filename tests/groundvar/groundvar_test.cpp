/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Ground variation helpers (groundvar.h): variant picks, map seed, detail layer.

#include "groundvar.h"

#include <cmath>
#include <cstdint>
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

void Test_Variants(void)
{
	for (int count = 2; count <= 8; ++count) {
		uint32_t const seed = GroundVar::Map_Seed("SCM01EA.MAP", 120, 90);
		bool ok = true;
		bool range = true;
		int seen[8] = {};
		for (int y = 0; y < 96; ++y) {
			for (int x = 0; x < 96; ++x) {
				int const v = GroundVar::Plain_Variant(seed, x, y, count);
				range = range && v >= 0 && v < count;
				seen[v]++;
				ok = ok && v != GroundVar::Plain_Variant(seed, x + 1, y, count)
					&& v != GroundVar::Plain_Variant(seed, x, y + 1, count);
			}
		}
		char what[96];
		std::snprintf(what, sizeof(what), "no equal orthogonal neighbours, %d variants", count);
		Check(ok && range, what);
		if (count >= 3) {
			bool all = true;
			for (int i = 0; i < count; ++i) {
				all = all && seen[i] > 96 * 96 / (count * 8);
			}
			std::snprintf(what, sizeof(what), "every variant is used, %d variants", count);
			Check(all, what);
		}
	}
	Check(GroundVar::Plain_Variant(1u, 5, 5, 1) == 0, "one variant draws variant 0");
	Check(GroundVar::Plain_Variant(7u, -3, -9, 8) == GroundVar::Plain_Variant(7u, -3, -9, 8), "a pick is stable");
}

void Test_Period(void)
{
	// The original scramble repeats every 8 cells; the hashed pick must not.
	uint32_t const seed = 99u;
	bool repeats = true;
	for (int y = 0; y < 8 && repeats; ++y) {
		for (int x = 0; x < 8; ++x) {
			if (GroundVar::Plain_Variant(seed, x, y, 8) != GroundVar::Plain_Variant(seed, x + 8, y, 8)) {
				repeats = false;
				break;
			}
		}
	}
	Check(!repeats, "the pick has no 8 cell period");
}

void Test_Seed(void)
{
	Check(GroundVar::Map_Seed("abc.map", 10, 10) == GroundVar::Map_Seed("ABC.MAP", 10, 10), "seed ignores case");
	Check(GroundVar::Map_Seed("abc.map", 10, 10) != GroundVar::Map_Seed("abd.map", 10, 10), "seed differs by name");
	Check(GroundVar::Map_Seed("abc.map", 10, 10) != GroundVar::Map_Seed("abc.map", 10, 11), "seed differs by size");
}

void Test_Phase_Clock(void)
{
	double const period = 6.283185307179586;
	// The same clock value gives the same phase whichever frames were drawn before it.
	GroundVar::PhaseClock every;
	GroundVar::PhaseClock sparse;
	GroundVar::PhaseClock late;
	every.Restart(0.37);
	sparse.Restart(0.37);
	late.Restart(0.37);
	float prev_every = -0.25f;
	float prev_sparse = 1.5f;
	for (float c = 0.0f; c <= 300.0f; c += 1.0f) {
		every.Set_Speed(0.37, prev_every);
		prev_every = c;
		if (int(c) % 7 == 3) {
			sparse.Set_Speed(0.37, prev_sparse);
			prev_sparse = c;
		}
	}
	Check(every.Wrapped(300.0, period) == sparse.Wrapped(300.0, period) && every.Wrapped(300.0, period) == late.Wrapped(300.0, period),
		"a steady speed gives a phase that depends on the clock alone");
	Check(std::fabs(every.At(300.0) - 0.37 * 300.0) < 1e-9, "a steady speed gives speed x clock");

	// A change of speed keeps the phase continuous.
	GroundVar::PhaseClock p;
	p.Restart(0.2);
	double const before = p.At(50.0);
	p.Set_Speed(0.9, 50.0);
	Check(std::fabs(p.At(50.0) - before) < 1e-12, "a change of speed does not jump the phase");
	Check(std::fabs(p.At(60.0) - (before + 9.0)) < 1e-9, "the new speed applies from the change on");
	double const w = p.Wrapped(1000.0, period);
	Check(w >= 0.0 && w < period, "the wrapped phase lies inside the period");
	GroundVar::PhaseClock n;
	n.Restart(0.37);
	double const wn = n.Wrapped(-0.75, period);
	Check(wn >= 0.0 && wn < period, "a clock before zero still wraps into the period");
}

void Test_Detail(void)
{
	std::vector<uint8_t> t;
	GroundVar::Make_Detail(t);
	int const N = GroundVar::DETAIL_SIZE;
	Check(t.size() == size_t(N) * size_t(N) * 4u, "detail texture size");
	for (int c = 0; c < 4; ++c) {
		double mean = 0.0, sq = 0.0;
		for (size_t i = 0; i < size_t(N) * size_t(N); ++i) {
			double const v = double(t[i * 4u + size_t(c)]) - 128.0;
			mean += v;
			sq += v * v;
		}
		mean /= double(N * N);
		double const sd = std::sqrt(sq / double(N * N) - mean * mean);
		char what[96];
		std::snprintf(what, sizeof(what), "detail channel %d is zero mean and unit spread", c);
		Check(std::fabs(mean) < 3.0 && std::fabs(sd - double(GroundVar::DETAIL_SIGMA)) < 6.0, what);
	}
	// Tileable: the seam differences are no larger than ordinary neighbour differences.
	double seam = 0.0, inner = 0.0;
	for (int i = 0; i < N; ++i) {
		seam += std::fabs(double(t[(size_t(i) * N + 0) * 4u]) - double(t[(size_t(i) * N + N - 1) * 4u]));
		inner += std::fabs(double(t[(size_t(i) * N + 63) * 4u]) - double(t[(size_t(i) * N + 64) * 4u]));
	}
	Check(seam < inner * 2.0 + 64.0, "detail layer tiles without a seam");
}

}

int main(void)
{
	Test_Variants();
	Test_Period();
	Test_Seed();
	Test_Phase_Clock();
	Test_Detail();
	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILED");
	return Failures == 0 ? 0 : 1;
}
