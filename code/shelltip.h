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

// Design-space obstacles shared by map labels, the briefing and the cursor sprite.
struct Circle {float X, Y, R;};

inline bool Touches(Box const & box, Circle const & dot)
{
	float const dx = dot.X - std::clamp(dot.X, box.X, box.X + box.W);
	float const dy = dot.Y - std::clamp(dot.Y, box.Y, box.Y + box.H);
	return(dx * dx + dy * dy <= dot.R * dot.R);
}

struct MapLabels
{
	std::vector<Circle> Markers;
	std::vector<Box> Labels;

	bool Clear(Box const & box) const
	{
		for (auto const & dot : Markers) if (Touches(box, dot)) return false;
		for (auto const & label : Labels) if (Overlaps(box, label)) return false;
		return true;
	}

	// Search in increasing distance order. Never substitute an obstructed box.
	bool Place(Box bounds, float x, float y, float gap, float w, float h, Box & out)
	{
		auto accept = [&](float bx, float by) {
			Box const box = {bx, by, w, h};
			if (bx < bounds.X || by < bounds.Y || bx + w > bounds.X + bounds.W ||
				by + h > bounds.Y + bounds.H || !Clear(box)) return false;
			Labels.push_back(box);
			out = box;
			return true;
		};
		for (float extra : {0.0f, 64.0f, 144.0f, 256.0f}) {
			float const d = gap + extra;
			float const left = x - d - w, right = x + d, top = y - d - h, bottom = y + d;
			float const cx = x - w / 2, cy = y - h / 2;
			if (accept(right, cy) || accept(left, cy) || accept(cx, top) || accept(cx, bottom) ||
				accept(right, top) || accept(left, top) || accept(right, bottom) || accept(left, bottom)) return true;
		}
		float const mid = bounds.X + (bounds.W - w) / 2;
		for (float by : {bounds.Y, bounds.Y + bounds.H - h}) {
			for (float dx = 0; dx <= (bounds.W - w) / 2; dx += 32.0f) {
				if (accept(mid + dx, by) || accept(mid - dx, by)) return true;
			}
		}
		return false;
	}

	// The plate that follows the mouse: beside it, where it covers no label, no marker and nothing taken() says is
	// under a box, or nowhere. It is not kept as an obstacle.
	template<class Taken>
	bool Place_Tip(Box bounds, float x, float y, float gap, float w, float h, Taken const & taken, Box & out) const
	{
		float const left = x - gap - w, right = x + gap, top = y - gap - h, bottom = y + gap;
		float const cx = x - w / 2, cy = y - h / 2;
		float const at[8][2] = {{right, cy}, {left, cy}, {cx, top}, {cx, bottom}, {right, top}, {left, top}, {right, bottom}, {left, bottom}};
		for (auto const & corner : at) {
			Box const box = {corner[0], corner[1], w, h};
			if (box.X < bounds.X || box.Y < bounds.Y || box.X + w > bounds.X + bounds.W || box.Y + h > bounds.Y + bounds.H) continue;
			if (!Clear(box) || taken(box)) continue;
			out = box;
			return true;
		}
		return false;
	}

	// The lowest clear strip for a card w by h, at the left end of the bounds, else at the right.
	bool Place_Card(Box bounds, float w, float h, Box & out) const
	{
		for (float y = bounds.Y + bounds.H - h; y >= bounds.Y; y -= 16.0f) {
			for (float x : {bounds.X, bounds.X + bounds.W - w}) {
				if (!Clear({x, y, w, h})) continue;
				out = {x, y, w, h};
				return true;
			}
		}
		return false;
	}

	// Try both elbow orientations, keeping strokes off neighbouring markers and labels.
	template<class Canvas>
	void Leader(Canvas & canvas, Box const & box, float x, float y, unsigned ink, int alpha) const
	{
		float const tx = std::clamp(x, box.X, box.X + box.W);
		float const ty = std::clamp(y, box.Y, box.Y + box.H);
		if ((tx-x)*(tx-x) + (ty-y)*(ty-y) < 90*90) return;
		auto safe = [&](float ax, float ay, float bx, float by) {
			Box line = {std::min(ax,bx)-1, std::min(ay,by)-1, std::max(ax,bx)-std::min(ax,bx)+2, std::max(ay,by)-std::min(ay,by)+2};
			for (auto const & dot : Markers) if ((dot.X != x || dot.Y != y) && Touches(line, dot)) return false;
			for (auto const & label : Labels) if (label.X != box.X || label.Y != box.Y) {
				if (Overlaps(line, label)) return false;
			}
			return true;
		};
		for (bool horizontal : {true, false}) {
			float const ex = horizontal ? tx : x, ey = horizontal ? y : ty;
			if (!safe(x,y,ex,ey) || !safe(ex,ey,tx,ty)) continue;
			float const points[] = {x,y,ex,ey,tx,ty};
			canvas.Polyline(points, 3, 2.0f, ink, alpha / 2);
			break;
		}
	}
};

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
