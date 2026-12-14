/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Vein tendrils grabbing a unit the veins are hurting (render only; the simulation is only read).
//
// One Grip per unit: up to MAX_TENDRILS tendrils, each rooted on a vein cell near the unit. A tendril lunges at the unit,
// holds on while the unit is hurt, and tears loose when the unit has dragged it past its release stretch (1.25 to 1.5 cells
// from its root) or the veins have stopped hurting the unit for GRACE_S. A torn tendril whips back into the veins over
// SNAP_S and its slot is free again. While the unit is hurt, new tendrils keep lunging until the grip holds its target count.
//
// Positions are world leptons, times are seconds of the render clock (smoothed game seconds). Variation comes from a hash of
// the unit's id and a spawn counter, never from a simulation random number. Nothing here changes what the unit does.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace VeinGrip {

inline constexpr int MAX_TENDRILS = 6;
inline constexpr int MAX_ROOTS = 24;				// Root candidates the caller may offer in one step.

inline constexpr float LEPTONS_PER_CELL = 256.0f;
inline constexpr float LUNGE_S = 0.22f;				// From the root to the hull.
inline constexpr float SNAP_S = 0.40f;				// From tearing loose to gone into the veins.
inline constexpr float GRACE_S = 0.90f;				// Held this long after the veins last hurt the unit (VEINATAC comes and goes).
inline constexpr float SPAWN_GAP_S = 0.13f;			// Fewest seconds between two lunges of one grip.
inline constexpr float RELEASE_MIN_CELLS = 1.25f;	// A tendril tears loose past this many cells of stretch ...
inline constexpr float RELEASE_MAX_CELLS = 1.50f;	// ... up to this many (per tendril, from its hash).
inline constexpr float REACH_SHARE = 0.90f;			// A new tendril only roots within this share of its release stretch.
inline constexpr float SLACK_CELLS = 0.85f;			// Stretch below which a held tendril hangs slack (strain 0).
inline constexpr float STALE_S = 2.0f;				// A grip not stepped for this long is dropped.

enum Phase : int {
	PHASE_FREE = 0,
	PHASE_LUNGE = 1,
	PHASE_HELD = 2,
	PHASE_SNAP = 3
};

inline uint32_t Mix(uint32_t a, uint32_t b)
{
	uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12;
	h *= 0x297A2D39u;
	h ^= h >> 15;
	return h;
}

// 0 .. 1 from a hash.
inline float Unit_Float(uint32_t h)
{
	return float(h >> 8) * (1.0f / 16777216.0f);
}

struct Root
{
	int X = 0;				// Leptons.
	int Y = 0;
	float LeanX = 0.0f;		// Screen direction the vein branch runs out at the root (away from its hole); 0, 0 for none.
	float LeanY = 0.0f;
};

struct Tendril
{
	int Phase = PHASE_FREE;
	float Start = 0.0f;			// Render seconds the phase began.
	Root At;					// Where it grows out of the veins.
	float Around = 0.0f;		// -1 .. 1: where across the hull it latches, from the side facing its root.
	float Rise = 0.0f;			// 0 .. 1: how high on the grab band (a third of the hull for a vehicle, the ankle for infantry).
	float Release = 0.0f;		// Stretch in leptons at which it tears loose.
	uint32_t Seed = 0;
	float SnapX = 0.0f;			// Leptons from the root to the unit when it tore loose.
	float SnapY = 0.0f;
};

struct Grip
{
	uint32_t Seed = 0;
	int Target = 0;				// Tendrils it tries to hold.
	bool Infantry = false;
	float LastHurt = -1.0e9f;	// Render seconds the unit was last on a cell the veins were hurting it from.
	float LastSpawn = -1.0e9f;
	float LastStep = -1.0e9f;
	uint32_t Spawned = 0;
	Tendril T[MAX_TENDRILS];
};

inline float Stretch(Tendril const & t, int unit_x, int unit_y)
{
	float const dx = float(unit_x - t.At.X);
	float const dy = float(unit_y - t.At.Y);
	return std::sqrt(dx * dx + dy * dy);
}

inline void Reset(Grip & g, uint32_t seed, bool infantry, float now)
{
	g = Grip{};
	g.Seed = seed;
	g.Infantry = infantry;
	g.Target = infantry ? 1 + int(seed % 2u) : 3 + int((seed >> 4) % 4u);
	g.LastStep = now;
}

inline void Init(Grip & g, uint32_t unit_id, bool infantry, float now)
{
	Reset(g, Mix(unit_id, 0x5EEDu), infantry, now);
}

inline int Count(Grip const & g, int phase)
{
	int n = 0;
	for (Tendril const & t : g.T) {
		n += (t.Phase == phase) ? 1 : 0;
	}
	return n;
}

inline int Holding(Grip const & g)
{
	return Count(g, PHASE_LUNGE) + Count(g, PHASE_HELD);
}

inline bool Idle(Grip const & g)
{
	return Count(g, PHASE_FREE) == MAX_TENDRILS;
}

inline void Snap(Tendril & t, float now, int unit_x, int unit_y)
{
	t.Phase = PHASE_SNAP;
	t.Start = now;
	t.SnapX = float(unit_x - t.At.X);
	t.SnapY = float(unit_y - t.At.Y);
}

/*
 * One rendered frame of a grip. hurt: the unit stands on a cell the veins are hurting it from. roots: vein cells near the unit
 * a new tendril may grow out of (root_count of them, at most MAX_ROOTS are read). Returns the slot of a tendril that lunged
 * this step, or -1.
 */
inline int Step(Grip & g, float now, int unit_x, int unit_y, bool hurt, Root const * roots, int root_count)
{
	if (now < g.LastStep - 1.0f) {
		// The render clock went back (a load): start over.
		Reset(g, g.Seed, g.Infantry, now);
	}
	g.LastStep = now;
	if (hurt) {
		g.LastHurt = now;
	}
	bool const held = (now - g.LastHurt) <= GRACE_S;

	for (Tendril & t : g.T) {
		if (t.Phase == PHASE_LUNGE && now - t.Start >= LUNGE_S) {
			t.Phase = PHASE_HELD;
			t.Start += LUNGE_S;
		}
		if (t.Phase == PHASE_LUNGE || t.Phase == PHASE_HELD) {
			if (!held || Stretch(t, unit_x, unit_y) > t.Release) {
				Snap(t, now, unit_x, unit_y);
			}
		} else if (t.Phase == PHASE_SNAP && now - t.Start >= SNAP_S) {
			t.Phase = PHASE_FREE;
		}
	}

	if (!hurt || Holding(g) >= g.Target || now - g.LastSpawn < SPAWN_GAP_S || roots == nullptr || root_count <= 0) {
		return -1;
	}
	int slot = -1;
	for (int i = 0; i < MAX_TENDRILS; ++i) {
		if (g.T[i].Phase == PHASE_FREE) {
			slot = i;
			break;
		}
	}
	if (slot < 0) {
		return -1;
	}

	uint32_t const h = Mix(g.Seed, g.Spawned + 1u);
	float const release_cells = RELEASE_MIN_CELLS + (RELEASE_MAX_CELLS - RELEASE_MIN_CELLS) * Unit_Float(Mix(h, 1u));
	float const release = release_cells * LEPTONS_PER_CELL;

	// The nearest roots win, shuffled a little by the hash; a root another live tendril grows from is passed over.
	int best = -1;
	float best_score = 0.0f;
	int const n = std::min(root_count, MAX_ROOTS);
	for (int r = 0; r < n; ++r) {
		Root const & c = roots[r];
		bool taken = false;
		for (Tendril const & t : g.T) {
			taken = taken || (t.Phase != PHASE_FREE && t.At.X == c.X && t.At.Y == c.Y);
		}
		if (taken) {
			continue;
		}
		float const dx = float(unit_x - c.X);
		float const dy = float(unit_y - c.Y);
		float const d = std::sqrt(dx * dx + dy * dy);
		if (d > release * REACH_SHARE) {
			continue;
		}
		float const score = d + Unit_Float(Mix(h, 100u + uint32_t(r))) * 0.5f * LEPTONS_PER_CELL;
		if (best < 0 || score < best_score) {
			best = r;
			best_score = score;
		}
	}
	if (best < 0) {
		return -1;
	}

	Tendril & t = g.T[slot];
	t = Tendril{};
	t.Phase = PHASE_LUNGE;
	t.Start = now;
	t.At = roots[best];
	t.Release = release;
	t.Seed = h;
	t.Around = Unit_Float(Mix(h, 2u)) * 2.0f - 1.0f;
	t.Rise = Unit_Float(Mix(h, 3u));
	g.Spawned++;
	g.LastSpawn = now;
	return slot;
}

// How far along from the root to the hull a lunging tip is (u 0 .. 1 of LUNGE_S): fast out, a small overshoot, settle.
inline float Lunge_Reach(float u)
{
	u = std::clamp(u, 0.0f, 1.0f);
	float const k = 1.70f;
	float const v = u - 1.0f;
	return 1.0f + (k + 1.0f) * v * v * v + k * v * v;
}

// 0 (slack) .. 1 (about to tear) for a held tendril.
inline float Strain(float stretch, float release)
{
	float const slack = SLACK_CELLS * LEPTONS_PER_CELL;
	if (release <= slack) {
		return 1.0f;
	}
	return std::clamp((stretch - slack) / (release - slack), 0.0f, 1.0f);
}

// Share of the torn tendril still out of the veins (u 0 .. 1 of SNAP_S): it whips back fast, then sinks.
inline float Snap_Out(float u)
{
	u = std::clamp(u, 0.0f, 1.0f);
	float const w = 1.0f - u;
	return w * w * w;
}

// Sideways whip of a torn tendril, as a share of its length (u 0 .. 1 of SNAP_S): a damped swing.
inline float Snap_Whip(float u)
{
	u = std::clamp(u, 0.0f, 1.0f);
	return std::sin(u * 3.14159265f * 3.0f) * (1.0f - u) * 0.35f;
}

// The look of one tendril (round 2, "sinew root bundle"): a braid of thin cords twisting round a shared path, tight at the
// root and fraying apart toward the tip, where each cord ends in its own grip point on the hull. Pieces are counted against
// the frame's combat-effect budget: at a low budget a tendril is drawn with fewer cords and segments instead of taking the
// quads other effects need.
inline constexpr int CORDS = 4;						// Cords in a vehicle's tendril ...
inline constexpr int CORD_SEGMENTS = 8;				// ... and pieces along each.
inline constexpr int CORDS_LOW = 3;					// Infantry, or a frame with fewer than LOW_BUDGET_QUADS quads left.
inline constexpr int CORD_SEGMENTS_LOW = 5;
inline constexpr int LOW_BUDGET_QUADS = 12000;
inline constexpr int RESERVE_QUADS = 4000;			// Quads left for the effects recorded after the tendrils.
inline constexpr float FRAY_FROM = 0.55f;			// Share of the length from the root where the cords start to splay.
inline constexpr float BRAID_PITCH_PX = 14.0f;		// Screen pixels per turn of the braid ...
inline constexpr float BRAID_TURNS_MIN = 0.5f;		// ... kept within these turns over the whole tendril (eight pieces
inline constexpr float BRAID_TURNS_MAX = 1.6f;		// sample a turn at five points or more).
inline constexpr float BRAID_SHARE = 0.5f;			// Braid radius as a share of the tendril's half width.
inline constexpr float BRAID_TIGHTEN = 0.6f;		// A taut tendril's braid radius shrinks by this share.

struct CordPlan
{
	int Cords = 0;
	int Segments = 0;
};

// Quads a tendril records with this plan: every piece plus one contact shadow per cord.
inline int Cord_Quads(CordPlan const & p)
{
	return p.Cords * (p.Segments + 1);
}

// Cords and pieces for one tendril given the quads the frame has left; none when even the small braid does not fit.
inline CordPlan Plan_Cords(int remaining_quads, bool infantry)
{
	CordPlan full;
	full.Cords = CORDS;
	full.Segments = CORD_SEGMENTS;
	CordPlan low;
	low.Cords = CORDS_LOW;
	low.Segments = CORD_SEGMENTS_LOW;
	if (!infantry && remaining_quads >= LOW_BUDGET_QUADS && remaining_quads >= Cord_Quads(full)) {
		return full;
	}
	return (remaining_quads >= Cord_Quads(low)) ? low : CordPlan{};
}

// 0 along the braid, rising to 1 at the tip: how far the cords have splayed toward their own grip points.
inline float Fray(float s)
{
	float const u = std::clamp((s - FRAY_FROM) / (1.0f - FRAY_FROM), 0.0f, 1.0f);
	return u * u * (3.0f - 2.0f * u);
}

// Turns of the braid over a tendril of this screen length.
inline float Braid_Turns(float len_px)
{
	return std::clamp(len_px / BRAID_PITCH_PX, BRAID_TURNS_MIN, BRAID_TURNS_MAX);
}

// Distance of a cord from the shared path at share s of the length, for a tendril this wide there, at this strain: it
// closes up where the cords fray and as the tendril is pulled taut.
inline float Braid_Radius(float half_w, float s, float strain)
{
	return BRAID_SHARE * half_w * (1.0f - Fray(s)) * (1.0f - BRAID_TIGHTEN * std::clamp(strain, 0.0f, 1.0f));
}

} // namespace VeinGrip
