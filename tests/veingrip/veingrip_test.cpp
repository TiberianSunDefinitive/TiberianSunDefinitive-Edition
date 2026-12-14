/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Vein tendrils on a hurt unit (veingrip.h): target counts, lunge to hold, tearing loose past the release stretch, the snap
// back, the grace period, the spawn gap, root choice and the render clock going back.

#include "veingrip.h"

#include <cstdio>
#include <vector>

namespace {

constexpr int GPU_QUADS_FULL = 96000;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

using namespace VeinGrip;

// The 3x3 vein cells round cell (cx, cy), roots at the cell centres (leptons).
std::vector<Root> Roots_Round(int cx, int cy)
{
	std::vector<Root> out;
	for (int dy = -1; dy <= 1; ++dy) {
		for (int dx = -1; dx <= 1; ++dx) {
			Root r;
			r.X = (cx + dx) * 256 + 128;
			r.Y = (cy + dy) * 256 + 128;
			out.push_back(r);
		}
	}
	return out;
}

int Step_Roots(Grip & g, float now, int x, int y, bool hurt, std::vector<Root> const & roots)
{
	return Step(g, now, x, y, hurt, roots.data(), int(roots.size()));
}

void Test_Targets(void)
{
	bool vehicles_ok = true;
	bool infantry_ok = true;
	bool seen[7] = {};
	for (uint32_t id = 0; id < 400; ++id) {
		Grip g;
		Init(g, id, false, 0.0f);
		vehicles_ok = vehicles_ok && g.Target >= 3 && g.Target <= 6;
		if (g.Target >= 0 && g.Target <= 6) {
			seen[g.Target] = true;
		}
		Grip i;
		Init(i, id, true, 0.0f);
		infantry_ok = infantry_ok && i.Target >= 1 && i.Target <= 2;
	}
	Check(vehicles_ok, "a vehicle holds 3 to 6 tendrils");
	Check(seen[3] && seen[4] && seen[5] && seen[6], "every vehicle count from 3 to 6 occurs");
	Check(infantry_ok, "infantry get 1 or 2 (an ankle grip)");
}

// A parked unit on veins: tendrils lunge one per spawn gap up to the target, then hold for as long as it is hurt.
void Test_Parked(void)
{
	Grip g;
	Init(g, 7u, false, 0.0f);
	auto const roots = Roots_Round(10, 10);
	int const x = 10 * 256 + 128;
	int const y = 10 * 256 + 128;
	float now = 0.0f;
	int lunges = 0;
	int max_holding = 0;
	bool gap_ok = true;
	float last = -1.0f;
	for (int f = 0; f < 600; ++f, now += 1.0f / 60.0f) {
		int const slot = Step_Roots(g, now, x, y, true, roots);
		if (slot >= 0) {
			lunges++;
			if (last >= 0.0f && now - last < SPAWN_GAP_S - 1.0e-4f) {
				gap_ok = false;
			}
			last = now;
		}
		max_holding = std::max(max_holding, Holding(g));
	}
	Check(lunges == g.Target, "a parked unit gets exactly its target number of lunges");
	Check(max_holding == g.Target, "and never holds more than its target");
	Check(gap_ok, "lunges are at least the spawn gap apart");
	Check(Count(g, PHASE_HELD) == g.Target, "after the lunge time they are all held");
	Check(Count(g, PHASE_SNAP) == 0, "none tore loose while the unit stood still");

	// Distinct roots.
	bool distinct = true;
	for (int a = 0; a < MAX_TENDRILS; ++a) {
		for (int b = a + 1; b < MAX_TENDRILS; ++b) {
			if (g.T[a].Phase != PHASE_FREE && g.T[b].Phase != PHASE_FREE && g.T[a].At.X == g.T[b].At.X && g.T[a].At.Y == g.T[b].At.Y) {
				distinct = false;
			}
		}
	}
	Check(distinct, "two live tendrils never share a root");

	// Release stretch in range.
	bool release_ok = true;
	for (Tendril const & t : g.T) {
		if (t.Phase != PHASE_FREE) {
			release_ok = release_ok && t.Release >= RELEASE_MIN_CELLS * 256.0f - 0.01f && t.Release <= RELEASE_MAX_CELLS * 256.0f + 0.01f;
		}
	}
	Check(release_ok, "release stretch is 1.25 to 1.5 cells");

	// The veins stop hurting: held through the grace period, then all let go and sink back.
	float const stop = now;
	bool held_in_grace = true;
	for (; now < stop + GRACE_S - 0.05f; now += 1.0f / 60.0f) {
		Step_Roots(g, now, x, y, false, roots);
		held_in_grace = held_in_grace && Holding(g) == g.Target;
	}
	Check(held_in_grace, "tendrils hold through the grace period after the last hurt");
	for (; now < stop + GRACE_S + 0.1f; now += 1.0f / 60.0f) {
		Step_Roots(g, now, x, y, false, roots);
	}
	Check(Holding(g) == 0 && Count(g, PHASE_SNAP) == g.Target, "past the grace period every tendril snaps");
	for (; now < stop + GRACE_S + SNAP_S + 0.2f; now += 1.0f / 60.0f) {
		Step_Roots(g, now, x, y, false, roots);
	}
	Check(Idle(g), "and is gone after the snap time");
}

// A vehicle driving through a patch of veins at about 2 cells a second: each tendril tears loose once the unit is past its
// release stretch, new ones keep lunging, and the wake of snapped tendrils follows it.
void Test_Crossing(void)
{
	Grip g;
	Init(g, 1234u, false, 0.0f);
	float now = 0.0f;
	float const speed = 2.0f * 256.0f;
	int snaps = 0;
	int lunges = 0;
	bool stretch_ok = true;
	int prev_snap = 0;
	for (int f = 0; f < 60 * 4; ++f, now += 1.0f / 60.0f) {
		int const x = int(5.0f * 256.0f + speed * now);
		int const y = 20 * 256 + 128;
		auto const roots = Roots_Round(x / 256, y / 256);
		if (Step_Roots(g, now, x, y, true, roots) >= 0) {
			lunges++;
		}
		for (Tendril const & t : g.T) {
			if (t.Phase == PHASE_LUNGE || t.Phase == PHASE_HELD) {
				stretch_ok = stretch_ok && Stretch(t, x, y) <= t.Release;
			}
		}
		int const sn = Count(g, PHASE_SNAP);
		if (sn > prev_snap) {
			snaps += sn - prev_snap;
		}
		prev_snap = sn;
	}
	Check(stretch_ok, "no held tendril is ever stretched past its release");
	Check(snaps >= 8, "a crossing vehicle tears tendrils loose all the way");
	Check(lunges >= snaps, "and new ones keep lunging");
	bool snap_vec = false;
	for (Tendril const & t : g.T) {
		if (t.Phase == PHASE_SNAP) {
			float const d = std::sqrt(t.SnapX * t.SnapX + t.SnapY * t.SnapY);
			snap_vec = snap_vec || (d > t.Release * 0.95f && d < t.Release + speed / 60.0f + 2.0f);
		}
	}
	Check(snap_vec || Count(g, PHASE_SNAP) == 0, "a snapped tendril remembers where it tore loose (just past release)");
}

void Test_Roots(void)
{
	Grip g;
	Init(g, 99u, false, 0.0f);
	std::vector<Root> far;
	Root r;
	r.X = 3 * 256;
	r.Y = 0;
	far.push_back(r);
	int const slot = Step_Roots(g, 0.0f, 0, 0, true, far);
	Check(slot < 0, "a root farther than the reach share of the release is never used");
	Check(Step(g, 0.1f, 0, 0, true, nullptr, 0) < 0, "no roots, no lunge");
	Grip h;
	Init(h, 99u, false, 0.0f);
	std::vector<Root> one;
	r.X = 100;
	one.push_back(r);
	Check(Step_Roots(h, 0.0f, 0, 0, false, one) < 0, "a unit the veins are not hurting gets no new tendril");
	Check(Step_Roots(h, 0.0f, 0, 0, true, one) == 0, "a hurt one does");
	Check(Step_Roots(h, 0.5f, 0, 0, true, one) < 0, "the one root is taken, so no second tendril");
}

void Test_Clock_Back(void)
{
	Grip g;
	Init(g, 5u, false, 100.0f);
	auto const roots = Roots_Round(0, 0);
	for (float now = 100.0f; now < 102.0f; now += 1.0f / 30.0f) {
		Step_Roots(g, now, 128, 128, true, roots);
	}
	Check(Holding(g) > 0, "holding before the clock goes back");
	Step_Roots(g, 3.0f, 128, 128, false, roots);
	Check(Idle(g), "a clock that went back (a load) drops every tendril");
}

void Test_Curves(void)
{
	Check(std::fabs(Lunge_Reach(0.0f)) < 1.0e-5f && std::fabs(Lunge_Reach(1.0f) - 1.0f) < 1.0e-5f, "lunge runs from 0 to 1");
	float peak = 0.0f;
	for (float u = 0.0f; u <= 1.0f; u += 0.01f) {
		peak = std::max(peak, Lunge_Reach(u));
	}
	Check(peak > 1.02f && peak < 1.2f, "lunge overshoots the hull a little");
	Check(Strain(0.0f, 320.0f) == 0.0f && Strain(320.0f, 320.0f) == 1.0f, "strain 0 slack, 1 at release");
	Check(Snap_Out(0.0f) == 1.0f && Snap_Out(1.0f) == 0.0f, "snap runs from out to gone");
	Check(std::fabs(Snap_Whip(0.0f)) < 1.0e-5f && std::fabs(Snap_Whip(1.0f)) < 1.0e-5f, "whip starts and ends still");
}

void Test_Braid(void)
{
	CordPlan const full = Plan_Cords(GPU_QUADS_FULL, false);
	Check(full.Cords == CORDS && full.Segments == CORD_SEGMENTS, "a vehicle at full budget gets the full braid");
	Check(Cord_Quads(full) == CORDS * (CORD_SEGMENTS + 1), "pieces plus one shadow per cord");
	CordPlan const inf = Plan_Cords(GPU_QUADS_FULL, true);
	Check(inf.Cords == CORDS_LOW && inf.Segments == CORD_SEGMENTS_LOW, "infantry gets the small braid");
	CordPlan const low = Plan_Cords(LOW_BUDGET_QUADS - 1, false);
	Check(low.Cords == CORDS_LOW && low.Segments == CORD_SEGMENTS_LOW, "a low budget gets the small braid");
	Check(Cord_Quads(low) < Cord_Quads(full), "the small braid costs fewer quads");
	CordPlan const none = Plan_Cords(Cord_Quads(low) - 1, false);
	Check(none.Cords == 0 && Cord_Quads(none) == 0, "no braid when even the small one does not fit");
	Check(Plan_Cords(Cord_Quads(low), true).Cords == CORDS_LOW, "the small braid fits exactly");

	Check(Fray(0.0f) == 0.0f && Fray(FRAY_FROM) == 0.0f, "cords are tight up to the fray point");
	Check(Fray(1.0f) == 1.0f, "fully splayed at the tip");
	float last = 0.0f;
	bool rising = true;
	for (float s = 0.0f; s <= 1.0f; s += 0.02f) {
		rising = rising && Fray(s) >= last - 1.0e-6f;
		last = Fray(s);
	}
	Check(rising, "fray never closes up toward the tip");

	Check(Braid_Radius(3.0f, 0.0f, 0.0f) == BRAID_SHARE * 3.0f, "braid radius at the root");
	Check(Braid_Radius(3.0f, 1.0f, 0.0f) == 0.0f, "cords leave the braid at the tip");
	Check(Braid_Radius(3.0f, 0.2f, 1.0f) < Braid_Radius(3.0f, 0.2f, 0.0f), "a taut braid is tighter");
	Check(Braid_Radius(3.0f, 0.2f, 1.0f) > 0.0f, "a taut braid is still a braid");

	Check(Braid_Turns(0.0f) == BRAID_TURNS_MIN && Braid_Turns(1000.0f) == BRAID_TURNS_MAX, "turns stay in their range");
	Check(static_cast<float>(CORD_SEGMENTS) / BRAID_TURNS_MAX >= 5.0f, "the full braid samples each turn at five points or more");
}

} // namespace

int main()
{
	Test_Targets();
	Test_Parked();
	Test_Crossing();
	Test_Roots();
	Test_Clock_Back();
	Test_Curves();
	Test_Braid();
	std::printf("%s (%d failed)\n", Failures == 0 ? "PASS" : "FAIL", Failures);
	return Failures == 0 ? 0 : 1;
}
