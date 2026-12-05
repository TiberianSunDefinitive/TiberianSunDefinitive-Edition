/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Screen blocks (screenblocks.h): marking, clipping and the runs a pass is drawn as.

#include "screenblocks.h"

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

// Every pixel of the rectangle lies in some run, and every run lies inside the view.
bool Covers(std::vector<ScreenBlocks::Run> const & runs, int x0, int y0, int x1, int y1)
{
	for (int y = y0; y < y1; ++y) {
		for (int x = x0; x < x1; ++x) {
			bool in = false;
			for (auto const & r : runs) {
				in = in || (x >= r.X0 && x < r.X1 && y >= r.Y0 && y < r.Y1);
			}
			if (!in) {
				return false;
			}
		}
	}
	return true;
}

}

int main()
{
	using namespace ScreenBlocks;
	Grid g;
	std::vector<Run> runs;

	g.Reset(3840, 2160);
	Check(g.Columns() == 60 && g.Rows_() == 68, "a 3840 x 2160 view has 60 x 68 blocks");
	g.Runs(runs, 4096);
	Check(g.Marked() == 0 && runs.empty(), "an empty grid gives no run");

	g.Mark(10, 10, 20, 20);
	Check(g.Marked() == 1 && g.At(0, 0), "a small rectangle marks its one block");
	g.Mark(60, 30, 70, 40);
	Check(g.Marked() == 4, "a rectangle across a block corner marks the four blocks it touches");
	g.Mark(64, 32, 128, 64);
	Check(g.Marked() == 4 && !g.At(2, 1) && !g.At(1, 2), "the exclusive right and bottom edges mark no further block");
	g.Runs(runs, 4096);
	Check(runs.size() == 2 && runs[0].X0 == 0 && runs[0].X1 == 128 && runs[0].Y0 == 0 && runs[0].Y1 == 32, "neighbouring blocks in a row become one run");
	Check(Covers(runs, 10, 10, 20, 20) && Covers(runs, 60, 30, 70, 40) && Covers(runs, 64, 32, 128, 64), "the runs cover every marked rectangle");

	g.Reset(100, 50);
	g.Mark(-40, -40, 500, 500);
	g.Runs(runs, 4096);
	Check(g.Marked() == 4 && runs.size() == 2, "a rectangle past the view is clipped to it");
	Check(runs[0].X1 == 100 && runs[1].Y1 == 50, "runs at the view's right and bottom edge end at the view");
	g.Mark(-10, -10, 0, 0);
	Check(g.Marked() == 4, "a rectangle wholly outside marks nothing");

	g.Reset(640, 64);
	for (int c = 0; c < 10; c += 2) {
		g.Mark(c * BLOCK_W, 0, c * BLOCK_W + 1, 1);
	}
	g.Runs(runs, 4096);
	Check(runs.size() == 5, "separate blocks in a row are separate runs");
	g.Runs(runs, 8);
	Check(runs.size() == 1 && runs[0].X0 == 0 && runs[0].X1 == 8 * BLOCK_W + BLOCK_W, "past the run limit a row is covered by its marked span");
	Check(Covers(runs, 0, 0, 1, 1) && Covers(runs, 8 * BLOCK_W, 0, 8 * BLOCK_W + 1, 1), "the span still covers the row's marks");

	Grid a;
	Grid b;
	a.Reset(256, 64);
	b.Reset(256, 64);
	a.Mark(0, 0, 1, 1);
	b.Mark(0, 0, 1, 1);
	b.Mark(200, 40, 201, 41);
	a.Merge(b);
	Check(a.Marked() == 2 && a.At(3, 1), "merging adds the other grid's marks once");
	Grid c;
	c.Reset(512, 64);
	c.Mark(300, 0, 301, 1);
	a.Merge(c);
	Check(a.Marked() == 2, "a grid of another size is not merged");

	g.Reset(640, 320);
	Check(!g.Any(0, 0, 640, 320), "an empty grid holds nothing anywhere");
	g.Mark(300, 200, 310, 210);
	Check(g.Any(250, 150, 301, 201) && g.Any(-100, -100, 1000, 1000), "a rectangle over the marked block finds it");
	Check(g.Any(256, 192, 257, 193), "a rectangle touching only the marked block's corner pixel finds it");
	Check(!g.Any(0, 0, 256, 192) && !g.Any(320, 0, 640, 320) && !g.Any(0, 224, 640, 320), "rectangles in other blocks find nothing");
	Check(!g.Any(-50, -50, 0, 0) && !g.Any(700, 400, 800, 500), "rectangles outside the view find nothing");

	g.Reset(3840, 2160);
	g.Mark(0, 0, 3840, 2160);
	g.Runs(runs, 4096);
	Check(g.Marked() == 60 * 68 && runs.size() == 68, "a full view is one run a row");

	std::printf("%s\n", Failures == 0 ? "All screen block checks passed." : "Screen block checks FAILED.");
	return Failures == 0 ? 0 : 1;
}
