/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cmath>

// The moon's phase on the day and night clock (modernization/docs/gpu_lighting.md section 20.10). In the
// picture it moves the night's brightness, the moon's colour and its shading strength (the float functions,
// render only). In the game it scales the night accuracy penalty (Night_Penalty, integer only, light model 3);
// it never touches the saved ambient. Every function here is pure.
namespace Lunar
{
	enum Phase
	{
		PHASE_NEW = 0,
		PHASE_WAXING_CRESCENT,
		PHASE_FIRST_QUARTER,
		PHASE_WAXING_GIBBOUS,
		PHASE_FULL,
		PHASE_WANING_GIBBOUS,
		PHASE_LAST_QUARTER,
		PHASE_WANING_CRESCENT,
		PHASE_COUNT
	};

	// One phase a night, so a match of a few game days sees the moon change.
	constexpr int CYCLE_NIGHTS = PHASE_COUNT;

	// The night picture's brightness over the fixed night of the hour table (400 permille): 300 at a new moon,
	// 480 at a full one, the quarters close to the old fixed night.
	constexpr float NIGHT_LIGHT_NEW = 0.75f;
	constexpr float NIGHT_LIGHT_FULL = 1.20f;

	// The moon's shading strength (the night key light) over the hour table's.
	constexpr float KEY_NEW = 0.35f;
	constexpr float KEY_FULL = 1.25f;

	// The hour table's night sun colour (ion.cpp DAYLIGHT_ROWS), and the moon's at a new and a full moon:
	// starlight blue to silver.
	constexpr float TABLE_RGB[3] = { 0.88f, 0.96f, 1.16f };
	constexpr float NEW_RGB[3] = { 0.80f, 0.91f, 1.30f };
	constexpr float FULL_RGB[3] = { 0.95f, 0.98f, 1.07f };

	// The night a frame belongs to: the count of noons since frame 0, rounded, from the frame of the last noon.
	// The phase therefore changes at noon, when no moon is shown.
	constexpr int Night_Number(long long last_noon_frame, int day_frames)
	{
		long long const day = (day_frames > 0) ? day_frames : 1;
		long long const v = last_noon_frame + day / 2;
		return(static_cast<int>((v >= 0) ? v / day : -((-v + day - 1) / day)));
	}

	// The phase of a night; offset starts the cycle at a phase of its own for each match.
	constexpr int Phase_Of_Night(int night, unsigned offset)
	{
		int const n = ((night % CYCLE_NIGHTS) + CYCLE_NIGHTS) % CYCLE_NIGHTS;
		return((n + static_cast<int>(offset % static_cast<unsigned>(CYCLE_NIGHTS))) % CYCLE_NIGHTS);
	}

	constexpr int Clamp(int phase)
	{
		return(((phase % CYCLE_NIGHTS) + CYCLE_NIGHTS) % CYCLE_NIGHTS);
	}

	// Share of the disc that is lit, 0 at a new moon .. 1 at a full moon.
	inline float Lit(int phase)
	{
		float const age = static_cast<float>(Clamp(phase)) / static_cast<float>(CYCLE_NIGHTS);
		float const lit = 0.5f * (1.0f - std::cos(6.28318531f * age));
		return((lit < 0.0005f) ? 0.0f : ((lit > 0.9995f) ? 1.0f : lit));
	}

	// Does the lit side grow (new to full)? The lit limb is then on the right as seen from the north.
	constexpr bool Waxing(int phase)
	{
		return(Clamp(phase) > PHASE_NEW && Clamp(phase) < PHASE_FULL);
	}

	inline float Night_Light(float lit)
	{
		return(NIGHT_LIGHT_NEW + (NIGHT_LIGHT_FULL - NIGHT_LIGHT_NEW) * lit);
	}

	inline float Key(float lit)
	{
		return(KEY_NEW + (KEY_FULL - KEY_NEW) * lit);
	}

	// The moon's colour over the hour table's night colour, per channel, at luma 1.
	inline void Tint(float lit, float rgb[3])
	{
		float luma = 0.0f;
		float const w[3] = { 0.299f, 0.587f, 0.114f };
		for (int c = 0; c < 3; c++) {
			rgb[c] = (NEW_RGB[c] + (FULL_RGB[c] - NEW_RGB[c]) * lit) / TABLE_RGB[c];
			luma += w[c] * rgb[c];
		}
		for (int c = 0; c < 3; c++) {
			rgb[c] /= luma;
		}
	}

	// The light model (ion.cpp, saved in the WEATHERSEED stream) from which the moon scales the night accuracy
	// penalty. Games started on model 1 or 2 (saves of 26.12.1 and older) keep the old penalty.
	constexpr int LIGHT_MODEL = 3;

	constexpr bool Scales_Accuracy(int light_model)
	{
		return(light_model >= LIGHT_MODEL);
	}

	// Simulation (integer only, the same on every machine): the lit share of each phase in permille, the
	// rounded (1 - cos)/2 that Lit gives.
	constexpr int LIT_PERMILLE[PHASE_COUNT] = { 0, 146, 500, 854, 1000, 854, 500, 146 };

	constexpr int Lit_Permille(int phase)
	{
		return(LIT_PERMILLE[Clamp(phase)]);
	}

	// The night accuracy penalty over the old fixed night's, in permille: 1250 at a new moon, 750 at a full
	// one, exactly 1000 at the quarters. Over a whole cycle it averages 1000, the old penalty.
	constexpr int ACCURACY_NEW = 1250;
	constexpr int ACCURACY_FULL = 750;

	constexpr int Night_Accuracy_Permille(int phase)
	{
		return(ACCURACY_NEW + ((ACCURACY_FULL - ACCURACY_NEW) * Lit_Permille(phase)) / 1000);
	}

	// Darkness (0 day .. 1024 night, IonStormClass::Sim_Darkness) as the night accuracy penalty sees it under
	// tonight's moon: 0 .. 1280 at a new moon, 0 .. 768 at a full one, unchanged at the quarters.
	constexpr int Night_Penalty(int darkness, int phase)
	{
		return((darkness <= 0) ? 0 : (darkness * Night_Accuracy_Permille(phase)) / 1000);
	}

	constexpr char const * Name(int phase)
	{
		switch (Clamp(phase)) {
			case PHASE_NEW: return("New");
			case PHASE_WAXING_CRESCENT: return("Waxing crescent");
			case PHASE_FIRST_QUARTER: return("First quarter");
			case PHASE_WAXING_GIBBOUS: return("Waxing gibbous");
			case PHASE_FULL: return("Full");
			case PHASE_WANING_GIBBOUS: return("Waning gibbous");
			case PHASE_LAST_QUARTER: return("Last quarter");
			default: return("Waning crescent");
		}
	}
}
