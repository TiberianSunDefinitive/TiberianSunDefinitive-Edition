/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Wall-clock easing for the holotable shell: the preview's exponential approaches and its CSS
// transition curves. Presentation only; frame-rate independent by construction.

#pragma once

#include <algorithm>
#include <cmath>

namespace HoloAnim {

// Moves current towards target by 1 - exp(-rate * dt), the preview's per-frame approach.
inline double Approach(double current, double target, double rate, double dt)
{
	return(current + (target - current) * (1.0 - std::exp(-rate * dt)));
}


// As Approach, for degrees of longitude, the short way round; the result stays in -180..180.
inline double Approach_Angle(double current, double target, double rate, double dt)
{
	double delta = std::fmod(target - current + 540.0, 360.0);
	if (delta < 0.0) delta += 360.0;
	delta -= 180.0;
	double v = current + delta * (1.0 - std::exp(-rate * dt));
	v = std::fmod(v + 540.0, 360.0);
	if (v < 0.0) v += 360.0;
	return(v - 180.0);
}


// CSS cubic-bezier(x1, y1, x2, y2) at progress x in 0..1.
inline double Cubic_Bezier(double x1, double y1, double x2, double y2, double x)
{
	if (x <= 0.0) return(0.0);
	if (x >= 1.0) return(1.0);
	auto bx = [&](double s) {double u = 1.0 - s; return(3.0 * u * u * s * x1 + 3.0 * u * s * s * x2 + s * s * s);};
	auto by = [&](double s) {double u = 1.0 - s; return(3.0 * u * u * s * y1 + 3.0 * u * s * s * y2 + s * s * s);};
	double lo = 0.0, hi = 1.0, s = x;
	for (int i = 0; i < 48; i++) {
		s = 0.5 * (lo + hi);
		if (bx(s) < x) lo = s; else hi = s;
	}
	return(by(0.5 * (lo + hi)));
}


inline double Ease(double x)
{
	return(Cubic_Bezier(0.25, 0.1, 0.25, 1.0, x));
}


inline double Out(double x)
{
	return(Cubic_Bezier(0.2, 0.7, 0.2, 1.0, x));
}


// Progress 0..1 of a transition of the given length that started at start, at time now.
inline double Progress(double now, double start, double duration)
{
	if (duration <= 0.0) return(1.0);
	return(std::clamp((now - start) / duration, 0.0, 1.0));
}


// The preview's "fin" keyframe (opacity 0 -> 1, rise from dy units) with a stagger delay.
inline void Fade_In(double now, double start, double delay, double duration, double rise, double & opacity, double & dy)
{
	double p = Ease(Progress(now, start + delay, duration));
	opacity = p;
	dy = rise * (1.0 - p);
}


// The rec dot: keyframes 1 -> low at 50% -> 1, each half stepped by CSS steps(2), so the
// quarters of the period read 1, the midpoint, low, the midpoint.
inline double Blink(double now, double period, double low)
{
	if (period <= 0.0) return(1.0);
	double phase = std::fmod(now, period) / period;
	if (phase < 0.0) phase += 1.0;
	int quarter = std::min(3, (int)(phase * 4.0));
	double mid = 0.5 * (1.0 + low);
	double const values[4] = {1.0, mid, low, mid};
	return(values[quarter]);
}

} // namespace HoloAnim
