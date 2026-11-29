/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <sal.h>

class HouseClass;
class TechnoClass;

// The computer player's decision log. Every function here writes the debug log only: none reads a
// random number or writes game state, under any ruleset. What they remember between calls exists
// only to keep the log short and is never consulted by the simulation.

// Writes "[AI] f=<frame> h=<house id> <house name>: <text>" to the debug log; the house may be NULL.
void __cdecl AI_Log(HouseClass const * house, _Printf_format_string_ char const * format, ...);

// True when value differs from the last one passed for this house and channel, so a caller can log
// a repeating state only when it changes. Channels 0-3 are lane T's, 4-7 are free.
bool AI_Log_Changed(HouseClass const * house, int channel, int value);

// True when frames have passed since this last said so for the house and channel, so a line a looping
// script could print every other frame appears at most once per interval. Channels are separate from
// AI_Log_Changed's; 0 is the attack step that ends with no target.
bool AI_Log_Due(HouseClass const * house, int channel, int frames);

// One line for the match and one per computer house; also forgets what the calls above remember.
void AI_Log_Match_Start(void);

// A status line for a computer house, printed when Frame % 900 equals its id. Call every frame.
void AI_Log_Status(HouseClass * house);

// The first time a house's vision finds any object of another house.
void AI_Log_First_Sight(HouseClass const * observer, TechnoClass const * seen);

// Records the frame of a house's first attack launch for the summary.
void AI_Log_First_Attack(HouseClass const * house);

// One summary line per house when the match ends.
void AI_Log_Match_End(void);
