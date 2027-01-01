/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Terrain light scaling and activation helpers (#377), and the lights of terrain that shine by night only.

#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace TerrainLight {

// A submitted wall casts its own contact shadow. Tower beams still need the wall height.
void Set_Wall_Model(int x, int y, bool modeled);

// The stock parking lots repeat a light pool even on tiles without a lamp. Leave other glow maps alone.
inline bool Parking_Pool(std::string_view file)
{
	auto const upper = [](char c) { return static_cast<char>(std::toupper(static_cast<unsigned char>(c))); };
	if (file.size() < 10) return false;
	if (upper(file[0]) != 'P' || upper(file[1]) != 'A' || upper(file[2]) != 'V' || upper(file[3]) != 'E') return false;
	if (!((file[4] == '0' && file[5] >= '4' && file[5] <= '9') || (file[4] == '1' && file[5] >= '0' && file[5] <= '4'))) return false;
	file.remove_prefix(6);
	if (file.size() == 7 && file[0] == '~' && file[1] == '0' && upper(file[2]) >= 'B' && upper(file[2]) <= 'D') file.remove_prefix(3);
	if (file.size() != 4 || file[0] != '.') return false;
	char const e1 = upper(file[1]);
	char const e2 = upper(file[2]);
	char const e3 = upper(file[3]);
	return (e1 == 'S' && e2 == 'N' && e3 == 'O') || (e1 == 'T' && e2 == 'E' && e3 == 'M');
}

inline constexpr int DEFAULT_VISIBILITY = 5000;
inline constexpr int DEFAULT_INTENSITY = 0;
inline constexpr int DEFAULT_TINT = 1000;

inline int Scale_Light_Float(double value, int normal_light)
{
	return(std::isfinite(value) ? static_cast<int>(std::llround(value * static_cast<double>(normal_light))) : 0);
}

inline bool Should_Emit_Light(bool is_light_enabled, int light_intensity, int light_visibility)
{
	return(is_light_enabled && light_intensity > 0 && light_visibility > 0);
}

inline bool Has_Non_Default_Light_Config(bool is_light_enabled, int visibility, int intensity, int red_tint, int green_tint, int blue_tint)
{
	return(is_light_enabled
		|| visibility != DEFAULT_VISIBILITY
		|| intensity != DEFAULT_INTENSITY
		|| red_tint != DEFAULT_TINT
		|| green_tint != DEFAULT_TINT
		|| blue_tint != DEFAULT_TINT);
}


/*
 * Lamps and glowing plants of a theatre whose traits ask for it (theatertraits.h IsNightLamps) shine by night only. In the GPU's light pass each
 * is a pool on the ground (tactical.cpp Gpu_Light_Terrain_Lamps) and the cells keep the light of the hour; the 8-bit view keeps the light of the
 * cells, times the night's share.
 */
struct NightLampLook
{
	static constexpr float REACH = 0.44f;			// A pool's radius in cells: this
	static constexpr float REACH_SHARE = 0.188f;	// and this share of LightVisibility: 2.2 for a lamp (2400), 1.1 for a plant (900).
	static constexpr float STRENGTH = 0.85f;		// The light at full night: this times the root of the brightest tint with LightIntensity.
	static constexpr float STREET = 1.5f;			// A street lamp gives so much more.
	static constexpr float WHITE = 0.08f;			// The share of LightIntensity in each colour: it takes a lamp from deep orange to sodium light.
	static constexpr float POOL_OUT = 0.9f;			// How far along its arm the pool of a street lamp lies, in cells,
	static constexpr float HEAD_OUT = 0.48f;		// where its head is in the picture,
	static constexpr float HEAD_ROWS = 42.0f;		// and how high, in 1x pixels.
	static constexpr float MAST_ROWS = 74.0f;		// High-mast floodlight bank height, in 1x pixels.
	static constexpr float MAST_GAIN = 1.65f;		// Calibrated directional apron/yard floodlight beam gain (GPU_LIGHT_POOL / Pool_Add).
	static constexpr float MAST_START = 48.0f;		// Forward onset in front of mast foot (leptons; keeps behind-mast dark).
	static constexpr float MAST_BEAM_W0 = 105.0f;	// Initial floodlight bank half-width at masthead (leptons).
	static constexpr float MAST_BEAM_SPREAD = 0.34f;// Lateral beam fan spread per lepton forward (~38 deg trapezoidal cone).
	static constexpr float MAST_REACH_SCALE = 1.40f;// Directional beam reach multiplier over NightLamp::Reach.
	static constexpr float PLANT_ROWS = 6.0f;		// How high the light of a plant is.
	static constexpr float VERTICAL = 0.30f;		// How much height counts against the reach.
	static constexpr float CLEAR = 64.0f;			// Leptons round the light in which nothing shades it.
	static constexpr float BLOOM_CORE = 4.0f;		// The bloom at a street lamp's head: the radius of the core and of the halo in pixels,
	static constexpr float BLOOM_HALO = 13.0f;
	static constexpr float MAST_BLOOM_CORE = 3.8f;	// Compact masthead floodlight bloom radii, in pixels.
	static constexpr float MAST_BLOOM_HALO = 12.0f;
	static constexpr float MAST_BLOOM_SCALE = 0.72f;// Keeps masthead LED flares crisp without whiteout.
	static constexpr float BLOOM_CORE_LIGHT = 0.9f;	// and how bright each is.
	static constexpr float BLOOM_HALO_LIGHT = 0.32f;
};

inline constexpr int FULL_NIGHT = 1024;


/// How deep the night is where no clock runs, 0 to FULL_NIGHT: by the map's ambient light in percent.
inline int Night_Of_Ambient(int ambient)
{
	return(std::clamp((80 - ambient) * FULL_NIGHT / 30, 0, FULL_NIGHT));
}


/// Should a building's LightSource shine by night only? Visible, positive-tint buildings on IsNightLamps theatres do;
/// invisible scenario mood lamps and negative lights keep their 24/7 authored contribution.
inline bool Is_Night_Building_Light(bool theater_night_lamps, bool is_invisible, int intensity, int red, int green, int blue)
{
	return(theater_night_lamps && !is_invisible && intensity > 0 && red >= 0 && green >= 0 && blue >= 0);
}


struct NightLamp
{
	float Reach;			// Cells.
	float Strength;			// At full night, 0 to 1.
	float Red, Green, Blue;	// The brightest is 1.
};


/// The pool of a light with these rules (visibility in leptons, the others in thousandths).
inline NightLamp Night_Lamp(int visibility, int intensity, int red, int green, int blue)
{
	using L = NightLampLook;
	float const white = L::WHITE * float(std::max(intensity, 0));
	float const r = float(std::max(red, 0)) + white;
	float const g = float(std::max(green, 0)) + white;
	float const b = float(std::max(blue, 0)) + white;
	float const most = std::max({ r, g, b, 1.0f });
	float const light = float(std::max({ red, green, blue, 0 }) + std::max(intensity, 0)) * 0.001f;
	return NightLamp{ L::REACH + L::REACH_SHARE * float(visibility) / 256.0f, std::min(L::STRENGTH * std::sqrt(light), 1.0f), r / most, g / most, b / most };
}


/// A worn lamp (Flickers=yes) goes out for a moment now and then, often twice in a row, at times made from its cell and the clock.
struct FlickerLook
{
	static constexpr double SPAN = 2.6;			// In every span of so many seconds a lamp may fail once
	static constexpr double CHANCE = 0.30;		// and does so in this share of them,
	static constexpr double SHORTEST = 0.05;	// for as many seconds as this
	static constexpr double LONGEST = 0.40;		// up to this, short ones more often.
	static constexpr double AGAIN = 0.55;		// In this share a second one follows
	static constexpr double GAP = 0.09;			// so many seconds later
	static constexpr double SECOND = 0.07;		// for so many.
	static constexpr float REST = 0.04f;		// What is left of its light meanwhile.
};


/// The share of its light the worn lamp in this cell gives at this time.
inline float Flicker(int x, int y, double seconds)
{
	using L = FlickerLook;
	auto const hash = [x, y](std::int64_t span, std::uint32_t salt) {
		std::uint32_t h = static_cast<std::uint32_t>(x) * 73856093u ^ static_cast<std::uint32_t>(y) * 19349663u ^ static_cast<std::uint32_t>(span) * 83492791u ^ salt * 0x9E3779B9u;
		h ^= h >> 15;
		h *= 0x85EBCA6Bu;
		h ^= h >> 13;
		h *= 0xC2B2AE35u;
		h ^= h >> 16;
		return(static_cast<double>(h & 0xFFFFFFu) / static_cast<double>(0x1000000));
	};
	double const at = seconds / L::SPAN + hash(0, 1);
	std::int64_t const span = static_cast<std::int64_t>(std::floor(at));
	if (hash(span, 2) >= L::CHANCE) {
		return(1.0f);
	}
	double const into = (at - std::floor(at)) * L::SPAN;
	double const start = hash(span, 3) * (L::SPAN - L::LONGEST - L::GAP - L::SECOND);
	double const share = hash(span, 4);
	double const end = start + L::SHORTEST + (L::LONGEST - L::SHORTEST) * share * share;
	bool const is_out = (into >= start && into < end)
		|| (hash(span, 5) < L::AGAIN && into >= end + L::GAP && into < end + L::GAP + L::SECOND);
	return(is_out ? L::REST : 1.0f);
}


// Overhead arms point along +X, -Y, -X and +Y in turn. Tokyo's last two lamps are bollards.
inline bool Lamp_Arm(char const * name, int & x, int & y)
{
	if (name == nullptr) {
		return(false);
	}
	struct Family { char const * Stem; int Count; };
	static constexpr Family families[] = { {"TKYLMP", 12}, {"PNWLAMP", 16}, {"PNWLMP", 16}, {"TKYLAMP", 16} };
	int at = -1;
	int limit = 0;
	for (Family const & family : families) {
		char const * const stem = family.Stem;
		int i = 0;
		for (; stem[i] != 0; ++i) {
			if (std::toupper(static_cast<unsigned char>(name[i])) != stem[i]) {
				break;
			}
		}
		if (stem[i] == 0) {
			at = i;
			limit = family.Count;
			break;
		}
	}
	if (at < 0) {
		return(false);
	}
	if (std::isdigit(static_cast<unsigned char>(name[at])) == 0 || std::isdigit(static_cast<unsigned char>(name[at + 1])) == 0) {
		return(false);
	}
	int const number = (name[at] - '0') * 10 + (name[at + 1] - '0');
	if (number < 1 || number > limit) {
		return(false);
	}
	static constexpr int WAY[4][2] = { { 1, 0 }, { 0, -1 }, { -1, 0 }, { 0, 1 } };
	x = WAY[(number - 1) % 4][0];
	y = WAY[(number - 1) % 4][1];
	return(true);
}


/// High-mast LED floodlight towers (24m Tokyo Port container-yard & 22m Tokyo Airport apron masts).
inline bool Is_High_Mast_Flood(char const * name)
{
	if (name == nullptr) {
		return(false);
	}
	auto const eq_ci = [](char const * a, char const * b) {
		for (int i = 0; ; ++i) {
			unsigned char const ca = static_cast<unsigned char>(a[i]);
			unsigned char const cb = static_cast<unsigned char>(b[i]);
			if (std::toupper(ca) != std::toupper(cb)) {
				return(false);
			}
			if (ca == 0) {
				return(true);
			}
		}
	};
	return(eq_ci(name, "TKPFLG01") || eq_ci(name, "TKAFLG01"));
}

}
