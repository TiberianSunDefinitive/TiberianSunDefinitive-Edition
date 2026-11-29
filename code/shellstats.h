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
