/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>

/*
 * How a vehicle on tracks or wheels is drawn that the simulation turns on the spot before it drives off (drive.h). A machine does not spin
 * like a plate: it rolls round in a curve, the inner track standing or the front wheels hard over, from the first tick on, and is under way
 * when the simulation lets it go. What it has gained and what it stands beside its path is then driven out over the next cells.
 *
 * Pure presentation, one step a tick (RenderInterp::Capture); nothing of the simulation reads it. Lengths are leptons, x east and y south;
 * headings are radians, 0 north and clockwise, as DirType. Everything is counted in ticks, so the way driven is the same at every speed.
 */
namespace DriveTurn
{

inline constexpr double PI = 3.14159265358979323846;
inline constexpr double FARTHEST_BESIDE = 150.0;	// The curve is drawn tighter than leave it farther than this beside its path,
inline constexpr double FARTHEST = 200.0;			// or this far from its true place.
inline constexpr double TIGHTER = 0.1;				// Without room it is tried again so much tighter,
inline constexpr double TIGHTEST = 0.25;			// and below this it turns on the spot after all.
inline constexpr double COMES_ROUND = 0.60;			// Its hull comes round at this share of the simulation's rate, for it is still turning as it drives off,
inline constexpr double COMES_ABOUT = 0.78;			// and at this one when it turns about.
inline constexpr double BEHIND_FROM = 0.95;			// So far behind the simulation's heading, radians, it comes round faster,
inline constexpr double BEHIND_MOST = 1.45;			// and from here on as fast: one order after the other leaves it no farther behind.
inline constexpr double RUN_OUT = 0.35;				// Share of the speed it came with that it loses in a tick as it goes into the turn.
inline constexpr double AIM_AHEAD = 215.0;			// Beside its path it steers for a point on it this far ahead,
inline constexpr double VEER_MOST = 0.36;			// but never farther off it than this, radians.
inline constexpr double STEER_SHARE = 0.30;			// Share of the way to that heading it comes round in a tick,
inline constexpr double STEER_MOST = 0.11;			// and the most, radians.
inline constexpr double GIVE_BACK = 0.055;			// Share of what it is ahead that it loses in a tick by going slower,
inline constexpr double SLOWEST = 0.72;				// never below this share of the simulation's speed.
inline constexpr double CHANGE_MOST = 1.6;			// Its speed changes by no more than this in a tick.
inline constexpr double LEAD_FROM = 110.0;			// It comes out of the turn as fast as it went round and waits for no one,
inline constexpr double LEAD_MOST = 230.0;			// until it is this far ahead, less and less from the first of the two on,
inline constexpr double LEAD_FADES = 0.93;			// and it keeps this share of that speed from tick to tick: the simulation gets up to its own.
inline constexpr int WAIT_TICKS = 3;				// The simulation may stand this long between the turn and the drive.
inline constexpr int HELD_UP_TICKS = 20;			// One that waits longer to go on is held up.
inline constexpr double REST_OFF = 34.0;			// It may come to rest this far from its true place. The rest of the way it is brought there:
inline constexpr double REST_PULL = 0.12;			// a share in a tick,
inline constexpr double REST_ROLL = 3.0;			// rolling along its heading no more than this,
inline constexpr double REST_CREEP = 1.0;			// and across it, where a machine cannot go, too slowly to be seen as a slide.
inline constexpr double HELD_PULL = 0.20;			// Something else takes hold of it: this share.
inline constexpr double DONE = 2.0;					// Closer than this it is where the simulation has it.

// The undercarriage.
struct Gear
{
	double Radius = 0.0;	// It rolls round a curve of this radius.
	double Axle = 0.0;		// This far behind its middle lies the axle that cannot slide sideways.
};

// How far the middle of a vehicle comes that rolls round from one heading by so much, forward (way 1) or backward (-1), on a curve this share as wide.
inline void Way_Round(Gear const & gear, double tight, double from, double turned, double way, double & x, double & y)
{
	double const radius = gear.Radius * tight * ((turned < 0.0) ? -way : way);
	double const axle = gear.Axle * tight;
	double const to = from + turned;
	x = radius * (std::cos(from) - std::cos(to)) + axle * (std::sin(to) - std::sin(from));
	y = radius * (std::sin(from) - std::sin(to)) - axle * (std::cos(to) - std::cos(from));
}

// The curve a turn asks for as it begins.
struct Round
{
	double X = 0.0, Y = 0.0;		// Where it is drawn, from where the simulation has it,
	double From = 0.0;				// and which way it heads there.
	double Turned = 0.0;			// It has to come round this far,
	double Way = 1.0;				// forward 1 or backward -1,
	double Widest = 0.0;			// on this share of its full curve at the most,
	double Share = 1.0;				// at this share of the simulation's rate.
};

// So wide a curve leaves it near enough to its true place.
inline bool Stays_Near(Gear const & gear, Round const & round, double tight)
{
	double x, y;
	Way_Round(gear, tight, round.From, round.Turned, round.Way, x, y);
	return std::hypot(round.X + x, round.Y + y) <= FARTHEST;
}

struct Rolling
{
	double X = 0.0, Y = 0.0;		// Where it is drawn, from where the simulation has it.
	double Veer = 0.0;				// And how much farther round.
	double Pace = 0.0;				// What it is drawn to roll in a tick, backward negative.
	double Run = 0.0;				// What is left of the speed it came into the turn with.
	double Hold = 0.0;				// How fast it goes round, and came out of it.
	double Tight = 0.0;				// Of the turn it is in: how much of the curve there is room for,
	double Rate = 0.0;				// and how far the hull comes round in a tick at the most, radians,
	double Share = 0.0;				// which is this much of the simulation's.
	double Goal = 0.0;				// The heading it ends at,
	double EndX = 0.0, EndY = 0.0;	// and where it will leave it, from where the simulation has it.
	int Waits = 0;
	bool Turns = false;
	bool On = false;

	void Reset(void) { *this = Rolling(); }

	// Where it is drawn, or will be at the end of the turn it is in: what another must keep clear of.
	void Goes_To(double & x, double & y) const
	{
		x = Turns ? EndX : X;
		y = Turns ? EndY : Y;
	}

	// Whether that tick (see below) begins a turn, or another order has changed where the one it is in ends; and the curve it asks for.
	bool Begins(Gear const & gear, double before, double now, bool rolls, bool back, double whole, Round & round) const
	{
		if (!rolls || std::fabs(std::remainder(now - before, 2.0 * PI)) <= 1.0e-6
			|| (Turns && std::fabs(std::remainder(before + whole - Goal, 2.0 * PI)) <= 1.0e-3)) {
			return false;
		}
		round.X = X;
		round.Y = Y;
		round.From = before + Veer;
		round.Turned = whole - Veer;
		round.Way = back ? -1.0 : 1.0;
		double const beside = gear.Radius * (1.0 - std::cos(std::min(std::fabs(round.Turned), PI)));
		round.Widest = std::min(1.0, FARTHEST_BESIDE / std::max(beside, 1.0));
		round.Share = COMES_ROUND + (COMES_ABOUT - COMES_ROUND) * std::clamp(std::fabs(whole) / (0.5 * PI) - 1.0, 0.0, 1.0);
		return true;
	}

	/*
	 * One tick: the simulation has moved it by (dx, dy), its heading was before and is now. rolls: it is being turned on the spot, by whole
	 * in all, to drive off; back: to back off. moving: it is under way or about to be. room(x, y, tight, from, turned, way) is asked as a
	 * turn begins, and again when another order changes where it ends, whether that curve is free (Way_Round) from where it is drawn.
	 */
	template<class Room>
	void Tick(Gear const & gear, double dx, double dy, double before, double now, bool rolls, bool back, bool moving, double whole, Room && room)
	{
		double const turned = std::remainder(now - before, 2.0 * PI);
		double const way = back ? -1.0 : 1.0;
		double const went = (dx * std::sin(now) - dy * std::cos(now)) * way;
		if (rolls && std::fabs(turned) > 1.0e-6) {
			Round asks;
			if (Begins(gear, before, now, rolls, back, whole, asks)) {
				bool const from_rest = !Turns;
				Turns = true;
				On = true;
				Goal = before + whole;
				Rate = 0.0;
				Tight = Room_For(gear, asks, room);
				Share = asks.Share;
				if (from_rest) {
					Hold = 0.0;
					Run = (Tight > 0.0) ? std::max(Pace * way, 0.0) : 0.0;
				}
			}
			if (std::hypot(X, Y) > FARTHEST + 30.0) {
				Tight = 0.0;
			}
			// The last tick of a turn is a part of one: it does not slow down for it. Without room it turns on the spot as the simulation has it.
			double const behind = std::clamp((std::fabs(Veer) - BEHIND_FROM) / (BEHIND_MOST - BEHIND_FROM), 0.0, 1.0);
			Rate = std::max(Rate, std::fabs(turned) * ((Tight > 0.0) ? Share + (1.0 - Share) * behind : 1.0));
			if (Tight <= 0.0) {
				Hold *= 0.5;
				Run *= 0.5;
			}
			double const from = before + Veer;
			double const bend = std::clamp(whole - Veer, -Rate, Rate);
			Veer = std::remainder(from + bend - now, 2.0 * PI);
			// About a point beside the axle: neither track nor wheel slides.
			double const round = std::max(gear.Radius * Tight * std::fabs(bend), Hold);
			Run *= 1.0 - RUN_OUT;
			double const over = std::max(Run - round, 0.0);		// It comes in faster than it can go round: the rest runs out ahead.
			double const chord = (std::fabs(bend) > 1.0e-6) ? round * std::sin(0.5 * bend) / (0.5 * bend) : round;
			Roll(gear, from, from + bend, from + 0.5 * bend, way * (chord + over), dx, dy);
			Pace = way * (round + over);
			Hold = round;
			Waits = 0;
			return;
		}
		Turns = false;
		if (!On) {
			Pace = way * went;
			return;
		}

		double const s = std::sin(now);
		double const c = std::cos(now);
		double const along = (X * s - Y * c) * way;
		double const beside = X * c + Y * s;
		Waits = (std::hypot(dx, dy) < 1.0) ? Waits + 1 : 0;
		if (Waits > (moving ? WAIT_TICKS : 0)) {
			// It stands. About to go on it stays where it is; for good, or held up, it is brought close enough, and all the way while it turns.
			if (!moving || Waits > HELD_UP_TICKS) {
				double const off = std::hypot(X, Y);
				double const most = (std::fabs(turned) > 1.0e-6) ? 0.0 : REST_OFF;
				if (off > most) {
					double const share = REST_PULL * (off - most) / off;
					double const hs = std::sin(now + Veer);
					double const hc = std::cos(now + Veer);
					double const roll = std::clamp((X * hs - Y * hc) * share, -REST_ROLL, REST_ROLL);
					double const creep = std::clamp((X * hc + Y * hs) * share, -REST_CREEP, REST_CREEP);
					X -= roll * hs + creep * hc;
					Y -= creep * hs - roll * hc;
				}
			}
			Veer -= std::clamp(Veer, -std::max(Rate, 0.02), std::max(Rate, 0.02));
			Pace = 0.0;
			Hold = 0.0;
			return;
		}

		// It drives: it steers back onto its path, and what it is ahead it loses by getting up to speed later.
		double const pace = std::fabs(Pace);
		double const lead = std::clamp((LEAD_MOST - along) / (LEAD_MOST - LEAD_FROM), 0.0, 1.0);
		Hold *= LEAD_FADES;
		double const want_pace = std::max({ went - GIVE_BACK * along, SLOWEST * went, Hold * lead });
		double const next = std::max(pace + std::clamp(want_pace - pace, -CHANGE_MOST, CHANGE_MOST), 0.0);
		double const aim = std::clamp(-std::atan(beside / AIM_AHEAD), -VEER_MOST, VEER_MOST) * way;
		double const from = before + Veer;
		double const most = (Rate > 0.0) ? std::min(Rate, STEER_MOST) : STEER_MOST;
		double const lets = (Tight > 0.0) ? std::min(most, 1.1 * next / (gear.Radius * Tight)) : most;
		Veer += std::clamp((aim - Veer) * STEER_SHARE, -lets, lets);
		double const to = now + Veer;
		double const bend = std::remainder(to - from, 2.0 * PI);
		Roll(gear, from, to, from + 0.5 * bend, way * next, dx, dy);
		Pace = way * next;
		if (std::hypot(X, Y) < DONE && std::fabs(Veer) < 0.012) {
			Reset();
			Pace = way * went;
		}
	}

	// How far round one is drawn between two ticks, the short way: Veer goes no farther than half a turn either way.
	static double Between(double from, double to, double share) { return from + std::remainder(to - from, 2.0 * PI) * share; }

	// One tick in which something else holds or moves it: it is brought to its true place.
	void Give_Up(void)
	{
		if (!On) {
			return;
		}
		X *= 1.0 - HELD_PULL;
		Y *= 1.0 - HELD_PULL;
		Veer *= 1.0 - HELD_PULL;
		Pace = Run = Hold = 0.0;
		Turns = false;
		if (std::hypot(X, Y) < DONE && std::fabs(Veer) < 0.012) {
			Reset();
		}
	}

private:
	template<class Room>
	double Room_For(Gear const & gear, Round const & round, Room && room)
	{
		EndX = X;
		EndY = Y;
		for (double tight = round.Widest; tight >= TIGHTEST; tight -= TIGHTER) {
			if (Stays_Near(gear, round, tight) && room(X, Y, tight, round.From, round.Turned, round.Way)) {
				double x, y;
				Way_Round(gear, tight, round.From, round.Turned, round.Way, x, y);
				EndX = X + x;
				EndY = Y + y;
				return tight;
			}
		}
		return 0.0;
	}

	// The axle rolls so far along its heading, and the machine stands on it.
	void Roll(Gear const & gear, double from, double to, double mid, double rolled, double dx, double dy)
	{
		double const axle = gear.Axle * Tight;
		X += rolled * std::sin(mid) + axle * (std::sin(to) - std::sin(from)) - dx;
		Y += -rolled * std::cos(mid) - axle * (std::cos(to) - std::cos(from)) - dy;
	}
};

}	// namespace DriveTurn
