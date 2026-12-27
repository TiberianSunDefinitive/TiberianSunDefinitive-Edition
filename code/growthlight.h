/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "motionmap.h"
#include "tunnelset.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

/*
 * The light changed growth gives by itself at night (presentation only; tests/growthlight; shaders/growth_light.sh). HD/Terrain/<EXT>/glow.hdp
 * holds it for the tiles' pictures and glow_things.hdp for the pictures of things, in the container of motion.hdp. rgb: the colour, a: how bright;
 * the light is linear, 4 * rgb^2 * a^2, and already spread into the air and on what stands beside. A map also covers places its picture leaves empty.
 *
 * On a page a light map lies below its picture at half the page's density, above the motion map if there is one.
 */
namespace GrowthLight {

struct Look
{
	static constexpr float GAIN = 4.0f;				// The light of a full texel, linear.
	static constexpr float STORM = 0.35f;			// How much of it shows by day in the dark of an ion storm.
	static constexpr float DUSK = 0.12f;			// The night at which it begins to show,
	static constexpr float DARK = 0.80f;			// and at which it is whole.
	static constexpr float REST = 0.78f;			// The pulse at its lowest,
	static constexpr float SWELL = 0.45f;			// and what a breath adds.
	static constexpr float STEADY = 0.49f;			// Where the breath stands for what burns steadily: a pulse of 1.

	// The sea: the light of breaking algae water, near the bloom and far from it.
	static constexpr float SEA_NEAR[3] = { 70.0f / 255.0f, 236.0f / 255.0f, 186.0f / 255.0f };
	static constexpr float SEA_FAR[3] = { 64.0f / 255.0f, 190.0f / 255.0f, 240.0f / 255.0f };
	static constexpr float SEA_FOAM = 0.55f;		// The light in the foam itself,
	static constexpr float SEA_POINTS = 1.9f;		// of the points in it,
	static constexpr float SEA_HINT = 0.10f;		// and the share of both where wide water has no bloom.
	static constexpr float SEA_FLASH = 0.5f;		// A point is out after so many seconds;
	static constexpr float SEA_SHARE = 0.16f;		// so many of the places for one have one at a time.
};

inline constexpr int PARAM_ROWS = 4;


// Bridge and tunnel lights use the same sheets as luminous growth. They burn
// steadily and do not attract the wandering sparks that appear above plants.
inline constexpr bool Has_Lamps(int further, bool high_bridge)
{
	return high_bridge || further == HalfCliff::FURTHER_SMALL_BRIDGES || further == HalfCliff::FURTHER_SUSPENSION_BRIDGES
		|| TunnelSet::Has_Lamps(further);
}


/// Where the light of a diamond ends, because the cells beside it have no light map of the same block: it fades out towards there.
enum Edge : int {
	EDGE_WEST = 1,		// Towards x - 1,
	EDGE_EAST = 2,		// x + 1,
	EDGE_NORTH = 4,		// y - 1,
	EDGE_SOUTH = 8,		// y + 1,
	CORNER_NW = 16,		// and the corner between two edges it does cross.
	CORNER_NE = 32,
	CORNER_SW = 64,
	CORNER_SE = 128
};


/// The edges and corners where the light ends. goes_on(dx, dy): it does on in the cell that lies so. A corner beside an edge where it ends is not told.
template <typename Fn>
inline int Ends(Fn && goes_on)
{
	bool const west = goes_on(-1, 0);
	bool const east = goes_on(1, 0);
	bool const north = goes_on(0, -1);
	bool const south = goes_on(0, 1);
	return (west ? 0 : EDGE_WEST) | (east ? 0 : EDGE_EAST) | (north ? 0 : EDGE_NORTH) | (south ? 0 : EDGE_SOUTH)
		| ((north && west && !goes_on(-1, -1)) ? CORNER_NW : 0) | ((north && east && !goes_on(1, -1)) ? CORNER_NE : 0)
		| ((south && west && !goes_on(-1, 1)) ? CORNER_SW : 0) | ((south && east && !goes_on(1, 1)) ? CORNER_SE : 0);
}


/// How much of the light shows: 0 by day, 1 at night. night, storm: 0 .. 1.
inline float Share(float night, float storm)
{
	float const t = std::clamp((night - Look::DUSK) / (Look::DARK - Look::DUSK), 0.0f, 1.0f);
	return std::max(t * t * (3.0f - 2.0f * t), Look::STORM * std::clamp(storm, 0.0f, 1.0f));
}


/// A channel's light, linear, from its byte and the brightness byte of a texel.
inline float Decode(int channel, int bright)
{
	float const c = float(channel) / 255.0f;
	float const a = float(bright) / 255.0f;
	return Look::GAIN * c * c * a * a;
}


/// The pulse of a place whose breath stands at wave (0 .. 1).
inline float Pulse(float wave)
{
	return Look::REST + Look::SWELL * std::clamp(wave, 0.0f, 1.0f);
}


/// A roof's record has one free number for its light: texels a pixel (1 or 2) and the light, the pulse times the share that shows (0 .. 1.23).
inline float Roof_Word(float held, float light)
{
	return 4.0f * held + std::clamp(light, 0.0f, 3.9f);
}


/// A picture's linear channel with that much light on it.
inline float Lit(float picture, float light, float share)
{
	return picture + (1.0f - std::exp(-light)) * share;
}


/// The map of a thing's frame, which is its body's own or, for pictures whose light does not move, the first.
inline int Find_Thing(MotionMap::Pack const & pack, char const * name, int frame, int w, int h)
{
	int const own = pack.Find(name, frame, 1, w, h);
	return (own >= 0 || frame == 0) ? own : pack.Find(name, 0, 1, w, h);
}


/// A light over a bog: where it is, in leptons from its cell's middle, and how bright, 0 .. 1.
struct Wisp
{
	float X = 0.0f;
	float Y = 0.0f;
	float Z = 0.0f;
	float Bright = 0.0f;
};


/// The light of a cell (key) at a time in seconds: it comes, wanders and goes, and comes again elsewhere over the cell.
inline Wisp Wisp_At(uint32_t key, double seconds)
{
	auto const unit = [](uint32_t a, uint32_t b) {
		uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
		h = (h ^ (h >> 15)) * 0xC2B2AE3Du;
		h ^= h >> 13;
		return float(h & 0xFFFFFFu) / float(0x1000000);
	};
	double const life = 9.0 + 7.0 * double(unit(key, 1u));
	double const turns = seconds / life + double(unit(key, 2u));
	double const whole = std::floor(turns);
	float const age = float(turns - whole);
	uint32_t const now = key ^ (uint32_t(uint64_t(int64_t(whole))) * 0x2C1B3C6Du);
	float const swell = std::sin(3.14159265f * age);
	float const t = age * float(life);
	Wisp w;
	w.X = (unit(now, 3u) - 0.5f) * 150.0f + 55.0f * std::sin(t * (0.33f + 0.25f * unit(now, 4u)) + 6.28f * unit(now, 5u)) + 14.0f * std::sin(t * 1.3f + 6.28f * unit(now, 6u));
	w.Y = (unit(now, 7u) - 0.5f) * 150.0f + 55.0f * std::sin(t * (0.29f + 0.25f * unit(now, 8u)) + 6.28f * unit(now, 9u)) + 14.0f * std::sin(t * 1.1f + 6.28f * unit(now, 10u));
	w.Z = 55.0f + 60.0f * unit(now, 11u) + 22.0f * std::sin(t * 0.7f + 6.28f * unit(now, 12u));
	w.Bright = swell * swell * (0.72f + 0.28f * std::sin(t * 1.7f + 6.28f * unit(now, 13u)));
	return w;
}


/// A box of texels, empty when W is 0.
struct Box
{
	int X = 0;
	int Y = 0;
	int W = 0;
	int H = 0;
};


/// The part of a w x h map that holds light, with a dark rim of one texel where the map has room for it, so a smooth read ends in the dark.
inline Box Lit_Box(uint8_t const * map, int w, int h)
{
	int x0 = w;
	int y0 = h;
	int x1 = -1;
	int y1 = -1;
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			uint8_t const * const t = map + (size_t(y) * size_t(w) + size_t(x)) * 4u;
			if (t[3] > 1 && std::max({ t[0], t[1], t[2] }) > 1) {
				x0 = std::min(x0, x);
				x1 = std::max(x1, x);
				y0 = std::min(y0, y);
				y1 = std::max(y1, y);
			}
		}
	}
	Box box;
	if (x1 >= 0) {
		box.X = std::max(x0 - 1, 0);
		box.Y = std::max(y0 - 1, 0);
		box.W = std::min(x1 + 2, w) - box.X;
		box.H = std::min(y1 + 2, h) - box.Y;
	}
	return box;
}


/// The shader's table (growth_light.sh u_growth). share: Share; sea: 0 or 1, whether the surf shines.
inline void Fill_Params(float share, float sea, double seconds, float * out)
{
	typedef Look L;
	float const rows[PARAM_ROWS * 4] = {
		share, L::REST, L::SWELL, L::GAIN,
		L::SEA_NEAR[0], L::SEA_NEAR[1], L::SEA_NEAR[2], share * sea,
		L::SEA_FAR[0], L::SEA_FAR[1], L::SEA_FAR[2], float(std::fmod(std::max(seconds, 0.0) / double(L::SEA_FLASH), 4096.0)),
		L::SEA_FOAM, L::SEA_POINTS, L::SEA_HINT, L::SEA_SHARE
	};
	std::copy(std::begin(rows), std::end(rows), out);
}

}	// namespace GrowthLight
