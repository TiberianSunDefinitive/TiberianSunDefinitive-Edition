/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class HouseClass;
struct IStream;

// The cheats of the options screen, as bits of OptionsClass::CheatFlags and of the CHEATS event.
enum CheatType {
	CHEAT_GOD_MODE = 1 << 0,			// The house's units and buildings take no damage.
	CHEAT_MONEYBAGS = 1 << 1,			// Spending never fails and the balance does not fall.
	CHEAT_SOCIAL_ENGINEERING = 1 << 2,	// Both sides' trees, tech level 10, no prerequisites.
	CHEAT_MANIFEST_DESTINY = 1 << 3,	// Super weapons recharge at once.
	CHEAT_SEE_EVERYTHING = 1 << 4,		// No shroud.

	CHEAT_ALL = (1 << 5) - 1
};

/*
 * Cheats for skirmish and the campaign (docs: modernization/docs/cheats.md). The state the
 * simulation reads is match state: it starts empty with every scenario, changes only through
 * the CHEATS event (so recordings replay it), is saved in a stream of its own, and is never set
 * in a network, spawner-launched or observed session. A match in which any cheat was ever on is
 * unrated for the rest of its life, saves and loads included.
 */
namespace Cheats
{
	int const OPEN_TECH_LEVEL = 10;			// Social Engineering's tech level: the highest the rules use.
	int const MONEYBAGS_CREDITS = 1000000;	// What Moneybags reports as available when the balance is lower.

	// True in skirmish and the campaign played on this machine alone.
	bool Session_Allows(void);

	// Why the options screen cannot offer the cheats in this session, or NULL when it can.
	char const * Session_Refusal(void);

	// Forgets the match's cheats. Called when the scenario is cleared, before a new game or a load.
	void Reset(void);

	// Interface side, called every game frame: on a new match's first frame, sends the options
	// screen's cheats as a CHEATS event; later frames and loaded saves send nothing. Never during
	// playback or where the session forbids cheats.
	void Request_From_Options(void);

	// The CHEATS event, on its frame.
	void Execute(HouseClass * house, int flags);

	// Is the cheat on for this house? Only ever true for the house that turned it on.
	bool Is_On(HouseClass const * house, int cheat);

	// Was any cheat on at any moment of this match?
	bool Match_Unrated(void);

	// Folded into the game CRC once a cheat has been used.
	int CRC(void);

	// Lifts the shroud again after a trigger changes the playable area.
	void Map_Resized(void);

	// The cheats' own stream in a saved game. Loading NULL (a save without the stream) leaves none.
	bool Save(IStream * stream);
	bool Load(IStream * stream);

	// Does this saved game carry the unrated flag? Reads only the save's cheats stream.
	bool Save_Is_Unrated(IStream * stream);
}
