/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// A still from each movie as it plays, for the mission briefing screen. Frames are sampled as
// the movie runs and the clearest is kept, in memory and as Cache\Stills\NAME.BMP, so a
// mission played again shows it even when its movie is skipped.

#pragma once

#include "rect.h"

#include <cstdint>
#include <vector>

class Surface;
struct ShellMovieLoopType;

void Movie_Still_Begin(char const * name);
void Movie_Still_Frame(Surface & surface, Rect const & area);
void Movie_Still_End(void);

// The still for the movie named (with or without ".VQA"); false when there is none.
bool Movie_Still_Get(char const * name, std::vector<uint32_t> & pixels, int & width, int & height);

// Pick a repeatable frame for a save without playing the soundtrack or changing the movie log.
bool Movie_Still_Sample(char const * name, uint32_t seed, std::vector<uint32_t> & pixels, int & width, int & height,
	ShellMovieLoopType * loop = nullptr);
