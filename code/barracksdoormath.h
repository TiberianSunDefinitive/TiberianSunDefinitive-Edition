/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "meshrigs.h"

#include <algorithm>
#include <cmath>

/*
 * The door of the GDI barracks: two leaves that slide into the walls beside the passage, and the way of a soldier who comes out of it. Mesh
 * units: x to cell east, y to cell north, z up. No engine types; barracksdoor.h reads the game.
 */
namespace BarracksDoorMath
{

inline constexpr float TRAVEL = 2.72f;			// How far a leaf goes.
inline constexpr float OPENS = 0.28f;			// Seconds.
inline constexpr float HOLDS = 0.25f;
inline constexpr float SHUTS = 0.35f;


// How far the door is open.
struct Leaves
{
	float Way = 0.0f;
	float Hold = 0.0f;

	/*
	 * game: seconds of the game since the last picture; seen: of them, those that also passed on the wall (RenderInterp::Seen_Seconds). It
	 * opens with the game, or at the fast speeds soldiers would run through a shut door. It stays open and shuts in seen time.
	 */
	void Step(float game, float seen, bool passes)
	{
		if (!(game >= 0.0f) || game > 0.5f) {
			// It was out of view.
			Way = passes ? 1.0f : 0.0f;
			Hold = passes ? HOLDS : 0.0f;
		} else if (passes) {
			Way = std::min(Way + game / OPENS, 1.0f);
			Hold = HOLDS;
		} else {
			float const rest = seen - Hold;
			Hold = std::max(-rest, 0.0f);
			if (rest > 0.0f) Way = std::max(Way - rest / SHUTS, 0.0f);
		}
	}

	float Exit(void) const { return GpuMeshRigs::Ease(Way); }
};


/*
 * A soldier who has been trained appears beside the passage, inside the model of the slide, and walks to the cell south of it. He is drawn on
 * the ramp in front of the door instead and comes back to his own way as he walks. Men are drawn about four times as tall as the door, so
 * he starts before it and not behind it.
 */
inline constexpr float APPEARS_X = 16.97f;		// Where he is then in the game.
inline constexpr float APPEARS_Y = -33.94f;
inline constexpr float MIDDLE_X = 8.61f;		// The middle of the ramp,
inline constexpr float START_Y = -31.5f;		// and where he is drawn first.
inline constexpr float BACK = 19.0f;			// From here on he is on his own way.
inline constexpr float THROUGH = 13.0f;		// He no longer hides the door.
inline constexpr float SLAB = 0.84f;			// How high the passage lies; from here the ramp goes down to the ground here.
inline constexpr float RAMP_TOP = -35.10f;
inline constexpr float RAMP_FOOT = -44.55f;

struct Place
{
	float X = 0.0f, Y = 0.0f;	// From his own place.
	float Up = 0.0f;			// Over the ground.
	float Turn = 0.0f;			// From the way he walks in the game, radians counter-clockwise.
};

inline float Walked(float y)
{
	return std::max(APPEARS_Y - y, 0.0f);
}

// x, y: his own place. late: 0, or up to 1 for one who has not got on and is brought back all the same.
inline Place Comes_Out(float x, float y, float late)
{
	auto const at = [late](float px, float py) {
		float const walked = Walked(py);
		float const own = std::max(GpuMeshRigs::Ease((walked - 1.0f) / (BACK - 1.0f)), GpuMeshRigs::Ease(late));
		float const ramp = START_Y - walked;
		Place place;
		place.X = (MIDDLE_X - px) * (1.0f - own);
		place.Y = (ramp - py) * (1.0f - own);
		place.Up = SLAB * std::clamp((py + place.Y - RAMP_FOOT) / (RAMP_TOP - RAMP_FOOT), 0.0f, 1.0f) * (1.0f - own);
		return place;
	};
	Place place = at(x, y);
	if (Walked(y) >= BACK || late >= 1.0f) return place;
	// He goes 1 to the south and a third to the east from where he appears to the middle of the next cell.
	Place const next = at(x + 0.167f, y - 0.5f);
	float const own_way = std::atan2(-0.5f, 0.167f);
	place.Turn = std::remainder(std::atan2(next.Y - 0.5f - place.Y, next.X + 0.167f - place.X) - own_way, GpuMeshRigs::TURN);
	return place;
}

}	// namespace BarracksDoorMath
