/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "cliffmath.h"
#include "rampcorners.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

/*
 * Ground that sinks or rises in play (a crater from an explosion, an ion storm bolt or a meteor, the pavement levelling
 * tool) as a graphical event (docs/gpu_damage_look.md, "Soil collapse and raise"). Pure functions: the timelines of
 * the old surface dropping into the hole and of the raised surface heaving and settling, the dust ring, the low dust
 * bank on the wind and the earth and dust skirt. No engine types, nothing saved and nothing the simulation reads; variation is a
 * hash of positions and frames, never the simulation's random numbers. cliffcollapse.cpp draws the results; tests/soilmath
 * checks them.
 */
namespace SoilMath {

namespace Look {
	// Lowered ground: the old surface stays on screen at its old height, cracks, then drops into the hole in slabs.
	static constexpr float SHUDDER_S = 0.22f;			// Lead-in: the old surface trembles and cracks open.
	static constexpr float RELEASE_SPREAD_S = 0.30f;	// Slabs let go over this span after the lead-in.
	static constexpr float SLAB_DROP_S = 0.85f;			// One slab's drop and fade.
	static constexpr float DROP_MIN_PX = 5.0f;			// A slab drops at least this far, even for a ramp-only change.
	static constexpr float SWAY_PX = 2.0f;				// Sideways wander of a dropping slab.
	static constexpr float SHUDDER_PX = 1.0f;
	static constexpr float SHUDDER_HZ = 30.0f;

	// Dust ring on the ground round the hole.
	static constexpr float RING_S = 0.70f;
	static constexpr float RING_LEPTONS = 300.0f;		// Radius at its widest for one cell; grows with the root of the cells.
	static constexpr float RING_A = 0.38f;

	// The low dust bank that hangs over the hole and drifts away on the wind.
	static constexpr int BANK_MIN = 5, BANK_PER_CELL = 2, BANK_MAX = 24;
	static constexpr float BANK_S = 10.0f;				// The bank thins out over this long after the drop.
	static constexpr float BANK_IN_S = 0.8f;			// ... and takes this long to gather.
	static constexpr float BANK_A = 0.24f;
	static constexpr float BANK_R_PX = 22.0f;
	static constexpr float BANK_LOW_LEPTONS = 24.0f, BANK_HIGH_LEPTONS = 70.0f;	// Height above the ground.
	static constexpr float WIND_LEPTONS_S = 36.0f;		// Drift with the wind; a gale doubles it.
	static constexpr float BANK_SPREAD_LEPTONS_S = 12.0f;	// The bank widens this fast.

	// Raised or levelled ground: the new surface heaves a little above its place and settles with a small rebound.
	static constexpr float HEAVE_PX_PER_LEVEL = 3.0f;
	static constexpr float HEAVE_MIN_PX = 2.0f, HEAVE_MAX_PX = 6.0f;
	static constexpr float HEAVE_RISE_S = 0.14f;		// Up to the crest ...
	static constexpr float SETTLE_S = 1.10f;			// ... and settled this long after the change.
	static constexpr float SETTLE_HZ = 2.6f;			// Rebounds a second while settling.
	static constexpr float SETTLE_DAMP_S = 0.26f;		// The rebound dies away with this time constant.
	static constexpr float SLAB_LAG_S = 0.12f;			// Slabs of the surface start up to this much apart.
	static constexpr int Q_HEAVE_TOP = 15;				// Crack code at the crest (fs_gputerrain.sc lead-in codes 0 .. 15).

	// Earth and dust skirt round raised ground: low puffs rolling out from it and clods tumbling off its edges.
	static constexpr int SKIRT_PER_CELL = 4;
	static constexpr int SKIRT_MAX = 80;
	static constexpr float SKIRT_LIFE_S = 2.4f;
	static constexpr float SKIRT_A = 0.34f;
	static constexpr float SKIRT_OUT_LEPTONS = 190.0f;	// Puffs roll out this far from the cell's middle.
	static constexpr float SKIRT_R0_PX = 6.0f, SKIRT_R1_PX = 17.0f;
	static constexpr int CLODS_PER_CELL = 3;
	static constexpr int CLODS_MAX = 60;
	static constexpr float CLOD_LIFE_S = 1.2f;
	static constexpr float CLOD_SPEED = 170.0f;			// Leptons per second outward.
	static constexpr float CLOD_UP = 300.0f;			// Leptons per second upward.

	// Records.
	static constexpr int EVENT_POOL = 24;
	static constexpr int MAX_CELLS = 96;				// Cells kept per event.
	static constexpr int JOIN_CELLS = 5;				// A change this close to an event, ...
	static constexpr int JOIN_FRAMES = 8;				// ... this few game frames after its last cell, joins it.
}

enum LookKind {
	LOOK_COLLAPSE = 0,		// Lowered ground: slab drop, dust ring, low dust bank on the wind.
	LOOK_RAISE = 1			// Raised or levelled ground: heave and settle, earth and dust skirt.
};

enum CauseKind {
	CAUSE_EXPLOSION = 0,	// A warhead with Deform= (combat.cpp).
	CAUSE_STORM = 1,		// The ion storm's bolt (Rule->IonStormWarhead).
	CAUSE_METEOR = 2,		// A meteor's crater (CraterLevel).
	CAUSE_LEVEL = 3,		// The pavement levelling tool (paveplan.cpp).
	CAUSE_VEINHOLE = 4,		// A veinhole monster placed in play sinks its pit (vein.cpp).
	CAUSE_COUNT = 5
};

inline char const * Cause_Name(int cause)
{
	switch (cause) {
		case CAUSE_STORM: return "storm";
		case CAUSE_METEOR: return "meteor";
		case CAUSE_LEVEL: return "level";
		case CAUSE_VEINHOLE: return "veinhole";
		default: return "explosion";
	}
}

using CliffMath::Clamp01;
using CliffMath::Hash01;
using CliffMath::Mix;
using CliffMath::Smoothstep;

// A cell's mean corner height in levels: its height plus the share its ramp lifts the corners.
inline float Mean_Level(int height, int ramp)
{
	if (ramp < 0 || ramp >= RampCorners::COUNT) {
		return static_cast<float>(height);
	}
	int sum = 0;
	for (int i = 0; i < RampCorners::CORNERS; ++i) {
		sum += RampCorners::Levels[ramp][i];
	}
	return static_cast<float>(height) + 0.25f * static_cast<float>(sum);
}

// 4-bit mask (top, right, bottom, left = bits 0..3) of cell corners whose level changed.
inline int Corner_Mask(int old_height, int old_ramp, int new_height, int new_ramp)
{
	int const oramp = (old_ramp >= 0 && old_ramp < RampCorners::COUNT) ? old_ramp : 0;
	int const nramp = (new_ramp >= 0 && new_ramp < RampCorners::COUNT) ? new_ramp : 0;
	int mask = 0;
	for (int i = 0; i < RampCorners::CORNERS; ++i) {
		int const oc = old_height + static_cast<int>(RampCorners::Levels[oramp][i]);
		int const nc = new_height + static_cast<int>(RampCorners::Levels[nramp][i]);
		if (oc != nc) {
			mask |= (1 << i);
		}
	}
	return (mask != 0) ? mask : 15;
}

// Ghost instance flag for soil collapse/raise: slab + 8 inside the 0..15 slab slot so fs_gputerrain.sc
// distinguishes horizontal Worley soil clods (8..15) from vertical rock-cliff strata (0..7) within 24-bit float integers.
inline float Soil_Ghost_Flag(int slab, int q)
{
	return CliffMath::GHOST_UNIT * static_cast<float>(1 + 8 + (slab & 7) + 16 * q);
}

inline bool Soil_Ghost_Decode(float flags, int & slab, int & q, bool & is_soil)
{
	int raw_slab = 0;
	if (!CliffMath::Ghost_Decode(flags, raw_slab, q)) {
		is_soil = false;
		slab = 0;
		return false;
	}
	is_soil = (raw_slab >= 8);
	slab = raw_slab & 7;
	return true;
}

// The look of a change: the levelling tool always settles, any other cause by the way the ground went.
inline LookKind Look_Of(int cause, float old_mean, float new_mean)
{
	if (cause == CAUSE_LEVEL || new_mean > old_mean) {
		return LOOK_RAISE;
	}
	return LOOK_COLLAPSE;
}

// Does a change at this cell offset and frame gap join an event whose last cell changed then?
inline bool Joins(int cell_dx, int cell_dy, int frame_gap)
{
	if (frame_gap < 0 || frame_gap > Look::JOIN_FRAMES) {
		return false;
	}
	return std::abs(cell_dx) <= Look::JOIN_CELLS && std::abs(cell_dy) <= Look::JOIN_CELLS;
}

// Size of the event from its cells: 1 for a single crater cell, more for a wide one.
inline float Event_Scale(int cells)
{
	return std::clamp(0.75f + 0.25f * std::sqrt(static_cast<float>(std::max(cells, 1))), 0.8f, 2.2f);
}

// Seconds the record is kept.
inline float End_S(LookKind look)
{
	if (look == LOOK_RAISE) {
		return std::max(Look::SKIRT_LIFE_S + 0.3f, Look::SETTLE_S + Look::SLAB_LAG_S);
	}
	return Look::SHUDDER_S + Look::RELEASE_SPREAD_S + Look::BANK_S * CliffMath::Look::POWDER_LIFE;
}

//---- Lowered ground ------------------------------------------------------------------------------------------------

// Seconds after the lead-in at which a slab lets go.
inline float Slab_Release(unsigned seed, int slab)
{
	return Hash01(seed, 140u + static_cast<unsigned>(slab)) * Look::RELEASE_SPREAD_S;
}

// A slab's own drop progress 0 .. 1, 'age' seconds after the change (0 in the lead-in).
inline float Slab_Drop_T(float age, unsigned seed, int slab)
{
	return Clamp01((age - Look::SHUDDER_S - Slab_Release(seed, slab)) / Look::SLAB_DROP_S);
}

// Is the old surface still on screen 'age' seconds after the change?
inline bool Old_Surface_Shown(float age)
{
	return age >= 0.0f && age < Look::SHUDDER_S + Look::RELEASE_SPREAD_S + Look::SLAB_DROP_S;
}

// Whole-pixel offset of a slab of the old surface: a tremble in the lead-in, then straight down by up to drop_px
// (the height it lost on screen), faster and faster, with a little sideways wander.
inline void Drop_Offset(float age, unsigned seed, int slab, float drop_px, int & dx, int & dy)
{
	dx = 0;
	dy = 0;
	if (age < 0.0f) {
		return;
	}
	if (age < Look::SHUDDER_S + Look::RELEASE_SPREAD_S && Slab_Drop_T(age, seed, slab) <= 0.0f) {
		float const ramp = Smoothstep(0.0f, Look::SHUDDER_S, age);
		unsigned const step = static_cast<unsigned>(age * Look::SHUDDER_HZ);
		float const amp = Look::SHUDDER_PX * (0.3f + 0.7f * ramp);
		dx = static_cast<int>(std::lround((Hash01(seed, 2u * step) - 0.5f) * 2.0f * amp));
		dy = static_cast<int>(std::lround((Hash01(seed, 2u * step + 1u) - 0.5f) * amp));
		return;
	}
	float const t = Slab_Drop_T(age, seed, slab);
	float const fall = std::max(drop_px, Look::DROP_MIN_PX) * t * t;
	float const sway = Look::SWAY_PX * (Hash01(seed, 300u + static_cast<unsigned>(slab)) - 0.5f) * 2.0f * t;
	dx = static_cast<int>(std::lround(sway));
	dy = static_cast<int>(std::lround(fall));
}

// The timeline code a slab of the old surface carries to fs_gputerrain.sc: 0 .. 15 the lead-in (cracks open), 16 .. 63
// the drop (dust coats it, then it erodes away).
inline int Drop_Q(float age, unsigned seed, int slab)
{
	if (age <= 0.0f) {
		return 0;
	}
	float const t = Slab_Drop_T(age, seed, slab);
	if (t <= 0.0f) {
		return static_cast<int>(std::lround(Clamp01(age / Look::SHUDDER_S) * static_cast<float>(CliffMath::Look::Q_SHUDDER_TOP)));
	}
	int const span = CliffMath::Look::Q_STEPS - CliffMath::Look::Q_SHUDDER_TOP - 1;
	return CliffMath::Look::Q_SHUDDER_TOP + 1 + static_cast<int>(std::lround(t * static_cast<float>(span)));
}

// Seconds since the first slab let go (0 before).
inline float Drop_Age(float age)
{
	return std::max(0.0f, age - Look::SHUDDER_S);
}

// The low dust bank's strength 0 .. 1, 'since' seconds after the drop started: it gathers, then thins out.
inline float Bank_Level(float since, float life_scale)
{
	if (since <= 0.0f) {
		return 0.0f;
	}
	float const life = Look::BANK_S * std::max(life_scale, 0.1f);
	if (since >= life) {
		return 0.0f;
	}
	float const in = Smoothstep(0.0f, Look::BANK_IN_S, since);
	float const u = since / life;
	return in * (1.0f - u) * (1.0f - u);
}

// How far the bank has drifted on a wind of strength 'gust' 0 .. 1 'since' seconds after the drop, leptons.
inline float Bank_Drift(float since, float gust)
{
	return std::max(since, 0.0f) * Look::WIND_LEPTONS_S * (1.0f + std::clamp(gust, 0.0f, 1.0f));
}

inline int Bank_Puffs(int cells)
{
	return std::clamp(Look::BANK_MIN + Look::BANK_PER_CELL * cells, Look::BANK_MIN, Look::BANK_MAX);
}

//---- Raised ground -------------------------------------------------------------------------------------------------

// The crest of the heave in pixels for a rise of 'levels' (a levelled cell that went down heaves by its change too).
inline float Heave_Amplitude(float levels)
{
	return std::clamp(Look::HEAVE_PX_PER_LEVEL * std::fabs(levels), Look::HEAVE_MIN_PX, Look::HEAVE_MAX_PX);
}

// Share 0 .. 1 of the crest a slab of the raised surface stands above its place 'age' seconds after the change: it
// pushes up to the crest, then settles with a small rebound that dies away; never below its place.
inline float Heave_Share(float age, unsigned seed, int slab)
{
	float const t = age - Look::SLAB_LAG_S * Hash01(seed, 420u + static_cast<unsigned>(slab));
	if (t <= 0.0f || t >= Look::SETTLE_S) {
		return 0.0f;
	}
	if (t < Look::HEAVE_RISE_S) {
		return Smoothstep(0.0f, Look::HEAVE_RISE_S, t);
	}
	float const u = t - Look::HEAVE_RISE_S;
	float const wave = std::exp(-u / Look::SETTLE_DAMP_S) * std::cos(6.2831853f * Look::SETTLE_HZ * u);
	float const tail = 1.0f - Smoothstep(Look::SETTLE_S - 0.25f, Look::SETTLE_S, t);
	return std::max(0.0f, wave) * tail;
}

// Is the raised surface still moving 'age' seconds after the change?
inline bool Heave_Shown(float age)
{
	return age >= 0.0f && age < Look::SETTLE_S + Look::SLAB_LAG_S;
}

// Whole-pixel offset of a slab of the raised surface (up the screen) and the crack code it carries.
inline void Heave_Offset(float age, unsigned seed, int slab, float amplitude_px, int & dx, int & dy, int & q)
{
	float const share = Heave_Share(age, seed, slab);
	float const variety = 0.7f + 0.6f * Hash01(seed, 460u + static_cast<unsigned>(slab));
	dx = 0;
	dy = -static_cast<int>(std::lround(share * amplitude_px * variety));
	q = static_cast<int>(std::lround(share * static_cast<float>(Look::Q_HEAVE_TOP)));
}

// The skirt's puff strength over its life 0 .. 1.
inline float Skirt_Envelope(float u)
{
	return CliffMath::Puff_Envelope(u);
}

}	// namespace SoilMath
