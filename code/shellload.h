/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 loading screen, shown while a scenario is read: the map, the players and how far
// along each machine is.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Takes over the loading screen for the scenario file named, when the shell can draw.
// Returns false when the old screen should be used instead.
bool Shell_Load_Screen_Begin(char const * filename);

// Draws the screen with each player's progress (0 to 1) and the stage message, if any.
void Shell_Load_Screen_Draw(double const * progress, int count, char const * stage);

// Keeps the screen moving between progress reports; called from the game's callback.
void Shell_Load_Screen_Animate(void);

void Shell_Load_Screen_End(void);
bool Shell_Load_Screen_Active(void);

// While a batch of maps is loaded for the cache, the screen shows the batch's title and line
// in place of the match's, and its bar runs from `from` to `to` as the map loads. A null title
// ends it.
void Shell_Load_Screen_Batch(char const * title, char const * line, double from, double to);

// Makes the next load a campaign mission briefing: the screen shows the mission, its objectives,
// a still from its briefing movie (named with ".VQA") and a tip, and stays up once loaded. It is
// dressed for the side the player fights for: GDI's briefing or Nod's directive.
void Shell_Load_Screen_Briefing(char const * intro, char const * brief, bool gdi);

// The movies the player watched on the way into this briefing, oldest first. When given, the
// briefing loops the last of them and Replay plays them all again.
void Shell_Load_Screen_Movies(std::vector<std::string> const & watched);

// Retrieves the current mission's briefing image without starting video playback.
bool Shell_Briefing_Still(std::vector<uint32_t> & pixels, int & width, int & height);

// Is the screen a briefing that stays up after loading?
bool Shell_Load_Screen_Holds(void);

// Gives the next campaign briefing a way back: a footer button with the label given, which Esc
// and the right mouse button also press. It applies to the one briefing and is cleared by
// passing null.
void Shell_Load_Screen_Back(char const * label);

// Waits on the briefing for the player to begin the mission, replaying the movie if asked.
// Returns false when the player went back instead, leaving the mission loaded for the caller
// to throw away.
bool Shell_Load_Screen_Ready(void);

// Shows the mission briefing again from the game menu. Returns false when the shell cannot
// draw, so the old restatement screen should be used.
bool Shell_Restate_Mission(void);

// Puts up the v2 standby screen, with the line given, while the game moves between a match
// and the menus. Returns false when the shell cannot draw.
bool Shell_Transition_Screen(char const * line);
