/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The ground round Tiberium (groundgrowth.h): a cell's strength, its border, how it follows the map, which rows are uploaded

#include "groundgrowth.h"

#include <cstdio>
#include <cstdlib>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

float Strength(GroundGrowth const & g, int x, int y, GroundGrowth::Kind kind)
{
	return float(g.Row(y)[x * 4 + int(kind)]) / 255.0f * GrowthLook::STRENGTH_MAX;
}

bool Row_Is_Empty(GroundGrowth const & g, int y)
{
	for (int i = 0; i < g.Dimension() * 4; ++i) {
		if (g.Row(y)[i] != 0) {
			return false;
		}
	}
	return true;
}

void Test_Strength(void)
{
	Check(std::fabs(GroundGrowth::Strength_Of(0) - 0.55f) < 1e-6f && std::fabs(GroundGrowth::Strength_Of(11) - 1.10f) < 1e-6f, "strength: from the smallest crop to the largest");
	Check(GroundGrowth::Strength_Of(-3) == GroundGrowth::Strength_Of(0) && GroundGrowth::Strength_Of(40) == GroundGrowth::Strength_Of(11), "strength: a stage out of range counts as the nearest");
}

void Test_Border(void)
{
	GroundGrowth g;
	g.Reset(32);
	for (int y = 10; y < 20; ++y) {
		for (int x = 10; x < 20; ++x) {
			g.Set_Cell(x, y, GroundGrowth::GREEN, GroundGrowth::Strength_Of(11));
		}
	}
	g.Settle();
	Check(std::fabs(Strength(g, 15, 15, GroundGrowth::GREEN) - 1.10f) < 0.01f, "field: full strength in the middle");
	float const rim = Strength(g, 10, 15, GroundGrowth::GREEN);
	float const beside = Strength(g, 9, 15, GroundGrowth::GREEN);
	Check(rim < 1.0f && rim > GrowthLook::FULL * 0.95f, "field: a rim cell stays strong");
	Check(beside > GrowthLook::FROM && beside < 0.5f, "field: it comes into the cell beside the field ...");
	Check(Strength(g, 8, 15, GroundGrowth::GREEN) < GrowthLook::FROM && Strength(g, 7, 15, GroundGrowth::GREEN) == 0.0f, "... and is over in the next");
	Check(Strength(g, 15, 15, GroundGrowth::BLUE) == 0.0f, "field: green has no blue in it");
	Check(g.Row(15)[15 * 4 + 2] == 0 && g.Row(15)[15 * 4 + 3] == 0, "field: the other two bytes stay 0");
	g.Set_Cell(0, 0, GroundGrowth::BLUE, 1.0f);
	g.Set_Cell(31, 31, GroundGrowth::BLUE, 1.0f);
	g.Set_Cell(25, 5, GroundGrowth::GREEN, GroundGrowth::Strength_Of(11));
	g.Settle();
	Check(Strength(g, 25, 5, GroundGrowth::GREEN) > 0.5f, "field: a cell on its own keeps half its strength");
	Check(Strength(g, 0, 0, GroundGrowth::BLUE) > 0.3f && Strength(g, 31, 31, GroundGrowth::BLUE) > 0.3f && Strength(g, 31, 0, GroundGrowth::BLUE) == 0.0f,
		"field: the map's corners");
}

void Test_Ease(void)
{
	GroundGrowth g;
	g.Reset(16);
	int first = 0;
	int last = 0;
	Check(g.Take_Rows(first, last) && first == 0 && last == 15, "rows: a new field is uploaded whole");
	Check(!g.Take_Rows(first, last), "rows: and once");
	g.Set_Cell(8, 8, GroundGrowth::GREEN, 1.0f);
	Check(Row_Is_Empty(g, 8), "ease: a crop that appears does not show at once");
	float before = 0.0f;
	bool rises = true;
	float largest = 0.0f;
	for (int i = 0; i < 30; ++i) {
		g.Ease(GrowthLook::STEP_SECONDS);
		float const now = Strength(g, 8, 8, GroundGrowth::GREEN);
		rises = rises && now >= before;
		largest = std::max(largest, now - before);
		before = now;
	}
	Check(rises && largest < 0.06f, "ease: it rises in small steps");
	Check(g.Take_Rows(first, last) && first == 6 && last == 10, "rows: the cell's and two to either side");
	for (int i = 0; i < 60; ++i) {
		g.Ease(GrowthLook::STEP_SECONDS);
	}
	g.Take_Rows(first, last);
	float const full = Strength(g, 8, 8, GroundGrowth::GREEN);
	g.Ease(1.0f);
	Check(!g.Take_Rows(first, last) && before > full * 0.9f, "ease: all but there after a second and a half, and then at rest");
	g.Set_Cell(8, 8, GroundGrowth::GREEN, 1.0f);
	g.Ease(1.0f);
	Check(!g.Take_Rows(first, last), "ease: the same crop again moves nothing");
	g.Set_Cell(8, 8, GroundGrowth::BLUE, 1.0f);
	g.Ease(0.2f);
	Check(Strength(g, 8, 8, GroundGrowth::GREEN) > 0.0f && Strength(g, 8, 8, GroundGrowth::BLUE) > 0.0f, "ease: one kind goes over into the other");
	g.Set_Cell(8, 8, GroundGrowth::GREEN, 0.0f);
	for (int i = 0; i < 100; ++i) {
		g.Ease(GrowthLook::STEP_SECONDS);
	}
	Check(Row_Is_Empty(g, 6) && Row_Is_Empty(g, 7) && Row_Is_Empty(g, 8) && Row_Is_Empty(g, 9), "ease: a harvested cell leaves nothing");
}

/// Cells come and go here and there while the field moves on. What is left at the end is the field that is made of the last crops at once.
void Test_Parts(void)
{
	static constexpr int SIZE = 48;
	static int crop[SIZE][SIZE];
	unsigned dice = 7u;
	auto const roll = [&dice](unsigned sides) { dice = dice * 1103515245u + 12345u; return int((dice >> 16) % sides); };
	auto const set = [](GroundGrowth & g, int x, int y, int what) {
		g.Set_Cell(x, y, what > 20 ? GroundGrowth::BLUE : GroundGrowth::GREEN, what == 0 ? 0.0f : GroundGrowth::Strength_Of(what % 20));
	};
	GroundGrowth parts;
	parts.Reset(SIZE);
	for (int step = 0; step < 400; ++step) {
		for (int n = roll(4); n > 0; --n) {
			int const x = roll(6) == 0 ? (SIZE - 1) * roll(2) : roll(SIZE);
			int const y = roll(6) == 0 ? (SIZE - 1) * roll(2) : roll(SIZE);
			crop[y][x] = roll(3) == 0 ? 0 : roll(12) + 20 * roll(2) + 1;
			set(parts, x, y, crop[y][x]);
		}
		parts.Ease(GrowthLook::STEP_SECONDS);
	}
	for (int step = 0; step < 100; ++step) {
		parts.Ease(GrowthLook::STEP_SECONDS);
	}
	GroundGrowth whole;
	whole.Reset(SIZE);
	for (int y = 0; y < SIZE; ++y) {
		for (int x = 0; x < SIZE; ++x) {
			set(whole, x, y, crop[y][x]);
		}
	}
	whole.Settle();
	int apart = 0;
	int filled = 0;
	for (int y = 0; y < SIZE; ++y) {
		for (int i = 0; i < SIZE * 4; ++i) {
			apart += (parts.Row(y)[i] != whole.Row(y)[i]) ? 1 : 0;
			filled += (whole.Row(y)[i] != 0) ? 1 : 0;
		}
	}
	Check(filled > SIZE * SIZE && apart == 0, "parts: many small changes end in the same field as one large one");
}

} // namespace

int main(void)
{
	Test_Strength();
	Test_Border();
	Test_Ease();
	Test_Parts();
	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
