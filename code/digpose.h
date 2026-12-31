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
 * How a machine that tunnels stands in the ground in a picture. Its locomotor (tunnel.h) goes by whole ticks and turns or hides it at once when
 * an order changes; the picture lies between two ticks, and the machine cannot jump. So its tilt is kept for each tick, going on from the last
 * one. Drawing only. Pure maths, no engine types; unit-tested standalone.
 */
namespace DigPose
{
	enum Stage {
		LEVEL,			// It stands or drives on the ground.
		GOES_IN,		// Its nose goes down into the ground,
		SINKS,			// it sinks standing on it,
		UNDER,			// is under way and not drawn,
		RISES,			// comes up standing on its tail
		COMES_OUT,		// and down onto its tracks.
		CALLED_BACK		// It levels out again before it has sunk.
	};

	struct Tick
	{
		Stage At = LEVEL;
		float Progress = 0.0f;	// Of a stage in which it turns, 0 .. 1.
		float Tilt = 0.0f;		// Quarter turns, the nose down.
		float Pace = 0.0f;		// How much of that it turns in a tick.

		bool Digs(void) const { return(At != LEVEL || Tilt != 0.0f); }
	};

	// The next tick. progress is the locomotor's own in the stages that turn it.
	inline Tick Step(Tick const & last, Stage stage, float progress)
	{
		Tick now;
		now.At = stage;
		now.Progress = std::clamp(progress, 0.0f, 1.0f);
		now.Pace = last.Pace;
		bool const turns = stage == GOES_IN || stage == COMES_OUT || stage == CALLED_BACK;
		if (turns && (last.At == stage || last.At == GOES_IN) && now.Progress > last.Progress) {
			now.Pace = now.Progress - last.Progress;
		}

		// Called back it comes level as fast as it went in. The locomotor's timer runs on instead: it would throw the nose from one side of the
		// middle to the other, and leave the less time the farther the machine has gone.
		float const back = std::copysign(std::max(std::fabs(last.Tilt) - now.Pace, 0.0f), last.Tilt);
		switch (stage) {
			case LEVEL:
				now.Tilt = (now.Pace > 0.0f) ? back : 0.0f;
				break;

			case GOES_IN:
				now.Tilt = std::max(now.Progress, back);
				break;

			// Turned round on the way down or up it goes back as it stands.
			case SINKS:
				now.Tilt = (last.Tilt < 0.0f) ? -1.0f : 1.0f;
				break;

			case RISES:
				now.Tilt = (last.Tilt > 0.0f) ? 1.0f : -1.0f;
				break;

			case COMES_OUT:
				now.Tilt = ((last.Tilt > 0.0f) ? 1.0f : -1.0f) * (1.0f - now.Progress);
				break;

			case CALLED_BACK:
				now.Tilt = (last.At == GOES_IN || last.At == CALLED_BACK) ? back : 1.0f - now.Progress;
				break;

			case UNDER:
				break;
		}
		return(now);
	}

	struct Pose
	{
		bool Digs = false;		// It is in the ground or about to be: the ground cuts it.
		float Tilt = 0.0f;		// Quarter turns, the nose down.
	};

	// In a picture that lies this share of the way from one tick to the next.
	inline Pose Between(Tick const & from, Tick const & to, float share)
	{
		Pose pose;
		pose.Digs = from.Digs() || to.Digs();
		if (from.At == UNDER || to.At == UNDER) {
			pose.Tilt = (from.At == UNDER) ? to.Tilt : from.Tilt;
		} else {
			pose.Tilt = from.Tilt + (to.Tilt - from.Tilt) * std::clamp(share, 0.0f, 1.0f);
		}
		return(pose);
	}

	constexpr double ALL_UNDER = 0.9;	// Share of the way down by which nothing of it is left over the ground: the locomotor is a tick or two ahead of the picture.

	/*
	 * How deep a machine is drawn that has sunk this far of its whole way down. Upright it reaches so high over the ground, and one that is
	 * longer than the way is deep goes down faster, or its end would be cut off when it is no longer drawn.
	 */
	inline double Depth(double sunk, double way, double reach)
	{
		return(sunk * std::max(reach / (ALL_UNDER * std::max(way, 1.0)), 1.0));
	}

	// Room for what Cut_At_Ground makes of so many points.
	constexpr int Cut_Most(int count) { return(count + count * count / 4); }

	/*
	 * What the ground leaves of a body that is known by its outermost points: those over it, and where the lines from them to the ones under it
	 * go through it. over is how high each of them is over the ground. Returns how many points there are.
	 */
	inline int Cut_At_Ground(float const (* points)[3], float const * over, int count, float (* cut)[3])
	{
		int made = 0;
		for (int a = 0; a < count; ++a) {
			if (over[a] < 0.0f) {
				continue;
			}
			std::copy(points[a], points[a] + 3, cut[made++]);
			for (int b = 0; b < count; ++b) {
				if (over[b] < 0.0f) {
					float const share = over[a] / (over[a] - over[b]);
					for (int k = 0; k < 3; ++k) {
						cut[made][k] = points[a][k] + (points[b][k] - points[a][k]) * share;
					}
					++made;
				}
			}
		}
		return(made);
	}
}
