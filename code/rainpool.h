/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Rain pools: where puddles gather in heavy rain besides craters (low flat ground and dirt roads),
// and how full they are. Presentation only: nothing here is saved, hashed or read by the
// simulation, and no random numbers are used. The puddle's look is gputerrain.h GpuWaterLook
// PUDDLE_*; this header holds only the pure logic.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace RainPool {

// What a cell is for pooling.
enum Kind : uint8_t
{
	KIND_NONE = 0,		// Slopes, cliffs, water, pavement, grass, sand, rock, Tiberium ground: never pools.
	KIND_GROUND = 1,	// Flat bare ground: pools where it is low against its surroundings.
	KIND_DIRT_ROAD = 2	// A flat dirt road piece: its ruts hold water anywhere.
};

constexpr int8_t NO_HEIGHT = INT8_MIN;	// Height of a cell that is not on the map.

constexpr int REACH = 3;				// Cells either way along each axis the surroundings are read.
constexpr int ROWS = REACH + 1;			// A cell's value depends on the rows this far from it.
constexpr float RISE = 1.0f;			// A hollow this steep (levels per cell, both sides) counts as full.
constexpr float GAIN = 1.25f;			// The foot of a straight cliff (three of four axes hollow) comes out near full.
constexpr float SPREAD = 0.7f;			// Share of a hollow that reaches the level cells beside it: water spreads over the low ground.
constexpr float ROAD_BASE = 0.72f;		// A dirt road's value on level ground (the puddle threshold at full wetness is 0.62).

// How hard it must rain (falling rain 0..1: light rain is 0.41, a downpour 1) and how wet the ground must be.
constexpr float RAIN_LO = 0.55f;
constexpr float RAIN_HI = 0.90f;
constexpr float WET_LO = 0.35f;
constexpr float WET_HI = 0.85f;
// Easing in game frames (15 per second): pools fill over about 20 s of heavy rain and drain over about a minute.
constexpr float RISE_FRAMES = 300.0f;
constexpr float FALL_FRAMES = 900.0f;
constexpr int JUMP_FRAMES = 900;		// A clock jump of this many frames or more (or backwards) restarts at the target.
constexpr int LEVEL_STEPS = 64;			// The level is used in this many steps, so the field changes that often at most.


inline float Smooth(float lo, float hi, float v)
{
	float const t = std::clamp((v - lo) / (hi - lo), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}


/// How hollow the flat cell (x, y) lies, 0 level or raised .. 1: along each of the four axes the most of
/// (h[c + r] + h[c - r] - 2 h[c]) / (2 r) over r = 1 .. REACH, RISE counting full, and the mean of the axes.
inline float Hollow(int8_t const * heights, int n, int x, int y)
{
	static int const axis[4][2] = { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 1, -1 } };
	int const h = heights[x + y * n];
	if (h == NO_HEIGHT) {
		return 0.0f;
	}
	auto at = [&](int cx, int cy) {
		if (cx < 0 || cy < 0 || cx >= n || cy >= n) {
			return h;
		}
		int const v = heights[cx + cy * n];
		return (v == NO_HEIGHT) ? h : v;
	};
	float sum = 0.0f;
	for (int a = 0; a < 4; ++a) {
		float most = 0.0f;
		for (int r = 1; r <= REACH; ++r) {
			int const up = at(x + axis[a][0] * r, y + axis[a][1] * r) + at(x - axis[a][0] * r, y - axis[a][1] * r) - 2 * h;
			most = std::max(most, float(up) / float(2 * r));
		}
		sum += std::clamp(most / RISE, 0.0f, 1.0f);
	}
	return sum * 0.25f;
}


/// The hollow of (x, y) or, if more, SPREAD times that of a cell beside it at the same height.
inline float Hollow_Spread(int8_t const * heights, int n, int x, int y)
{
	float most = Hollow(heights, n, x, y);
	int const h = heights[x + y * n];
	for (int dy = -1; dy <= 1; ++dy) {
		for (int dx = -1; dx <= 1; ++dx) {
			int const cx = x + dx;
			int const cy = y + dy;
			if ((dx == 0 && dy == 0) || cx < 0 || cy < 0 || cx >= n || cy >= n || heights[cx + cy * n] != h) {
				continue;
			}
			most = std::max(most, SPREAD * Hollow(heights, n, cx, cy));
		}
	}
	return most;
}


/// The cell's pool value 0 .. 255 when the pools are full: 0 where nothing pools.
inline uint8_t Potential(uint8_t const * kinds, int8_t const * heights, int n, int x, int y)
{
	if (x < 0 || y < 0 || x >= n || y >= n) {
		return 0;
	}
	uint8_t const kind = kinds[x + y * n];
	if (kind == KIND_NONE) {
		return 0;
	}
	float value = GAIN * Hollow_Spread(heights, n, x, y);
	if (kind == KIND_DIRT_ROAD) {
		value = std::max(value, ROAD_BASE);
	}
	return uint8_t(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
}


/// How full the pools want to be, 0 .. 1, for this much falling rain on ground this wet.
inline float Target(float wet, float rain)
{
	return Smooth(RAIN_LO, RAIN_HI, rain) * Smooth(WET_LO, WET_HI, wet);
}


struct Easer
{
	float Level = 0.0f;
	int Frame = -1;
};


/// Steps the pool level toward its target on the game frame counter (still while paused). Drying ground caps it.
inline void Step(Easer & e, float wet, float rain, int frame)
{
	float const target = Target(wet, rain);
	float const cap = Smooth(WET_LO, WET_HI, wet);
	if (e.Frame < 0 || frame < e.Frame || frame - e.Frame >= JUMP_FRAMES) {
		e.Level = target;
	} else if (frame > e.Frame) {
		float const tau = (target > e.Level) ? RISE_FRAMES : FALL_FRAMES;
		e.Level += (target - e.Level) * (1.0f - std::exp(-float(frame - e.Frame) / tau));
	}
	e.Level = std::clamp(std::min(e.Level, cap), 0.0f, 1.0f);
	if (e.Level < 0.002f && target <= 0.0f) {
		e.Level = 0.0f;
	}
	e.Frame = frame;
}


/// The level in whole steps (0 .. LEVEL_STEPS).
inline int Level_Step(float level)
{
	return int(std::clamp(level, 0.0f, 1.0f) * float(LEVEL_STEPS) + 0.5f);
}


/// What the water field's puddle channel holds for a cell: its potential at this level step.
inline uint8_t Field_Value(uint8_t potential, int level_step)
{
	return uint8_t((int(potential) * std::clamp(level_step, 0, LEVEL_STEPS) + LEVEL_STEPS / 2) / LEVEL_STEPS);
}

}	// namespace RainPool
