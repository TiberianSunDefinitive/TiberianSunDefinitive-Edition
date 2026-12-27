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

// The mist at the foot of a waterfall (gputerrain.cpp, fs_waterfx.sc kind 2). Every cell of a fall's lower rows (the
// rows that paint the plunge foam) sends a few puffs of spray out over the pool. A puff is a function of the game clock
// alone, so the mist keeps no state, stands still while the game is paused, follows the game speed and looks the same
// on every machine. Render-only: nothing here reaches the simulation.
namespace FallMist
{
	constexpr int PUFFS = 4;				// Puffs per source cell at any moment.
	constexpr float LIFE = 7.0f;			// A puff's life, game seconds (0.8 to 1.25 times this).
	constexpr float SIZE = 36.0f;			// Radius at birth, ground px (world px at every zoom).
	constexpr float GROW = 0.8f;			// Radius gained over the life, share of the birth radius.
	constexpr float FLAT = 0.5f;			// Height over width of a puff on the 2:1 ground.
	constexpr float RISE = 30.0f;			// Height gained over the life, px.
	constexpr float SPREAD = 0.9f;			// Birth points spread over this share of the source cell.
	constexpr float START = 0.25f;			// Birth points sit this far downstream of the cell centre, cells.
	constexpr float DRIFT = 0.20f;			// Out over the pool, cells per game second (slowing as the puff thins).
	constexpr float WIND = 0.08f;			// With the wind, cells per game second at no gust (twice that in a gale).
	constexpr float OPACITY = 0.28f;		// A puff's opacity at its peak.
	constexpr float IRREGULARITY = 0.6f;	// Ragged outline, as a mist bank's wisps (atmosphere.h BANK_IRREGULARITY 0.5), a little more.
	constexpr float BILLOW = 0.006f;		// How fast a puff's noise churns, per game frame (fs_waterfx.sc).

	// A source cell: its centre and the way downstream (cell axes, unit or zero), and a fixed number of its own.
	struct Source
	{
		float X = 0.0f;
		float Y = 0.0f;
		float DirX = 0.0f;
		float DirY = 0.0f;
		uint32_t Seed = 0;
	};

	/*
	 * Where the water of a mountain comes down into its pool (a block of tiles; [Mountains] of the theatre's control file, kinds fall and
	 * spring). All cells of a block stand at the level of the ground, so their heights tell nothing; their art does. The pool of a fall is
	 * water, and the plunge is painted on it. A spring of liquid Tiberium has no water, and its pool lies on the front half of the block.
	 */
	enum PlungeType : uint8_t { PLUNGE_NONE, PLUNGE_WATER, PLUNGE_STEAM };

	constexpr float PLUNGE_WHITE = 0.20f;	// The share of white water in the art of a cell where it falls,
	constexpr float PLUNGE_GREEN = 0.30f;	// that of liquid Tiberium.

	/// How much an unlit colour of the art (0 .. 1 a channel) is that of liquid Tiberium.
	inline float Liquid_Likeness(float r, float g, float b)
	{
		return (g > 0.45f && g > 1.3f * b && g > 1.15f * r) ? 1.0f : 0.0f;
	}

	/// has_pool: the block has cells of water. is_water: this one is. x, y: its place in a block that is width cells wide.
	inline PlungeType Mountain_Plunge(bool has_pool, bool is_water, float white, float green, int x, int y, int width)
	{
		if (has_pool) {
			return (is_water && white >= PLUNGE_WHITE) ? PLUNGE_WATER : PLUNGE_NONE;
		}
		return (x + y >= width && green >= PLUNGE_GREEN) ? PLUNGE_STEAM : PLUNGE_NONE;
	}

	struct Puff
	{
		float X = 0.0f;			// Ground position, cells.
		float Y = 0.0f;
		float Rise = 0.0f;		// Above the pool, px.
		float Radius = 0.0f;	// Ground px.
		float Alpha = 0.0f;
		float Seed = 0.0f;		// 0 .. 1, the noise of its outline.
	};

	inline uint32_t Hash(uint32_t a, uint32_t b)
	{
		uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
		h ^= h >> 16;
		h *= 0x85EBCA6Bu;
		h ^= h >> 13;
		h *= 0xC2B2AE35u;
		h ^= h >> 16;
		return(h);
	}

	inline float Unit(uint32_t h)
	{
		return(static_cast<float>(h >> 8) * (1.0f / 16777216.0f));
	}

	inline float Smooth(float e0, float e1, float x)
	{
		float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
		return(t * t * (3.0f - 2.0f * t));
	}

	// A source's fixed number from its cell, so a rebuilt list keeps every puff where it was.
	inline uint32_t Cell_Seed(int x, int y)
	{
		return(Hash(static_cast<uint32_t>(x) * 0x10001u, static_cast<uint32_t>(y) + 0x3C6EF372u));
	}

	// Puff k (0 .. PUFFS - 1) of a source at a game time in seconds. wind_x, wind_y: the wind on the ground in cell axes
	// (unit, or zero for none); gust 0 .. 1.
	inline Puff Puff_At(Source const & s, int k, double seconds, float wind_x, float wind_y, float gust)
	{
		uint32_t const h = Hash(s.Seed, static_cast<uint32_t>(k) + 1u);
		float const life = LIFE * (0.8f + 0.45f * Unit(Hash(h, 1u)));
		// The puffs of a source are spread evenly over a life, each a little off its share.
		double const u = std::max(seconds, 0.0) / static_cast<double>(life)
			+ (static_cast<double>(k) + 0.6 * static_cast<double>(Unit(Hash(h, 2u)))) / static_cast<double>(PUFFS);
		double const cycle = std::floor(u);
		float const age = static_cast<float>(u - cycle);
		uint32_t const hc = Hash(h, static_cast<uint32_t>(static_cast<int64_t>(cycle)));
		float const lived = age * life;
		float const out = START + DRIFT * lived * (1.0f - 0.35f * age);
		float const blow = WIND * (1.0f + std::clamp(gust, 0.0f, 1.0f)) * lived;
		Puff p;
		p.X = s.X + (Unit(Hash(hc, 3u)) - 0.5f) * SPREAD + s.DirX * out + wind_x * blow;
		p.Y = s.Y + (Unit(Hash(hc, 4u)) - 0.5f) * SPREAD + s.DirY * out + wind_y * blow;
		float const up = 1.0f - (1.0f - age) * (1.0f - age);
		p.Rise = 3.0f + RISE * up * (0.7f + 0.6f * Unit(Hash(hc, 5u)));
		p.Radius = SIZE * (0.8f + 0.4f * Unit(Hash(hc, 6u))) * (1.0f + GROW * std::sqrt(age));
		p.Alpha = OPACITY * Smooth(0.0f, 0.15f, age) * (1.0f - Smooth(0.4f, 1.0f, age)) * (0.75f + 0.25f * Unit(Hash(hc, 7u)));
		p.Seed = Unit(Hash(hc, 8u));
		return(p);
	}

	/*
	 * The wind for Puff_At. screen_x, screen_y: a direction on the ground in screen axes (x right, y down the screen, as
	 * GpuTerrainView WindX/WindY). A step of (dx, dy) cells shows on the ground as (dx - dy, dx + dy) in screen axes, so the
	 * cell step that shows as the given direction is ((x + y) / 2, (y - x) / 2), normalised here. Zero for no wind.
	 */
	inline void Wind_To_Cells(float screen_x, float screen_y, float & cell_x, float & cell_y)
	{
		float const cx = screen_x + screen_y;
		float const cy = screen_y - screen_x;
		float const l = std::sqrt(cx * cx + cy * cy);
		cell_x = (l > 0.001f) ? cx / l : 0.0f;
		cell_y = (l > 0.001f) ? cy / l : 0.0f;
	}

	constexpr float OVER_LAND = 0.2f;		// A puff over ground that is no pool keeps this share of its opacity.

	/*
	 * How much of a puff stands over the pool: the pool share of the four cells around its ground point (x, y in cells),
	 * blended by distance, so a puff drifting off the pool onto the rock beside the falls or onto the bank fades out
	 * smoothly instead of veiling it. pool(cx, cy) gives a cell's pool share 0 .. 1 (water, the pool's shore pieces, a
	 * fall's lower rows). Returns the factor for the puff's opacity, OVER_LAND .. 1.
	 */
	template <typename Pool>
	inline float Over_Pool(float x, float y, Pool pool)
	{
		float const fx = x - 0.5f;
		float const fy = y - 0.5f;
		float const x0 = std::floor(fx);
		float const y0 = std::floor(fy);
		float const tx = fx - x0;
		float const ty = fy - y0;
		int const ix = static_cast<int>(x0);
		int const iy = static_cast<int>(y0);
		float const top = pool(ix, iy) * (1.0f - tx) + pool(ix + 1, iy) * tx;
		float const bottom = pool(ix, iy + 1) * (1.0f - tx) + pool(ix + 1, iy + 1) * tx;
		float const share = std::clamp(top * (1.0f - ty) + bottom * ty, 0.0f, 1.0f);
		return(OVER_LAND + (1.0f - OVER_LAND) * Smooth(0.0f, 1.0f, share));
	}

	// The furthest a puff's centre gets from its source's centre, cells.
	inline float Reach(void)
	{
		float const lived = LIFE * 1.25f;
		return(SPREAD * 0.7072f + START + DRIFT * lived + WIND * 2.0f * lived);
	}
}
