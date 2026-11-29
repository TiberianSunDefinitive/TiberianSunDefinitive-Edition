/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "shroudsync.h"

#include <algorithm>

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

static int g_failures = 0;
static int moved_frames = 0;

static void Check(bool cond, char const * msg)
{
	if (!cond) {
		std::printf("FAIL: %s\n", msg);
		++g_failures;
	}
}

static ShroudSync::View Make_View(int px, int py)
{
	ShroudSync::View view;
	view.PixelX = px;
	view.PixelY = py;
	view.Width = 3840;
	view.Height = 2160;
	return(view);
}

static void Test_First_Frame_Walks_Everything(void)
{
	ShroudSync::Tracker tracker;
	Check(tracker.Plan_For(Make_View(0, 0)) == ShroudSync::Plan::Full, "a new tracker asks for a full walk");
}

static void Test_Quiet_Frames_Skip(void)
{
	ShroudSync::Tracker tracker;
	tracker.Done(Make_View(10, 20));
	Check(tracker.Plan_For(Make_View(10, 20)) == ShroudSync::Plan::Skip, "nothing changed means no walk");
	Check(tracker.Plan_For(Make_View(10, 20)) == ShroudSync::Plan::Skip, "asking again changes nothing");
}

static void Test_Touched_Cells_Are_Listed_Once_Walked(void)
{
	ShroudSync::Tracker tracker;
	tracker.Done(Make_View(0, 0));
	tracker.Touch_Cell(5, 7);
	tracker.Touch_Cell(300, 149);
	Check(tracker.Plan_For(Make_View(0, 0)) == ShroudSync::Plan::Cells, "a touched cell asks for a cell refresh");
	Check(tracker.Dirty_Cells().size() == 2, "both touched cells are listed");
	Check(ShroudSync::Tracker::Unpack_X(tracker.Dirty_Cells()[1]) == 300, "x survives packing");
	Check(ShroudSync::Tracker::Unpack_Y(tracker.Dirty_Cells()[1]) == 149, "y survives packing");
	tracker.Done(Make_View(0, 0));
	Check(tracker.Plan_For(Make_View(0, 0)) == ShroudSync::Plan::Skip, "the list is cleared once walked");
}

static void Test_View_Change_Walks_Everything(void)
{
	ShroudSync::Tracker tracker;
	tracker.Done(Make_View(0, 0));
	Check(tracker.Plan_For(Make_View(1, 0)) == ShroudSync::Plan::Moved, "a small horizontal scroll is incremental");
	Check(tracker.Plan_For(Make_View(0, 1)) == ShroudSync::Plan::Moved, "a small vertical scroll is incremental");
	Check(tracker.Plan_For(Make_View(5000, 0)) == ShroudSync::Plan::Full, "a jump walks the view");
	Check(tracker.Plan_For(Make_View(0, -5000)) == ShroudSync::Plan::Full, "a vertical jump walks the view");
	ShroudSync::View resized = Make_View(0, 0);
	resized.Width = 1920;
	Check(tracker.Plan_For(resized) == ShroudSync::Plan::Full, "a new view size walks the view");
	ShroudSync::View local = Make_View(0, 0);
	local.LocalHeight = 40;
	Check(tracker.Plan_For(local) == ShroudSync::Plan::Full, "a resized local area walks the view");
}

static void Test_Band_Matches_The_Walk(void)
{
	ShroudSync::Band band;
	band.BaseX = -3;
	band.BaseY = 10;
	band.XCount = 5;
	band.YCount = 7;

	// Visit the cells in the order Tactical::Draw_Shroud does and mark them.
	bool visited[40][40] = {};
	for (int iy = 0; iy < band.YCount; iy++) {
		int x = band.BaseX + iy / 2;
		int y = band.BaseY + (iy + 1) / 2;
		for (int ix = band.XCount; ix > 0; ix--) {
			visited[x + 10][y] = true;
			x += 1;
			y -= 1;
		}
	}

	bool same = true;
	for (int x = -10; x < 30; x++) {
		for (int y = 0; y < 40; y++) {
			if (band.Contains(x, y) != visited[x + 10][y]) {
				same = false;
			}
		}
	}
	Check(same, "the band holds exactly the cells the walk visits");
}

static void Test_Touch_All_And_Overflow(void)
{
	ShroudSync::Tracker tracker;
	tracker.Done(Make_View(0, 0));
	tracker.Touch_Cell(1, 1);
	tracker.Touch_All();
	Check(tracker.Plan_For(Make_View(0, 0)) == ShroudSync::Plan::Full, "touch all asks for a full walk");
	Check(tracker.Dirty_Cells().empty(), "touch all drops the cell list");
	tracker.Touch_Cell(2, 2);
	Check(tracker.Dirty_Cells().empty(), "cells touched while a full walk is pending are not listed");
	tracker.Done(Make_View(0, 0));
	Check(tracker.Plan_For(Make_View(0, 0)) == ShroudSync::Plan::Skip, "a full walk settles everything");

	for (size_t i = 0; i < ShroudSync::Tracker::MAX_DIRTY; i++) {
		tracker.Touch_Cell((int)(i % 200), (int)(i / 200));
	}
	Check(tracker.Plan_For(Make_View(0, 0)) == ShroudSync::Plan::Cells, "the list may fill up");
	tracker.Touch_Cell(0, 0);
	Check(tracker.Plan_For(Make_View(0, 0)) == ShroudSync::Plan::Full, "one cell too many becomes a full walk");
}

static void Test_Invalidate(void)
{
	ShroudSync::Tracker tracker;
	tracker.Done(Make_View(0, 0));
	tracker.Invalidate();
	Check(tracker.Plan_For(Make_View(0, 0)) == ShroudSync::Plan::Full, "an invalidated tracker walks the view");
	Check(tracker.Dirty_Cells().empty(), "invalidate drops the cell list");
}

static void Test_Terrain_Watch(void)
{
	ShroudSync::Tracker & tracker = ShroudSync::Get();
	int tile = 4;
	unsigned char sub = 2;
	char height = 3;

	tracker.Done(Make_View(0, 0));
	{
		ShroudSync::TerrainWatch watch(tile, sub, height);
	}
	Check(tracker.Plan_For(Make_View(0, 0)) == ShroudSync::Plan::Skip, "an unchanged tile reports nothing");
	{
		ShroudSync::TerrainWatch watch(tile, sub, height);
		sub = 5;
	}
	Check(tracker.Plan_For(Make_View(0, 0)) == ShroudSync::Plan::Full, "a changed sub-tile asks for a full walk");

	tracker.Done(Make_View(0, 0));
	{
		ShroudSync::TerrainWatch watch(tile, sub, height);
		height = 7;
	}
	Check(tracker.Plan_For(Make_View(0, 0)) == ShroudSync::Plan::Full, "a changed height asks for a full walk");
}


// A model of the walk: cells of a small map, each with a flag word and a terrain rise.
struct Model {
	static constexpr int N = 120;
	static constexpr int W = 48;
	static constexpr int H = 24;
	static constexpr int TACY = 7;
	int Flags[N][N];
	int Rise[N][N];
	int Frame[N][N];
	int MaxRise = 0;

	static int Rnd(int n) { return(std::rand() % n); }

	void Randomize(void)
	{
		for (int x = 0; x < N; x++) {
			for (int y = 0; y < N; y++) {
				Flags[x][y] = Rnd(4);
				Rise[x][y] = Rnd(3) == 0 ? Rnd(90) : 0;
				MaxRise = std::max(MaxRise, Rise[x][y]);
				Frame[x][y] = -1;
			}
		}
	}

	bool In_Map(int x, int y) const { return(x >= 0 && y >= 0 && x < N && y < N); }

	// A pure function of the cell and its neighbours, like Cell_Shadow.
	int Value(int x, int y) const
	{
		int value = 17;
		for (int dy = -1; dy <= 1; dy++) {
			for (int dx = -1; dx <= 1; dx++) {
				value = value * 31 + (In_Map(x + dx, y + dy) ? Flags[x + dx][y + dy] : -5);
			}
		}
		return(value);
	}

	static int Fdiv(int a, int b) { return(ShroudSync::Detail::Floor_Div(a, b)); }

	ShroudSync::Band Band_For(int px, int py, ShroudSync::Window const & area) const
	{
		int const ax = area.X + px;
		int const ay = area.Y + py - TACY;
		ShroudSync::Band band;
		band.BaseX = Fdiv(Fdiv(ax, 24) + Fdiv(ay, 12), 2) - 6;
		band.BaseY = Fdiv(Fdiv(ay, 12) - Fdiv(ax, 24), 2) - 6;
		band.XCount = area.Width / W + 16;
		band.YCount = area.Height / (H / 2) + 28;
		return(band);
	}

	// The walk's per-cell test, in screen coordinates.
	bool Visited(int x, int y, int px, int py, ShroudSync::Window const & area, ShroudSync::Band const & band) const
	{
		if (!In_Map(x, y) || !band.Contains(x, y)) {
			return(false);
		}
		int const gx = (x - y) * (W / 2) - px - W / 2;
		int const gy = TACY + (x + y) * (H / 2) - py;
		int const top = gy - Rise[x][y];
		int const bottom = gy + H;
		return(gx < area.X + area.Width && gx + W > area.X && top < area.Y + area.Height && bottom > area.Y);
	}

	template<typename Fn>
	void Full_Walk(int px, int py, ShroudSync::Window const & area, Fn && write) const
	{
		ShroudSync::Band const band = Band_For(px, py, area);
		for (int iy = 0; iy < band.YCount; iy++) {
			int x = band.BaseX + iy / 2;
			int y = band.BaseY + (iy + 1) / 2;
			for (int ix = band.XCount; ix > 0; ix--) {
				if (Visited(x, y, px, py, area, band)) {
					write(x, y);
				}
				x++;
				y--;
			}
		}
	}
};

static void Test_Incremental_Matches_Full_Walk(void)
{
	std::srand(1234);
	for (int round = 0; round < 40; round++) {
		static Model model;
		model.MaxRise = 0;
		model.Randomize();
		ShroudSync::Window const area = {Model::Rnd(3) * 20, Model::Rnd(3) * 10, 300 + Model::Rnd(500), 200 + Model::Rnd(400)};
		int const max_rise = model.MaxRise + Model::H / 2;

		int px = 1500 + Model::Rnd(300);
		int py = 700 + Model::Rnd(200);
		ShroudSync::Tracker tracker;
		static int reference[Model::N][Model::N];
		for (int x = 0; x < Model::N; x++) {
			for (int y = 0; y < Model::N; y++) {
				reference[x][y] = -1;
			}
		}

		for (int step = 0; step < 60; step++) {
			// Random flag changes, reported like the game does.
			int const changes = Model::Rnd(4) == 0 ? Model::Rnd(30) : 0;
			for (int i = 0; i < changes; i++) {
				int const x = Model::Rnd(Model::N);
				int const y = Model::Rnd(Model::N);
				model.Flags[x][y] = Model::Rnd(4);
				tracker.Touch_Cell(x, y);
			}

			// Mostly small scrolls, sometimes none, sometimes a jump.
			int const kind = Model::Rnd(10);
			if (kind == 0) {
				px += Model::Rnd(1200) - 600;
				py += Model::Rnd(1200) - 600;
			} else if (kind > 2) {
				px += Model::Rnd(161) - 80;
				py += Model::Rnd(121) - 60;
			}
			if (px < 0) px = 0;
			if (py < 0) py = 0;

			ShroudSync::View view;
			view.PixelX = px;
			view.PixelY = py;
			view.X = area.X;
			view.Y = area.Y;
			view.Width = area.Width;
			view.Height = area.Height;
			view.TacticalY = Model::TACY;
			ShroudSync::Band const band = model.Band_For(px, py, area);

			// The legacy walk, on its own copy of the frames.
			model.Full_Walk(px, py, area, [&](int x, int y) { reference[x][y] = model.Value(x, y); });

			// The incremental walk.
			ShroudSync::Plan const plan = tracker.Plan_For(view);
			auto write = [&](int x, int y) {
				if (model.Visited(x, y, px, py, area, band)) {
					model.Frame[x][y] = model.Value(x, y);
				}
			};
			if (plan == ShroudSync::Plan::Full) {
				model.Full_Walk(px, py, area, write);
			} else if (plan != ShroudSync::Plan::Skip) {
				if (plan == ShroudSync::Plan::Moved) {
					ShroudSync::View const & was = tracker.Walked_View();
					ShroudSync::Window const old_win = {area.X + was.PixelX, area.Y - was.TacticalY + was.PixelY, area.Width, area.Height};
					ShroudSync::Window const new_win = {area.X + px, area.Y - Model::TACY + py, area.Width, area.Height};
					ShroudSync::Enter_Cells(tracker.Walked_Band(), band, old_win, new_win, Model::W, Model::H, max_rise, write);
				}
				for (uint32_t cell : tracker.Dirty_Cells()) {
					for (int dy = -1; dy <= 1; dy++) {
						for (int dx = -1; dx <= 1; dx++) {
							write(ShroudSync::Tracker::Unpack_X(cell) + dx, ShroudSync::Tracker::Unpack_Y(cell) + dy);
						}
					}
				}
			}
			if (plan != ShroudSync::Plan::Skip) {
				tracker.Done(view, band);
			}
			if (plan == ShroudSync::Plan::Moved) {
				moved_frames++;
			}

			bool same = true;
			model.Full_Walk(px, py, area, [&](int x, int y) {
				if (model.Frame[x][y] != reference[x][y]) {
					same = false;
				}
			});
			Check(same, "incremental frames equal the full walk for every visited cell");
			if (!same) {
				return;
			}
		}
	}
	Check(moved_frames > 500, "the random scrolls exercised the incremental path");
}

}

int main(void)
{
	Test_Incremental_Matches_Full_Walk();
	Test_First_Frame_Walks_Everything();
	Test_Quiet_Frames_Skip();
	Test_Touched_Cells_Are_Listed_Once_Walked();
	Test_View_Change_Walks_Everything();
	Test_Band_Matches_The_Walk();
	Test_Touch_All_And_Overflow();
	Test_Invalidate();
	Test_Terrain_Watch();

	if (g_failures != 0) {
		std::printf("%d check(s) failed\n", g_failures);
		return(1);
	}
	std::printf("shroudsync: all checks passed\n");
	return(0);
}
