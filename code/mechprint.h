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
class UnitClass;
namespace MechPrint
{
	enum Profile { Claws, Titan, Wolverine, Juggernaut, Heavy, Spider, Defender, Profiles };
	void Observe(UnitClass const & unit, int leg, bool lifted, float x, float y);
	void Sprite_Step(UnitClass const & unit, int before, int after);

	/*
	 * The last time a foot of a walker drawn as a model came down on the screen, for the sound and the dust of its step. How many of
	 * them are due they go on taking from the walk counter or the way it goes; this says when and where. NULL while it is not drawn so.
	 */
	struct Footfall
	{
		int Count = 0;				// Since it was first drawn.
		int X = 0, Y = 0, Z = 0;	// Leptons.
	};
	Footfall const * Last_Footfall(int id);			// ObjectClass::ID.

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

	static constexpr int MAX_PADS = 7;
	static constexpr float SOLE_LENGTH = 4.2f;		// Times the foot size (GroundMarkSystem::Walker_Footprint_Size, 10..20).
	static constexpr float SOLE_HALF_WIDTH = 1.1f;
	static constexpr float TOE_LENGTH = 1.8f;
	static constexpr float TOE_HALF_WIDTH = 0.4f;
	static constexpr float TOE_SPREAD = 0.45f;		// Radians the outer claws turn out.
	static constexpr float TOE_GAP = 0.75f;			// Claws' roots apart across the sole's front.
	static constexpr float HEEL_LENGTH = 1.4f;
	static constexpr float HEEL_HALF_WIDTH = 0.45f;
	static constexpr float HOLD = 0.3f;				// Share of the life at full strength before the fade starts.

	/*
	 * The soles of the walkers' models, measured from the vertices that touch the ground: a left foot in leptons from the
	 * foot's joint, the Reaper's from the point of its leg.
	 */
	static constexpr Pad SOLES[Profiles][MAX_PADS] = {
		{},
		{	// Titan: heel tab, sole, two toes with a slot between them.
			{ -45.0f, 1.0f, 19.0f, 0.0f, 10.0f, 1.0f, false },
			{ -25.0f, 1.0f, 89.0f, 0.0f, 25.0f, 1.0f, true },
			{ 66.0f, 18.0f, 37.0f, 0.0f, 12.0f, 1.0f, false },
			{ 66.0f, -14.0f, 34.0f, 0.0f, 13.0f, 1.0f, false },
		},
		{	// Wolverine: heel tab, sole, two toes.
			{ -37.0f, 1.0f, 12.0f, 0.0f, 8.0f, 1.0f, false },
			{ -25.0f, 1.0f, 41.0f, 0.0f, 20.0f, 1.0f, true },
			{ 22.0f, 14.0f, 16.0f, 0.0f, 8.0f, 1.0f, false },
			{ 22.0f, -9.0f, 16.0f, 0.0f, 7.0f, 1.0f, false },
		},
		{	// Juggernaut: a middle with a heel tab, a long leaf ahead and one to either side.
			{ -21.0f, 0.0f, 38.0f, 0.0f, 16.0f, 1.0f, false },
			{ 18.0f, 0.0f, 54.0f, 0.0f, 26.0f, 1.0f, true },
			{ 72.0f, 0.0f, 23.0f, 0.0f, 15.0f, 1.0f, false },
			{ 6.0f, 27.0f, 21.0f, 1.57079633f, 21.0f, 1.0f, false },
			{ 6.0f, 48.0f, 17.0f, 1.57079633f, 12.0f, 1.0f, false },
			{ 6.0f, -27.0f, 21.0f, -1.57079633f, 21.0f, 1.0f, false },
			{ 6.0f, -48.0f, 17.0f, -1.57079633f, 12.0f, 1.0f, false },
		},
		{	// Mammoth Mk. II: a cross of four toes round the ankle, the outer one longer.
			{ -17.0f, 0.0f, 34.0f, 0.0f, 17.0f, 1.0f, false },
			{ 19.0f, 0.0f, 35.0f, 0.0f, 14.0f, 1.0f, true },
			{ -19.0f, 0.0f, 35.0f, 3.14159265f, 14.0f, 1.0f, true },
			{ 0.0f, 20.0f, 37.0f, 1.57079633f, 16.0f, 1.0f, true },
			{ 0.0f, -20.0f, 22.0f, -1.57079633f, 16.0f, 1.0f, true },
		},
		{	// Reaper: the point of the leg.
			{ -7.0f, 0.0f, 14.0f, 0.0f, 5.0f, 1.0f, false },
			{ 0.0f, -7.0f, 14.0f, 1.57079633f, 5.0f, 1.0f, false },
		},
		{	// Core Defender: heel, sole, three toes.
			{ -35.0f, 0.0f, 14.0f, 0.0f, 12.0f, 1.0f, false },
			{ -21.0f, 0.0f, 38.0f, 0.0f, 28.0f, 1.0f, true },
			{ 17.0f, 1.0f, 88.0f, 0.0f, 12.0f, 1.0f, true },
			{ 20.0f, 17.0f, 64.0f, 0.38f, 11.0f, 1.0f, true },
			{ 20.0f, -17.0f, 64.0f, -0.38f, 11.0f, 1.0f, true },
		},
	};

	// The pads of one footfall; a foot without a measured sole is drawn by its size. Returns the count.
	inline int Pads(int size, Pad (&out)[MAX_PADS], Profile profile = Claws, bool left = true)
	{
		if (profile > Claws && profile < Profiles) {
			int count = 0;
			for (Pad pad : SOLES[profile]) {
				if (pad.Length <= 0.0f) {
					break;
				}
				if (!left) {
					pad.Across = -pad.Across;
					pad.Angle = -pad.Angle;
				}
				out[count++] = pad;
			}
			return count;
		}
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
