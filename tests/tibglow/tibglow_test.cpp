/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The Tiberium field glow and sparks (tibglow.h): the glow follows how dense the field is, the sparks follow their chance.

#include "tibglow.h"

#include <cmath>
#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

/*
 * The summed bells at sample (px, py) of grown cells on the isometric lattice (cell X, Y at screen X = 24 (X - Y),
 * Y = 12 (X + Y) pixels), every cell for which keep(X, Y) holds, inside a square of 40 cells round the origin.
 */
template <class Keep>
float Field_Sum(float px, float py, Keep keep)
{
	namespace L = TibGlowLook;
	float sum = 0.0f;
	for (int y = -40; y <= 40; y++) {
		for (int x = -40; x <= 40; x++) {
			if (!keep(x, y)) {
				continue;
			}
			float const sx = 24.0f * float(x - y) / float(L::SCALE);
			float const sy = 12.0f * float(x + y) / float(L::SCALE);
			sum += L::GROWN * TibGlow::Bell(px - sx, py - sy);
		}
	}
	return sum;
}

void Test_Bell(void)
{
	namespace L = TibGlowLook;
	Check(std::fabs(TibGlow::Bell(0.0f, 0.0f) - 1.0f) < 1e-6f, "bell: 1 at its source");
	Check(TibGlow::Bell(float(L::RX), 0.0f) == 0.0f && TibGlow::Bell(0.0f, float(L::RY)) == 0.0f, "bell: 0 at its rim");
	Check(TibGlow::Bell(float(L::RX) - 0.01f, 0.0f) < 1e-5f, "bell: reaches 0 smoothly (no step at the rim)");
	bool falls = true;
	for (int i = 1; i <= 20; i++) {
		falls = falls && TibGlow::Bell(float(i) * 0.9f, float(i) * 0.45f) <= TibGlow::Bell(float(i - 1) * 0.9f, float(i - 1) * 0.45f);
	}
	Check(falls, "bell: falls steadily from its source");
}

void Test_Level(void)
{
	namespace L = TibGlowLook;
	Check(TibGlow::Level(0.0f) == 0.0f, "level: none without Tiberium");
	Check(std::fabs(TibGlow::Level(L::FULL) - 1.0f) < 1e-5f, "level: 1 over a field of grown cells");
	bool rises = true;
	for (int i = 1; i <= 40; i++) {
		rises = rises && TibGlow::Level(L::FULL * 0.05f * float(i)) > TibGlow::Level(L::FULL * 0.05f * float(i - 1));
	}
	Check(rises, "level: rises with density");
	Check(TibGlow::Level(L::FULL * 4.0f) < 1.0f / (1.0f - std::exp(-L::CURVE)), "level: bounded however dense");

	// The lattice: the sum in a large field's middle is FULL, a lone cell gives little, a field's edge about half.
	float const middle = Field_Sum(0.0f, 0.0f, [](int, int) { return true; });
	std::printf("  sum in a field's middle %.0f, FULL %.0f\n", middle, L::FULL);
	Check(std::fabs(middle / L::FULL - 1.0f) < 0.05f, "lattice: the sum under a field of grown cells is FULL");
	float const lone = TibGlow::Level(Field_Sum(0.0f, 0.0f, [](int x, int y) { return x == 0 && y == 0; }));
	Check(lone < 0.15f, "lattice: a lone cell glows little");
	float const edge = TibGlow::Level(Field_Sum(0.0f, 0.0f, [](int x, int) { return x <= 0; }));
	std::printf("  level: lone cell %.3f, field edge %.3f\n", lone, edge);
	Check(edge > 0.45f && edge < 0.85f, "lattice: a field's edge glows less than its middle");
	// Smooth: one sample apart anywhere across a field's edge the level changes by little.
	float worst = 0.0f;
	for (int i = -30; i < 30; i++) {
		float const a = TibGlow::Level(Field_Sum(float(i), 0.0f, [](int x, int y) { return x - y <= 0; }));
		float const b = TibGlow::Level(Field_Sum(float(i + 1), 0.0f, [](int x, int y) { return x - y <= 0; }));
		worst = std::max(worst, std::fabs(a - b));
	}
	std::printf("  largest change one sample apart across an edge %.3f\n", worst);
	Check(worst < 0.08f, "lattice: no hard edge across a field's border");
	// No cell pattern: inside a field the level does not ripple from cell to cell.
	float lo = 1.0e30f, hi = 0.0f;
	for (int i = 0; i < 12; i++) {
		float const v = Field_Sum(float(i) * 0.5f, float(i) * 0.25f, [](int, int) { return true; });
		lo = std::min(lo, v);
		hi = std::max(hi, v);
	}
	std::printf("  inside a field: sum %.1f .. %.1f\n", lo, hi);
	Check((hi - lo) / hi < 0.02f, "lattice: no cell ripple inside a field");
}

void Test_Peak(void)
{
	namespace L = TibGlowLook;
	Check(TibGlow::Peak(0.0f) == L::DAY && TibGlow::Peak(1.0f) == L::NIGHT, "peak: day and night strengths");
	Check(TibGlow::Peak(1.0f) > 5.0f * TibGlow::Peak(0.0f), "peak: strong at night, faint by day");
	// The densest middle at full night, breathing at its height, stays well short of flat white (fs_haze_resolve.sc:
	// colour x level x breathing x peak, the brightest channel 1).
	float const top = TibGlow::Peak(1.0f) * (1.0f + L::BREATH) / (1.0f - std::exp(-L::CURVE));
	std::printf("  brightest glow at full night %.3f\n", top);
	Check(top < 0.85f, "peak: the densest middle does not clip to white at night");
}

void Test_Haze_Mix(void)
{
	namespace L = TibGlowLook;
	Check(TibGlow::Haze_Mix(0.0f, 0.0f, 1.0f, 1.0f, 1.0f) == 0.0f, "haze mix: none without density");
	float const night_gap = TibGlow::Haze_Mix(1.0f, 1.0f, 0.0f, 0.0f, 1.0f);
	float const night_plume = TibGlow::Haze_Mix(1.0f, 1.0f, 0.85f, 0.70f, 1.0f);
	std::printf("  night haze mix: clearing %.3f, billowing plume %.3f\n", night_gap, night_plume);
	Check(night_plume > night_gap * 3.0f, "haze mix: billowing plumes stand out cleanly from clearings");
	Check(night_plume * TibGlow::Peak(1.0f) * (1.0f + L::BREATH) < 0.85f, "haze mix: billowing night peak stays below white clip");
	float const day_gap = TibGlow::Haze_Mix(1.0f, 1.0f, 0.0f, 0.0f, 0.0f) * TibGlow::Peak(0.0f);
	float const day_wisp = TibGlow::Haze_Mix(1.0f, 1.0f, 0.75f, 0.80f, 0.0f) * TibGlow::Peak(0.0f);
	std::printf("  day haze strength: clearing %.3f, mist wisp %.3f\n", day_gap, day_wisp);
	Check(day_gap < 0.01f && day_wisp > 0.10f && day_wisp < 0.25f, "haze mix: delicate wisps by day without staining ground");
	float const rim_flat = TibGlow::Haze_Mix(0.35f, 0.35f, 0.0f, 0.0f, 1.0f);
	float const rim_lobe = TibGlow::Haze_Mix(0.35f, 0.35f, 0.75f, 0.65f, 1.0f);
	Check(rim_flat < 0.05f && rim_lobe > rim_flat * 6.0f, "haze mix: field perimeter breaks up into mist lobes");
	Check(L::WHITEN <= 0.10f, "haze mix: low whitening preserves species colour");
}

void Test_Sparks(void)
{
	float const period = 7.0f, span = 4.0f, life = 1.5f;
	Check(!TibGlow::Spark_Slot(17u, 3.0f, 0.0f, period, span, life).Lit, "sparks: none at chance 0");
	TibGlow::Spark const a = TibGlow::Spark_Slot(1234u, 55.5f, 0.6f, period, span, life);
	TibGlow::Spark const b = TibGlow::Spark_Slot(1234u, 55.5f, 0.6f, period, span, life);
	Check(a.Lit == b.Lit && a.Age == b.Age && a.Key == b.Key, "sparks: the same slot and time give the same spark");
	// Over many slots and times the share lit is chance x the mean life over the mean cycle.
	for (float chance : { 0.2f, 0.75f }) {
		int lit = 0, total = 0;
		bool ages = true;
		for (uint32_t slot = 0; slot < 4000; slot++) {
			for (int k = 0; k < 10; k++) {
				TibGlow::Spark const s = TibGlow::Spark_Slot(slot * 2654435761u, 13.0f + 3.7f * float(k), chance, period, span, life);
				total++;
				if (s.Lit) {
					lit++;
					ages = ages && s.Age >= 0.0f && s.Age < 1.0f;
				}
			}
		}
		float const share = float(lit) / float(total);
		float const want = chance * life / (period + 0.5f * span);
		std::printf("  chance %.2f: lit share %.4f, expected about %.4f\n", chance, share, want);
		Check(std::fabs(share / want - 1.0f) < 0.15f, "sparks: the share lit follows the chance");
		Check(ages, "sparks: a lit spark's age is within its life");
	}
	Check(TibGlow::Spark_Envelope(0.0f) == 0.0f && TibGlow::Spark_Envelope(1.0f) == 0.0f, "sparks: dark at birth and death");
	Check(TibGlow::Spark_Envelope(0.12f) > 0.75f, "sparks: bright soon after lighting");
	// Game time: a slot stands still while time does.
	TibGlow::Spark const p0 = TibGlow::Spark_Slot(99u, 40.0f, 1.0f, period, span, life);
	TibGlow::Spark const p1 = TibGlow::Spark_Slot(99u, 40.0f, 1.0f, period, span, life);
	Check(p0.Age == p1.Age, "sparks: no change while game time stands");
}

} // namespace

int main(void)
{
	Test_Bell();
	Test_Level();
	Test_Peak();
	Test_Haze_Mix();
	Test_Sparks();
	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
