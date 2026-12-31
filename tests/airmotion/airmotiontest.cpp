/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How whatever flies is drawn (airmotion.h): its lean, and the way it flies beside its true place in a fight.

#include "airmotion.h"

#include <algorithm>
#include <cmath>
#include <cstdio>


namespace {

using namespace AirMotion;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-100s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

double const DEGREE = PI / 180.0;
double const SLOW = 1.0 / 15.0;			// Seconds a tick takes at the original speed,
double const FAST = 1.0 / 62.5;			// and at the fastest.

Gear Copter(void)
{
	Gear gear;
	gear.Speed = 51.0;
	gear.Pitch = 20.0 * DEGREE;
	return gear;
}

Gear Jet(void)
{
	Gear gear;
	gear.Kind = Craft::Jet;
	gear.Speed = 61.0;
	gear.Pitch = 0.0;
	return gear;
}

// One craft, with its true place in whole leptons as the simulation has it, and what its drawing did.
struct Craft_In_Air
{
	Gear Is = Copter();
	Moment Now;
	Flight Drawn;
	int Id = 1;
	double X = 0.0, Y = 0.0;

	bool Started = false;
	double LastX = 0.0, LastY = 0.0, LastVeer = 0.0;
	double Quickest = 0.0;		// Most it was drawn to move in a tick, leptons,
	double Farthest = 0.0;		// farthest from its true place,
	double Turned = 0.0;		// and the most its nose came round in a tick, radians.

	explicit Craft_In_Air(double seconds, int id = 1) : Id(id) { Now.Seconds = seconds; Now.Height = 600.0; Now.Z = 600.0; }

	double Drawn_X(void) const { return Now.X + Drawn.AsideX; }
	double Drawn_Y(void) const { return Now.Y + Drawn.AsideY; }

	void Tick(double dx, double dy)
	{
		X += dx;
		Y += dy;
		Now.X = std::round(X);
		Now.Y = std::round(Y);
		Drawn.Tick(Is, Now, Id);
		double const nose = Now.Nose + Drawn.Veer;
		if (Started) {
			Quickest = std::max(Quickest, std::hypot(Drawn_X() - LastX, Drawn_Y() - LastY));
			Turned = std::max(Turned, std::fabs(Wrap(nose - LastVeer)));
		}
		Farthest = std::max(Farthest, std::hypot(Drawn.AsideX, Drawn.AsideY));
		LastX = Drawn_X();
		LastY = Drawn_Y();
		LastVeer = nose;
		Started = true;
	}
};

// Each is told of the other as RenderInterp does it: where both were after the last tick.
void Meet(Craft_In_Air & one, Craft_In_Air & two, bool one_hunts, bool two_hunts)
{
	double const ax = one.Now.X, ay = one.Now.Y, bx = two.Now.X, by = two.Now.Y;
	double const one_x = one.Drawn_X(), one_y = one.Drawn_Y(), two_x = two.Drawn_X(), two_y = two.Drawn_Y();
	double const one_aside_x = one.Drawn.AsideX, one_aside_y = one.Drawn.AsideY, one_phase = one.Drawn.Phase;
	auto const tell = [](Moment & now, double x, double y, double aside_x, double aside_y, double phase, double speed, bool hunts, int above) {
		now.Fight = 1.0;
		now.FoeX = x;
		now.FoeY = y;
		now.FoeZ = 600.0;
		now.FoeAsideX = aside_x;
		now.FoeAsideY = aside_y;
		now.FoePhase = phase;
		now.FoeSpeed = speed;
		now.IsPair = true;
		now.Hunts = hunts;
		now.Above = above;
	};
	tell(one.Now, bx, by, two.Drawn.AsideX, two.Drawn.AsideY, two.Drawn.Phase, two.Is.Speed, one_hunts, 1);
	tell(two.Now, ax, ay, one_aside_x, one_aside_y, one_phase, one.Is.Speed, two_hunts, -1);
	one.Now.CrowdX = one.Now.CrowdY = two.Now.CrowdX = two.Now.CrowdY = 0.0;
	Keep_Apart(one_x - two_x, one_y - two_y, one.Id, two.Id, one.Now.CrowdX, one.Now.CrowdY);
	Keep_Apart(two_x - one_x, two_y - one_y, two.Id, one.Id, two.Now.CrowdX, two.Now.CrowdY);
}


void Test_Straight(double seconds)
{
	// A slanting course in whole leptons: its steps differ by one from tick to tick, its lean may not show it.
	Craft_In_Air craft(seconds);
	double const heading = 37.0 * DEGREE;
	craft.Now.Nose = heading;
	double low_pitch = 9.0, high_pitch = -9.0, low_roll = 9.0, high_roll = -9.0;
	int const settled = int(2.0 / seconds);
	for (int i = 0; i < settled + int(4.0 / seconds); i++) {
		craft.Tick(50.3 * std::sin(heading), -50.3 * std::cos(heading));
		if (i >= settled) {
			low_pitch = std::min(low_pitch, craft.Drawn.Pitch);
			high_pitch = std::max(high_pitch, craft.Drawn.Pitch);
			low_roll = std::min(low_roll, craft.Drawn.Roll);
			high_roll = std::max(high_roll, craft.Drawn.Roll);
		}
	}
	double const trembles = ((seconds > 0.03) ? 1.5 : 0.25) * DEGREE;		// At zoom 1 not a fifth of a pixel either way.
	Check(high_pitch - low_pitch < trembles && high_roll - low_roll < trembles, "straight on, its lean does not tremble");
	Check(low_pitch > 8.0 * DEGREE && high_pitch < 25.0 * DEGREE, "and its nose is down");
	Check(std::max(std::fabs(low_roll), std::fabs(high_roll)) < 1.0 * DEGREE, "without leaning to a side");
	Check(craft.Drawn.AsideX == 0.0 && craft.Drawn.AsideY == 0.0 && craft.Drawn.AsideZ == 0.0 && craft.Drawn.Veer == 0.0, "and is drawn at its place");
}


void Test_Up_And_Down(double seconds)
{
	Craft_In_Air craft(seconds);
	craft.Now.Height = 0.0;
	double most = 0.0;
	double at_ground = 0.0;
	double height = 0.0;
	double const step = 20.0;
	for (int way = 1; way >= -1; way -= 2) {
		for (int i = 0; i < 30; i++) {
			height += way * step;
			craft.Now.Z = craft.Now.Height = height;
			craft.Tick(0.0, 0.0);
			most = std::max({ most, std::fabs(craft.Drawn.Pitch), std::fabs(craft.Drawn.Roll) });
		}
		if (way > 0) {
			for (int i = 0; i < int(3.0 / seconds); i++) {
				craft.Tick(0.0, 0.0);
				most = std::max({ most, std::fabs(craft.Drawn.Pitch), std::fabs(craft.Drawn.Roll) });
			}
		}
	}
	for (int i = 0; i < int(1.0 / seconds); i++) {
		craft.Tick(0.0, 0.0);
	}
	at_ground = std::max(std::fabs(craft.Drawn.Pitch), std::fabs(craft.Drawn.Roll));
	Check(most < 3.0 * DEGREE, "rising, hovering and sinking on the spot it leans no more than its swing");
	Check(at_ground < 0.05 * DEGREE && std::fabs(craft.Drawn.Bob) < 0.01, "and stands level and still on the ground");
}


void Test_Landing(double seconds)
{
	// Full speed down to a stop over its pad while it sinks: level when it touches down.
	Craft_In_Air craft(seconds);
	craft.Now.Nose = 0.0;
	for (int i = 0; i < int(2.0 / seconds); i++) {
		craft.Tick(0.0, -51.0);
	}
	double speed = 51.0;
	while (speed > 1.0) {
		speed *= 0.8;
		craft.Tick(0.0, -speed);
	}
	double height = 600.0;
	double down = 0.0;
	while (height > 0.0) {
		double const falls = std::max(4.0, std::min(40.0, height * 0.12));
		height = std::max(0.0, height - falls);
		craft.Now.Z = craft.Now.Height = height;
		craft.Tick(0.0, 0.0);
		if (height < 100.0) {
			down = std::max({ down, std::fabs(craft.Drawn.Pitch), std::fabs(craft.Drawn.Roll) });
		}
	}
	Check(down < 2.0 * DEGREE, "over the last stretch of a landing it is level");
}


void Test_Turn(double seconds)
{
	// A right turn leans it to the right, a left turn as far to the left.
	double lean[2];
	for (int side = 0; side < 2; side++) {
		Craft_In_Air craft(seconds);
		double heading = 0.0;
		for (int i = 0; i < int(1.5 / seconds) + 20; i++) {
			heading += (side == 0 ? 1.0 : -1.0) * 2.0 * DEGREE;
			craft.Now.Nose = Wrap(heading);
			craft.Tick(51.0 * std::sin(heading), -51.0 * std::cos(heading));
		}
		lean[side] = craft.Drawn.Roll;
	}
	Check(lean[0] > 8.0 * DEGREE && lean[1] < -8.0 * DEGREE && std::fabs(lean[0] + lean[1]) < 1.5 * DEGREE, "it banks into a turn, to either side alike");
}


void Test_One_Place(double seconds)
{
	// The simulation has both hover in one place and shoot.
	Craft_In_Air one(seconds, 11);
	Craft_In_Air two(seconds, 24);
	two.Is.Speed = 36.0;
	two.Now.Nose = PI;
	int near_ticks = 0;
	int ticks = 0;
	for (int i = 0; i < int(12.0 / seconds); i++) {
		Meet(one, two, true, true);
		one.Tick(0.0, 0.0);
		two.Tick(0.0, 0.0);
		if (i * seconds > 1.0) {
			ticks++;
			if (std::hypot(one.Drawn_X() - two.Drawn_X(), one.Drawn_Y() - two.Drawn_Y()) < 0.8 * CELL) {
				near_ticks++;
			}
		}
	}
	Check(near_ticks * 50 <= ticks, "two in one place are drawn apart");
	Check(std::max(one.Farthest, two.Farthest) <= LEASH_END + 1.0, "and neither farther than three cells beside it");
	Check(one.Quickest <= 2.0 * 51.0 && two.Quickest <= 2.0 * 36.0, "with no jump as they get clear of each other");
	Check(std::fabs(one.Drawn.AsideZ - two.Drawn.AsideZ) > 40.0, "and one above the other");
}


void Test_Passing(double seconds)
{
	// Nose to nose through each other at full speed and round again, as fast as the simulation turns them.
	Craft_In_Air one(seconds, 7);
	Craft_In_Air two(seconds, 9);
	one.X = -1500.0;
	two.X = 1500.0;
	double heading[2] = { 0.5 * PI, -0.5 * PI };
	int near_true = 0;
	int near_drawn = 0;
	for (int i = 0; i < int(16.0 / seconds); i++) {
		Craft_In_Air * const both[2] = { &one, &two };
		double const x[2] = { one.X, two.X };
		double const y[2] = { one.Y, two.Y };
		for (int k = 0; k < 2; k++) {
			double const goal = Bearing(x[1 - k] - x[k], y[1 - k] - y[k]);
			bool const past = std::hypot(x[1 - k] - x[k], y[1 - k] - y[k]) < 300.0;
			heading[k] = Wrap(heading[k] + (past ? 0.0 : std::clamp(Wrap(goal - heading[k]), -7.0 * DEGREE, 7.0 * DEGREE)));
			both[k]->Now.Nose = heading[k];
		}
		if (i == 0) {
			one.Now.X = one.X;
			two.Now.X = two.X;
		}
		Meet(one, two, true, true);
		for (int k = 0; k < 2; k++) {
			both[k]->Tick(51.0 * std::sin(heading[k]), -51.0 * std::cos(heading[k]));
		}
		near_true += (std::hypot(one.X - two.X, one.Y - two.Y) < 0.6 * CELL) ? 1 : 0;
		near_drawn += (std::hypot(one.Drawn_X() - two.Drawn_X(), one.Drawn_Y() - two.Drawn_Y()) < 0.6 * CELL) ? 1 : 0;
	}
	Check(near_true > 0 && near_drawn * 3 <= near_true, "two that fly through each other over and over are mostly drawn to pass each other");
	Check(std::max(one.Farthest, two.Farthest) <= LEASH_END + 1.0, "within three cells of their places");
	Check(std::max(one.Quickest, two.Quickest) <= 1.8 * 51.0, "with no jump");
	Check(std::max(one.Turned, two.Turned) <= std::max(18.0 * DEGREE, 700.0 * DEGREE * seconds), "and no nose that snaps round");
}


void Test_After_The_Fight(double seconds)
{
	Craft_In_Air one(seconds, 3);
	Craft_In_Air two(seconds, 4);
	for (int i = 0; i < int(6.0 / seconds); i++) {
		Meet(one, two, true, false);
		one.Tick(0.0, 0.0);
		two.Tick(0.0, 0.0);
	}
	Check(one.Drawn.Is_Aside(), "in a fight it flies its own way");
	one.Now.Fight = 0.0;
	one.Now.CrowdX = one.Now.CrowdY = 0.0;
	one.Quickest = 0.0;
	double last = 1.0e9;
	bool nearer = true;
	for (int i = 0; i < int(LEAVES / seconds) + 2; i++) {
		one.Tick(0.0, 0.0);
		double const beside = std::hypot(one.Drawn.AsideX, one.Drawn.AsideY);
		nearer = nearer && (beside < last + 0.35 * CELL);
		last = beside;
	}
	Check(nearer && one.Quickest <= 1.8 * 51.0, "it goes back to its place without a jump");
	Check(!one.Drawn.Is_Aside() && one.Drawn.AsideX == 0.0 && one.Drawn.AsideY == 0.0 && one.Drawn.Veer == 0.0, "and is there when it has come back");
}


void Test_Shot_Down(double seconds)
{
	Craft_In_Air one(seconds, 5);
	Craft_In_Air two(seconds, 6);
	for (int i = 0; i < int(3.0 / seconds); i++) {
		Meet(one, two, true, true);
		one.Tick(0.0, 0.0);
		two.Tick(0.0, 0.0);
	}
	double const pitch = one.Drawn.Pitch;
	double const roll = one.Drawn.Roll;
	one.Now.Falls = true;
	double height = 600.0;
	while (height > 0.0) {
		height = std::max(0.0, height - 600.0 / 32.0);
		one.Now.Z = one.Now.Height = height;
		one.Tick(0.0, 0.0);
	}
	Check(one.Drawn.Pitch == pitch && one.Drawn.Roll == roll, "shot down it keeps the lean its fall begins with");
	Check(std::hypot(one.Drawn.AsideX, one.Drawn.AsideY) < 1.0, "and hits the ground at its true place");
}


void Test_Jet_Turn_Slip(double seconds)
{
	// Steady turn with simulated 38 deg inward crab slip: drawn nose aligns within 10 deg of path, banks cleanly, no jumps.
	double lean[2] = { 0.0, 0.0 };
	double worst_slip = 0.0;
	double worst_turn = 0.0;
	for (int side = 0; side < 2; side++) {
		double const sign = (side == 0) ? 1.0 : -1.0;
		Craft_In_Air jet(seconds, 31 + side);
		jet.Is = Jet();
		double course = 0.0;
		double slip = 0.0;
		double const omega = sign * 6.0 * DEGREE;
		// Straight lead-in -> steady turn -> straight roll-out.
		for (int i = 0; i < 160; i++) {
			bool const turning = (i >= 20 && i < 110);
			if (turning) {
				course = Wrap(course + omega);
				slip = std::min(38.0 * DEGREE, slip + 5.0 * DEGREE);
			} else {
				slip = std::max(0.0, slip - 5.0 * DEGREE);
			}
			double const dx = 61.0 * std::sin(course);
			double const dy = -61.0 * std::cos(course);
			jet.Now.Nose = Wrap(course + sign * slip);
			double const prev_x = jet.Drawn_X();
			double const prev_y = jet.Drawn_Y();
			jet.Tick(dx, dy);
			if (i >= 45 && i < 105) {
				double const path = Bearing(jet.Drawn_X() - prev_x, jet.Drawn_Y() - prev_y);
				double const err = std::fabs(Wrap((jet.Now.Nose + jet.Drawn.Veer) - path));
				worst_slip = std::max(worst_slip, err);
			}
			if (i == 95) {
				lean[side] = jet.Drawn.Roll;
			}
		}
		worst_turn = std::max(worst_turn, jet.Turned);
	}
	Check(worst_slip < 10.0 * DEGREE, "jet drawn nose stays within 10 deg of flight path in steady turns");
	Check(lean[0] > 20.0 * DEGREE && lean[1] < -20.0 * DEGREE && std::fabs(lean[0] + lean[1]) < 2.0 * DEGREE,
		"jet banks evenly into left and right turns");
	Check(worst_turn < 14.0 * DEGREE, "jet nose alignment enters and exits turns without jumping");
}


void Test_Jet_Takeoff_And_Landing(double seconds)
{
	Craft_In_Air jet(seconds, 35);
	jet.Is = Jet();
	jet.Now.Nose = 0.5 * PI;
	jet.Now.Height = 0.0;
	jet.Now.Z = 0.0;
	double spd = 0.0;
	double h = 0.0;
	for (int i = 0; i < 60; i++) {
		spd = std::min(61.0, spd + 3.0);
		if (i > 15) {
			h = std::min(600.0, h + 20.0);
		}
		jet.Now.Height = jet.Now.Z = h;
		jet.Tick(spd, 0.0);
	}
	for (int i = 0; i < 60; i++) {
		h = std::max(0.0, h - 18.0);
		if (h <= 0.0) {
			spd = std::max(0.0, spd - 4.0);
		}
		jet.Now.Height = jet.Now.Z = h;
		jet.Tick(spd, 0.0);
	}
	for (int i = 0; i < 20; i++) {
		jet.Tick(0.0, 0.0);
	}
	Check(std::fabs(jet.Drawn.Veer) < 0.5 * DEGREE && std::fabs(jet.Drawn.Roll) < 0.5 * DEGREE &&
		std::fabs(jet.Drawn.Pitch) < 0.5 * DEGREE,
		"jet touches down level with zero veer and zero lean");
}


void Test_Jet_Passing(double seconds)
{
	// Two opposing jets closing head-on through each other are drawn apart without jumping and settle back after.
	Craft_In_Air one(seconds, 41);
	Craft_In_Air two(seconds, 42);
	one.Is = Jet();
	two.Is = Jet();
	one.X = -2600.0;
	two.X = 2600.0;
	one.Now.X = one.X;
	two.Now.X = two.X;
	one.Now.Nose = 0.5 * PI;
	two.Now.Nose = -0.5 * PI;
	double min_true = 1.0e9;
	double min_drawn = 1.0e9;
	for (int i = 0; i < 90; i++) {
		Meet(one, two, true, true);
		one.Tick(61.0, 0.0);
		two.Tick(-61.0, 0.0);
		min_true = std::min(min_true, std::hypot(one.Now.X - two.Now.X, one.Now.Y - two.Now.Y));
		min_drawn = std::min(min_drawn, std::hypot(one.Drawn_X() - two.Drawn_X(), one.Drawn_Y() - two.Drawn_Y()));
	}
	Check(min_true < 0.3 * CELL && min_drawn >= 1.0 * CELL, "head-on jets are drawn well clear as they pass");
	Check(std::max(one.Farthest, two.Farthest) <= LEASH_END + 1.0, "jet separation stays within leash");
	Check(std::max(one.Quickest, two.Quickest) <= 1.8 * 61.0, "jet separation moves without a jump");

	one.Now.Fight = 0.0;
	one.Now.CrowdX = one.Now.CrowdY = 0.0;
	for (int i = 0; i < int(LEAVES / seconds) + 20; i++) {
		one.Tick(61.0, 0.0);
	}
	Check(!one.Drawn.Is_Aside() && std::hypot(one.Drawn.AsideX, one.Drawn.AsideY) < 0.5,
		"jet returns smoothly to its true place after the fight");
}


void Test_Jet_Shot_Down(double seconds)
{
	Craft_In_Air one(seconds, 51);
	Craft_In_Air two(seconds, 52);
	one.Is = Jet();
	two.Is = Jet();
	one.X = -600.0;
	two.X = 600.0;
	one.Now.X = one.X;
	two.Now.X = two.X;
	one.Now.Nose = 0.5 * PI;
	two.Now.Nose = -0.5 * PI;
	for (int i = 0; i < 15; i++) {
		Meet(one, two, true, true);
		one.Tick(61.0, 0.0);
		two.Tick(-61.0, 0.0);
	}
	double const pitch = one.Drawn.Pitch;
	double const roll = one.Drawn.Roll;
	one.Now.Falls = true;
	double height = 600.0;
	while (height > 0.0) {
		height = std::max(0.0, height - 600.0 / 32.0);
		one.Now.Z = one.Now.Height = height;
		one.Tick(40.0, 0.0);
	}
	Check(one.Drawn.Pitch == pitch && one.Drawn.Roll == roll, "shot down jet keeps the lean its fall begins with");
	Check(std::hypot(one.Drawn.AsideX, one.Drawn.AsideY) < 1.0, "shot down jet hits the ground at its true place");
}

}


int main()
{
	for (double const seconds : { SLOW, FAST }) {
		std::printf("--- %.1f ticks a second\n", 1.0 / seconds);
		Test_Straight(seconds);
		Test_Up_And_Down(seconds);
		Test_Landing(seconds);
		Test_Turn(seconds);
		Test_One_Place(seconds);
		Test_Passing(seconds);
		Test_After_The_Fight(seconds);
		Test_Shot_Down(seconds);
		Test_Jet_Turn_Slip(seconds);
		Test_Jet_Takeoff_And_Landing(seconds);
		Test_Jet_Passing(seconds);
		Test_Jet_Shot_Down(seconds);
	}
	std::printf("%d failed\n", Failures);
	return (Failures == 0) ? 0 : 1;
}
