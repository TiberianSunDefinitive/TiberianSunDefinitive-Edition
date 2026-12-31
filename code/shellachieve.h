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

// Draws a catalog entry's emblem as the screen shows it once earned: a chamfered plate in the
// tier's metal, 2r across, with the entry's glyph, centred on cx, cy.
void Shell_Draw_Achievement_Badge(ShellCanvasClass & canvas, int index, float cx, float cy, float r);

// Shortens text to the width, a size step at a time down to min_size and then with an ellipsis.
// size receives the size used.
std::string Shell_Achievement_Fit(ShellCanvasClass & canvas, char const * text, ShellFontType font, float & size, float min_size, float width);

// The panel of the score and debrief screens that names what the match earned, given by id, and its height.
float const SHELL_EARNED_H = 200.0f;
// Draws nothing when ids is empty.
void Shell_Draw_Earned_Panel(ShellCanvasClass & canvas, float x, float y, float w, float h, std::vector<std::string> const & ids);

// Test only (HoloShot, HoloShotSet=p2c; queue/w2/holopages-2520.md, part 2): the screen on the holotable as opened and
// on its next category, with its pass times.
void Shell_Achievements_Holo_Shoot(char const * folder, char const * scheme);
// Test only (HoloShot, HoloShotSet=p2r; review of queue/w2/holopages-2520.md, part 2): the screen opened over a page that
// is already on the holotable (the service record), with a prompt over it; the still p2r_nested_prompt_<scheme> and the
// log say whether the prompt stood on the holotable's modal layer.
void Shell_Achievements_Nested_Holo_Shoot(char const * folder, char const * scheme);
// Test only (HoloShot, HoloShotSet=ach; queue/w2/achicons-2541.md): the screen scrolled to its last row on the holotable
// (still ach_<scheme>_holo) and drawn flat at 1920x1080 and 3840x2160, and the in-match unlock notice of one entry of
// each tier drawn as hud.cpp draws it, at the HUD scale of 1080 and 2160 lines (ach_toast_<scheme>_<lines>.bmp).
void Shell_Achievements_Badge_Shoot(char const * folder, char const * scheme);
