/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once


/*
 * How a refinery or silo shows the Tiberium it holds, from the per-type amounts the stock
 * StorageClass already keeps (Tiberium slot 0 is green Riparius; every other slot reads as blue,
 * as on the harvester's load pips). Presentation only: nothing here feeds the simulation.
 */
namespace TibMix
{
	enum FillLook {
		LOOK_GREEN,
		LOOK_MIXED,
		LOOK_BLUE,
	};

	// The Tiberium crystals in the silo fill frames (GTSILO_A, GASILO_A) are unit palette indices 168 to 175.
	int const FILL_FIRST = 168;
	int const FILL_LAST = 175;

	// The blue ramp (unit palette 192 to 199) at about the same brightness as each green index.
	unsigned char const FILL_BLUE[FILL_LAST - FILL_FIRST + 1] = { 192, 193, 194, 195, 196, 196, 197, 198 };


	/// <summary>
	/// Splits a row of full pips between blue and green in proportion to the amounts held,
	/// rounded to the nearest pip; the two always add up to pips.
	/// </summary>
	inline void Split_Pips(int pips, int green, int other, int & blue_pips, int & green_pips)
	{
		if (pips < 0) pips = 0;
		if (green < 0) green = 0;
		if (other < 0) other = 0;
		long long const total = (long long)green + other;
		long long blue = 0;
		if (total > 0) {
			blue = ((long long)pips * other * 2 + total) / (total * 2);
		}
		if (blue > pips) blue = pips;
		blue_pips = (int)blue;
		green_pips = pips - blue_pips;
	}


	/// <summary>
	/// The look of a silo's fill: green while under a third of it is blue, blue above two
	/// thirds, mixed between.
	/// </summary>
	inline FillLook Fill_Look(int green, int other)
	{
		if (green < 0) green = 0;
		if (other < 0) other = 0;
		long long const total = (long long)green + other;
		if (total <= 0 || (long long)other * 3 < total) return LOOK_GREEN;
		if ((long long)other * 3 > total * 2) return LOOK_BLUE;
		return LOOK_MIXED;
	}


	int const FILL_COUNT = FILL_LAST - FILL_FIRST + 1;

	// The order the crystal indices turn blue in; the first four are the stock mixed look's set.
	int const FILL_ORDER[FILL_COUNT] = { 0, 2, 4, 6, 1, 3, 5, 7 };

	// How far the blue share must move from the one being shown before the shown one follows.
	float const SHARE_BAND = 0.04f;

	// Seconds-scale smoothing of the shown blue crystal count, in milliseconds.
	float const FADE_MS = 220.0f;

	// How far past a fill stage's own half-step the drawn stage is held before it changes.
	float const STAGE_HOLD = 0.12f;


	/// <summary>
	/// The share of blue a silo shows: the one already shown while the true share stays within
	/// SHARE_BAND of it, so a trickle of mixed Tiberium cannot nudge the look back and forth.
	/// </summary>
	inline float Hold_Share(float shown, float share)
	{
		float const gap = share - shown;
		return ((gap < SHARE_BAND && gap > -SHARE_BAND) ? shown : share);
	}


	/// <summary>
	/// How many crystal indices are blue for a blue share: none under a third, the stock mixed
	/// set (four) up to two thirds, all above, with the same hysteresis around each limit that
	/// the shown count last had (a share on the limit keeps the look it already has).
	/// </summary>
	inline int Target_Blue(float share, int current)
	{
		float const lo1 = (current >= FILL_COUNT / 2) ? 1.0f / 3.0f - SHARE_BAND : 1.0f / 3.0f;
		float const lo2 = (current >= FILL_COUNT) ? 2.0f / 3.0f - SHARE_BAND : 2.0f / 3.0f;
		if (share < lo1) return 0;
		if (share > lo2) return FILL_COUNT;
		return FILL_COUNT / 2;
	}


	/// <summary>
	/// Moves the shown blue count (a fraction between whole counts) toward the target, taking
	/// elapsed milliseconds of the render clock; a long gap lands on the target.
	/// </summary>
	inline float Fade_Level(float level, int target, float elapsed_ms)
	{
		if (elapsed_ms <= 0.0f) return level;
		if (elapsed_ms >= FADE_MS * 4.0f) return (float)target;
		float const step = elapsed_ms / FADE_MS;
		float const take = step >= 1.0f ? 1.0f : step;
		float next = level + ((float)target - level) * take;
		float const gap = (float)target - next;
		if (gap < 0.02f && gap > -0.02f) next = (float)target;
		return next;
	}


	/// <summary>
	/// The fill stage to draw (1 to 3) for a continuous fill (four times the stored share): the
	/// stage already drawn while the fill stays within STAGE_HOLD past its own rounding band.
	/// </summary>
	inline int Hold_Stage(int shown, float fill)
	{
		int const rounded = (int)(fill + 0.5f);
		int pick = rounded < 1 ? 1 : (rounded > 3 ? 3 : rounded);
		if (shown >= 1 && shown <= 3 && pick != shown) {
			float const gap = fill - (float)shown;
			if (gap < 0.5f + STAGE_HOLD && gap > -0.5f - STAGE_HOLD) pick = shown;
		}
		return pick;
	}


	/// <summary>
	/// Fills a palette index remap with the first count crystal indices (in FILL_ORDER) blue.
	/// </summary>
	inline void Build_Fill_Remap_Count(int count, unsigned char * table)
	{
		for (int i = 0; i < 256; i++) {
			table[i] = (unsigned char)i;
		}
		for (int k = 0; k < count && k < FILL_COUNT; k++) {
			int const i = FILL_ORDER[k];
			table[FILL_FIRST + i] = FILL_BLUE[i];
		}
	}


	/// <summary>
	/// Fills a 256-entry palette index remap for a fill look: identity everywhere but the crystal
	/// indices, all of which turn blue for LOOK_BLUE and every second one (168, 170, 172, 174)
	/// for LOOK_MIXED, which speckles the crystals blue and green.
	/// </summary>
	inline void Build_Fill_Remap(FillLook look, unsigned char * table)
	{
		for (int i = 0; i < 256; i++) {
			table[i] = (unsigned char)i;
		}
		if (look == LOOK_GREEN) {
			return;
		}
		for (int i = FILL_FIRST; i <= FILL_LAST; i++) {
			if (look == LOOK_BLUE || ((i - FILL_FIRST) & 1) == 0) {
				table[i] = FILL_BLUE[i - FILL_FIRST];
			}
		}
	}
}
