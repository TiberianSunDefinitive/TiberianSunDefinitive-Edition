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
 * The dashes of an order line for the GPU overlay (actionline.cpp). The line drawer walks steps
 * 0..steps, one pixel along the major axis each; a dash is a run of steps whose pattern entry is on.
 * Each dash is handed to emit as fractions t0..t1 of the line. The overlay drops a zero-length line,
 * so a one-step dash (the target laser's one-on, one-off pattern) gets half a pixel of length.
 * slide (0..1) is the part of the next step already gone by: the dashes move on by it, so they march
 * without steps however far the camera is zoomed in.
 */
namespace ActionDash
{
	int const PATTERN_LENGTH = 16;

	template <typename Emit>
	void Runs(int steps, bool const * pattern, int offset, Emit && emit, float slide = 0.0f)
	{
		if (steps <= 0) {
			return;
		}
		int const first = slide > 0.0f ? -1 : 0;		// The dash that is sliding in at the start.
		int run_start = first - 1;
		for (int step = first; step <= steps + 1; step++) {
			bool const on = step <= steps && pattern[(offset + step) & (PATTERN_LENGTH - 1)];
			if (on && run_start < first) {
				run_start = step;
			} else if (!on && run_start >= first) {
				float const nudge = (step - 1 == run_start) ? 0.25f : 0.0f;
				float const from = std::max((float)run_start - nudge + slide, -nudge);
				float const to = std::min((float)(step - 1) + nudge + slide, (float)steps + nudge);
				if (to > from) {
					emit(from / (float)steps, to / (float)steps);
				}
				run_start = first - 1;
			}
		}
	}
}
