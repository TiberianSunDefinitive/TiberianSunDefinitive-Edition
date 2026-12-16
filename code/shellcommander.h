/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Stage 8 (profile-2440): Commander Dossier screen showing plain-English noted skirmish
// habits, match counts, named commander records, and a Reset button with confirmation.

#pragma once

bool Shell_Commander_Dossier_Screen(void);
// Test only (HoloShot, HoloShotSet=p2c): the screen as opened, with a commander chosen, and flat.
void Shell_Commander_Holo_Shoot(char const * folder, char const * scheme);
