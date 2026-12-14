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
#include <climits>
#include <cmath>

/*
 * Aircraft over structures (render only; AircraftClass::Draw_It fills the inputs, FootClass::Get_Z_Adjust applies
 * the result). Every structure body is keyed by the shared z-shape BUILDNGZ, which stands on the footprint's front
 * corner and rises a third of a row per row with no top, so an aircraft over or behind a footprint lost the depth
 * test to the art wherever they shared pixels, whatever their real heights. At one screen pixel the higher point is
 * the nearer one, so an aircraft is put in front of every structure it is higher than or in front of; over a
 * structure taller than its flight, it is drawn higher (a smooth lift) so that it passes over the top.
 *
 * Units: screen pixels and rows (absolute), leptons for map distances. Depth "nearness" is in rows: a record with
 * z adjust a keys a pixel on row r at nearness r - a (larger is nearer), plus a third of a row per row of upright art.
 * Nothing here is read by the simulation.
 */
namespace AirClear {

int const CLEARANCE_PX = 12;			// A lifted aircraft clears a structure's art top by one height level.
int const LIFT_MAX_PX = 160;
int const RAMP_MIN_LEPTONS = 256;		// The lift starts this far (or farther, the more it must climb) before the footprint.
int const RAMP_MAX_LEPTONS = 768;
int const RAMP_LEPTONS_PER_PX = 8;
int const MIN_HEIGHT_PX = 6;			// Lower than this, an aircraft keeps its own depth (landing, docking).
int const BOX_HALF_W = 48;				// The screen box an aircraft's image (with rotors or cargo) is taken to cover.
int const BOX_UP = 40;
int const BOX_DOWN = 56;
int const DEPTH_MARGIN = 24;			// A voxel pixel's own key may stand up to this far behind its centre row.

/// <summary>
/// The distance in leptons from a point to a footprint rectangle, 0 inside it.
/// </summary>
inline int Footprint_Distance(int x, int y, int x0, int y0, int x1, int y1)
{
	int const dx = (x < x0) ? (x0 - x) : ((x > x1) ? (x - x1) : 0);
	int const dy = (y < y0) ? (y0 - y) : ((y > y1) ? (y - y1) : 0);
	if (dx == 0) {
		return dy;
	}
	if (dy == 0) {
		return dx;
	}
	return int(std::sqrt(double(dx) * double(dx) + double(dy) * double(dy)) + 0.5);
}

/// <summary>
/// Smoothstep from 1 at the footprint (distance 0) to 0 at the ramp's far end.
/// </summary>
inline float Ramp_Weight(int distance, int ramp)
{
	if (ramp <= 0 || distance >= ramp) {
		return 0.0f;
	}
	float const t = 1.0f - float(std::max(distance, 0)) / float(ramp);
	return t * t * (3.0f - 2.0f * t);
}

/// <summary>
/// The lift in pixels one structure asks of an aircraft.
/// </summary>
/// <param name="aircraft_px">The aircraft's height in pixels (absolute, as the structure's top).</param>
/// <param name="height_agl_px">Its height above the ground under it; the lift fades out with it, so a landing or
/// starting aircraft is never held up.</param>
/// <param name="flight_level_px">Its type's cruising height above the ground.</param>
/// <param name="top_px">The structure art's highest pixel (absolute height).</param>
/// <param name="distance">Leptons from the aircraft to the structure's footprint.</param>
inline int Lift_For(int aircraft_px, int height_agl_px, int flight_level_px, int top_px, int distance)
{
	int const need = top_px + CLEARANCE_PX - aircraft_px;
	if (need <= 0 || height_agl_px <= 0 || flight_level_px <= 0) {
		return 0;
	}
	int const ramp = std::clamp(need * RAMP_LEPTONS_PER_PX, RAMP_MIN_LEPTONS, RAMP_MAX_LEPTONS);
	float const cruise = std::min(1.0f, float(height_agl_px) / float(flight_level_px));
	float const w = Ramp_Weight(distance, ramp) * cruise;
	return std::min(LIFT_MAX_PX, int(float(need) * w + 0.5f));
}

/// <summary>
/// Whether an aircraft must stand in front of a structure wherever they overlap: it is higher than the structure's
/// art top, or in front of its footprint's front corner along the view (X + Y), where every pixel of the structure at
/// its screen position is lower than it.
/// </summary>
inline bool Must_Win(int aircraft_px, int top_px, int aircraft_xy, int front_xy)
{
	return aircraft_px >= top_px || aircraft_xy > front_xy;
}

/// <summary>
/// The nearest a structure's pixels on rows from top_row down can stand. Its body's key is based on its image's
/// bottom row less its z adjust, and the z-shape, whose tip is the footprint's front corner, adds a third of a row
/// per row above the corner (one more for rounding); its turret and animations stand on upright planes through rows
/// no lower than those two. Both are taken at the lower of the image bottom and the front corner.
/// </summary>
inline int Structure_Nearness(int bottom_row, int front_row, int zadjust, int top_row)
{
	int const base = std::max(bottom_row, front_row);
	int const rise = std::max(0, (base - top_row) / 3 + 1);
	return base - 1 - zadjust + rise;
}

/// <summary>
/// The largest z adjust that puts an aircraft drawn about ref_row in front of the given nearness.
/// </summary>
inline int Clamp_For(int ref_row, int nearness)
{
	return ref_row - DEPTH_MARGIN - 2 - nearness;
}

/// <summary>
/// The smallest z adjust that keeps an aircraft drawn about ref_row no nearer than the base of a taller structure
/// standing wholly in front of it, so that the structure still covers it (the clamp of a lower one may not pull the
/// aircraft through it).
/// </summary>
inline int Guard_For(int ref_row, int bottom_row, int zadjust)
{
	return ref_row - bottom_row + zadjust + DEPTH_MARGIN + 3;
}

/// <summary>
/// Whether two screen boxes (left, top, right, bottom; right and bottom exclusive) overlap.
/// </summary>
inline bool Boxes_Overlap(int l0, int t0, int r0, int b0, int l1, int t1, int r1, int b1)
{
	return l0 < r1 && l1 < r0 && t0 < b1 && t1 < b0;
}

/// <summary>
/// Whether a structure is visible to the local player so an aircraft may react to it. Structures hidden by shroud,
/// cloak, or fog of war without a drawn remembered snapshot are skipped so the aircraft's lift never betrays them.
/// </summary>
inline bool Structure_Visible(bool full_map, bool shrouded, bool fogged, bool fog_snapshot_drawn, bool cloak_hidden)
{
	if (full_map) {
		return true;
	}
	if (shrouded) {
		return false;
	}
	if (fogged) {
		return fog_snapshot_drawn;
	}
	return !cloak_hidden;
}

/// <summary>
/// What one aircraft draw uses: the lift (pixels up) and the largest z adjust its body may have.
/// </summary>
struct Pass
{
	int Lift = 0;
	int Clamp = INT_MAX;
};

/// <summary>
/// A z adjust as drawn under a pass: the lift moves the image up, so its key moves with it to stay at the same
/// ground row; then it is put in front of the structures it must win against.
/// </summary>
inline int Adjust(Pass const & pass, int adjust)
{
	return std::min(adjust - pass.Lift, pass.Clamp);
}

/// <summary>
/// The pass in force while an aircraft's body (and the cargo it carries) is drawn; FootClass::Get_Z_Adjust reads it.
/// </summary>
struct Scope
{
	static Pass & Active(void) { static Pass pass; return pass; }
	static bool & On(void) { static bool on = false; return on; }

	explicit Scope(Pass const & pass) { Active() = pass; On() = true; }
	~Scope(void) { On() = false; Active() = Pass(); }
	Scope(Scope const &) = delete;
	Scope & operator=(Scope const &) = delete;
};

/// <summary>
/// Suspends the active pass while a carried vehicle's ground shadow is drawn, and reports the lift to undo on its point.
/// </summary>
struct Pause
{
	bool Saved;
	int Lift;

	Pause(void) : Saved(Scope::On()), Lift(Saved ? Scope::Active().Lift : 0) { Scope::On() = false; }
	~Pause(void) { Scope::On() = Saved; }
	Pause(Pause const &) = delete;
	Pause & operator=(Pause const &) = delete;
};

inline int Scoped_Adjust(int adjust)
{
	return Scope::On() ? Adjust(Scope::Active(), adjust) : adjust;
}

}
