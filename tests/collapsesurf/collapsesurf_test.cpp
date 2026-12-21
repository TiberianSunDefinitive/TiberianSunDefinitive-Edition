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

	// COLLAPSE_TOPPLE: upper block moves rigidly as one piece before impact, then scatters within Margin.
	{
		Box tb;
		tb.X0 = 0.0f; tb.Y0 = 0.0f; tb.X1 = CELL; tb.Y1 = CELL;
		tb.Zpx = 0.1f; tb.Seed = 42u; tb.Variant = VARIANT_CRUSH;
		tb.Mode = CollapseMath::COLLAPSE_TOPPLE;
		Segment(nullptr, 0, 0, 260.0f, tb);
		Panel tp[MAX_PANELS];
		int const tm = Build(tb, tp);
		Check(Is_Rigid_Topple(tb), "tall structure in COLLAPSE_TOPPLE uses rigid topple mode");
		Move(tb, Topple_Impact_Time(tb) - 0.15f, tp, tm, 0.0f);
		Aff3 ref_m = Identity();
		bool has_ref = false;
		bool unity = true;
		int upper_count = 0;
		for (int i = 0; i < tm; i++) {
			if (!Is_Topple_Upper_Panel(tb, tp[i])) {
				continue;
			}
			upper_count++;
			if (!has_ref) {
				ref_m = tp[i].M;
				has_ref = true;
			} else {
				for (int r = 0; r < 3; r++) {
					for (int c = 0; c < 4; c++) {
						unity = unity && std::fabs(tp[i].M.m[r][c] - ref_m.m[r][c]) < 1e-4f;
					}
				}
			}
		}
		Check(upper_count >= 2 && unity, "topple: upper panels share one rigid transform before impact");
		Move(tb, Topple_Impact_Time(tb) + 0.35f, tp, tm, 0.0f);
		float reach = 0.0f;
		for (int i = 0; i < tm; i++) {
			if (!Is_Topple_Upper_Panel(tb, tp[i]) || tp[i].Face == F_SPIRE_L || tp[i].Face == F_SPIRE_R) {
				continue;
			}
			for (int k = 0; k < tp[i].N; k++) {
				float mv[3];
				Apply(tp[i].M, tp[i].P[k], mv);
				reach = std::max(reach, std::max(mv[0] - tb.X1, mv[1] - tb.Y1));
			}
		}
		Check(reach <= Margin(tb) + 25.0f, "topple: post-impact scatter stays near the wide margin");
		Aff3 const imp_m = Topple_Upper_Motion(tb, Topple_Impact_Time(tb));
		float const top_mid[3] = { 0.5f * (tb.X0 + tb.X1), 0.5f * (tb.Y0 + tb.Y1), tb.MaxTall };
		float const back_spire[3] = { tb.X0, tb.Y0, tb.MaxTall };
		float top_mv[3], back_mv[3];
		Apply(imp_m, top_mid, top_mv);
		Apply(imp_m, back_spire, back_mv);
		Check(top_mv[2] < tb.MaxTall * 0.55f && back_mv[2] < tb.MaxTall * 0.55f,
			"topple: tower top and back spire corner drop downward at impact without catapulting");
	}

	// COLLAPSE_IMPLODE: roof slabs drop ahead of outer walls and tilt inward.
	{
		Box ib = b;
		ib.Variant = VARIANT_CRUSH;
		ib.Mode = CollapseMath::COLLAPSE_IMPLODE;
		Panel ip[MAX_PANELS];
		int const im = Build(ib, ip);
		Move(ib, 0.50f, ip, im, 0.0f);
		float roof_drop = 0.0f;
		float wall_move = 0.0f;
		for (int i = 0; i < im; i++) {
			if (ip[i].Face == F_ROOF) {
				roof_drop = std::max(roof_drop, -ip[i].M.m[2][3]);
			} else if ((ip[i].Face == F_WALL_L || ip[i].Face == F_WALL_R) && ip[i].Row >= 1) {
				wall_move = std::max(wall_move, std::fabs(1.0f - ip[i].M.m[2][2]));
			}
		}
		Check(roof_drop > 1.0f && wall_move < 0.05f, "implode: roof slabs begin dropping ahead of outer walls");
	}

	// COLLAPSE_BLOWOUT: roof slabs heave briefly upward before dropping and outer walls stay inside Margin.
	{
		Box bb = b;
		bb.Variant = VARIANT_CRUSH;
		bb.Mode = CollapseMath::COLLAPSE_BLOWOUT;
		Panel bp[MAX_PANELS];
		int const bm = Build(bb, bp);
		Move(bb, 0.14f, bp, bm, 0.0f);
		float max_heave = 0.0f;
		for (int i = 0; i < bm; i++) {
			if (bp[i].Face == F_ROOF) {
				float mv[3];
				Apply(bp[i].M, bp[i].P[0], mv);
				max_heave = std::max(max_heave, mv[2] - bp[i].P[0][2]);
			}
		}
		Move(bb, 1.35f, bp, bm, 0.0f);
		float max_out = 0.0f;
		for (int i = 0; i < bm; i++) {
			if (bp[i].Face == F_WALL_L || bp[i].Face == F_WALL_R) {
				for (int k = 0; k < bp[i].N; k++) {
					float mv[3];
					Apply(bp[i].M, bp[i].P[k], mv);
					max_out = std::max(max_out, std::max(mv[0] - bb.X1, mv[1] - bb.Y1));
				}
			}
		}
		Check(max_heave > 10.0f && max_out <= Margin(bb), "blowout: roof heaves upward early and outward walls stay inside margin");
	}

	// Panel_Light_Scale: ~1.0 at rest, smooth across rotation, bounded in [0.25, 1.32].
	{
		Box lb = b;
		lb.Variant = VARIANT_FALL;
		Panel lp[MAX_PANELS];
		int const lm = Build(lb, lp);
		float const sun[3] = { 0.5f, -0.3f, 0.8f };
		Move(lb, 0.0f, lp, lm, 0.0f);
		bool rest_ok = true;
		for (int i = 0; i < lm; i++) {
			if (lp[i].Face == F_WALL_R || lp[i].Face == F_ROOF) {
				float const s = Panel_Light_Scale(lb, lp[i], sun, 0.0f);
				rest_ok = rest_ok && s >= 0.84f && s <= 1.05f;
			}
		}
		bool bounds_ok = true;
		bool smooth_ok = true;
		float prev_s = -1.0f;
		for (float t = 0.0f; t <= 2.5f; t += 0.05f) {
			Move(lb, t, lp, lm, 0.0f);
			for (int i = 0; i < lm; i++) {
				if (lp[i].Face == F_WALL_R && lp[i].Blk == 0 && lp[i].Row == 1 && lp[i].Col == 0) {
					float const s = Panel_Light_Scale(lb, lp[i], sun, 0.0f);
					bounds_ok = bounds_ok && s >= 0.25f && s <= 1.32f;
					if (prev_s >= 0.0f) {
						smooth_ok = smooth_ok && std::fabs(s - prev_s) < 0.22f;
					}
					prev_s = s;
				}
			}
		}
		Check(rest_ok && bounds_ok && smooth_ok, "panel relighting stays near 1 at rest, smooth during fall, and bounded");
	}

	// Build_Core: inset strictly inside outer box and gone once sunk.
	{
		Panel cp[MAX_BLOCKS * 3];
		int const cm = Build_Core(b, 0.5f, 0.0f, cp, MAX_BLOCKS * 3);
		bool inset_ok = cm > 0;
		for (int i = 0; i < cm; i++) {
			for (int k = 0; k < cp[i].N; k++) {
				inset_ok = inset_ok && cp[i].P[k][0] > b.X0 && cp[i].P[k][0] < b.X1
					&& cp[i].P[k][1] > b.Y0 && cp[i].P[k][1] < b.Y1;
			}
		}
		int const cm_gone = Build_Core(b, Sink_Start(b) + SINK_S, b.MaxTall * 2.0f, cp, MAX_BLOCKS * 3);
		Check(inset_ok && cm_gone == 0, "interior core sits strictly inside the shell and vanishes when sunk");

		Box ib;
		ib.X0 = 0.0f; ib.Y0 = 0.0f; ib.X1 = 2.0f * CELL; ib.Y1 = CELL;
		ib.Zpx = 0.1f; ib.Seed = 77u; ib.Variant = VARIANT_CRUSH;
		ib.Mode = CollapseMath::COLLAPSE_IMPLODE;
		ib.Blocks = 2;
		ib.Tall[0] = 120.0f; ib.Tall[1] = 280.0f;
		ib.MaxTall = 280.0f;
		ib.Left[0] = Left_Edge(ib); ib.Right[0] = 0.5f * (Left_Edge(ib) + Right_Edge(ib));
		ib.Left[1] = ib.Right[0]; ib.Right[1] = Right_Edge(ib);
		Panel icp[MAX_BLOCKS * 3];
		int const icm = Build_Core(ib, 0.65f, 0.0f, icp, MAX_BLOCKS * 3);
		bool strip_ok = icm > 0;
		for (int i = 0; i < icm; i++) {
			Poly const r = Region(ib, icp[i]);
			strip_ok = strip_ok && r.n >= 3 && Area(r) >= 0.01f;
			for (int k = 0; k < r.n; k++) {
				strip_ok = strip_ok && r.v[k].x >= ib.Left[icp[i].Blk] - 0.1f && r.v[k].x <= ib.Right[icp[i].Blk] + 0.1f;
			}
			for (int k = 0; k < icp[i].N; k++) {
				float mv[3];
				Apply(icp[i].M, icp[i].P[k], mv);
				strip_ok = strip_ok && mv[2] < 0.55f * ib.Tall[icp[i].Blk];
			}
		}
		Check(strip_ok, "implode core clips strictly to each block strip and drops ahead of roof");
	}

	// Shadow_Transform: identity at rest, retracts monotonically, returns false once collapsed.
	{
		float A[4];
		V2 B;
		bool const ok1 = Shadow_Transform(b, 1.0f, 0.0f, 0.0f, 0.0f, A, B);
		bool const id_ok = ok1 && std::fabs(A[0] - 1.0f) < 1e-3f && std::fabs(A[3] - 1.0f) < 1e-3f
			&& std::fabs(A[1]) < 1e-3f && std::fabs(A[2]) < 1e-3f && std::fabs(B.x) < 1e-2f && std::fabs(B.y) < 1e-2f;
		float A2[4], A3[4];
		V2 B2, B3;
		bool const ok2 = Shadow_Transform(b, 0.5f, 0.0f, 0.0f, 0.0f, A2, B2);
		bool const ok3 = Shadow_Transform(b, 0.2f, 0.5f, 0.0f, 0.0f, A3, B3);
		bool const retract = ok2 && ok3 && (A2[0] < A[0]) && (A3[0] < A2[0]);
		bool const off = !Shadow_Transform(b, 0.02f, 0.0f, 0.0f, 0.0f, A, B);
		Check(id_ok && retract && off, "shadow transform is identity at rest, retracts as height falls, and hides at floor");
	}

	// Impact_Pulse: 0 before impact, peaks right after impact, decays to 0, deterministic per seed.
	{
		Box tb;
		tb.X0 = 0.0f; tb.Y0 = 0.0f; tb.X1 = CELL; tb.Y1 = CELL;
		tb.Zpx = 0.1f; tb.Seed = 42u; tb.Variant = VARIANT_CRUSH;
		tb.Mode = CollapseMath::COLLAPSE_TOPPLE;
		Segment(nullptr, 0, 0, 260.0f, tb);
		float wx1 = 0.0f, wy1 = 0.0f, wx2 = 0.0f, wy2 = 0.0f;
		float const t_imp = Topple_Impact_Time(tb);
		float const p_pre = Impact_Pulse(tb, t_imp - 0.10f, wx1, wy1);
		float const p_peak = Impact_Pulse(tb, t_imp + 0.06f, wx1, wy1);
		float const p_peak2 = Impact_Pulse(tb, t_imp + 0.06f, wx2, wy2);
		float const p_end = Impact_Pulse(tb, t_imp + 0.70f, wx2, wy2);
		Check(p_pre == 0.0f && p_peak > 0.5f && p_peak == p_peak2 && wx1 == wx2 && wy1 == wy2 && p_end == 0.0f,
			"impact pulse is zero before impact, peaks deterministically after impact, and decays to zero");
	}

	std::printf("%s\n", Failures == 0 ? "All collapse surface checks passed." : "Collapse surface checks FAILED.");
	return Failures == 0 ? 0 : 1;
}
