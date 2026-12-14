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

#include <algorithm>
#include <cstdint>
#include <vector>

/*
 * What a "new" computer house saw (plan-ai-overhaul-v2.md, part 1b and stage 5), free of engine types so that
 * tests/aisight runs it alone. Whole numbers only; every list is kept in a fixed order.
 *
 * - The sightings list: a short list of what it saw, where, when, how strong and of what kind, with the places its
 *   scouts died and the places it was fired on from. Objects seen together in one look merge into one entry.
 *   Stages 5 and 6 read it (AIKnowControl::Sightings).
 * - The places: for each enemy object it saw lately (or that fired on it), the cell and frame it was last seen at.
 *
 * Frames are full frame numbers; cells are map cell coordinates; owners are house heap ids (-1 for none).
 */
namespace AISight
{
	enum Kind : int
	{
		KIND_NONE = 0,
		KIND_INFANTRY = 1,		// soldiers seen
		KIND_VEHICLE = 2,		// ground vehicles seen
		KIND_AIRCRAFT = 3,		// aircraft seen
		KIND_BUILDING = 4,		// structures without a weapon seen
		KIND_DEFENCE = 5,		// structures with a weapon seen
		KIND_SHOT = 6,			// where something fired on the house from, whether the house saw the shooter or not
		KIND_SCOUT_DEATH = 7,	// where one of the house's scouts died
		KIND_COUNT
	};

	constexpr unsigned Mask(int kind) { return(1u << kind); }
	constexpr unsigned MASK_UNITS = Mask(KIND_INFANTRY) | Mask(KIND_VEHICLE) | Mask(KIND_AIRCRAFT);
	constexpr unsigned MASK_STRUCTURES = Mask(KIND_BUILDING) | Mask(KIND_DEFENCE);
	// What can hurt a unit standing there: what was seen armed, and fire.
	constexpr unsigned MASK_DANGER = MASK_UNITS | Mask(KIND_DEFENCE) | Mask(KIND_SHOT);

	// A type key: the kind of object (1 soldier, 2 vehicle, 3 aircraft, 4 structure) and the type's heap id.
	constexpr int Type_Key(int object_kind, int heap_id) { return((object_kind << 16) | (heap_id & 0xFFFF)); }

	struct Sighting
	{
		int Kind = KIND_NONE;
		int Owner = -1;		// house heap id of what was seen, or of what fired (the shot shows whose it was); -1 for none (a scout death)
		int X = 0;			// cell of the latest sighting merged into the entry
		int Y = 0;
		int First = 0;		// frame of the first sighting merged into the entry
		int Frame = 0;		// frame of the latest
		int Strength = 0;	// the most risk (the types' Risk=) seen at once in the entry
		int Count = 0;		// the most objects seen at once in the entry
		int Type = -1;		// Type_Key of the strongest object of the latest look; -1 none
		int Object = -1;	// AbstractClass::ID of that object; -1 none

		bool operator==(Sighting const & other) const = default;
	};

	struct Values
	{
		int Max = 48;			// AISightMax=: entries in the list; the oldest goes when it is full.
		int MergeCells = 6;		// AISightMergeCells=: cells within which a sighting joins an entry of the same kind and owner.
		int MergeFrames = 900;	// AISightMergeFrames=: frames since an entry's latest sighting within which a new one joins it.
	};

	struct List
	{
		std::vector<Sighting> Items;	// in the order the entries were made

		bool operator==(List const & other) const = default;
	};

	inline int Cell_Distance(int ax, int ay, int bx, int by)
	{
		int const dx = ax > bx ? ax - bx : bx - ax;
		int const dy = ay > by ? ay - by : by - ay;
		// The game's own cell distance: the longer side plus half the shorter.
		return(dx > dy ? dx + dy / 2 : dy + dx / 2);
	}

	/// Adds a look to the list: it joins the newest entry of its kind and owner within MergeCells and MergeFrames
	/// (place and frame move to the look, strength and count keep the larger), else it is a new entry, and the
	/// entry with the oldest latest frame (the first such in the list) leaves when the list is full. The index of
	/// the entry it went into.
	inline int Note(List & list, Sighting const & look, Values const & values)
	{
		for (int index = (int)list.Items.size() - 1; index >= 0; index--) {
			Sighting & entry = list.Items[index];
			if (entry.Kind != look.Kind || entry.Owner != look.Owner || look.Frame - entry.Frame > values.MergeFrames
				|| Cell_Distance(entry.X, entry.Y, look.X, look.Y) > values.MergeCells) {
				continue;
			}
			entry.X = look.X;
			entry.Y = look.Y;
			entry.Frame = std::max(entry.Frame, look.Frame);
			if (look.Strength >= entry.Strength) {
				entry.Type = look.Type;
				entry.Object = look.Object;
			}
			entry.Strength = std::max(entry.Strength, look.Strength);
			entry.Count = std::max(entry.Count, look.Count);
			return(index);
		}
		int const max = std::max(1, values.Max);
		while ((int)list.Items.size() >= max) {
			size_t oldest = 0;
			for (size_t index = 1; index < list.Items.size(); index++) {
				if (list.Items[index].Frame < list.Items[oldest].Frame) {
					oldest = index;
				}
			}
			list.Items.erase(list.Items.begin() + (std::ptrdiff_t)oldest);
		}
		Sighting entry = look;
		entry.First = look.Frame;
		list.Items.push_back(entry);
		return((int)list.Items.size() - 1);
	}

	/// The newest entry of the kinds in mask seen at or after since, or nullptr.
	inline Sighting const * Newest(List const & list, unsigned mask, int since)
	{
		Sighting const * best = nullptr;
		for (Sighting const & entry : list.Items) {
			if ((mask & Mask(entry.Kind)) != 0 && entry.Frame >= since && (best == nullptr || entry.Frame > best->Frame)) {
				best = &entry;
			}
		}
		return(best);
	}

	/// The danger of the entries of the kinds in mask within cells of a place: each entry's strength, fading in
	/// whole steps to nothing over frames since it was last seen.
	inline int Danger_Near(List const & list, unsigned mask, int x, int y, int cells, int now, int frames)
	{
		if (frames <= 0) {
			return(0);
		}
		int64_t sum = 0;
		for (Sighting const & entry : list.Items) {
			int const age = now - entry.Frame;
			if ((mask & Mask(entry.Kind)) == 0 || age < 0 || age >= frames || Cell_Distance(entry.X, entry.Y, x, y) > cells) {
				continue;
			}
			sum += (int64_t)entry.Strength * (frames - age) / frames;
		}
		return(sum > 0x7FFFFFFF ? 0x7FFFFFFF : (int)sum);
	}

	inline void Write(List const & list, AIBlock::Writer & out)
	{
		out.Put((uint32_t)list.Items.size());
		for (Sighting const & entry : list.Items) {
			out.Put_Int(entry.Kind);
			out.Put_Int(entry.Owner);
			out.Put_Int(entry.X);
			out.Put_Int(entry.Y);
			out.Put_Int(entry.First);
			out.Put_Int(entry.Frame);
			out.Put_Int(entry.Strength);
			out.Put_Int(entry.Count);
			out.Put_Int(entry.Type);
			out.Put_Int(entry.Object);
		}
	}

	/// Reads what Write wrote. False, with the entries read whole so far, if the body ends early.
	inline bool Read(List & list, AIBlock::Reader & in)
	{
		list.Items.clear();
		uint32_t count = 0;
		if (!in.Get(count)) {
			return(false);
		}
		for (uint32_t index = 0; index < count; index++) {
			Sighting entry;
			if (!in.Get_Int(entry.Kind) || !in.Get_Int(entry.Owner) || !in.Get_Int(entry.X) || !in.Get_Int(entry.Y)
				|| !in.Get_Int(entry.First) || !in.Get_Int(entry.Frame) || !in.Get_Int(entry.Strength) || !in.Get_Int(entry.Count)
				|| !in.Get_Int(entry.Type) || !in.Get_Int(entry.Object)) {
				return(false);
			}
			list.Items.push_back(entry);
		}
		return(true);
	}

	/// 0 for an empty list; the order of the entries counts.
	inline uint32_t Digest(List const & list)
	{
		uint32_t digest = 0;
		for (Sighting const & entry : list.Items) {
			digest = AIBlock::Mix(digest, (uint32_t)entry.Kind);
			digest = AIBlock::Mix(digest, (uint32_t)entry.Owner);
			digest = AIBlock::Mix(digest, (uint32_t)entry.X);
			digest = AIBlock::Mix(digest, (uint32_t)entry.Y);
			digest = AIBlock::Mix(digest, (uint32_t)entry.First);
			digest = AIBlock::Mix(digest, (uint32_t)entry.Frame);
			digest = AIBlock::Mix(digest, (uint32_t)entry.Strength);
			digest = AIBlock::Mix(digest, (uint32_t)entry.Count);
			digest = AIBlock::Mix(digest, (uint32_t)entry.Type);
			digest = AIBlock::Mix(digest, (uint32_t)entry.Object);
		}
		return(list.Items.empty() ? 0 : (digest == 0 ? 1 : digest));
	}

	/*
	 * The places: one per object, sorted by object id. Seen marks where an object was last in sight; Fired marks where
	 * it last fired on the house from (stage 5, decision 3: "one sighting where it fired").
	 */
	struct Place
	{
		int Object = -1;	// AbstractClass::ID
		int Owner = -1;
		int X = 0;
		int Y = 0;
		int Frame = 0;

		bool operator==(Place const & other) const = default;
	};

	using Places = std::vector<Place>;

	inline Place const * Find(Places const & places, int object)
	{
		auto const at = std::lower_bound(places.begin(), places.end(), object, [](Place const & place, int id) { return(place.Object < id); });
		return(at != places.end() && at->Object == object ? &*at : nullptr);
	}

	/// Puts the object's place in, or moves it. True if anything changed.
	inline bool Set(Places & places, Place const & place)
	{
		auto const at = std::lower_bound(places.begin(), places.end(), place.Object, [](Place const & entry, int id) { return(entry.Object < id); });
		if (at != places.end() && at->Object == place.Object) {
			if (*at == place) {
				return(false);
			}
			*at = place;
			return(true);
		}
		places.insert(at, place);
		return(true);
	}

	inline bool Remove(Places & places, int object)
	{
		auto const at = std::lower_bound(places.begin(), places.end(), object, [](Place const & entry, int id) { return(entry.Object < id); });
		if (at == places.end() || at->Object != object) {
			return(false);
		}
		places.erase(at);
		return(true);
	}

	/// Drops every place last set before oldest. The count dropped.
	inline int Expire(Places & places, int oldest)
	{
		size_t const before = places.size();
		places.erase(std::remove_if(places.begin(), places.end(), [oldest](Place const & place) { return(place.Frame < oldest); }), places.end());
		return((int)(before - places.size()));
	}

	inline void Write(Places const & places, AIBlock::Writer & out)
	{
		out.Put((uint32_t)places.size());
		for (Place const & place : places) {
			out.Put_Int(place.Object);
			out.Put_Int(place.Owner);
			out.Put_Int(place.X);
			out.Put_Int(place.Y);
			out.Put_Int(place.Frame);
		}
	}

	/// Reads what Write wrote and sorts it by object, so a damaged block still gives a list Find can search.
	inline bool Read(Places & places, AIBlock::Reader & in)
	{
		places.clear();
		uint32_t count = 0;
		if (!in.Get(count)) {
			return(false);
		}
		bool ok = true;
		for (uint32_t index = 0; index < count; index++) {
			Place place;
			if (!in.Get_Int(place.Object) || !in.Get_Int(place.Owner) || !in.Get_Int(place.X) || !in.Get_Int(place.Y) || !in.Get_Int(place.Frame)) {
				ok = false;
				break;
			}
			places.push_back(place);
		}
		std::sort(places.begin(), places.end(), [](Place const & a, Place const & b) { return(a.Object < b.Object); });
		places.erase(std::unique(places.begin(), places.end(), [](Place const & a, Place const & b) { return(a.Object == b.Object); }), places.end());
		return(ok);
	}

	inline uint32_t Digest(Places const & places)
	{
		uint32_t digest = 0;
		for (Place const & place : places) {
			digest = AIBlock::Mix(digest, (uint32_t)place.Object);
			digest = AIBlock::Mix(digest, (uint32_t)place.Owner);
			digest = AIBlock::Mix(digest, (uint32_t)place.X);
			digest = AIBlock::Mix(digest, (uint32_t)place.Y);
			digest = AIBlock::Mix(digest, (uint32_t)place.Frame);
		}
		return(places.empty() ? 0 : (digest == 0 ? 1 : digest));
	}

	/// Where an object was last seen: of its Seen place and its Fired place (a shot is one sighting where it fired,
	/// decision 3), the one with the later frame; the Seen place on a tie; nullptr when it has neither.
	inline Place const * Latest(Place const * seen, Place const * fired)
	{
		if (seen == nullptr) {
			return(fired);
		}
		return(fired != nullptr && fired->Frame > seen->Frame ? fired : seen);
	}

	/// Is a shooter that fired from place still known at (x, y) now? Only while it stays within cells of where it fired,
	/// for frames after the shot.
	inline bool Fired_Known(Place const & place, int x, int y, int now, int cells, int frames)
	{
		return(now - place.Frame >= 0 && now - place.Frame <= frames && Cell_Distance(place.X, place.Y, x, y) <= cells);
	}
}
