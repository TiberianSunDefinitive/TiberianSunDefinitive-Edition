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
