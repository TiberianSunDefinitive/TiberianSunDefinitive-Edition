/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Records the pictures and films the Options pages show, in a hidden benchmark match.
//
// Test only: [Benchmark] HoloShotSet=previews in SUN.INI with HoloShot=<folder>. The match stands still while the
// recorder reads commands from <folder>\commands.txt, which may be appended to at any time, and answers each in
// <folder>\status.txt. Its commands change the simulation of that run. Without the key Running stays false and
// nothing here is reached.

#pragma once

namespace PreviewFilm
{
	// Is the recorder in charge of the clock and the drawing?
	extern bool Running;

	// The hand-stepped clock: starts at the real time the recorder took over and only moves with the pictures.
	long long Counts(void);		// As QueryPerformanceCounter.
	unsigned Ms(void);			// As timeGetTime.

	// The length of a game tick on that clock, milliseconds.
	double Tick_Ms(void);

	// Once per pass of the main loop, after the tick. Returns when the next tick is due.
	void Tick(void);
}
