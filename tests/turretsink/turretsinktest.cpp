/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The motion, the choice and the poses of the sinking laser turrets, with the voxel turret and with the pictures of the lift.

#include "turretsinklogic.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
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


// Seconds to go from one sink amount to another at a fixed step.
float Time_To(float from, float to, TurretSinkLogic::Want want, float dt, TurretSinkLogic::Pace const & pace)
{
	float sink = from;
	float time = 0.0f;
	for (int i = 0; i < 100000 && std::fabs(sink - to) > 1.0e-6f; i++) {
		sink = TurretSinkLogic::Step(sink, want, dt, pace);
		time += dt;
	}
	return time;
}


int Body_Frame(TurretSinkLogic::Pose const & pose, TurretSinkLogic::Profile const & profile)
{
	return pose.BodyFrame < 0 ? profile.UpFrame : pose.BodyFrame;
}


// How far apart two headings of the gun are, in 64ths of a turn, over the shorter way.
float Apart(float a, float b)
{
	return std::fabs(std::remainder(a - b, static_cast<float>(TurretSinkLogic::GUN_FACINGS)));
}


// The heading a frame of the gun set looks at, in 64ths of a turn.
int Heading_Of(int frame)
{
	return frame >= TurretSinkLogic::GUN_FOLD ? TurretSinkLogic::GUN_STOW : frame % TurretSinkLogic::GUN_FACINGS;
}


void Put_Word(std::string & file, int value)
{
	file += static_cast<char>(value & 0xFF);
	file += static_cast<char>((value >> 8) & 0xFF);
}


/*
 * A shape file of two frames on an 8 by 6 canvas: one of 4 by 2 packed pixels at 2, 3 and an empty one. Its lines are
 * "7, two clear, 9" and "four clear".
 */
std::string Shape_File(int flags = 3, int x = 2)
{
	std::string file;
	for (int value : { 0, 8, 6, 2 }) {
		Put_Word(file, value);
	}
	for (int value : { x, 3, 4, 2, flags, 0, 0, 0, 0, 0, 56, 0 }) {
		Put_Word(file, value);
	}
	file.append(24, '\0');
	file += std::string("\x06\x00\x07\x00\x02\x09", 6);
	file += std::string("\x04\x00\x00\x04", 4);
	return file;
}


bool Fits(std::string const & file, int width = 8, int height = 6, int count = 2)
{
	return TurretSinkLogic::Shape_File_Fits(file.data(), file.size(), width, height, count);
}

}


int main()
{
	using namespace TurretSinkLogic;
	Profile const p = Profile_NALASR();

	// Motion.
	Check(VOXEL_PACE.Sink == 2.4f && VOXEL_PACE.Rise == 1.4f, "the voxel turret keeps the pace it was released with");
	for (Pace const & pace : { VOXEL_PACE, LIFT_PACE }) {
		Check(std::fabs(Time_To(0.0f, 1.0f, WANT_DOWN, 1.0f / 60.0f, pace) - pace.Sink) < 0.05f, "sinking takes its time");
		Check(std::fabs(Time_To(1.0f, 0.0f, WANT_UP, 1.0f / 60.0f, pace) - pace.Rise) < 0.05f, "rising takes its time");
		Check(std::fabs(Time_To(1.0f, 0.0f, WANT_UP_FAST, 1.0f / 60.0f, pace) - FAST_RISE_SECONDS) < 0.05f, "rising with a target takes FAST_RISE_SECONDS");
		Check(FAST_RISE_SECONDS < pace.Rise && pace.Rise < pace.Sink, "a target raises it faster than an enemy near; it sinks slowest");
		Check(Step(0.4f, WANT_HOLD, 1.0f, pace) == 0.4f, "held: no motion");
		Check(Step(0.4f, WANT_DOWN, 0.0f, pace) == 0.4f && Step(0.4f, WANT_DOWN, -1.0f, pace) == 0.4f, "no time (pause) or time going back: no motion");
		bool bounded = true;
		for (float s = 0.0f; s <= 1.0f; s += 0.05f) {
			for (int w = WANT_HOLD; w <= WANT_DOWN; w++) {
				float const next = Step(s, static_cast<Want>(w), 1.0f / 30.0f, pace);
				bounded = bounded && std::fabs(next - s) <= (1.0f / 30.0f) / FAST_RISE_SECONDS + 1.0e-6f && next >= 0.0f && next <= 1.0f;
			}
		}
		Check(bounded, "no step at 30 fps moves more than a fast rise allows (never a pop)");
		Check(Step(5.0f, WANT_DOWN, 0.1f, pace) == 1.0f && Step(-3.0f, WANT_UP, 0.1f, pace) == 0.0f, "out of range amounts are clamped");
	}

	// Choice.
	Check(Choose(true, true, true, true, 0.0f) == WANT_HOLD, "switched off, stunned or being sold: hold");
	Check(Choose(false, false, true, false, 100.0f) == WANT_UP_FAST, "a target: rise fast");
	Check(Choose(false, false, false, true, 100.0f) == WANT_UP, "an enemy near: rise");
	Check(Choose(false, true, false, false, 100.0f) == WANT_UP, "damaged: stay up");
	Check(Choose(false, false, false, false, IDLE_SECONDS - 0.1f) == WANT_UP, "not idle long enough: stay up");
	Check(Choose(false, false, false, false, IDLE_SECONDS) == WANT_DOWN, "idle for IDLE_SECONDS: sink");

	// Out of view and back.
	Check(!Is_Forgotten(false, KEEP_SECONDS) && Is_Forgotten(false, KEEP_SECONDS + 0.1), "out of view it is remembered for KEEP_SECONDS");
	Check(!Is_Forgotten(true, 3600.0), "switched off or stunned: it is never forgotten");
	Check(Is_Forgotten(true, -0.1) && Is_Forgotten(false, -0.1), "a clock turned back (load): forgotten, held or not");
	bool stays = true;
	bool as_if_on = true;
	bool settled = true;
	for (float place : { 0.0f, 0.1f, 0.5f, 1.0f }) {
		for (float away : { 0.6f, 4.0f, 15.0f, 3600.0f }) {
			for (int busy = 0; busy < 8; busy++) {
				bool const damaged = (busy & 1) != 0;
				bool const target = (busy & 2) != 0;
				bool const enemy = (busy & 4) != 0;
				float const wanted = (busy == 0 && away >= IDLE_SECONDS) ? 1.0f : 0.0f;
				stays = stays && Sink_In_View(place, !Is_Forgotten(true, away), true, damaged, target, enemy, away) == place;
				as_if_on = as_if_on && Sink_In_View(place, false, true, damaged, target, enemy, away) == wanted;
				for (bool known : { false, true }) {
					settled = settled && Sink_In_View(place, known, false, damaged, target, enemy, away) == wanted;
				}
			}
		}
	}
	Check(stays, "switched off or stunned: seen again where it was, however long that took");
	Check(as_if_on, "held and nothing known of it: shut when idle, else up");
	Check(settled, "not held: seen again where it wants to be");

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
	Check(down.BodyFrame == p.OpenFrame && p.OpenFrame == 10 && down.TurretHidden, "lowered: the empty plate, turret hidden");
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
		int const frame = Body_Frame(pose, p);
		monotonic = monotonic && frame <= last_frame && frame >= last_frame - 1 && pose.TurretDrop >= last_drop && pose.HeightScale <= last_height + 1.0e-6f;
		frames_seen += frame != last_frame ? 1 : 0;
		last_frame = frame;
		last_drop = pose.TurretDrop;
		last_height = pose.HeightScale;
	}
	Check(monotonic, "sinking only moves down, one build-up frame at a time");
	Check(frames_seen == p.UpFrame - p.OpenFrame, "every build-up frame from up to down is shown");

	// Selling from a lowered pose.
	Check(Sale_Frame(20, down) == p.OpenFrame && Sale_Frame(4, down) == 4, "a lowered turret's sale starts from its lowered frame");
	Check(Sale_Frame(20, tucked) == 20 && Sale_Frame(17, up) == 17, "a raised turret's sale plays as before");

	// The lift: its steps.
	Check(GUN_FOLD == 384 && GUN_FRAMES == 878 && RISE_FRAMES == 82, "the sets hold 41 bodies and 439 guns, each with its shadow");
	Check(Lift_Step(0.0f) == STEP_READY && Lift_Step(AIM_SHARE) == STEP_READY && Lift_Step(1.0f) == 0, "the lift moves only once the gun has turned");
	bool round_trip = true;
	for (int step = 0; step <= STEP_READY; step++) {
		round_trip = round_trip && Lift_Step(Sink_At_Step(step)) == step;
	}
	Check(round_trip, "Sink_At_Step is the way back from Lift_Step");
	struct { Want Way; float From; float Seconds; char const * What; } const ways[] = {
		{ WANT_DOWN, 0.0f, LIFT_PACE.Sink, "sinking" }, { WANT_UP, 1.0f, LIFT_PACE.Rise, "rising" }, { WANT_UP_FAST, 1.0f, FAST_RISE_SECONDS, "rising with a target" }
	};
	for (auto const & way : ways) {
		float const dt = 1.0f / 30.0f;
		int const allowed = static_cast<int>(std::ceil(dt / way.Seconds * static_cast<float>(STEP_READY) / (1.0f - AIM_SHARE)));
		int const toward = way.Way == WANT_DOWN ? -1 : 1;
		float sink = way.From;
		int last = Lift_Step(sink);
		bool good = true;
		for (int i = 0; i < 200; i++) {
			sink = Step(sink, way.Way, dt, LIFT_PACE);
			int const step = Lift_Step(sink);
			good = good && (step - last) * toward >= 0 && std::abs(step - last) <= allowed;
			last = step;
		}
		Check(good && last == (way.Way == WANT_DOWN ? 0 : STEP_READY), (std::string(way.What) + ": the lift never turns back or skips more than the time allows").c_str());
	}
	{
		std::vector<bool> seen(STEP_READY + 1, false);
		for (float sink = 0.0f; ; sink = Step(sink, WANT_DOWN, 1.0f / 60.0f, LIFT_PACE)) {
			seen[static_cast<size_t>(Lift_Step(sink))] = true;
			if (sink >= 1.0f) {
				break;
			}
		}
		Check(std::find(seen.begin(), seen.end(), false) == seen.end(), "every step from ready to shut is drawn, sinking at 60 frames a second");
	}

	// The lift: body, lamps and height.
	bool body = true;
	bool lamps = true;
	bool height = true;
	float const plate = static_cast<float>(p.PlatePixels) / static_cast<float>(p.PlatePixels + p.PylonPixels + p.TurretPixels);
	for (int step = 0; step <= STEP_READY; step++) {
		Pose const pose = Lift_Pose(Sink_At_Step(step), p);
		Pose const next = Lift_Pose(Sink_At_Step(std::min(step + 1, STEP_READY)), p);
		body = body && pose.TurretHidden && pose.BodyFrame == (step < STEP_BODY ? step : -1);
		lamps = lamps && (step > STEP_DARK || pose.LightScale == 0.0f) && (step < STEP_BODY || pose.LightScale == 1.0f) && next.LightScale >= pose.LightScale;
		height = height && (step > STEP_PLATE || std::fabs(pose.HeightScale - plate) < 1.0e-5f) && (step < STEP_BODY || pose.HeightScale == 1.0f) && next.HeightScale >= pose.HeightScale;
	}
	Check(body, "a body of its own for every step below 40, the usual one from there");
	Check(lamps, "lamps full from step 40, out from step 34 down");
	Check(height, "box and bar full from step 40, at the plate's height up to step 11");

	// The gun: its frames.
	bool inside = true;
	bool ready = true;
	bool folding = true;
	for (int heading = 0; heading < 256; heading++) {
		for (int pitch = -8; pitch <= 8; pitch++) {
			float const real = 16.0f - 0.25f * static_cast<float>(heading);		// The range VoxelFacing::Exact_Radian gives.
			float const turn = Gun_Turn(real, 0.0f, true);
			for (int i = 0; i <= 100; i++) {
				int const frame = Gun_Frame(0.01f * static_cast<float>(i), turn, static_cast<float>(pitch));
				inside = inside && frame >= 0 && frame < GUN_FRAMES / 2;
			}
			int const frame = Gun_Frame(0.0f, turn, static_cast<float>(pitch));
			ready = ready && frame < GUN_FOLD && frame / GUN_FACINGS == std::clamp(pitch, GUN_PITCH_MIN, GUN_PITCH_MAX) - GUN_PITCH_MIN
				&& Apart(static_cast<float>(Heading_Of(frame)), real) <= 0.5f;
			folding = folding && Gun_Frame(AIM_SHARE, turn, static_cast<float>(pitch)) == 3 * GUN_FACINGS + GUN_STOW;
		}
	}
	Check(inside, "a frame of the set for every heading, pitch and sink amount");
	Check(ready, "ready: the picture nearest the real heading and pitch");
	Check(folding, "turned: level at the stow heading, the picture the fold starts from");
	bool fold = true;
	for (int step = 0; step < STEP_READY; step++) {
		fold = fold && Gun_Frame(Sink_At_Step(step), 20.0f, 1.0f) == 384 + step;
	}
	Check(fold, "folding: one picture a step");

	// The gun: its turn. It leaves the real heading, takes the shorter way and ends at the stow heading, and back.
	bool shorter = true;
	bool smooth = true;
	bool ends = true;
	for (int heading = 0; heading < 256; heading++) {
		for (float speed : { 0.0f, 0.4f, -0.4f, 2.5f }) {		// 64ths of a turn a frame the real heading moves meanwhile.
			for (int way = 0; way < 2; way++) {
				Want const want = way == 0 ? WANT_DOWN : WANT_UP;
				float real = 0.25f * static_cast<float>(heading);
				float sink = way == 0 ? 0.0f : 1.0f;
				float turn = Gun_Turn(real, 0.0f, true);
				float shown = Gun_Heading(sink, turn);
				ends = ends && Apart(shown, way == 0 ? real : static_cast<float>(GUN_STOW)) < 1.0e-3f;
				float travel = 0.0f;
				for (int i = 0; i < 400; i++) {
					sink = Step(sink, want, 1.0f / 60.0f, LIFT_PACE);
					real += speed;
					float const turned = Aim_Turned(sink);
					turn = Gun_Turn(real, turn, turned <= 0.0f || turned >= 1.0f);
					float const now = Gun_Heading(sink, turn);
					// At most the eased turn's fastest part of half a turn, and what the real heading moved itself.
					float const most = 1.6f * (static_cast<float>(GUN_FACINGS) / 2.0f + 40.0f * std::fabs(speed)) / (AIM_SHARE * LIFT_PACE.Rise * 60.0f) + std::fabs(speed) + 1.0e-3f;
					smooth = smooth && Apart(now, shown) <= most;
					travel += std::fabs(std::remainder(now - shown, static_cast<float>(GUN_FACINGS)));
					shown = now;
					if (speed == 0.0f && turned > 0.0f && turned < 1.0f) {
						shorter = shorter && travel <= static_cast<float>(GUN_FACINGS) / 2.0f + 1.0e-2f;
					}
				}
				ends = ends && Apart(shown, way == 0 ? static_cast<float>(GUN_STOW) : real) < 1.0e-3f;
			}
		}
	}
	Check(ends, "the drawn gun starts and ends where it should, sinking and rising");
	Check(shorter, "it takes the shorter way round");
	Check(smooth, "no jump, also while the real heading turns");
	Check(Gun_Turn(48.0f + 31.0f, 0.0f, true) == 31.0f && Gun_Turn(48.0f + 33.0f, 31.0f, false) == 33.0f && Gun_Turn(48.0f + 33.0f, 31.0f, true) == -31.0f,
		"a heading that passes the far side keeps its side while the gun turns");

	// The beam: where the lens is, read off the pictures (zoom 1, from the middle of the canvas).
	struct { int Frame; float X; float Y; char const * What; } const lenses[] = {
		{ 200, 14.0f, -23.4f, "level, to the right" }, { 216, 0.0f, -30.4f, "level, up the screen" },
		{ 240, -9.9f, -18.4f, "level, to the lower left" }, { 72, 14.4f, -18.5f, "two pitches down, to the right" },
		{ 344, 0.0f, -33.5f, "two pitches up, up the screen" }, { 438, -9.9f, -18.4f, "the end of the fold" },
		{ 384 + 40, 1.6f, -28.9f, "folded, the pylon up" }, { 384 + 30, 3.7f, -20.4f, "folded, ten pixels down" }
	};
	for (auto const & lens : lenses) {
		Spot const at = Gun_Lens(Gun_Pose(lens.Frame));
		char what[96];
		std::snprintf(what, sizeof(what), "the lens, %s", lens.What);
		Check(std::hypot(at.X - lens.X, at.Y - lens.Y) < 0.3f, what);
	}
	bool steady = true;
	for (int frame = GUN_FOLD + 1; frame < GUN_FRAMES / 2; frame++) {
		Spot const a = Gun_Lens(Gun_Pose(frame - 1));
		Spot const b = Gun_Lens(Gun_Pose(frame));
		steady = steady && std::hypot(b.X - a.X, b.Y - a.Y) < 4.0f;
	}
	Check(steady, "the lens moves with the lift, without a jump");

	// The gun points along its beam: from its lens to a target the beam passes through the hole of the ring, all round and at every range.
	Check(std::fabs(Aim_Along(100.0f, 0.0f, 0.0f).Heading) < 1.0e-4f && std::fabs(Aim_Along(0.0f, -100.0f, 0.0f).Heading - 16.0f) < 1.0e-4f
		&& std::fabs(Aim_Along(0.0f, 100.0f, -100.0f).Pitch + 4.0f) < 1.0e-4f, "headings from cell east by way of cell north, pitches up positive");
	float worst = 0.0f;
	for (int degree = 0; degree < 360; degree++) {
		for (int range = 300; range <= 1408; range += 50) {
			float const angle = static_cast<float>(degree) * 6.2831853f / 360.0f;
			float const x = static_cast<float>(range) * std::cos(angle);
			float const y = static_cast<float>(range) * std::sin(angle);
			float const z = 50.0f;		// The middle of a unit over the ground.
			Aim const aim = Aim_Along(x, y, z - GUN_LINE_LEPTONS);
			int const frame = Gun_Frame(0.0f, Gun_Turn(aim.Heading, 0.0f, true), aim.Pitch);
			GunPose const pose = Gun_Pose(frame);
			Spot const lens = Gun_Lens(pose);
			// The target on the screen, a cell being 48 pixels wide and 24 high, and the ring's middle as the lens of a longer barrel.
			float const to_x = (x - y) * 24.0f / 256.0f - lens.X;
			float const to_y = (x + y) * 12.0f / 256.0f - z * 0.11482f - lens.Y;
			float const ring_x = (GUN_RING - GUN_LENS) * std::cos(pose.Pitch) * std::cos(pose.Heading);
			float const ring_y = -(GUN_RING - GUN_LENS) * (0.5f * std::cos(pose.Pitch) * std::sin(pose.Heading) + VIEW_RISE * std::sin(pose.Pitch));
			worst = std::max(worst, std::fabs(to_x * ring_y - to_y * ring_x) / std::hypot(to_x, to_y));
		}
	}
	std::printf("the beam passes the middle of the ring at %.2f pixels or less\n", worst);
	Check(worst < 0.8f * GUN_RING_HOLE, "a beam from the lens to its target passes through the hole of the ring");

	// Its parts: whole, in order, and cut where the gun is in front.
	bool whole = true;
	for (int frame = 0; frame < GUN_FRAMES / 2; frame++) {
		GunPose const pose = Gun_Pose(frame);
		for (float length : { 0.01f, 3.0f, 9.0f, 60.0f, 400.0f }) {
			BeamPart parts[BEAM_PARTS];
			int const count = Beam_Parts(pose, length, 2.0f, parts);
			whole = whole && count >= 1 && count <= BEAM_PARTS && parts[0].From == -2.0f && parts[count - 1].To == length + 2.0f;
			for (int i = 0; i < count; i++) {
				whole = whole && parts[i].To > parts[i].From && (i == 0 || parts[i].From == parts[i - 1].To);
			}
			whole = whole && (length < 60.0f || !parts[count - 1].Behind) && (pose.Ready || (count == 1 && !parts[0].Behind));
		}
	}
	Check(whole, "the parts of a beam make up all of it, and past the gun nothing covers it");
	{
		BeamPart parts[BEAM_PARTS];
		Check(Beam_Parts(Gun_Pose(200), 60.0f, 2.0f, parts) == 3 && parts[1].Behind && std::fabs(parts[1].From - 7.3f) < 0.05f && std::fabs(parts[1].To - 9.3f) < 0.05f,
			"across the screen: only the ring's rim is in front of it");
		Check(Beam_Parts(Gun_Pose(216), 60.0f, 2.0f, parts) == 4 && parts[0].Behind && std::fabs(parts[0].To - 1.7f) < 0.05f && parts[2].Behind && parts[2].From > 4.15f,
			"away from the viewer: the muzzle's edge covers its start, and the ring what lies behind it");
		Check(Beam_Parts(Gun_Pose(248), 60.0f, 2.0f, parts) == 3 && parts[1].Behind && parts[1].To < 4.15f, "toward the viewer: it comes out through the ring's hole");
	}

	// The gun follows: the shorter way, never faster than told, and it arrives.
	bool arrives = true;
	for (float from = -70.0f; from < 140.0f; from += 7.3f) {
		for (float to = -40.0f; to < 70.0f; to += 5.1f) {
			float at = from;
			float travel = 0.0f;
			for (int i = 0; i < 200; i++) {
				float const next = Turn_Toward(at, to, 0.6f);
				arrives = arrives && Apart(next, at) <= 0.6f + 1.0e-3f;
				travel += Apart(next, at);
				at = next;
			}
			arrives = arrives && at == to && travel <= Apart(from, to) + 1.0e-2f;
		}
	}
	Check(arrives && Turn_Toward(3.0f, 9.0f, 0.0f) == 3.0f && Turn_Toward(3.0f, 9.0f, -1.0f) == 3.0f, "the drawn gun turns the shorter way and arrives");
	Check(Step_Toward(0.0f, -2.0f, 0.5f) == -0.5f && Step_Toward(-1.8f, -2.0f, 0.5f) == -2.0f, "and nods no faster than told");
	Check(Heading_Way(63.0f, 2.0f) == 3.0f && Heading_Way(2.0f, 63.0f) == -3.0f, "the way between two headings is the shorter one");

	// A target drives past on the side where the point the game aims from lies (128, 128 leptons from the gun's). The game turns 2.5 a tick and
	// aims afresh every second one; the gun is drawn four times a tick. It never steps back, and stays closer to its line than the game's turret.
	bool forward = true;
	float gun_off = 0.0f;
	float game_off = 0.0f;
	for (float row : { 384.0f, 512.0f, 768.0f, 1024.0f }) {
		for (float speed : { 10.0f, 18.0f, 30.0f }) {
			float real = Aim_Along(-1328.0f, row - 128.0f, 0.0f).Heading;
			float desired = real;
			float gun = Aim_Along(-1200.0f, row, 0.0f).Heading;
			bool reached = false;
			for (int tick = 0; static_cast<float>(tick) * speed < 2400.0f; tick++) {
				float const x = static_cast<float>(tick) * speed - 1200.0f;
				float const line = Aim_Along(x, row, 0.0f).Heading;
				float const aimed = Aim_Along(x - 128.0f, row - 128.0f, 0.0f).Heading;
				if (tick % 2 == 0) {
					desired = aimed;
				}
				real = Turn_Toward(real, desired, 2.5f);
				for (int draw = 0; draw < 4; draw++) {
					float const next = Turn_Toward(gun, Line_Heading(line, aimed, real, 2.5f, reached), 1.0f);
					forward = forward && Heading_Way(gun, next) >= 0.0f;
					gun = next;
				}
				gun_off = std::max(gun_off, std::fabs(Heading_Way(gun, line)));
				game_off = std::max(game_off, std::fabs(Heading_Way(real, line)));
			}
		}
	}
	Check(forward && gun_off < 0.1f && game_off > 3.0f, "while its target drives past, the gun follows it without a step back");

	// A target taken at the far side: the gun turns with the game's turret and is on its line when that is at its aim.
	bool together = true;
	for (float start : { -24.0f, -9.0f, 12.0f, 28.0f }) {
		float const line = Aim_Along(300.0f, 700.0f, 0.0f).Heading;
		float const aimed = Aim_Along(172.0f, 572.0f, 0.0f).Heading;
		float real = aimed + start;
		float gun = real;
		bool reached = false;
		while (Heading_Way(real, aimed) != 0.0f) {
			together = together && (!reached || std::fabs(Heading_Way(real, aimed)) <= 2.5f);	// Not on its own before that.
			real = Turn_Toward(real, aimed, 2.5f);
			for (int draw = 0; draw < 4; draw++) {
				gun = Turn_Toward(gun, Line_Heading(line, aimed, real, 2.5f, reached), 1.0f);
			}
		}
		together = together && reached && std::fabs(Heading_Way(gun, line)) < 0.01f;
	}
	Check(together, "a target taken: the gun is on its line when the game's turret is at its aim");

	// The lift in construction and in a sale.
	bool built = true;
	for (int frame = p.DownFrame; frame <= p.UpFrame; frame++) {
		float const sink = Sink_At_Step(Buildup_Step(frame, p));
		built = built && Lift_Step(sink) == 2 * frame && Gun_Frame(sink, -32.0f, 0.0f) == 384 + 2 * frame;
	}
	Check(built && Buildup_Step(-1, p) == 0 && Buildup_Step(99, p) == STEP_BODY, "being built: two steps a build-up frame, gun included");
	Check(Lift_Step(Step(Sink_At_Step(STEP_BODY), WANT_UP, 0.05f, LIFT_PACE)) > STEP_BODY, "built: it goes on from step 40 to ready");
	for (float from : { 0.0f, 0.1f, Sink_At_Step(45), Sink_At_Step(24), 1.0f }) {
		// Four ticks of the crew leaving, then the build-up backward, two ticks a frame, drawn four times a tick.
		float sink = from;
		int last = Lift_Step(sink);
		int const first = last;
		bool good = true;
		bool follows = true;
		for (int i = 0; i < 4 * (4 + 2 * 21); i++) {
			int const sale = i < 16 ? p.UpFrame : p.UpFrame - (i - 16) / 8;
			sink = Sale_Sink(sink, sale, 1.0f / 60.0f, p);
			int const step = Lift_Step(sink);
			good = good && step <= last && last - step <= 3;
			follows = follows && (i < 16 || step == std::min(first, 2 * sale));
			last = step;
		}
		char what[96];
		std::snprintf(what, sizeof(what), "sold at step %d: it only goes down, with the sale, never up", first);
		Check(good && follows && last == 0, what);
	}

	// The picture files.
	Check(Fits(Shape_File()), "a whole shape file fits");
	Check(!Fits(Shape_File(), 8, 7) && !Fits(Shape_File(), 9, 6) && !Fits(Shape_File(), 8, 6, 4), "another canvas or frame count does not");
	Check(!Fits(Shape_File(1)) && !Fits(Shape_File(3, 5)), "nor unpacked frames or ones over the canvas");
	bool cut = true;
	for (size_t size = 0; size < Shape_File().size(); size++) {
		cut = cut && !Fits(Shape_File().substr(0, size));
	}
	Check(cut && !Shape_File_Fits(nullptr, 100, 8, 6, 2), "nor one cut off anywhere");
	std::string longer = Shape_File();
	longer[56 + 4] = 3;
	Check(!Fits(longer), "nor a line longer than its frame is wide");

	std::printf("%s\n", Failures == 0 ? "All turret sink tests passed." : "Turret sink tests FAILED.");
	return Failures == 0 ? 0 : 1;
}
