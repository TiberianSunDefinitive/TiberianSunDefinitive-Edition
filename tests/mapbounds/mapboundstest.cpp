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
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>
#include <vector>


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

// The soft shroud's edge and wide tail on a small cell grid, as shroudfx.cpp builds the texels (biweight blur,
// 8-bit texels) and fs_shroud.sc reads them (cubic B-spline, ramp, Shroud_Tail_Darkness). Levels: 1 unexplored.
struct ShroudScene {
	int W = 0;
	int H = 0;
	std::vector<float> Level;
	float At(int x, int y) const { return((x < 0 || y < 0 || x >= W || y >= H) ? 1.0f : Level[(size_t)y * W + x]); }
};


std::vector<float> Shroud_Texels(ShroudScene const & scene, float kr, int sub)
{
	int const r = std::min(std::max((int)std::ceil(kr), 1), 4);
	std::vector<float> out((size_t)scene.W * sub * scene.H * sub);
	for (int ty = 0; ty < scene.H * sub; ++ty) {
		for (int tx = 0; tx < scene.W * sub; ++tx) {
			int const cx = tx / sub;
			int const cy = ty / sub;
			float v = 0.0f;
			for (int dy = -r; dy <= r; ++dy) {
				float const wy = MapBounds::Shroud_Wide_Kernel_Weight(kr, sub, ty % sub, dy);
				for (int dx = -r; dx <= r; ++dx) {
					v += wy * MapBounds::Shroud_Wide_Kernel_Weight(kr, sub, tx % sub, dx) * scene.At(cx + dx, cy + dy);
				}
			}
			out[(size_t)ty * scene.W * sub + tx] = std::floor(std::min(std::max(v, 0.0f), 1.0f) * 255.0f + 0.5f) / 255.0f;
		}
	}
	return(out);
}


float Shroud_Bspline(std::vector<float> const & tex, int tw, int th, int sub, float x, float y)
{
	auto w = [](float f, int i) -> float {
		float const f2 = f * f;
		float const f3 = f2 * f;
		switch (i) {
			case 0: return((1.0f - 3.0f * f + 3.0f * f2 - f3) / 6.0f);
			case 1: return((4.0f - 6.0f * f2 + 3.0f * f3) / 6.0f);
			case 2: return((1.0f + 3.0f * f + 3.0f * f2 - 3.0f * f3) / 6.0f);
			default: return(f3 / 6.0f);
		}
	};
	float const cx = x * sub - 0.5f;
	float const cy = y * sub - 0.5f;
	int const bx = (int)std::floor(cx);
	int const by = (int)std::floor(cy);
	float v = 0.0f;
	for (int j = 0; j < 4; ++j) {
		int const yy = std::min(std::max(by - 1 + j, 0), th - 1);
		for (int i = 0; i < 4; ++i) {
			int const xx = std::min(std::max(bx - 1 + i, 0), tw - 1);
			v += w(cx - bx, i) * w(cy - by, j) * tex[(size_t)yy * tw + xx];
		}
	}
	return(v);
}


// Darkness along the row through cell row `row`, `per_cell` samples per cell, at option width `width`, as the
// engine draws it. `narrow_out` gets the one-cell edge alone.
std::vector<float> Shroud_Row(ShroudScene const & scene, int row, float width, int per_cell, std::vector<float> * narrow_out = nullptr)
{
	int const sub = 4;
	bool const tail = width > MapBounds::SHROUD_FEATHER_NARROW_MAX + 1.0e-4f;
	float kr = 0.0f, lo = 0.0f, hi = 0.0f;
	MapBounds::Shroud_Ramp_Params(tail ? MapBounds::SHROUD_FEATHER_NARROW_MAX : width, 4.0f, kr, lo, hi, sub);
	std::vector<float> const narrow_tex = Shroud_Texels(scene, kr, sub);
	float const kw = tail ? MapBounds::Shroud_Wide_Kernel_Radius(width, 4.0f) : 0.0f;
	std::vector<float> wide_tex;
	if (kw > 0.0f) {
		wide_tex = Shroud_Texels(scene, kw, sub);
	}
	std::vector<float> out;
	for (int i = 0; i < scene.W * per_cell; ++i) {
		float const x = ((float)i + 0.5f) / (float)per_cell;
		float const y = (float)row + 0.5f;
		float const n = MapBounds::Shroud_Smoothstep(lo, hi, Shroud_Bspline(narrow_tex, scene.W * sub, scene.H * sub, sub, x, y));
		float d = n;
		if (kw > 0.0f) {
			d = MapBounds::Shroud_Tail_Darkness(n, Shroud_Bspline(wide_tex, scene.W * sub, scene.H * sub, sub, x, y), lo, hi);
		}
		out.push_back(d);
		if (narrow_out != nullptr) {
			narrow_out->push_back(n);
		}
	}
	return(out);
}


ShroudScene Shroud_Scene(int w, int h, float fill)
{
	ShroudScene scene;
	scene.W = w;
	scene.H = h;
	scene.Level.assign((size_t)w * h, fill);
	return(scene);
}


// The walk of MapClass::Reset_Iterator and Iterate over a cell array `side` wide. Counts the cells that are met a second
// time or lie off the map, and the places the walk would read outside the array.
struct WalkResult
{
	int Cells = 0;
	int Wrong = 0;
	int Outside = 0;
};


WalkResult Walk_Map(int width, int height, int side)
{
	int const length = side * side + side + 1;
	std::vector<unsigned char> seen((size_t)length, 0);
	auto on_map = [&](int x, int y) {
		return(x + y > width && x - y < width && y - x < width && x + y <= width + 2 * height);
	};
	WalkResult result;
	int x = 1;
	int y = width;
	int column = width - 1;
	int slot = x + y * side;
	while (true) {
		if (slot < 0 || slot > length) {
			result.Outside++;
			return(result);
		}
		// The place past the array stands for the engine's end marker, an empty cell like one off the map.
		if (slot == length || !on_map(slot % side, slot / side)) {
			return(result);
		}
		result.Cells++;
		result.Wrong += seen[slot] || slot != x + y * side ? 1 : 0;
		seen[slot] = 1;
		if (column != 0) {
			x++;
			y--;
			column--;
			slot -= side - 1;
			continue;
		}
		std::swap(x, y);
		if ((x + y - (width + 1)) % 2) {
			y++;
			column = width - 1;
		} else {
			x++;
			column = width - 2;
		}
		int const next = x + y * side;
		slot = next < length ? next : length;
	}
}


}


int main()
{
	// The size rule of the map reader, for the 512 cell array.
	Check(MapBounds::Size_Fits(1, 1, 512), "the smallest size fits");
	Check(MapBounds::Size_Fits(179, 187, 512), "the largest generated map fits");
	Check(MapBounds::Size_Fits(256, 256, 512) && MapBounds::Size_Fits(511, 1, 512), "width plus height of 512 fits");
	Check(!MapBounds::Size_Fits(256, 257, 512) && !MapBounds::Size_Fits(512, 1, 512), "width plus height of 513 does not fit");
	Check(!MapBounds::Size_Fits(0, 100, 512) && !MapBounds::Size_Fits(100, 0, 512), "a side of zero does not fit");
	Check(!MapBounds::Size_Fits(-100, 100, 512) && !MapBounds::Size_Fits(100, -100, 512), "a negative side does not fit");
	Check(!MapBounds::Size_Fits(INT_MAX, 1, 512) && !MapBounds::Size_Fits(1, INT_MAX, 512)
		&& !MapBounds::Size_Fits(INT_MAX, INT_MAX, 512), "huge sides do not fit");
	Check(MapBounds::Size_Fits(255, 256, 512) && MapBounds::Size_Fits(499, 500, 999) && MapBounds::Size_Fits(998, 1, 999), "511 fits, and 999 fits the larger limit");
	Check(!MapBounds::Size_Fits(500, 500, 999) && !MapBounds::Size_Fits(INT_MIN, INT_MAX, 999) && !MapBounds::Size_Fits(INT_MAX, INT_MIN, 999), "1000 does not fit, nor do sides of both extremes");

	Check(MapBounds::Table_Side(0, 0) == 512 && MapBounds::Table_Side(256, 256) == 512, "tables are 512 wide for every map up to a sum of 512");
	Check(MapBounds::Table_Side(256, 257) == 1024 && MapBounds::Table_Side(499, 500) == 1024, "tables are 1024 wide above that");
	Check(MapBounds::Middle_Cell(50, 50) == 256 && MapBounds::Middle_Cell(255, 256) == 256, "maps up to a sum of 511 keep the point 256,256 as their middle");
	Check(MapBounds::Middle_Cell(499, 500) == 499, "a larger map has a middle of its own");

	{
		struct Case { int W, H, Side; };
		Case const cases[] = {{1, 1, 512}, {50, 50, 512}, {328, 121, 512}, {255, 256, 512}, {256, 256, 512}, {511, 1, 512}, {2, 510, 512},
			{50, 50, 1024}, {256, 256, 1024}, {499, 500, 1024}, {500, 499, 1024}, {998, 1, 1024}, {2, 997, 1024}};
		bool whole = true;
		bool inside = true;
		for (Case const & c : cases) {
			WalkResult const walk = Walk_Map(c.W, c.H, c.Side);
			whole = whole && walk.Wrong == 0 && walk.Cells == c.H * (2 * c.W - 1);
			inside = inside && walk.Outside == 0;
		}
		Check(whole, "the map walk meets every cell once, H * (2W - 1) of them");
		Check(inside, "the map walk ends inside the cell array or on its end marker");
	}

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

	// The line through the outermost cells' centres, its overlap with a view and its placement in the view.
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

	// The whole map and the soft edge on GDI10B (Size 144x92, LocalSize 2,14,140,69): the numbers FinalSun's red and
	// blue lines give (MissionEditor/IsoView.cpp), in the engine's world pixels.
	{
		MapBounds::Box const play = MapBounds::Play_Area(144, 2, 14, 140, 69);
		MapBounds::Box const map = MapBounds::Map_Area(144, 92);
		Check(play.X == -3360 && play.X + play.Width == 3360, "play area sides are the editor's blue lines");
		Check(play.Y == 2076 && play.Y + play.Height == 3768, "play area top and bottom are the tips of the first and last playable rows");
		Check(map.X == -3456 && map.X + map.Width == 3456 && map.Y == 1740 && map.Y + map.Height == 3960, "map area is the outer tips of Size");
		MapBounds::Box const filled = MapBounds::Edge_Box(map);
		Check(filled.X == -3432 && filled.X + filled.Width == 3432 && filled.Y == 1752, "whole map cells fill the box the editor's red lines mark at the sides and top");

		MapBounds::SoftEdge const soft = MapBounds::Soft_Edge(play, map, 72, 36);
		MapBounds::Box const whole = MapBounds::Edge_Box(play);
		Check(soft.Outer.X == whole.X && soft.Outer.Y == whole.Y
			&& soft.Outer.Width == whole.Width && soft.Outer.Height == whole.Height,
			"shroud outer edge sits on Edge_Box(play) with zero outward recess");
		Check(soft.Outer.X == play.X + 24 && soft.Outer.Y == play.Y + 12 && soft.Outer.X + soft.Outer.Width == play.X + play.Width - 24
			&& soft.Outer.Y + soft.Outer.Height == play.Y + play.Height - 12, "on FinalSun's blue line (half a cell inside tips)");
		Check(soft.Inner.X == soft.Outer.X + 72 && soft.Inner.X + soft.Inner.Width == soft.Outer.X + soft.Outer.Width - 72
			&& soft.Inner.Y == soft.Outer.Y + 36 && soft.Inner.Y + soft.Inner.Height == soft.Outer.Y + soft.Outer.Height - 36, "the feather lies inside the outer line");
		Check(soft.FeatherX == 72 && soft.FeatherY == 36, "the feather is kept with the edge");

		// The cover: none deep in the playable area, complete on the outer line and past it, rising between.
		float const mid_y = float(play.Y + play.Height / 2);
		Check(MapBounds::Soft_Edge_Cover(soft, float(soft.Inner.X), mid_y) == 0.0f && MapBounds::Soft_Edge_Cover(soft, float(play.X + 500), mid_y) == 0.0f, "no shroud inside the feather");
		Check(MapBounds::Soft_Edge_Cover(soft, float(soft.Outer.X), mid_y) == 1.0f && MapBounds::Soft_Edge_Cover(soft, float(play.X + 24), mid_y) == 1.0f
			&& MapBounds::Soft_Edge_Cover(soft, float(play.X - 900), mid_y) == 1.0f, "shroud complete on the blue-line outer edge and past it");
		float last = 0.0f;
		bool rising = true;
		for (int x = soft.Inner.X; x >= soft.Outer.X; x -= 4) {
			float const c = MapBounds::Soft_Edge_Cover(soft, float(x), mid_y);
			rising = rising && c >= last;
			last = c;
		}
		Check(rising, "shroud rises steadily across the fade");
		Check(MapBounds::Soft_Edge_Cover(soft, float(soft.Outer.X + 36), mid_y) == 0.5f, "half way out the shroud is half closed");
		Check(MapBounds::Soft_Edge_Cover(soft, float(play.X + 500), float(soft.Inner.Y)) == 0.0f && MapBounds::Soft_Edge_Cover(soft, float(play.X + 500), float(play.Y + 12)) == 1.0f,
			"top fade closes on the first playable row centres");
	}

	// CASEYCAN (Size 128x102, LocalSize 6,7,118,89): the rail runs on past the right playable tips. The soft edge
	// stops directly on Edge_Box(play) (inside Edge_Box(map)), and everything past Outer is under complete shroud.
	{
		MapBounds::Box const play = MapBounds::Play_Area(128, 6, 7, 118, 89);
		MapBounds::Box const map = MapBounds::Map_Area(128, 102);
		Check(play.X == -2784 && play.X + play.Width == 2880, "play area sides on CASEYCAN");
		MapBounds::SoftEdge const soft = MapBounds::Soft_Edge(play, map, 72, 36);
		Check(soft.Outer.X == -2760 && soft.Outer.X + soft.Outer.Width == 2856, "the shroud is complete on the blue line at both sides");
		bool covered = true;
		for (int y = soft.Outer.Y - 40; y <= soft.Outer.Y + soft.Outer.Height + 40; y += 3) {
			for (int x = soft.Outer.X + soft.Outer.Width; x <= play.X + play.Width + 200; x += 5) {
				covered = covered && MapBounds::Soft_Edge_Cover(soft, float(x), float(y)) == 1.0f;
			}
			for (int x = soft.Outer.X; x >= play.X - 200; x -= 5) {
				covered = covered && MapBounds::Soft_Edge_Cover(soft, float(x), float(y)) == 1.0f;
			}
		}
		Check(covered, "the margin past both outer sides lies under complete shroud at every height");
		MapBounds::Limits const l = MapBounds::Camera_Limits(soft.Outer, 3840, 2160);
		Check(l.MaxX + 3840 / 2 == 2856 && l.MinX - 3840 / 2 == -2760, "the view stops on the blue-line outer box");
	}

	// The Options shroud border width drives the feather; the outer line (and so the view's stop) does not move.
	{
		Check(MapBounds::Border_Feather_Cells(0.5f) == 0.5f && MapBounds::Border_Feather_Cells(0.0f) == 0.25f && MapBounds::Border_Feather_Cells(5.0f) == 2.75f,
			"border width 0, 0.5 and 5 give 0.25, 0.5 and 2.75 cells");
		Check(MapBounds::Border_Feather_Cells(-2.0f) == 0.25f && MapBounds::Border_Feather_Cells(9.0f) == 3.0f, "out of range widths are held to 0.25 .. 3 cells");
		MapBounds::Box const play = MapBounds::Play_Area(128, 6, 7, 118, 89);
		MapBounds::Box const map = MapBounds::Map_Area(128, 102);
		MapBounds::SoftEdge const narrow = MapBounds::Soft_Edge(play, map, 48, 24);
		MapBounds::SoftEdge const wide = MapBounds::Soft_Edge(play, map, 288, 144);
		Check(narrow.Outer.X == wide.Outer.X && narrow.Outer.Width == wide.Outer.Width && narrow.Outer.Y == wide.Outer.Y && narrow.Outer.Height == wide.Outer.Height,
			"the outer line does not depend on the width");
		Check(wide.Inner.X - narrow.Inner.X == 240 && narrow.Inner.Y - wide.Inner.Y == -120, "the shroud starts further in as the width grows");
		float const mid_y = float(play.Y + play.Height / 2);
		float const at = float(narrow.Outer.X + 60);
		Check(MapBounds::Soft_Edge_Cover(narrow, at, mid_y) == 0.0f && MapBounds::Soft_Edge_Cover(wide, at, mid_y) > 0.5f, "a wider border shrouds ground the narrow one leaves clear");
		MapBounds::SoftEdge const tiny = MapBounds::Soft_Edge(MapBounds::Play_Area(20, 2, 2, 4, 3), MapBounds::Map_Area(20, 10), 288, 144);
		Check(tiny.Inner.Width > 0 && tiny.Inner.Height > 0 && tiny.Inner.X > tiny.Outer.X, "on a tiny area the feather takes at most half of it");
	}

	// A map with few cells outside the playable area: whole map cells reach the outer line anyway.
	{
		MapBounds::Box const map = MapBounds::Map_Area(50, 50);
		MapBounds::Box const play = MapBounds::Play_Area(50, 0, 0, 49, 40);		// No cell to the left, one to the right, none above.
		MapBounds::SoftEdge const soft = MapBounds::Soft_Edge(play, map, 72, 36);
		MapBounds::Box const filled = MapBounds::Edge_Box(map);
		Check(soft.Outer.X == filled.X && soft.Inner.X == filled.X + 72, "no margin: the outer line is where whole map cells end");
		Check(soft.Outer.X + soft.Outer.Width == play.X + play.Width - 24, "one cell of margin: the outer line sits on the blue line (Edge_Box(play))");
		Check(soft.Outer.Y == filled.Y && soft.Inner.Y == filled.Y + 36, "no rows above: the top fade keeps its width");
	}

	// High ground at the foot of the map (TERRACE: Size 120x120, LocalSize 2,4,116,109, bottom rows 6 to 12 levels
	// high): it is drawn lifted and the map has no cells for the room below, so the shroud closes earlier there.
	{
		MapBounds::Box const play = MapBounds::Play_Area(120, 2, 4, 116, 109);
		MapBounds::Box const map = MapBounds::Map_Area(120, 120);
		MapBounds::SoftEdge const soft = MapBounds::Soft_Edge(play, map, 72, 36);
		Check(play.Y + play.Height == 4200 && soft.Outer.Y + soft.Outer.Height == 4188 && soft.Inner.Y + soft.Inner.Height == 4152,
			"the bottom fade runs from 4152 to 4188 (blue line) on flat ground");
		Check(MapBounds::Bottom_Ground_End(120, 120, 0) == 4320 && MapBounds::Bottom_Ground_End(120, 120, 6) == 4248
			&& MapBounds::Bottom_Ground_End(120, 120, 10) == 4200 && MapBounds::Bottom_Ground_End(120, 120, 12) == 4176, "a level takes 12 pixels off where a column's ground ends");
		Check(MapBounds::Bottom_Ramp(soft, 4152.0f, 4248.0f) == 0.0f && MapBounds::Bottom_Ramp(soft, 4170.0f, 4248.0f) == 0.5f
			&& MapBounds::Bottom_Ramp(soft, 4188.0f, 4248.0f) == 1.0f, "ground that reaches past the fade leaves it as it is");
		Check(MapBounds::Bottom_Ramp(soft, 4140.0f, 4176.0f) == 0.0f && MapBounds::Bottom_Ramp(soft, 4158.0f, 4176.0f) == 0.5f
			&& MapBounds::Bottom_Ramp(soft, 4176.0f, 4176.0f) == 1.0f, "ground ending inside the fade: the shroud is complete where it ends, the feather keeps its width");
		Check(MapBounds::Bottom_Ramp(soft, 4064.0f, 4100.0f) == 0.0f && MapBounds::Bottom_Ramp(soft, 4100.0f, 4100.0f) == 1.0f
			&& MapBounds::Bottom_Ramp(soft, 4300.0f, 4100.0f) == 1.0f, "ground ending further up: the fade moves in with it");
		float const mid_x = float(play.X + play.Width / 2);
		Check(MapBounds::Soft_Edge_Cover(soft, mid_x, 4152.0f) == 0.0f
			&& MapBounds::Soft_Edge_Cover(soft, mid_x, 4152.0f, MapBounds::Bottom_Ramp(soft, 4176.0f, 4176.0f)) == 1.0f, "the cover takes the column's ramp");
		Check(MapBounds::Soft_Edge_Cover(soft, mid_x, 4000.0f, MapBounds::Bottom_Ramp(soft, 4000.0f, 4176.0f)) == 0.0f, "and is untouched above it");

		// No column reaches the outer line: the bottom line (camera stop, clips) comes up to the furthest any does.
		MapBounds::SoftEdge const reach = MapBounds::Soft_Edge(play, map, 72, 36, 4170);
		Check(reach.Outer.Y + reach.Outer.Height == 4170 && reach.Inner.Y + reach.Inner.Height == 4134, "bottom line follows the furthest ground, the feather with it");
		MapBounds::SoftEdge const far = MapBounds::Soft_Edge(play, map, 72, 36, 9000);
		Check(far.Outer.Y + far.Outer.Height == 4188 && far.Outer.X == soft.Outer.X && far.Outer.Y == soft.Outer.Y, "ground that reaches further changes nothing");
	}

	// Raised ground and cliff art on the first playable rows (GDI10B's frame: Size 144x92, LocalSize 2,14,140,69): it is
	// drawn lifted over the flat top line, which rises with it per column, while the margin above stays under the shroud.
	{
		int const w = 144;
		int const lx = 2;
		int const ly = 14;
		int const lw = 140;
		MapBounds::Box const play = MapBounds::Play_Area(w, lx, ly, lw, 69);
		MapBounds::Box const map = MapBounds::Map_Area(w, 92);
		int const first_row = w + 2 * ly + 1;
		int const flat = MapBounds::Edge_Box(play).Y;
		Check(flat == 2088 && flat == (MapBounds::TILE_H / 2) * (first_row + 1), "the flat top line is the centre line of the first playable row");

		// MapClass::In_Local_Radar without height, and the pixels a few cells reach above their flat ground.
		auto const rise = [&](int x, int y, int & pixels) {
			if (!(x + y > w + 2 * ly && x - y < 2 * (lx + lw) - w && y - x < w - 2 * lx)) {
				return(false);
			}
			pixels = 0;
			if (x + y == first_row && x - y == 1) {
				pixels = 4 * 12 + 30;	// Four levels high, cliff art 30 pixels above the tile.
			}
			if (x + y == first_row - 2 && x - y == 1) {
				pixels = 200;			// Margin: does not count.
			}
			if (x + y == first_row + 20 && x - y == -41) {
				pixels = 300;			// A tall cliff face twenty rows in.
			}
			if (x + y == first_row + 2 && x - y == 81) {
				pixels = 12;			// One level: drawn lifted, still below the flat line.
			}
			return(true);
		};
		std::vector<int> raw;
		MapBounds::Top_Art_Line(w, first_row, rise, raw);
		auto const at = [w](std::vector<int> const & line, int column) { return(line[size_t(column + w - 1)]); };
		Check(int(raw.size()) == 2 * w - 1 && at(raw, 60) == flat && at(raw, -100) == flat, "flat columns keep the flat line");
		Check(at(raw, 1) == flat - 78 && at(raw, 0) == at(raw, 1) + 12 && at(raw, 2) == at(raw, 1) + 12,
			"a raised first-row cell lifts its column to its lifted centre, its neighbours half a row less");
		Check(at(raw, -41) == 12 * (first_row + 21) - 300 && at(raw, -41) < flat, "cliff art deeper in lifts the line where it reaches above it");
		Check(at(raw, 81) == flat, "a cell lifted less than its depth leaves the line alone");
		Check(at(raw, 3) == flat && at(raw, -1) == flat, "the margin cell above does not lift the line");

		std::vector<int> line;
		MapBounds::Even_Line(raw, line, MapBounds::TOP_LINE_REACH);
		bool never_lower = line.size() == raw.size();
		int steepest = 0;
		for (size_t i = 0; never_lower && i < raw.size(); i++) {
			never_lower = line[i] <= raw[i];
			if (i > 0) {
				steepest = std::max(steepest, std::abs(line[i] - line[i - 1]));
			}
		}
		Check(never_lower, "the evened top line never lies below the line a column needs");
		Check(at(line, 1) == at(raw, 1) && at(line, 60) == flat && at(line, 10) == flat, "the lifted column keeps its line, columns further off stay flat");
		Check(steepest <= 40, "a lift of 66 pixels becomes a slope over several columns");

		int reach = MapBounds::NO_TOP_REACH;
		for (int c = 2 * lx - w; c <= 2 * (lx + lw) - w; c++) {
			reach = std::min(reach, at(line, c));
		}
		Check(reach == at(raw, 1) && at(line, -41) == at(raw, -41), "the top reach is the highest column");
		MapBounds::SoftEdge const soft = MapBounds::Soft_Edge(play, map, 72, 36, MapBounds::NO_BOTTOM_REACH, reach);
		Check(soft.Outer.Y == reach && soft.Inner.Y == reach + 36 && soft.FeatherY == 36, "the top of the box (camera stop, clips) rises to the highest column");
		MapBounds::SoftEdge const plain = MapBounds::Soft_Edge(play, map, 72, 36);
		Check(soft.Outer.Y + soft.Outer.Height == plain.Outer.Y + plain.Outer.Height && soft.Outer.X == plain.Outer.X && soft.Outer.Width == plain.Outer.Width,
			"the sides and the bottom do not move");
		MapBounds::SoftEdge const capped = MapBounds::Soft_Edge(play, map, 72, 36, MapBounds::NO_BOTTOM_REACH, 1000);
		Check(capped.Outer.Y == MapBounds::Edge_Box(map).Y, "the top never rises past the map's own whole cells");
		MapBounds::SoftEdge const low = MapBounds::Soft_Edge(play, map, 72, 36, MapBounds::NO_BOTTOM_REACH, 3000);
		Check(low.Outer.Y == plain.Outer.Y, "a top line below the flat one changes nothing");

		// Per column: complete on its own line and above it, open the whole feather below it.
		float const lifted = float(at(line, -41));
		Check(MapBounds::Top_Ramp(soft, lifted, lifted) == 1.0f && MapBounds::Top_Ramp(soft, lifted + 18.0f, lifted) == 0.5f
			&& MapBounds::Top_Ramp(soft, lifted + 36.0f, lifted) == 0.0f, "a lifted column fades over the feather below its own line");
		Check(MapBounds::Top_Ramp(soft, float(flat), float(flat)) == 1.0f && MapBounds::Top_Ramp(soft, float(flat) + 18.0f, float(flat)) == 0.5f
			&& MapBounds::Top_Ramp(soft, float(flat) + 36.0f, float(flat)) == 0.0f, "a flat column closes on the flat line as before");
		float const mid_x = float(play.X + play.Width / 2);
		float const above = float(flat) - 30.0f;
		Check(MapBounds::Soft_Edge_Cover(soft, mid_x, above, MapBounds::Top_Ramp(soft, above, float(flat))) == 1.0f,
			"the margin above a flat column stays under complete shroud");
		Check(MapBounds::Soft_Edge_Cover(soft, mid_x, lifted + 36.0f, MapBounds::Top_Ramp(soft, lifted + 36.0f, lifted)) == 0.0f
			&& lifted + 36.0f < float(flat), "art lifted over the flat line shows in its column");
		Check(MapBounds::Top_Ramp(soft, float(reach), float(reach)) == 1.0f && MapBounds::Top_Ramp(soft, float(soft.Inner.Y), float(reach)) == 0.0f,
			"the highest column keeps the box's own fade");
		// North border uses scalar outer_top (reach) with bottom-only m.a (0 at top), so the north shroud line stays straight across columns without clipping north-row cliffs.
		float const flat_edge_cov = MapBounds::Soft_Edge_Cover(soft, float(play.X + 480), float(reach) + 18.0f, 0.0f);
		Check(MapBounds::Soft_Edge_Cover(soft, mid_x, float(reach), 0.0f) == 1.0f
			&& std::fabs(MapBounds::Soft_Edge_Cover(soft, mid_x, float(reach) + 18.0f, 0.0f) - flat_edge_cov) < 1.0e-5f
			&& MapBounds::Soft_Edge_Cover(soft, mid_x, float(soft.Inner.Y), 0.0f) == 0.0f,
			"with bottom-only mask ramp, the north shroud border is a straight horizontal line clearing north cliffs");
	}

	// Bottom shroud border: scalar outer_bottom (ground_reach) with zero m.a bump keeps the bottom edge straight across columns over bottom cliffs.
	{
		MapBounds::Box const play = MapBounds::Play_Area(100, 2, 2, 92, 92);
		MapBounds::Box const map = MapBounds::Map_Area(100, 96);
		int const bottom_reach = MapBounds::Bottom_Ground_End(100, 96, 6);
		MapBounds::SoftEdge const soft = MapBounds::Soft_Edge(play, map, 48, 24, bottom_reach);
		int const outer_bottom = soft.Outer.Y + soft.Outer.Height;
		float const col_left = float(play.X + 480);
		float const col_right = float(play.X + play.Width - 480);
		float const mid_y = float(soft.Inner.Y + soft.Inner.Height) + 12.0f;
		Check(outer_bottom <= bottom_reach
			&& MapBounds::Soft_Edge_Cover(soft, col_left, float(outer_bottom), 0.0f) == 1.0f
			&& std::fabs(MapBounds::Soft_Edge_Cover(soft, col_left, mid_y, 0.0f) - MapBounds::Soft_Edge_Cover(soft, col_right, mid_y, 0.0f)) < 1.0e-5f
			&& MapBounds::Soft_Edge_Cover(soft, col_left, float(soft.Inner.Y + soft.Inner.Height), 0.0f) == 0.0f,
			"bottom shroud border holds a straight horizontal line clearing raised bottom cliffs");
	}

	// Camera limits: the view is kept in the outer box, and nothing jumps where the view grows past the box.
	{
		MapBounds::Box const play = MapBounds::Play_Area(88, 2, 4, 84, 59);
		MapBounds::SoftEdge const soft = MapBounds::Soft_Edge(play, MapBounds::Map_Area(88, 69), 72, 36);
		MapBounds::Limits const l = MapBounds::Camera_Limits(soft.Outer, 1280, 720);
		Check(l.MinX - 1280 / 2 == play.X + 24 && l.MaxX + 1280 / 2 == play.X + play.Width - 24, "view stops on the blue line (half a cell inside tips) at the sides");
		Check(l.MinY - 720 / 2 == play.Y + 12 && l.MaxY + 720 / 2 == play.Y + play.Height - 12, "and half a row inside them at the top and bottom");

		bool smooth = true;
		double before = 0.0;
		for (int h = soft.Outer.Height - 40; h <= soft.Outer.Height + 40; h++) {
			MapBounds::Limits const at = MapBounds::Camera_Limits(soft.Outer, 1280, h);
			// The top edge of a view pushed up as far as it goes (the centred place when it does not fit).
			double const centre = at.MaxY < at.MinY ? (at.MinY + at.MaxY) * 0.5 : double(at.MinY);
			double const top = centre - h * 0.5;
			if (h > soft.Outer.Height - 40 && std::abs(top - before) > 1.01) {
				smooth = false;
			}
			before = top;
		}
		Check(smooth, "view top moves by no more than a pixel as the view grows past the box");

		// The limits used before the soft edge jump by half the top buffer at the same place.
		MapBounds::Limits const fits = MapBounds::View_Limits(play, 1280, play.Height + 72, 72);
		MapBounds::Limits const short_by_one = MapBounds::View_Limits(play, 1280, play.Height + 71, 72);
		double const top_fits = (fits.MinY + fits.MaxY) * 0.5 - (play.Height + 72) * 0.5;
		double const top_short = double(short_by_one.MinY) - (play.Height + 71) * 0.5;
		Check(std::abs(top_fits - top_short) > 30.0, "the limits without the soft edge jump there (kept for the classic view)");

		Check(MapBounds::Clamp_View_Edge(100.0, 500.0, 200.0, 50.0) == 100.0 && MapBounds::Clamp_View_Edge(100.0, 500.0, 200.0, 450.0) == 400.0, "a view shorter than the box stays inside it");
		Check(MapBounds::Clamp_View_Edge(100.0, 500.0, 200.0, 250.0) == 250.0, "a legal view edge is left alone");
		Check(MapBounds::Clamp_View_Edge(100.0, 500.0, 700.0, 250.0) == 0.0, "a view longer than the box is centred on it");
		Check(MapBounds::Clamp_View_Edge(100.0, 500.0, 500.0, 250.0) == 100.0, "a view as long as the box has one place, where both rules meet");
	}

	// The ground end along the foot of the map: never below a column's own ground or its neighbours', and a step is a slope.
	{
		std::vector<int> raw(60, 4236);
		for (int i = 20; i < 40; i++) {
			raw[size_t(i)] = 4200;	// A plateau three levels high, twenty columns wide.
		}
		raw[50] = 4140;				// One column standing eight levels high.
		std::vector<int> evened;
		MapBounds::Even_Ground_End(raw, evened);
		bool covered = evened.size() == raw.size();
		int steepest = 0;
		for (size_t i = 0; covered && i < raw.size(); i++) {
			int allowed = raw[i];
			if (i > 0) {
				allowed = std::min(allowed, raw[i - 1]);
				steepest = std::max(steepest, std::abs(evened[i] - evened[i - 1]));
			}
			if (i + 1 < raw.size()) {
				allowed = std::min(allowed, raw[i + 1]);
			}
			covered = evened[i] <= allowed;
		}
		Check(covered, "the evened ground end is never below the ground of a column or its neighbours");
		Check(evened[0] == 4236 && evened[30] == 4200 && evened[50] == 4140, "flat stretches and a lone high column keep their own ground end");
		Check(steepest <= 24, "a step of three levels and a lone column of eight slope by at most two levels a column");
		Check(evened[12] == 4236 && evened[13] < 4236 && evened[18] > 4200 && evened[19] == 4200, "the slope lies on the low side of the step, seven columns long");
	}

	// The cell under a position, also left of and above cell 0.
	{
		Check(MapBounds::Cell_Of(0, 256) == 0 && MapBounds::Cell_Of(255, 256) == 0 && MapBounds::Cell_Of(256, 256) == 1, "positions on the map");
		Check(MapBounds::Cell_Of(-1, 256) == -1 && MapBounds::Cell_Of(-256, 256) == -1 && MapBounds::Cell_Of(-257, 256) == -2, "positions before cell 0 belong to the cell they lie in");
		Check(-3800 / 256 == -14 && MapBounds::Cell_Of(-3800, 256) == -15, "where plain division names the cell one further in");
	}

	// Mid-map shroud/fog edge recess: shifted outward into the shrouded side while keeping a lone 1x1 unexplored
	// cell 100% opaque black at its center (both continuous and after 4x4 sub-texel quantization + B-spline).
	{
		float kr = 0.0f, lo = 0.0f, hi = 0.0f;
		MapBounds::Shroud_Ramp_Params(0.5f, 4.0f, kr, lo, hi);
		Check(std::fabs(kr - 0.65f) < 1.0e-5f && hi > 0.80f && lo > 0.15f && lo < hi,
			"default 0.5-cell feather tightens kernel radius to 0.65 and shifts ramp outward");
		float const lone_1d = MapBounds::Shroud_Kernel_Cdf(0.5f / kr) - MapBounds::Shroud_Kernel_Cdf(-0.5f / kr);
		float const lone_cont = lone_1d * lone_1d;
		Check(lone_cont >= hi, "lone 1x1 unexplored cell continuous center stays 100% opaque");
		// Verify 4x4 sub-texel quantization + cubic B-spline reconstruction at cell center (0.5, 0.5).
		float w4[4];
		for (int s = 0; s < 4; ++s) {
			float const p = (float(s) + 0.5f) / 4.0f;
			w4[s] = MapBounds::Shroud_Kernel_Cdf((1.0f - p) / kr) - MapBounds::Shroud_Kernel_Cdf(-p / kr);
		}
		float const bspline_1d = (w4[0] + 23.0f * w4[1] + 23.0f * w4[2] + w4[3]) / 48.0f;
		float const lone_bspline = std::floor(bspline_1d * bspline_1d * 255.0f) / 255.0f;
		Check(lone_bspline >= hi, "lone 1x1 unexplored cell quantized B-spline center stays 100% opaque (zero leak)");
		for (int sub : { 2, 3, 4 }) {
			for (float f : { 0.1f, 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 4.0f }) {
				MapBounds::Shroud_Ramp_Params(f, 4.0f, kr, lo, hi, sub);
				float const bs2d = MapBounds::Shroud_Lone_Cell_Bspline(kr, sub);
				Check(kr >= 0.65f && kr <= 1.0f && lo >= 0.0f && lo < hi && hi <= 1.0f && bs2d >= hi,
					"shroud ramp stays well-ordered and keeps lone 1x1 cell 100% opaque across all feather widths and sub-texel sizes");
			}
		}
	}

	// Every step of the Soft edge width option draws a different edge, and nothing past its top would.
	{
		float prev_lo = -1.0f;
		float prev_kr = -1.0f;
		bool distinct = true;
		int const steps = (int)std::lround((MapBounds::SHROUD_FEATHER_NARROW_MAX - MapBounds::SHROUD_FEATHER_MIN) * 10.0f);
		for (int step = 0; step <= steps; ++step) {
			float kr = 0.0f, lo = 0.0f, hi = 0.0f;
			MapBounds::Shroud_Ramp_Params(MapBounds::SHROUD_FEATHER_MIN + step * 0.1f, 4.0f, kr, lo, hi);
			if (step > 0 && std::fabs(lo - prev_lo) * 255.0f < 0.5f && std::fabs(kr - prev_kr) < 0.01f) {
				distinct = false;
			}
			prev_lo = lo;
			prev_kr = kr;
		}
		Check(distinct, "each Soft edge width step changes the shroud edge");
		float kr_a = 0.0f, lo_a = 0.0f, hi_a = 0.0f;
		float kr_b = 0.0f, lo_b = 0.0f, hi_b = 0.0f;
		MapBounds::Shroud_Ramp_Params(MapBounds::SHROUD_FEATHER_NARROW_MAX + 0.1f, 4.0f, kr_a, lo_a, hi_a);
		MapBounds::Shroud_Ramp_Params(4.0f, 4.0f, kr_b, lo_b, hi_b);
		Check(kr_a == kr_b && hi_a == hi_b && std::fabs(lo_a - lo_b) * 255.0f < 0.5f, "a width past the option's top draws the same edge as the old 4.0 maximum");
	}

	// No wide tail up to 1.2; past it the tail's kernel grows with every 0.1 step, within MAX_RADIUS.
	{
		bool ok = true;
		float prev = 0.0f;
		int const steps = (int)std::lround((MapBounds::SHROUD_FEATHER_MAX - MapBounds::SHROUD_FEATHER_MIN) * 10.0f);
		for (int step = 0; step <= steps; ++step) {
			float const f = MapBounds::SHROUD_FEATHER_MIN + step * 0.1f;
			float const kw = MapBounds::Shroud_Wide_Kernel_Radius(f, 4.0f);
			if (f <= MapBounds::SHROUD_FEATHER_NARROW_MAX + 1.0e-3f) {
				ok = ok && kw == 0.0f;
			} else {
				ok = ok && kw > prev + 0.05f && kw <= 4.0f;
				prev = kw;
			}
		}
		Check(steps == 35 && ok, "Soft edge width runs 0.5 to 4.0; the wide tail is off up to 1.2 and widens past it");
	}

	// Wide soft edges at every width: unexplored stays black, nothing explored darker than the 1.2 edge's boundary
	// (the hard 0.5 cap), hidden ground as dark as at 1.2, every step past 1.2 changes the edge.
	{
		int const PC = 16;
		// Explored square holding a lone unexplored cell (row 7) and unexplored strips 1 and 2 cells wide (columns).
		ShroudScene holes = Shroud_Scene(24, 16, 0.0f);
		holes.Level[7 * 24 + 6] = 1.0f;
		for (int y = 0; y < 16; ++y) {
			holes.Level[(size_t)y * 24 + 12] = 1.0f;
			holes.Level[(size_t)y * 24 + 17] = 1.0f;
			holes.Level[(size_t)y * 24 + 18] = 1.0f;
		}
		// Straight edge: columns 0 to 11 explored, the rest not.
		ShroudScene edge = Shroud_Scene(24, 12, 1.0f);
		for (int y = 0; y < 12; ++y) {
			for (int x = 0; x < 12; ++x) {
				edge.Level[(size_t)y * 24 + x] = 0.0f;
			}
		}
		float kr = 0.0f, lo = 0.0f, hi = 0.0f;
		MapBounds::Shroud_Ramp_Params(MapBounds::SHROUD_FEATHER_NARROW_MAX, 4.0f, kr, lo, hi);
		float const boundary = MapBounds::Shroud_Smoothstep(lo, hi, 0.5f);
		std::vector<float> const edge12 = Shroud_Row(edge, 6, MapBounds::SHROUD_FEATHER_NARROW_MAX, PC);
		bool black = true;
		bool ceiling = true;
		bool hidden_same = true;
		bool steps_change = true;
		std::vector<float> prev = edge12;
		int const steps = (int)std::lround((MapBounds::SHROUD_FEATHER_MAX - MapBounds::SHROUD_FEATHER_MIN) * 10.0f);
		for (int step = 0; step <= steps; ++step) {
			float const f = MapBounds::SHROUD_FEATHER_MIN + step * 0.1f;
			std::vector<float> const r7 = Shroud_Row(holes, 7, f, PC);
			black = black && r7[6 * PC + PC / 2] > 254.5f / 255.0f && r7[12 * PC + PC / 2] > 254.5f / 255.0f && r7[18 * PC] > 254.5f / 255.0f;
			if (f > MapBounds::SHROUD_FEATHER_NARROW_MAX + 1.0e-3f) {
				std::vector<float> narrow;
				std::vector<float> const e = Shroud_Row(edge, 6, f, PC, &narrow);
				float change = 0.0f;
				for (size_t i = 0; i < e.size(); ++i) {
					if (i < (size_t)12 * PC) {
						ceiling = ceiling && e[i] <= std::max(narrow[i], boundary) + 1.0f / 255.0f;
					} else {
						hidden_same = hidden_same && std::fabs(e[i] - edge12[i]) * 255.0f < 0.5f;
					}
					change = std::max(change, std::fabs(e[i] - prev[i]));
				}
				steps_change = steps_change && change * 255.0f >= 2.0f;
				prev = e;
			}
		}
		Check(black, "a lone unexplored cell and 1- and 2-cell unexplored strips stay black at every width");
		Check(ceiling, "past 1.2 a straight edge darkens explored ground no more than the 1.2 edge's boundary");
		Check(hidden_same, "past 1.2 the hidden side of a straight edge is as dark as at 1.2");
		Check(steps_change, "every Soft edge width step past 1.2 changes the edge by 2 levels of 255 or more");

		// Explored ground narrower than the fade (a lone explored cell, a one-cell explored strip): the hard 0.5 cap
		// keeps every pixel within the one-cell edge's darkness or the 1.2 boundary's, whichever is darker, at every
		// width. The centres are printed at 1.2, 2.6 and 4.0 (they darken: the limit in the manual record).
		ShroudScene lone = Shroud_Scene(16, 16, 1.0f);
		lone.Level[8 * 16 + 8] = 0.0f;
		ShroudScene strip = Shroud_Scene(16, 16, 1.0f);
		for (int y = 0; y < 16; ++y) {
			strip.Level[(size_t)y * 16 + 8] = 0.0f;
		}
		bool cap_ceiling = true;
		for (int step = 0; step <= steps; ++step) {
			float const f = MapBounds::SHROUD_FEATHER_MIN + step * 0.1f;
			for (ShroudScene const * sc : { &lone, &strip }) {
				std::vector<float> narrow;
				std::vector<float> const d = Shroud_Row(*sc, 8, f, PC, &narrow);
				for (size_t i = 0; i < d.size(); ++i) {
					cap_ceiling = cap_ceiling && d[i] <= std::max(narrow[i], boundary) + 1.0f / 255.0f;
				}
			}
		}
		for (float f : { MapBounds::SHROUD_FEATHER_NARROW_MAX, 2.6f, 4.0f }) {
			std::printf("width %.1f darkness at the centre: lone explored cell %.3f, 1-cell explored strip %.3f (1.2 boundary %.3f)\n",
				f, Shroud_Row(lone, 8, f, PC)[8 * PC + PC / 2], Shroud_Row(strip, 8, f, PC)[8 * PC + PC / 2], boundary);
		}
		Check(cap_ceiling, "the hard 0.5 cap keeps a lone explored cell and a one-cell explored strip within the 1.2 boundary's darkness");

		// Up to 1.2 the tail adds nothing: the darkness is the one-cell edge alone.
		bool same = true;
		for (float f : { 0.5f, 0.8f, 1.0f, 1.2f }) {
			std::vector<float> narrow;
			std::vector<float> const d = Shroud_Row(edge, 6, f, PC, &narrow);
			for (size_t i = 0; i < d.size(); ++i) {
				same = same && d[i] == narrow[i];
			}
		}
		Check(same, "widths up to 1.2 draw the one-cell edge alone");
	}

	// A walk over a view reaches every cell that shows in it, wherever its corner lies in a cell: also a mountain whose
	// foot lies below the view. Rises: flat ground, a tall cliff, the 98 pixels of a peak on level 11, the highest giant.
	{
		bool all_seen = true;
		bool from_above = true;
		int spare = 1000;
		for (int height : { 270, 515, 540, 1030, 1080, 2160 }) {
			for (int rise : { 0, 1, 119, 156, 157, 230, 264, 287 }) {
				int const rows = MapBounds::Walk_Rows(height, rise);
				for (int py = 4800; py < 4824; py++) {
					for (int px = -48; px < 48; px++) {
						int const x = int(std::floor((px / 24.0 + py / 12.0) / 2.0));
						int const y = int(std::floor((py / 12.0 - px / 24.0) / 2.0));
						int const first = x + y - MapBounds::WALK_ROWS_ABOVE;
						all_seen = all_seen && 12 * (first + rows) - rise >= py + height;
						from_above = from_above && 12 * (first - 1) + 24 <= py;
						spare = std::min(spare, (12 * (first + rows) - rise - py - height) / 12);
					}
				}
			}
		}
		Check(all_seen, "no cell past the last row of a walk reaches up into the view");
		Check(from_above, "nor does one before its first row reach down into it");
		Check(spare == 0, "and the walk goes no row further than the worst place of the view needs");
		Check(MapBounds::Walk_Rows(1080, 0) == 1080 / 12 + 28 && MapBounds::Walk_Rows(1080, 156) == 1080 / 12 + 28 && MapBounds::Walk_Rows(1080, 230) == 1080 / 12 + 35,
			"a map without mountains is walked as it always was");
	}

	// Land beyond the edge. The map of a random game: 64 x 72 playable, 9 cells of land to each side, 16 above, 12 below.
	{
		using namespace MapBounds;
		int const LX = 9, LY = 16, LW = 64, LH = 72;
		int const W = LW + 2 * LX, H = LH + LY + 12;
		unsigned const ALL = Side_Bit(SIDE_LEFT) | Side_Bit(SIDE_RIGHT) | Side_Bit(SIDE_TOP) | Side_Bit(SIDE_BOTTOM);
		Box const play = Play_Area(W, LX, LY, LW, LH);
		Box const map = Map_Area(W, H);
		Box const line = Edge_Box(play);
		int const LEFT = SCENERY_REACH[SIDE_LEFT], RIGHT = SCENERY_REACH[SIDE_RIGHT], TOP = SCENERY_TOP_LEGACY_REACH, BOTTOM = SCENERY_REACH[SIDE_BOTTOM];

		Check(Side_Margin(play, map, SIDE_LEFT) == 9 * 48 && Side_Margin(play, map, SIDE_RIGHT) == 9 * 48 && Side_Margin(play, map, SIDE_TOP) == 16 * 24
			&& Side_Margin(play, map, SIDE_BOTTOM) == 11 * 24, "the margin is counted from the playable area's edge line to the end of the map's whole cells");
		Check(Scenery_Reach(play, map, SIDE_LEFT) == LEFT && Scenery_Reach(play, map, SIDE_RIGHT) == RIGHT && Scenery_Reach(play, map, SIDE_TOP) == TOP
			&& Scenery_Reach(play, map, SIDE_BOTTOM) == BOTTOM, "where the map has land enough the view runs the whole reach (legacy 16-cell top stays 312)");
		int const LY_PEAK = 25;
		int const H_PEAK = LH + LY_PEAK + 12;
		Box const peak_play = Play_Area(W, LX, LY_PEAK, LW, LH);
		Box const peak_map = Map_Area(W, H_PEAK);
		Check(Scenery_Reach(peak_play, peak_map, SIDE_TOP) == 540 && SCENERY_REACH[SIDE_TOP] == 540,
			"a 25-cell upper margin opens the full 540 px upper scenery reach");
		Box const old_play = Play_Area(LW + 4, 2, 5, LW, LH);
		Box const old_map = Map_Area(LW + 4, LH + 12);
		Check(Scenery_Reach(old_play, old_map, SIDE_LEFT) == 36 && Scenery_Reach(old_play, old_map, SIDE_TOP) == 60 && Scenery_Reach(old_play, old_map, SIDE_BOTTOM) == 84,
			"and on a map with the usual narrow margin no nearer than 60 pixels to its end");
		Check(Scenery_Reach(Play_Area(LW + 2, 1, 2, LW, LH), Map_Area(LW + 2, LH + 4), SIDE_LEFT) == 0, "and not at all where there is less than that");

		SoftEdge const shut = Soft_Edge(play, map, 36, 18);
		SoftEdge const open = Soft_Edge(play, map, 36, 18, NO_BOTTOM_REACH, NO_TOP_REACH, ALL);
		auto const same = [](Box const & a, Box const & b) { return(a.X == b.X && a.Y == b.Y && a.Width == b.Width && a.Height == b.Height); };
		Check(shut.Open == 0 && same(shut.Outer, line) && same(shut.Haze, shut.Outer), "without open sides the edge is what it was");
		Check(open.Open == ALL && open.Outer.X == line.X - LEFT && open.Outer.X + open.Outer.Width == line.X + line.Width + RIGHT
			&& open.Outer.Y == line.Y - TOP && open.Outer.Y + open.Outer.Height == line.Y + line.Height + BOTTOM && same(open.Inner, open.Outer),
			"on open sides the view's box lies the reach past the edge line");
		Check(same(open.Haze, Box{ open.Outer.X - 72, open.Outer.Y - 72, open.Outer.Width + 144, open.Outer.Height + 144 }), "and the haze is complete 72 pixels further out");

		// Nothing but land up to the box, haze alone past it, and the haze only grows on the way out.
		bool clear = true;
		bool hazed = true;
		bool grows = true;
		for (int y = open.Haze.Y - 40; y <= open.Haze.Y + open.Haze.Height + 40; y += 7) {
			float last = 2.0f;
			for (int x = open.Haze.X - 40; x <= open.Haze.X + open.Haze.Width / 2; x += 5) {
				float const haze = Scenery_Haze(open, float(x), float(y));
				bool const inside = x >= open.Outer.X && y >= open.Outer.Y && y <= open.Outer.Y + open.Outer.Height;
				bool const past = x <= open.Haze.X || y <= open.Haze.Y || y >= open.Haze.Y + open.Haze.Height;
				clear = clear && Soft_Edge_Cover(open, float(x), float(y)) == 0.0f && (!inside || haze == 0.0f);
				hazed = hazed && (!past || haze == 1.0f);
				grows = grows && haze <= last;
				last = haze;
			}
		}
		Check(clear, "no shroud closes over the land beyond an open side, and no haze lies on what the view can reach");
		Check(hazed && grows, "past the reach the haze closes steadily and is complete on its line");

		// Two open sides, two closed ones: the closed ones keep their shroud, also over the corner they share with an open one.
		unsigned const two = Side_Bit(SIDE_LEFT) | Side_Bit(SIDE_BOTTOM);
		SoftEdge const half = Soft_Edge(play, map, 36, 18, NO_BOTTOM_REACH, NO_TOP_REACH, two);
		Check(half.Open == two && half.Outer.X == open.Outer.X && half.Outer.Y == shut.Outer.Y && half.Inner.Y == shut.Inner.Y
			&& half.Outer.X + half.Outer.Width == shut.Outer.X + shut.Outer.Width && half.Inner.X + half.Inner.Width == shut.Inner.X + shut.Inner.Width
			&& half.Outer.Y + half.Outer.Height == open.Outer.Y + open.Outer.Height, "a map can show land beyond some of its sides only");
		Check(Soft_Edge_Cover(half, float(line.X - 100), float(line.Y)) == 1.0f && Soft_Edge_Cover(half, float(line.X - 100), float(line.Y + 200)) == 0.0f
			&& Soft_Edge_Cover(half, float(line.X + line.Width), float(line.Y + line.Height + 50)) == 1.0f, "the shroud of a closed side also covers the corners beyond it");

		// Mission areas (cells): what a trigger can still open stays hidden.
		Box const whole{ 4, 6, 80, 60 };
		Check(Open_Sides(whole, whole) == ALL, "a play area that never grows shows the land on every side");
		Check(Open_Sides(Box{ 4, 6, 40, 60 }, whole) == (ALL & ~Side_Bit(SIDE_RIGHT)) && Open_Sides(Box{ 20, 30, 64, 36 }, whole) == (Side_Bit(SIDE_RIGHT) | Side_Bit(SIDE_BOTTOM))
			&& Open_Sides(Box{ 20, 30, 10, 10 }, whole) == 0, "a side it can still grow on stays closed");

		// The rim: each cell beyond the area takes the state of the nearest playable cell, straight in along the view's axes.
		CellArea const area = Play_Cells(W, LX, LY, LW, LH);
		auto const playable = [&](int x, int y) {	// MapClass::In_Local_Radar on flat ground.
			return(x + y > W + 2 * LY && x + y <= W + 2 * (LY + LH + 1) && x - y < 2 * (LX + LW) - W && y - x < W - 2 * LX);
		};
		bool agrees = true;
		bool lands = true;
		bool nearest = true;
		bool shut_out = true;
		for (int y = 0; y < W + H; y++) {
			for (int x = 0; x < W + H; x++) {
				if (x + y <= W || x - y >= W || y - x >= W || x + y > W + 2 * H) {
					continue;
				}
				unsigned const past = Sides_Past(area, x, y);
				agrees = agrees && (past == 0) == playable(x, y);
				int rx = x;
				int ry = y;
				bool const moved = Rim_Cell(area, ALL, rx, ry);
				lands = lands && moved == (past != 0) && playable(rx, ry) && (moved || (rx == x && ry == y));
				int const column = std::clamp(x - y, area.FirstColumn, area.LastColumn);
				int const row = std::clamp(x + y, area.FirstRow, area.LastRow);
				nearest = nearest && std::abs(rx - ry - column) + std::abs(rx + ry - row) <= 1;
				int cx = x;
				int cy = y;
				bool const partly = Rim_Cell(area, two, cx, cy);
				shut_out = shut_out && partly == (past != 0 && (past & ~two) == 0) && (partly || (cx == x && cy == y));
			}
		}
		Check(agrees, "the cells of the playable area are those the map class counts");
		Check(lands, "a cell beyond the edge finds a playable cell, and one inside stands for itself");
		Check(nearest, "and it is the nearest one straight in");
		Check(shut_out, "a cell beyond a closed side stands for itself, so nothing of locked ground shows");

		// The camera: a view as large as the box or smaller never shows past the reach.
		Limits const limits = Camera_Limits(open.Outer, 1920, 1080);
		Check(limits.MinX - 960 == line.X - LEFT && limits.MaxX + 960 == line.X + line.Width + RIGHT && limits.MinY - 540 == line.Y - TOP && limits.MaxY + 540 == line.Y + line.Height + BOTTOM,
			"the view stops at the end of the reach");
	}

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
