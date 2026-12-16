/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The paddle-and-ball rules of the main menu duel, and the clicks on the holotable menu that open it.

#include "holocolumn.h"
#include "menuduel.h"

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

}


int main()
{
	using namespace MenuDuel;

	bool inside = true;
	bool always_scores = true;
	bool score_bounded = true;
	bool wrapped = true;
	bool rallies = false;
	int longest = 0;
	int const seconds_per_point = 120;

	for (uint32_t seed = 1; seed <= 200; seed++) {
		State s;
		Reset(s, seed * 2654435761u);
		int points = 0;
		int resets = 0;
		long long since = 0;
		long long const limit = (long long)(seconds_per_point / STEP);
		long long const steps = (long long)(seed <= 20 ? 1800.0f / STEP : 120.0f / STEP);
		for (long long i = 0; i < steps; i++) {
			// Some runs let a stand-in player hold EVA's paddle still for a while.
			bool player = (seed % 7 == 0) && (i / 2400) % 3 == 1;
			Event e = Step(s, player, 0.0f);
			since++;
			if (s.BallY < BALL_R - 0.01f || s.BallY > FIELD_H - BALL_R + 0.01f
				|| s.BallX < -BALL_R - 0.01f || s.BallX > FIELD_W + BALL_R + 0.01f) {
				inside = false;
			}
			for (int side = 0; side < 2; side++) {
				if (s.Score[side] < 0 || s.Score[side] > WIN_SCORE) score_bounded = false;
				if (s.PaddleY[side] < PADDLE_HALF - 0.01f || s.PaddleY[side] > FIELD_H - PADDLE_HALF + 0.01f) inside = false;
			}
			if (e.Type == EVENT_RETURN) {
				longest = std::max(longest, s.Rally);
				if (s.Rally >= 4) rallies = true;
			}
			if (e.Type == EVENT_POINT || e.Type == EVENT_MATCH) {
				points++;
				since = 0;
				if (e.Type == EVENT_MATCH && s.Score[e.Side] != WIN_SCORE) wrapped = false;
			}
			if (e.Type == EVENT_RESET) {
				resets++;
				if (s.Score[0] != 0 || s.Score[1] != 0) wrapped = false;
			}
			if (since > limit) {
				always_scores = false;
				break;
			}
		}
		if (seed <= 20 && resets == 0) wrapped = false;
		(void)points;
	}

	Check(inside, "the ball and the paddles stay in the field");
	Check(always_scores, "a point is scored within two minutes, every time");
	Check(score_bounded, "a score never passes 9");
	Check(wrapped, "a match ends at 9 and the score starts again from 0 : 0");
	Check(rallies, "the followers return the ball several times in a rally");
	Check(longest <= TIRED_RALLY + 1, "no follower rally outlasts the tired limit");

	State a;
	State b;
	Reset(a, 1234);
	Reset(b, 1234);
	bool same = true;
	for (int i = 0; i < 20000; i++) {
		Step(a, false, 0.0f);
		Step(b, false, 0.0f);
		if (a.BallX != b.BallX || a.BallY != b.BallY) same = false;
	}
	Check(same, "the same seed plays the same duel");

	State fast;
	Reset(fast, 99);
	float top = 0.0f;
	for (int i = 0; i < 200000; i++) {
		Step(fast, false, 0.0f);
		top = std::max(top, std::sqrt(fast.VelX * fast.VelX + fast.VelY * fast.VelY));
	}
	Check(top > SERVE_SPEED * 1.2f && top <= MAX_SPEED + 0.5f, "the ball speeds up in a rally and never passes its top speed");

	// Ten clicks in a row open the duel, each within 1.5 s of the last; a slower click starts the count again.
	int clicks = 0;
	uint32_t last = 0;
	uint32_t now = 0xFFFFF000u;	// across the tick count's wrap
	for (int i = 0; i < 9; i++) {
		clicks = Count_Click(clicks, last, now);
		last = now;
		now += 1400;
	}
	Check(clicks == 9, "nine quick clicks do not open the duel");
	Check(Count_Click(clicks, last, now) == OPEN_CLICKS, "the tenth quick click opens the duel");
	Check(Count_Click(clicks, last, last + OPEN_GAP_MS + 1) == 1, "a click after more than 1.5 s starts the count again");
	Check(Count_Click(0, last, last + 10) == 1, "the first click counts one");

	HoloColumn::RectType const hit = HoloColumn::Stack_Cell(HoloColumn::DUEL_CELL);
	HoloColumn::RectType const stack = HoloColumn::Stack_Rect();
	HoloColumn::RectType const profile = HoloColumn::Stack_Cell(HoloColumn::CELL_PROFILE);
	Check(HoloColumn::DUEL_CELL == HoloColumn::CELL_ANNOUNCER, "the duel is hit on the announcer cell");
	Check(hit.X == 2261.0f && hit.Y == 96.0f && hit.W == 256.0f && hit.H == 112.0f, "the announcer cell is 1130.5-1258.5 x 48-104 CSS");
	Check(hit.X >= stack.X && hit.X + hit.W <= stack.X + stack.W, "the duel's hit lies inside the profile stack");
	Check(hit.X + hit.W <= profile.X, "the duel's hit does not overlap the profile picker's cell");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
