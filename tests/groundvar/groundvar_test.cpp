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
	for (int count = 2; count <= 16; ++count) {
		uint32_t const seed = GroundVar::Map_Seed("SCM01EA.MAP", 120, 90);
		bool ok_ortho = true;
		bool ok_horiz = true;
		bool ok_diag = true;
		bool range = true;
		int seen[16] = {};
		for (int y = 0; y < 96; ++y) {
			for (int x = 0; x < 96; ++x) {
				int const v = GroundVar::Plain_Variant(seed, x, y, count);
				range = range && v >= 0 && v < count;
				seen[v]++;
				ok_ortho = ok_ortho && v != GroundVar::Plain_Variant(seed, x + 1, y, count)
					&& v != GroundVar::Plain_Variant(seed, x, y + 1, count);
				ok_horiz = ok_horiz && v != GroundVar::Plain_Variant(seed, x + 1, y - 1, count);
				ok_diag = ok_diag && v != GroundVar::Plain_Variant(seed, x + 1, y + 1, count);
			}
		}
		char what[96];
		std::snprintf(what, sizeof(what), "no equal orthogonal neighbours, %d variants", count);
		Check(ok_ortho && range, what);
		if (count >= 7) {
			std::snprintf(what, sizeof(what), "no side-by-side screen-horizontal repeats, %d variants", count);
			Check(ok_horiz, what);
		}
		if (count >= 9) {
			std::snprintf(what, sizeof(what), "no equal 8-neighbours (orthogonal + diagonal), %d variants", count);
			Check(ok_ortho && ok_horiz && ok_diag, what);
		}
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

	// The clock steps back by part of a frame when a screen over a running game closes: that is not a new game.
	Check(!GroundVar::Clock_Restarts(70.0f, 69.2f), "a step back by part of a frame does not restart the ground clock");
	Check(!GroundVar::Clock_Restarts(70.0f, 70.0f) && !GroundVar::Clock_Restarts(70.0f, 71.0f), "a held or advancing clock does not restart it");
	Check(GroundVar::Clock_Restarts(70.0f, 12.0f), "a clock far behind restarts it (a new game or a load)");
	Check(GroundVar::Clock_Restarts(70.0f, 70.0f + GroundVar::CLOCK_JUMP), "a jump ahead restarts it");
	Check(GroundVar::Clock_Restarts(-1.0f, 0.0f), "the first step restarts it");
	GroundVar::PhaseClock back;
	back.Restart(0.02);
	back.Set_Speed(0.036, 40.0);
	double const held = back.At(70.0);
	back.Set_Speed(0.036, 70.0);
	Check(std::fabs(back.At(69.2) - held) < 0.036, "the phase moves by less than a frame's worth over such a step");
}

void Test_Macro(void)
{
	uint32_t const seed = GroundVar::Map_Seed("SCM01EA.MAP", 120, 90);
	bool range = true;
	bool smooth = true;
	double sum[3] = {};
	double sq[3] = {};
	int count = 0;
	float prev[3] = {};
	for (int y = 0; y < 200; ++y) {
		for (int x = 0; x < 200; ++x) {
			float d[3];
			GroundVar::Macro_Drift(seed, x + 0.5f, y + 0.5f, 1.0f / 36.0f, 1.0f / 210.0f, 0.55f, d);
			for (int k = 0; k < 3; ++k) {
				range = range && d[k] >= -GroundVar::MACRO_PEAK && d[k] <= GroundVar::MACRO_PEAK;
				// A cell to the next changes the drift by a small share of its range: no cell shows as a step.
				smooth = smooth && (x == 0 || std::fabs(d[k] - prev[k]) < 0.09f);
				prev[k] = d[k];
				sum[k] += d[k];
				sq[k] += double(d[k]) * d[k];
			}
			count++;
		}
	}
	Check(range, "the macro drift stays inside its peak");
	Check(smooth, "the macro drift changes by under 3 percent of its range from a cell to the next");
	bool varies = true;
	for (int k = 0; k < 3; ++k) {
		double const mean = sum[k] / count;
		varies = varies && sq[k] / count - mean * mean > 0.01;
	}
	Check(varies, "each of its three channels varies over a map");
	float a[3];
	float b[3];
	GroundVar::Macro_Drift(seed, 40.5f, 60.5f, 1.0f / 36.0f, 1.0f / 210.0f, 0.55f, a);
	GroundVar::Macro_Drift(seed, 40.5f, 60.5f, 1.0f / 36.0f, 1.0f / 210.0f, 0.55f, b);
	Check(a[0] == b[0] && a[1] == b[1] && a[2] == b[2], "the macro drift of a cell is fixed");
	GroundVar::Macro_Drift(seed + 1u, 40.5f, 60.5f, 1.0f / 36.0f, 1.0f / 210.0f, 0.55f, b);
	Check(a[0] != b[0] || a[1] != b[1] || a[2] != b[2], "another map's seed gives another drift");
	Check(GroundVar::Value_Noise(-3.25f, -7.5f, 9u) >= 0.0f && GroundVar::Value_Noise(-3.25f, -7.5f, 9u) <= 1.0f, "the noise is defined left of and above the origin");
}

void Test_Places(void)
{
	// The engine's layout: cell (x, y) at level l has its corner at corner + (24 (x - y), 12 (x + y) - 12 l).
	double const corner_x = 2976.0;
	double const corner_y = -37.0;
	double const level_h = 12.0;
	bool same = true;
	bool inside = true;
	bool own = true;
	bool joined = true;
	for (int level = 0; level <= 6; level += 3) {
		for (int cy = 3; cy <= 40; cy += 37) {
			for (int cx = 5; cx <= 60; cx += 11) {
				double const top_x = corner_x + 24.0 * (cx - cy) - 24.0;
				double const top_y = corner_y + 12.0 * (cx + cy) - level_h * level;
				for (int ly = 0; ly < 24; ly += 5) {
					for (int lx = 2; lx < 48; lx += 7) {
						GroundVar::Place const d = GroundVar::Diamond_Place(cx, cy, lx + 0.5, ly + 0.5);
						GroundVar::Place const p = GroundVar::Plane_Place(top_x + lx + 0.5, top_y + ly + 0.5, corner_x, corner_y, level_h * level);
						same = same && std::fabs(d.X - p.X) < 1e-9 && std::fabs(d.Y - p.Y) < 1e-9;
						bool const in_cell = d.X >= cx && d.X <= cx + 1.0 && d.Y >= cy && d.Y <= cy + 1.0;
						GroundVar::Place const l = GroundVar::Light_Place(p, cx, cy);
						own = own && (!in_cell || (std::fabs(l.X - p.X) < 1e-9 && std::fabs(l.Y - p.Y) < 1e-9));
					}
				}
				// A pixel of an image standing 40 pixels above the diamond's middle row lands on the diamond's back edge.
				for (int lx = 4; lx < 48; lx += 8) {
					GroundVar::Place const p = GroundVar::Plane_Place(top_x + lx + 0.5, top_y + 12.5 - 40.0, corner_x, corner_y, level_h * level);
					GroundVar::Place const l = GroundVar::Light_Place(p, cx, cy);
					inside = inside && l.X >= cx && l.X <= cx + 1.0 && l.Y >= cy && l.Y <= cy + 1.0
						&& (std::fabs(l.X - cx) < 1e-9 || std::fabs(l.Y - cy) < 1e-9);
					// It is the point straight below on the screen: the same pixel column.
					inside = inside && std::fabs((l.X - l.Y) - (p.X - p.Y)) < 1e-9;
				}
				// Two cells side by side along a cliff: the light points of a pixel column on their shared corner agree.
				GroundVar::Place const edge = GroundVar::Plane_Place(top_x + 48.0, top_y + 12.0 - 30.0, corner_x, corner_y, level_h * level);
				GroundVar::Place const a = GroundVar::Light_Place(edge, cx, cy);
				GroundVar::Place const b = GroundVar::Light_Place(edge, cx + 1, cy - 1);
				joined = joined && std::fabs(a.X - b.X) < 1e-9 && std::fabs(a.Y - b.Y) < 1e-9;
			}
		}
	}
	Check(same, "a diamond's pixel has the same map position from its cell and from its pixel");
	Check(own, "inside its own cell an extra image's light point is its plane position");
	Check(inside, "above the diamond the light point is on the diamond's back edge, straight below");
	Check(joined, "the light points of neighbouring cliff cells meet at their shared corner");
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
	Test_Macro();
	Test_Places();
	Test_Detail();
	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILED");
	return Failures == 0 ? 0 : 1;
}
