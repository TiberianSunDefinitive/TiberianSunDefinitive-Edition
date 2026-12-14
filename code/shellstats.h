/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 statistics screen: the active profile's service record across the campaign,
// skirmish, LAN and online play, reached from the main menu.

#pragma once

// Shows the statistics screen until the player backs out. Returns false when the shell
// cannot draw at the current resolution.
bool Shell_Stats_Screen(void);

// Test only (HoloShot, HoloShotSet=p2c; queue/w2/holopages-2520.md, part 2): the screen on the holotable as opened and
// on its next category, with its pass times.
void Shell_Stats_Holo_Shoot(char const * folder, char const * scheme);
// Test only (HoloShot, HoloShotSet=p2r): the record on the holotable with the achievements opened over it and a prompt
// over those (Shell_Achievements_Nested_Holo_Shoot).
void Shell_Stats_Nested_Holo_Shoot(char const * folder, char const * scheme);
