/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The holotable screens' rule for a line of text, the pure part (decision 31, the HUD's rule): a line
// is never cut. It shrinks in 1-unit steps down to its role's floor (hud.cpp Fit_Size); what still does
// not fit scrolls inside its box, resting at both ends (hud.cpp Marquee_Shift, at Scroll_Text's pace).
// Presentation only: the time is the holotable's own clock.

#pragma once

#include <cmath>

namespace HoloText {

// The HUD's Scroll_Text pace: 4 design units every 100 ms, and a rest of 12 of those steps (1.2 s) at each end.
float const MARQUEE_SPEED = 40.0f;		// design units a second
double const MARQUEE_REST = 1.2;		// seconds

// The floors (design units) the HUD shrinks each role of text to before it scrolls: names and labels in
// Michroma or Segoe 16 (hud.cpp card, selection and brand names), Plex Mono lines 16 (tooltip stats), big
// values 24 (the credits numerals).
float const FLOOR_NAME = 16.0f;
float const FLOOR_MONO = 16.0f;
float const FLOOR_VALUE = 24.0f;

// The largest size, down to floor in 1-unit steps, at which measure(size) fits width. measure returns
// the width of the line at a size.
template <class MeasureFn>
float Fit_Size(MeasureFn const & measure, float size, float floor, float width)
{
	while (size > floor && measure(size) > width) {
		size -= 1.0f;
	}
	return(size);
}

// How far a line that overflows its place by overflow is shifted left at a travelled distance: it rests at
// its start, scrolls until its end shows, rests again, then starts over (hud.cpp Marquee_Shift).
inline float Marquee_Shift(float travelled, float overflow, float rest)
{
	if (overflow <= 0.0f) return(0.0f);
	float const at = std::fmod(travelled, overflow + 2.0f * rest) - rest;
	return(at < 0.0f ? 0.0f : (at > overflow ? overflow : at));
}

// The shift at a time of the holotable's clock (seconds), at the HUD's pace and rests. The cycle is taken
// in seconds first so that a long-running clock keeps its precision.
inline float Marquee_Offset(double seconds, float overflow)
{
	if (overflow <= 0.0f || !(seconds >= 0.0)) return(0.0f);
	double const period = overflow / MARQUEE_SPEED + 2.0 * MARQUEE_REST;
	double const phase = std::fmod(seconds, period);
	return(Marquee_Shift((float)(phase * MARQUEE_SPEED), overflow, (float)(MARQUEE_REST * MARQUEE_SPEED)));
}

// The shift at a time in whole device pixels (scale: device pixels per design unit). A scrolling line is drawn
// again only when this changes, so a rest or a sub-pixel step costs nothing.
inline int Marquee_Step(double seconds, float overflow, float scale)
{
	return((int)std::lround(Marquee_Offset(seconds, overflow) * scale));
}

// Wrapped text that is never cut (decision 31): the largest size, down to floor in 1-unit steps, at which it takes
// no more height than budget. lines(size) returns how many lines it wraps to at a size, each lead * size high.
// At the floor it keeps every line, however many.
template <class LinesFn>
float Fit_Lines(LinesFn const & lines, float size, float floor, float lead, float budget)
{
	while (size > floor && (float)lines(size) * lead * size > budget + 0.01f) {
		size -= 1.0f;
	}
	return(size);
}

} // namespace HoloText
