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
class SaveStreamClass;

// What the HUD shows of a Musical Chairs match. Display only.
struct MusicalChairsStatusType
{
	int Left;				// Players still holding a living house, computers included.
	int Swaps;				// Swaps so far.
	int Received;			// HeapID of the house whose holdings the local player took at the last swap, or -1.
};

/*
 * Musical Chairs (prototype), deathmatch variant: at random moments, with no warning, every
 * player still in takes over another player's base, army, walls and credits. Whoever holds a
 * house when it is destroyed is out; the last player standing wins. Players keep their house,
 * colour and network identity: the holdings change owner, not the players. Every function tests
 * the mode, so a match of any other mode, and the campaign, runs as before.
 */
namespace MusicalChairs
{
	/// A skirmish or network match of the mode.
	bool Is_Active(void);

	/// True only while a swap hands holdings over. TechnoClass::Captured and BuildingClass::Captured
	/// then skip what belongs to a capture (kill records, voices, achievements, capture pay).
	bool Is_Swapping(void);

	/// Seeds the mode's random stream and draws the first swap. Call once a match's houses are
	/// placed, after GameModes::Reset.
	void Start_Match(void);

	/// Clears the match state. GameModes::Reset calls it.
	void Reset(void);

	/// Runs the mode for one game frame. GameModes::AI calls it, before the houses' AI.
	void AI(void);

	/// A value of the match state for the game's sync check.
	unsigned CRC(void);

	/// Saves and loads the match state (save format 0x00022E; an older save loads without it).
	void Serialize(SaveStreamClass & stream);

	/// What the tracker shows; false outside a started match of the mode.
	bool Status(HouseClass const * house, MusicalChairsStatusType & status);
}
