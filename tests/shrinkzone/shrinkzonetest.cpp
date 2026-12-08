/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The Sole Survivor shrinking zone (shrinkzone.h).

#include "shrinkzone.h"

#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

// A small deterministic generator standing in for the synchronised one.
struct Lcg
{
	unsigned S;
	explicit Lcg(unsigned seed) : S(seed) {}
	int operator () (int lo, int hi)
	{
		S = S * 1664525u + 1013904223u;
		return(lo + int((S >> 8) % unsigned(hi - lo + 1)));
	}
};

using namespace ShrinkZone;

struct Run
{
	std::vector<Circle> Zones;
	int EndFrame = 0;
};

static Run Play(Config const & c, unsigned seed, Circle const & whole, int fps, int scale)
{
	Run run;
	Lcg rng(seed);
	State s;
	auto pick = [&](Circle const & cur, int phase) {
		Circle out;
		Pick_Next(cur, Target_Radius(c, cur, phase), rng, [](Circle const &) { return(true); }, out);
		return(out);
	};
	Start(c, s, 0, whole, fps, scale, pick);
	for (int frame = 1; frame < 20 * 60 * fps; frame++) {
		unsigned const events = Step(c, s, frame, pick);
		if (events & EVENT_SHRINK_ENDED) {
			run.Zones.push_back(s.Cur);
		}
		if (events & EVENT_DONE) {
			run.EndFrame = frame;
			break;
		}
	}
	return(run);
}

int main()
{
	Config c;
	Clamp(c);
	Circle const whole = Whole_Map(150, 20, 30, 100, 100);

	{
		MapBounds::Box const box = MapBounds::Play_Area(150, 20, 30, 100, 100);
		bool all = true;
		int const px[4] = { box.X, box.X + box.Width, box.X, box.X + box.Width };
		int const py[4] = { box.Y, box.Y, box.Y + box.Height, box.Y + box.Height };
		for (int i = 0; i < 4; i++) {
			int const x = (2 * py[i] + px[i]) * 256 / 48;
			int const y = (2 * py[i] - px[i]) * 256 / 48;
			all = all && Contains(whole, x, y);
		}
		Check(all, "the first zone holds all four corners of the play area");
		Check(whole.R > 90 * 256 && whole.R < 130 * 256, "a 100 by 100 map gives a radius near 100 cells");
	}

	Run a = Play(c, 1234, whole, 30, 100);
	Run b = Play(c, 1234, whole, 30, 100);
	Run d = Play(c, 99, whole, 30, 100);
	Check(a.Zones.size() == size_t(c.Phases + 1) && a.Zones == b.Zones && a.EndFrame == b.EndFrame && a.EndFrame > 0, "the zone sequence is the same from the same seed");
	Check(!(a.Zones == d.Zones), "another seed gives another sequence");

	{
		bool nested = true;
		Circle prev = whole;
		for (size_t i = 0; i < a.Zones.size(); i++) {
			nested = nested && Nested(a.Zones[i], prev);
			prev = a.Zones[i];
		}
		Check(nested, "each zone lies inside the previous one");
		Check(a.Zones.back().R == 0, "the collapse shrinks to nothing");
		Check(!Contains(a.Zones.back(), a.Zones.back().X, a.Zones.back().Y), "nothing is inside the collapsed zone");
		Check(a.Zones[0].R == Target_Radius(c, whole, 0) && a.Zones[0].R >= c.MinRadius * 256, "the first shrink follows its size setting");
	}

	{
		Lcg rng(7);
		State s;
		auto pick = [&](Circle const & cur, int phase) {
			Circle o;
			Pick_Next(cur, Target_Radius(c, cur, phase), rng, [](Circle const &) { return(true); }, o);
			return(o);
		};
		Start(c, s, 0, whole, 30, 100, pick);
		bool ok = true;
		bool monotone = true;
		int last = whole.R;
		for (int frame = 1; frame < 3000; frame++) {
			Step(c, s, frame, pick);
			ok = ok && Nested(s.Cur, whole);
			if (s.Stage == STAGE_SHRINK) {
				ok = ok && Nested(s.Next, s.Cur);
			}
			monotone = monotone && s.Cur.R <= last;
			last = s.Cur.R;
		}
		Check(ok && monotone, "the moving boundary always holds the next zone and never grows");
	}

	{
		int off_centre = 0;
		for (unsigned seed = 1; seed <= 20; seed++) {
			Run r = Play(c, seed, whole, 30, 100);
			Circle const & last_real = r.Zones[r.Zones.size() - 2];
			std::int64_t const dx = last_real.X - whole.X;
			std::int64_t const dy = last_real.Y - whole.Y;
			if (Isqrt(dx * dx + dy * dy) > 3 * 256) off_centre++;
		}
		Check(off_centre >= 15, "the last zone is usually well away from the map centre");
	}

	{
		Circle const bound = whole;
		auto east = [&](Circle const & cand) { return(cand.X >= bound.X + 20 * 256); };
		Lcg rng(5);
		int const radius = Target_Radius(c, whole, 0);
		Circle out;
		bool const ok = Pick_Next(whole, radius, rng, east, out, 40);
		Check(ok && east(out) && Nested(out, whole), "a zone is re-picked until it holds passable ground");
		Circle none;
		Lcg rng2(5);
		Check(!Pick_Next(whole, radius, rng2, [](Circle const &) { return(false); }, none, 5), "no acceptable zone is reported");
	}

	{
		int const fps = 30;
		Exposure e;
		int const kill = 40 * fps;
		int const rec = 3 * fps;
		int damage_events = 0;
		for (int f = 0; f < 10 * fps; f++) {
			Exposure_Step(e, true, rec);
			if (Damage_Amount(100, 4, e.Out, kill, fps) > 0) damage_events++;
		}
		Check(e.Out == 10 * fps && damage_events == 10, "ten seconds outside count ten seconds and ten bursts of damage");
		Check(Seconds_Left(e, kill, fps) == 30, "thirty seconds are left of forty");
		for (int f = 0; f < rec - 1; f++) Exposure_Step(e, false, rec);
		Check(e.Out == 10 * fps, "the count holds during the recovery");
		Exposure_Step(e, true, rec);
		Check(e.Out == 10 * fps + 1 && e.Rec == 0, "going out again resumes the count");
		for (int f = 0; f < rec; f++) Exposure_Step(e, false, rec);
		Check(e.Out == 0 && Seconds_Left(e, kill, fps) == 0, "a full recovery clears it");
		Exposure doomed;
		for (int f = 0; f < kill; f++) Exposure_Step(doomed, true, rec);
		Check(Is_Doomed(doomed, kill) && !Is_Doomed(e, kill), "the kill time destroys an object outside");
		Check(Damage_Amount(200, 10, kill, kill, fps) == 40 && Damage_Amount(200, 10, fps, kill, fps) < 40 && Damage_Amount(200, 10, fps, kill, fps) > 0, "damage rises towards twice the base rate");
		Check(Damage_Amount(200, 10, fps + 1, kill, fps) == 0, "damage falls only on whole seconds");
	}

	{
		bool harsher = true;
		for (int i = 1; i <= c.Phases; i++) {
			harsher = harsher && c.Kill[i] <= c.Kill[i - 1] && c.Damage[i] >= c.Damage[i - 1];
		}
		Check(harsher, "kill time falls and damage rises through the phases");
	}

	{
		std::vector<Team> teams(3);
		teams[0] = { 0, 500, 0, false };
		teams[1] = { 1, 900, 1, false };
		teams[2] = { 2, 900, 2, false };
		Check(Tie_Winner(teams) == 1, "the last to be inside wins, then the lowest house");
		teams[2].LastInside = 901;
		Check(Tie_Winner(teams) == 2, "a later time inside beats a lower house");
		teams[0].Survives = true;
		Check(Tie_Winner(teams) == -1, "no tie while a team survives anyway");
		Check(Tie_Winner(std::vector<Team>()) == -1, "no teams, no tie");
	}

	{
		int const small_scale = Time_Scale_Percent(60, 2);
		int const medium_scale = Time_Scale_Percent(100, 4);
		int const large_scale = Time_Scale_Percent(150, 8);
		int const small_len = Planned_Seconds(c, small_scale);
		int const medium_len = Planned_Seconds(c, medium_scale);
		int const large_len = Planned_Seconds(c, large_scale);
		std::printf("small %d%% %d s, medium %d%% %d s, large %d%% %d s\n", small_scale, small_len, medium_scale, medium_len, large_scale, large_len);
		Check(medium_scale == 100 && medium_len >= 11 * 60 && medium_len <= 13 * 60, "a four player medium map plans about twelve minutes");
		Check(small_len < medium_len && medium_len < large_len, "small maps are shorter and large maps longer");
		Check(small_len >= 6 * 60 && large_len <= 20 * 60, "the preset keeps every match between 6 and 20 minutes");
	}

	{
		int values[4] = { 0, 0, 0, 0 };
		Check(Parse_List("10, 20,30", values, 4) == 3 && values[1] == 20 && values[2] == 30, "a list of numbers is read");
		Config bad;
		bad.Phases = 99;
		bad.Wait[1] = -4;
		Clamp(bad);
		Check(bad.Phases == MAX_PHASES && bad.Wait[1] >= 1 && bad.Size[bad.Phases] == 0, "bad values are clamped");
		Config other = c;
		other.Kill[2] += 1;
		Check(Digest(c) != Digest(other) && Digest(c) == Digest(c), "the digest follows every value");
	}

	{
		// Negative-lepton projection: Ring_Sample must NOT clamp x<0 or y<0 to 0.
		Circle const edge{ 10 * LEPTONS_PER_CELL, 8 * LEPTONS_PER_CELL, 25 * LEPTONS_PER_CELL };
		int wx = 0, wy = 0, nx = 0, ny = 0;
		Ring_Sample(edge, -1.0f, 0.0f, wx, wy);
		Ring_Sample(edge, 0.0f, -1.0f, nx, ny);
		Check(wx == -15 * LEPTONS_PER_CELL && wy == 8 * LEPTONS_PER_CELL, "west ring sample preserves negative X leptons");
		Check(nx == 10 * LEPTONS_PER_CELL && ny == -17 * LEPTONS_PER_CELL, "north ring sample preserves negative Y leptons");

		// Cell_Outside agrees 1:1 with Contains at cell centers.
		Circle const mid{ 32 * LEPTONS_PER_CELL, 32 * LEPTONS_PER_CELL, 10 * LEPTONS_PER_CELL };
		bool exact = true;
		for (int cy = 15; cy <= 50; cy++) {
			for (int cx = 15; cx <= 50; cx++) {
				int const lx = cx * LEPTONS_PER_CELL + LEPTONS_PER_CELL / 2;
				int const ly = cy * LEPTONS_PER_CELL + LEPTONS_PER_CELL / 2;
				exact = exact && (Cell_Outside(mid, cx, cy) == !Contains(mid, lx, ly));
			}
		}
		Check(exact, "Cell_Outside agrees 1:1 with Exposure_Pass lepton containment");

		// Radar_Segment draws continuous gap-free Bresenham lines strictly clipped to bounds.
		std::vector<std::pair<int, int>> pts;
		Radar_Segment(-5, 2, 10, 12, 0, 0, 8, 8, [&](int x, int y) { pts.push_back({x, y}); });
		bool clipped_ok = !pts.empty();
		for (size_t i = 0; i < pts.size(); i++) {
			clipped_ok = clipped_ok && pts[i].first >= 0 && pts[i].first < 8 && pts[i].second >= 0 && pts[i].second < 8;
			if (i > 0) {
				int const step_x = std::abs(pts[i].first - pts[i - 1].first);
				int const step_y = std::abs(pts[i].second - pts[i - 1].second);
				clipped_ok = clipped_ok && step_x <= 1 && step_y <= 1 && (step_x + step_y) > 0;
			}
		}
		Check(clipped_ok, "Radar_Segment traces continuous clipped Bresenham pixels");
	}

	{
		// Include_Point expands Whole_Map to contain elevated south-corner playable cells without changing already-contained points.
		Circle expanded = Whole_Map(50, 2, 4, 46, 120);
		int const orig_r = expanded.R;
		int const far_x = 174 * LEPTONS_PER_CELL + LEPTONS_PER_CELL / 2;
		int const far_y = 129 * LEPTONS_PER_CELL + LEPTONS_PER_CELL / 2;
		Check(!Contains(expanded, far_x, far_y), "elevated south corner cell can lie outside flat Whole_Map before expansion");
		Include_Point(expanded, far_x, far_y);
		Check(Contains(expanded, far_x, far_y) && expanded.R > orig_r, "Include_Point expands Whole_Map to include elevated playable cells");
		int const after_r = expanded.R;
		Include_Point(expanded, expanded.X, expanded.Y);
		Check(expanded.R == after_r, "Include_Point leaves circle untouched for interior points");

		// Pick_Next with an on-map center predicate keeps centers inside narrow rectangular maps.
		int const pw = 50, lx = 2, ly = 4, lw = 46, lh = 120;
		auto in_play = [&](int cx, int cy) {
			return((cx + cy > pw + 2 * ly) && (cx + cy <= pw + 2 * (ly + lh + 1)) &&
				(cx - cy < 2 * (lx + lw) - pw) && (cy - cx < pw - 2 * lx));
		};
		Circle narrow_cur = Whole_Map(pw, lx, ly, lw, lh);
		Lcg nrng(42);
		bool narrow_ok = true;
		for (int phase = 0; phase < c.Phases; phase++) {
			int const nr = Target_Radius(c, narrow_cur, phase);
			Circle next_z;
			bool const picked = Pick_Next(narrow_cur, nr, nrng, [&](Circle const & cand) {
				return(in_play(cand.X / LEPTONS_PER_CELL, cand.Y / LEPTONS_PER_CELL));
			}, next_z, 32);
			narrow_ok = narrow_ok && picked && Nested(next_z, narrow_cur) && in_play(next_z.X / LEPTONS_PER_CELL, next_z.Y / LEPTONS_PER_CELL);
			narrow_cur = next_z;
		}
		Check(narrow_ok, "Pick_Next keeps every phase center inside a skinny rectangular playable area");
	}

	{
		// Exterior_Spans: empty polygon emits one full-box rectangle; all-enclosing polygon emits zero;
		// non-convex V-notch cliff polygon covers exterior pixels exactly once with zero overlap.
		struct Span { float x0, y0, x1, y1; };
		auto collect = [](float const * px, float const * py, int n, float bx0, float by0, float bx1, float by1, int step) {
			std::vector<Span> out;
			Exterior_Spans(px, py, n, bx0, by0, bx1, by1, step, [&](float x0, float y0, float x1, float y1) {
				out.push_back(Span{ x0, y0, x1, y1 });
			});
			return(out);
		};

		std::vector<Span> empty_spans = collect(nullptr, nullptr, 0, 10.0f, 20.0f, 110.0f, 80.0f, 1);
		Check(empty_spans.size() == 1 && empty_spans[0].x0 == 10.0f && empty_spans[0].y0 == 20.0f && empty_spans[0].x1 == 110.0f && empty_spans[0].y1 == 80.0f,
			"Exterior_Spans emits one full rect for a collapsed zone");

		float const big_x[4] = { -100.0f, 300.0f, 300.0f, -100.0f };
		float const big_y[4] = { -100.0f, -100.0f, 300.0f, 300.0f };
		Check(collect(big_x, big_y, 4, 0.0f, 0.0f, 100.0f, 100.0f, 1).empty(),
			"Exterior_Spans emits zero rects when viewport is completely inside safe polygon");

		float const far_x[4] = { 200.0f, 250.0f, 250.0f, 200.0f };
		float const far_y[4] = { 200.0f, 200.0f, 250.0f, 250.0f };
		std::vector<Span> far_spans = collect(far_x, far_y, 4, 0.0f, 0.0f, 100.0f, 100.0f, 1);
		Check(far_spans.size() == 1 && far_spans[0].x0 == 0.0f && far_spans[0].x1 == 100.0f && far_spans[0].y0 == 0.0f && far_spans[0].y1 == 100.0f,
			"Exterior_Spans merges off-screen polygon into one full-box rect");

		// Non-convex polygon: box [20,80]x[20,80] with a V-notch dipping from top edge (38,20)-(50,50)-(62,20).
		// Slope 12/30 = 0.4 keeps every half-integer pixel center strictly away from the diagonal edges.
		float const poly_x[7] = { 20.0f, 38.0f, 50.0f, 62.0f, 80.0f, 80.0f, 20.0f };
		float const poly_y[7] = { 20.0f, 20.0f, 50.0f, 20.0f, 20.0f, 80.0f, 80.0f };
		std::vector<Span> spans = collect(poly_x, poly_y, 7, 0.0f, 0.0f, 100.0f, 100.0f, 1);
		bool exact_cover = true;
		int notch_covered = 0;
		for (int py = 0; py < 100; py++) {
			float const sy = (float)py + 0.5f;
			for (int px = 0; px < 100; px++) {
				float const sx = (float)px + 0.5f;
				int hits = 0;
				for (Span const & sp : spans) {
					if (sx >= sp.x0 && sx < sp.x1 && sy >= sp.y0 && sy < sp.y1) {
						hits++;
					}
				}
				// Ground truth inside test for the notched square:
				bool inside_sq = (sx >= 20.0f && sx < 80.0f && sy >= 20.0f && sy < 80.0f);
				bool in_v_notch = (sy >= 20.0f && sy < 50.0f && std::fabs(sx - 50.0f) < (50.0f - sy) * 0.4f);
				bool const expected_outside = !(inside_sq && !in_v_notch);
				if (hits != (expected_outside ? 1 : 0)) {
					exact_cover = false;
				}
				if (in_v_notch && hits == 1) {
					notch_covered++;
				}
			}
		}
		Check(exact_cover && notch_covered > 300, "Exterior_Spans covers non-convex cliff V-notch exterior exactly once with zero overlap");
	}

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
