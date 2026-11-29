/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 achievements screen: every achievement of the catalog by category, with what the
// active profile has earned and how far along the rest are. Reached from the statistics screen
// and the main menu footer.

#pragma once

#include "shelldraw.h"

#include <string>
#include <vector>

// Shows the screen until the player backs out. Returns false when the shell cannot draw at the
// current resolution.
bool Shell_Achievements_Screen(void);

// Draws a catalog entry's emblem as the screen shows it once earned: a disc in the tier's metal
// with the entry's glyph, centred on cx, cy.
void Shell_Draw_Achievement_Badge(ShellCanvasClass & canvas, int index, float cx, float cy, float r);

// Shortens text to the width, a size step at a time down to min_size and then with an ellipsis.
// size receives the size used.
std::string Shell_Achievement_Fit(ShellCanvasClass & canvas, char const * text, ShellFontType font, float & size, float min_size, float width);

// The panel of the score and debrief screens that names what the match earned, given by id.
// Draws nothing when ids is empty.
void Shell_Draw_Earned_Panel(ShellCanvasClass & canvas, float x, float y, float w, float h, std::vector<std::string> const & ids);
