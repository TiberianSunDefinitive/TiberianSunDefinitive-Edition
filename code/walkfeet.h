/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "meshpose.h"

#include <algorithm>
#include <cmath>

/*
 * The two feet of a walking machine as places on the map: the Titan, the Wolverine, the Juggernaut and the Core Defender (meshspecial.h).
 *
 * A foot that is set down stays where it is until it is lifted again, whatever the machine above it does; it moves only in the air.
 * Nothing about the legs fades in or out. The first picture of a movement has a foot leaving the ground, that first step is short and
 * full height, and after it the machine is in its gait: the feet land where Evaluate_Foot_Path would have them, half a cycle apart. When
 * the machine stops, the foot in the air comes down beside the other or the other is brought beside it, and then all is still.
 *
 * Pure presentation: fed by the drawn place and heading (RenderInterp), read by nobody but the pose. Lengths are mesh units, x east and
 * y north, times milliseconds. No allocation; one picture costs a few dozen short steps of arithmetic.
 */
namespace GpuMeshPose
{

inline constexpr double WALK_PART_MS = 4.0;			// A picture is walked in parts no longer than this, so a foot lifts and lands on time.
inline constexpr int WALK_PARTS_MAX = 24;
inline constexpr double WALK_JUMP = 34.0;			// Farther than a cell between two pictures: set down elsewhere, not walked.
inline constexpr double WALK_BODY_IN_MS = 80.0;		// The body takes up the walk's carriage in this time,
inline constexpr double WALK_BODY_OUT_MS = 140.0;	// and leaves it in this.
inline constexpr double WALK_PITCH_MS = 70.0;		// A foot whose part changes out of turn takes the new pitch in this time.
inline constexpr double WALK_SOLE_MS = 35.0;		// A sole takes the slope of the ground under it in about this time.
inline constexpr double WALK_STEEP_MS = 90.0;		// On a slope the machine bends its knees, within about this.
inline constexpr double WALK_RISE_MS = 85.0;		// The first foot of a movement is up in this time, however slowly the machine goes.
inline constexpr double WALK_CLEAR = 0.8;			// A foot this high is in the air; a lower one is lifted before it goes anywhere.
inline constexpr double WALK_RAISE = 0.21;			// No foot is raised faster than this, in px a millisecond.
inline constexpr double WALK_ROUND = 1.75;			// Turning on the spot, a two-legged walker goes about this far round in a cycle, radians: 50 degrees a step.
inline constexpr double WALK_HOLD_TICKS = 2.5;		// Under way, a machine that stands for this many ticks is still walking (the tick lost at every cell).
inline constexpr double WALK_SHORT = 0.12;			// The shortest step out of turn, share of a cycle.
inline constexpr double WALK_LATEST = 0.76;			// By this share of its cycle a standing foot is lifted at the latest, out of turn.
inline constexpr double WALK_TRAIL = 0.30;			// Stopped in full stride, the foot this share of it behind leaves as the other comes down, not after it,
inline constexpr double WALK_TRAIL_AT = 0.35;		// once that is this far through its step.
inline constexpr double WALK_ROOM = 0.78;			// A foot in the air goes round the other by this share of the room between them on a march.
inline constexpr double WALK_ASIDE = 0.25;			// ... and no faster than this, in px a millisecond.
inline constexpr double WALK_STRAY = 12.0;			// Moved this far without the simulation calling it a movement, it walks all the same.
inline constexpr double WALK_FIRST = 0.55;			// The first step of a movement takes no more than this share of one in the gait,
inline constexpr double WALK_FIRST_MS = 260.0;		// nor longer than this.
inline constexpr double WALK_LATE = 0.6;			// A foot this far through its step comes down where it was going, though the machine goes another way now.
inline constexpr double WALK_SETTLED = 0.8;			// From here on every foot does: it does not follow the machine over the ground as it lands.
inline constexpr double WALK_FEEL_TICKS = 0.5;		// Places come in whole leptons and pictures faster than ticks: what a machine does is felt over so many ticks,
inline constexpr double WALK_LEAD = 1.25;			// and a march is a turn, or a turn a march, once that leads by this.

// How the machine moves around the moment the picture shows (RenderInterp::Stride_Motion). Leptons do not enter here: mesh units and radians.
struct WalkMotion
{
	double March = 0.0;			// Farthest it goes in a tick,
	double Turn = 0.0;			// and turns in one, positive to its left.
	double NextMarch = 0.0;		// What the latest tick moved it: the picture will show that within a tick or two. Negative backward.
	double NextTurn = 0.0;
	double TickMs = 1000.0 / 15.0;
	bool Under = false;			// The simulation has it moving or turning.
	bool IdleWalk = false;		// An idle animation steps on the spot,
	double IdlePhase = 0.0;		// this far, in cycles.
	bool HasEnd = false;		// Where its latest tick has put it: the picture is a little behind, and one that has stopped goes on to there.
	double End[3] = {};			// East, north, heading.

	// How long a machine with four legs takes a picture without movement for a lost tick (two of them at a cell); 0 once it has stopped.
	double Hold(void) const { return Under ? WALK_HOLD_TICKS * TickMs : 0.0; }
};

/*
 * From the ticks kept of a machine (RenderInterp): place(c, x, y, yaw) fetches capture c in leptons (y south) and radians (0 east, to the
 * left positive). lo to hi are the captures around the moment shown, latest the newest one.
 */
template<class Place>
inline WalkMotion Walk_Motion(Place && place, long long lo, long long latest, double units)
{
	WalkMotion out;
	double x0 = 0.0, y0 = 0.0, a0 = 0.0;
	for (long long c = lo; c <= latest; ++c) {
		double x, y, a;
		place(c, x, y, a);
		if (c > lo) {
			double const way = std::hypot(x - x0, y - y0) * units;
			double const turn = std::remainder(a - a0, 2.0 * 3.14159265358979323846);
			out.March = std::max(out.March, way);
			if (std::fabs(turn) > std::fabs(out.Turn)) out.Turn = turn;
			if (c == latest) {
				double const ahead = (x - x0) * std::cos(a) - (y - y0) * std::sin(a);
				out.NextMarch = (ahead < 0.0) ? -way : way;
				out.NextTurn = turn;
				out.HasEnd = true;
				out.End[0] = x * units;
				out.End[1] = -y * units;
				out.End[2] = a;
			}
		}
		x0 = x;
		y0 = y;
		a0 = a;
	}
	return out;
}

/*
 * Milliseconds of play from one picture of a machine to the next. While the picture's own clock (RenderInterp::Game_Seconds) stands, the
 * game is paused or a tick is late, and the legs hold still with it: a machine caught in the middle of a step is still in it afterwards.
 * The time a late tick held them is made up; that of a pause is not.
 */
struct WalkClock
{
	unsigned Last = 0;
	double Game = 0.0;
	double Lost = 0.0;
	bool Begun = false;

	double Step(unsigned clock, double game)
	{
		double const dt = Begun ? double(unsigned(clock - Last)) : 0.0;
		bool const runs = Begun && game > Game;
		Last = clock;
		Game = game;
		Begun = true;
		if (!runs) {
			Lost = std::min(Lost + dt, 1000.0);
			return 0.0;
		}
		double const ms = std::min((Lost <= 50.0) ? dt + Lost : dt, 200.0);
		Lost = 0.0;
		return ms;
	}
};

// What a machine walks with.
struct WalkGear
{
	double Rest[2][3] = {};		// Where the left and the right foot stand at rest: x forward, y left, yaw.
	double Stand[2][3] = {};	// Where they are in the middle of their time on the ground.
	double Duty = 0.6;			// Share of the cycle a foot is on it.
	double Stride = 20.0;		// Ground covered by a cycle.
	double Radius = 16.0;		// Turning on the spot it steps as if it walked round this circle.
	double Lift = 1.8;			// How high a foot is raised marching,
	double TurnLift = 3.6;		// and turning.
	double TurnBody = 0.9;		// How much of the walk's carriage the body has while it turns on the spot.
	double PhaseMs = 45.0;		// The body's rhythm finds the feet's in about this time.
	GaitStyleDesc const * Gait = nullptr;
	// Lift (0 .. 1) and three pitches at a foot's phase: 0 it lands, Duty it leaves.
	void (*Path)(WalkGear const & gear, float q, float (&out)[4]) = nullptr;
};

inline void Biped_Path(WalkGear const & gear, float q, float (&out)[4])
{
	GaitStyleDesc const & g = *gear.Gait;
	FootPath const f = Evaluate_Foot_Path(g, std::clamp(q, 0.0f, 0.99999f));
	out[0] = f.Lift;
	out[1] = g.ToeOff * f.ToeOff + g.Push * f.Push;
	out[2] = g.ToeUp * f.ToeUp;
	out[3] = g.Slap * f.Slap;
}

inline WalkGear Biped_Gear(float const (*pivots)[3], GaitStyleDesc const & g, double stride)
{
	WalkGear gear;
	double const scale = Titan_Leg_Scale(pivots, GAIT_LEG_PX);
	for (int side = 0; side < 2; ++side) {
		int const thigh = side ? TN_THIGH_R : TN_THIGH_L;
		int const shin = side ? TN_SHIN_R : TN_SHIN_L;
		int const foot = side ? TN_FOOT_R : TN_FOOT_L;
		double const x = double(pivots[TN_PELVIS][0]) + pivots[thigh][0] + pivots[shin][0] + pivots[foot][0] + g.FeetOn * scale;
		double const y = double(pivots[TN_PELVIS][1]) + pivots[thigh][1] + pivots[shin][1] + pivots[foot][1] + (side ? -g.Wide : g.Wide) * scale;
		gear.Rest[side][0] = x;
		gear.Rest[side][1] = gear.Stand[side][1] = y;
		gear.Stand[side][0] = x - pivots[shin][0] - pivots[foot][0] - g.Trail * scale;		// Under the hip (Solve_Walk).
	}
	gear.Duty = g.Duty;
	gear.Stride = std::max(std::min(stride, double(Stride_Limit(pivots, g))), 1.0);
	gear.Radius = gear.Stride / WALK_ROUND;
	gear.Lift = g.Lift * scale;
	gear.TurnLift = (g.Lift + 1.8) * scale;
	gear.Gait = &g;
	gear.Path = Biped_Path;
	return gear;
}

struct TwoFeet
{
	// How a sole lies at a place: on the ground there, or across a hollow on its two ends. A step up or down is no hollow, nor a slope.
	struct Bed
	{
		double Z = 0.0;
		double Climb[2] = {};
	};

	struct Foot
	{
		double X = 0.0, Y = 0.0, Yaw = 0.0, Z = 0.0;	// On the map,
		double Climb[2] = {};		// and how steeply that rises there to the east and to the north.
		bool Down = true;
		bool Timed = false;			// A closing step, by the clock; else by the ground covered.
		bool Air = false;			// The step began in the air,
		bool Quick = false;			// or it is the first of a movement.
		double U = 0.0;				// How much of the step is done,
		double Total = 0.4;			// and how long it is: cycles, or milliseconds.
		double Peak = 0.0;			// How high it goes.
		double From = 0.0;			// How high the foot was when it began.
		double Lift = 0.0;			// How high it is.
		double Since = 1.0e6;		// Milliseconds since that,
		bool Back = false;			// and whether it is a step backward.
		double To[3] = {};			// Where it comes down,
		bool Set = false;			// which is settled near its end;
		Bed Ahead;					// how the ground lies there,
		double Seen[2] = {};		// looked at for this place.
		bool Looked = false;
		double Age = 1.0e6;			// Milliseconds since its pitch had to change,
		float Was[3] = {};			// and what it was then.
		float Shown[3] = {};		// Its pitches: toe down, toe up in the air, toe up at the strike.
		bool Event = false;
	};
	Foot Feet[2];
	double Phase = 0.0;				// Of the body's rhythm: the left foot lands at 0.
	double Weight = 0.0;			// How much of the walk's carriage the body has.
	bool Going = false;
	bool Turning = false;
	double Way = 1.0;				// Forward or to the left; -1 backward or to the right.
	bool Idling = false;
	double Steep = 0.0;				// How steep the ground is that it walks on, eased.

	void Clear(void) { *this = TwoFeet(); }
	bool Started(void) const { return HasLast; }

	/*
	 * One picture on, at (x, y, z) heading yaw. aloft: it is carried or flies, and the feet hang under it. ground(x, y) is the height of the
	 * ground there.
	 */
	template<class Ground>
	void Advance(WalkGear const & gear, WalkMotion const & motion, double x, double y, double z, double yaw, double ms, bool aloft, Ground && ground)
	{
		if (!HasLast) {
			Seat(gear, motion, x, y, z, yaw, aloft, ground);
			return;
		}
		double const dx = x - LastX;
		double const dy = y - LastY;
		double const turned = std::remainder(yaw - LastYaw, 2.0 * PI);
		if (std::hypot(dx, dy) > WALK_JUMP) {
			Carry(x, y, z, yaw);
			return;
		}
		if (aloft) {
			Hang(gear, x, y, z, yaw, ms);
			return;
		}
		if (!(ms > 0.0)) {
			return;		// Paused: what moves shows in the next picture that runs.
		}
		Hung = std::max(Hung - ms / 60.0, 0.0);
		if (Hanging) {
			Hanging = false;
			for (Foot & f : Feet) Set_Down(f, ground);
		}

		// What it does in this picture.
		double const flat = std::hypot(dx, dy);
		double const swept = std::fabs(turned) * gear.Radius;
		double const middle = LastYaw + 0.5 * turned;
		double const ahead = dx * std::cos(middle) + dy * std::sin(middle);
		bool const stirs = std::max(flat, swept) > 0.01;
		bool turning = Turning;
		double way = Way;
		if (stirs) {
			double const feel = Going ? 1.0 - std::exp(-ms / (WALK_FEEL_TICKS * std::max(motion.TickMs, 1.0))) : 1.0;
			double const does[3] = { flat, ahead, turned * gear.Radius };
			for (int k = 0; k < 3; ++k) Felt[k] += (does[k] / ms - Felt[k]) * feel;
			// A step into the middle of a cell can be a hair backward: only a fair share of its pace is another movement.
			bool const turns = std::fabs(Felt[2]) > Felt[0] * (!Going ? 1.0 : Turning ? 1.0 / WALK_LEAD : WALK_LEAD);
			double const felt = turns ? Felt[2] : Felt[1];
			double const usual = (turns ? std::fabs(motion.Turn) * gear.Radius : motion.March) / std::max(motion.TickMs, 1.0);
			if (!Going || std::fabs(felt) > 0.3 * std::min(usual, 3.0 / ms)) {
				turning = turns;
				way = (felt < 0.0) ? -1.0 : 1.0;
			}
		} else if (!Going && motion.Under && (motion.NextMarch != 0.0 || motion.NextTurn != 0.0)) {
			turning = std::fabs(motion.NextTurn) * gear.Radius > std::fabs(motion.NextMarch);
			way = ((turning ? motion.NextTurn : motion.NextMarch) < 0.0) ? -1.0 : 1.0;
		}
		bool const coming = !stirs && !Going && motion.Under && (motion.NextMarch != 0.0 || motion.NextTurn != 0.0);
		if (!motion.Under && stirs) {
			Stray += std::max(flat, swept);
		} else {
			Stray = 0.0;
		}
		bool const was_active = Going || !Feet[0].Down || !Feet[1].Down || Weight > 0.08;

		int const parts = std::clamp(int(std::ceil(ms / WALK_PART_MS)), 1, WALK_PARTS_MAX);
		double const h = ms / double(parts);
		double const per_tick = turning ? std::fabs(motion.Turn) * gear.Radius : motion.March;
		double const pace = std::max(per_tick, 0.0) / std::max(motion.TickMs, 1.0) / gear.Stride;	// Cycles a millisecond.
		// A turn goes through its cycle faster than the march does, but a foot is to fly no faster.
		if (!turning && pace > 0.0) MarchPace = pace;
		Haste = (turning && MarchPace > 0.0) ? std::clamp(pace / MarchPace, 1.0, 3.0) : 1.0;
		double const hold = std::max(WALK_HOLD_TICKS * motion.TickMs, 45.0);
		double const settle_ms = gear.Gait ? gear.Gait->StopSettleMs : STOP_SETTLE_MS;
		for (int i = 1; i <= parts; ++i) {
			double const share = double(i) / double(parts);
			At[0] = LastX + dx * share;
			At[1] = LastY + dy * share;
			At[2] = LastYaw + turned * share;
			Cos = std::cos(At[2]);
			Sin = std::sin(At[2]);
			SinceMoved = stirs ? 0.0 : SinceMoved + h;
			for (int k = 0; k < 3; ++k) End[k] = At[k];
			bool const live = ((motion.Under || Stray > WALK_STRAY) && SinceMoved <= hold) || coming;
			if (live && (!Going || turning != Turning || way != Way)) {
				Going = true;
				Idling = false;
				Turning = turning;
				Way = way;
				Set_Off(gear);
			} else if (!live && Going) {
				Going = false;
				Look_Ahead(motion);
				Close_Air(gear);
			}
			bool const idle = !Going && motion.IdleWalk && (Idling || Stands(gear));
			if (idle) {
				Idle(gear, motion.IdlePhase, h);
			} else if (Idling) {
				Idling = false;
				Close_Air(gear);
			}
			Look_Ahead(motion);
			if (Going) {
				// A step goes on through the tick a machine loses at a cell; before the first movement shows it only rises.
				Walk(gear, (stirs || SinceMoved <= hold) ? pace * h : 0.0, pace, h, ground);
				StopSettleMs = 1.0e6;
				StopPeakWeight = std::max(StopPeakWeight, Weight);
			} else if (!idle) {
				bool const was_air = !Feet[0].Down || !Feet[1].Down;
				Close(gear, h, ground);
				bool const now_down = Feet[0].Down && Feet[1].Down;
				if (was_air && now_down && StopPeakWeight > 0.20) {
					StopSettleMs = 0.0;
					StopSettleAmp = std::clamp(StopPeakWeight, 0.0, 1.0);
					StopSettleSide = (Last == 0) ? 1.0 : -1.0;
					StopPeakWeight = 0.0;
				}
			}
			if (!Going && !idle && StopSettleMs < settle_ms) {
				StopSettleMs += h;
			}
			Body(gear, Going && SinceMoved <= hold ? pace * h : 0.0, h, motion);
			for (int k = 0; k < 2; ++k) Pitch(gear, k, h, motion);
		}
		if (!Going && !Idling && Feet[0].Down && Feet[1].Down && was_active && StopPeakWeight > 0.20 && StopSettleMs >= settle_ms && Weight < 0.08) {
			StopSettleMs = 0.0;
			StopSettleAmp = std::clamp(StopPeakWeight, 0.0, 1.0);
			StopSettleSide = (Last == 0) ? 1.0 : -1.0;
			StopPeakWeight = 0.0;
		}
		for (Foot & f : Feet) {
			if (f.Down) {
				// The ground itself may give way or be built up.
				Bed const bed = Lie(f.X, f.Y, ground);
				f.Z += std::clamp(bed.Z - f.Z, -0.06 * ms, 0.06 * ms);
				double const ease = 1.0 - std::exp(-ms / WALK_SOLE_MS);
				for (int k = 0; k < 2; ++k) f.Climb[k] += (bed.Climb[k] - f.Climb[k]) * ease;
			}
		}
		double const rise = 0.5 * std::hypot(Feet[0].Climb[0] + Feet[1].Climb[0], Feet[0].Climb[1] + Feet[1].Climb[1]);
		Steep += (rise - Steep) * (1.0 - std::exp(-ms / WALK_STEEP_MS));
		Keep(x, y, z, yaw);
	}

	// A foot in the frame of the machine: x forward, y left, yaw, and the height of the ground it is on or over.
	void Place(int side, float & x, float & y, float & turn, float & over) const
	{
		Foot const & f = Feet[side];
		double const c = std::cos(LastYaw);
		double const s = std::sin(LastYaw);
		double const dx = f.X - LastX;
		double const dy = f.Y - LastY;
		x = float(c * dx + s * dy);
		y = float(-s * dx + c * dy);
		turn = float(std::remainder(f.Yaw - LastYaw, 2.0 * PI));
		over = float(f.Z - LastZ);
	}

	// Into a two-legged walker's pose (Solve_Walk). Pass settle_gait only for rigs that take mechanical stop-settling.
	void Pose(TitanPoseInput & in, GaitStyleDesc const * settle_gait = nullptr) const
	{
		in.WalkPhase = float(Phase);
		in.WalkWeight = float(Weight);
		in.StopDrop = 0.0f;
		in.StopPitchRad = 0.0f;
		in.StopRollRad = 0.0f;
		if (settle_gait != nullptr && StopSettleMs < settle_gait->StopSettleMs && StopSettleAmp > 0.0 && (settle_gait->Drop > 0.0f || settle_gait->Settle > 0.0f)) {
			float drop_w = 0.0f, pitch_w = 0.0f, roll_w = 0.0f;
			Stop_Settle_Curve(StopSettleMs, drop_w, pitch_w, roll_w, settle_gait->StopSettleMs);
			float const amp = float(StopSettleAmp);
			in.StopDrop = amp * drop_w * (0.35f * settle_gait->Drop + 0.45f * settle_gait->Settle);
			in.StopPitchRad = amp * pitch_w * (0.65f * settle_gait->Dip);
			in.StopRollRad = amp * roll_w * float(StopSettleSide) * (0.45f * settle_gait->Roll);
		}
		in.Held = true;
		in.Hung = float(Hung);
		in.Bend = float(Steep * Weight);
		for (int k = 0; k < 2; ++k) {
			HeldFoot & h = in.Feet[k];
			Place(k, h.X, h.Y, h.Yaw, h.Ground);
			h.Lift = float(Feet[k].Lift);
			h.ToeOff = Feet[k].Shown[0];
			h.ToeUp = Feet[k].Shown[1];
			h.Slap = Feet[k].Shown[2];
			double const c = std::cos(LastYaw);
			double const s = std::sin(LastYaw);
			h.Climb[0] = float(c * Feet[k].Climb[0] + s * Feet[k].Climb[1]);
			h.Climb[1] = float(-s * Feet[k].Climb[0] + c * Feet[k].Climb[1]);
		}
	}

private:
	static constexpr double PI = 3.14159265358979323846;

	bool HasLast = false;
	bool Hanging = false;
	double Hung = 0.0;				// How far the feet go with the hull through the air.
	double LastX = 0.0, LastY = 0.0, LastZ = 0.0, LastYaw = 0.0;
	double SinceMoved = 1.0e6;
	double Stray = 0.0;
	double Felt[3] = {};			// What it does, mesh units a millisecond: over the ground, forward, and round to the left.
	double MarchPace = 0.0;			// Cycles a millisecond, of its last march,
	double Haste = 1.0;				// and how much faster the cycle goes now.
	int Last = 1;					// The foot that stepped last.
	double StopSettleMs = 1.0e6;	// Milliseconds since the closing footplant of a stop.
	double StopSettleAmp = 0.0;		// Peak WalkWeight before that stop, 0..1.
	double StopSettleSide = 1.0;	// +1 = last planted foot was left, -1 = right.
	double StopPeakWeight = 0.0;	// Highest WalkWeight seen during the current stride burst.
	double At[3] = {};
	double Cos = 1.0, Sin = 0.0;
	double End[3] = {};				// Where it is, or will be when the picture has caught up with one that has stopped.

	static double Soft(double t) { t = std::clamp(t, 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }
	static double Along(Foot const & f, double u) { return f.Air ? 1.0 - std::pow(1.0 - u, 1.6) : Soft(u); }

	static constexpr double REACH = 10.0;		// As far as a toe reaches.
	static constexpr double STEP = 2.6;			// A ramp's foot or top is no more out of line than this; an edge is.

	template<class Ground>
	static Bed Lie(double x, double y, Ground && ground)
	{
		Bed bed;
		double const here = ground(x, y);
		bed.Z = here;
		for (int axis = 0; axis < 2; ++axis) {
			double const ex = (axis == 0) ? REACH : 0.0;
			double const ny = (axis == 0) ? 0.0 : REACH;
			double const a = ground(x + ex, y + ny);
			double const b = ground(x - ex, y - ny);
			double const mean = 0.5 * (a + b);
			if (std::fabs(a - b) < 1.25 * REACH && (std::fabs(here - mean) < STEP || std::fabs(a - b) < 1.0)) {
				bed.Climb[axis] = (a - b) / (2.0 * REACH);
				bed.Z = std::max(bed.Z, mean);
			}
		}
		return bed;
	}

	template<class Ground>
	static void Set_Down(Foot & f, Ground && ground)
	{
		Bed const bed = Lie(f.X, f.Y, ground);
		f.Z = bed.Z;
		for (int k = 0; k < 2; ++k) f.Climb[k] = bed.Climb[k];
	}

	void Keep(double x, double y, double z, double yaw)
	{
		LastX = x;
		LastY = y;
		LastZ = z;
		LastYaw = yaw;
		HasLast = true;
	}

	// Radians the hull turns in a cycle.
	double Round(WalkGear const & gear) const { return Way * gear.Stride / std::max(gear.Radius, 1.0); }

	// How far a foot is through its cycle by the place it stands at: 0 where it lands, Duty where it has to leave. It counts up either way.
	double Share(WalkGear const & gear, int side) const
	{
		Foot const & f = Feet[side];
		if (Turning) {
			return 0.5 * gear.Duty - std::remainder(f.Yaw - At[2] - gear.Stand[side][2], 2.0 * PI) / Round(gear);
		}
		double const x = Cos * (f.X - At[0]) + Sin * (f.Y - At[1]);
		return 0.5 * gear.Duty - (x - gear.Stand[side][0]) / (Way * gear.Stride);
	}

	// Where on the map a foot lands that has left of a cycle to go.
	void Due(WalkGear const & gear, int side, double left, double & x, double & y, double & yaw) const
	{
		double lx = gear.Stand[side][0];
		double ly = gear.Stand[side][1];
		double turn = gear.Stand[side][2];
		double const part = 0.5 * gear.Duty + left;
		if (Turning) {
			double const a = Round(gear) * part;
			double const c = std::cos(a);
			double const s = std::sin(a);
			double const tx = c * lx - s * ly;
			ly = s * lx + c * ly;
			lx = tx;
			turn += a;
		} else {
			lx += Way * gear.Stride * part;
		}
		Out(lx, ly, turn, x, y, yaw);
	}

	void Out(double lx, double ly, double turn, double & x, double & y, double & yaw) const
	{
		x = At[0] + Cos * lx - Sin * ly;
		y = At[1] + Sin * lx + Cos * ly;
		yaw = At[2] + turn;
	}

	void Look_Ahead(WalkMotion const & motion)
	{
		bool const stops = !Going && !motion.Under && motion.HasEnd && std::hypot(motion.End[0] - At[0], motion.End[1] - At[1]) < WALK_JUMP;
		for (int k = 0; k < 3; ++k) End[k] = stops ? motion.End[k] : At[k];
	}

	// Where on the map a foot stands at rest, there.
	void Home(WalkGear const & gear, int side, double & x, double & y, double & yaw) const
	{
		double const c = std::cos(End[2]);
		double const s = std::sin(End[2]);
		x = End[0] + c * gear.Rest[side][0] - s * gear.Rest[side][1];
		y = End[1] + s * gear.Rest[side][0] + c * gear.Rest[side][1];
		yaw = End[2] + gear.Rest[side][2];
	}

	// How far a foot is from its place at rest, a turned one counted by its toe.
	double Astray(WalkGear const & gear, int side) const
	{
		double x, y, yaw;
		Home(gear, side, x, y, yaw);
		Foot const & f = Feet[side];
		return std::hypot(x - f.X, y - f.Y) + 6.0 * std::fabs(std::remainder(yaw - f.Yaw, 2.0 * PI));
	}

	bool Stands(WalkGear const & gear) const
	{
		return Feet[0].Down && Feet[1].Down && Astray(gear, 0) < 0.8 && Astray(gear, 1) < 0.8;
	}

	void Begin(int side, double total, bool timed, double peak, bool quick)
	{
		Foot & f = Feet[side];
		f.Air = !f.Down && f.Lift > WALK_CLEAR;
		f.Since = 0.0;
		f.Down = false;
		f.Timed = timed;
		f.Quick = quick;
		f.U = 0.0;
		f.Total = total;
		f.Peak = peak;
		f.From = f.Lift;
		f.Back = !timed && !Turning && Way < 0.0;
		f.Set = false;
		f.Looked = false;
		f.Event = true;
		Last = side;
	}

	/*
	 * How much of a cycle a step takes: until the other foot is where the gait has it then. A foot that has far to go, round a corner, takes
	 * the time it would need for that in the gait, as long as the other can wait.
	 */
	double Step_Length(WalkGear const & gear, int side) const
	{
		double const other = Share(gear, 1 - side);
		double const swing = 1.0 - gear.Duty;
		double const length = std::clamp(0.5 - other, WALK_SHORT, swing);
		double x, y, yaw;
		Due(gear, side, 0.0, x, y, yaw);
		double const astray = std::hypot(x - Feet[side].X, y - Feet[side].Y) / gear.Stride;
		return std::clamp(std::min(1.1 * swing * astray * Haste, WALK_LATEST - other), length, std::max(length, swing));
	}

	// A movement begins or becomes another: one foot goes at once.
	void Set_Off(WalkGear const & gear)
	{
		double const peak = Turning ? gear.TurnLift : gear.Lift;
		double const quick = WALK_FIRST * (1.0 - gear.Duty);
		int side = !Feet[0].Down ? 0 : (!Feet[1].Down ? 1 : -1);
		if (side >= 0 && !Feet[side].Timed) {
			// In the middle of a step it takes that to where it has to go now, as high as it was, or first ends it.
			Foot & f = Feet[side];
			f.Set = f.U >= WALK_LATE;
			if (!f.Set) f.Total = Step_Length(gear, side) / (1.0 - f.U);
			f.Event = Feet[1 - side].Event = true;
			return;
		}
		if (side < 0) {
			double const far_off = Turning ? 1.0 / gear.Stride : 0.0;		// Turning, a foot the march has left far off goes before one it has just set down.
			double const a = Share(gear, 0) + far_off * Astray(gear, 0);
			double const b = Share(gear, 1) + far_off * Astray(gear, 1);
			if (std::fabs(a - b) > 0.06) {
				side = (a > b) ? 0 : 1;		// The one behind.
			} else {
				side = Turning ? (Way > 0.0 ? 0 : 1) : 1 - Last;
			}
		}
		Begin(side, std::min(Step_Length(gear, side), quick), false, peak, true);
		Feet[1 - side].Event = true;
	}

	void Close_Air(WalkGear const & gear)
	{
		for (int k = 0; k < 2; ++k) {
			if (!Feet[k].Down) Begin_Close(gear, k);
			Feet[k].Event = true;
		}
	}

	void Begin_Close(WalkGear const & gear, int side)
	{
		double const astray = std::clamp(Astray(gear, side) / (0.3 * gear.Stride), 0.0, 1.0);
		bool const air = !Feet[side].Down && Feet[side].Lift > WALK_CLEAR;
		Begin(side, air ? 45.0 + 65.0 * astray : 110.0 + 50.0 * astray, true, gear.Lift * (0.4 + 0.6 * astray), false);
	}

	// Round a corner one foot can be in the way of the other: that comes down beside it, on its own side,
	void Beside(WalkGear const & gear, int side, double (&to)[3]) const
	{
		Foot const & other = Feet[1 - side];
		double const room = WALK_ROOM * std::fabs(gear.Stand[0][1] - gear.Stand[1][1]);
		double const dx = to[0] - other.X;
		double const dy = to[1] - other.Y;
		if (!other.Down || std::hypot(dx, dy) >= room) {
			return;
		}
		double const facing = to[2] - gear.Stand[side][2];
		double const out = (side == 0) ? 1.0 : -1.0;
		double const nx = -out * std::sin(facing);
		double const ny = out * std::cos(facing);
		double const beside = dx * nx + dy * ny;
		double const go = std::sqrt(std::max(beside * beside + room * room - dx * dx - dy * dy, 0.0)) - beside;
		to[0] += go * nx;
		to[1] += go * ny;
	}

	// and goes past it on that side.
	void Go_Round(WalkGear const & gear, Foot & f, double h)
	{
		int const side = (&f == &Feet[0]) ? 0 : 1;
		Foot const & other = Feet[1 - side];
		double const room = WALK_ROOM * std::fabs(gear.Stand[0][1] - gear.Stand[1][1]);
		double const dx = f.X - other.X;
		double const dy = f.Y - other.Y;
		double const in = room - std::hypot(dx, dy);
		if (!other.Down || in <= 0.0) {
			return;
		}
		double const out = (side == 0) ? 1.0 : -1.0;
		double const tx = dx / room - 2.0 * in / room * out * Sin;
		double const ty = dy / room + 2.0 * in / room * out * Cos;
		double const l = std::max(std::hypot(tx, ty), 1.0e-6);
		double const go = std::min(in, WALK_ASIDE * h * std::clamp(f.Lift, 0.0, 1.0));
		f.X += tx / l * go;
		f.Y += ty / l * go;
	}

	// The step's place, height and end. to is where it lands, as seen now.
	template<class Ground>
	void Swing(WalkGear const & gear, Foot & f, double du, double h, double x, double y, double yaw, Ground && ground)
	{
		double const before = Along(f, f.U);
		f.U = std::min(f.U + du, 1.0);
		f.Since += h;
		double const k = (f.U >= 1.0) ? 1.0 : std::clamp((Along(f, f.U) - before) / std::max(1.0 - before, 1.0e-6), 0.0, 1.0);
		f.X += (x - f.X) * k;
		f.Y += (y - f.Y) * k;
		f.Yaw += std::remainder(yaw - f.Yaw, 2.0 * PI) * k;
		Go_Round(gear, f, h);
		if (!f.Looked || std::hypot(x - f.Seen[0], y - f.Seen[1]) > 0.5) {
			f.Ahead = Lie(x, y, ground);
			f.Seen[0] = x;
			f.Seen[1] = y;
			f.Looked = true;
		}
		Bed const & bed = f.Ahead;
		f.Z += (bed.Z - f.Z) * k;
		for (int n = 0; n < 2; ++n) f.Climb[n] += (bed.Climb[n] - f.Climb[n]) * k;
		if (f.U >= 1.0) {
			f.Down = true;
			f.Lift = 0.0;
			f.Since = 0.0;
			f.Event = true;
			return;
		}
		float path[4];
		gear.Path(gear, float(gear.Duty + (1.0 - gear.Duty) * (f.Back ? 1.0 - f.U : f.U)), path);
		double share = path[0];
		if (f.Quick && f.U < 0.5) {
			double const t = std::clamp(1.0 - f.Since / WALK_RISE_MS, 0.0, 1.0);
			share = std::max(share, 0.85 * (1.0 - t * t));
		}
		f.Lift = std::min(share * f.Peak + f.From * (1.0 - Soft(f.U)) * (1.0 - share), f.Lift + WALK_RAISE * h);
	}

	template<class Ground>
	void Walk(WalkGear const & gear, double cycles, double pace, double h, Ground && ground)
	{
		int side = !Feet[0].Down ? 0 : (!Feet[1].Down ? 1 : -1);
		if (side < 0) {
			double const a = Share(gear, 0);
			double const b = Share(gear, 1);
			int const behind = (std::fabs(a - b) < 0.06) ? 1 - Last : (a > b) ? 0 : 1;		// Level with the other, the one that stepped last waits.
			if (std::max(a, b) < gear.Duty && std::min(a, b) < gear.Duty - 0.5) {
				return;
			}
			side = behind;
			Begin(side, Step_Length(gear, side), false, Turning ? gear.TurnLift : gear.Lift, false);
		}
		Foot & f = Feet[side];
		double left = (1.0 - f.U) * f.Total;
		double const late = Share(gear, 1 - side);
		if (late > 0.62) {
			left = std::min(left, std::max(WALK_LATEST + 0.04 - late, 0.02));		// The other foot is far behind: come down soon.
		}
		double du = (left > 1.0e-6) ? (1.0 - f.U) * std::min(cycles / left, 1.0) : 1.0;
		if (f.Quick && h / WALK_FIRST_MS > du) {
			du = h / WALK_FIRST_MS;		// However slowly the machine goes.
			left = std::min(left, (1.0 - f.U) * WALK_FIRST_MS * pace);
		}
		if (!f.Set) {
			Due(gear, side, std::max(left - cycles, 0.0), f.To[0], f.To[1], f.To[2]);
			Beside(gear, side, f.To);
			f.Set = f.U >= WALK_SETTLED;
		}
		Swing(gear, f, du, h, f.To[0], f.To[1], f.To[2], ground);
	}

	// It has stopped: the feet go to their places at rest, one after the other.
	template<class Ground>
	void Close(WalkGear const & gear, double h, Ground && ground)
	{
		int side = !Feet[0].Down ? 0 : (!Feet[1].Down ? 1 : -1);
		if (side < 0) {
			double const a = Astray(gear, 0);
			double const b = Astray(gear, 1);
			if (std::max(a, b) < 0.8) {
				return;
			}
			side = (a > b) ? 0 : 1;
			Begin_Close(gear, side);
		}
		if (!Feet[side].Timed) Begin_Close(gear, side);
		if (Feet[1 - side].Down && Feet[side].U > WALK_TRAIL_AT && Astray(gear, 1 - side) > WALK_TRAIL * gear.Stride) {
			Begin_Close(gear, 1 - side);
		}
		for (int k = 0; k < 2; ++k) {
			Foot & f = Feet[k];
			if (f.Down) continue;
			if (!f.Timed) Begin_Close(gear, k);
			double x, y, yaw;
			Home(gear, k, x, y, yaw);
			Swing(gear, f, h / std::max(f.Total, 1.0), h, x, y, yaw, ground);
		}
	}

	// An idle animation marks time: the feet rise and come down where they stand.
	void Idle(WalkGear const & gear, double phase, double h)
	{
		for (int k = 0; k < 2; ++k) {
			Foot & f = Feet[k];
			double q = phase + 0.5 * k;
			q -= std::floor(q);
			float path[4];
			gear.Path(gear, float(q), path);
			bool const down = q < gear.Duty;
			f.Since = (down != f.Down) ? 0.0 : f.Since + h;
			if (!Idling) f.Event = true;
			f.Down = down;
			f.Timed = true;
			f.Lift = down ? 0.0 : path[0] * gear.Lift;
		}
		Idling = true;
	}

	void Body(WalkGear const & gear, double cycles, double h, WalkMotion const & motion)
	{
		double const want = Going ? (Turning ? gear.TurnBody : 1.0) : (Idling ? 0.9 : 0.0);
		double const most = h / (want > Weight ? WALK_BODY_IN_MS : WALK_BODY_OUT_MS);
		Weight += std::clamp(want - Weight, -most, most);
		double due;
		if (Idling) {
			due = motion.IdlePhase;
		} else if (Going) {
			bool const back = !Turning && Way < 0.0;
			int const side = !Feet[0].Down ? 0 : (!Feet[1].Down ? 1 : -1);
			if (side >= 0) {
				double const left = (1.0 - Feet[side].U) * Feet[side].Total;
				due = (back ? gear.Duty + left : 1.0 - left) - 0.5 * side;
			} else {
				double const a = Share(gear, 0);
				double const b = Share(gear, 1);
				double const l = back ? gear.Duty - a : a;
				double const r = (back ? gear.Duty - b : b) - 0.5;
				due = l + 0.5 * std::remainder(r - l, 1.0);
			}
			Phase += back ? -cycles : cycles;
		} else {
			return;
		}
		double const share = (Weight < 0.15) ? 1.0 : 1.0 - std::exp(-h / gear.PhaseMs);
		Phase += std::remainder(due - Phase, 1.0) * share;
		Phase -= std::floor(Phase);
	}

	void Pitch(WalkGear const & gear, int side, double h, WalkMotion const & motion)
	{
		Foot & f = Feet[side];
		float path[4] = {};
		if (Going) {
			bool const back = f.Down ? !Turning && Way < 0.0 : f.Back;
			double const q = f.Down ? std::clamp(Share(gear, side), 0.0, gear.Duty - 1.0e-4) : gear.Duty + (1.0 - gear.Duty) * f.U;
			gear.Path(gear, float(!back ? q : (f.Down ? gear.Duty - 1.0e-4 - q : 1.0 - (1.0 - gear.Duty) * f.U)), path);
		} else if (Idling) {
			double q = motion.IdlePhase + 0.5 * side;
			gear.Path(gear, float(q - std::floor(q)), path);
		}
		f.Age += h;
		if (f.Event) {
			f.Event = false;
			// In its gait a foot's pitch runs on where it lifts and lands.
			bool jumps = false;
			for (int k = 0; k < 3; ++k) jumps = jumps || std::fabs(f.Shown[k] - path[k + 1]) > 0.04f;
			f.Age = jumps ? 0.0 : 1.0e6;
			for (int k = 0; k < 3; ++k) f.Was[k] = f.Shown[k];
		}
		float const here = float(std::max(Soft(f.Age / WALK_PITCH_MS), f.Down ? 0.0 : Soft(f.U / 0.6)));
		for (int k = 0; k < 3; ++k) f.Shown[k] = f.Was[k] + (path[k + 1] - f.Was[k]) * here;
	}

	void Carry(double x, double y, double z, double yaw)
	{
		double const turn = yaw - LastYaw;
		double const c = std::cos(turn);
		double const s = std::sin(turn);
		for (Foot & f : Feet) {
			double const rx = f.X - LastX;
			double const ry = f.Y - LastY;
			f.X = x + c * rx - s * ry;
			f.Y = y + s * rx + c * ry;
			f.Z += z - LastZ;
			f.Yaw += turn;
		}
		Keep(x, y, z, yaw);
	}

	void Hang(WalkGear const & gear, double x, double y, double z, double yaw, double ms)
	{
		Carry(x, y, z, yaw);
		Hanging = true;
		At[0] = x;
		At[1] = y;
		At[2] = yaw;
		Cos = std::cos(yaw);
		Sin = std::sin(yaw);
		double const share = 1.0 - std::exp(-ms / 90.0);
		Hung = std::min(Hung + ms / 60.0, 1.0);
		for (int k = 0; k < 2; ++k) {
			Foot & f = Feet[k];
			double rx, ry, turn;
			Out(gear.Rest[k][0], gear.Rest[k][1], gear.Rest[k][2], rx, ry, turn);
			f.X += (rx - f.X) * share;
			f.Y += (ry - f.Y) * share;
			f.Yaw += std::remainder(turn - f.Yaw, 2.0 * PI) * share;
			f.Z += (z - f.Z) * share;
			f.Lift -= f.Lift * share;
			f.Down = true;
			f.Event = false;
			for (float & p : f.Shown) p -= p * float(share);
			for (double & c : f.Climb) c -= c * share;
			for (int n = 0; n < 3; ++n) f.Was[n] = f.Shown[n];
			f.Age = 0.0;
		}
		Weight = std::max(Weight - ms / WALK_BODY_OUT_MS, 0.0);
		Going = Idling = false;
		StopSettleMs = 1.0e6;
		StopSettleAmp = 0.0;
		StopPeakWeight = 0.0;
		SinceMoved = 1.0e6;
	}

	template<class Ground>
	void Seat(WalkGear const & gear, WalkMotion const & motion, double x, double y, double z, double yaw, bool aloft, Ground && ground)
	{
		double const phase = Phase;
		*this = TwoFeet();
		Keep(x, y, z, yaw);
		At[0] = x;
		At[1] = y;
		At[2] = yaw;
		Cos = std::cos(yaw);
		Sin = std::sin(yaw);
		Hanging = aloft;
		double const swept = std::fabs(motion.Turn) * gear.Radius;
		bool const walks = !aloft && motion.Under && std::max(motion.March, swept) > 0.0;
		if (walks) {
			// It comes into the picture on its way: in the middle of its walk.
			Going = true;
			Turning = swept > motion.March;
			Way = ((Turning ? motion.Turn : motion.NextMarch) < 0.0) ? -1.0 : 1.0;
			SinceMoved = 0.0;
			Weight = Turning ? gear.TurnBody : 1.0;
			Phase = phase - std::floor(phase);
		}
		for (int k = 0; k < 2; ++k) {
			Foot & f = Feet[k];
			if (!walks) {
				Out(gear.Rest[k][0], gear.Rest[k][1], gear.Rest[k][2], f.X, f.Y, f.Yaw);
			} else {
				double q = Phase + 0.5 * k;
				q -= std::floor(q);
				if (!Turning && Way < 0.0) {
					q = gear.Duty - q;
					q -= std::floor(q);
				}
				if (q <= gear.Duty) {
					Due(gear, k, -q, f.X, f.Y, f.Yaw);
				} else {
					double tx, ty, tyaw;
					f.Down = false;
					f.Total = 1.0 - gear.Duty;
					f.U = (q - gear.Duty) / f.Total;
					f.Peak = Turning ? gear.TurnLift : gear.Lift;
					f.Since = 100.0;
					f.Back = !Turning && Way < 0.0;
					double const left = 1.0 - q;
					Due(gear, k, left - 1.0, f.X, f.Y, f.Yaw);
					Due(gear, k, left, tx, ty, tyaw);
					double const e = Soft(f.U);
					f.X += (tx - f.X) * e;
					f.Y += (ty - f.Y) * e;
					f.Yaw += (tyaw - f.Yaw) * e;
					float path[4];
					gear.Path(gear, float((!Turning && Way < 0.0) ? 1.0 - f.U * f.Total : q), path);
					f.Lift = path[0] * f.Peak;
					Last = k;
				}
			}
			if (aloft) f.Z = z; else Set_Down(f, ground);
			Pitch(gear, k, 0.0, motion);
		}
	}
};

// A machine that has become a building stands with its feet where the walk left them, less and less (left 1 .. 0).
inline void Settle_Feet(TitanPoseInput & in, WalkGear const & gear, float left)
{
	if (!in.Held) {
		return;
	}
	if (left <= 0.0f) {
		in.Held = false;		// Where the model itself stands them.
		return;
	}
	for (int k = 0; k < 2; ++k) {
		HeldFoot & h = in.Feet[k];
		h.X = float(gear.Rest[k][0]) + left * (h.X - float(gear.Rest[k][0]));
		h.Y = float(gear.Rest[k][1]) + left * (h.Y - float(gear.Rest[k][1]));
		h.Yaw = float(gear.Rest[k][2]) + left * (h.Yaw - float(gear.Rest[k][2]));
		for (float * p : { &h.Ground, &h.Lift, &h.ToeOff, &h.ToeUp, &h.Slap, &h.Climb[0], &h.Climb[1] }) {
			*p *= left;
		}
	}
}

}	// namespace GpuMeshPose
