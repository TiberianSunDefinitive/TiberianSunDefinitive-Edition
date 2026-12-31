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
 * How the ground carries a vehicle: on the plane through what is under its wheels or the ends of its tracks. It climbs onto a slope as
 * far as it has driven onto it, so nothing jumps from one picture to the next and no game speed changes anything. Lengths are leptons,
 * x ahead of the machine's middle and y to the left of it. Pure maths, no engine types; unit-tested standalone.
 *
 * ground(x, y, expected) is the height of the ground there over the place the machine is drawn at. Of two surfaces that lie over each
 * other, a bridge and what is under it, it answers the one nearer to what is expected.
 */
namespace HullRest
{
	constexpr double RAY_STEP = 24.0;		// From one look at the ground to the next, on the way out to a wheel
	constexpr double EDGE_STEP = 8.0;		// and along a track.
	constexpr double STEP_CLIMBED = 26.0;	// So much higher or lower from one look to the next is ground it drives over;
	constexpr double STEP_TOO_HIGH = 52.0;	// this much is a wall or the edge of a cliff. Between them it counts less and less.
	constexpr double SINGLE_TRACK = 8.0;	// With its wheels no farther apart it is a bicycle, and stays upright across a slope.

	// Where it touches the ground.
	struct Contacts
	{
		double Front = 0.0;
		double Rear = 0.0;			// Below 0.
		double Left = 0.0;
		double Right = 0.0;			// Below 0.
		double Clear = 0.0;			// Its underside is this far over the ground. Tracks lie on it all along: 0.
	};

	struct Plane
	{
		double Ahead = 0.0;			// It rises so much for each lepton ahead
		double Left = 0.0;			// and to the left,
		double Middle = 0.0;		// and is so high under the middle.

		double At(double x, double y) const { return(Middle + Ahead * x + Left * y); }
	};

	struct Rest
	{
		Plane Ground;				// What it stands on.
		double Under = 0.0;			// The ground itself under its middle.
		double Lift = 0.0;			// Carried so much higher, or an edge between its contacts would cut into it.
		double Share = 1.0;			// Tilted, its contacts are nearer to its middle, seen from above.

		double Nose(void) const { return(std::atan(Ground.Ahead)); }							// Radians, up,
		double Lean(void) const { return(std::atan(Ground.Left * std::cos(Nose()))); }			// and then the left side up, about its own length.
		void Ease(double left) { Ground.Ahead *= left; Ground.Left *= left; Ground.Middle *= left; Lift *= left; }				// So much of it is left, 0 .. 1.
		bool Is_Level(void) const { return(std::fabs(Ground.Ahead) < 0.003 && std::fabs(Ground.Left) < 0.003 && std::fabs(Ground.Middle + Lift) < 0.3); }
	};

	// How far a step counts, 0 .. 1.
	inline double Firm(double step)
	{
		return(1.0 - std::clamp((std::fabs(step) - STEP_CLIMBED) / (STEP_TOO_HIGH - STEP_CLIMBED), 0.0, 1.0));
	}

	// The ground on the way from the middle out to a contact. Beyond a step that is too high it goes on as it did before.
	class Way
	{
	public:
		template <class Ground>
		Way(double x, double y, double here, Ground && ground)
			: Steps(std::clamp(static_cast<int>(std::ceil(std::hypot(x, y) / RAY_STEP)), 1, STEPS_MOST))
		{
			Height[0] = here;
			double seen = here;
			double rise = 0.0;
			double sure = 1.0;
			for (int k = 1; k <= Steps; ++k) {
				double const share = static_cast<double>(k) / static_cast<double>(Steps);
				double const next = ground(x * share, y * share, seen + rise);
				sure *= Firm(next - seen);
				rise += (next - seen - rise) * sure;
				seen = next;
				Height[k] = Height[k - 1] + rise;
			}
			End = seen;
			Known = sure;
		}

		double At(double share) const
		{
			double const place = std::clamp(share, 0.0, 1.0) * static_cast<double>(Steps);
			int const k = std::min(static_cast<int>(place), Steps - 1);
			return(Height[k] + (Height[k + 1] - Height[k]) * (place - static_cast<double>(k)));
		}

		double Seen(void) const { return(End); }		// The ground itself at the contact,
		double Sure(void) const { return(Known); }		// and how far it leads there without such a step, 0 .. 1.

	private:
		static constexpr int STEPS_MOST = 24;
		int Steps;
		double End = 0.0;
		double Known = 1.0;
		double Height[STEPS_MOST + 1] = {};
	};

	template <class Ground>
	Rest Of_Ground(Contacts const & at, Ground && ground)
	{
		Rest rest;
		bool const pair = at.Left - at.Right > 2.0 * SINGLE_TRACK;
		double const left = pair ? at.Left : 0.0;
		double const right = pair ? at.Right : 0.0;
		double const length = std::max(at.Front - at.Rear, 1.0);
		double const here = ground(0.0, 0.0, 0.0);
		rest.Under = here;
		Way const front_left(at.Front, left, here, ground);
		Way const front_right(at.Front, right, here, ground);
		Way const rear_left(at.Rear, left, here, ground);
		Way const rear_right(at.Rear, right, here, ground);
		for (int pass = 0; pass < 2; ++pass) {
			double const fl = front_left.At(rest.Share);
			double const fr = front_right.At(rest.Share);
			double const rl = rear_left.At(rest.Share);
			double const rr = rear_right.At(rest.Share);
			rest.Ground.Ahead = 0.5 * (fl + fr - rl - rr) / (length * rest.Share);
			rest.Ground.Left = pair ? 0.5 * (fl + rl - fr - rr) / ((left - right) * rest.Share) : 0.0;
			rest.Ground.Middle = 0.25 * (fl + fr + rl + rr) - 0.5 * (rest.Ground.Ahead * (at.Front + at.Rear) + rest.Ground.Left * (left + right)) * rest.Share;
			if (pass == 0) {
				rest.Share = 1.0 / std::sqrt(1.0 + rest.Ground.Ahead * rest.Ground.Ahead);
			}
		}

		// What is higher under a side of it, out from its middle as far as the ground goes on without a step that is too high.
		for (int side = 0; side < (pair ? 2 : 1); ++side) {
			double const y = (side == 0) ? left : right;
			Way const beside(0.0, y, here, ground);
			for (double const end : { at.Front, at.Rear }) {
				int const looks = std::clamp(static_cast<int>(std::ceil(std::fabs(end) / EDGE_STEP)), 1, 128);
				double seen = beside.Seen();
				double sure = beside.Sure();
				for (int k = 0; k <= looks; ++k) {
					double const x = end * rest.Share * static_cast<double>(k) / static_cast<double>(looks);
					double const plane = rest.Ground.At(x, y);
					double const next = ground(x, y, plane);
					sure *= Firm(next - seen);
					seen = next;
					rest.Lift = std::max(rest.Lift, (next - plane) * sure - at.Clear);
				}
			}
		}
		return(rest);
	}

	// How much higher a wheel at (x, y) finds the ground than it stands at on the machine; below 0 it has to reach down.
	template <class Ground>
	double Wheel_Rise(Rest const & rest, double x, double y, Ground && ground)
	{
		x *= rest.Share;
		return(Way(x, y, rest.Under, ground).At(1.0) - rest.Ground.At(x, y) - rest.Lift);
	}
}
