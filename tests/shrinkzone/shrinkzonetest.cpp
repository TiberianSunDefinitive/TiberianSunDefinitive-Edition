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

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
