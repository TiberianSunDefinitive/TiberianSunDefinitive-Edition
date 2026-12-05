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
 * The sixteen player colours. The first eight are the game's own rules [Colors] schemes. The
 * other eight are schemes of their own, each a full remap ramp built from its hue, saturation
 * and value like any rules scheme, picked to stay apart from the first eight, from each other
 * and from the light grey the neutral house wears. A rules [Colors] entry of the same name
 * replaces one. A colour is an index 0..COUNT-1 everywhere a seat names one.
 */
namespace PlayerColors
{
	constexpr int COUNT = 16;

	// The colours a computer seat without one of its own is drawn from at random.
	constexpr int DRAWN = 8;

	struct ColorType
	{
		char const * Name;			// English name; the first eight show the game's own text instead.
		char const * Scheme;		// The [Colors] scheme the house is remapped with.
		unsigned char Hue;			// The scheme's colour on the rules' 0-255 scales; only read for
		unsigned char Saturation;	// the eight this table adds.
		unsigned char Value;
		unsigned char Red;			// The colour at full ramp brightness, for swatches.
		unsigned char Green;
		unsigned char Blue;
	};

	inline constexpr ColorType Table[COUNT] = {
		{"Gold", "Gold", 34, 160, 255, 255, 223, 94},
		{"Red", "DarkRed", 0, 235, 255, 255, 26, 20},
		{"Blue", "DarkBlue", 164, 200, 179, 39, 60, 179},
		{"Green", "DarkGreen", 85, 235, 150, 11, 148, 11},
		{"Orange", "Orange", 24, 255, 255, 218, 137, 26},
		{"Sky Blue", "DarkSky", 142, 235, 255, 20, 177, 255},
		{"Purple", "Purple", 200, 235, 255, 185, 20, 255},
		{"Pink", "Magenta", 228, 160, 255, 255, 70, 173},
		{"Teal", "PlayerTeal", 112, 255, 255, 0, 255, 159},
		{"Aqua", "PlayerAqua", 128, 150, 255, 105, 255, 255},
		{"Lime", "PlayerLime", 56, 200, 230, 174, 230, 50},
		{"Crimson", "PlayerCrimson", 236, 255, 200, 200, 0, 94},
		{"Brown", "PlayerBrown", 22, 215, 150, 150, 89, 24},
		{"Olive", "PlayerOlive", 42, 230, 140, 140, 138, 14},
		{"Salmon", "PlayerSalmon", 252, 150, 255, 255, 105, 119},
		{"Charcoal", "PlayerCharcoal", 0, 0, 70, 70, 70, 70},
	};

	constexpr bool Is_Valid(int color)
	{
		return(color >= 0 && color < COUNT);
	}

	/*
	 * A computer seat's colour when nobody named one and every drawn colour is taken: the first
	 * free one past them, or -1 when all are taken. It draws no random number.
	 */
	constexpr int First_Free_Undrawn(bool const * used)
	{
		for (int color = DRAWN; color < COUNT; color++) {
			if (!used[color]) {
				return(color);
			}
		}
		return(-1);
	}

	// The first colour no seat holds, or -1.
	constexpr int First_Free(bool const * used)
	{
		for (int color = 0; color < COUNT; color++) {
			if (!used[color]) {
				return(color);
			}
		}
		return(-1);
	}

	/*
	 * The colour a lobby host gives a seat that asks for `request`: the request when it is a
	 * colour nobody holds, else the next free one after it, wrapping. A request that is no
	 * colour at all (a cleared picker answers -1, a packet can carry anything) starts at the
	 * first colour. -1 only when all sixteen are taken.
	 */
	constexpr int Free_From(int request, bool const * taken)
	{
		int const start = Is_Valid(request) ? request : 0;
		for (int step = 0; step < COUNT; step++) {
			int const color = (start + step) % COUNT;
			if (!taken[color]) {
				return(color);
			}
		}
		return(-1);
	}

	// The next colour from `color` in `direction` (+1 or -1), wrapping; `low` is -1 when "random" is a choice.
	constexpr int Step(int color, int direction, int low)
	{
		int value = color + direction;
		if (value >= COUNT) value = low;
		if (value < low) value = COUNT - 1;
		return(value);
	}
}
