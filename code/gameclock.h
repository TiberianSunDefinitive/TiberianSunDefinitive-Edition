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
 * The world effects' clock: game seconds, counted in simulation ticks at the normal rate of 15 a second, so
 * fire, smoke, dust and weather run with GameSpeed (about 9x at Fastest, 0.7x at the slowest speed) and stand
 * still while the game is paused. Pure render logic; the simulation never reads it.
 */
namespace GameClock
{
	static constexpr double NORMAL_TICK_RATE = 15.0;

	/*
	 * Moves held on to the tick the frame being drawn shows: pos from the presentation clock when it is valid
	 * (paced ticks), otherwise the latest tick. held never runs backwards, so a clock reset (a load, a change of
	 * pacing) cannot rewind the effects. Returns held.
	 */
	inline double Advance(double & held, bool valid, double pos, long long latest)
	{
		double const shown = valid ? std::min(pos, double(latest)) : double(latest);
		held = std::max(held, shown);
		return(held);
	}

	inline double Seconds(double ticks)
	{
		return(ticks / NORMAL_TICK_RATE);
	}

	/*
	 * How much of the game time that has passed a movement may use that is not to run faster than the clock on the wall. What a frame leaves
	 * over is kept for a moment, so uneven frames do not slow the movement down.
	 */
	inline double Seen_Step(double & spare, double game_s, double wall_s)
	{
		double const have = spare + std::max(wall_s, 0.0);
		double const taken = std::clamp(game_s, 0.0, have);
		spare = std::min(have - taken, 0.1);
		return(taken);
	}

	inline float Step_Dt(double now_s, double & last_s, bool & init, float max_dt = 0.1f)
	{
		if (!init || now_s < last_s) {
			last_s = now_s;
			init = true;
			return(0.0f);
		}
		float const dt = std::clamp(static_cast<float>(now_s - last_s), 0.0f, max_dt);
		last_s = now_s;
		return(dt);
	}

	inline float Ease_Factor(float rate_per_s, float dt)
	{
		if (rate_per_s <= 0.0f || dt <= 0.0f) {
			return(0.0f);
		}
		return(1.0f - std::exp(-rate_per_s * dt));
	}
}
