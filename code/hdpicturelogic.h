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
 * The HD artwork's own pictures of structure animations (hdpictures.h): the part that needs no engine types.
 */
namespace HdPictureLogic
{
	// An animation drawn from a file of its own while the HD artwork is on. Names are those of the snow theater.
	struct Row
	{
		char const * Anim;		// The animation type it stands in for,
		char const * File;		// the file, without extension: an .SHP and its .TC32,
		char const * Body;		// and the structure it stands on.
		int Width;
		int Height;
		int Frames;				// With their shadows.
		int Steps;				// Pictures for each one of the 1999 loop, one a game frame; 1 when they are the same pictures.
		bool Whole;				// Without the file the structure is drawn whole in its 1999 art.
	};

	constexpr Row ROWS[] = {
		{ "NAOBEL_A", "NAOBEL_AHD", "NAOBEL", 144, 96, 72, 3, false },	// The light that runs round the Obelisk's visor.
		{ "NASAM_A", "NASAM_AHD", "NASAM", 48, 48, 64, 1, true }		// The Nod SAM site's launcher, one picture a facing.
	};
	constexpr int ROW_COUNT = static_cast<int>(sizeof(ROWS) / sizeof(ROWS[0]));

	/*
	 * The picture for a frame of the 1999 art, or -1 when there is none. A loop with pictures in between runs on the game's
	 * frame counter, set off by its structure's ID; one that stands still (no power, seen under the fog) shows its own frame.
	 */
	inline int Shown_Frame(Row const & row, int frame, unsigned clock, unsigned id, bool moving)
	{
		int const count = row.Frames / 2;
		if (row.Steps > 1 && moving) {
			return static_cast<int>((clock + (id % static_cast<unsigned>(count)) * 7u) % static_cast<unsigned>(count));
		}
		int const shown = frame * row.Steps;
		return (frame >= 0 && shown < count) ? shown : -1;
	}
}
