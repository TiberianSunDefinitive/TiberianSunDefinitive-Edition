/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "aiblock.h"

#include <cstdint>

class HouseClass;
class TechnoClass;
struct IStream;

/*
 * The computer houses' memory, saved as one block per house in the AIMEMORY stream of a saved game (save stamp
 * SaveStamps::AI_Memory) and folded into the frame check through Digest(). Each subject of the memory is a record
 * with a tag of its own (aiblock.h). The built-in records are the ground each house has seen (GRND), the ground it
 * sent someone to (SENT), the objects it saw lately (UNIT) and the structures it has ever seen (BLDG), all kept by
 * AIVision; a later part of the computer adds its own record with Register.
 *
 * Records hold full frame numbers and refer to objects by AbstractClass::ID, never by pointer. Only a "new" house
 * (aiseat.h) gets its memory back on a load; a classic house starts the load with none, as 26.12.13 did. In a campaign
 * mission every computer gets back what it has seen, the four built-in records. Nothing is restored from a save older
 * than the stamp.
 *
 * Every record is emptied by Reset, which Clear_Scenario calls before each match and each load (a load of any save,
 * older and campaign saves included): Reset calls the record's Clear for every house with a slot. A record whose
 * storage is outside HouseClass (a table per house slot, as AIVision keeps) must empty that slot's storage in Clear,
 * or the previous match's memory reaches the next one and its digest.
 */
namespace AIMemory
{
	struct RecordType
	{
		uint32_t Tag;	// AIBlock::Tag of four characters, unique

		// Writes the house's record body. Called for every house with a HeapID below AIVision::HOUSE_SLOTS.
		void (*Write)(HouseClass const * house, AIBlock::Writer & out);

		// Reads a body Write produced, for a load. A record a save does not carry is not read: Clear runs instead.
		void (*Read)(HouseClass * house, AIBlock::Reader & in);

		// Empties the house's record, wherever it is kept (Reset and Load call it; see above).
		void (*Clear)(HouseClass * house);

		// The house's part of the frame check: a value kept up to date as the record changes (cheap to ask every
		// frame) that is a function of the record's contents alone, 0 when it is empty.
		uint32_t (*Digest)(HouseClass const * house);

		// A record of human houses (explored.h): a load reads it for them, and it stays out of the frame check while
		// empty, so that a match without one (a campaign mission) checks as it did before.
		bool Humans = false;

		// What a computer has seen: a load brings it back in a campaign mission as well.
		bool Campaign = false;
	};

	/// Adds a record kind. Call from a static initialiser or at start-up, before any match. Records are written,
	/// read and digested in the order of their tags, whatever the order of registration; a second record with a
	/// tag already registered is refused.
	bool Register(RecordType const & record);

	/// Writes every house's block into a saved game's AIMEMORY stream.
	bool Save(IStream * stream);

	/// Reads the block back after the objects of a load are in place (after Swizzler.Resolve). The caller skips
	/// it for an older save. Every record of every house is cleared first; AISeat::Restores_Record says which are
	/// then read.
	bool Load(IStream * stream);

	/// Empties every registered record of every house with a slot. Clear_Scenario calls it while the houses of the
	/// scenario being cleared still exist.
	void Reset(void);

	/// The frame check's digest of every computer house's memory and seat value; 0 when no house has either.
	uint32_t Digest(void);

	/// The digest of the most recent frame check, for the harness's checksum line. Read only.
	uint32_t Last_Digest(void);

	/// The object with this AbstractClass::ID, for a record's Read; NULL if none. Valid only during Load.
	TechnoClass * Techno_By_ID(int id);
}
