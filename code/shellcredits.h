/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 credits screen: the original Westwood Studios roll read from TSCREDIT.TXT, the OpenTS
// credits and the Definitive Edition credits, each as a smooth scrolling roll the player can
// pause, speed up, scrub and jump through by section.

#pragma once

// Shows the credits until the player backs out. Returns false when the shell cannot draw at
// the current resolution, so the caller can fall back to the original scrolling credits.
bool Shell_Credits_Screen(void);

// Test only (HoloShot, HoloShotSet=p2c; queue/w2/holopages-2520.md, part 2): the screen on the holotable as opened and
// on its next roll, with its pass times.
void Shell_Credits_Holo_Shoot(char const * folder, char const * scheme);
