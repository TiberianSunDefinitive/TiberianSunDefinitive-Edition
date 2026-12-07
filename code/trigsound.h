/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "coord.h"
#include "voc.hh"

#include <cstddef>
#include <type_traits>
#include <vector>

class AbstractClass;
class ObjectClass;
class SaveStreamClass;


/// <summary>
/// Tracks sounds started by TAction_PLAY_SOUND_AT, attaching them to the waypoint cell's
/// building or terrain object (or leaving them at a fixed world coordinate) so that losing
/// that attachment or ending/clearing the scenario stops playback immediately.
/// </summary>
namespace TrigSound
{
	template<typename TargetPtr>
	struct EntryData
	{
		TargetPtr Target = nullptr;
		Coord Location;
		VocType Sound = VOC_NONE;
		int Handle = -1;
	};

	/// Picks the attachment target on a cell: Cell_Building() takes precedence over Cell_Terrain().
	template<typename BuildingPtr, typename TerrainPtr>
	auto Select_Target(BuildingPtr building, TerrainPtr terrain)
	{
		using CommonPtr = std::conditional_t<std::is_same_v<BuildingPtr, TerrainPtr>, BuildingPtr, ObjectClass *>;
		if (building != nullptr) {
			return(static_cast<CommonPtr>(building));
		}
		return(static_cast<CommonPtr>(terrain));
	}

	/// Pure container managing attached trigger sound handles and lifetimes.
	template<typename TargetPtr>
	class Registry
	{
		public:
			using Entry = EntryData<TargetPtr>;

			static constexpr size_t MAX_ENTRIES = 128;

			void Record(TargetPtr target, Coord const & location, VocType sound, int handle)
			{
				if (Entries.size() >= MAX_ENTRIES) {
					Entries.erase(Entries.begin());
				}
				Entries.push_back(Entry{target, location, sound, handle});
			}

			template<typename PruneFn>
			void Prune(PruneFn && should_prune)
			{
				for (size_t index = Entries.size(); index > 0; index--) {
					if (should_prune(Entries[index - 1])) {
						Entries.erase(Entries.begin() + (index - 1));
					}
				}
			}

			template<typename MatchFn, typename StopFn>
			void Detach_Matching(bool all, MatchFn && matches, StopFn && stop_handle)
			{
				if (!all) {
					return;
				}
				for (size_t index = Entries.size(); index > 0; index--) {
					Entry const & entry = Entries[index - 1];
					if (matches(entry.Target)) {
						stop_handle(entry.Handle);
						Entries.erase(Entries.begin() + (index - 1));
					}
				}
			}

			template<typename StopFn>
			void Clear_All(StopFn && stop_handle)
			{
				for (Entry const & entry : Entries) {
					stop_handle(entry.Handle);
				}
				Entries.clear();
			}

			std::vector<Entry> & Items(void) { return(Entries); }
			std::vector<Entry> const & Items(void) const { return(Entries); }
			int Count(void) const { return(static_cast<int>(Entries.size())); }

		private:
			std::vector<Entry> Entries;
	};

	void Play_At(VocType sound, Cell const & cell, Coord const & coord);
	void Detach(AbstractClass const * target, bool all);
	void Clear(void);
	void Serialize(SaveStreamClass & stream);
	int Active_Count(void);
}
