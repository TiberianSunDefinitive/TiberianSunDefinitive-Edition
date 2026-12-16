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
#include <cstdint>

/*
 * The paddle-and-ball rules of the main menu's hidden duel (shellduel.cpp, docs:
 * modernization/docs/menu_duel.md). Shell code only: it owns its own random generator, reads
 * no game state and is never saved. Free of engine types so tests/menuduel can run it.
 *
 * Units are the shell's 3840 x 2160 design units and seconds. The field is FIELD_W by FIELD_H
 * with the origin at its top left; EVA's paddle is on the left, CABAL's on the right.
 */
namespace MenuDuel
{
	float const FIELD_W = 3200.0f;
	float const FIELD_H = 1440.0f;
	float const PADDLE_INSET = 60.0f;		// From the field's edge to the paddle's outer face.
	float const PADDLE_THICK = 28.0f;
	float const PADDLE_HALF = 120.0f;
	float const PADDLE_SPEED = 1150.0f;		// Followers and the player move at most this fast.
	float const BALL_R = 18.0f;
	float const SERVE_SPEED = 1300.0f;
	float const SPEEDUP = 1.07f;			// Per paddle return.
	float const MAX_SPEED = 3600.0f;
	float const MAX_BOUNCE_DEG = 55.0f;
	float const SERVE_DELAY = 1.1f;
	float const MATCH_DELAY = 4.0f;			// The winner's score stays up this long before 0 : 0.
	float const STEP = 1.0f / 240.0f;		// Fixed step, short enough that the ball cannot pass through a paddle.
	int const WIN_SCORE = 9;
	int const TIRED_RALLY = 24;				// From this return on a follower always misses, so every rally ends.

	enum SideType : int
	{
		SIDE_EVA = 0,
		SIDE_CABAL = 1
	};

	enum EventType : int
	{
		EVENT_NONE = 0,
		EVENT_RETURN,		// A paddle sent the ball back; Side is the paddle's.
		EVENT_POINT,		// Side scored.
		EVENT_MATCH,		// Side scored its WIN_SCORE-th point.
		EVENT_RESET		// The match ended and the score is back to 0 : 0.
	};

	struct Event
	{
		EventType Type = EVENT_NONE;
		int Side = SIDE_EVA;
	};

	struct State
	{
		float BallX = FIELD_W / 2.0f;
		float BallY = FIELD_H / 2.0f;
		float VelX = 0.0f;
		float VelY = 0.0f;
		float PaddleY[2] = {FIELD_H / 2.0f, FIELD_H / 2.0f};
		float Aim[2] = {0.0f, 0.0f};		// Each follower's error: where on its paddle it tries to meet the ball.
		int Score[2] = {0, 0};
		int Rally = 0;						// Returns since the serve.
		float Wait = SERVE_DELAY;			// Seconds until the next serve; the ball is still meanwhile.
		bool MatchOver = false;
		int ServeTo = SIDE_CABAL;
		uint32_t Seed = 0x9E3779B9u;
	};

	inline uint32_t Next(State & s)
	{
		uint32_t x = s.Seed != 0 ? s.Seed : 0x9E3779B9u;
		x ^= x << 13;
		x ^= x >> 17;
		x ^= x << 5;
		s.Seed = x;
		return(x);
	}


	// A uniform number in [lo, hi).
	inline float Range(State & s, float lo, float hi)
	{
		return(lo + (hi - lo) * (float)(Next(s) >> 8) / 16777216.0f);
	}


	inline float Paddle_Face(int side)
	{
		return(side == SIDE_EVA ? PADDLE_INSET + PADDLE_THICK : FIELD_W - PADDLE_INSET - PADDLE_THICK);
	}


	// The follower usually meets the ball somewhere on its paddle and sometimes just past the
	// end of it; past TIRED_RALLY returns it always aims past the end.
	inline void Pick_Aim(State & s, int side)
	{
		float reach = PADDLE_HALF + BALL_R;
		if (s.Rally >= TIRED_RALLY) {
			s.Aim[side] = (Next(s) & 1 ? 1.0f : -1.0f) * Range(s, reach + 10.0f, reach + 80.0f);
		} else {
			float spread = reach * (0.85f + 0.02f * (float)s.Rally);
			s.Aim[side] = Range(s, -spread, spread);
		}
	}


	inline void Serve(State & s)
	{
		float angle = Range(s, -30.0f, 30.0f) * 3.14159265f / 180.0f;
		float dir = s.ServeTo == SIDE_EVA ? -1.0f : 1.0f;
		s.BallX = FIELD_W / 2.0f;
		s.BallY = Range(s, FIELD_H * 0.3f, FIELD_H * 0.7f);
		s.VelX = dir * SERVE_SPEED * std::cos(angle);
		s.VelY = SERVE_SPEED * std::sin(angle);
		s.Rally = 0;
		Pick_Aim(s, SIDE_EVA);
		Pick_Aim(s, SIDE_CABAL);
	}


	inline void Reset(State & s, uint32_t seed)
	{
		s = State();
		s.Seed = seed != 0 ? seed : 0x9E3779B9u;
		s.ServeTo = (Next(s) & 1) ? SIDE_EVA : SIDE_CABAL;
	}


	inline void Move_Paddle(State & s, int side, float dir, float dt)
	{
		dir = std::clamp(dir, -1.0f, 1.0f);
		s.PaddleY[side] = std::clamp(s.PaddleY[side] + dir * PADDLE_SPEED * dt, PADDLE_HALF, FIELD_H - PADDLE_HALF);
	}


	// The follower moves toward where it means to meet the ball while the ball comes its way,
	// and back toward the middle while it goes away.
	inline void Follow(State & s, int side, float dt)
	{
		bool coming = (side == SIDE_EVA) ? s.VelX < 0.0f : s.VelX > 0.0f;
		float target = (coming && s.Wait <= 0.0f) ? s.BallY - s.Aim[side] : FIELD_H / 2.0f;
		// Near a wall the paddle cannot reach a point outside the field, so the error goes the other way.
		if (target < PADDLE_HALF || target > FIELD_H - PADDLE_HALF) {
			if (coming && s.Wait <= 0.0f) target = s.BallY + s.Aim[side];
		}
		float gap = target - s.PaddleY[side];
		float most = PADDLE_SPEED * dt;
		Move_Paddle(s, side, std::clamp(gap / std::max(most, 1e-6f), -1.0f, 1.0f), dt);
	}


	/*
	 * Advances one fixed STEP. player is EVA's paddle direction from the keys (-1 up, +1 down,
	 * 0 still) when the player holds it; pass player_active false to let the follower drive it.
	 * Returns what happened in the step, at most one event.
	 */
	inline Event Step(State & s, bool player_active, float player)
	{
		float const dt = STEP;
		Event event;

		if (player_active) {
			Move_Paddle(s, SIDE_EVA, player, dt);
		} else {
			Follow(s, SIDE_EVA, dt);
		}
		Follow(s, SIDE_CABAL, dt);

		if (s.Wait > 0.0f) {
			s.Wait -= dt;
			if (s.Wait <= 0.0f) {
				if (s.MatchOver) {
					s.MatchOver = false;
					s.Score[0] = 0;
					s.Score[1] = 0;
					event.Type = EVENT_RESET;
				}
				Serve(s);
			}
			return(event);
		}

		s.BallX += s.VelX * dt;
		s.BallY += s.VelY * dt;

		if (s.BallY < BALL_R) {
			s.BallY = BALL_R + (BALL_R - s.BallY);
			s.VelY = std::fabs(s.VelY);
		} else if (s.BallY > FIELD_H - BALL_R) {
			s.BallY = (FIELD_H - BALL_R) - (s.BallY - (FIELD_H - BALL_R));
			s.VelY = -std::fabs(s.VelY);
		}
		s.BallY = std::clamp(s.BallY, BALL_R, FIELD_H - BALL_R);

		for (int side = 0; side < 2; side++) {
			bool coming = (side == SIDE_EVA) ? s.VelX < 0.0f : s.VelX > 0.0f;
			if (!coming) continue;
			float face = Paddle_Face(side);
			float edge = (side == SIDE_EVA) ? s.BallX - BALL_R : s.BallX + BALL_R;
			float prev = edge - s.VelX * dt;
			bool crossed = (side == SIDE_EVA) ? (edge <= face && prev >= face - 1.0f) : (edge >= face && prev <= face + 1.0f);
			float offset = s.BallY - s.PaddleY[side];
			if (crossed && std::fabs(offset) <= PADDLE_HALF + BALL_R) {
				float speed = std::min(std::sqrt(s.VelX * s.VelX + s.VelY * s.VelY) * SPEEDUP, MAX_SPEED);
				float angle = std::clamp(offset / (PADDLE_HALF + BALL_R), -1.0f, 1.0f) * MAX_BOUNCE_DEG * 3.14159265f / 180.0f;
				float dir = (side == SIDE_EVA) ? 1.0f : -1.0f;
				s.VelX = dir * speed * std::cos(angle);
				s.VelY = speed * std::sin(angle);
				s.BallX = (side == SIDE_EVA) ? face + BALL_R : face - BALL_R;
				s.Rally++;
				Pick_Aim(s, side ^ 1);
				event.Type = EVENT_RETURN;
				event.Side = side;
				return(event);
			}
		}

		int scorer = -1;
		if (s.BallX < -BALL_R) {
			scorer = SIDE_CABAL;
		} else if (s.BallX > FIELD_W + BALL_R) {
			scorer = SIDE_EVA;
		}
		if (scorer >= 0) {
			s.Score[scorer]++;
			s.ServeTo = scorer ^ 1;
			s.BallX = std::clamp(s.BallX, -BALL_R, FIELD_W + BALL_R);
			s.VelX = 0.0f;
			s.VelY = 0.0f;
			event.Side = scorer;
			if (s.Score[scorer] >= WIN_SCORE) {
				s.MatchOver = true;
				s.Wait = MATCH_DELAY;
				event.Type = EVENT_MATCH;
			} else {
				s.Wait = SERVE_DELAY;
				event.Type = EVENT_POINT;
			}
		}
		return(event);
	}

	// The menu opens the duel after OPEN_CLICKS clicks in a row on its hit, each within OPEN_GAP_MS of the last.
	int const OPEN_CLICKS = 10;
	uint32_t const OPEN_GAP_MS = 1500;

	// The run of clicks after one more at now (milliseconds, a wrapping tick count).
	inline int Count_Click(int clicks, uint32_t last, uint32_t now)
	{
		return((clicks > 0 && now - last <= OPEN_GAP_MS) ? clicks + 1 : 1);
	}
}
