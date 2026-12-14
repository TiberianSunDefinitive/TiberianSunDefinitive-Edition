/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// A destroyed structure's body broken by its surfaces (collapsesurf.h): blocks, panels, maps and motions.

#include "collapsesurf.h"

#include <cmath>
#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-86s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

using namespace CollapseSurf;

// A 3 x 2 body with a tall part on the left and a low part on the right, as the light pass's columns give it.
Box Make_Box(int variant, uint32_t seed, float * heights, int & n, int & roof_x)
{
	Box b;
	b.X0 = 0.0f;
	b.Y0 = 0.0f;
	b.X1 = 3.0f * CELL;
	b.Y1 = 2.0f * CELL;
	b.Zpx = 0.1f;
	b.Seed = seed;
	b.Variant = variant;
	roof_x = static_cast<int>(std::floor(Left_Edge(b))) - 4;
	n = static_cast<int>(std::ceil(Right_Edge(b))) + 4 - roof_x;
	for (int i = 0; i < n; i++) {
		float const cx = static_cast<float>(roof_x + i) + 0.5f;
		heights[i] = (cx < 0.0f) ? 260.0f : 120.0f;
	}
	return b;
}

// How many panels' pieces hold the point.
int Owners(Box const & b, Panel const * p, int n, V2 at)
{
	int k = 0;
	for (int i = 0; i < n; i++) {
		if (Inside(Region(b, p[i]), at)) {
			k++;
		}
	}
	return k;
}

}

int main()
{
	float heights[256];
	int n = 0, roof_x = 0;

	// Blocks: a step in the roof splits the body; a chimney narrower than a block does not; no columns, one block.
	Box b = Make_Box(VARIANT_CRUSH, 7u, heights, n, roof_x);
	Segment(heights, n, roof_x, 260.0f, b);
	Check(b.Blocks == 2 && std::fabs(b.Tall[0] - 260.0f) < 0.5f && std::fabs(b.Tall[1] - 120.0f) < 0.5f, "a roof that steps from 260 to 120 leptons gives two blocks of those heights");
	Check(std::fabs(b.Right[0] - 0.0f) <= 1.0f && b.Left[1] == b.Right[0], "the blocks meet at the step's column");
	Check(b.Left[0] == Left_Edge(b) && b.Right[1] == Right_Edge(b), "the blocks span the box from its left corner to its right corner");
	{
		Box c = b;
		float h2[256];
		for (int i = 0; i < n; i++) {
			h2[i] = 150.0f;
		}
		h2[n / 2] = h2[n / 2 + 1] = h2[n / 2 + 2] = 400.0f;
		Segment(h2, n, roof_x, 400.0f, c);
		Check(c.Blocks == 1 && std::fabs(c.Tall[0] - 150.0f) < 0.5f, "a three-column spike makes no block and does not raise the roof under it");
		float h3[256];
		for (int i = 0; i < n; i++) {
			h3[i] = 60.0f + 60.0f * static_cast<float>((i / 14) % 3);
		}
		Segment(h3, n, roof_x, 200.0f, c);
		Check(c.Blocks >= 2 && c.Blocks <= MAX_BLOCKS, "many steps keep at most four blocks");
		Segment(nullptr, 0, 0, 230.0f, c);
		Check(c.Blocks == 1 && c.Tall[0] == 230.0f, "art that gives no columns is one block of the box's height");
	}

	// Every pixel of the picture is drawn by exactly one panel, at death and for every block.
	Panel panels[MAX_PANELS];
	int const count = Build(b, panels);
	Check(count > 10 && count <= MAX_PANELS, "the panels fit their table");
	int bad = 0, tested = 0;
	for (float y = -140.37f; y < 120.0f; y += 1.71f) {
		for (float x = -90.13f; x < 120.0f; x += 1.39f) {
			tested++;
			int const k = Owners(b, panels, count, { x, y });
			if (k != 1) {
				if (bad < 6) {
					std::printf("  point %.2f,%.2f owned by %d:", x, y, k);
					for (int i = 0; i < count; i++) {
						if (Inside(Region(b, panels[i]), { x, y })) {
							std::printf(" face %d blk %d row %d col %d;", panels[i].Face, panels[i].Blk, panels[i].Row, panels[i].Col);
						}
					}
					std::printf("\n");
				}
				bad++;
			}
		}
	}
	std::printf("  %d of %d sample points owned by one panel\n", tested - bad, tested);
	Check(bad == 0, "the panels' pieces tile the picture: no gap and no overlap");
	int walls = 0, roofs = 0, backs = 0;
	for (int i = 0; i < count; i++) {
		walls += (panels[i].Face == F_WALL_L || panels[i].Face == F_WALL_R) ? 1 : 0;
		roofs += (panels[i].Face == F_ROOF) ? 1 : 0;
		backs += (panels[i].Face == F_SPIRE_L || panels[i].Face == F_SPIRE_R) ? 1 : 0;
	}
	Check(walls > 0 && roofs > 0 && backs > 0, "the body has walls, roof slabs and the planes above the back edges");
	{
		// A point just above the low block's back roof edge lies on that block's back plane.
		float const p_back[3] = { 2.5f * CELL, 0.0f, 120.0f + 30.0f };
		V2 const s = Proj(b, p_back);
		int owner = -1;
		for (int i = 0; i < count; i++) {
			if (Inside(Region(b, panels[i]), s)) {
				owner = i;
			}
		}
		Check(owner >= 0 && panels[owner].Face == F_SPIRE_R && panels[owner].Blk == 1, "art just above the low block's back edge rides the low block's back plane, not its walls");
	}

	// At death nothing has moved.
	Move(b, 0.0f, panels, count, 0.0f);
	bool still = true;
	for (int i = 0; i < count; i++) {
		float A[4];
		V2 B;
		bool back = false;
		if (Panel_Map(b, panels[i], A, B, back)) {
			still = still && std::fabs(A[0] - 1.0f) < 1e-4f && std::fabs(A[3] - 1.0f) < 1e-4f && std::fabs(A[1]) < 1e-4f && std::fabs(A[2]) < 1e-4f
				&& std::fabs(B.x) < 1e-3f && std::fabs(B.y) < 1e-3f && !back;
		}
	}
	Check(still, "while the blasts go off every piece is drawn where the picture is");

	// The map of a moved panel is its projection: mapping the unmoved corners lands on the moved corners.
	for (int variant = VARIANT_CRUSH; variant <= VARIANT_FALL; variant++) {
		Box v = b;
		v.Variant = variant;
		int const m = Build(v, panels);
		Move(v, 1.4f, panels, m, 0.0f);
		float worst = 0.0f;
		int moved = 0;
		for (int i = 0; i < m; i++) {
			float A[4];
			V2 B;
			bool back = false;
			if (!Panel_Map(v, panels[i], A, B, back)) {
				continue;
			}
			for (int k = 0; k < panels[i].N; k++) {
				float mv[3];
				Apply(panels[i].M, panels[i].P[k], mv);
				V2 const u = Proj(v, panels[i].P[k]);
				V2 const w = Proj(v, mv);
				float const ex = A[0] * u.x + A[1] * u.y + B.x - w.x;
				float const ey = A[2] * u.x + A[3] * u.y + B.y - w.y;
				if (std::fabs(panels[i].P[k][2]) < 1000.0f && std::fabs(panels[i].P[k][0]) < 1000.0f && std::fabs(panels[i].P[k][1]) < 1000.0f) {
					worst = std::max(worst, std::max(std::fabs(ex), std::fabs(ey)));
				}
			}
			moved += (std::fabs(B.x) + std::fabs(B.y) > 0.5f) ? 1 : 0;
		}
		Check(worst < 0.05f && moved > 0, variant == VARIANT_CRUSH ? "crush: each piece is the exact affine image of its moving panel" : "fall: each piece is the exact affine image of its moving panel");
	}

	// Crush keeps the heap on the footprint; fall lays the walls outside it, within the heap's margin.
	for (int variant = VARIANT_CRUSH; variant <= VARIANT_FALL; variant++) {
		Box v = b;
		v.Variant = variant;
		int const m = Build(v, panels);
		float reach = 0.0f;
		for (float t = 0.0f; t < Sink_Start(v); t += 0.1f) {
			Move(v, t, panels, m, 0.0f);
			for (int i = 0; i < m; i++) {
				if (panels[i].Face == F_APRON || panels[i].Face == F_SIDE_L || panels[i].Face == F_SIDE_R
					|| panels[i].Face == F_SPIRE_L || panels[i].Face == F_SPIRE_R) {
					continue;
				}
				for (int k = 0; k < panels[i].N; k++) {
					float mv[3];
					Apply(panels[i].M, panels[i].P[k], mv);
					reach = std::max(reach, std::max(mv[0] - v.X1, mv[1] - v.Y1));
				}
			}
		}
		if (variant == VARIANT_CRUSH) {
			Check(reach <= Margin(v) && reach < 0.35f * v.MaxTall, "crush: walls bulge out by a little and stay on the footprint");
		} else {
			Check(reach <= Margin(v) && reach > 0.5f * b.Tall[1], "fall: walls fall out past the footprint, inside the heap's margin");
		}
	}

	// The same structure breaks the same way every time; another one breaks another way.
	{
		Box v = b;
		v.Variant = VARIANT_FALL;
		Panel p1[MAX_PANELS], p2[MAX_PANELS];
		int const m1 = Build(v, p1);
		int const m2 = Build(v, p2);
		Move(v, 1.1f, p1, m1, 0.0f);
		Move(v, 1.1f, p2, m2, 0.0f);
		bool same = m1 == m2;
		for (int i = 0; i < m1 && same; i++) {
			for (int r = 0; r < 3; r++) {
				for (int c = 0; c < 4; c++) {
					same = same && p1[i].M.m[r][c] == p2[i].M.m[r][c];
				}
			}
		}
		Check(same, "the motion is a function of the structure's seed and the time only");
		Box w = v;
		w.Seed = v.Seed + 1u;
		int const m3 = Build(w, p2);
		Move(w, 1.1f, p2, m3, 0.0f);
		bool differs = false;
		for (int i = 0; i < std::min(m1, m3); i++) {
			differs = differs || std::fabs(p1[i].M.m[0][3] - p2[i].M.m[0][3]) > 1e-3f || std::fabs(p1[i].M.m[2][3] - p2[i].M.m[2][3]) > 1e-3f;
		}
		Check(differs, "another seed breaks the body another way");
	}

	// Cutting a piece keeps its area: what one side keeps and the other side keeps add up.
	{
		Poly p;
		p.Push({ 0.0f, 0.0f });
		p.Push({ 40.0f, 5.0f });
		p.Push({ 35.0f, 30.0f });
		p.Push({ 3.0f, 25.0f });
		Poly a = p, c = p;
		Clip(a, 0.5f, -1.0f, 8.0f);
		Clip(c, -0.5f, 1.0f, -8.0f);
		Check(std::fabs(Area(a) + Area(c) - Area(p)) < 1e-2f && Area(a) > 0.0f && Area(c) > 0.0f, "a ground-line cut splits a piece without losing area");
	}

	// The ground line sinks the heap: after the sink no moved roof or wall corner is above the line's row.
	{
		Box v = b;
		v.Variant = VARIANT_CRUSH;
		int const m = Build(v, panels);
		float const depth = v.MaxTall + (v.X1 + v.Y1 + 2.0f * Margin(v)) * (12.0f / 256.0f) / v.Zpx + 64.0f;
		Move(v, Sink_Start(v) + SINK_S, panels, m, depth);
		bool gone = true;
		for (int i = 0; i < m; i++) {
			if (panels[i].Face != F_ROOF && panels[i].Face != F_WALL_L && panels[i].Face != F_WALL_R) {
				continue;
			}
			for (int k = 0; k < panels[i].N; k++) {
				float mv[3];
				Apply(panels[i].M, panels[i].P[k], mv);
				V2 const s = Proj(v, mv);
				gone = gone && s.y > Ground_Row(v, s.x, Margin(v));
			}
		}
		Check(gone, "when the heap has sunk every roof and wall piece is below the ground line");
	}

	std::printf("%s\n", Failures == 0 ? "All collapse surface checks passed." : "Collapse surface checks FAILED.");
	return Failures == 0 ? 0 : 1;
}
