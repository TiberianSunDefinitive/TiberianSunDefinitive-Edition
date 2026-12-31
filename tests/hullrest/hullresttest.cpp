/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How the ground carries a vehicle.

#include "hullrest.h"

#include <algorithm>
#include <cmath>
#include <cstdio>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-80s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


double const RISE = 104.0 / 256.0;		// A level in a cell: the slope of a plain ramp.

// Three cells up, two level, three down.
double Hill(double along)
{
	double const up = std::clamp(along, 0.0, 768.0);
	double const down = std::clamp(along - 1280.0, 0.0, 768.0);
	return((up - down) * RISE);
}


// Three cells up and at once three down.
double Ridge(double along)
{
	return(std::max(768.0 - std::fabs(along - 768.0), 0.0) * RISE);
}


HullRest::Contacts Tank(double size = 1.0)
{
	HullRest::Contacts at;
	at.Front = 110.0 * size;
	at.Rear = -100.0 * size;
	at.Left = 60.0;
	at.Right = -60.0;
	return(at);
}


HullRest::Contacts Truck(double size = 1.0)
{
	HullRest::Contacts at = Tank(size);
	at.Clear = 10.0;
	return(at);
}

}


int main()
{
	using namespace HullRest;

	auto const flat = [](double, double, double) { return(0.0); };
	Rest const level = Of_Ground(Tank(), flat);
	Check(level.Is_Level() && level.Lift == 0.0, "on flat ground it stands level");

	auto const incline = [](double x, double y, double) { return(RISE * x - 0.2 * y); };
	Rest const on_slope = Of_Ground(Tank(), incline);
	Check(std::fabs(on_slope.Ground.Ahead - RISE) < 1.0e-9 && std::fabs(on_slope.Ground.Left + 0.2) < 1.0e-9 && std::fabs(on_slope.Ground.Middle) < 1.0e-9,
		"on an even slope it lies as the slope does");
	Check(on_slope.Lift < 1.0e-9, "and right on it");
	Check(std::fabs(std::tan(on_slope.Nose()) - RISE) < 1.0e-9 && std::fabs(on_slope.Share - std::cos(on_slope.Nose())) < 1.0e-9, "its nose is up by the angle of the slope");
	Check(std::fabs(std::tan(on_slope.Lean()) + 0.2 * std::cos(on_slope.Nose())) < 1.0e-9, "and its right side by what is left of the rest");

	/*
	 * Over a hill and over a sharp ridge, a lepton at a time, straight and on a skew course; then a machine twice as long over the ridge.
	 */
	double const NOSE_STEP = 0.0105;		// Of 0.386 radians in all: not in three jumps, as by the cell alone.
	double const HEIGHT_STEP = 2.2 * RISE;	// Over an edge its nose falls as fast as its tail rises, and the edge comes out of the plane at twice the slope.
	for (int course = 0; course < 9; ++course) {
		double const yaw = 0.35 * (course % 3);
		double const size = (course < 6) ? 1.0 : 2.0;
		HullRest::Contacts const tank = Tank(size);
		auto const land = [course](double along) { return((course < 3) ? Hill(along) : Ridge(along)); };
		double nose = 0.0;
		double lean = 0.0;
		double height = 0.0;
		double worst_nose = 0.0;
		double worst_lean = 0.0;
		double worst_height = 0.0;
		double deepest = 0.0;
		double highest = 0.0;
		double hanging = 0.0;
		double cleared = 0.0;
		bool first = true;
		for (double along = -400.0; along < 2450.0; along += 1.0) {
			auto const hill = [&](double x, double y, double) { return(land(along + x * std::cos(yaw) - y * std::sin(yaw)) - land(along)); };
			Rest const rest = Of_Ground(tank, hill);
			double const stands = land(along) + rest.Ground.Middle + rest.Lift;
			if (!first) {
				worst_nose = std::max(worst_nose, std::fabs(rest.Nose() - nose));
				worst_lean = std::max(worst_lean, std::fabs(rest.Lean() - lean));
				worst_height = std::max(worst_height, std::fabs(stands - height));
			}
			first = false;
			nose = rest.Nose();
			lean = rest.Lean();
			height = stands;
			for (double x = tank.Rear; x <= tank.Front; x += 5.0) {
				for (double y = -60.0; y <= 60.0; y += 120.0) {
					double const over = rest.Ground.At(x * rest.Share, y) + rest.Lift - hill(x * rest.Share, y, 0.0);
					deepest = std::min(deepest, over);
					highest = std::max(highest, over);
				}
			}
			Rest const wheeled = Of_Ground(Truck(size), hill);
			cleared = std::max(cleared, std::fabs(wheeled.Lift - std::max(rest.Lift - Truck().Clear, 0.0)));
			for (double x = tank.Rear; x <= tank.Front; x += 105.0) {
				double const wheel = wheeled.Ground.At(x * wheeled.Share, 60.0) + wheeled.Lift + Wheel_Rise(wheeled, x, 60.0, hill);
				hanging = std::max(hanging, std::fabs(wheel - hill(x * wheeled.Share, 60.0, 0.0)));
			}
		}
		std::printf("  course %d: nose %.4f, lean %.4f, height %.2f a lepton at most; tracks %.2f in the ground, %.2f over it; wheels %.2f off\n",
			course, worst_nose, worst_lean, worst_height, -deepest, highest, hanging);
		Check(worst_nose < NOSE_STEP && worst_lean < NOSE_STEP, "over a hill it tips bit by bit");
		Check(worst_height < HEIGHT_STEP, "and rises without a jump");
		Check(deepest > -0.5 * EDGE_STEP * RISE - 1.0e-9, "its tracks do not cut into the edge, but for one that falls between two looks");
		Check(highest < 0.5 * (tank.Front - tank.Rear) * RISE * ((course < 3) ? 1.0 : 2.0) + 3.0, "and do not float higher than a rigid hull has to");
		Check(cleared < 1.0e-9, "a truck is lifted by so much less as it is clear of the ground");
		Check(hanging < 1.0e-6, "the wheels find the ground");
	}

	auto const wall_ahead = [](double x, double, double) { return(x > 70.0 ? 208.0 : 0.0); };
	Check(Of_Ground(Tank(), wall_ahead).Is_Level(), "a wall ahead does not tip it up");
	auto const cliff_beside = [](double, double y, double) { return(y > 40.0 ? -416.0 : 0.0); };
	Check(Of_Ground(Tank(), cliff_beside).Is_Level(), "nor a cliff beside it over");
	auto const wall_on_slope = [](double x, double, double) { return(RISE * x + (x > 70.0 ? 208.0 : 0.0)); };
	Check(std::fabs(Of_Ground(Tank(), wall_on_slope).Ground.Ahead - RISE) < 1.0e-6, "with a wall ahead on a slope it lies on the slope");

	// From a ramp onto a bridge: below its deck the ground lies four levels lower.
	auto const bridge = [](double x, double, double expected) {
		double const deck = 0.0;
		double const below = -416.0;
		if (x < 50.0) {
			return(0.0);
		}
		return(std::fabs(deck - expected) < std::fabs(below - expected) ? deck : below);
	};
	Check(Of_Ground(Tank(), bridge).Is_Level(), "on a bridge the deck carries it, not what is under it");

	Contacts bike;
	bike.Front = 60.0;
	bike.Rear = -60.0;
	bike.Left = 2.0;
	bike.Right = -2.0;
	bike.Clear = 20.0;
	Rest const across = Of_Ground(bike, [](double, double y, double) { return(RISE * y); });
	Check(across.Lean() == 0.0 && across.Nose() == 0.0, "a bicycle stays upright across a slope");
	Rest const uphill = Of_Ground(bike, [](double x, double, double) { return(RISE * x); });
	Check(std::fabs(std::tan(uphill.Nose()) - RISE) < 1.0e-9, "and climbs as anything else");

	Contacts aside = Truck();
	aside.Left = 40.0;
	aside.Right = -90.0;
	Rest const tilted = Of_Ground(aside, incline);
	Check(std::fabs(tilted.Ground.Ahead - RISE) < 1.0e-9 && std::fabs(tilted.Ground.Left + 0.2) < 1.0e-9 && std::fabs(tilted.Ground.Middle) < 1.0e-9,
		"wheels that are not alike far from the middle find the same slope");

	Check(Firm(STEP_CLIMBED) == 1.0 && Firm(-STEP_CLIMBED) == 1.0 && Firm(STEP_TOO_HIGH) == 0.0 && Firm(-500.0) == 0.0, "a kerb is climbed, a wall is not");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
