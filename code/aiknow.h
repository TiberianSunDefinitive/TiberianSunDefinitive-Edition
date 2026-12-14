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
#include "aisight.h"

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

/*
 * Stage 5 of the computer-player overhaul, "knowing only what it found": the record of one "new" computer house
 * (aiknowctl.h owns the hooks), free of engine types so that tests/aiknow runs it alone. Whole numbers only.
 */
namespace AIKnow
{
	constexpr int SLOTS = 16;	// house heap ids tracked, as AIVision::HOUSE_SLOTS

	// The values of stage 5, read from [AI] (RulesClass::Know). Guesses with the plan's first values; no INI file sets one.
	struct Values
	{
		bool Know = true;			// AINewKnow=: the whole stage.
		bool Owned = true;			// AIKnowOwned=: "enemy owns at least N" triggers count what it saw the enemy own.
		bool PowerMoney = true;		// AIKnowPowerMoney=: power and money triggers read what it saw (decision 3 (c)).
		bool Shot = true;			// AIKnowShot=: a shot reveals the place it came from, not the shooter wherever it goes.
		bool LastSeen = true;		// AIKnowLastSeen=: the Ion Cannon and team targets aim at the place a unit was last seen.
		bool Danger = true;			// AIKnowDanger=: missile targets and a beaten team's regroup read the danger it saw.
		bool Limpet = true;			// AIKnowLimpet=: limpet drones aim at the middle of the enemy structures found.
		int SeenNow = 12;			// AIKnowSeenNow=: frames since its last look within which a unit counts as in sight now.
		int PlaceFrames = 450;		// AIKnowPlaceFrames=: frames a unit's last-seen place is kept (as long as it stays known).
		int ArriveCells = 3;		// AIKnowArriveCells=: cells from a last-seen place at which a team counts as there.
		int ShotFrames = 450;		// AIKnowShotFrames=: frames the place a shot came from stays known.
		int ShotCells = 3;			// AIKnowShotCells=: cells a shooter may move from where it fired and stay known.
		int DangerCells = 8;		// AIKnowDangerCells=: cells within which a sighting adds to the danger of a place.
		int DangerFrames = 2700;	// AIKnowDangerFrames=: frames over which a unit sighting's danger fades to nothing.
		int DarkFrames = 900;		// AIKnowDarkFrames=: frames a powered structure seen dark keeps the enemy's power red.
		int PlantFrames = 2700;		// AIKnowPlantFrames=: frames a power plant seen destroyed keeps the enemy's power yellow.
		int SeenDying = 45;			// AIKnowSeenDying=: frames since its last look within which a structure's end counts as seen.
		int MoneyPerBail = 25;		// AIKnowMoneyPerBail=: credits counted per bail of storage (Storage=) seen.
		AISight::Values Sight;		// AISightMax=, AISightMergeCells=, AISightMergeFrames=
	};

	// What the house saw an enemy own: one entry per object, sorted by object id. An entry leaves when the object is
	// deleted, so a count is never more than the enemy really owns.
	struct Owned
	{
		int Object = -1;	// AbstractClass::ID
		int Owner = -1;		// house heap id
		int Type = -1;		// AISight::Type_Key
		int Storage = 0;	// the type's Storage= (structures), for the money estimate

		bool operator==(Owned const & other) const = default;
	};

	struct Record
	{
		AISight::List Sightings;				// record SGHT
		AISight::Places Seen;					// record KNOW: where enemy units were last in sight
		AISight::Places Fired;					// where shooters fired on it from
		std::vector<Owned> Seen_Owned;			// what it saw each enemy own
		int DarkAt[SLOTS];						// frame an enemy's powered structure was last seen dark, -1 never
		int PlantLostAt[SLOTS];					// frame an enemy's power plant was last seen destroyed, -1 never

		Record(void) { Clear_Evidence(); }

		void Clear_Evidence(void)
		{
			for (int slot = 0; slot < SLOTS; slot++) {
				DarkAt[slot] = -1;
				PlantLostAt[slot] = -1;
			}
		}

		bool operator==(Record const & other) const
		{
			return(Sightings == other.Sightings && Seen == other.Seen && Fired == other.Fired && Seen_Owned == other.Seen_Owned
				&& std::equal(DarkAt, DarkAt + SLOTS, other.DarkAt) && std::equal(PlantLostAt, PlantLostAt + SLOTS, other.PlantLostAt));
		}
	};

	/// Puts an object in the record of what it saw, or updates its owner and type. True if anything changed.
	inline bool Note_Owned(std::vector<Owned> & owned, Owned const & entry)
	{
		auto const at = std::lower_bound(owned.begin(), owned.end(), entry.Object, [](Owned const & item, int id) { return(item.Object < id); });
		if (at != owned.end() && at->Object == entry.Object) {
			if (*at == entry) {
				return(false);
			}
			*at = entry;
			return(true);
		}
		owned.insert(at, entry);
		return(true);
	}

	inline bool Forget_Owned(std::vector<Owned> & owned, int object)
	{
		auto const at = std::lower_bound(owned.begin(), owned.end(), object, [](Owned const & item, int id) { return(item.Object < id); });
		if (at == owned.end() || at->Object != object) {
			return(false);
		}
		owned.erase(at);
		return(true);
	}

	/// How many objects of the type it has seen the owner own (and still standing).
	inline int Count_Owned(std::vector<Owned> const & owned, int owner, int type)
	{
		int count = 0;
		for (Owned const & item : owned) {
			if (item.Owner == owner && item.Type == type) {
				count++;
			}
		}
		return(count);
	}

	/// The money it may assume the owner holds: what the storage it has seen the owner own can hold.
	inline int Money_Seen(std::vector<Owned> const & owned, int owner, int per_bail)
	{
		int64_t sum = 0;
		for (Owned const & item : owned) {
			if (item.Owner == owner && item.Storage > 0) {
				sum += (int64_t)item.Storage * per_bail;
			}
		}
		return(sum > 0x7FFFFFFF ? 0x7FFFFFFF : (int)sum);
	}

	/// The AI trigger comparisons (aitrig.h ConditionEnum: 0 <, 1 <=, 2 ==, 3 >=, 4 >, 5 !=); false for any other.
	constexpr bool Compare(int condition, int value, int number)
	{
		switch (condition) {
			case 0: return(value < number);
			case 1: return(value <= number);
			case 2: return(value == number);
			case 3: return(value >= number);
			case 4: return(value > number);
			case 5: return(value != number);
			default: return(false);
		}
	}

	/// Power red: a powered structure of the enemy was seen dark lately.
	inline bool Power_Red(Record const & record, int enemy, int now, Values const & values)
	{
		return(enemy >= 0 && enemy < SLOTS && record.DarkAt[enemy] >= 0 && now - record.DarkAt[enemy] <= values.DarkFrames);
	}

	/// Power yellow: red, or a power plant of the enemy seen destroyed lately.
	inline bool Power_Yellow(Record const & record, int enemy, int now, Values const & values)
	{
		return(Power_Red(record, enemy, now, values)
			|| (enemy >= 0 && enemy < SLOTS && record.PlantLostAt[enemy] >= 0 && now - record.PlantLostAt[enemy] <= values.PlantFrames));
	}

	/*
	 * The KNOW record body (the sightings list is its own record, SGHT): the two place lists, the owned entries, then
	 * the evidence frames as (slot, frame) pairs for the slots that have one.
	 */
	inline void Write(Record const & record, AIBlock::Writer & out)
	{
		AISight::Write(record.Seen, out);
		AISight::Write(record.Fired, out);
		out.Put((uint32_t)record.Seen_Owned.size());
		for (Owned const & item : record.Seen_Owned) {
			out.Put_Int(item.Object);
			out.Put_Int(item.Owner);
			out.Put_Int(item.Type);
			out.Put_Int(item.Storage);
		}
		std::vector<std::pair<int, int>> dark;
		std::vector<std::pair<int, int>> plants;
		for (int slot = 0; slot < SLOTS; slot++) {
			if (record.DarkAt[slot] >= 0) {
				dark.emplace_back(slot, record.DarkAt[slot]);
			}
			if (record.PlantLostAt[slot] >= 0) {
				plants.emplace_back(slot, record.PlantLostAt[slot]);
			}
		}
		AIBlock::Put_Pairs(out, dark);
		AIBlock::Put_Pairs(out, plants);
	}

	/// Reads what Write wrote into a record whose sightings list is kept. False if the body ends early.
	inline bool Read(Record & record, AIBlock::Reader & in)
	{
		record.Seen.clear();
		record.Fired.clear();
		record.Seen_Owned.clear();
		record.Clear_Evidence();
		if (!AISight::Read(record.Seen, in) || !AISight::Read(record.Fired, in)) {
			return(false);
		}
		uint32_t count = 0;
		if (!in.Get(count)) {
			return(false);
		}
		for (uint32_t index = 0; index < count; index++) {
			Owned item;
			if (!in.Get_Int(item.Object) || !in.Get_Int(item.Owner) || !in.Get_Int(item.Type) || !in.Get_Int(item.Storage)) {
				return(false);
			}
			Note_Owned(record.Seen_Owned, item);
		}
		std::vector<std::pair<int, int>> pairs;
		bool ok = AIBlock::Get_Pairs(in, pairs);
		for (auto const & [slot, frame] : pairs) {
			if (slot >= 0 && slot < SLOTS) {
				record.DarkAt[slot] = frame;
			}
		}
		ok = ok && AIBlock::Get_Pairs(in, pairs);
		for (auto const & [slot, frame] : pairs) {
			if (ok && slot >= 0 && slot < SLOTS) {
				record.PlantLostAt[slot] = frame;
			}
		}
		return(ok);
	}

	/// The KNOW record's digest; 0 when it is empty.
	inline uint32_t Digest(Record const & record)
	{
		uint32_t digest = AIBlock::Mix(AISight::Digest(record.Seen), AISight::Digest(record.Fired));
		bool any = !record.Seen.empty() || !record.Fired.empty() || !record.Seen_Owned.empty();
		for (Owned const & item : record.Seen_Owned) {
			digest = AIBlock::Mix(digest, (uint32_t)item.Object);
			digest = AIBlock::Mix(digest, (uint32_t)item.Owner);
			digest = AIBlock::Mix(digest, (uint32_t)item.Type);
			digest = AIBlock::Mix(digest, (uint32_t)item.Storage);
		}
		for (int slot = 0; slot < SLOTS; slot++) {
			if (record.DarkAt[slot] >= 0 || record.PlantLostAt[slot] >= 0) {
				any = true;
				digest = AIBlock::Mix(digest, (uint32_t)slot);
				digest = AIBlock::Mix(digest, (uint32_t)record.DarkAt[slot]);
				digest = AIBlock::Mix(digest, (uint32_t)record.PlantLostAt[slot]);
			}
		}
		return(!any ? 0 : (digest == 0 ? 1 : digest));
	}
}
