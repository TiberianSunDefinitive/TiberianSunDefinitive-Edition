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

/*
 * Laser fence runs laid during play (BuildingClass::Connect_Laser_Fence). A post lays a run only once it has finished
 * building, and only toward a partner post that has finished too; the new sections rise for RISE_FRAMES game frames
 * before the run may go live. Posts placed with the map are linked complete at scenario start. No engine includes, so
 * tests can use it.
 */
namespace LaserFence {

	// Game frames a section laid during play takes to rise; a laser fence post builds up in 45.
	int const RISE_FRAMES = 45;

	enum class PostState {
		BUILDING,		// On its construction mission, not yet opened.
		READY,			// Finished building (or placed with the map).
		LEAVING,		// Being sold or undeployed.
	};

	// A post's state from its missions: leaving while being sold or undeployed; ready once it has opened (a post that
	// finishes on the same frame as its partner is still on its construction mission then) or when it is neither on its
	// construction mission nor in its construction state; else building.
	inline PostState State_Of(bool leaving, bool opened, bool constructing)
	{
		if (leaving) {
			return(PostState::LEAVING);
		}
		return((opened || !constructing) ? PostState::READY : PostState::BUILDING);
	}

	// Whether a post lays a run toward a partner post found in line. rise: laid during play by a post that has just
	// finished building (or been captured); otherwise laid complete at scenario start, where only a post being sold is refused.
	inline bool May_Link(PostState partner, bool rise)
	{
		if (rise) {
			return(partner == PostState::READY);
		}
		return(partner != PostState::LEAVING);
	}

	// Whether a post just placed during play lays its runs now: only one that is not building (a map editor placement).
	inline bool Links_On_Placement(PostState self)
	{
		return(self == PostState::READY);
	}

	/*
	 * The two ends of a run seen from one of its sections, as FacingType numbers (FACING_N 0 steps to -Y, FACING_E 2 to
	 * +X, FACING_S 4 to +Y, FACING_W 6 to -X; Adjacent_Cell). axis is the section's PrimaryFacing As_Axis: 2 for a run
	 * along X, 0 for a run along Y. Low_End points toward -X or -Y (the post Live_Frame calls post_low), High_End toward
	 * +X or +Y.
	 */
	int const FACE_N = 0;
	int const FACE_E = 2;
	int const FACE_S = 4;
	int const FACE_W = 6;

	inline int Low_End(int axis)
	{
		return((axis == FACE_E) ? FACE_W : FACE_N);
	}

	inline int High_End(int axis)
	{
		return((axis == FACE_E) ? FACE_E : FACE_S);
	}

	// The live frame a section shows once its run is up: along X, 1 beside a post at -X, 2 beside one at +X, 3 between
	// two, 0 in the middle; along Y, 6 beside a post at -Y, 5 beside one at +Y, 7 between two, 4 in the middle
	// (BuildingClass::Toggle_Laser_Fence_Post).
	inline int Live_Frame(bool along_x, bool post_low, bool post_high)
	{
		if (along_x) {
			return(post_low ? (post_high ? 3 : 1) : (post_high ? 2 : 0));
		}
		return(post_low ? (post_high ? 7 : 6) : (post_high ? 5 : 4));
	}

	/*
	 * How a rising section is drawn (presentation only). Levels: 0 not drawn, 1, 2 and 3 a quarter, half and three
	 * quarters opaque, 4 opaque. The slack track grows out from both posts over the first half of the rise: a section
	 * distance cells from its nearer post (1 beside it) of a run whose middle lies half cells from the posts fades in
	 * over its share of that half. The beam then charges over the second half, from a quarter to three quarters opaque;
	 * the run goes live, opaque, when the rise ends.
	 */
	struct RiseLook {
		int Track;
		int Beam;
	};

	inline RiseLook Rise_Look(int left, int total, int distance, int half)
	{
		RiseLook look = { 4, 0 };
		if (total <= 0 || left <= 0) {
			return(look);
		}
		left = std::min(left, total);
		half = std::max(half, 1);
		distance = std::clamp(distance, 1, half);

		// Progress in steps of 1 / (2 * total * half), as integers so every frame of the rise reads the same everywhere.
		int const done = (total - left) * 2 * half;			// progress * 2 * total * half
		int const start = (distance - 1) * total;				// The section's first step: (distance - 1) / (2 * half).
		int const span = total;									// Its fade lasts 1 / (2 * half).
		int const into = done - start;
		look.Track = (into < 0) ? 0 : std::min(4, 1 + into * 4 / span);

		int const beam_from = total * half;						// Halfway.
		if (done >= beam_from) {
			look.Beam = std::min(3, 1 + (done - beam_from) * 3 / beam_from);
		}
		return(look);
	}

	/*
	 * How strongly a rising section's beam glows (presentation only, shaderfx.cpp): nothing while its track grows in
	 * (the first half of the rise), then up from 0 with the beam's charge to 1 when the rise ends and the run goes live.
	 * into is how far into the current game frame the drawn picture is (0..1), so the glow grows smoothly between frames.
	 * The same for every section of a run: the beam charges over the whole run at once.
	 */
	inline float Rise_Glow(int left, int total, float into)
	{
		if (total <= 0 || left <= 0) {
			return(1.0f);
		}
		left = std::min(left, total);
		float const done = (static_cast<float>(total - left) + std::clamp(into, 0.0f, 1.0f)) / static_cast<float>(total);
		return(std::clamp(done * 2.0f - 1.0f, 0.0f, 1.0f));
	}
}
