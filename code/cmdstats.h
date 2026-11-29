/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class EventClass;
class HouseClass;
class SaveStreamClass;


/*
 * Command counts (actions per minute) for every house, under every ruleset. Each player command
 * event is counted as it executes (EventClass::Execute), so every machine of a network game holds
 * the same counts; they are saved and in the game CRC. An order that the client sends as one event
 * per selected object (a move, attack, stop, scatter, deploy, back up or prone order) counts once:
 * consecutive events of one house in one frame with the same order and target are one command.
 * Session traffic (timing, frame sync, speed, saving, leaving), chat, taunts, beacon labels and
 * cheats are not commands. A minute is TICKS_PER_MINUTE game frames. Counting changes nothing in
 * play.
 */
namespace CommandStats
{
	// Simulation: called by EventClass::Execute once the event is accepted.
	void Count(HouseClass const * house, EventClass const & event);
	void Clear(void);
	void Serialize(SaveStreamClass & stream);
	unsigned CRC(void);

	// Queries; read-only.
	unsigned Total(HouseClass const * house);
	int Average_APM(HouseClass const * house);					// Total over the game minutes played, rounded down; 0 at frame 0.
	int Minute_Count(HouseClass const * house);					// Game minutes so far, the one still filling included; 0 for a house that never gave a command.
	unsigned In_Minute(HouseClass const * house, int minute);	// Commands in game minute `minute` (0-based); 0 outside.
}
