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
 * The way a soldier is drawn on from one spot of the map to the next. The walk code sets him down on a spot and spends the tick after it
 * looking for the next one (WalkLocomotionClass::Movement_AI), so the simulation has him stand still for a tick at every cell. As he is
 * drawn he covers what is left to the spot in equal parts over the ticks the walk code will need for it. He is on every spot with the
 * simulation, and between two of them no more than one tick's step from it. Drawing only; lengths are leptons.
 */
namespace SoldierWay
{
	inline constexpr double ARRIVES = 17.0;		// From nearer than this the walk code puts him on the spot.
	inline constexpr double GIVES_WAY = 4.0;	// One that is held up on his way is drawn back to his place by so much a tick.

	struct Place
	{
		double X = 0.0;
		double Y = 0.0;
	};

	// How many ticks more the walk code needs for that distance.
	inline int Ticks_To_Go(double left, double speed)
	{
		if (left <= 0.0 || speed <= 0.0) {
			return(0);
		}
		return((left >= ARRIVES) ? static_cast<int>((left - ARRIVES) / speed) + 2 : 1);
	}

	/*
	 * Where he is drawn after a tick that left him at sim, on his way to head at that many leptons a tick; speed 0 for one that is not on
	 * his way. drawn is where he was drawn after the tick before, moved whether the tick took him anywhere.
	 */
	inline Place Step(Place drawn, Place sim, bool moved, Place head, double speed)
	{
		int const ticks = Ticks_To_Go(std::hypot(head.X - sim.X, head.Y - sim.Y), speed);
		if (ticks == 0 && (moved || speed > 0.0)) {
			return(sim);
		}
		Place next = drawn;
		double most = std::max(std::hypot(drawn.X - sim.X, drawn.Y - sim.Y) - GIVES_WAY, 0.0);
		if (ticks > 0) {
			double const share = static_cast<double>(ticks) / static_cast<double>(ticks + 1);
			next.X = head.X + (drawn.X - head.X) * share;
			next.Y = head.Y + (drawn.Y - head.Y) * share;
			most = std::max(speed, ARRIVES);
		}
		double const off = std::hypot(next.X - sim.X, next.Y - sim.Y);
		if (off > most) {
			next.X = sim.X + (next.X - sim.X) * most / off;
			next.Y = sim.Y + (next.Y - sim.Y) * most / off;
		}
		return(next);
	}

	// Pictures of the walk or the crawl a tick goes on by: InfantryFrames::Walk_Timing gives the same in whole ticks and whole pictures.
	inline float Pace(bool crawls, int speed, int nominal)
	{
		int const ratio = std::clamp(1000 * speed / std::max(nominal, 1), 500, 2200);
		return(static_cast<float>(ratio) / (crawls ? 1000.0f : 3000.0f));
	}
}
