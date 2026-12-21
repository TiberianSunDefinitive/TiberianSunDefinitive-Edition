/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

#pragma once

#include "theme.hh"
#include "vq.hh"

#include <string>
#include <vector>

template<class T> class DynamicVectorClass;

extern DynamicVectorClass<char const *> Movies;

void Play_Movie(char const * name, ThemeType theme=THEME_NONE, bool clrscrn_after=true, bool stretch=true, bool clrscrn_before=true);
void Play_Movie(VQType vq, ThemeType theme=THEME_NONE, bool clrscrn=true, bool stretch=true);
void Play_Ingame_Movie(VQType vq);
void Pause_Ingame_Movie(bool pause);
void Stop_Ingame_Movie(void);
void Radar_Movie_Volume_Reset(void);
bool Has_Ingame_Movies(void);
bool Movie_Is_Available(char const * name);

// The movies the player has watched full screen since the log was last cleared, oldest first.
// Between missions this is what the next briefing shows and replays, whichever screens came
// in between.
std::vector<std::string> const & Movie_Log(void);
void Movie_Log_Clear(void);

// Puts the log back as it was, from a copy taken earlier.
void Movie_Log_Set(std::vector<std::string> const & movies);

// While on, Play_Movie shows a movie smaller than 320x200 stretched over the screen instead of
// skipping it: a transmission started from the cutscene archive.
void Movie_Allow_Small(bool allow);

// Hidden diagnostics for [Debug] MovieParity: wait for the GPU read-backs to be logged, then end
// the process.
bool Movie_Parity_Wanted(void);
void Movie_Parity_List_Run(bool on);
void Movie_Parity_Drain(void);
void Movie_Parity_Exit(void);
