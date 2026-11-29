/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class ScenarioClass;

// With a choice given, the v2 screen opens on the mission it names (-1 for none) and reports the
// mission picked there, so a player who backs out of the briefing finds the choice as left.
// It is left at -1 when the old screen ran, which has no such memory.
// Quiet leaves out the error box when no screen can be shown; the caller handles the NULL result.
// To_menu is set when the v2 screen was left for the main menu.
const char * Map_Selection(ScenarioClass * scenario, int * choice = nullptr, bool quiet = false, bool * to_menu = nullptr);
const char * Map_Select_Advance(ScenarioClass * scenario, const char * map_name);
