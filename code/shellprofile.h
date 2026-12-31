/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Opens the picker over the front end.
// Returns 1 to refresh profile data, 0 for no profile change, or -1 when unavailable.
int Shell_Profile_Picker(void);

// Test only (HoloShot, HoloShotSet=p2c; queue/w2/holopages-2520.md, part 2): the picker as a window over the holotable menu,
// as opened and with a name typed; shoot takes the menu's still of each (context, state).
void Shell_Profile_Holo_Shoot(void (*shoot)(void *, char const *), void * context);
