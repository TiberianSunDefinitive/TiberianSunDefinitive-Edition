/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#ifndef COLLAPSEMATH_H
#define COLLAPSEMATH_H

/*
 * A destroyed structure collapsing in place (collapsefx.h, GPU world view, render only): the timeline of its
 * last picture (the body and every part drawn with it) sinking into its footprint in vertical bands, of the dust
 * and debris round it, and of the smoke that rises from the wreck long after the blasts. Times are seconds of game
 * time after the structure died. Pure: no engine types.
 */

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace CollapseMath
{

enum Kind {
	KIND_SMALL = 0,		// Up to four cells and not tall: a quick drop.
	KIND_LARGE = 1,		// A wide footprint: the middle gives way first and the sides follow.
	KIND_TALL = 2		// Much taller than its footprint: it drops and leans as it goes.
};

namespace Look
{
	inline constexpr float DELAY_S = 0.35f;				// The structure stands this long while the blasts go off.
	inline constexpr float DROP_S[3] = {1.40f, 2.40f, 2.20f};		// A band takes this long to sink out of sight ...
	inline constexpr float STAGGER_S[3] = {0.20f, 0.70f, 0.30f};	// ... and starts up to this much after the first.
	inline constexpr float SPEED_SPREAD = 0.15f;			// Bands sink this much faster or slower than the mean.
	inline constexpr int BAND_PX = 6;					// Width of a band, sprite pixels.
	inline constexpr float TALL_RISE = 0.9f;				// Tall: the art rises above its footprint this many times the footprint's own height.
	inline constexpr float LEAN_SHARE = 0.18f;			// Tall: sideways lean at the end, share of the art's rise.
	inline constexpr float DUST_S = 7.0f;				// Dust lasts this long after the drop starts ...
	inline constexpr float DUST_PEAK_S = 0.8f;			// ... thickest this long after.
	inline constexpr float DUST_A = 0.88f;
	inline constexpr int SKIRT_MIN = 8, SKIRT_PER_CELL = 3, SKIRT_MAX = 40;	// Dust puffs round the footprint.
	inline constexpr float SKIRT_PX = 12.0f, SKIRT_GROW_PX = 30.0f, SKIRT_RISE_PX = 18.0f;
	inline constexpr int BILLOW_MIN = 5, BILLOW_MAX = 16;	// Dust thrown up from the falling top.
	inline constexpr float BILLOW_PX = 14.0f, BILLOW_GROW_PX = 38.0f, BILLOW_RISE_PX = 70.0f, BILLOW_S = 5.0f;
	inline constexpr int CHUNK_MIN = 6, CHUNK_MAX = 20;	// Pieces flung off the falling structure.
	inline constexpr float CHUNK_S = 1.2f, CHUNK_VX = 40.0f, CHUNK_VY = 60.0f, CHUNK_G = 260.0f;	// px/s, px/s^2
	// Smoke rising from the wreck: puffs leave the footprint one after another, rise, spread and thin out, long after
	// the explosions are over.
	inline constexpr float SMOKE_START_S = 0.6f;			// After death, the first smoke ...
	inline constexpr float SMOKE_S = 14.0f;				// ... and the last puff leaves this long after it.
	inline constexpr float SMOKE_FULL_S = 1.2f;			// It takes this long to reach full strength ...
	inline constexpr float SMOKE_FADE_S = 6.0f;			// ... and thins out over its last this many seconds.
	inline constexpr float SMOKE_PUFF_S = 4.5f;			// One puff's life.
	inline constexpr float SMOKE_A = 0.62f;
	inline constexpr float SMOKE_PX = 12.0f, SMOKE_GROW_PX = 46.0f, SMOKE_RISE_PX = 130.0f, SMOKE_DRIFT_PX = 40.0f;
	inline constexpr int SMOKE_MIN = 5, SMOKE_PER_CELL = 1, SMOKE_MAX = 18;	// Puffs alive at once.
	inline constexpr int MAX_COLLAPSES = 512;			// At once (far past any real base); the oldest is dropped.
}

inline constexpr int FOOT_PX_PER_CELL = 12;				// Half a cell's screen height: the footprint diamond is this times (w + h) tall.


/// The kind of collapse for a footprint of w x h cells and art image_h pixels tall.
inline Kind Kind_Of(int w, int h, int image_h)
{
	int const foot = FOOT_PX_PER_CELL * std::max(2, w + h);	// The footprint diamond's height on screen (cells are 48 x 24 px).
	if (static_cast<float>(image_h - foot) > Look::TALL_RISE * static_cast<float>(foot)) {
		return KIND_TALL;
	}
	return (w * h > 4) ? KIND_LARGE : KIND_SMALL;
}


/// Seconds from death until the last of the picture and its dust are gone.
inline float Life(Kind kind)
{
	float const picture = Look::DELAY_S + std::max(Look::STAGGER_S[kind] + Look::DROP_S[kind] / (1.0f - Look::SPEED_SPREAD), Look::DUST_S + 0.5f);
	return std::max(picture, Look::SMOKE_START_S + Look::SMOKE_S + Look::SMOKE_PUFF_S);
}


inline float Hash01(uint32_t a, uint32_t b)
{
	uint32_t x = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
	x ^= x >> 15;
	x *= 0x2C1B3C6Du;
	x ^= x >> 12;
	x *= 0x297A2D39u;
	x ^= x >> 15;
	return static_cast<float>(x >> 8) / 16777216.0f;
}


/// When a band starts to sink, seconds after death. across is the band's centre from -1 (left edge) to 1 (right edge).
inline float Band_Start(Kind kind, float across, uint32_t seed, int band)
{
	float const r = Hash01(seed, static_cast<uint32_t>(band));
	float share = r;
	if (kind == KIND_LARGE) {
		share = 0.75f * std::min(std::fabs(across), 1.0f) + 0.25f * r;		// The middle gives way first.
	}
	return Look::DELAY_S + Look::STAGGER_S[kind] * share;
}


/// How far a band has sunk, 0 (standing) .. 1 (out of sight), t seconds after death: it falls, faster and faster.
inline float Band_Sink(Kind kind, float t, float start, uint32_t seed, int band)
{
	float const speed = 1.0f + Look::SPEED_SPREAD * (2.0f * Hash01(seed + 17u, static_cast<uint32_t>(band)) - 1.0f);
	float const u = std::clamp((t - start) * speed / Look::DROP_S[kind], 0.0f, 1.0f);
	return u * u;
}


/// Bands across a picture this many pixels wide, and the band a column (pixels from the picture's left edge) falls in.
inline int Band_Count(int width) { return std::max(1, (width + Look::BAND_PX - 1) / Look::BAND_PX); }
inline int Band_Of(int column, int width)
{
	int const band = (column >= 0) ? column / Look::BAND_PX : -((-column + Look::BAND_PX - 1) / Look::BAND_PX);
	return std::clamp(band, 0, Band_Count(width) - 1);
}


/// A band's centre from -1 (left edge) to 1 (right edge).
inline float Band_Across(int band, int width)
{
	int const bands = Band_Count(width);
	return (bands > 1) ? 2.0f * (static_cast<float>(band) + 0.5f) / static_cast<float>(bands) - 1.0f : 0.0f;
}


/// Pixels a band of a picture tall pixels high (its opaque rows) has sunk, t seconds after death: at 1 it is out of sight.
inline int Sink_Px(Kind kind, float t, uint32_t seed, int band, int width, int tall)
{
	float const start = Band_Start(kind, Band_Across(band, width), seed, band);
	return static_cast<int>(std::lround(Band_Sink(kind, t, start, seed, band) * static_cast<float>(std::max(tall, 0) + 2)));
}


/// Sideways shift in pixels of a tall structure's picture as it drops (0 for the others): it leans one way, by its seed.
inline float Lean_Px(Kind kind, float sink_share, int rise_px, uint32_t seed)
{
	if (kind != KIND_TALL) {
		return 0.0f;
	}
	float const side = (Hash01(seed, 99u) < 0.5f) ? -1.0f : 1.0f;
	return side * Look::LEAN_SHARE * static_cast<float>(std::max(rise_px, 0)) * std::clamp(sink_share, 0.0f, 1.0f);
}


/// Opacity share 0..1 of the dust, t seconds after death: up fast once the drop starts, thinning out over DUST_S.
inline float Dust_Level(float t)
{
	float const u = t - Look::DELAY_S;
	if (u <= 0.0f || u >= Look::DUST_S) {
		return 0.0f;
	}
	if (u < Look::DUST_PEAK_S) {
		return u / Look::DUST_PEAK_S;
	}
	float const v = (u - Look::DUST_PEAK_S) / (Look::DUST_S - Look::DUST_PEAK_S);
	return (1.0f - v) * (1.0f - v);
}


/// Puffs round the footprint, billows off the top and flung pieces for a footprint of this many cells.
/// <summary>
/// Strength 0..1 of the smoke leaving the wreck t seconds after death: it builds up as the drop starts, stays at
/// full strength while the wreck burns and thins out over SMOKE_FADE_S; 0 before SMOKE_START_S and after SMOKE_S.
/// </summary>
inline float Smoke_Level(float t)
{
	float const u = t - Look::SMOKE_START_S;
	if (u <= 0.0f || u >= Look::SMOKE_S) {
		return 0.0f;
	}
	float const up = std::min(1.0f, u / Look::SMOKE_FULL_S);
	float const left = (Look::SMOKE_S - u) / Look::SMOKE_FADE_S;
	return up * std::min(1.0f, left * left);
}


/// <summary>
/// Smoke puff slot (0 .. puffs - 1) t seconds after death: the share 0..1 of its life it has run (age) and the
/// time it left the wreck (born), so its strength is the smoke's level then (Smoke_Level(born)). Each slot restarts when its puff is
/// gone, staggered evenly. False while the slot has no puff (before the first or once the smoke has stopped).
/// </summary>
inline bool Smoke_Puff(float t, int slot, int puffs, float & age, float & born, int & cycle)
{
	if (puffs <= 0) {
		return false;
	}
	float const u = t - Look::SMOKE_START_S - Look::SMOKE_PUFF_S * static_cast<float>(slot) / static_cast<float>(puffs);
	if (u < 0.0f) {
		return false;
	}
	float const k = std::floor(u / Look::SMOKE_PUFF_S);
	age = u / Look::SMOKE_PUFF_S - k;
	born = t - age * Look::SMOKE_PUFF_S;
	cycle = static_cast<int>(k);
	return born < Look::SMOKE_START_S + Look::SMOKE_S;
}


/// The pixels a collapse sinks its whole picture by: from the highest top row of any part to the body's lowest base
/// row, so a part rising above the body (a dish, a smokestack) goes out of sight too.
inline int Sink_Span(int body_top, int body_bottom, int parts_top)
{
	return std::max(body_bottom - std::min(body_top, parts_top), 0);
}


inline int Skirt_Puffs(int cells) { return std::clamp(Look::SKIRT_MIN + Look::SKIRT_PER_CELL * cells, Look::SKIRT_MIN, Look::SKIRT_MAX); }
inline int Billows(int cells) { return std::clamp(Look::BILLOW_MIN + cells / 2, Look::BILLOW_MIN, Look::BILLOW_MAX); }
inline int Chunks(int cells) { return std::clamp(Look::CHUNK_MIN + cells, Look::CHUNK_MIN, Look::CHUNK_MAX); }
inline int Smoke_Puffs(int cells) { return std::clamp(Look::SMOKE_MIN + Look::SMOKE_PER_CELL * cells, Look::SMOKE_MIN, Look::SMOKE_MAX); }

}

#endif
