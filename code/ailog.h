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
class TeamClass;
class TechnoClass;

// The computer player's decision log. Every function here writes the debug log only: none reads a
// random number or writes game state, under any ruleset. What they remember between calls exists
// only to keep the log short and is never consulted by the simulation.

// Writes "[AI] f=<frame> h=<house id> <house name>: <text>" to the debug log; the house may be NULL.
void __cdecl AI_Log(HouseClass const * house, _Printf_format_string_ char const * format, ...);

// True when value differs from the last one passed for this house and channel, so a caller can log
// a repeating state only when it changes. Channels 0-3 are lane T's, 4-7 are free.
// styles-2432: channels 12-15 are lane styles-2432's (stage 7 log lines).
// --- profile-2440 ---
// channels 16-19 are lane profile-2440's (stage 8 PROF_START, PROF_WATCH, PROF_NUDGE, PROFSUM lines).
// --- end profile-2440 ---
// --- tactics-2441 ---
// Channels 20-23 belong to lane tactics-2441 (stage 9A tactical powers, SW-timed waves, retreat, faction tools).
// --- tactics-2441 ---
// --- base-2442 ---
// Channels 24-27 belong to lane base-2442 (stage 9B base resilience & layout).
// --- base-2442 end ---
bool AI_Log_Changed(HouseClass const * house, int channel, int value);

// True when frames have passed since this last said so for the house and channel, so a line a looping
// script could print every other frame appears at most once per interval. Channels are separate from
// AI_Log_Changed's; 0 is the attack step that ends with no target.
bool AI_Log_Due(HouseClass const * house, int channel, int frames);

// One line for the match and one per computer house; also forgets what the calls above remember.
void AI_Log_Match_Start(void);

// A status line for a computer house, printed when Frame % 900 equals its id; with AIWatch also its HARVSTATE line every
// 150 frames and the end of its first-hit windows and harassment spans. Call every frame for every house.
void AI_Log_Status(HouseClass * house);

// The first time a house's vision finds any object of another house.
void AI_Log_First_Sight(HouseClass const * observer, TechnoClass const * seen);

// The first time a house's vision finds a building of another house that a house can build. Log only.
void AI_Log_First_Building(HouseClass const * observer, TechnoClass const * seen);

// Records the frame of a house's first attack launch for the summary.
void AI_Log_First_Attack(HouseClass const * house);

// One summary line per house when the match ends.
void AI_Log_Match_End(void);

// The measurement lines, written only with [Benchmark] AIWatch=yes (benchplay.h); they read the game and change nothing.
// A house's object was lost (TechnoClass::Record_The_Kill): one LOST line with its distance from the house's base, how
// it was lost (killed, sold, captured), whether the game's own loss count counts it, and the killer's house (by id).
void AI_Log_Loss(TechnoClass const * victim, TechnoClass const * source);

// TechnoClass::Captured is about to record the object as a loss: the next LOST line for it says "captured".
void AI_Log_Capture(TechnoClass const * victim);

// Stage 3's lines, the same for "new" and "classic" houses (aiattackctl.h). A team pick made a team; trigger is the
// name of the trigger it drew ("none" if none).
void AI_Log_Team_Made(HouseClass const * house, TeamClass const * team, char const * trigger);

// A team left (TeamClass::Flag_Into_Action): a TEAMSENT line the first time an attack team leaves, with its size and the
// trigger that made it; the match-end summary counts them.
void AI_Log_Team_Sent(TeamClass const * team, bool attack);

// A trigger's weight changed for a house, and why (WEIGHT line).
void AI_Log_Weight(HouseClass const * house, char const * trigger, int from, int to, char const * cause, int destroyed, int lost,
	char const * team, int age);

// An object was hurt by an enemy (TechnoClass::Take_Damage): the first hit of each house's units on another house's
// buildings (FIRSTHIT, then FIRSTHITSIZE 900 frames later), on buildings within 25 cells of its base (FIRSTBASEHIT, then
// FIRSTBASEHITSIZE) and on its harvesters (FIRSTHARV), houses named by id; and the harassment spans of a computer house
// (HARASSON and HARASSOFF: a fight with a human house within 25 cells of the computer's base, ended by 450 quiet frames).
void AI_Log_Hit(TechnoClass const * victim, TechnoClass const * source);
