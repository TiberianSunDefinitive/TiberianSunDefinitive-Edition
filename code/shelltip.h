/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Where a hover tip of the v2 screens goes, and when it shows (shellscreen.h). Pure logic, so
// the test can check it without a window.

#pragma once

#include <algorithm>
#include <string>
#include <vector>

namespace ShellTip {

float const OFFSET_X = 32.0f;		// Right of the mouse ...
float const OFFSET_Y = 44.0f;		// ... and below it, clear of the arrow.
float const EDGE = 16.0f;			// Nearest a tip comes to the edge of the screen or dialog.

/// <summary>
/// Places a tip of size w by h for the mouse at mx, my inside a bounds of bw by bh: below and
/// right of the mouse, flipped to the left or above where it would run past the edge, and never
/// past the top left. Fills x and y with its top left corner.
/// </summary>
inline void Place(float mx, float my, float w, float h, float bw, float bh, float & x, float & y)
{
	x = mx + OFFSET_X;
	if (x + w > bw - EDGE) {
		x = mx - EDGE - w;
	}
	y = my + OFFSET_Y;
	if (y + h > bh - EDGE) {
		y = my - EDGE - h;
	}
	x = std::max(x, EDGE);
	y = std::max(y, EDGE);
}

// A rectangle in design units.
struct Box
{
	float X = 0.0f;
	float Y = 0.0f;
	float W = 0.0f;
	float H = 0.0f;
};

inline bool Overlaps(Box const & a, Box const & b)
{
	return(a.X < b.X + b.W && b.X < a.X + a.W && a.Y < b.Y + b.H && b.Y < a.Y + a.H);
}

float const CLEAR_GAP = 24.0f;		// Between a tip placed clear of the page and what is above it.
float const CLEAR_ROOM = 104.0f;	// The height a tip of two lines takes: a column with less has all its tips at the foot.

/// <summary>
/// Places a tip of size w by h where it covers nothing on the page: under the last of the kept boxes in the
/// column of the row it explains, or, where the column leaves no room, in the strip at the foot of the page.
/// The strip is the part of the footer no button uses; a tip must fit it in height.
/// </summary>
inline void Place_Clear(Box const & row, float w, float h, std::vector<Box> const & kept, Box const & strip, float & x, float & y)
{
	float const right = strip.X + strip.W;
	float foot = row.Y + row.H;
	for (Box const & box : kept) {
		if (box.X < row.X + row.W && row.X < box.X + box.W) {
			foot = std::max(foot, box.Y + box.H);
		}
	}
	x = std::min(row.X, right - w);
	y = foot + CLEAR_GAP;
	bool clear = y + std::max(h, CLEAR_ROOM) + CLEAR_GAP * 0.5f <= strip.Y;
	for (Box const & box : kept) {
		clear = clear && !Overlaps({x, y, w, h}, box);
	}
	if (!clear) {
		x = std::max(x, strip.X);
		y = strip.Y + (strip.H - h) * 0.5f;
	}
}

// The hover state of one screen: the tip the mouse rests on, since when, and whether it shows.
struct HoverState
{
	std::string Text;
	unsigned Since = 0;
	bool Shown = false;
};

/// <summary>
/// Steps the hover state with the tip under the mouse now (empty for none). A tip shows once the
/// mouse has rested on it for delay milliseconds and hides as soon as the mouse leaves it; a
/// drag hides it. Returns true when what is drawn changes.
/// </summary>
inline bool Step(HoverState & state, std::string const & under, unsigned now, unsigned delay, bool dragging)
{
	if (under != state.Text) {
		bool const was = state.Shown;
		state.Text = under;
		state.Since = now;
		state.Shown = false;
		return(was);
	}
	if (dragging) {
		bool const was = state.Shown;
		state.Shown = false;
		state.Since = now;
		return(was);
	}
	if (!state.Text.empty() && !state.Shown && now - state.Since >= delay) {
		state.Shown = true;
		return(true);
	}
	return(false);
}

}
