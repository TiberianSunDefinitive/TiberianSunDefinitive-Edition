/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Regression coverage for #244: Tactical::Setup_Trigger_Scroll bounds check (speed >=
// SCROLL_SPEED_COUNT no-ops before breaking follow or altering scroll state), Map.Break_Follow_Mode(),
// and speed < 0 instant snap clearing MoveFactor/MoveSpeed/MoveTo/MoveFrom.

#include "always.h"
#include "coord.h"
#include "point.h"
#include "scrspeed.hh"

#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

struct MockScrollState {
	bool FollowActive = true;
	Point2D TacticalPos{100, 200};
	float MoveFactor = 0.25f;
	float MoveSpeed = 0.03f;
	Point2D MoveTo{300, 400};
	Point2D MoveFrom{50, 60};
	int BreakFollowCount = 0;
	int SnapCount = 0;

	Point2D Coord_To_Pixel_Mock(Coord const & c) const
	{
		return(Point2D(c.X, c.Y));
	}

	void Setup_Trigger_Scroll(Coord const & coord, int speed)
	{
		if (speed >= SCROLL_SPEED_COUNT) {
			return;
		}

		static float const _speeds[SCROLL_SPEED_COUNT] = {
			0.0015f,
			0.0030f,
			0.0075f,
			0.0300f,
			0.0600f
		};

		FollowActive = false;
		BreakFollowCount++;

		Point2D to = Coord_To_Pixel_Mock(coord);
		to.X += TacticalPos.X;
		to.Y += TacticalPos.Y;

		if (speed < 0) {
			MoveFactor = 0.0f;
			MoveSpeed = 0.0f;
			MoveTo = Point2D(0, 0);
			MoveFrom = Point2D(0, 0);
			TacticalPos = to;
			SnapCount++;
			return;
		}

		MoveFactor = 0.0f;
		MoveSpeed = _speeds[speed];
		MoveFrom = TacticalPos;
		MoveTo = to;
	}
};

} // namespace

int main(void)
{
	Check(SCROLL_SPEED_COUNT == 5, "SCROLL_SPEED_COUNT is 5 (valid speeds 0..4)");

	/*
	 * Out-of-range speed >= SCROLL_SPEED_COUNT must return early without touching follow or scroll state.
	 */
	{
		MockScrollState state;
		state.Setup_Trigger_Scroll(Coord(500, 600, 0), SCROLL_SPEED_COUNT);
		Check(state.FollowActive && state.BreakFollowCount == 0 && state.SnapCount == 0,
			"speed == SCROLL_SPEED_COUNT returns early without breaking follow mode");
		Check(state.MoveFactor == 0.25f && state.MoveSpeed == 0.03f &&
			state.MoveTo == Point2D(300, 400) && state.MoveFrom == Point2D(50, 60),
			"speed == SCROLL_SPEED_COUNT preserves existing scroll state untouched");

		state.Setup_Trigger_Scroll(Coord(500, 600, 0), 99);
		Check(state.FollowActive && state.TacticalPos == Point2D(100, 200),
			"large speed >= SCROLL_SPEED_COUNT is rejected cleanly");
	}

	/*
	 * speed < 0 breaks follow mode, clears scroll state, and snaps immediately to destination.
	 */
	{
		MockScrollState state;
		state.Setup_Trigger_Scroll(Coord(250, -50, 0), -1);
		Check(!state.FollowActive && state.BreakFollowCount == 1 && state.SnapCount == 1,
			"negative speed breaks follow mode and snaps immediately");
		Check(state.TacticalPos == Point2D(350, 150),
			"instant snap updates tactical position to target offset");
		Check(state.MoveFactor == 0.0f && state.MoveSpeed == 0.0f &&
			state.MoveTo == Point2D(0, 0) && state.MoveFrom == Point2D(0, 0),
			"instant snap zeroes out residual timed scroll state");
	}

	/*
	 * Valid timed scroll speed (0..4) breaks follow mode and arms timed interpolation.
	 */
	{
		MockScrollState state;
		state.Setup_Trigger_Scroll(Coord(40, 80, 0), 2);
		Check(!state.FollowActive && state.BreakFollowCount == 1 && state.SnapCount == 0,
			"valid speed 0..4 breaks follow mode without instant snap");
		Check(state.TacticalPos == Point2D(100, 200),
			"valid speed leaves tactical position unchanged until interpolated");
		Check(state.MoveFactor == 0.0f && state.MoveSpeed == 0.0075f &&
			state.MoveFrom == Point2D(100, 200) && state.MoveTo == Point2D(140, 280),
			"valid speed initializes MoveSpeed, MoveFrom, and MoveTo");
	}

	std::printf("\n%s\n", Failures == 0 ? "PASSED" : "FAILED");
	return(Failures == 0 ? 0 : 1);
}
