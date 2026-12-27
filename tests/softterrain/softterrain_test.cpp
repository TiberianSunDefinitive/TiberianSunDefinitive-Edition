// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors

#include "softterrain.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

int g_failures = 0;

void Check(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++g_failures;
	}
}

bool Near(float a, float b, float eps = 1.0e-4f)
{
	return std::fabs(a - b) <= eps;
}

SoftTerrain::Field Make_Flat(int w, int h, float level = 2.0f)
{
	SoftTerrain::Field f;
	f.Resize(w, h);
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			SoftTerrain::CellInput & ci = f.Cell_At(x, y);
			ci.Morphable = 1;
			ci.Ramp = 0;
			for (int k = 0; k < 4; ++k) {
				ci.Corner[k] = level;
			}
		}
	}
	return f;
}

void Test_Flat_Invariance()
{
	SoftTerrain::Field f = Make_Flat(10, 10, 3.0f);
	f.Update_Rect(0, 0, 10, 10);
	for (int y = 2; y < 8; ++y) {
		for (int x = 2; x < 8; ++x) {
			Check(!f.Cell_Wants_Mesh(x, y), "flat plain stays unmeshed");
			float h, hx, hy;
			f.Eval_Cell(x, y, 0.5f, 0.5f, h, hx, hy);
			Check(Near(h, 3.0f) && Near(hx, 0.0f) && Near(hy, 0.0f), "flat plain evaluates exact height and zero slope");
		}
	}
}

void Test_Ramp_Smoothing_And_Continuity()
{
	// Flat 0 on x <= 3, ramp 0->1 on x == 4, flat 1 on x >= 5.
	SoftTerrain::Field f = Make_Flat(12, 12, 0.0f);
	for (int y = 0; y < 12; ++y) {
		for (int x = 0; x < 12; ++x) {
			SoftTerrain::CellInput & ci = f.Cell_At(x, y);
			if (x == 4) {
				ci.Ramp = 1; // top=0, right=1, bottom=1, left=0
				ci.Corner[0] = 0.0f; ci.Corner[1] = 1.0f;
				ci.Corner[2] = 1.0f; ci.Corner[3] = 0.0f;
			} else if (x >= 5) {
				for (int k = 0; k < 4; ++k) ci.Corner[k] = 1.0f;
			}
		}
	}
	f.Update_Rect(1, 1, 11, 11);

	// At foot vertex (4, 6): 1/6 of (4*0 + 1*1 + 1*0) = 1/6.
	// At crest vertex (5, 6): 1/6 of (4*1 + 1*0 + 1*1) = 5/6 -> delta = -1/6.
	Check(Near(f.Vert_At(4, 6).HSmooth, 1.0f / 6.0f, 1.0e-3f), "ramp foot smoothed to +1/6");
	Check(Near(f.Vert_At(5, 6).HSmooth, 5.0f / 6.0f, 1.0e-3f), "ramp crest smoothed to -1/6");
	Check(Near(f.Vert_At(2, 6).HSmooth, 0.0f), "far flat foot stays 0");
	Check(Near(f.Vert_At(7, 6).HSmooth, 1.0f), "far flat crest stays 1");
	Check(f.Cell_Wants_Mesh(3, 6) && f.Cell_Wants_Mesh(4, 6) && f.Cell_Wants_Mesh(5, 6), "ramp and shoulders meshed");
	Check(!f.Cell_Wants_Mesh(1, 6) && !f.Cell_Wants_Mesh(8, 6), "far flat cells unmeshed");

	// Zero overshoot and C0/C1 continuity across cell edges x=4 and x=5.
	float h_prev = -1.0f;
	for (int cx = 3; cx <= 5; ++cx) {
		for (int s = 0; s <= 8; ++s) {
			float h, hx, hy;
			f.Eval_Cell(cx, 6, float(s) / 8.0f, 0.5f, h, hx, hy);
			Check(h >= -1.0e-5f && h <= 1.0f + 1.0e-5f, "ramp stays inside [0, 1] with zero overshoot");
			Check(h + 1.0e-5f >= h_prev, "ramp is monotonic");
			h_prev = h;
		}
		if (cx < 5) {
			float hl, hlx, hly, hr, hrx, hry;
			f.Eval_Cell(cx, 6, 1.0f, 0.37f, hl, hlx, hly);
			f.Eval_Cell(cx + 1, 6, 0.0f, 0.37f, hr, hrx, hry);
			Check(Near(hl, hr, 1.0e-5f), "C0 height continuity across cell edge");
			Check(Near(hlx, hrx, 1.0e-5f), "C1 x-tangent continuity across cell edge");
			Check(Near(hly, hry, 1.0e-5f), "C1 y-tangent continuity across cell edge");
		}
	}
}

void Test_Crater_Clamp()
{
	// Sharp 1-level spike/pit at vertex (5, 5): surrounding corners 2, pit corner 1.
	SoftTerrain::Field f = Make_Flat(10, 10, 2.0f);
	auto set_pit = [&](int cx, int cy, int k) {
		f.Cell_At(cx, cy).Corner[k] = 1.0f;
		f.Cell_At(cx, cy).Ramp = 5;
	};
	set_pit(4, 4, 2);
	set_pit(5, 4, 3);
	set_pit(4, 5, 1);
	set_pit(5, 5, 0);
	f.Update_Rect(1, 1, 9, 9);

	float const raw_center = f.Vert_At(5, 5).HRaw;
	float const smooth_center = f.Vert_At(5, 5).HSmooth;
	Check(std::fabs(smooth_center - raw_center) <= SoftTerrain::MAX_DELTA_L + 1.0e-5f, "crater vertex clamped to MAX_DELTA_L");
	// 3x3 B-spline raw delta would be (36-16)/36 * 1.0 ~ 0.556, clamped to 0.30!
	Check(Near(smooth_center - raw_center, SoftTerrain::MAX_DELTA_L, 1.0e-4f), "sharp pit hits exact +MAX_DELTA_L clamp");

	for (int cy = 3; cy <= 6; ++cy) {
		for (int cx = 3; cx <= 6; ++cx) {
			for (int sy = 0; sy <= 4; ++sy) {
				for (int sx = 0; sx <= 4; ++sx) {
					float u = float(sx) / 4.0f, v = float(sy) / 4.0f;
					float h, hx, hy, hr, hrx, hry;
					f.Eval_Cell(cx, cy, u, v, h, hx, hy);
					f.Eval_Raw(cx, cy, u, v, hr, hrx, hry);
					Check(std::fabs(h - hr) <= SoftTerrain::MAX_DELTA_L + 1.0e-4f, "evaluated crater sample within +-MAX_DELTA_L");
				}
			}
		}
	}
}

void Test_Rigid_Pin_And_Watertight_Edge()
{
	// Ramp along x == 4, rigid building/road row at y == 4 (Morphable = 0).
	SoftTerrain::Field f = Make_Flat(10, 10, 0.0f);
	for (int y = 0; y < 10; ++y) {
		for (int x = 0; x < 10; ++x) {
			SoftTerrain::CellInput & ci = f.Cell_At(x, y);
			if (x == 4) {
				ci.Ramp = 1;
				ci.Corner[0] = 0.0f; ci.Corner[1] = 1.0f;
				ci.Corner[2] = 1.0f; ci.Corner[3] = 0.0f;
			} else if (x >= 5) {
				for (int k = 0; k < 4; ++k) ci.Corner[k] = 1.0f;
			}
			if (y == 4) {
				ci.Morphable = 0;
			}
		}
	}
	f.Update_Rect(1, 1, 9, 9);

	// Vertices (4, 5) and (5, 5) touch rigid row y==4 -> pinned!
	Check(f.Vert_At(4, 5).Pin == 1 && f.Vert_At(5, 5).Pin == 1, "ramp vertices touching rigid row are pinned");
	Check(Near(f.Vert_At(4, 5).HSmooth, 0.0f, 1.0e-6f), "pinned foot vertex has zero delta");
	Check(Near(f.Vert_At(5, 5).HSmooth, 1.0f, 1.0e-6f), "pinned crest vertex has zero delta");
	Check(!f.Cell_Wants_Mesh(4, 4), "rigid cell stays unmeshed");

	// Entire shared edge v=0 of cell (4, 5) must be identically linear (0.000 seam error!).
	for (int s = 0; s <= 16; ++s) {
		float u = float(s) / 16.0f;
		float h, hx, hy;
		f.Eval_Cell(4, 5, u, 0.0f, h, hx, hy);
		Check(Near(h, u, 1.0e-6f), "pinned edge matches adjacent rigid quad linearly");
	}
}

void Test_Cliff_Preservation()
{
	// 4-level cliff at x == 5 (x < 5 level 0, x >= 5 level 4).
	SoftTerrain::Field f = Make_Flat(10, 10, 0.0f);
	for (int y = 0; y < 10; ++y) {
		for (int x = 5; x < 10; ++x) {
			for (int k = 0; k < 4; ++k) f.Cell_At(x, y).Corner[k] = 4.0f;
		}
	}
	f.Update_Rect(1, 1, 9, 9);

	Check(f.Vert_At(5, 5).CliffDisc == 1 && f.Vert_At(5, 5).Pin == 1, "4-level cliff marked CliffDisc and pinned");
	Check(Near(f.Vert_At(4, 5).HSmooth, 0.0f) && Near(f.Vert_At(4, 5).Hx, 0.0f), "valley next to cliff has zero bleed");
	Check(Near(f.Vert_At(6, 5).HSmooth, 4.0f) && Near(f.Vert_At(6, 5).Hx, 0.0f), "plateau next to cliff has zero bleed");
	Check(!f.Cell_Wants_Mesh(4, 5) && !f.Cell_Wants_Mesh(5, 5), "cells adjacent to cliff stay unmeshed");
}

void Test_Slump_Easing_And_Retarget()
{
	SoftTerrain::SlumpEntry e;
	e.StartS = 10.0f;
	e.DurationS = 0.50f;
	for (int k = 0; k < 4; ++k) {
		e.OldCorner[k] = 2.0f;
		e.NewCorner[k] = 1.0f;
	}
	float c0[4], cmid[4], cend[4];
	SoftTerrain::Evaluate_Slump(e, 10.0f, c0);
	SoftTerrain::Evaluate_Slump(e, 10.25f, cmid);
	SoftTerrain::Evaluate_Slump(e, 10.60f, cend);
	Check(Near(c0[0], 2.0f), "slump starts at old corner");
	Check(cmid[0] > 1.0f && cmid[0] < 1.3f, "cubic ease-out moves quickly early");
	Check(Near(cend[0], 1.0f), "slump ends at new corner");

	// Retarget at t = 10.33s (simulating Frame+5 secondary corner drop): zero jump!
	float before[4], after[4];
	SoftTerrain::Evaluate_Slump(e, 10.33f, before);
	float new_drop[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	SoftTerrain::Retarget_Slump(e, 10.33f, new_drop, 0.50f);
	SoftTerrain::Evaluate_Slump(e, 10.33f, after);
	for (int k = 0; k < 4; ++k) {
		Check(Near(before[k], after[k], 1.0e-5f), "retarget has zero discontinuity");
	}
	float done[4];
	SoftTerrain::Evaluate_Slump(e, 10.90f, done);
	Check(Near(done[0], 0.0f), "retargeted slump reaches final height");
}

void Test_Grad_Roundtrip_And_Pitch_Roll()
{
	float const samples[] = { -2.0f, -1.25f, -0.33f, 0.0f, 0.5f, 1.75f, 2.0f };
	for (float g : samples) {
		uint16_t const enc = SoftTerrain::Encode_Grad(g);
		float const dec = SoftTerrain::Decode_Grad(enc);
		Check(std::fabs(dec - g) < 1.0e-4f, "RG16 gradient round-trip < 1e-4");
	}

	float const pi = 3.14159265f;
	float p, r;
	// Facing East (0): slope rising East (+dhx) pitches nose UP (+p), zero roll.
	SoftTerrain::Compute_Residual_Pitch_Roll(0.3f, 0.0f, 0.0f, p, r);
	Check(p > 0.05f && Near(r, 0.0f), "facing East uphill pitch > 0, roll = 0");
	// Facing East (0): slope rising North (-dhy, left side higher) rolls left UP (+r).
	SoftTerrain::Compute_Residual_Pitch_Roll(0.0f, -0.3f, 0.0f, p, r);
	Check(Near(p, 0.0f) && r > 0.05f, "facing East rising left roll > 0");
	// Facing North (+pi/2): slope rising North (-dhy) pitches nose UP (+p).
	SoftTerrain::Compute_Residual_Pitch_Roll(0.0f, -0.3f, pi * 0.5f, p, r);
	Check(p > 0.05f && Near(r, 0.0f), "facing North uphill pitch > 0");
	// Facing South (-pi/2): slope rising South (+dhy) pitches nose UP (+p).
	SoftTerrain::Compute_Residual_Pitch_Roll(0.0f, 0.3f, -pi * 0.5f, p, r);
	Check(p > 0.05f && Near(r, 0.0f), "facing South uphill pitch > 0");
	// Facing West (pi): slope rising West (-dhx) pitches nose UP (+p).
	SoftTerrain::Compute_Residual_Pitch_Roll(-0.3f, 0.0f, pi, p, r);
	Check(p > 0.05f && Near(r, 0.0f), "facing West uphill pitch > 0");
}

void Test_Cliff_Adjacent_Rigid_Edge_Watertight()
{
	// 4-level cliff starts at x == 6 (cells x>=6 level 4).
	// Cell (5, y) is morphable=1, touches CliffDisc vertices (6, y) and (6, y+1) -> Rigid_At(5, y) == 1.
	// Cell (4, y) is a morphable ramp 0->1 along y; its shared edge with (5, y) at x=5 MUST have both endpoints pinned!
	SoftTerrain::Field f = Make_Flat(12, 12, 0.0f);
	for (int y = 0; y < 12; ++y) {
		for (int x = 0; x < 12; ++x) {
			if (x >= 6) {
				for (int k = 0; k < 4; ++k) f.Cell_At(x, y).Corner[k] = 4.0f;
			} else if (y == 5) {
				f.Cell_At(x, y).Ramp = 2; // top=0, right=0, bottom=1, left=1
				f.Cell_At(x, y).Corner[0] = 0.0f; f.Cell_At(x, y).Corner[1] = 0.0f;
				f.Cell_At(x, y).Corner[2] = 1.0f; f.Cell_At(x, y).Corner[3] = 1.0f;
			} else if (y >= 6) {
				for (int k = 0; k < 4; ++k) f.Cell_At(x, y).Corner[k] = 1.0f;
			}
		}
	}
	f.Update_Rect(1, 1, 11, 11);

	Check(f.Rigid_At(5, 5) == 1 && !f.Cell_Wants_Mesh(5, 5), "cell touching CliffDisc on far corner is Rigid");
	Check(f.Vert_At(5, 5).Pin == 1 && f.Vert_At(5, 6).Pin == 1, "shared edge with cliff-adjacent Rigid cell is pinned at both ends");
	Check(Near(f.Vert_At(5, 5).HSmooth, 0.0f, 1.0e-6f) && Near(f.Vert_At(5, 6).HSmooth, 1.0f, 1.0e-6f), "pinned edge endpoints keep raw heights");
	for (int s = 0; s <= 16; ++s) {
		float const v = static_cast<float>(s) / 16.0f;
		float h, hx, hy;
		f.Eval_Cell(4, 5, 1.0f, v, h, hx, hy);
		Check(Near(h, v, 1.0e-6f), "morphable cell edge matches cliff-adjacent Rigid stock quad linearly");
	}
}

void Test_Eval_Heights_5x5_Matches_Eval_Cell()
{
	auto check_field = [](SoftTerrain::Field const & f, char const * label) {
		float grid[SoftTerrain::VERTS_PER_CELL];
		for (int cy = 2; cy < f.H - 2; ++cy) {
			for (int cx = 2; cx < f.W - 2; ++cx) {
				f.Eval_Cell_Heights_5x5(cx, cy, grid);
				for (int j = 0; j < SoftTerrain::VERTS_PER_SIDE; ++j) {
					for (int i = 0; i < SoftTerrain::VERTS_PER_SIDE; ++i) {
						float h, hx, hy;
						f.Eval_Cell(cx, cy, float(i) * 0.25f, float(j) * 0.25f, h, hx, hy);
						Check(Near(grid[j * 5 + i], h, 1.0e-5f), label);
					}
				}
			}
		}
	};

	// Flat.
	SoftTerrain::Field flat = Make_Flat(8, 8, 2.0f);
	flat.Update_Rect(0, 0, 8, 8);
	check_field(flat, "5x5 matches Eval_Cell on flat");

	// Sloped + pinned rigid row.
	SoftTerrain::Field ramp = Make_Flat(10, 10, 0.0f);
	for (int y = 0; y < 10; ++y) {
		for (int x = 0; x < 10; ++x) {
			if (x == 4) {
				ramp.Cell_At(x, y).Ramp = 1;
				ramp.Cell_At(x, y).Corner[0] = 0.0f; ramp.Cell_At(x, y).Corner[1] = 1.0f;
				ramp.Cell_At(x, y).Corner[2] = 1.0f; ramp.Cell_At(x, y).Corner[3] = 0.0f;
			} else if (x >= 5) {
				for (int k = 0; k < 4; ++k) ramp.Cell_At(x, y).Corner[k] = 1.0f;
			}
			if (y == 4) ramp.Cell_At(x, y).Morphable = 0;
		}
	}
	ramp.Update_Rect(1, 1, 9, 9);
	check_field(ramp, "5x5 matches Eval_Cell on ramp and pinned edge");

	// Sharp 1-level crater pit hitting MAX_DELTA_L clamp.
	SoftTerrain::Field pit = Make_Flat(10, 10, 2.0f);
	pit.Cell_At(4, 4).Corner[2] = 1.0f; pit.Cell_At(4, 4).Ramp = 5;
	pit.Cell_At(5, 4).Corner[3] = 1.0f; pit.Cell_At(5, 4).Ramp = 5;
	pit.Cell_At(4, 5).Corner[1] = 1.0f; pit.Cell_At(4, 5).Ramp = 5;
	pit.Cell_At(5, 5).Corner[0] = 1.0f; pit.Cell_At(5, 5).Ramp = 5;
	pit.Update_Rect(1, 1, 9, 9);
	check_field(pit, "5x5 matches Eval_Cell on crater pit");
}

void Test_Build_Ramp_Art_Box()
{
	// Diamond-only tile (no extra data): box_top == 0, rows == 24, center pixel preserved.
	uint8_t diamond[576];
	for (int i = 0; i < 576; ++i) {
		diamond[i] = uint8_t((i % 200) + 1);
	}
	int box_top = -1, rows = -1;
	std::vector<uint8_t> rg8;
	SoftTerrain::Build_Ramp_Art_Box(diamond, nullptr, 0, 0, 0, 0, box_top, rows, rg8);
	Check(box_top == 0 && rows == 24 && rg8.size() == 48u * 24u * 2u, "diamond-only ArtBox has box_top=0 rows=24");
	// Row 11 starts at index 264 (sum of 4,8,...,44 = 264), span [0..47], so (24,11) is diamond[264 + 24].
	size_t const mid = (11u * 48u + 24u) * 2u;
	Check(rg8[mid] == diamond[264 + 24] && rg8[mid + 1] == 255, "diamond-only ArtBox preserves center pixel");

	// Raised ramp with ExtraData starting at oy = -12, height 24, width 48.
	std::vector<uint8_t> extra(48u * 24u, 0);
	extra[0u * 48u + 24u] = 77;  // Top apex at by = 0, x = 24.
	extra[12u * 48u + 24u] = 99; // Overrides diamond row y=0 (by = 12), x = 24.
	SoftTerrain::Build_Ramp_Art_Box(diamond, extra.data(), 48, 24, 0, -12, box_top, rows, rg8);
	Check(box_top == 12 && rows == 36 && rg8.size() == 48u * 36u * 2u, "raised ramp ArtBox has box_top=12 rows=36");
	Check(rg8[(0u * 48u + 24u) * 2u] == 77 && rg8[(0u * 48u + 24u) * 2u + 1] == 255, "raised extra apex lands at by=0");
	Check(rg8[(12u * 48u + 24u) * 2u] == 99, "extra overrides diamond where non-zero");
	// Bottom diamond pixel at y=22, x=24 -> by = 34 (last 4 bytes of 576: indices 572..575, x=22..25 -> index 574).
	Check(rg8[(34u * 48u + 24u) * 2u] == diamond[574], "diamond bottom row stays intact at by=34");
	// BFS nearest-neighbor fill guarantees zero index-0 or alpha-0 pixels anywhere in the 48x36 ArtBox.
	int zero_idx = 0;
	int zero_alpha = 0;
	for (size_t i = 0; i < 48u * 36u; ++i) {
		if (rg8[i * 2u + 0] == 0) ++zero_idx;
		if (rg8[i * 2u + 1] == 0) ++zero_alpha;
	}
	Check(zero_idx == 0 && zero_alpha == 0, "BFS fill leaves zero index-0 or alpha-0 pixels in ArtBox");
	Check(rg8[(0u * 48u + 0u) * 2u] != 0 && rg8[(0u * 48u + 0u) * 2u + 1] == 255, "distant corner (0,0) inherits nearest painted pixel");
	Check(rg8[(0u * 48u + 24u) * 2u] == 77 && rg8[(12u * 48u + 24u) * 2u] == 99, "painted interior pixels remain untouched");

	// Tall extra offset (oy = -40): box_top = 40, rows = 64, zero index-0 or alpha-0 holes.
	std::vector<uint8_t> tall_extra(48u * 10u, 0);
	tall_extra[0u * 48u + 10u] = 55;
	SoftTerrain::Build_Ramp_Art_Box(diamond, tall_extra.data(), 48, 10, 0, -40, box_top, rows, rg8);
	Check(box_top == 40 && rows == 64 && rg8.size() == 48u * 64u * 2u, "tall extra ArtBox has box_top=40 rows=64");
	Check(rg8[(0u * 48u + 10u) * 2u] == 55 && rg8[(0u * 48u + 10u) * 2u + 1] == 255, "tall extra apex lands at by=0");
	int tall_zero_idx = 0;
	int tall_zero_alpha = 0;
	for (size_t i = 0; i < 48u * 64u; ++i) {
		if (rg8[i * 2u + 0] == 0) ++tall_zero_idx;
		if (rg8[i * 2u + 1] == 0) ++tall_zero_alpha;
	}
	Check(tall_zero_idx == 0 && tall_zero_alpha == 0, "tall extra ArtBox leaves zero index-0 or alpha-0 pixels");
}

void Check_Fields_Equal(SoftTerrain::Field const & a, SoftTerrain::Field const & b, char const * label)
{
	Check(a.W == b.W && a.H == b.H, label);
	if (a.W != b.W || a.H != b.H) {
		return;
	}
	int vert_diffs = 0;
	for (int vy = 0; vy <= a.H; ++vy) {
		for (int vx = 0; vx <= a.W; ++vx) {
			SoftTerrain::VertexState const & va = a.Vert_At(vx, vy);
			SoftTerrain::VertexState const & vb = b.Vert_At(vx, vy);
			if (va.CliffDisc != vb.CliffDisc || va.Pin != vb.Pin
				|| !Near(va.HRaw, vb.HRaw, 1.0e-6f)
				|| !Near(va.HSmooth, vb.HSmooth, 1.0e-6f)
				|| !Near(va.Hx, vb.Hx, 1.0e-6f)
				|| !Near(va.Hy, vb.Hy, 1.0e-6f)) {
				++vert_diffs;
			}
		}
	}
	int cell_diffs = 0;
	for (int cy = 0; cy < a.H; ++cy) {
		for (int cx = 0; cx < a.W; ++cx) {
			if (a.Rigid_At(cx, cy) != b.Rigid_At(cx, cy)
				|| a.Cell_Wants_Mesh(cx, cy) != b.Cell_Wants_Mesh(cx, cy)) {
				++cell_diffs;
			}
		}
	}
	if (vert_diffs != 0 || cell_diffs != 0) {
		std::fprintf(stderr, "FAIL: %s (vert_diffs=%d, cell_diffs=%d)\n", label, vert_diffs, cell_diffs);
		++g_failures;
	}
}

SoftTerrain::Field Make_Mixed_24x24()
{
	// Ramp along x == 10 (0->1), plateau on x >= 11, rigid strip at y == 6, 4-level cliff on x >= 19.
	SoftTerrain::Field f = Make_Flat(24, 24, 0.0f);
	for (int y = 0; y < 24; ++y) {
		for (int x = 0; x < 24; ++x) {
			SoftTerrain::CellInput & ci = f.Cell_At(x, y);
			if (x >= 19) {
				for (int k = 0; k < 4; ++k) ci.Corner[k] = 5.0f;
			} else if (x >= 11) {
				for (int k = 0; k < 4; ++k) ci.Corner[k] = 1.0f;
			} else if (x == 10) {
				ci.Ramp = 1;
				ci.Corner[0] = 0.0f; ci.Corner[1] = 1.0f;
				ci.Corner[2] = 1.0f; ci.Corner[3] = 0.0f;
			}
			if (y == 6 && x >= 4 && x <= 14) {
				ci.Morphable = 0;
			}
		}
	}
	return f;
}

void Apply_Pit(SoftTerrain::Field & f, int cx, int cy, float depth)
{
	SoftTerrain::CellInput & ci = f.Cell_At(cx, cy);
	ci.Corner[0] -= depth;
	ci.Corner[2] -= depth;
	ci.Ramp = 5;
}

void Test_Local_Update_Matches_Full_Rebuild()
{
	// Case A: single changed cell beside the ramp with +/-4 halo and minimal +/-2 halo.
	{
		SoftTerrain::Field inc = Make_Mixed_24x24();
		inc.Update_Rect(0, 0, 24, 24);
		Apply_Pit(inc, 11, 11, 1.0f);
		inc.Update_Rect(11 - 4, 11 - 4, 12 + 4, 12 + 4);

		SoftTerrain::Field full = Make_Mixed_24x24();
		Apply_Pit(full, 11, 11, 1.0f);
		full.Update_Rect(0, 0, 24, 24);
		Check_Fields_Equal(inc, full, "local update (single cell, +/-4 halo) matches full rebuild");

		Apply_Pit(inc, 15, 14, 0.5f);
		inc.Update_Rect(15 - 2, 14 - 2, 16 + 2, 15 + 2);
		Apply_Pit(full, 15, 14, 0.5f);
		full.Update_Rect(0, 0, 24, 24);
		Check_Fields_Equal(inc, full, "local update (single cell, +/-2 halo) matches full rebuild");
	}

	// Case B: two separate nearby edits updated sequentially with overlapping halos.
	{
		SoftTerrain::Field inc = Make_Mixed_24x24();
		inc.Update_Rect(0, 0, 24, 24);
		SoftTerrain::Field full = inc;

		Apply_Pit(inc, 8, 10, 1.0f);
		inc.Cell_At(13, 12).Morphable = 0;
		inc.Update_Rect(4, 6, 13, 15);
		inc.Update_Rect(9, 8, 18, 17);

		Apply_Pit(full, 8, 10, 1.0f);
		full.Cell_At(13, 12).Morphable = 0;
		full.Update_Rect(0, 0, 24, 24);
		Check_Fields_Equal(inc, full, "local update (two nearby overlapping-halo rects) matches full rebuild");
	}

	// Case C: border cells (0, 0) and (23, 23).
	{
		SoftTerrain::Field inc = Make_Mixed_24x24();
		inc.Update_Rect(0, 0, 24, 24);
		SoftTerrain::Field full = inc;

		inc.Cell_At(0, 0).Morphable = 0;
		inc.Cell_At(23, 23).Corner[2] = 4.0f;
		inc.Cell_At(23, 23).Ramp = 3;
		inc.Update_Rect(0, 0, 5, 5);
		inc.Update_Rect(19, 19, 24, 24);

		full.Cell_At(0, 0).Morphable = 0;
		full.Cell_At(23, 23).Corner[2] = 4.0f;
		full.Cell_At(23, 23).Ramp = 3;
		full.Update_Rect(0, 0, 24, 24);
		Check_Fields_Equal(inc, full, "local update (border cells) matches full rebuild");
	}
}

} // namespace

int main()
{
	Test_Flat_Invariance();
	Test_Ramp_Smoothing_And_Continuity();
	Test_Crater_Clamp();
	Test_Rigid_Pin_And_Watertight_Edge();
	Test_Cliff_Preservation();
	Test_Slump_Easing_And_Retarget();
	Test_Grad_Roundtrip_And_Pitch_Roll();
	Test_Cliff_Adjacent_Rigid_Edge_Watertight();
	Test_Eval_Heights_5x5_Matches_Eval_Cell();
	Test_Build_Ramp_Art_Box();
	Test_Local_Update_Matches_Full_Rebuild();

	if (g_failures > 0) {
		std::fprintf(stderr, "SoftTerrainTest: %d failure(s)\n", g_failures);
		return 1;
	}
	std::printf("SoftTerrainTest: PASS (all checks)\n");
	return 0;
}
