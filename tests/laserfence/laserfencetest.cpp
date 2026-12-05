/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Laser fence runs laid during play: the connection rule and the rise (laserfence.h).

#include "laserfence.h"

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


// A post as the engine sees it (BuildingClass::Laser_Fence_Post_State).
struct Post
{
	bool Leaving;
	bool Opened;
	bool Constructing;

	LaserFence::PostState State() const { return(LaserFence::State_Of(Leaving, Opened, Constructing)); }
};

Post const PLACED = { false, false, true };			// Just put down: building up.
Post const FINISHED = { false, true, false };			// Built and on guard.
Post const OPENING = { false, true, true };			// Opened this frame, still on its construction mission.
Post const MAP_POST = { false, false, false };		// Placed with the map, never on a construction mission.
Post const SOLD = { true, true, false };				// Being sold.

// Adjacent_Cell's step for a FacingType number (N -Y, E +X, S +Y, W -X).
void Step(int facing, int & dx, int & dy)
{
	dx = (facing == 2) ? 1 : (facing == 6) ? -1 : 0;
	dy = (facing == 4) ? 1 : (facing == 0) ? -1 : 0;
}


/*
 * The frames BuildingClass::Toggle_Laser_Fence_Post gives a run of sections it walks from the post at the run's low end
 * (toward +X: first 1, middle 0, last 2; toward +Y: first 6, middle 4, last 5; a single section takes first then last).
 */
int Toggle_Frame(bool along_x, int index, int count)
{
	int const first = along_x ? 1 : 6;
	int const mid = along_x ? 0 : 4;
	int const last = along_x ? 2 : 5;
	if (count == 1) {
		return(along_x ? 3 : 7);
	}
	return((index == 0) ? first : (index == count - 1) ? last : mid);
}

}


int main()
{
	using namespace LaserFence;

	// Post states.
	Check(PLACED.State() == PostState::BUILDING, "a post just placed is building");
	Check(FINISHED.State() == PostState::READY, "a finished post is ready");
	Check(OPENING.State() == PostState::READY, "a post that opened this frame is ready though still on its mission");
	Check(MAP_POST.State() == PostState::READY, "a map post is ready");
	Check(SOLD.State() == PostState::LEAVING, "a post being sold is leaving");

	// Placing a post during play lays nothing; a map editor placement (not building) still links at once.
	Check(!Links_On_Placement(PLACED.State()), "a post placed during play does not link while it builds");
	Check(Links_On_Placement(MAP_POST.State()), "a post placed already finished links at once");

	// A post that has just finished links only toward finished posts.
	Check(May_Link(FINISHED.State(), true), "finished post next to a finished post: run laid");
	Check(!May_Link(PLACED.State(), true), "finished post next to a post still building: no run");
	Check(May_Link(OPENING.State(), true), "two posts finishing on one frame: the second links to the first");
	Check(!May_Link(SOLD.State(), true), "no run toward a post being sold");

	// Scenario start keeps the stock rule: everything but a post being sold.
	Check(May_Link(MAP_POST.State(), false), "scenario start: map posts link");
	Check(May_Link(PLACED.State(), false), "scenario start: the stock rule accepts a post on its construction mission");
	Check(!May_Link(SOLD.State(), false), "scenario start: no run toward a post being sold");

	// The order of finishing does not matter: whichever finishes second lays the run, and only one does.
	{
		int runs = 0;
		// A finished first, B still building: A's opening lays nothing.
		if (May_Link(PLACED.State(), true)) runs++;
		// B finishes: A is ready.
		if (May_Link(FINISHED.State(), true)) runs++;
		Check(runs == 1, "post placed beside a finished one: one run, laid when it finishes");
	}

	// Live frames match BuildingClass::Toggle_Laser_Fence_Post.
	Check(Live_Frame(true, true, false) == 1 && Live_Frame(true, false, true) == 2, "along X: ends beside the -X and +X posts");
	Check(Live_Frame(true, false, false) == 0 && Live_Frame(true, true, true) == 3, "along X: middle, and a single section");
	Check(Live_Frame(false, true, false) == 6 && Live_Frame(false, false, true) == 5, "along Y: ends beside the -Y and +Y posts");
	Check(Live_Frame(false, false, false) == 4 && Live_Frame(false, true, true) == 7, "along Y: middle, and a single section");

	// The rise of a run of four sections between two posts (middle two cells from the posts).
	int const total = RISE_FRAMES;
	RiseLook laid_end = Rise_Look(total, total, 1, 2);
	RiseLook laid_mid = Rise_Look(total, total, 2, 2);
	Check(laid_end.Track == 1 && laid_end.Beam == 0, "just laid: the sections beside the posts show faintly, no beam");
	Check(laid_mid.Track == 0, "just laid: the middle sections are not shown yet");
	RiseLook half_mid = Rise_Look(total / 2, total, 2, 2);
	Check(half_mid.Track >= 3, "halfway: the middle track is nearly in");
	RiseLook late = Rise_Look(1, total, 2, 2);
	Check(late.Track == 4 && late.Beam == 3, "last frame: track opaque, beam three quarters");
	RiseLook done = Rise_Look(0, total, 1, 2);
	Check(done.Track == 4 && done.Beam == 0, "risen: drawn as the run itself (live or slack)");

	bool monotonic = true;
	for (int half = 1; half <= 6; half++) {
		for (int distance = 1; distance <= half; distance++) {
			RiseLook previous = Rise_Look(total, total, distance, half);
			for (int left = total - 1; left >= 1; left--) {
				RiseLook const look = Rise_Look(left, total, distance, half);
				monotonic = monotonic && look.Track >= previous.Track && look.Beam >= previous.Beam;
				monotonic = monotonic && look.Track >= 0 && look.Track <= 4 && look.Beam >= 0 && look.Beam <= 3;
				previous = look;
			}
			monotonic = monotonic && previous.Track == 4;
		}
	}
	Check(monotonic, "every section only ever grows in, and is fully in before the rise ends");

	bool beam_after_track = true;
	for (int left = total; left >= 1; left--) {
		RiseLook const look = Rise_Look(left, total, 3, 3);
		beam_after_track = beam_after_track && (look.Beam == 0 || look.Track == 4);
	}
	Check(beam_after_track, "the beam charges only once the whole track is in");

	Check(Rise_Look(5, 0, 1, 1).Track == 4, "no rise time: drawn as risen");

	// The ends of a run seen from a section, for both axes: the low end steps toward -X or -Y.
	{
		int dx, dy;
		Step(Low_End(FACE_E), dx, dy);
		bool ok = (dx == -1 && dy == 0);
		Step(High_End(FACE_E), dx, dy);
		ok = ok && (dx == 1 && dy == 0);
		Check(ok, "run along X: low end toward -X, high end toward +X");
		Step(Low_End(FACE_N), dx, dy);
		ok = (dx == 0 && dy == -1);
		Step(High_End(FACE_N), dx, dy);
		ok = ok && (dx == 0 && dy == 1);
		Check(ok, "run along Y: low end toward -Y, high end toward +Y");
	}

	// A rising section charges with the frame the run takes when it goes live, on both axes and for every run length:
	// walk from each section to the posts as Laser_Fence_Run_Ends does and compare with Toggle's frames.
	{
		bool same = true;
		for (int axis : { FACE_N, FACE_E }) {
			bool const along_x = (axis == FACE_E);
			for (int count = 1; count <= 9; count++) {
				// Posts at 0 and count + 1 along the axis, sections 1 .. count.
				for (int at = 1; at <= count; at++) {
					int gaps[2] = { 0, 0 };
					int const ends[2] = { Low_End(axis), High_End(axis) };
					for (int e = 0; e < 2; e++) {
						int dx, dy;
						Step(ends[e], dx, dy);
						int const step = along_x ? dx : dy;
						int cell = at + step;
						while (cell > 0 && cell < count + 1) {
							gaps[e]++;
							cell += step;
						}
					}
					same = same && Live_Frame(along_x, gaps[0] == 0, gaps[1] == 0) == Toggle_Frame(along_x, at - 1, count);
				}
			}
		}
		Check(same, "rising beam frames equal the live frames on both axes, every run length");
	}

	// The glow of a rising section: none while the track grows in, then up with the charge, full when live.
	{
		Check(Rise_Glow(total, total, 0.0f) == 0.0f, "glow: none when just laid");
		Check(Rise_Glow(total / 2 + 1, total, 0.0f) == 0.0f, "glow: none during the track's half");
		Check(Rise_Glow(1, total, 1.0f) == 1.0f, "glow: full at the end of the rise");
		Check(Rise_Glow(0, total, 0.0f) == 1.0f, "glow: full once risen");
		bool grows = true;
		float previous = 0.0f;
		for (int left = total; left >= 1; left--) {
			for (int step = 0; step < 4; step++) {
				float const g = Rise_Glow(left, total, step * 0.25f);
				grows = grows && g >= previous && g >= 0.0f && g <= 1.0f;
				previous = g;
			}
		}
		Check(grows, "glow: only ever grows, between frames too");
		bool with_beam = true;
		for (int left = total; left >= 1; left--) {
			bool const beam = Rise_Look(left, total, 1, 1).Beam > 0;
			with_beam = with_beam && (Rise_Glow(left, total, 0.0f) <= 0.0f || beam) && (!beam || Rise_Glow(left, total, 1.0f) > 0.0f);
		}
		Check(with_beam, "glow: only while the beam charges, and from its first frame");
	}

	std::printf("%s\n", Failures == 0 ? "All laser fence checks passed." : "Laser fence checks FAILED.");
	return(Failures == 0 ? 0 : 1);
}
