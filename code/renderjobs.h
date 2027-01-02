/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Worker threads for preparing the picture: a fixed pool, started once, that the game thread uses
// only by fork and join while it draws (docs/_triage/plan-cpu-threading.md sections 3 to 5). A
// job is cut into numbered parts; each part writes only its own buffer and the game thread joins
// the buffers in part order, so the result never depends on which thread ran a part or when.
// A part must not write simulation state, draw from either random number generator, call bgfx
// or use the frame profiler. This module knows nothing about the game.

#pragma once

#include <functional>


namespace RenderJobs {

struct Config {
	int Workers = 0;						// Threads besides the caller's.
	std::function<void(int)> On_Start;		// Runs first on each worker, with its index (naming, stack guarantee).
};

// Workers for a machine with this many hardware threads: two are left for the game and render threads, at most 8.
int Pool_Size(unsigned hardware_threads);
unsigned Hardware_Threads(void);

// Starts the workers. False if they already run or none were asked for; Run then stays serial.
bool Start(Config const & config);

// Ends and joins the workers. Not while a Run is in progress.
void Stop(void);

int Worker_Count(void);
bool On_Worker_Thread(void);

struct Stats {
	unsigned Jobs = 0;
	unsigned Parts = 0;
	double BusyMs = 0.0;
	int ActiveWorkers = 0;
	int TotalWorkers = 0;
};

// Returns jobs, parts, and summed worker busy time since the previous call, then resets them.
void Take_Stats(Stats & out);

// The stretch of the game thread in which Run may hand parts to the workers. Outside it every Run is serial.
struct Scope {
	Scope(void);
	~Scope(void);
	Scope(Scope const &) = delete;
	Scope & operator=(Scope const &) = delete;
};

// How many parts a walk of this many rows is worth: 1 when the workers are off or out of scope. With more than
// one part for each thread a slow band holds the others up less.
int Parts_For(int rows, int min_rows_per_part, int parts_per_thread = 1);

// The first row of part index when rows are cut into parts contiguous bands; Band_Begin(rows, parts, parts) is rows.
int Band_Begin(int rows, int parts, int index);

// Runs fn(0) .. fn(parts - 1) and returns when all have finished. The caller runs parts too. Serial and in
// order when the workers are off, out of scope, or there is one part. Game thread only; not reentrant.
void Run(int parts, std::function<void(int)> const & fn);

}	// namespace RenderJobs
