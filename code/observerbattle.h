/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <climits>
#include <string>


namespace ObserverBattle
{
	constexpr int MERGE_SECONDS = 5;
	constexpr int MERGE_CELLS = 6;
	constexpr int RECENT_SECONDS = 30;

	// Higher ranks keep the most significant casualty named as the fight develops.
	enum class Target { UNIT, STRUCTURE, HARVESTER, KEY_STRUCTURE };

	struct Hit
	{
		int Attacker;
		int Victim;
		int Tick;
		int X;
		int Y;
		Target Kind;
		bool Destroyed;
		int Cost;
		char const * Name;
	};

	struct Loss
	{
		int Count = 0;
		int Credits = 0;
		int Harvesters = 0;
		int Structures = 0;
		std::string Name;
		Target NamedKind = Target::UNIT;

		void Record(Hit const & hit)
		{
			++Count;
			Credits += std::clamp(hit.Cost, 0, INT_MAX - Credits);
			if (hit.Kind == Target::HARVESTER) ++Harvesters;
			if (hit.Kind == Target::STRUCTURE || hit.Kind == Target::KEY_STRUCTURE) ++Structures;
			if (hit.Kind >= NamedKind && hit.Name != nullptr && *hit.Name != '\0') {
				Name = hit.Name;
				NamedKind = hit.Kind;
			}
		}
	};

	struct Battle
	{
		int First = -1;
		int Second = -1;
		int Tick = 0;
		int X = 0;
		int Y = 0;
		Loss Left;
		Loss Right;
		int Hits = 0;
		bool Raid = false;
		bool Assault = false;
		bool KeyTarget = false;

		bool Includes(int slot) const
		{
			return(slot >= 0 && (slot == First || slot == Second));
		}

		bool Can_Merge(Hit const & hit, int ticks_per_second) const
		{
			if (hit.Attacker == hit.Victim || !Includes(hit.Attacker) || !Includes(hit.Victim)) return false;
			if (hit.Tick < Tick || hit.Tick - Tick > MERGE_SECONDS * ticks_per_second) return false;
			int const dx = hit.X - X;
			int const dy = hit.Y - Y;
			return(dx * dx + dy * dy <= MERGE_CELLS * MERGE_CELLS);
		}

		// Return fire keeps the original sides in place, even after the attacker starts taking losses.
		void Add(Hit const & hit)
		{
			if (hit.Attacker < 0 || hit.Victim < 0 || hit.Attacker == hit.Victim) return;
			if (First < 0) {
				First = hit.Attacker;
				Second = hit.Victim;
			}
			if (!Includes(hit.Attacker) || !Includes(hit.Victim)) return;
			Tick = hit.Tick;
			X = hit.X;
			Y = hit.Y;
			++Hits;
			if (hit.Kind == Target::HARVESTER) Raid = true;
			if (hit.Kind == Target::KEY_STRUCTURE) KeyTarget = true;
			if (hit.Kind == Target::STRUCTURE || KeyTarget) Assault = true;
			if (hit.Destroyed) {
				(hit.Victim == First ? Left : Right).Record(hit);
			}
		}

		char const * Label() const
		{
			if (Assault) return "BASE ASSAULT";
			if (Raid) return "HARVESTER RAID";
			return(Hits >= 6 || Left.Count + Right.Count >= 2 ? "BATTLE" : "SKIRMISH");
		}

		int Priority(int now, int ticks_per_second) const
		{
			if (First < 0 || now < Tick || ticks_per_second <= 0) return 0;
			int const age = now - Tick;
			int const remaining = RECENT_SECONDS * ticks_per_second - age;
			if (remaining <= 0) return 0;
			int const value = std::min(60, Left.Credits / 100 + Right.Credits / 100);
			int const stakes = KeyTarget ? 40 : Raid ? 25 : Assault ? 15 : 0;
			int const activity = std::min(10, Hits) + std::min(10, Left.Count + Right.Count);
			// Prefer ongoing combat to even a costly exchange once the field has gone quiet.
			int const live = age <= MERGE_SECONDS * ticks_per_second ? 120 : 0;
			return((activity + value + stakes + live) * remaining);
		}
	};
}
