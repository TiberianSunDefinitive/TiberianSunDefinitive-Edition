/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#ifndef IONCHARGE_H
#define IONCHARGE_H

/*
 * Ion storm charge on vehicles, aircraft and structures (render only): when one object crackles.
 * Each object has its own schedule, a pure function of its key and the render clock, so nothing
 * is stored, saved or read by the simulation. An object is dark about nineteen twentieths of the
 * time; now and then it crackles for a quarter to half a second, a vehicle a little more often than
 * a structure, so of six objects none is lit at most moments and three at once almost never. Time is
 * cut into slots, each object's slots starting at its own offset; a slot holds at most one event, at
 * a hashed moment in its first half and of a hashed length, so an object's events are at least
 * MIN_GAP_MS apart, and whether a slot holds one is a hashed draw against the object's odds. A
 * lightning strike near an object may add one event of its own shortly after the strike.
 */

#include <algorithm>
#include <cstdint>

namespace IonCharge
{

inline constexpr uint32_t SLOT_MS = 5000;			// One draw per object per slot.
inline constexpr float BASE_ODDS = 0.46f;			// Odds of an event in a slot at eagerness 1: one about every 11 s, lit under 4 percent of the time.
inline constexpr uint32_t EVENT_MIN_MS = 250;		// An event lasts this ...
inline constexpr uint32_t EVENT_MAX_MS = 550;		// ... to this.
inline constexpr uint32_t START_SPAN_MS = SLOT_MS / 2;	// An event starts within this long of its slot's start, so it ends inside the slot.
inline constexpr uint32_t MIN_GAP_MS = SLOT_MS - START_SPAN_MS - EVENT_MAX_MS;	// The least time between two scheduled events of one object.
inline constexpr float TALL_LO_PX = 28.0f;			// Objects this tall on screen have eagerness 1 ...
inline constexpr float TALL_HI_PX = 120.0f;			// ... and this tall TALL_EAGER.
inline constexpr float TALL_EAGER = 1.4f;
inline constexpr float VEHICLE_EAGER = 1.4f;		// Vehicles and aircraft, whatever their size: about half the crackles in a mixed view are theirs.
inline constexpr float STRIKE_ODDS = 0.35f;			// Odds that a strike right beside an object sets it off ...
inline constexpr uint32_t STRIKE_SPREAD_MS = 800;	// ... within this long after the strike ...
inline constexpr float STRIKE_RADIUS_PX = 360.0f;	// ... falling off over this distance (view pixels, 2:1 ellipse).
inline constexpr float CHARGE_ONLY = 262144.0f;		// Added to a record's tag: the record takes the crackle and no weather film.
inline constexpr float ARC_SHARE = 0.25f;			// A spark's half length as a share of the image's smaller side ...
inline constexpr float ARC_HALF_MIN_PX = 3.0f;		// ... at least this ...
inline constexpr float ARC_HALF_MAX_PX = 12.0f;		// ... and at most this: no spark is longer than 24 pixels, on a facade either.

struct Event
{
	float Strength = 0.0f;	// 0 none .. 1 the event's brightest moment.
	uint32_t Seed = 0;		// The event's own number: the shader shapes its arcs from it.
};

inline uint32_t Hash(uint32_t a, uint32_t b)
{
	uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
	h ^= h >> 16;
	h *= 0x85EBCA6Bu;
	h ^= h >> 13;
	h *= 0xC2B2AE35u;
	h ^= h >> 16;
	return h;
}

inline float Unit(uint32_t h)
{
	return static_cast<float>(h >> 8) / 16777216.0f;
}

/// <summary>
/// Half the length in pixels of a spark on an image w by h pixels (fs_gpusprite.sc holds the same numbers).
/// </summary>
inline float Arc_Half_Length(float w, float h)
{
	return std::clamp(ARC_SHARE * std::min(w, h), ARC_HALF_MIN_PX, ARC_HALF_MAX_PX);
}

/// <summary>
/// The schedule key of an object: id is the object's own number, unique among live objects, kind its RTTI.
/// </summary>
inline uint32_t Key(uint32_t id, uint32_t kind)
{
	return Hash(id, kind + 0xC0DEu);
}

/// <summary>
/// An event's brightness at u (0 start .. 1 end): a sharp start, a flicker in eight steps that holds
/// its level, and a fall over the last quarter.
/// </summary>
inline float Envelope(float u, uint32_t seed)
{
	if (u < 0.0f || u >= 1.0f) {
		return 0.0f;
	}
	float const attack = std::min(u / 0.05f, 1.0f);
	float const fall = std::min((1.0f - u) / 0.25f, 1.0f);
	float const flick = 0.50f + 0.50f * Unit(Hash(seed, static_cast<uint32_t>(u * 8.0f) + 17u));
	return std::clamp(attack * fall * flick, 0.0f, 1.0f);
}

/// <summary>
/// How readily a structure crackles: 1 for a low one, up to TALL_EAGER for a tall one.
/// </summary>
inline float Eagerness(float height_px)
{
	float const t = std::clamp((height_px - TALL_LO_PX) / (TALL_HI_PX - TALL_LO_PX), 0.0f, 1.0f);
	return 1.0f + (TALL_EAGER - 1.0f) * t * t * (3.0f - 2.0f * t);
}

/// <summary>
/// The object's own event at clock_ms, if one is running. storm (0 .. 1) scales the odds.
/// </summary>
inline Event Scheduled(uint32_t key, uint32_t clock_ms, float eagerness, float storm)
{
	Event e;
	uint32_t const tt = clock_ms + Hash(key, 0xA511u) % SLOT_MS;
	uint32_t const slot = tt / SLOT_MS;
	uint32_t const into = tt % SLOT_MS;
	float const odds = std::clamp(BASE_ODDS * eagerness * storm, 0.0f, 0.9f);
	uint32_t const h = Hash(key, slot);
	if (Unit(h) >= odds) {
		return e;
	}
	uint32_t const h2 = Hash(h, 0x51DEu);
	uint32_t const start = h2 % START_SPAN_MS;
	uint32_t const length = EVENT_MIN_MS + (h2 >> 12) % (EVENT_MAX_MS - EVENT_MIN_MS + 1);
	if (into >= start && into - start < length) {
		e.Strength = Envelope(static_cast<float>(into - start) / static_cast<float>(length), h2);
		e.Seed = h2;
	}
	return e;
}

/// <summary>
/// The event a lightning strike sets off on the object: strike is the strike's number, since_ms the
/// time since it landed, nearness 0 (far) .. 1 (beside it).
/// </summary>
inline Event Struck(uint32_t key, uint32_t strike, uint32_t since_ms, float nearness)
{
	Event e;
	uint32_t const h = Hash(key ^ 0x5712u, strike);
	if (Unit(h) >= STRIKE_ODDS * std::clamp(nearness, 0.0f, 1.0f)) {
		return e;
	}
	uint32_t const h2 = Hash(h, 0xB017u);
	uint32_t const start = h2 % STRIKE_SPREAD_MS;
	uint32_t const length = EVENT_MIN_MS + (h2 >> 12) % (EVENT_MAX_MS - EVENT_MIN_MS + 1);
	if (since_ms >= start && since_ms - start < length) {
		e.Strength = Envelope(static_cast<float>(since_ms - start) / static_cast<float>(length), h2);
		e.Seed = h2;
	}
	return e;
}

/// <summary>
/// A strike's nearness to a point (dx, dy) screen pixels away: 1 beside it, 0 far (2:1 ellipse).
/// </summary>
inline float Nearness(float dx, float dy)
{
	float const x = dx / STRIKE_RADIUS_PX;
	float const y = 2.0f * dy / STRIKE_RADIUS_PX;
	float const q = x * x + y * y;
	return (q < 1.0f) ? (1.0f - q) * (1.0f - q) : 0.0f;
}

inline Event Stronger(Event const & a, Event const & b)
{
	return (b.Strength > a.Strength) ? b : a;
}

/// <summary>
/// The event as the sprite record's tag (fs_gpusprite.sc reads it from the weathering texel's x):
/// 1 + 2 * level (0 .. 255) + 512 * seed (0 .. 255). 1 is "weathered, no event".
/// </summary>
inline float Code(Event const & e)
{
	int const level = std::clamp(static_cast<int>(e.Strength * 255.0f + 0.5f), 0, 255);
	if (level == 0) {
		return 1.0f;
	}
	return 1.0f + 2.0f * static_cast<float>(level) + 512.0f * static_cast<float>((e.Seed >> 5) & 0xFFu);
}

inline void Decode(float code, float & strength, float & seed)
{
	int const v = (static_cast<int>(code + 0.5f) - 1) / 2;
	strength = static_cast<float>(v & 0xFF) / 255.0f;
	seed = static_cast<float>((v >> 8) & 0xFF) / 255.0f;
}

}	// namespace IonCharge

#endif
