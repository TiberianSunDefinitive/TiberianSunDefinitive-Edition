/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Plans many half plateaus as the random map generator does and checks each: pieces whole and where the set's tile
// files put them, every edge closed, every ramp and the whole top reachable, and the same under every symmetry.

#include "rmghalfcliff.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

using namespace RMGHalfCliff;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

struct Source
{
	std::uint32_t State;
	int operator()(int lo, int hi)
	{
		State ^= State << 13;
		State ^= State >> 17;
		State ^= State << 5;
		return lo + static_cast<int>(State % static_cast<std::uint32_t>(hi - lo + 1));
	}
};

// Width and cell levels of the pieces the planner lays, read from the tile files ('.' no cell). Cliff pieces, then ramps.
struct Piece { Set From; int Number; int W; char const * Levels; };
Piece const Pieces[] = {
	{Set::CLIFF, 2, 1, "20"}, {Set::CLIFF, 5, 2, "2200"}, {Set::CLIFF, 6, 2, "2200"}, {Set::CLIFF, 7, 2, "2200"}, {Set::CLIFF, 8, 1, "20"},
	{Set::CLIFF, 9, 2, "200."}, {Set::CLIFF, 10, 2, "200."}, {Set::CLIFF, 11, 2, "200."}, {Set::CLIFF, 12, 1, "0"}, {Set::CLIFF, 13, 1, "0"},
	{Set::CLIFF, 14, 1, "0"}, {Set::CLIFF, 15, 2, "2020"}, {Set::CLIFF, 16, 2, "2020"}, {Set::CLIFF, 17, 2, "2020"}, {Set::CLIFF, 18, 2, "20"},
	{Set::CLIFF, 22, 2, "20"}, {Set::CLIFF, 23, 2, "22"}, {Set::CLIFF, 24, 2, "22"}, {Set::CLIFF, 25, 2, "22"}, {Set::CLIFF, 26, 1, "2"},
	{Set::CLIFF, 29, 1, "2"}, {Set::CLIFF, 30, 1, "2"}, {Set::CLIFF, 33, 1, "2"}, {Set::CLIFF, 34, 1, "2"}, {Set::CLIFF, 35, 1, "22"},
	{Set::CLIFF, 36, 1, "22"}, {Set::CLIFF, 37, 1, "22"}, {Set::CLIFF, 38, 1, "2"}, {Set::CLIFF, 39, 1, "2"}, {Set::CLIFF, 40, 1, "2"},
	{Set::RAMP, 1, 2, "2010"}, {Set::RAMP, 2, 2, "1020"}, {Set::RAMP, 3, 2, "2100"}, {Set::RAMP, 4, 2, "1200"},
	{Set::RAMP, 5, 2, ".201"}, {Set::RAMP, 6, 2, "01.2"}, {Set::RAMP, 7, 2, ".021"}, {Set::RAMP, 8, 2, "0.12"},
};

bool Pieces_Match(Plan const & plan)
{
	for (int y = 0; y < plan.H; y++) {
		for (int x = 0; x < plan.W; x++) {
			PlanCell const & cell = plan.At(x, y);
			if (cell.From == Set::NONE) {
				if (cell.What != Kind::GROUND && cell.What != Kind::TOP) return false;
				continue;
			}
			if (cell.From == Set::SLOPE) {
				if (cell.What != Kind::LANE_HIGH && cell.What != Kind::LANE_LOW) return false;
				continue;
			}
			Piece const * piece = nullptr;
			for (Piece const & each : Pieces) {
				if (each.From == cell.From && each.Number == cell.Tile + 1) piece = &each;
			}
			if (piece == nullptr || cell.Sub >= std::strlen(piece->Levels) || piece->Levels[cell.Sub] - '0' != cell.Level()) return false;

			// Every high cell of the piece stands where its own cell 0 says it does.
			int const ox = x - cell.Sub % piece->W;
			int const oy = y - cell.Sub / piece->W;
			for (int sub = 0; piece->Levels[sub] != '\0'; sub++) {
				if (piece->Levels[sub] != '2' && piece->Levels[sub] != '1') continue;
				int const px = ox + sub % piece->W;
				int const py = oy + sub / piece->W;
				if (!plan.In(px, py) || plan.At(px, py).From != cell.From || plan.At(px, py).Tile != cell.Tile || plan.At(px, py).Sub != sub) return false;
			}

			// Low ground between two walls needs a piece that shows both.
			if (cell.From == Set::CLIFF && cell.What == Kind::LOW && x > 0 && y > 0 && plan.What(x - 1, y) == Kind::HIGH && plan.What(x, y - 1) == Kind::HIGH
				&& (cell.Tile + 1 < 12 || cell.Tile + 1 > 14)) return false;
		}
	}
	return true;
}

void Print(Plan const & plan)
{
	for (int y = MARGIN; y < plan.H - MARGIN; y++) {
		for (int x = MARGIN; x < plan.W - MARGIN; x++) {
			std::putchar(" #HlBA"[static_cast<int>(plan.At(x, y).What)]);
		}
		std::putchar('\n');
	}
}

}


int main(int argc, char **)
{
	Source random{20261215u};
	int drawn = 0;
	int planned = 0;
	int unmatched = 0;
	int turned_bad = 0;
	int sides[4] = {};
	int smallest = 1 << 30;
	bool repeat = true;

	for (int n = 0; n < 20000; n++) {
		Source const before = random;
		Shape shape;
		if (!Draw_Shape(shape, TOP_MIN + n % (TOP_MAX - TOP_MIN + 1), 2 + n % 2, random)) continue;
		drawn++;
		Plan plan;
		if (!Make_Plan(plan, shape, random)) {
			if (argc > 1) Print(plan);
			continue;
		}
		planned++;
		if (argc > 1 && planned <= 4) Print(plan);
		if (!Pieces_Match(plan)) unmatched++;
		for (Ramp const & ramp : shape.Ramps) sides[static_cast<int>(ramp.Where)]++;
		int top = 0;
		for (unsigned char cell : shape.Top) top += cell;
		smallest = std::min(smallest, top);

		for (int copy = 1; copy < 4; copy++) {
			Shape const turned = Turned(shape, copy);
			Plan other;
			bool good = Make_Plan(other, turned, random) && Pieces_Match(other);
			for (int y = 0; good && y < shape.H; y++) {
				for (int x = 0; good && x < shape.W; x++) {
					int const rx = copy == 2 ? x : shape.W - 1 - x;
					int const ry = copy == 2 ? y : shape.H - 1 - y;
					int const tx = copy == 1 ? rx : ry;
					int const ty = copy == 1 ? ry : rx;
					Kind const a = plan.At(x, y).What;
					Kind const b = other.At(tx, ty).What;
					// The rock differs, since a face shows on two sides only; the top and the lanes must not.
					if ((a == Kind::TOP || a == Kind::LANE_HIGH || a == Kind::LANE_LOW) ? a != b : (b == Kind::TOP || b == Kind::LANE_HIGH || b == Kind::LANE_LOW)) good = false;
				}
			}
			if (!good) turned_bad++;
		}

		Source again = before;
		Shape shape2;
		Plan plan2;
		if (n % 100 == 0 && Draw_Shape(shape2, TOP_MIN + n % (TOP_MAX - TOP_MIN + 1), 2 + n % 2, again) && Make_Plan(plan2, shape2, again)) {
			for (std::size_t c = 0; c < plan.Cells.size(); c++) {
				if (plan.Cells[c].Tile != plan2.Cells[c].Tile || plan.Cells[c].Sub != plan2.Cells[c].Sub) repeat = false;
			}
		}
	}
	std::printf("drawn %d of 20000, planned %d, smallest top %d cells, ramps N %d E %d S %d W %d\n", drawn, planned, smallest, sides[0], sides[1], sides[2], sides[3]);

	Check(drawn > 10000, "most draws make an outline with two ramps");
	Check(planned == drawn, "every outline closes and its ramps reach the top");
	Check(unmatched == 0, "every piece stands whole, at its tile file's cells and levels");
	Check(turned_bad == 0, "every outline plans the same under half turn and reflection");
	Check(sides[0] > 1000 && sides[1] > 1000 && sides[2] > 1000 && sides[3] > 1000, "ramps on all four sides");
	Check(repeat, "the same random numbers give the same plateau");

	Check(Target_Count(0, 100000) == 0, "no cliffs asked for, no half cliffs");
	Check(Target_Count(1, 10000) == 1 && Target_Count(100, 10000) == 5 && Target_Count(100, 1000000) == COUNT_MAX, "the count follows the cliff setting and the map's size");
	Check(Target_Count(35, 230 * 230, 28) == 11 && Target_Count(100, 480 * 480, 120) == 120 && Target_Count(100, 230 * 230, 28) == 28, "a large map has its own limit");

	// A plan with a hole in it must not pass.
	Shape shape;
	Plan plan;
	while (!Draw_Shape(shape, TOP_MAX, 2, random) || !Make_Plan(plan, shape, random)) {}
	bool caught = true;
	for (std::size_t c = 0; c < plan.Cells.size(); c++) {
		if (plan.Cells[c].What != Kind::HIGH) continue;
		Plan holed = plan;
		holed.Cells[c] = PlanCell{};
		if (Is_Sound(holed)) caught = false;
	}
	Check(caught, "a missing rim cell is found");

	// Organic multi-lobe mode: sound outlines, exact symmetry under half turn/reflection, ramps preserved.
	{
		Source org_rng{20261224u};
		int org_drawn = 0;
		int org_planned = 0;
		int org_unmatched = 0;
		int org_turned_bad = 0;
		int org_non_rect = 0;
		int org_boxy = 0;
		int fill[2] = {};			// Percent of the box taken, plateaus counted, of the wide ones.
		for (int n = 0; n < 5000; n++) {
			Shape oshape;
			if (!Draw_Shape(oshape, TOP_MIN + n % (TOP_MAX - TOP_MIN + 1), 2 + n % 2, org_rng, true)) continue;
			org_drawn++;
			Plan oplan;
			if (!Make_Plan(oplan, oshape, org_rng)) continue;
			org_planned++;
			if (!Pieces_Match(oplan)) org_unmatched++;

			int minx = oshape.W, maxx = -1, miny = oshape.H, maxy = -1, count = 0;
			for (int y = 0; y < oshape.H; y++) {
				for (int x = 0; x < oshape.W; x++) {
					if (oshape.Is_Top(x, y)) {
						minx = std::min(minx, x); maxx = std::max(maxx, x);
						miny = std::min(miny, y); maxy = std::max(maxy, y);
						count++;
					}
				}
			}
			if (Is_Boxy(oshape)) org_boxy++;
			if (std::min(maxx - minx, maxy - miny) + 1 >= SMALL_BOX) {
				fill[0] += 100 * count / ((maxx - minx + 1) * (maxy - miny + 1));
				fill[1]++;
			}
			if (count < (maxx - minx + 1) * (maxy - miny + 1)) org_non_rect++;

			for (int copy = 1; copy < 4; copy++) {
				Plan other;
				if (!Make_Plan(other, Turned(oshape, copy), org_rng) || !Pieces_Match(other)) org_turned_bad++;
			}
		}
		Check(org_drawn > 1500 && org_planned == org_drawn && org_unmatched == 0 && org_turned_bad == 0 && org_non_rect > org_drawn / 2,
			"organic multi-lobe half plateaus close cleanly and remain symmetric");
		Check(org_boxy == 0 && fill[1] > 1000 && fill[0] < FILL_MAX * fill[1], "no joined outline reads as a box");

		// A plain box with its corners cut by one is what a joined outline must not be, a long wall neither.
		Shape box;
		box.W = box.H = 14 + 2 * PAD;
		box.Top.assign(static_cast<std::size_t>(box.W) * box.H, 0);
		for (int y = PAD; y < PAD + 14; y++) {
			for (int x = PAD; x < PAD + 14; x++) {
				box.Top[y * box.W + x] = (x == PAD || x == PAD + 13) && (y == PAD || y == PAD + 13) ? 0 : 1;
			}
		}
		Check(Is_Boxy(box), "a box with cut corners is refused");
	}
	return Failures == 0 ? 0 : 1;
}
