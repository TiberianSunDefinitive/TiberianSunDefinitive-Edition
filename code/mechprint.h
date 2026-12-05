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
 * A walker's footfall pressed into the ground (GroundMarkSystem, GPU world view): a hard-edged sole with three toe
 * claws spread forward and a heel spur, laid out in leptons on the ground and carried to the screen by the 2:1
 * projection, so it keeps its angular shape at every facing and while it fades. Pure render logic.
 */
namespace MechPrint
{
	struct Pad
	{
		float Along;		// Start of the pad, leptons along the foot's facing from the footfall's centre.
		float Across;		// ... and to the foot's left.
		float Length;		// Leptons the pad runs from there ...
		float Angle;		// ... turned this many radians from the facing toward the left.
		float HalfWidth;	// Half its width in leptons.
		float Strength;		// Share of the print's alpha.
		bool Groove;		// Drawn with its lit and shaded walls (only the sole: the claws are too thin for them).
	};

	static constexpr int MAX_PADS = 5;
	static constexpr float SOLE_LENGTH = 4.2f;		// Times the foot size (GroundMarkSystem::Walker_Footprint_Size, 10..20).
	static constexpr float SOLE_HALF_WIDTH = 1.1f;
	static constexpr float TOE_LENGTH = 1.8f;
	static constexpr float TOE_HALF_WIDTH = 0.4f;
	static constexpr float TOE_SPREAD = 0.45f;		// Radians the outer claws turn out.
	static constexpr float TOE_GAP = 0.75f;			// Claws' roots apart across the sole's front.
	static constexpr float HEEL_LENGTH = 1.4f;
	static constexpr float HEEL_HALF_WIDTH = 0.45f;
	static constexpr float HOLD = 0.3f;				// Share of the life at full strength before the fade starts.

	// The pads of one footfall of a foot of this size. Returns the count.
	inline int Pads(int size, Pad (&out)[MAX_PADS])
	{
		float const w = static_cast<float>(std::clamp(size, 3, 28));
		float const sole = SOLE_LENGTH * w;
		int n = 0;
		out[n++] = Pad{ -0.5f * sole, 0.0f, sole, 0.0f, SOLE_HALF_WIDTH * w, 1.0f, true };
		float const root = 0.5f * sole - 0.35f * w;
		for (int k = -1; k <= 1; k++) {
			out[n++] = Pad{ root, TOE_GAP * w * static_cast<float>(k), TOE_LENGTH * w, TOE_SPREAD * static_cast<float>(k), TOE_HALF_WIDTH * w, 0.9f, false };
		}
		out[n++] = Pad{ -0.5f * sole + 0.3f * w, 0.0f, HEEL_LENGTH * w, 3.14159265f, HEEL_HALF_WIDTH * w, 0.8f, false };
		return n;
	}

	// Strength 0..1 over the mark's life: full for HOLD of it, then a linear fade. Only the alpha changes, never the shape.
	inline float Fade(int remaining, int initial)
	{
		if (initial <= 0 || remaining <= 0) {
			return 0.0f;
		}
		float const u = 1.0f - static_cast<float>(std::min(remaining, initial)) / static_cast<float>(initial);
		return (u <= HOLD) ? 1.0f : std::max(0.0f, 1.0f - (u - HOLD) / (1.0f - HOLD));
	}
}


/*
 * The night on effects drawn in daylight colours over a ground the drawers have already darkened for the hour (stains,
 * marks, dust): per channel, the share of its daylight colour the ground shows now, from
 * IonStormClass::Render_Night_Headroom(false) (daylight over now, 1 by day) and Render_Night_Tint (per channel).
 */
namespace NightShade
{
	inline void Scale(float headroom, float const tint[3], float out[3])
	{
		float const h = std::max(headroom, 1.0f);
		for (int c = 0; c < 3; c++) {
			out[c] = std::clamp(1.0f / (h * std::max(tint[c], 0.01f)), 0.1f, 1.5f);
		}
	}

	inline float Luma(float const s[3])
	{
		return std::clamp(0.30f * s[0] + 0.59f * s[1] + 0.11f * s[2], 0.0f, 1.5f);
	}

	// A soft effect's alpha at that light: a cloud that is not lit still shows, but faintly, so it never reads as a glow.
	inline float Alpha(float luma)
	{
		return std::clamp(0.45f + 0.55f * luma, 0.45f, 1.0f);
	}
}
