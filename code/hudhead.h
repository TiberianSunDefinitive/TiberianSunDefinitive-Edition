/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The HUD head's second row (queue/w2/hudrefresh-2530-r2.md H6): the game clock with its sun or moon, then the weather
// word, left of the rule that keeps the computer's clock apart. The first row is the match timer. All four readings
// show together. Text is fitted before anything else and never cut: the weather word shrinks first (and tightens its
// tracking), then the game clock's digits, and a word that still does not fit scrolls. Pure: the measuring is passed
// in, so that the fitting can be tested without a canvas.
//
// Round 3 (queue/w2/hudrefresh-2530-r3.md H8): the weather word has its icon of the accepted weather set (hudicons.h)
// just before it. The icon is part of the fit at a fixed size: it never shrinks or scrolls, the word and the digits give
// way around it.

#pragma once

#include "hudicons.h"
#include "weatherword.h"

namespace HudHead {

float const WORLD_SIZE = 20.0f;		// the game clock's digits
float const WORLD_FLOOR = 16.0f;
float const WORD_SIZE = 16.0f;		// the weather word
float const WORD_FLOOR = 11.0f;
float const WORD_TRACK = 0.08f;
float const WORD_TRACK_TIGHT = 0.02f;
float const GAP = 12.0f;			// between the game clock and the weather icon (or the word without one)

// The weather icon. Its drawings fill about 34 of the 48 units of their box in height and 34 in width, with the cloud's
// mass high, so the box is drawn at 26 units to give the 17-18 units of the stopwatch and the sun, centred on their
// line and one unit lower (the data is not changed for it). ICON_SLOT is the room it takes in the row up to the word;
// the box starts ICON_INSET before its slot, its drawings' own blank margin.
float const ICON_BOX = 26.0f;
float const ICON_DROP = 1.0f;
float const ICON_INSET = 3.0f;
float const ICON_SLOT = 28.0f;

// The weather icon for a weather word (WeatherWord::Word): WX_EVENT for any atmosphere event, -1 for no readout.
inline int Weather_Icon(int word)
{
	if (word < WeatherWord::WORD_CLEAR || word > WeatherWord::WORD_EVENT) return(-1);
	return(HUD_ICON_WEATHER_FIRST + (word - WeatherWord::WORD_CLEAR));
}
static_assert(WeatherWord::WORD_EVENT - WeatherWord::WORD_CLEAR + 1 == HUD_ICON_WEATHER_COUNT, "one weather icon to each weather word");

struct RowTwoType {
	float WorldSize = 0.0f;		// 0 when there is no game clock
	float WorldWidth = 0.0f;
	float WordSize = 0.0f;		// 0 when there is no weather word
	float WordTrack = WORD_TRACK;
	float IconX = 0.0f;			// where the weather icon's slot starts, from the row's left edge (with a word)
	float WordX = 0.0f;			// from the row's left edge
	bool Scrolls = false;		// the word is wider than its room even at its floor
};

// world(size): the width of the game clock's digits at a size; word(size, tracking): the weather word's width. room: the
// row's width from where the game clock's digits start. has_world / has_word: whether there is a game clock (a day and
// night cycle) and a weather word. icon: the room the weather icon takes before the word (ICON_SLOT, 0 for none); it is
// kept whole whatever else gives.
template <typename WorldWidth, typename WordWidth>
RowTwoType Fit_Row_Two(WorldWidth world, WordWidth word, bool has_world, bool has_word, float room, float icon = 0.0f)
{
	RowTwoType row;
	float const tracks[2] = {WORD_TRACK, WORD_TRACK_TIGHT};
	float size = has_world ? WORLD_SIZE : 0.0f;
	for (;;) {
		row.WorldSize = size;
		row.WorldWidth = has_world ? world(size) : 0.0f;
		row.IconX = has_world ? row.WorldWidth + GAP : 0.0f;
		row.WordX = row.IconX + (has_word ? icon : 0.0f);
		if (!has_word) {
			if (!has_world || row.WorldWidth <= room || size <= WORLD_FLOOR) return(row);
		} else {
			float const avail = room - row.WordX;
			for (float track : tracks) {
				for (float s = WORD_SIZE; s >= WORD_FLOOR; s -= 1.0f) {
					if (word(s, track) <= avail) {
						row.WordSize = s;
						row.WordTrack = track;
						return(row);
					}
				}
			}
			if (!has_world || size <= WORLD_FLOOR) {
				row.WordSize = WORD_FLOOR;
				row.WordTrack = 0.0f;
				row.Scrolls = true;
				return(row);
			}
		}
		size -= 1.0f;
	}
}

} // namespace HudHead
