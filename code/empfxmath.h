/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#ifndef EMPFXMATH_H
#define EMPFXMATH_H

/*
 * Sizes and timing of the EM pulse's picture (shaderfx.cpp, render only), measured on the animations of 1999: PULSEFX1 and PULSEFX2, the
 * cannon's pulse, and MEMPFX, the mobile one. The disc and the ring are stretched so that they end at the edge of the pulse's effect area.
 * Times are frames of the animation. Pure: no engine types.
 */

#include <algorithm>
#include <cmath>

namespace EmpFxMath
{

inline constexpr float CELL_LEPTONS = 256.0f;
inline constexpr float LEPTONS_TO_SCREEN_PX = 33.94f / 256.0f;

inline constexpr float VIOLET_FRAMES = 21.0f;	// PULSEFX1
inline constexpr float CYAN_FRAMES = 15.0f;		// PULSEFX2
inline constexpr float RING_FRAMES = 12.0f;		// MEMPFX
inline constexpr int PICTURE_TICKS = 48;		// None of them takes longer in game frames, two of which show one of theirs at the slowest speeds.

// PULSEFX2 has a shorter flash than PULSEFX1 and is the same disc after it: its frame n is frame n + CYAN_LEAD of the other. The disc is
// counted as PULSEFX1's.
inline constexpr float CYAN_LEAD = 6.0f;
inline constexpr float DISC_FROM = 7.0f;
inline constexpr float DISC_END = 20.4f;

inline constexpr float DISC_FULL_PX = 150.5f;	// Largest half widths in 1999.
inline constexpr float RING_FULL_PX = 139.5f;


inline float Smooth01(float e0, float e1, float x)
{
	if (e1 <= e0) {
		return (x >= e1) ? 1.0f : 0.0f;
	}
	float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}


// A size measured once for every frame from 'first' on, reached in the middle of the frame.
template<int N>
inline float At_Frame(float const (&sizes)[N], float first, float frame)
{
	float const at = std::clamp(frame - first - 0.5f, 0.0f, static_cast<float>(N - 1));
	int const n = std::min(static_cast<int>(at), N - 2);
	return sizes[n] + (sizes[n + 1] - sizes[n]) * (at - static_cast<float>(n));
}


// The pulse's radius of so many cells as a horizontal distance on the screen.
inline float Full_Radius_Px(int radius_cells)
{
	if (radius_cells <= 0) {
		return 0.0f;
	}
	return static_cast<float>(radius_cells) * CELL_LEPTONS * LEPTONS_TO_SCREEN_PX;
}


// The flash: radius of the ball, reach of the points it throws to both sides, and what is left of it (0..1).
inline float Flash_Radius_Px(float frame, bool cyan)
{
	constexpr float VIOLET[] = {21.0f, 34.0f, 43.0f, 59.5f, 71.5f, 75.0f, 70.5f, 59.0f, 42.0f};
	constexpr float CYAN[] = {22.0f, 37.0f, 49.0f};
	return cyan ? At_Frame(CYAN, 0.0f, frame) : At_Frame(VIOLET, 0.0f, frame);
}


inline float Flash_Points_Px(float frame, bool cyan)
{
	return cyan ? 50.0f * Smooth01(0.5f, 1.0f, frame) : 94.0f * Smooth01(1.0f, 2.0f, frame) * (1.0f - Smooth01(8.2f, 9.2f, frame));
}


inline float Flash_Strength(float frame, bool cyan)
{
	if (frame < 0.0f) {
		return 0.0f;
	}
	return 1.0f - (cyan ? Smooth01(2.2f, 3.2f, frame) : Smooth01(8.3f, 9.3f, frame));
}


// The disc's radius in 1999 ...
inline float Disc_Radius_1999_Px(float frame)
{
	constexpr float SIZES[] = {47.0f, 52.0f, 58.0f, 63.5f, 71.0f, 76.5f, 84.0f, 89.5f, 94.5f, 108.5f, 123.0f, 150.5f, 150.5f};
	return At_Frame(SIZES, DISC_FROM, frame);
}


// ... and for a pulse of radius full_px. A large one starts at the same size, inside the flash, and grows faster after it.
inline float Disc_Radius_Px(float frame, float full_px)
{
	float const old_px = Disc_Radius_1999_Px(frame);
	if (full_px <= DISC_FULL_PX) {
		return old_px * std::max(full_px, 0.0f) / DISC_FULL_PX;
	}
	constexpr float BEHIND_FLASH_PX = 58.0f;
	return old_px <= BEHIND_FLASH_PX ? old_px : BEHIND_FLASH_PX + (old_px - BEHIND_FLASH_PX) * (full_px - BEHIND_FLASH_PX) / (DISC_FULL_PX - BEHIND_FLASH_PX);
}


// The mobile pulse's ring: its outer radius and the width of its band.
inline float Ring_Radius_Px(float frame, float full_px)
{
	constexpr float SIZES[] = {12.0f, 26.5f, 39.0f, 50.0f, 59.0f, 67.5f, 84.5f, 97.5f, 107.5f, 119.0f, 130.0f, 139.5f};
	return At_Frame(SIZES, 0.0f, frame) * std::max(full_px, 0.0f) / RING_FULL_PX;
}


inline float Ring_Band_Px(float frame, float full_px)
{
	float const u = std::clamp((frame - 0.5f) / (RING_FRAMES - 1.0f), 0.0f, 1.0f);
	return (14.0f + 14.0f * std::sin(3.14159265f * u)) * std::max(full_px, 0.0f) / RING_FULL_PX;
}


// How strongly each of them lights what is round it (0..1).
inline float Flash_Light(float frame, bool cyan)
{
	return Flash_Strength(frame, cyan) * Flash_Radius_Px(frame, cyan) / (cyan ? 49.0f : 75.0f);
}


inline float Disc_Light(float frame)
{
	return Smooth01(DISC_FROM, 9.0f, frame) * (1.0f - Smooth01(14.5f, 19.5f, frame));
}


inline float Ring_Light(float frame)
{
	return Smooth01(0.0f, 1.0f, frame) * (1.0f - Smooth01(6.0f, RING_FRAMES, frame));
}

} // namespace EmpFxMath

#endif
