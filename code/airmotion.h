/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "flightdynamics.h"

#include <algorithm>
#include <cmath>

/*
 * How whatever flies is drawn: its lean, which follows from the way it is drawn to take, the slow swing of one that hovers, and what it does in
 * a fight with another in the air. The simulation has two such craft meet nose to nose in one place and fly off in line behind each other. Here
 * they are drawn up to LEASH beside their true places: they weave across the line between them, break to opposite sides and heights before they
 * meet, keep clear of each other and bank as hard as that takes.
 *
 * Pure presentation, one step a tick (RenderInterp::Capture); nothing of the simulation reads it. Lengths are leptons, x east, y south and z up;
 * headings are radians, 0 north and clockwise, as DirType. Time is real time, so nothing trembles at the fast game speeds.
 */
namespace AirMotion
{

inline constexpr double PI = FlightDynamics::PI;
inline constexpr double CELL = 256.0;

inline constexpr double PUSH_SETTLES = 0.05;	// Seconds: what pushes a craft is averaged over this, for a place is whole leptons,
inline constexpr double PUSH_SHARE = 0.35;		// and at the slow game speeds a tick counts for no more than so much of it.
inline constexpr double LEAN_RATE = 16.0;		// It comes to its lean at this rate a second,
inline constexpr double FIGHT_LEAN_RATE = 11.0;	// and in a fight, where it leans much farther, at this one.
inline constexpr double LEVEL_AT = 10.0;		// It is level this high above where it stands,
inline constexpr double LEANS_FROM = 310.0;		// and free to lean from here on.
inline constexpr double BANK_TICKS = 8.5;		// Bank of a turn, by the ticks its push takes to reach full speed,
inline constexpr double BANK_TICKS_LOADED = 6.0;
inline constexpr double BANK_TICKS_DROPSHIP = 5.0;
inline constexpr double BANK_TICKS_JET = 10.0;
inline constexpr double FIGHT_BANK = 0.50;		// and in a fight by the seconds.
inline constexpr double FIGHT_NOD = 0.20;
inline constexpr double FIGHT_ROLL_MOST = 0.95;
inline constexpr double FIGHT_PITCH_MOST = 0.60;

inline constexpr double BOB = 1.5;				// Pixels a hovering craft rises and sinks,
inline constexpr double BOB_SECONDS = 2.6;		// in this time.
inline constexpr double SWINGS_BELOW = 0.30;	// Slower than this share of its speed it swings as well.

inline constexpr double JOINS = 0.5;			// Seconds until it flies its own way in a fight,
inline constexpr double LEAVES = 0.9;			// and until it is back at its true place after it,
inline constexpr double LEAVES_SHOT = 0.45;		// or when it was shot down.
inline constexpr double LOW = 320.0;			// Below this height it comes nearer to its true place, to touch the ground there.
inline constexpr double CIRCLE = 1.2 * CELL;	// It circles about its true place this far from it,
inline constexpr double CIRCLE_UP = 70.0;		// rising and sinking so much,
inline constexpr double CIRCLE_SPEED = 0.7;		// at this share of its speed,
inline constexpr double CIRCLE_RATE = 4.2;		// but no quicker than this, radians a second.
inline constexpr double BREAK = 1.1 * CELL;		// Near its opponent it is this far to its own side of the line to it,
inline constexpr double BREAK_UP = 85.0;		// one of them above, the other below,
inline constexpr double BREAK_FROM = 3.0 * CELL;	// from this distance on,
inline constexpr double BREAK_AT = 1.2 * CELL;	// all of it here, and there they circle each other.
inline constexpr double JET_BREAK = 1.25 * CELL;	// Fixed-wing break-away lateral clearance,
inline constexpr double JET_BREAK_FROM = 8.0 * CELL;	// starting far enough out for high-speed head-on passes,
inline constexpr double JET_BREAK_AT = 2.5 * CELL;	// reaching full clearance before crossing,
inline constexpr double JET_FOLLOW = 11.0;		// minimum settling rate a second for fixed-wing separation offsets.
inline constexpr double HARD = 2.6;				// The hardest it is pushed, by its speed a second,
inline constexpr double BEHIND = 2.2 * CELL;	// or as hard as leaves it no farther behind when the simulation has it dash off at once.
inline constexpr double FOLLOWS = 4.5;			// It keeps to that course at this rate a second.
inline constexpr double LEASH = 2.4 * CELL;		// Farther from its true place it is pushed harder and harder.
inline constexpr double LEASH_END = 3.0 * CELL;
inline constexpr double FASTEST = 1.25;			// It never flies faster than so many times its speed.
inline constexpr double APART = 2.4 * CELL;		// Two that are drawn nearer to each other than this keep away from each other:
inline constexpr double CROWD = 1.4 * CELL;		// each makes for a point this far off its course, were they in one place,
inline constexpr double CROWD_HARD = 2.5;		// and is pushed there so much harder.
inline constexpr double NOSE_RATE = 9.0;		// Its nose comes round at this rate a second
inline constexpr double NOSE_AHEAD = 1.2;		// as if it had no more than this left, radians.
inline constexpr double ASTERN = 1.4;			// At speed its nose, on its opponent, is no farther off its way than this: none flies off tail first.
inline constexpr double DODGE_SECONDS = 0.7;	// For so long it flies wilder after a hit.


enum class Craft : unsigned char { Copter, Jet, Dropship, Harvester, Trooper };

struct Gear
{
	Craft Kind = Craft::Copter;
	double Speed = 1.0;			// Leptons a tick, at most,
	double Pitch = 0.0;			// and its nose is this far down then, radians.
	bool Loaded = false;
};

// One tick, as the simulation has it.
struct Moment
{
	double Seconds = 1.0 / 15.0;	// How long it takes.
	double X = 0.0, Y = 0.0, Z = 0.0;
	double Nose = 0.0;				// Heading of the body.
	double Height = 0.0;			// Above the height it stands at.
	double Gust = 0.0;				// Of a storm, 0 to 1.
	bool Falls = false;				// Shot down.

	double Fight = 0.0;				// In a dogfight: how freely it flies, 1 at most. The rest counts only then.
	double FoeX = 0.0, FoeY = 0.0, FoeZ = 0.0;				// Its opponent's true place,
	double FoeAsideX = 0.0, FoeAsideY = 0.0;				// where that one was drawn beside it,
	double FoeSpeed = 1.0;									// the most it flies
	double FoePhase = 0.0;									// and where it is in its circle.
	double CrowdX = 0.0, CrowdY = 0.0;						// Sum of Keep_Apart over the others.
	int Side = 1;					// Both of a pair have the same: each breaks to its own right (1) or left (-1), which are opposite sides, and circles that way.
	int Above = 1;					// One of a pair has 1, the other -1.
	bool IsPair = false;			// Its opponent fights it as well.
	bool Hunts = false;				// It is after that opponent: its nose stays on it. One that only gets away looks where it flies.
	bool IsHit = false;				// It lost strength in this tick.
};


// 0 below 0, 1 above 1, and no kink at either.
inline double Smooth(double share)
{
	double const s = std::clamp(share, 0.0, 1.0);
	return(s * s * (3.0 - 2.0 * s));
}

inline double Wrap(double angle)
{
	return(std::remainder(angle, 2.0 * PI));
}

// Comes to the goal at a rate a second, with no jolt and never past it.
inline void Settle(double & at, double & rate, double goal, double per_second, double seconds)
{
	double const off = at - goal;
	double const run = rate + per_second * off;
	double const left = std::exp(-per_second * seconds);
	at = goal + (off + run * seconds) * left;
	rate = (rate - per_second * run * seconds) * left;
}

// Heading of a way.
inline double Bearing(double x, double y)
{
	return(std::atan2(x, -y));
}

// What a craft at (dx, dy) from another is pushed away from it with, 0 to 1 long. Two in the very same place part along the line their numbers give.
inline void Keep_Apart(double dx, double dy, int id, int other, double & x, double & y)
{
	double const far_off = std::hypot(dx, dy);
	if (far_off >= APART) {
		return;
	}
	double const push = 1.0 - far_off / APART;
	if (far_off > 1.0) {
		x += push * dx / far_off;
		y += push * dy / far_off;
	} else {
		double const line = double((std::min(id, other) * 73 + std::max(id, other) * 31) & 255) * (PI / 128.0);
		double const way = (id < other) ? -push : push;
		x += way * std::sin(line);
		y += way * std::cos(line);
	}
}


struct Flight
{
	// How it is drawn after the last tick.
	double AsideX = 0.0, AsideY = 0.0, AsideZ = 0.0;	// So far from its true place,
	double Veer = 0.0;									// its nose so much farther round,
	double Pitch = 0.0, PitchRate = 0.0;				// nose down, with the rate a second,
	double Roll = 0.0, RollRate = 0.0;					// right side down,
	double Bob = 0.0;									// and so many pixels lower.
	double Phase = 0.0;									// Of its circle.

	bool Has_Flown(void) const { return(Flies); }
	bool Is_Aside(void) const { return(Share > 0.0 || std::hypot(AsideX, AsideY) > 0.5 || std::fabs(AsideZ) > 0.5); }
	void Reset(void) { *this = Flight(); }

	// One tick. The seed tells one craft from the next.
	void Tick(Gear const & gear, Moment const & now, int seed)
	{
		double const seconds = std::clamp(now.Seconds, 0.002, 0.25);
		bool const first = !Flies;
		if (first) {
			Flies = true;
			TrueX = now.X;
			TrueY = now.Y;
			LastX = now.X;
			LastY = now.Y;
			LastZ = now.Z;
			Phase = double((seed * 97) & 255) * (PI / 128.0);
			Clock = double((seed * 61) & 255) * 0.1;
		}
		Clock += seconds;
		Dodge *= std::exp(-seconds / DODGE_SECONDS);
		if (now.IsHit) {
			Dodge = 1.0;
		}
		if (gear.Kind == Craft::Jet) {
			Fly_Jet(gear, now, seconds, first);
		} else {
			Fly(gear, now, seconds);
		}
		Lean(gear, now, seconds, seed);
		TrueX = now.X;
		TrueY = now.Y;
	}

private:
	bool Flies = false;
	double Clock = 0.0;
	double TrueX = 0.0, TrueY = 0.0;		// Its true place after the last tick,
	double LastX = 0.0, LastY = 0.0, LastZ = 0.0;	// and where it was drawn.
	double WayX = 0.0, WayY = 0.0;			// The way it was drawn to take in that tick, averaged.
	double Level = 0.0, LevelRate = 0.0;	// The lean it settles to and out of, without the swing.
	double Bank = 0.0, BankRate = 0.0;
	double SwingPitch = 0.0, SwingRoll = 0.0;
	double Hovers = 0.0;

	// In a fight.
	double Share = 0.0;						// Of the way it flies by itself, 0 to 1.
	double Freely = 0.0;					// Moment::Fight, also while it leaves.
	double Hand = 1.0, High = 1.0;			// Moment::Side and Above.
	double OwnX = 0.0, OwnY = 0.0, OwnZ = 0.0;		// Where it flies, and its speed, leptons a second.
	double SpeedX = 0.0, SpeedY = 0.0, SpeedZ = 0.0;
	double CourseX = 0.0, CourseY = 0.0;	// The point it keeps to, and that one's speed.
	double CourseSpeedX = 0.0, CourseSpeedY = 0.0;
	double Line = 0.0;						// Bearing of its opponent, which it follows only so fast.
	double Near = 0.0;						// 1 where it is to break away.
	double Nose = 0.0, NoseRate = 0.0;
	double FullVeer = 0.0;
	double Off = 1.0;						// To which side of its way its opponent is.
	double Dodge = 0.0;

	// Fixed-wing presentation state: separation offset and drawn-path nose alignment.
	double JetOffX = 0.0, JetOffY = 0.0, JetOffZ = 0.0;
	double JetOffVx = 0.0, JetOffVy = 0.0, JetOffVz = 0.0;
	double PathX = 0.0, PathY = 0.0;
	double JetVeer = 0.0;
	bool HasPath = false;

	void Fly_Jet(Gear const & gear, Moment const & now, double seconds, bool first)
	{
		double const speed = std::max(gear.Speed, 1.0);
		double const full = speed / seconds;
		double const crowd = std::hypot(now.CrowdX, now.CrowdY);
		bool const active = (now.Fight > 0.0 || crowd > 1.0e-4) && !now.Falls;
		double const env = Smooth(now.Height / LOW);

		if (!active && Share <= 0.0 && std::hypot(JetOffX, JetOffY) < 0.25 && std::fabs(JetOffZ) < 0.25) {
			JetOffX = JetOffY = JetOffZ = 0.0;
			JetOffVx = JetOffVy = JetOffVz = 0.0;
			AsideX = AsideY = AsideZ = 0.0;
		} else {
			bool const begins = Share <= 0.0 && std::hypot(JetOffX, JetOffY) < 0.25;
			double const foe_x = now.FoeX - now.X;
			double const foe_y = now.FoeY - now.Y;
			double const apart = std::hypot(foe_x, foe_y);
			if (begins) {
				Line = (now.Fight > 0.0 && apart > 1.0) ? Bearing(foe_x, foe_y) : now.Nose;
				Near = 0.0;
			}
			double const join_dt = std::min(0.30, 8.0 * seconds);
			Share = std::clamp(Share + (active ? seconds / join_dt : -seconds / (now.Falls ? LEAVES_SHOT : LEAVES)), 0.0, 1.0);
			if (active) {
				Hand = (now.Side < 0) ? -1.0 : 1.0;
				High = (now.Above < 0) ? -1.0 : 1.0;
			}

			double goal_x = 0.0, goal_y = 0.0, goal_z = 0.0;
			if (active && now.Fight > 0.0) {
				Freely = now.Fight;
				Near = 1.0 - Smooth((apart - JET_BREAK_AT) / (JET_BREAK_FROM - JET_BREAK_AT));
				if (apart > 1.0) {
					double const freeze = 1.0 - Smooth((apart - 0.8 * CELL) / (1.5 * CELL));
					double const most = 3.0 + 5.0 * Smooth((apart - CELL) / (2.0 * CELL));
					double const turn = Wrap(Bearing(foe_x, foe_y) - Line) * (1.0 - std::exp(-10.0 * seconds));
					Line = Wrap(Line + std::clamp(turn, -most * seconds, most * seconds) * (1.0 - 0.85 * freeze));
				}
				double const across = Freely * Hand * JET_BREAK * Near;
				goal_x += across * std::cos(Line);
				goal_y += across * std::sin(Line);
				goal_z += Freely * High * BREAK_UP * Near;
			}
			if (active && crowd > 1.0e-4) {
				goal_x += (1.8 * CELL) * now.CrowdX;
				goal_y += (1.8 * CELL) * now.CrowdY;
				if (now.Fight <= 0.0) {
					goal_z += High * 65.0 * std::min(1.0, crowd);
				}
			}
			double const goal_mag = std::hypot(goal_x, goal_y);
			if (goal_mag > LEASH) {
				goal_x *= LEASH / goal_mag;
				goal_y *= LEASH / goal_mag;
			}
			double const join_env = Smooth(Share);
			goal_x *= join_env;
			goal_y *= join_env;
			goal_z *= join_env;

			double const prev_ox = JetOffX;
			double const prev_oy = JetOffY;
			double const base_rate = std::clamp(0.45 / seconds, JET_FOLLOW, 28.0);
			double const rate = now.Falls ? (JET_FOLLOW * 0.65) : base_rate;
			Settle(JetOffX, JetOffVx, goal_x, rate, seconds);
			Settle(JetOffY, JetOffVy, goal_y, rate, seconds);
			Settle(JetOffZ, JetOffVz, goal_z, rate * 0.75, seconds);
			double const dox = JetOffX - prev_ox;
			double const doy = JetOffY - prev_oy;
			double const dmag = std::hypot(dox, doy);
			double const max_step = 0.65 * speed;
			if (dmag > max_step) {
				JetOffX = prev_ox + dox * (max_step / dmag);
				JetOffY = prev_oy + doy * (max_step / dmag);
				JetOffVx = (JetOffX - prev_ox) / seconds;
				JetOffVy = (JetOffY - prev_oy) / seconds;
			}
			double const vmag = std::hypot(JetOffVx, JetOffVy);
			if (vmag > 0.75 * full) {
				JetOffVx *= 0.75 * full / vmag;
				JetOffVy *= 0.75 * full / vmag;
			}
			double const omag = std::hypot(JetOffX, JetOffY);
			if (omag > LEASH_END) {
				JetOffX *= LEASH_END / omag;
				JetOffY *= LEASH_END / omag;
			}
			AsideX = env * JetOffX;
			AsideY = env * JetOffY;
			AsideZ = env * JetOffZ;
		}

		// Align the drawn nose to the actual drawn flight path so steady turns do not crab sideways.
		if (!first) {
			double const dx = (now.X + AsideX) - LastX;
			double const dy = (now.Y + AsideY) - LastY;
			double const step = std::hypot(dx, dy);
			if (!now.Falls && step >= 2.0) {
				if (!HasPath) {
					PathX = dx;
					PathY = dy;
					HasPath = true;
				} else {
					PathX += (dx - PathX) * 0.72;
					PathY += (dy - PathY) * 0.72;
				}
			}
			double const path_speed = std::hypot(PathX, PathY);
			double const align = now.Falls ? 0.0
				: Smooth((path_speed / speed - 0.25) / 0.30) * Smooth((now.Height - LEVEL_AT) / 140.0);
			if (HasPath && path_speed > 1.0 && align > 0.0) {
				double const slip = std::clamp(Wrap(Bearing(PathX, PathY) - now.Nose), -1.2, 1.2);
				double const goal_veer = align * slip;
				double const track_k = std::max(1.0 - std::exp(-24.0 * seconds), 0.55);
				JetVeer = Wrap(JetVeer + Wrap(goal_veer - JetVeer) * track_k);
			} else {
				double const decay_k = std::max(1.0 - std::exp(-14.0 * seconds), 0.25);
				JetVeer *= (1.0 - decay_k);
			}
		} else {
			JetVeer = 0.0;
		}
		Veer = JetVeer;
	}

	void Fly(Gear const & gear, Moment const & now, double seconds)
	{
		bool const fights = now.Fight > 0.0 && !now.Falls;
		if (!fights && Share <= 0.0) {
			AsideX = AsideY = AsideZ = Veer = 0.0;
			return;
		}
		double const full = std::max(gear.Speed, 1.0) / seconds;
		double const x_speed = (now.X - TrueX) / seconds;
		double const y_speed = (now.Y - TrueY) / seconds;
		double const foe_x = now.FoeX - now.X;
		double const foe_y = now.FoeY - now.Y;
		double const apart = std::hypot(foe_x, foe_y);
		bool const begins = Share <= 0.0;
		if (begins) {
			OwnX = now.X;
			OwnY = now.Y;
			OwnZ = SpeedZ = 0.0;
			SpeedX = x_speed;
			SpeedY = y_speed;
			Nose = now.Nose;
			NoseRate = FullVeer = 0.0;
			Line = (apart > 1.0) ? Bearing(foe_x, foe_y) : now.Nose;
			Near = 0.0;
		}
		Share = std::clamp(Share + (fights ? seconds / JOINS : -seconds / (now.Falls ? LEAVES_SHOT : LEAVES)), 0.0, 1.0);
		double const pace = 0.5 * full * (1.0 + (now.IsPair ? std::max(now.FoeSpeed, 1.0) / std::max(gear.Speed, 1.0) : 1.0));
		double const turns = std::min(CIRCLE_SPEED * pace / CIRCLE, CIRCLE_RATE) * (1.0 + 0.6 * Dodge) * seconds;
		if (fights) {
			Freely = now.Fight;
			Hand = (now.Side < 0) ? -1.0 : 1.0;
			High = (now.Above < 0) ? -1.0 : 1.0;
			Near = 1.0 - Smooth((apart - BREAK_AT) / (BREAK_FROM - BREAK_AT));
			if (apart > 1.0) {
				// As they pass each other the line between them turns about in a moment; it comes round no faster than they can.
				double const most = 1.8 + 3.2 * Smooth((apart - CELL) / (2.0 * CELL));
				double const turn = Wrap(Bearing(foe_x, foe_y) - Line) * (1.0 - std::exp(-6.0 * seconds));
				Line += std::clamp(turn, -most * seconds, most * seconds) * (1.0 - 0.8 * Near);
			}
			Line = Wrap(Line + Hand * Near * turns);
		}

		// Both of a pair are at the same point of their circles, each to its own side of the line, so they are never on the same one.
		Phase += turns;
		if (fights && now.IsPair) {
			Phase += 0.5 * Wrap(now.FoePhase - Phase) * (1.0 - std::exp(-seconds / 0.4));
		}
		Phase = Wrap(Phase);

		double const circles = 1.0 - Near;
		double const across = Freely * Hand * (CIRCLE * std::sin(Phase) * circles + BREAK * Near);
		double const along = Freely * CIRCLE * std::cos(Phase) * circles;
		double const up = Freely * High * (CIRCLE_UP * std::cos(Phase) * circles + BREAK_UP * Near);
		double const goal_x = now.X + across * std::cos(Line) + along * std::sin(Line) + CROWD * now.CrowdX;
		double const goal_y = now.Y + across * std::sin(Line) - along * std::cos(Line) + CROWD * now.CrowdY;
		if (begins) {
			CourseX = now.X;
			CourseY = now.Y;
			CourseSpeedX = x_speed;
			CourseSpeedY = y_speed;
		}
		double const settles = 1.0 - std::exp(-seconds / 0.06);
		CourseSpeedX += ((goal_x - CourseX) / seconds - CourseSpeedX) * settles;
		CourseSpeedY += ((goal_y - CourseY) / seconds - CourseSpeedY) * settles;

		double const hardest = full * std::max(HARD, full / (2.0 * BEHIND));
		int const steps = std::max(1, int(std::ceil(seconds / 0.02)));
		double const step = seconds / steps;
		for (int i = 1; i <= steps; i++) {
			double const share = double(i) / steps;
			double const at_x = CourseX + (goal_x - CourseX) * share;
			double const at_y = CourseY + (goal_y - CourseY) * share;
			double push_x = FOLLOWS * FOLLOWS * (at_x - OwnX) + 2.0 * FOLLOWS * (CourseSpeedX - SpeedX);
			double push_y = FOLLOWS * FOLLOWS * (at_y - OwnY) + 2.0 * FOLLOWS * (CourseSpeedY - SpeedY);
			double const beside = std::hypot(OwnX - (TrueX + (now.X - TrueX) * share), OwnY - (TrueY + (now.Y - TrueY) * share));
			double const most = hardest * (1.0 + 0.4 * Dodge + 3.0 * Smooth((beside - 0.8 * LEASH) / (0.6 * LEASH)));
			double const push = std::hypot(push_x, push_y);
			if (push > most) {
				push_x *= most / push;
				push_y *= most / push;
			}
			SpeedX += (push_x + CROWD_HARD * hardest * now.CrowdX) * step;
			SpeedY += (push_y + CROWD_HARD * hardest * now.CrowdY) * step;
			double const flies = std::hypot(SpeedX, SpeedY);
			if (flies > FASTEST * full) {
				SpeedX *= FASTEST * full / flies;
				SpeedY *= FASTEST * full / flies;
			}
			OwnX += SpeedX * step;
			OwnY += SpeedY * step;
		}
		CourseX = goal_x;
		CourseY = goal_y;
		double const beside = std::hypot(OwnX - now.X, OwnY - now.Y);
		if (beside > LEASH_END) {
			double const out_x = (OwnX - now.X) / beside;
			double const out_y = (OwnY - now.Y) / beside;
			double const runs = std::max(0.0, (SpeedX - x_speed) * out_x + (SpeedY - y_speed) * out_y);
			SpeedX -= runs * out_x;
			SpeedY -= runs * out_y;
			OwnX = now.X + out_x * LEASH_END;
			OwnY = now.Y + out_y * LEASH_END;
		}
		Settle(OwnZ, SpeedZ, up, FOLLOWS, seconds);

		double const flies = std::hypot(SpeedX, SpeedY) / full;
		double const way = Bearing(SpeedX, SpeedY);
		double goal = now.Nose;
		if (fights && now.Hunts) {
			double const off = Wrap(Bearing(now.FoeX + now.FoeAsideX - OwnX, now.FoeY + now.FoeAsideY - OwnY) - way);
			if (std::fabs(off) < 2.6) {
				Off = (off < 0.0) ? -1.0 : 1.0;
			}
			goal = way + Off * std::min((off * Off < 0.0) ? PI : std::fabs(off), PI + (ASTERN - PI) * Smooth((flies - 0.65) / 0.35));
		} else {
			goal += Wrap(way - now.Nose) * Smooth((flies - 0.15) / 0.30);
		}
		Settle(Nose, NoseRate, Nose + std::clamp(Wrap(goal - Nose), -NOSE_AHEAD, NOSE_AHEAD), NOSE_RATE, seconds);
		Nose = Wrap(Nose);

		double const own = Smooth(Share) * Smooth(now.Height / LOW);
		AsideX = own * (OwnX - now.X);
		AsideY = own * (OwnY - now.Y);
		AsideZ = own * OwnZ;
		// Scaled down it may not jump from one way round to the other.
		double const off = Wrap(Nose - now.Nose);
		FullVeer = (own > 0.999) ? off : FullVeer + Wrap(off - FullVeer);
		Veer = own * FullVeer;
	}

	void Lean(Gear const & gear, Moment const & now, double seconds, int seed)
	{
		double const speed = std::max(gear.Speed, 1.0);
		double const x = now.X + AsideX;
		double const y = now.Y + AsideY;
		double const z = now.Z + AsideZ;
		double const settles = 1.0 - std::exp(-std::min(seconds / PUSH_SETTLES, PUSH_SHARE));
		double const push_x = (x - LastX - WayX) * settles;		// Leptons a tick, in a tick.
		double const push_y = (y - LastY - WayY) * settles;
		double const climb = z - LastZ;
		WayX += push_x;
		WayY += push_y;
		LastX = x;
		LastY = y;
		LastZ = z;
		if (now.Falls) {
			PitchRate = RollRate = LevelRate = BankRate = 0.0;		// Its fall begins with the lean it has (CollapseFX::Update_Aircraft_Crash).
			return;
		}

		double const nose = now.Nose + Veer;
		double const ahead_x = std::sin(nose);
		double const ahead_y = -std::cos(nose);
		double const ahead = WayX * ahead_x + WayY * ahead_y;
		double const right = WayY * ahead_x - WayX * ahead_y;
		double const push = push_x * ahead_x + push_y * ahead_y;
		double const push_right = push_y * ahead_x - push_x * ahead_y;

		FlightDynamics::AttitudeInput in{};
		in.Kind = (gear.Kind == Craft::Jet) ? FlightDynamics::CraftKind::HTOL
			: (gear.Kind == Craft::Dropship) ? FlightDynamics::CraftKind::Dropship : FlightDynamics::CraftKind::VTOL;
		in.IsLoaded = gear.Loaded;
		in.FwdSpeedLep = ahead;
		in.LatSpeedLep = right;
		in.VertSpeedLep = climb * Smooth(std::fabs(ahead) / (0.5 * speed));		// Rising or sinking on the spot is no dive.
		in.FwdAccelLep = std::clamp(push, -6.0, 6.0);
		in.MaxSpeedLep = speed;
		in.TypePitchRad = float(gear.Pitch);
		in.WindGust01 = float(now.Gust);
		in.PhaseSec = Clock;
		FlightDynamics::AttitudeResult const goal = FlightDynamics::Compute_Target_Attitude(in);
		double pitch = goal.PitchRad;
		double roll = goal.RollRad;
		double const gust_roll = (gear.Kind == Craft::Dropship) ? 0.0 : std::sin(Clock * 3.9 + 1.1) * 0.040 * std::clamp(now.Gust, 0.0, 1.0);
		if (gear.Kind == Craft::Jet) {
			roll = std::clamp(std::atan(push_right / speed * BANK_TICKS_JET), -0.72, 0.72) + gust_roll;
		} else {
			double const ticks = (gear.Kind == Craft::Dropship) ? BANK_TICKS_DROPSHIP
				: (gear.Loaded || gear.Kind == Craft::Harvester) ? BANK_TICKS_LOADED : BANK_TICKS;
			double const most = (gear.Kind == Craft::Copter) ? (gear.Loaded ? 0.32 : 0.48) : 0.24;
			roll = std::clamp(std::atan(push_right / speed * ticks) + right / speed * 0.22, -most, most) + gust_roll;
			if (gear.Kind == Craft::Trooper) {
				pitch = std::clamp(pitch, -0.20, 0.26);
			}
		}

		double const fight = Smooth(Share) * std::min(1.0, 0.4 + Freely * 0.6);
		if (fight > 0.0 && gear.Kind != Craft::Jet) {
			double const per_second = 1.0 / (speed * seconds);
			double const hard_roll = std::clamp(std::atan(push_right * per_second * FIGHT_BANK) + right / speed * 0.15, -FIGHT_ROLL_MOST, FIGHT_ROLL_MOST);
			double const hard_pitch = std::clamp(gear.Pitch * 0.6 * std::clamp(ahead / speed, -0.6, 1.2) + push * per_second * FIGHT_NOD,
				-0.8 * FIGHT_PITCH_MOST, FIGHT_PITCH_MOST);
			roll += (hard_roll - roll) * fight;
			pitch += (hard_pitch - pitch) * fight;
		}

		double const free = std::clamp((now.Height - LEVEL_AT) / (LEANS_FROM - LEVEL_AT), 0.0, 1.0);
		double const rate = LEAN_RATE + (FIGHT_LEAN_RATE - LEAN_RATE) * Smooth(Share);
		Settle(Level, LevelRate, pitch * free, rate, seconds);
		Settle(Bank, BankRate, roll * free, rate, seconds);

		// What hovers is never quite still.
		Hovers += (1.0 - Smooth(std::hypot(WayX, WayY) / (SWINGS_BELOW * speed)) - Hovers) * (1.0 - std::exp(-seconds / 0.3));
		double const aloft = (gear.Kind == Craft::Dropship) ? 0.0 : Smooth(now.Height / 150.0);
		double const swings = aloft * Hovers * ((gear.Kind == Craft::Jet) ? 0.0 : 1.0);
		double const swing_pitch = swings * (0.022 * std::sin(2.0 * PI * Clock / 3.7) + 0.010 * std::sin(2.0 * PI * Clock / 2.1));
		double const swing_roll = swings * (0.034 * std::sin(2.0 * PI * Clock / 3.1 + 1.0) + 0.012 * std::sin(2.0 * PI * Clock / 1.9 + 2.0));
		Pitch = Level + swing_pitch;
		PitchRate = LevelRate + (swing_pitch - SwingPitch) / seconds;
		Roll = Bank + swing_roll;
		RollRate = BankRate + (swing_roll - SwingRoll) / seconds;
		SwingPitch = swing_pitch;
		SwingRoll = swing_roll;
		Bob = aloft * BOB * std::sin(2.0 * PI * Clock / BOB_SECONDS + double(seed & 7));
	}
};

}
