/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The displaced water's field, clock and dam finder (waterdispmath.h).

#include "waterdispmath.h"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace WaterDispMath;

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-90s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static float Peak(std::vector<Texel> const & field)
{
	float peak = 0.0f;
	for (Texel const & t : field) {
		peak = std::max(peak, std::fabs(t.H));
	}
	return(peak);
}

static void Test_Layer(Layer const & layer, char const * dies, char const * dry)
{
	int const n = 64;
	std::vector<Texel> field(size_t(n * n));
	std::vector<Texel> next;
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			// A checkerboard spike is what an unstable step grows first; the right part is a beach and then land.
			Texel & t = field[size_t(x + y * n)];
			t.Depth = (x < 48) ? std::min(float(48 - x) / float(SUB), 4.0f) : 0.0f;
			if (x > 20 && x < 28 && y > 28 && y < 36) {
				t.H = t.Prev = ((x + y) & 1) ? 10.0f : -10.0f;
			}
		}
	}
	float highest = 0.0f;
	bool land_dry = true;
	for (int step = 0; step < QUIET_STEPS; ++step) {
		Step(layer, field, next, n);
		field.swap(next);
		highest = std::max(highest, Peak(field));
		for (int y = 0; y < n; ++y) {
			land_dry = land_dry && field[size_t(50 + y * n)].H == 0.0f;
		}
	}
	std::printf("highest %.2f, left %.3f\n", highest, Peak(field));
	// The spike may swing past its own height once, never grow.
	Check(highest < 30.0f && Peak(field) < 0.6f, dies);
	Check(land_dry, dry);
}

static void Test_Field(void)
{
	Test_Layer(FAST, "fast layer: a rough push stays bounded and dies away", "fast layer: no wave on land");
	Test_Layer(SLOW, "slow layer: a rough push stays bounded and dies away", "slow layer: no wave on land");

	int const n = 96;
	std::vector<Texel> field(size_t(n * n));
	std::vector<Texel> next;
	for (Texel & t : field) {
		t.Depth = 4.0f;
	}
	field[size_t(48 + 48 * n)].H = field[size_t(48 + 48 * n)].Prev = 40.0f;
	for (int step = 0; step < 20; ++step) {
		Step(FAST, field, next, n);
		field.swap(next);
	}
	float const right = field[size_t(60 + 48 * n)].H;
	Check(right != 0.0f && std::fabs(right - field[size_t(36 + 48 * n)].H) < 1.0e-4f && std::fabs(right - field[size_t(48 + 60 * n)].H) < 1.0e-4f,
		"a ring runs out the same way on every side");

	float sum = 0.0f;
	for (int step = 0; step < BLAST_STEPS; ++step) {
		sum += Blast_Push(step);
	}
	Check(Blast_Push(0) == 1.0f && std::fabs(sum) < 1.5f && Blast_Push(BLAST_STEPS) == 0.0f && Blast_Push(-1) == 0.0f, "a blast's push sums to about nothing and ends");
}

static void Test_Window(void)
{
	Check(Wrap(-1, 8) == 7 && Wrap(8, 8) == 0 && Floor_Div(-1, 8) == -1 && Floor_Div(-8, 8) == -1 && Floor_Div(7, 8) == 0, "wrap and floor division below zero");
	Check(Side_For(20.0f) == MIN_BLOCKS && Side_For(10000.0f) == 0 && Side_For(100.0f) * BLOCK_CELLS >= 120, "window sizes hold the view and its margin");
	Check(Side_For(60.0f, 160.0f) == Side_For(160.0f) && Side_For(160.0f, 60.0f) == Side_For(160.0f) && Side_For(60.0f, 0.0f) == Side_For(60.0f), "a zoomed view keeps the widest one's window");
	Check(Side_For(60.0f, 10000.0f) == Side_For(60.0f) && Side_For(10000.0f, 60.0f) == 0, "a widest view too large for the field counts for nothing");

	Window const a = Place(Window(), 12, 100.0f, 60.0f, 30.0f);
	Window const b = Place(a, 12, 101.0f, 60.0f, 30.0f);
	Window const c = Place(b, 12, 160.0f, 60.0f, 30.0f);
	Check(a.X0 == b.X0 && a.Y0 == b.Y0 && c.X0 != b.X0 && c.Y0 == b.Y0, "the window stays until the view leaves it, each axis alone");
	Check(c.X0 * BLOCK_CELLS <= 130 && (c.X0 + 12) * BLOCK_CELLS >= 190, "a moved window holds the view");

	Slots slots;
	slots.Move(a);
	for (int y = a.Y0; y < a.Y0 + a.Side; ++y) {
		for (int x = a.X0; x < a.X0 + a.Side; ++x) {
			slots.Drawn(x, y, false);
		}
	}
	Window d = a;
	d.X0 += 2;
	slots.Move(d);
	bool right = true;
	for (int y = d.Y0; y < d.Y0 + d.Side; ++y) {
		for (int x = d.X0; x < d.X0 + d.Side; ++x) {
			right = right && slots.Stale(x, y) == !a.Has(x, y);
		}
	}
	Check(right, "only blocks new to the window are stale after a move");
	int const bx = d.X0 + d.Side - 1;
	slots.Drawn(bx, d.Y0, true);
	bool const once = slots.Rests(bx, d.Y0);
	slots.Drawn(bx, d.Y0, true);
	bool const twice = slots.Rests(bx, d.Y0);
	slots.Drawn(bx, d.Y0, false);
	Check(!once && twice && !slots.Rests(bx, d.Y0), "a level block rests once both textures hold it, and wakes when it moves");
	slots.Drawn(bx, d.Y0, true);
	slots.Drawn(bx, d.Y0, true);
	slots.Renew_All();
	Check(!slots.Rests(bx, d.Y0) && slots.Stale(bx, d.Y0), "levelling the field wakes every block");

	Reach reach;
	reach.Push(10, 10, 0);
	Check(reach.Has(11, 9, 0) && !reach.Has(12, 10, 0) && !reach.Has(30, 10, 500), "a push moves its own block and those beside it first");
	bool ahead = true;
	for (int step = 0; step < 280; ++step) {
		// The front has run this far from the edge of the pushed block.
		int const at = 10 + 1 + int(float(step) * FAST.Speed / STEPS_PER_FRAME) / BLOCK_CELLS;
		ahead = ahead && reach.Has(at, 10, step);
	}
	Check(ahead, "the stepped blocks run ahead of the wave");
	reach.Drop_Old(QUIET_STEPS);
	Check(!reach.Has(10, 10, QUIET_STEPS), "a place at rest is let go");

	Box const all = { a.X0, a.Y0, a.X0 + a.Side, a.Y0 + a.Side };
	Box const shared = Shared(all, d);
	Window far_away = a;
	far_away.X0 += 100;
	Box const none = Shared(all, far_away);
	Check(shared.X0 == d.X0 && shared.X1 == all.X1 && shared.Y0 == all.Y0 && none.X0 == none.X1, "the readable box is what both windows hold");
}

static void Test_Stepper(void)
{
	Stepper stepper;
	int steps = 0;
	Check(stepper.Advance(100.0, steps) == Stepper::JUMPED && steps == 0, "the first picture takes no step");
	int total = 0;
	for (int i = 1; i <= 100; ++i) {
		stepper.Advance(100.0 + 0.1 * i, steps);
		total += steps;
	}
	Check(total == 20 || total == 19, "steps follow the game clock, not the picture rate");
	stepper.Advance(110.0, steps);
	Check(steps <= 1, "a paused game takes no step");
	Check(stepper.Advance(109.5, steps) == Stepper::STEADY && steps == 0, "a clock a little behind is no time");
	Check(stepper.Advance(116.0, steps) == Stepper::STEADY && steps == MAX_STEPS, "a long picture takes no more than the most steps");
	Check(stepper.Advance(400.0, steps) == Stepper::JUMPED && stepper.Advance(20.0, steps) == Stepper::JUMPED, "a load or a new map levels the water");
}

static void Test_Dam(void)
{
	// GDI 6A: a 2 x 5 dam at 44,51; the river lies 4 levels higher on the -X side, its water 3 cells off, and 1 cell off on the +X side.
	auto river = [](int x, int y) {
		DamCell c;
		c.Valid = x >= 0 && y >= 0;
		c.Water = y >= 50 && y <= 56 && (x <= 41 || x >= 46);
		c.Height = (x <= 44) ? 8 : 4;
		return(c);
	};
	DamSides const a = Find_Dam_Sides(44, 51, 45, 55, 8, river);
	Check(a.Found && a.UpWater && a.DownWater && a.DownX == 1.0f && a.DownY == 0.0f, "a dam pours toward the lower river");
	Check(a.UpCells == 3 && a.DownCells == 1 && a.UpHeight == 8 && a.DownHeight == 4, "the water on both sides is found");

	auto turned = [&river](int x, int y) { return(river(90 - y, x)); };
	DamSides const b = Find_Dam_Sides(51, 45, 55, 46, 8, turned);
	Check(b.Found && b.DownX == 0.0f && b.DownY == -1.0f, "a dam lying the other way pours the other way");

	DamSides const none = Find_Dam_Sides(44, 51, 45, 55, 8, [](int, int) { return(DamCell{ 4, false, true }); });
	Check(!none.Found, "no river, no wave");
}

int main(void)
{
	Test_Field();
	Test_Window();
	Test_Stepper();
	Test_Dam();
	std::printf("%d failure(s)\n", Failures);
	return(Failures != 0 ? 1 : 0);
}
