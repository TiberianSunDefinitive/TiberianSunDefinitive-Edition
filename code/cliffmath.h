/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "damagelook.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

/*
 * The collapse of a destructible cliff as a graphical event (docs/gpu_damage_look.md, "Cliff collapse"). Pure functions:
 * the timeline, the slabs of the old face, chain staggering, per-theatre dust and the effect curves, with no engine
 * types, nothing saved and nothing the simulation reads. cliffcollapse.cpp turns the results into terrain instances,
 * effect shapes and lights; tests/cliffmath checks them. Variation is a hash of positions and ids, never the
 * simulation's random numbers.
 */
namespace CliffMath {

// Tuning constants (every value is a guess until seen on screen).
namespace Look {
	// Timeline, seconds on the render clock from the frame the simulation collapses the cliff.
	static constexpr float SHUDDER_S = 0.32f;			// Lead-in: the face trembles and cracks open, dust and stones trickle.
	static constexpr float FALL_S = 1.55f;				// From release to the last slab gone.
	static constexpr float RELEASE_SPREAD_S = 0.50f;	// Slabs let go over this span.
	static constexpr float SLAB_FALL_S = 1.05f;			// One slab's own slide and fade.
	static constexpr float HAZE_S = 8.0f;				// The hanging dust thins over this long after the fall.
	static constexpr float SCREE_S = 20.0f;				// Scree fan and scorch fade into the new ground.
	static constexpr float RUBBLE_S = 60.0f;			// Settled stones stay this long.
	static constexpr float FRESH_EDGE_S = 30.0f;		// Fresh fracture edges on neighbouring sections.
	static constexpr float END_S = SHUDDER_S + FALL_S + RUBBLE_S;	// The event's record is kept this long.

	// The old face, in slabs (fs_gputerrain.sc picks each pixel's slab by position).
	static constexpr int SLABS = 8;
	static constexpr int Q_STEPS = 63;					// The timeline code a slab carries, 0 .. Q_STEPS.
	static constexpr int Q_SHUDDER_TOP = 15;			// Codes 0 .. 15 are the lead-in, 16 .. 63 the fall.
	static constexpr float SLIDE_PX = 46.0f;			// Slide along the fall line at full size.
	static constexpr float DROP_PX = 34.0f;				// Drop at full size (the slope's fall).
	static constexpr float SWAY_PX = 5.0f;				// Sideways wander of a slab.
	static constexpr float SHUDDER_PX = 1.6f;			// Trembling amplitude in the lead-in, pixels.
	static constexpr float SHUDDER_HZ = 30.0f;			// Trembling steps a second.
	static constexpr float DEPTH_BIAS = 8.0f;			// Ghost depth units toward the viewer (clears replacement slope ZData).
	static constexpr int MAX_GHOST_PIECES = 64;			// Cells of old face kept per event.

	// Chain: sections collapsing near each other in time and place are one event.
	static constexpr int CHAIN_RADIUS_CELLS = 16;
	static constexpr int CHAIN_WINDOW_FRAMES = 60;		// Game frames after the chain's first collapse.
	static constexpr float CHAIN_DELAY_PER_CELL_S = 0.045f;
	static constexpr float CHAIN_DELAY_MAX_S = 0.70f;
	static constexpr float CHAIN_SCALE_PER_SECTION = 0.22f;
	static constexpr float CHAIN_SCALE_MAX = 2.0f;
	static constexpr int FULL_SECTION_CELLS = 20;		// A whole stock section.

	// Dust.
	static constexpr float FRONT_REACH_LEPTONS = 840.0f;	// How far the rolling front travels at full size (3.3 cells).
	static constexpr float FRONT_RATE = 1.9f;				// Front = reach x (1 - exp(-rate x seconds)).
	static constexpr int DUST_PER_CELL = 3;					// Puffs of the front per cell of the old face.
	static constexpr float DUST_LIFE_S = 2.6f;
	static constexpr float DUST_R0_PX = 6.0f, DUST_R1_PX = 26.0f;
	static constexpr float DUST_A = 0.44f;
	static constexpr float TRICKLE_A = 0.22f;				// Lead-in dust, fainter.
	static constexpr float HAZE_A = 0.20f;					// Lingering haze at its start.
	static constexpr int HAZE_PUFFS = 14;
	static constexpr float HAZE_R_PX = 34.0f;
	static constexpr float TARGET_LUM = 0.58f;				// Dust brightness the tile colour is lifted to.
	static constexpr float DESATURATE = 0.60f;
	static constexpr float POWDER = 0.75f;					// Snow: share of the way to white.
	static constexpr float POWDER_LIFE = 1.25f;				// Powder hangs this much longer ...
	static constexpr float POWDER_ALPHA = 0.85f;			// ... and is this much thinner.
	static constexpr float WET_LIFE = 0.75f;				// Swampy ground (Firestorm) keeps its dust down.
	static constexpr float WET_ALPHA = 0.70f;
	static constexpr float GROUND_MIX = 0.35f;				// Share of the ground's own colour in the dust.
	static constexpr float GROUND_MIX_FS = 0.50f;			// ... on the Firestorm ground types.

	// Chunks: rock thrown from the slabs, bouncing down the slope and settling.
	static constexpr int CHUNKS_FULL = 26;
	static constexpr float CHUNK_SPEED = 230.0f;			// Leptons per second along the fall line.
	static constexpr float CHUNK_UP = 520.0f;				// Leptons per second upward.
	static constexpr float CHUNK_GRAVITY = 1700.0f;			// Leptons per second squared.
	static constexpr float CHUNK_REST = 0.42f;				// Bounce restitution.
	static constexpr float CHUNK_FRICTION = 2.2f;			// Slows the slide each second.
	static constexpr int CHUNK_BOUNCES = 4;
	static constexpr float CHUNK_PX = 1.6f;
	static constexpr float CHUNK_A = 0.90f;

	// Shock, light and shake.
	static constexpr float RING_LEPTONS = 900.0f;			// Ground ring radius at its widest.
	static constexpr float RING_S = 0.75f;
	static constexpr float RING_A = 0.40f;
	static constexpr float BEND_PX = 2.6f;					// Distortion of the ring.
	static constexpr float HEAT_PX = 1.8f;					// Pressure shimmer at the blast, brief.
	static constexpr float HEAT_S = 0.9f;
	static constexpr float LIGHT_PEAK = 0.55f;				// Flash light at release.
	static constexpr float LIGHT_FALL_S = 0.40f;
	static constexpr float LIGHT_REACH_LEPTONS = 1150.0f;
	static constexpr float SHAKE_PX = 3.0f;					// Most the picture moves.
	static constexpr float SHAKE_S = 0.9f;
	static constexpr float SHAKE_FALL_CELLS = 18.0f;		// Distance at which the shake is a quarter.
	static constexpr float SHAKE_REACH_CELLS = 36.0f;		// Beyond this, none.
	static constexpr float SHAKE_HZ = 30.0f;

	// The ground after.
	static constexpr float SCREE_A = 0.50f;
	static constexpr float SCREE_LEPTONS = 1050.0f;			// Length of the fan along the fall line.
	static constexpr float SCORCH_A = 0.55f;
	static constexpr int RUBBLE_FULL = 34;
	static constexpr float RUBBLE_PX = 1.8f;
	static constexpr float RUBBLE_A = 0.85f;
	static constexpr float EDGE_A = 0.60f;					// Pale fresh stone on neighbouring sections.
	static constexpr int EVENT_POOL = 12;
	static constexpr int MAX_QUADS_PER_EVENT = 700;
}

enum GroundKind {
	DUSTGROUND_ROCK = 0,		// Temperate and snow rock and the plain ground sets.
	DUSTGROUND_SAND,
	DUSTGROUND_CRYSTAL,			// Firestorm crystal ground.
	DUSTGROUND_SWAMP,			// Firestorm swamp.
	DUSTGROUND_MOLD,			// Firestorm blue mould.
	DUSTGROUND_ICE
};

// Collapse presentation style chosen by breakable piece kind (presentation only; rock = stock behaviour).
enum CollapseKind {
	COLLAPSE_ROCK = 0,
	COLLAPSE_GRAVEL,
	COLLAPSE_PALE_GRAVEL,
	COLLAPSE_FOREST,
	COLLAPSE_KIND_COUNT
};

struct CollapseStyle
{
	bool SlabCracks;		// Whether slabs split visually along fracture lines.
	float SlabFadeEnd;		// Fraction of slab travel over which intact face fades out (1.0 = full fall).
	float ChunkCountMult;	// Multiplier on bouncing stone count.
	float ChunkSizeMult;	// Multiplier on stone radius.
	float TrickleTimeMult;	// Multiplier on lead-in trickle duration.
	float DustAlphaMult;	// Multiplier on dust/haze/ring opacity.
	float DustLifeMult;		// Multiplier on dust hanging duration.
	float Brightness;		// Tint multiplier (1.0 = unchanged, < 1.0 darker).
	float EarthMix;			// Share of earth tone blended into dust (0 = none).
	float EarthR, EarthG, EarthB;
};

static constexpr CollapseStyle COLLAPSE_STYLES[COLLAPSE_KIND_COUNT] = {
	// Rock: stock behaviour.
	{ true,  1.00f, 1.0f, 1.0f, 1.00f, 1.00f, 1.00f, 1.00f, 0.00f, 0.00f, 0.00f, 0.00f },
	// Gravel: no slab cracks, slabs fade in first third, 2x stones at 0.5x size, earth tint, longer trickle.
	{ false, 0.33f, 2.0f, 0.5f, 1.60f, 1.05f, 1.15f, 0.96f, 0.32f, 0.54f, 0.44f, 0.32f },
	// Pale gravel: same motion as gravel with lighter dusty earth tint.
	{ false, 0.33f, 2.0f, 0.5f, 1.60f, 1.05f, 1.15f, 1.04f, 0.25f, 0.68f, 0.63f, 0.54f },
	// Forest: as gravel, darker, wet, less dust.
	{ false, 0.33f, 2.0f, 0.5f, 1.60f, 0.65f, 0.72f, 0.72f, 0.38f, 0.36f, 0.30f, 0.20f },
};

inline CollapseStyle const & Style_For(int collapse_kind)
{
	return COLLAPSE_STYLES[(collapse_kind >= 0 && collapse_kind < COLLAPSE_KIND_COUNT) ? collapse_kind : COLLAPSE_ROCK];
}

using DamageLook::Clamp01;
using DamageLook::Hash01;
using DamageLook::Mix;

inline float Smoothstep(float a, float b, float x)
{
	float const t = Clamp01((x - a) / (b - a));
	return t * t * (3.0f - 2.0f * t);
}

// Where the event stands at 'age' seconds (negative: not started).
struct Timeline
{
	bool Started;
	bool Done;
	float Shudder;			// 0 .. 1 over the lead-in.
	float FallAge;			// Seconds since release (0 until released).
	float Fall;				// 0 .. 1 over the fall.
	float Aftermath;		// Seconds since the last slab went.
};

inline Timeline Timeline_At(float age)
{
	Timeline t = { false, false, 0.0f, 0.0f, 0.0f, 0.0f };
	if (age < 0.0f) {
		return t;
	}
	t.Started = true;
	t.Shudder = Clamp01(age / Look::SHUDDER_S);
	float const fall_age = age - Look::SHUDDER_S;
	if (fall_age > 0.0f) {
		t.FallAge = fall_age;
		t.Fall = Clamp01(fall_age / Look::FALL_S);
		t.Aftermath = std::max(0.0f, fall_age - Look::FALL_S);
	}
	t.Done = age >= Look::END_S;
	return t;
}

// Seconds after release at which a slab lets go.
inline float Slab_Release(unsigned seed, int slab)
{
	return Hash01(seed, 100u + static_cast<unsigned>(slab)) * Look::RELEASE_SPREAD_S;
}

// A slab's own progress 0 .. 1 (0 until it lets go).
inline float Slab_T(float fall_age, unsigned seed, int slab)
{
	return Clamp01((fall_age - Slab_Release(seed, slab)) / Look::SLAB_FALL_S);
}

// The timeline code a slab carries to the shader: 0 .. 15 the lead-in, 16 .. 63 the fall.
inline int Slab_Q(Timeline const & tl, unsigned seed, int slab)
{
	bool const released = tl.FallAge > Slab_Release(seed, slab);
	if (!released) {
		return static_cast<int>(std::lround(tl.Shudder * static_cast<float>(Look::Q_SHUDDER_TOP)));
	}
	float const t = Slab_T(tl.FallAge, seed, slab);
	int const span = Look::Q_STEPS - Look::Q_SHUDDER_TOP - 1;
	return Look::Q_SHUDDER_TOP + 1 + static_cast<int>(std::lround(t * static_cast<float>(span)));
}

// Timeline code adjusted by collapse style (gravel/pale/forest fade out over the first third of the fall).
inline int Slab_Q_Styled(Timeline const & tl, unsigned seed, int slab, int collapse_kind)
{
	CollapseStyle const & style = Style_For(collapse_kind);
	if (style.SlabFadeEnd >= 0.99f) {
		return Slab_Q(tl, seed, slab);
	}
	bool const released = tl.FallAge > Slab_Release(seed, slab);
	if (!released) {
		return static_cast<int>(std::lround(tl.Shudder * static_cast<float>(Look::Q_SHUDDER_TOP)));
	}
	float const t = Clamp01(Slab_T(tl.FallAge, seed, slab) / style.SlabFadeEnd);
	int const span = Look::Q_STEPS - Look::Q_SHUDDER_TOP - 1;
	return Look::Q_SHUDDER_TOP + 1 + static_cast<int>(std::lround(t * static_cast<float>(span)));
}

// The instance flag the terrain pass adds (fs_gputerrain.sc: floor(flags / 8192) = 1 + slab + 16 q).
static constexpr float GHOST_UNIT = 8192.0f;

inline float Ghost_Flag(int slab, int q)
{
	return GHOST_UNIT * static_cast<float>(1 + slab + 16 * q);
}

inline bool Ghost_Decode(float flags, int & slab, int & q)
{
	int const g = static_cast<int>(std::floor(flags / GHOST_UNIT));
	if (g < 1) {
		return false;
	}
	slab = (g - 1) % 16;
	q = (g - 1) / 16;
	return true;
}

// The unit screen direction of the fall line from the fall direction in cells.
inline void Fall_Screen(int cell_dx, int cell_dy, float & sx, float & sy)
{
	float x = 24.0f * static_cast<float>(cell_dx - cell_dy);
	float y = 12.0f * static_cast<float>(cell_dx + cell_dy);
	float const len = std::sqrt(x * x + y * y);
	if (len < 0.001f) {
		sx = 0.0f;
		sy = 1.0f;
		return;
	}
	sx = x / len;
	sy = y / len;
}

// Whole-pixel offset of one slab (screen pixels) at fall age 'fall_age'; scale is the event's size.
inline void Slab_Offset(float fall_age, unsigned seed, int slab, float fall_x, float fall_y, float scale, int & dx, int & dy)
{
	float const t = Slab_T(fall_age, seed, slab);
	if (t <= 0.0f) {
		dx = 0;
		dy = 0;
		return;
	}
	float const variety = 0.70f + 0.60f * Hash01(seed, 200u + static_cast<unsigned>(slab));
	float const slide = Look::SLIDE_PX * scale * variety * t * t;
	float const drop = Look::DROP_PX * scale * std::pow(t, 2.2f);
	float const sway = Look::SWAY_PX * (Hash01(seed, 300u + static_cast<unsigned>(slab)) - 0.5f) * 2.0f * t;
	dx = static_cast<int>(std::lround(fall_x * slide + sway));
	dy = static_cast<int>(std::lround(fall_y * slide + drop));
}

// The tremble of the whole face in the lead-in (whole pixels).
inline void Shudder_Offset(float age, unsigned seed, float scale, int & dx, int & dy)
{
	if (age < 0.0f || age >= Look::SHUDDER_S + Look::RELEASE_SPREAD_S) {
		dx = 0;
		dy = 0;
		return;
	}
	float const ramp = Smoothstep(0.0f, Look::SHUDDER_S, age);
	float const amp = Look::SHUDDER_PX * scale * (0.25f + 0.75f * ramp);
	unsigned const step = static_cast<unsigned>(age * Look::SHUDDER_HZ);
	dx = static_cast<int>(std::lround((Hash01(seed, 2u * step) - 0.5f) * 2.0f * amp));
	dy = static_cast<int>(std::lround((Hash01(seed, 2u * step + 1u) - 0.5f) * amp));
}

// Chain: does a collapse at this cell offset and frame gap join a chain that began at the first one?
inline bool Joins_Chain(int cell_dx, int cell_dy, int frame_gap)
{
	if (frame_gap < 0 || frame_gap > Look::CHAIN_WINDOW_FRAMES) {
		return false;
	}
	int const r = Look::CHAIN_RADIUS_CELLS;
	return cell_dx * cell_dx + cell_dy * cell_dy <= r * r;
}

// Seconds a joining section waits (its old face stays and trembles), from its distance to the chain's first section.
inline float Chain_Delay(int cell_dx, int cell_dy)
{
	float const d = std::sqrt(static_cast<float>(cell_dx * cell_dx + cell_dy * cell_dy));
	return std::min(Look::CHAIN_DELAY_MAX_S, d * Look::CHAIN_DELAY_PER_CELL_S);
}

// Size of the event: grows with the sections in the chain (a long run) and the cells of the section.
inline float Event_Scale(int sections, int cells)
{
	float const chain = std::min(Look::CHAIN_SCALE_MAX, 1.0f + static_cast<float>(std::max(0, sections - 1)) * Look::CHAIN_SCALE_PER_SECTION);
	float const own = std::clamp(static_cast<float>(cells) / static_cast<float>(Look::FULL_SECTION_CELLS), 0.55f, 1.25f);
	return chain * own;
}

// The dust and rubble colours of a place.
struct Material
{
	float DustR, DustG, DustB;
	float DustA;			// Multiplier on the dust strength.
	float Life;				// Multiplier on how long the dust hangs.
	float ChunkR, ChunkG, ChunkB;
	float Powder;			// 0 rock dust, 1 snow powder.
};

// The tile's own colours (the radar colours of the old face and of the ground below, 0 .. 1), lifted to dust.
inline Material Material_For(bool snow, int ground, float cliff_r, float cliff_g, float cliff_b, float ground_r, float ground_g, float ground_b)
{
	bool const fs = ground == DUSTGROUND_CRYSTAL || ground == DUSTGROUND_SWAMP || ground == DUSTGROUND_MOLD;
	float const mix = fs ? Look::GROUND_MIX_FS : Look::GROUND_MIX;
	float r = cliff_r + (ground_r - cliff_r) * mix;
	float g = cliff_g + (ground_g - cliff_g) * mix;
	float b = cliff_b + (ground_b - cliff_b) * mix;
	float const lum = 0.2126f * r + 0.7152f * g + 0.0722f * b;
	float const lift = std::clamp(Look::TARGET_LUM / std::max(lum, 0.12f), 1.0f, 4.0f);
	r *= lift;
	g *= lift;
	b *= lift;
	float const grey = 0.2126f * r + 0.7152f * g + 0.0722f * b;
	r += (grey - r) * Look::DESATURATE;
	g += (grey - g) * Look::DESATURATE;
	b += (grey - b) * Look::DESATURATE;
	Material m = {};
	m.DustA = 1.0f;
	m.Life = 1.0f;
	m.Powder = 0.0f;
	// Rubble keeps the rock's own darker shade.
	m.ChunkR = std::clamp(r * 0.55f, 0.08f, 0.9f);
	m.ChunkG = std::clamp(g * 0.55f, 0.08f, 0.9f);
	m.ChunkB = std::clamp(b * 0.55f, 0.08f, 0.9f);
	if (snow || ground == DUSTGROUND_ICE) {
		r += (0.93f - r) * Look::POWDER;
		g += (0.95f - g) * Look::POWDER;
		b += (1.00f - b) * Look::POWDER;
		m.DustA = Look::POWDER_ALPHA;
		m.Life = Look::POWDER_LIFE;
		m.Powder = 1.0f;
		m.ChunkR = std::clamp(m.ChunkR + 0.18f, 0.0f, 0.9f);
		m.ChunkG = std::clamp(m.ChunkG + 0.18f, 0.0f, 0.9f);
		m.ChunkB = std::clamp(m.ChunkB + 0.20f, 0.0f, 0.9f);
	} else if (ground == DUSTGROUND_SWAMP) {
		m.DustA = Look::WET_ALPHA;
		m.Life = Look::WET_LIFE;
	}
	m.DustR = std::clamp(r, 0.18f, 0.97f);
	m.DustG = std::clamp(g, 0.18f, 0.97f);
	m.DustB = std::clamp(b, 0.18f, 0.97f);
	return m;
}

// Material adjusted for a breakable slope's collapse style (earth tint, wetness, brightness).
inline Material Material_For_Style(bool snow, int ground, int collapse_kind, float cliff_r, float cliff_g, float cliff_b, float ground_r, float ground_g, float ground_b)
{
	Material m = Material_For(snow, ground, cliff_r, cliff_g, cliff_b, ground_r, ground_g, ground_b);
	CollapseStyle const & style = Style_For(collapse_kind);
	if (style.EarthMix > 0.0f) {
		m.DustR = m.DustR + (style.EarthR - m.DustR) * style.EarthMix;
		m.DustG = m.DustG + (style.EarthG - m.DustG) * style.EarthMix;
		m.DustB = m.DustB + (style.EarthB - m.DustB) * style.EarthMix;
	}
	m.DustR = std::clamp(m.DustR * style.Brightness, 0.10f, 0.97f);
	m.DustG = std::clamp(m.DustG * style.Brightness, 0.10f, 0.97f);
	m.DustB = std::clamp(m.DustB * style.Brightness, 0.10f, 0.97f);
	m.ChunkR = std::clamp(m.ChunkR * style.Brightness, 0.05f, 0.90f);
	m.ChunkG = std::clamp(m.ChunkG * style.Brightness, 0.05f, 0.90f);
	m.ChunkB = std::clamp(m.ChunkB * style.Brightness, 0.05f, 0.90f);
	m.DustA *= style.DustAlphaMult;
	m.Life *= style.DustLifeMult;
	return m;
}

// How far the rolling dust front has travelled, leptons, 'seconds' after release.
inline float Front_Reach(float seconds, float scale)
{
	if (seconds <= 0.0f) {
		return 0.0f;
	}
	return Look::FRONT_REACH_LEPTONS * scale * (1.0f - std::exp(-Look::FRONT_RATE * seconds));
}

// A puff's strength over its life 0 .. 1: quick in, long thin out.
inline float Puff_Envelope(float u)
{
	if (u <= 0.0f || u >= 1.0f) {
		return 0.0f;
	}
	return Smoothstep(0.0f, 0.10f, u) * std::pow(1.0f - u, 1.3f);
}

// The lingering haze 1 -> 0 over HAZE_S after the fall.
inline float Haze_Strength(float aftermath, float life_scale)
{
	float const u = aftermath / (Look::HAZE_S * life_scale);
	if (u >= 1.0f) {
		return 0.0f;
	}
	return std::pow(1.0f - std::max(0.0f, u), 1.5f);
}

// Height of a bouncing chunk above the floor after 't' seconds (closed form, a few bounces, then rest).
inline float Bounce_Height(float t, float up_speed, float gravity, float restitution, int bounces)
{
	if (t <= 0.0f) {
		return 0.0f;
	}
	float v = up_speed;
	float remaining = t;
	for (int i = 0; i <= bounces; ++i) {
		float const flight = 2.0f * v / gravity;
		if (remaining < flight) {
			return std::max(0.0f, v * remaining - 0.5f * gravity * remaining * remaining);
		}
		remaining -= flight;
		v *= restitution;
	}
	return 0.0f;
}

// Distance a chunk has slid along the fall line, leptons: speed with friction, so it stops.
inline float Chunk_Slide(float t, float speed)
{
	if (t <= 0.0f) {
		return 0.0f;
	}
	return speed * (1.0f - std::exp(-Look::CHUNK_FRICTION * t)) / Look::CHUNK_FRICTION;
}

// Pixels the picture moves for the shake of a collapse 'age' seconds after release at 'cells' from the view's centre.
inline float Shake_Amplitude(float since_release, float scale, float cells)
{
	if (since_release < 0.0f || since_release > Look::SHAKE_S || cells > Look::SHAKE_REACH_CELLS) {
		return 0.0f;
	}
	float const u = since_release / Look::SHAKE_S;
	float const env = std::exp(-3.5f * u) * Smoothstep(0.0f, 0.04f, u);
	float const d = cells / Look::SHAKE_FALL_CELLS;
	float const falloff = 1.0f / (1.0f + d * d);
	return std::min(Look::SHAKE_PX, Look::SHAKE_PX * scale * env * falloff * 1.35f);
}

inline void Shake_Offset(float since_release, unsigned seed, float amplitude, int & dx, int & dy)
{
	unsigned const step = static_cast<unsigned>(std::max(0.0f, since_release) * Look::SHAKE_HZ);
	dx = static_cast<int>(std::lround((Hash01(seed, 7u * step) - 0.5f) * 2.0f * amplitude));
	dy = static_cast<int>(std::lround((Hash01(seed, 7u * step + 3u) - 0.5f) * 2.0f * amplitude));
}

// Light of the blast 0 .. LIGHT_PEAK, 'since_release' seconds after release.
inline float Flash_Strength(float since_release)
{
	if (since_release < 0.0f) {
		return 0.0f;
	}
	return Look::LIGHT_PEAK * std::exp(-since_release / Look::LIGHT_FALL_S * 2.0f) * Smoothstep(0.0f, 0.03f, since_release);
}

// A settled stone's place in the fan: along 0 .. 1 down the fall line, across -1 .. 1.
inline void Rubble_Place(unsigned seed, int index, float & along, float & across)
{
	float const a = Hash01(seed, 500u + static_cast<unsigned>(index));
	along = 0.05f + 0.95f * std::pow(a, 1.35f);
	float const spread = 0.30f + 0.70f * along;
	across = (Hash01(seed, 600u + static_cast<unsigned>(index)) * 2.0f - 1.0f) * spread;
}

}	// namespace CliffMath
