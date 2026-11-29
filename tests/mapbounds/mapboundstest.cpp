/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The playable area and the scroll limits against the original game's formula and the map file convention.

#include "mapbounds.h"

#include <algorithm>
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


// MapClass::Set_Local_Dimensions on a rectangle inside the map.
void Clamp_Local(int pw, int ph, int & x, int & y, int & w, int & h)
{
	x = std::max(x, 2);
	y = std::max(y, 2);
	w = std::min(w, pw - x - 2);
	h = std::min(h, ph - y - 6);
}

}


int main()
{
	// The original Clamp_To_Tactical_Rect, with its top six half rows above the tips.
	struct Map { int pw, ph, lx, ly, lw, lh; };
	Map const maps[] = {
		{ 88, 69, 2, 4, 84, 59 },		// DUEL
		{ 125, 125, 4, 4, 118, 114 },	// G_CANYON
		{ 48, 63, 2, 10, 44, 47 },		// GDI1A
	};
	int const views[][2] = { { 3500, 2000 }, { 1280, 720 }, { 640, 480 }, { 6000, 3000 } };

	for (Map const & m : maps) {
		for (auto const & v : views) {
			MapBounds::Box const play = MapBounds::Play_Area(m.pw, m.lx, m.ly, m.lw, m.lh);
			MapBounds::Limits const got = MapBounds::View_Limits(play, v[0], v[1], MapBounds::TOP_HALF_ROWS * 12);

			int const xmin = v[0] / 2 - 24 * (m.pw - 2 * m.lx);
			int const xmax = xmin + 48 * m.lw - v[0];
			int const ymin = v[1] / 2 + 12 * (m.pw + 2 * m.ly - 5);
			int const ymax = ymin + 24 * (2 * m.lh + 9) / 2 - v[1];

			Check(got.MinX == xmin && got.MaxX == xmax, "sides match the original");
			bool const tall = play.Height + 72 > v[1];
			if (tall) {
				Check(got.MinY == ymin && got.MaxY == ymax, "top and bottom match the original");
			} else {
				Check(got.MaxY < got.MinY || got.MinY == v[1] / 2 + play.Y, "a map that fits is centred on the play area");
			}
		}
	}

	// The bottom of the scroll range is the bottom tips of the last playable row, with no buffer.
	{
		MapBounds::Box const play = MapBounds::Play_Area(88, 2, 4, 84, 59);
		MapBounds::Limits const l = MapBounds::View_Limits(play, 1280, 720, 12);
		Check(l.MaxY + 720 / 2 == play.Y + play.Height, "view bottom stops on the bottom tips");
		Check(l.MaxX + 1280 / 2 == play.X + play.Width, "view right stops on the right tips");
	}

	// Map files written by the generator keep the editor convention: 2 cells at the sides, Width = Size - 4,
	// and a height that the engine's own clamp leaves alone.
	{
		int const widths[] = { 50, 100, 128, 175 };
		for (int lw : widths) {
			for (int lh : widths) {
				int const pw = lw + 4;
				int const ph = lh + 12;
				int x = 2, y = 5, w = lw, h = lh;
				Clamp_Local(pw, ph, x, y, w, h);
				Check(x == 2 && y == 5 && w == lw && h == lh, "generator LocalSize survives Set_Local_Dimensions");
			}
		}
	}

	// Without the soft edge the stops move in half a cell, so the view ends on whole cells.
	{
		MapBounds::Box const play = MapBounds::Play_Area(88, 2, 4, 84, 59);
		MapBounds::Limits const flat = MapBounds::View_Limits(play, 1280, 720, 12);
		MapBounds::Limits const cut = MapBounds::View_Limits(play, 1280, 720, 12, 24, 12);
		Check(cut.MinX == flat.MinX + 24 && cut.MaxX == flat.MaxX - 24, "inset pulls both side stops in by half a cell");
		Check(cut.MinY == flat.MinY && cut.MaxY == flat.MaxY - 12, "inset pulls the bottom stop in by half a row");
	}

	// The edge box, its overlap with a view and its placement in the view.
	{
		MapBounds::Box const play = MapBounds::Play_Area(88, 2, 4, 84, 59);
		MapBounds::Box const edge = MapBounds::Edge_Box(play);
		Check(edge.X == play.X + 24 && edge.Y == play.Y + 12 && edge.Width == play.Width - 48 && edge.Height == play.Height - 24, "edge box is half a cell inside the tips on every side");
		Check(edge.X + edge.Width == play.X + play.Width - 24 && edge.Y + edge.Height == play.Y + play.Height - 12, "edge box right and bottom lie half a cell inside the tips");
		MapBounds::Box const view = MapBounds::To_View(edge, 100, 50, play.X, play.Y);
		Check(view.X == 100 + 24 && view.Y == 50 + 12, "edge box lands in the view relative to the view origin");
		MapBounds::Box const tiny = MapBounds::Edge_Box(MapBounds::Box{ 0, 0, 30, 10 });
		Check(tiny.Width == 0 && tiny.Height == 0, "a play area smaller than a cell has an empty edge box");
		MapBounds::Box const away = { play.X + play.Width + 500, 0, 10, 10 };
		MapBounds::Box const none = MapBounds::Intersect(edge, away);
		Check(none.Width == 0 || none.Height == 0, "boxes that do not overlap give an empty box");
		MapBounds::Box const part = MapBounds::Intersect(edge, MapBounds::Box{ play.X, play.Y, 100, 100 });
		Check(part.X == edge.X && part.Y == edge.Y && part.Width == 100 - 24 && part.Height == 100 - 12, "overlap is the shared part");
	}

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
