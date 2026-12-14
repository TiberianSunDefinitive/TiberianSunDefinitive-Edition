/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 profile picker: the player's profiles listed, with a field to start a new one.
// Choosing a profile switches to it on the spot, so the saves, key bindings, gameplay
// options and multiplayer identity in use are the new player's.

#pragma once

// Opens the picker over the front end.
// Returns 1 if the active profile changed, 0 if it did not, or -1 when the shell cannot draw
// and nothing was shown.
int Shell_Profile_Picker(void);

// Test only (HoloShot, HoloShotSet=p2c; queue/w2/holopages-2520.md, part 2): the picker as a window over the holotable menu,
// as opened and with a name typed; shoot takes the menu's still of each (context, state).
void Shell_Profile_Holo_Shoot(void (*shoot)(void *, char const *), void * context);
