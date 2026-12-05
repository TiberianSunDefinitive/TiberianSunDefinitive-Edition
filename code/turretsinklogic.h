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

/*
 * Sinking laser turrets (turretsink.h): the part that needs no engine types, so it can be tested alone.
 * Presentation only. A sink amount runs from 0 (raised, as the game draws it) to 1 (lowered into its
 * plate). The first part of the way the voxel turret retracts into the pylon; the rest plays the
 * pylon's build-up frames backward. Times are game seconds.
 */
namespace TurretSinkLogic
{
	enum Want : int
	{
		WANT_HOLD,		// Stay where it is (no power, being sold).
		WANT_UP,		// An enemy is near, it is damaged, or it has not been idle long enough.
		WANT_UP_FAST,	// It has a target: it may fire while still rising.
		WANT_DOWN		// Idle for the hold time.
	};

	constexpr float SINK_SECONDS = 2.4f;		// Fully raised to fully lowered.
	constexpr float RISE_SECONDS = 1.4f;		// Fully lowered to fully raised.
	constexpr float FAST_RISE_SECONDS = 0.4f;	// The same with a target.
	constexpr float IDLE_SECONDS = 6.0f;		// No enemy near and no target for this long before it sinks.
	constexpr float TURRET_SHARE = 0.35f;		// Share of the way spent retracting the voxel turret.

	// How one type's art moves (see Profile_NALASR).
	struct Profile
	{
		int UpFrame;		// Build-up frame identical to the raised body.
		int DownFrame;		// Build-up frame with the pylon fully down.
		int TurretPixels;	// How far the voxel turret retracts, in screen pixels at zoom 1.
		int PlatePixels;	// Height of what stays visible when lowered.
		int PylonPixels;	// Height the pylon loses between UpFrame and DownFrame.
	};

	/*
	 * Nod Laser Turret: NALASRMK.SHP frames 11-20 raise the pylon out of the plate 2 px a frame, frame 20 is
	 * NALASR.SHP frame 0 pixel for pixel, frame 10 is the empty plate.
	 */
	constexpr Profile Profile_NALASR(void)
	{
		return Profile{ 20, 10, 12, 6, 20 };
	}

	// What the drawing shows for a sink amount.
	struct Pose
	{
		int BodyFrame = -1;			// Build-up frame to draw instead of the body; -1 draws the body as usual.
		int TurretDrop = 0;			// Pixels the voxel turret is moved down and clipped at its foot.
		bool TurretHidden = false;	// The voxel turret is fully inside the pylon.
		float HeightScale = 1.0f;	// Share of the structure's height still standing (selection box, health bar).
		float LightScale = 1.0f;	// Share of its lamps and glow.
	};

	inline float Clamp01(float value)
	{
		return std::clamp(value, 0.0f, 1.0f);
	}

	/*
	 * Moves a sink amount toward what is wanted over dt game seconds. Never jumps: the rate is bounded by
	 * the fastest rise.
	 */
	inline float Step(float sink, Want want, float dt)
	{
		sink = Clamp01(sink);
		if (!(dt > 0.0f)) {
			return sink;
		}
		switch (want) {
			case WANT_DOWN:
				return Clamp01(sink + dt / SINK_SECONDS);
			case WANT_UP:
				return Clamp01(sink - dt / RISE_SECONDS);
			case WANT_UP_FAST:
				return Clamp01(sink - dt / FAST_RISE_SECONDS);
			default:
				return sink;
		}
	}

	/*
	 * What is wanted, from what the drawing side read of the game. held: no power or being sold;
	 * damaged: at or below the yellow health line (it stays up and shows its damaged art);
	 * idle_for: game seconds since an enemy was last near or it last had a target.
	 */
	inline Want Choose(bool held, bool damaged, bool has_target, bool enemy_near, float idle_for)
	{
		if (held) {
			return WANT_HOLD;
		}
		if (has_target) {
			return WANT_UP_FAST;
		}
		if (damaged || enemy_near || idle_for < IDLE_SECONDS) {
			return WANT_UP;
		}
		return WANT_DOWN;
	}

	inline Pose Pose_For(float sink, Profile const & profile)
	{
		Pose pose;
		sink = Clamp01(sink);
		float const turret = Clamp01(sink / TURRET_SHARE);
		float const pylon = Clamp01((sink - TURRET_SHARE) / (1.0f - TURRET_SHARE));
		pose.TurretDrop = static_cast<int>(std::lround(turret * static_cast<float>(profile.TurretPixels)));
		pose.TurretHidden = turret >= 1.0f;
		int const steps = profile.UpFrame - profile.DownFrame;
		int const frame = profile.UpFrame - static_cast<int>(std::lround(pylon * static_cast<float>(steps)));
		pose.BodyFrame = (frame < profile.UpFrame) ? frame : -1;
		float const full = static_cast<float>(profile.PlatePixels + profile.PylonPixels + profile.TurretPixels);
		float const shown = static_cast<float>(profile.PlatePixels) + static_cast<float>(profile.PylonPixels) * (1.0f - pylon)
			+ static_cast<float>(profile.TurretPixels) * (1.0f - turret);
		pose.HeightScale = full > 0.0f ? shown / full : 1.0f;
		pose.LightScale = 1.0f - 0.75f * sink;
		return pose;
	}

	/*
	 * The build-up frame a structure being sold shows: the sale plays the build-up backward from the raised
	 * frame, so a lowered turret keeps its lowered frame until the sale's own frame passes below it.
	 */
	inline int Sale_Frame(int sale_frame, Pose const & pose)
	{
		return pose.BodyFrame >= 0 ? std::min(sale_frame, pose.BodyFrame) : sale_frame;
	}

	/*
	 * Radius, in cells, inside which an enemy raises the turret: wider than its weapon's reach (by two
	 * cells) and at least its sight, so it is up before it can fire.
	 */
	inline int Watch_Radius(int sight_cells, int range_leptons)
	{
		int const range_cells = (std::max(range_leptons, 0) + 255) / 256;
		return std::clamp(std::max(sight_cells, range_cells + 2), 1, 16);
	}

	/*
	 * Whether a turret scans for enemies on this frame, from the frame it last scanned (below 0: never). At least
	 * every SCAN_EVERY game frames, by the distance and not a remainder, so drawn frames that skip game frames
	 * (a fast game speed at a low frame rate) can never step over its turn. A frame before the last scan (a load
	 * or restart turned the clock back) scans at once.
	 */
	constexpr int SCAN_EVERY = 4;
	inline bool Scan_Due(int frame, int last_scan)
	{
		return last_scan < 0 || frame < last_scan || frame - last_scan >= SCAN_EVERY;
	}

	/*
	 * The scan frame recorded for a turret's first scan, when it comes into view: set back by up to SCAN_EVERY - 1
	 * frames by its ID, so turrets that come into view together do not all scan again on the same frame.
	 */
	inline int Scan_First(int frame, unsigned id)
	{
		return frame - static_cast<int>(id % static_cast<unsigned>(SCAN_EVERY));
	}
}
