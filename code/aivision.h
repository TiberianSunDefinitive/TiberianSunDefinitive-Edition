/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "always.h"

class TechnoClass;
class FootClass;
class HouseClass;
class Cell;

/// <summary>
/// Shroud logic for computer controlled houses.
/// An AI house no longer knows where enemy objects are just because they exist. It knows
/// an enemy object when one of its own (or an ally's) objects has it within sight, when
/// the enemy attacked it, or when a structure was seen before. Units are remembered for a
/// while after they leave sight. Buildings are remembered for the rest of the match.
/// Stealthed objects are never seen unless a sensor, detector or ally covers them.
/// A hunter with nothing known to attack scouts the least recently seen ground instead.
/// The state is derived from the simulation (same on every client). It is saved in the computer
/// houses' memory block (aimemory.h) and folded into the frame check through AIMemory::Digest.
/// </summary>
namespace AIVision
{
	/// Number of houses tracked. A house past this count is never restricted.
	constexpr int HOUSE_SLOTS = 16;

	/// Frames a unit stays known after it was last seen.
	constexpr int UNIT_MEMORY_FRAMES = 450;

	/// Is the restriction in force at all? False while the scenario loads and in debug maps.
	bool Active(void);

	/// Is this house subject to the restriction? Human controlled houses are not.
	bool Governs(HouseClass const * house);

	/// Updates what the house sees. Called from the house AI every frame, throttled inside.
	void Update(HouseClass * house);

	/// Does `by` know about `object` right now? Always true for a house that is not governed.
	bool Is_Known(TechnoClass const * object, HouseClass const * by);

	/// The attacker is revealed to the house that was hit.
	void Note_Attacker(TechnoClass const * attacker, HouseClass const * victim);

	/// Picks ground for an idle hunter to scout. False if there is nothing worth going to.
	bool Pick_Scout_Cell(FootClass const * scout, Cell & result, bool (*avoid)(HouseClass const * house, Cell const & cell) = NULL);

	/// How many enemy start positions the house has never seen. Read only; the decision log uses it.
	int Unseen_Enemy_Starts(HouseClass const * house);

	/// Clears the sector memory and every object's marks (new scenario).
	void Reset(void);

	/*
	 * The memory kept here, for the save block and the digest (aimemory.h). slot is a house's HeapID; frames are
	 * full frame numbers, -1 for never. Restoring is for a load only.
	 */
	int Sector_Count(void);
	int Sectors_Across(void);				// sectors in one row of the table; a sector's number is row * across + column
	int Sector_At(int cellx, int celly);		// the sector of a cell, -1 off the grid
	int Sector_Size(void);					// cells across one sector
	int Sector_Seen(int slot, int sector);
	int Sector_Sent(int slot, int sector);
	void Restore_Sector(int slot, int sector, int seen_frame, int sent_frame);
	int Mark_Frame(TechnoClass const * object, int slot);
	bool Mark_Ever_Seen(TechnoClass const * object, int slot);
	void Restore_Mark(TechnoClass * object, int slot, int frame);
	void Restore_Ever_Seen(TechnoClass * object, int slot, bool seen);

	/// Running digests of one house's memory, each the XOR of AIBlock::Entry_Hash over its entries, 0 when empty.
	unsigned Digest_Seen(int slot);
	unsigned Digest_Sent(int slot);
	unsigned Digest_Marks(int slot);
	unsigned Digest_Ever_Seen(int slot);

	/// Recomputes the running digests from the memory itself, after a load restored it.
	void Rebuild_Digests(void);

	/// Takes an object that is being deleted out of the digests.
	void Forget_Object(TechnoClass const * object);
}
