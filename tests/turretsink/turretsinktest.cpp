/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The motion, the choice and the poses of the sinking laser turrets.

#include "turretsinklogic.h"

#include <algorithm>
#include <cmath>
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


// Seconds to go from one sink amount to another at a fixed step.
float Time_To(float from, float to, TurretSinkLogic::Want want, float dt)
{
	float sink = from;
	float time = 0.0f;
	for (int i = 0; i < 100000 && std::fabs(sink - to) > 1.0e-6f; i++) {
		sink = TurretSinkLogic::Step(sink, want, dt);
		time += dt;
	}
	return time;
}

}


int main()
{
	using namespace TurretSinkLogic;
	Profile const p = Profile_NALASR();

	// Motion.
	Check(std::fabs(Time_To(0.0f, 1.0f, WANT_DOWN, 1.0f / 60.0f) - SINK_SECONDS) < 0.05f, "sinking takes SINK_SECONDS");
	Check(std::fabs(Time_To(1.0f, 0.0f, WANT_UP, 1.0f / 60.0f) - RISE_SECONDS) < 0.05f, "rising takes RISE_SECONDS");
	Check(std::fabs(Time_To(1.0f, 0.0f, WANT_UP_FAST, 1.0f / 60.0f) - FAST_RISE_SECONDS) < 0.05f, "rising with a target takes FAST_RISE_SECONDS");
	Check(FAST_RISE_SECONDS < RISE_SECONDS && RISE_SECONDS < SINK_SECONDS, "a target raises it faster than an enemy near; it sinks slowest");
	Check(Step(0.4f, WANT_HOLD, 1.0f) == 0.4f, "held: no motion");
	Check(Step(0.4f, WANT_DOWN, 0.0f) == 0.4f && Step(0.4f, WANT_DOWN, -1.0f) == 0.4f, "no time (pause) or time going back: no motion");
	bool bounded = true;
	for (float s = 0.0f; s <= 1.0f; s += 0.05f) {
		for (int w = WANT_HOLD; w <= WANT_DOWN; w++) {
			float const next = Step(s, static_cast<Want>(w), 1.0f / 30.0f);
			bounded = bounded && std::fabs(next - s) <= (1.0f / 30.0f) / FAST_RISE_SECONDS + 1.0e-6f && next >= 0.0f && next <= 1.0f;
		}
	}
	Check(bounded, "no step at 30 fps moves more than a fast rise allows (never a pop)");
	Check(Step(5.0f, WANT_DOWN, 0.1f) == 1.0f && Step(-3.0f, WANT_UP, 0.1f) == 0.0f, "out of range amounts are clamped");

	// Choice.
	Check(Choose(true, true, true, true, 0.0f) == WANT_HOLD, "no power or being sold: hold");
	Check(Choose(false, false, true, false, 100.0f) == WANT_UP_FAST, "a target: rise fast");
	Check(Choose(false, false, false, true, 100.0f) == WANT_UP, "an enemy near: rise");
	Check(Choose(false, true, false, false, 100.0f) == WANT_UP, "damaged: stay up");
	Check(Choose(false, false, false, false, IDLE_SECONDS - 0.1f) == WANT_UP, "not idle long enough: stay up");
	Check(Choose(false, false, false, false, IDLE_SECONDS) == WANT_DOWN, "idle for IDLE_SECONDS: sink");

	// Watch radius: wider than the weapon, at least the sight.
	Check(Watch_Radius(7, 1408) == 8, "Laser Turret: sight 7, range 5.5 cells -> 8 cells");
	Check(Watch_Radius(10, 256) == 10, "sight wider than range + 2: the sight");
	Check(Watch_Radius(0, 0) == 2 && Watch_Radius(99, 99999) == 16, "radius kept within 1..16 cells");
	// Scans: at least every SCAN_EVERY game frames, whatever steps the drawn frames take.
	for (int step = 1; step <= 2 * SCAN_EVERY + 1; step++) {
		for (int start = 0; start < SCAN_EVERY; start++) {
			int last = -1;
			int scans = 0;
			int longest = 0;
			for (int frame = start; frame < start + 400; frame += step) {
				if (Scan_Due(frame, last)) {
					if (last >= 0) {
						longest = std::max(longest, frame - last);
					}
					last = frame;
					scans++;
				}
			}
			char what[96];
			std::snprintf(what, sizeof(what), "frames drawn every %d game frames from %d: never stale", step, start);
			Check(scans > 0 && longest <= std::max(step, SCAN_EVERY + step - 1) && (step < SCAN_EVERY || scans == (400 + step - 1) / step), what);
		}
	}
	{
		int last = -1;
		int scans = 0;
		for (int frame = 0; frame < 400; frame++) {
			if (Scan_Due(frame, last)) {
				last = frame;
				scans++;
			}
		}
		Check(scans == 400 / SCAN_EVERY, "every game frame drawn: one scan every SCAN_EVERY frames");
	}
	Check(Scan_Due(100, 120), "a clock turned back (load) scans at once");
	Check(!Scan_Due(101, 100) && Scan_Due(100 + SCAN_EVERY, 100), "the next scan SCAN_EVERY frames later");
	{
		bool spread = true;
		for (unsigned id = 0; id < 8; id++) {
			int const first = Scan_First(1000, id);
			spread = spread && first <= 1000 && first > 1000 - SCAN_EVERY;
			// Neighbouring IDs that came into view together scan again on different frames.
			int next_a = first;
			while (!Scan_Due(next_a, first)) next_a++;
			int const first_b = Scan_First(1000, id + 1);
			int next_b = first_b;
			while (!Scan_Due(next_b, first_b)) next_b++;
			spread = spread && next_a != next_b;
		}
		Check(spread, "turrets coming into view together are spread over the scan frames");
	}

	// Poses.
	Pose const up = Pose_For(0.0f, p);
	Check(up.BodyFrame == -1 && up.TurretDrop == 0 && !up.TurretHidden && up.HeightScale == 1.0f && up.LightScale == 1.0f, "raised: drawn as the game draws it");
	Pose const down = Pose_For(1.0f, p);
	Check(down.BodyFrame == p.DownFrame && down.TurretHidden, "lowered: the empty plate, turret hidden");
	Check(std::fabs(down.HeightScale - static_cast<float>(p.PlatePixels) / static_cast<float>(p.PlatePixels + p.PylonPixels + p.TurretPixels)) < 1.0e-4f, "lowered: box and bar at the plate's height");
	Check(down.LightScale > 0.0f && down.LightScale < 0.5f, "lowered: lamps dimmed, not off");
	Pose const half_turret = Pose_For(TURRET_SHARE * 0.5f, p);
	Check(half_turret.BodyFrame == -1 && half_turret.TurretDrop == p.TurretPixels / 2 && !half_turret.TurretHidden, "first part: only the turret retracts");
	Pose const tucked = Pose_For(TURRET_SHARE, p);
	Check(tucked.TurretHidden && tucked.BodyFrame == -1, "turret fully in before the pylon moves");
	bool monotonic = true;
	int last_frame = p.UpFrame;
	int last_drop = 0;
	float last_height = 1.0f;
	int frames_seen = 0;
	for (int i = 0; i <= 1000; i++) {
		Pose const pose = Pose_For(static_cast<float>(i) / 1000.0f, p);
		int const frame = pose.BodyFrame < 0 ? p.UpFrame : pose.BodyFrame;
		monotonic = monotonic && frame <= last_frame && frame >= last_frame - 1 && pose.TurretDrop >= last_drop && pose.HeightScale <= last_height + 1.0e-6f;
		frames_seen += frame != last_frame ? 1 : 0;
		last_frame = frame;
		last_drop = pose.TurretDrop;
		last_height = pose.HeightScale;
	}
	Check(monotonic, "sinking only moves down, one build-up frame at a time");
	Check(frames_seen == p.UpFrame - p.DownFrame, "every build-up frame from up to down is shown");

	// Selling from a lowered pose.
	Check(Sale_Frame(20, down) == p.DownFrame && Sale_Frame(4, down) == 4, "a lowered turret's sale starts from its lowered frame");
	Check(Sale_Frame(17, up) == 17, "a raised turret's sale plays as before");

	std::printf("%s\n", Failures == 0 ? "All turret sink tests passed." : "Turret sink tests FAILED.");
	return Failures == 0 ? 0 : 1;
}
