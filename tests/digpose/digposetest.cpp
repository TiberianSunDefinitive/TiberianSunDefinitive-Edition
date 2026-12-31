/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How a machine that tunnels goes into the ground and comes out of it.

#include "digpose.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-80s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


int const TURN = 12;			// Ticks in which it goes down on its nose,
int const SINK = 22;			// and in which it has sunk.
float const PACE = 1.0f / float(TURN);

struct Order { DigPose::Stage At; int Ticks; };

// The ticks of a machine that does this one after the other, from standing. The timer starts with a turn and then runs on, whatever follows.
std::vector<DigPose::Tick> Ticks_Of(std::vector<Order> const & orders)
{
	std::vector<DigPose::Tick> ticks(1);
	int timer = TURN;
	for (Order const & order : orders) {
		if (order.At == DigPose::GOES_IN || order.At == DigPose::COMES_OUT) {
			timer = 0;
		}
		for (int n = 0; n < order.Ticks; ++n) {
			ticks.push_back(DigPose::Step(ticks.back(), order.At, std::min(float(timer++) * PACE, 1.0f)));
		}
	}
	return(ticks);
}


struct Seen
{
	float Jump = 0.0f;			// The most it turns from one picture to the next, as a share of what its pace allows.
	float Low = 0.0f;
	float High = 0.0f;
	float Last = 0.0f;
};

// Seven pictures to a tick.
Seen Watch(std::vector<DigPose::Tick> const & ticks)
{
	Seen seen;
	float before = 0.0f;
	for (size_t n = 1; n < ticks.size(); ++n) {
		if (ticks[n].At == DigPose::UNDER) {
			before = (n + 1 < ticks.size()) ? ticks[n + 1].Tilt : before;		// Nobody sees it turn round down there.
			continue;
		}
		for (int k = 1; k <= 7; ++k) {
			float const tilt = DigPose::Between(ticks[n - 1], ticks[n], float(k) / 7.0f).Tilt;
			seen.Jump = std::max(seen.Jump, std::fabs(tilt - before) / (PACE / 7.0f));
			seen.Low = std::min(seen.Low, tilt);
			seen.High = std::max(seen.High, tilt);
			before = tilt;
		}
	}
	seen.Last = before;
	return(seen);
}


void Test_Whole_Way(void)
{
	std::vector<DigPose::Tick> const ticks = Ticks_Of({ { DigPose::GOES_IN, TURN + 1 }, { DigPose::SINKS, SINK }, { DigPose::UNDER, 40 },
		{ DigPose::RISES, SINK }, { DigPose::COMES_OUT, TURN + 1 }, { DigPose::LEVEL, 5 } });
	Seen const seen = Watch(ticks);
	Check(seen.Jump < 1.01f, "it goes down and comes up without a jump");
	Check(seen.High == 1.0f && seen.Low == -1.0f, "it goes in on its nose and comes up on its tail");
	Check(seen.Last == 0.0f && !ticks.back().Digs(), "and stands level again");

	// Tick 1 is the first of the turn, in which the timer has not run yet.
	Check(DigPose::Between(ticks[1], ticks[2], 0.1f).Tilt > 0.0f, "the first picture after the turn has begun shows it");
	Check(DigPose::Between(ticks[0], ticks[1], 0.1f).Digs, "the ground cuts it from the moment it may reach in");
	Check(!DigPose::Between(ticks[ticks.size() - 2], ticks.back(), 0.5f).Digs, "and lets go of it when it stands");

	bool even = true;
	for (int n = 1; n <= TURN; ++n) {
		float const first = DigPose::Between(ticks[size_t(n)], ticks[size_t(n) + 1], 0.25f).Tilt - DigPose::Between(ticks[size_t(n)], ticks[size_t(n) + 1], 0.0f).Tilt;
		float const later = DigPose::Between(ticks[size_t(n)], ticks[size_t(n) + 1], 1.0f).Tilt - DigPose::Between(ticks[size_t(n)], ticks[size_t(n) + 1], 0.75f).Tilt;
		even = even && std::fabs(first - later) < 1.0e-5f && first > 0.0f;
	}
	Check(even, "between two ticks it turns evenly and never stands still");
}


void Test_Called_Back(void)
{
	bool smooth = true;
	bool level = true;
	bool one_way = true;
	for (int after = 1; after <= TURN; ++after) {
		// The later it is called back the sooner the locomotor is done: after the last tick of the turn at once.
		std::vector<DigPose::Tick> const ticks = Ticks_Of({ { DigPose::GOES_IN, after }, { DigPose::CALLED_BACK, TURN - after }, { DigPose::LEVEL, TURN + 2 } });
		Seen const seen = Watch(ticks);
		smooth = smooth && seen.Jump < 1.01f;
		level = level && seen.Last == 0.0f && !ticks.back().Digs();
		for (size_t n = size_t(after) + 1; n < ticks.size(); ++n) {
			one_way = one_way && ticks[n].Tilt <= ticks[n - 1].Tilt;
		}
	}
	Check(smooth, "called back at any moment it does not jump");
	Check(level, "and comes level");
	Check(one_way, "without going down again on the way");

	Seen const again = Watch(Ticks_Of({ { DigPose::GOES_IN, 9 }, { DigPose::CALLED_BACK, 2 }, { DigPose::GOES_IN, TURN + 1 }, { DigPose::SINKS, 4 } }));
	Check(again.Jump < 1.01f && again.High == 1.0f, "sent down once more before it is level it goes on from there");
}


void Test_Turned_Round(void)
{
	Seen const up = Watch(Ticks_Of({ { DigPose::GOES_IN, TURN + 1 }, { DigPose::SINKS, 9 }, { DigPose::RISES, 9 }, { DigPose::COMES_OUT, TURN + 1 }, { DigPose::LEVEL, 2 } }));
	Check(up.Jump < 1.01f && up.Low == 0.0f && up.Last == 0.0f, "called back while it sinks it backs out as it went in");

	Seen const down = Watch(Ticks_Of({ { DigPose::UNDER, 3 }, { DigPose::RISES, 9 }, { DigPose::SINKS, 9 }, { DigPose::UNDER, 3 } }));
	Check(down.Jump < 1.01f && down.High == 0.0f, "sent down while it rises it goes back as it came");
}


void Test_Depth(void)
{
	double const way = 256.0;
	bool pace = true;
	bool deep = true;
	for (double sunk = 0.0; sunk <= way; sunk += 4.0) {
		pace = pace && DigPose::Depth(sunk, way, 120.0) == sunk;
		deep = deep && DigPose::Depth(sunk, way, 310.0) >= sunk;
	}
	Check(pace, "a short machine sinks as fast as the game has it");
	Check(deep, "a long one is never less deep than that");
	Check(DigPose::Depth(0.0, way, 310.0) == 0.0, "and begins on the ground");
	// The picture is up to two ticks of twelve leptons behind when the game hides it.
	Check(DigPose::Depth(way - 24.0, way, 310.0) >= 310.0, "nothing of a long one shows any more when it is hidden");
}


void Test_Cut(void)
{
	float const box[8][3] = { { -20, -9, 0 }, { 28, -9, 0 }, { -20, 9, 0 }, { 28, 9, 0 }, { -20, -9, 16 }, { 28, -9, 16 }, { -20, 9, 16 }, { 28, 9, 16 } };
	bool on_ground = true;
	bool all_of_it = true;
	bool whole = true;
	bool none = true;
	for (int step = 0; step <= 12; ++step) {
		double const tilt = double(step) / 12.0 * 1.5707963267948966;
		for (float const sunk : { -60.0f, 0.0f, 8.0f, 40.0f }) {
			float points[8][3];
			float over[8];
			auto const place = [&](double x, double y, double z, float (&at)[3]) {
				at[0] = float(x * std::cos(tilt) + z * std::sin(tilt));
				at[1] = float(y);
				at[2] = float(-x * std::sin(tilt) + z * std::cos(tilt)) - sunk;
			};
			for (int n = 0; n < 8; ++n) {
				place(box[n][0], box[n][1], box[n][2], points[n]);
				over[n] = points[n][2];
			}
			float cut[DigPose::Cut_Most(8)][3];
			int const count = DigPose::Cut_At_Ground(points, over, 8, cut);
			float lo[3] = { 1.0e9f, 1.0e9f, 1.0e9f };
			float hi[3] = { -1.0e9f, -1.0e9f, -1.0e9f };
			for (int n = 0; n < count; ++n) {
				on_ground = on_ground && cut[n][2] > -1.0e-3f;
				for (int k = 0; k < 3; ++k) {
					lo[k] = std::min(lo[k], cut[n][k]);
					hi[k] = std::max(hi[k], cut[n][k]);
				}
			}
			whole = whole && (sunk >= 0.0f || count == 8);
			none = none && (sunk < 40.0f || count == 0);

			// Every place of the box over the ground lies between them.
			for (int i = 0; i <= 24; ++i) {
				for (int j = 0; j <= 8; ++j) {
					float at[3];
					place(-20.0 + 48.0 * i / 24.0, 0.0, 16.0 * j / 8.0, at);
					for (int k = 0; k < 3 && at[2] > 0.0f; ++k) {
						all_of_it = all_of_it && at[k] > lo[k] - 1.0e-3f && at[k] < hi[k] + 1.0e-3f;
					}
				}
			}
		}
	}
	Check(on_ground, "what the ground leaves of a machine ends at the ground");
	Check(all_of_it, "and nothing over the ground is missing");
	Check(whole, "one in the air is left whole");
	Check(none, "and of one all under there is nothing");
}

}	// namespace


int main(void)
{
	Test_Whole_Way();
	Test_Called_Back();
	Test_Turned_Round();
	Test_Depth();
	Test_Cut();
	std::printf("%s\n", (Failures == 0) ? "all passed" : "FAILED");
	return((Failures == 0) ? 0 : 1);
}
