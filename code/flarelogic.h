/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure deterministic rules and presentation-curve math for tactical flares
// (Illumination, Emergency, Landing) and the reworked BEACON / team beacon optics.
// Kept free of engine headers so tests/flarelogic compiles and runs standalone.

#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace FlareLogic {

enum class FlareKind : uint8_t {
	NONE = 0,
	ILLUMINATION = 1,	// 4600K warm-white parachute lighting flare.
	EMERGENCY = 2,		// Crimson magnesium road/distress flare.
	LANDING = 3			// Tactical emerald/amber LZ smoke + strobe flare.
};

enum : uint8_t {
	FLARE_FLAG_NONE = 0,
	FLARE_FLAG_CONTESTED = 1 << 0,	// Amber LZ styling (contested Orbital Drop / hazard LZ).
	FLARE_FLAG_TRIGGER = 1 << 1		// Spawned by scenario trigger rather than player cooldown.
};

static constexpr int LEPTONS_PER_CELL = 256;
static constexpr int MAX_FLARES_TOTAL = 96;
static constexpr int MAX_PER_HOUSE = 3;

static constexpr int ILLUM_START_Z = 540;
static constexpr int ILLUM_END_Z = 20;

inline constexpr int Burn_Duration_Frames(FlareKind kind)
{
	switch (kind) {
		case FlareKind::ILLUMINATION:	return 375;	// 25 s at 15 Hz.
		case FlareKind::EMERGENCY:		return 450;	// 30 s at 15 Hz.
		case FlareKind::LANDING:		return 600;	// 40 s cap (auto-LZs clear earlier on liftoff).
		default:						return 0;
	}
}

inline constexpr int Cooldown_Frames(FlareKind kind)
{
	switch (kind) {
		case FlareKind::ILLUMINATION:	return 675;	// 45 s at 15 Hz.
		case FlareKind::EMERGENCY:		return 300;	// 20 s at 15 Hz.
		case FlareKind::LANDING:		return 225;	// 15 s at 15 Hz.
		default:						return 0;
	}
}

inline constexpr int Sight_Radius_Cells(FlareKind kind)
{
	switch (kind) {
		case FlareKind::ILLUMINATION:	return 5;
		case FlareKind::EMERGENCY:		return 3;
		case FlareKind::LANDING:		return 4;
		default:						return 0;
	}
}

inline constexpr int Light_Relief_Radius_Leptons(FlareKind kind)
{
	switch (kind) {
		case FlareKind::ILLUMINATION:	return 7 * LEPTONS_PER_CELL;
		case FlareKind::EMERGENCY:		return 4 * LEPTONS_PER_CELL;
		case FlareKind::LANDING:		return 4 * LEPTONS_PER_CELL;
		default:						return 0;
	}
}

inline constexpr int Peak_Light_Boost(FlareKind kind)
{
	switch (kind) {
		case FlareKind::ILLUMINATION:	return 1024;
		case FlareKind::EMERGENCY:		return 704;
		case FlareKind::LANDING:		return 640;
		default:						return 0;
	}
}

// Physical pyrotechnic flares are visible to all players on explored ground (trade-off for illumination/marking).
inline constexpr bool Is_Visible_To_Enemies(FlareKind kind)
{
	return kind == FlareKind::ILLUMINATION || kind == FlareKind::EMERGENCY || kind == FlareKind::LANDING;
}

inline constexpr bool Is_Valid_Kind(uint8_t raw)
{
	return raw >= static_cast<uint8_t>(FlareKind::ILLUMINATION) && raw <= static_cast<uint8_t>(FlareKind::LANDING);
}

// Deterministic integer height above ground (leptons) for an airborne parachute illumination flare.
inline constexpr int Illum_Height_Leptons(int age_frames, int duration_frames)
{
	if (duration_frames <= 0) {
		return ILLUM_END_Z;
	}
	int const age = std::clamp(age_frames, 0, duration_frames);
	int const drop = ((ILLUM_START_Z - ILLUM_END_Z) * age) / duration_frames;
	return ILLUM_START_Z - drop;
}

// Deterministic 0..1024 integer light-relief boost for BulletClass::Night_Aim_Offset (LightCountersNightPenalty).
inline constexpr int Light_Boost_At(FlareKind kind, int age_frames, int duration_frames, int dist_leptons)
{
	int const radius = Light_Relief_Radius_Leptons(kind);
	if (radius <= 0 || duration_frames <= 0 || age_frames < 0 || age_frames >= duration_frames) {
		return 0;
	}
	if (dist_leptons < 0 || dist_leptons >= radius) {
		return 0;
	}
	int const remain = radius - dist_leptons;
	int const spatial = (remain * 1024) / radius;
	// Smooth tail fade over the final 15% of burn life.
	int const tail = std::max(1, (duration_frames * 15) / 100);
	int const left = duration_frames - age_frames;
	int const env = (left < tail) ? ((left * 1024) / tail) : 1024;
	int const peak = Peak_Light_Boost(kind);
	int const boost = static_cast<int>((static_cast<long long>(peak) * spatial * env) / (1024LL * 1024LL));
	return std::clamp(boost, 0, 1024);
}

inline bool Equals_No_Case(char const * a, char const * b)
{
	if (a == nullptr || b == nullptr) {
		return false;
	}
	while (*a != '\0' && *b != '\0') {
		if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b))) {
			return false;
		}
		++a;
		++b;
	}
	return *a == '\0' && *b == '\0';
}

inline bool Contains_No_Case(char const * hay, char const * needle)
{
	if (hay == nullptr || needle == nullptr || *needle == '\0') {
		return false;
	}
	for (char const * p = hay; *p != '\0'; ++p) {
		char const * h = p;
		char const * n = needle;
		while (*h != '\0' && *n != '\0'
			&& std::tolower(static_cast<unsigned char>(*h)) == std::tolower(static_cast<unsigned char>(*n))) {
			++h;
			++n;
		}
		if (*n == '\0') {
			return true;
		}
	}
	return false;
}

inline FlareKind Parse_Kind_Name(char const * name)
{
	if (name == nullptr || *name == '\0') {
		return FlareKind::NONE;
	}
	if (Equals_No_Case(name, "IllumFlare") || Equals_No_Case(name, "Illumination") || Equals_No_Case(name, "Lighting")) {
		return FlareKind::ILLUMINATION;
	}
	if (Equals_No_Case(name, "EmergencyFlare") || Equals_No_Case(name, "Emergency") || Equals_No_Case(name, "Distress")) {
		return FlareKind::EMERGENCY;
	}
	if (Equals_No_Case(name, "LandingFlare") || Equals_No_Case(name, "Landing") || Equals_No_Case(name, "LZ")) {
		return FlareKind::LANDING;
	}
	return FlareKind::NONE;
}

// Beacon wheel indices (beaconmsg.h): 3 = "Need help here", 7 = "Danger".
inline constexpr bool Team_Beacon_Is_Urgent(int glyph_index)
{
	return glyph_index == 3 || glyph_index == 7;
}

// Crash/wreck sites eligible for a ground-level ambient crimson emergency road flare.
inline bool Is_Ambient_Emergency_Crash_Asset(char const * ini_name, char const * graphic_name)
{
	static char const * const exact[] = {
		"CACRSH01", "CACRSH02", "CACRSH03", "CACRSH04", "CACRSH05",
		"UFO", "C_KODIAK", "GAKODK"
	};
	for (char const * name : exact) {
		if (Equals_No_Case(ini_name, name) || Equals_No_Case(graphic_name, name)) {
			return true;
		}
	}
	return Contains_No_Case(ini_name, "CRASH") || Contains_No_Case(ini_name, "CRSH")
		|| Contains_No_Case(ini_name, "WRECK") || Contains_No_Case(graphic_name, "CRASH")
		|| Contains_No_Case(graphic_name, "WRECK");
}

// Major faction structures that pulse a subtle crimson emergency strobe on red health or sudden blackout.
inline bool Is_Emergency_Strobe_Structure(char const * ini_name)
{
	static char const * const majors[] = {
		"GACNST", "NACNST", "GAWEAP", "NAWEAP", "GAHPAD", "NAHPAD",
		"GADEPT", "NADEPT", "GATECH", "NATECH", "GARADR", "NARADR"
	};
	for (char const * name : majors) {
		if (Equals_No_Case(ini_name, name)) {
			return true;
		}
	}
	return false;
}

struct FlareRgb {
	float R = 1.0f;
	float G = 1.0f;
	float B = 1.0f;
};

// Lifts dark house colors to MIN_PEAK so they still read as burning light, keeping their hue.
inline FlareRgb House_Flare_Color(int red, int green, int blue)
{
	static constexpr float MIN_PEAK = 0.70f;
	FlareRgb c;
	c.R = static_cast<float>(std::clamp(red, 0, 255)) / 255.0f;
	c.G = static_cast<float>(std::clamp(green, 0, 255)) / 255.0f;
	c.B = static_cast<float>(std::clamp(blue, 0, 255)) / 255.0f;
	float const peak = std::max(c.R, std::max(c.G, c.B));
	if (peak < 1.0f / 255.0f) {
		return FlareRgb{MIN_PEAK, MIN_PEAK, MIN_PEAK};
	}
	if (peak < MIN_PEAK) {
		float const gain = MIN_PEAK / peak;
		c.R *= gain;
		c.G *= gain;
		c.B *= gain;
	}
	return c;
}

// The owner's color for a player's flare, or the stock pyrotechnic color when nobody's color applies.
struct FlareTint {
	bool IsHouse = false;
	FlareRgb Color;

	FlareRgb Or(float r, float g, float b, float white = 0.0f) const
	{
		if (!IsHouse) {
			return FlareRgb{r, g, b};
		}
		float const k = 1.0f - white;
		return FlareRgb{white + k * Color.R, white + k * Color.G, white + k * Color.B};
	}
};

// Smooth xenon double-flash envelope (0..1) for BEACON.TC32 over a 1.25 s cycle.
inline float Beacon_Strobe_Envelope(double game_sec, bool reduce_flashes)
{
	double const cycle = std::fmod(std::max(0.0, game_sec), 1.25) / 1.25;
	if (reduce_flashes) {
		float const smooth = 0.35f + 0.35f * static_cast<float>(0.5 + 0.5 * std::cos(cycle * 6.283185307179586));
		return std::clamp(smooth, 0.20f, 0.70f);
	}
	auto pulse = [](double c, double center, double width) -> float {
		double const d = (c - center) / width;
		return static_cast<float>(std::exp(-d * d));
	};
	float const p1 = pulse(cycle, 0.08, 0.055);
	float const p2 = 0.68f * pulse(cycle, 0.24, 0.055);
	return std::clamp(0.16f + 0.84f * std::max(p1, p2), 0.0f, 1.0f);
}

// High-frequency organic magnesium sputter curve (0..1) for crimson emergency road flares.
inline float Emergency_Flicker(uint32_t seed, double game_sec, bool reduce_flashes)
{
	double const phase = static_cast<double>(seed & 1023u) * 0.0173;
	if (reduce_flashes) {
		return 0.72f + 0.14f * static_cast<float>(std::sin(game_sec * 3.2 + phase));
	}
	double const w1 = std::sin(game_sec * 23.0 + phase);
	double const w2 = std::sin(game_sec * 41.7 + phase * 1.9);
	double const w3 = std::sin(game_sec * 7.3 + phase * 0.6);
	float const v = 0.76f + 0.14f * static_cast<float>(w1) + 0.08f * static_cast<float>(w2) + 0.06f * static_cast<float>(w3);
	return std::clamp(v, 0.45f, 1.0f);
}

// Crisp tactical double-blink envelope (0..1) for landing zone strobe pips (1.4 Hz).
inline float Landing_Strobe_Envelope(double game_sec, bool reduce_flashes)
{
	double const cycle = std::fmod(std::max(0.0, game_sec * 1.4), 1.0);
	if (reduce_flashes) {
		return 0.42f + 0.28f * static_cast<float>(0.5 + 0.5 * std::cos(cycle * 6.283185307179586));
	}
	double const d1 = (cycle - 0.10) / 0.06;
	double const d2 = (cycle - 0.28) / 0.06;
	float const p = std::max(static_cast<float>(std::exp(-d1 * d1)), 0.75f * static_cast<float>(std::exp(-d2 * d2)));
	return std::clamp(0.18f + 0.82f * p, 0.0f, 1.0f);
}

// Crown strobe intensity (0..1) for reworked team map beacons (beacon.cpp).
inline float Team_Beacon_Crown_Pulse(int phase_0_1024, bool urgent, bool reduce_flashes)
{
	float const t = static_cast<float>(std::clamp(phase_0_1024, 0, 1023)) / 1024.0f;
	if (reduce_flashes) {
		return 0.52f + 0.24f * std::cos(t * 6.2831853f);
	}
	if (urgent) {
		float const d1 = (t - 0.12f) / 0.07f;
		float const d2 = (t - 0.32f) / 0.07f;
		float const p = std::max(std::exp(-d1 * d1), 0.85f * std::exp(-d2 * d2));
		return std::clamp(0.28f + 0.72f * p, 0.0f, 1.0f);
	}
	return 0.45f + 0.55f * (0.5f + 0.5f * std::cos(t * 6.2831853f));
}

} // namespace FlareLogic
