/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * The "new" or "classic" value of a computer seat (HouseClass::AISeat), free of engine types so that
 * tests/aiseat runs it alone. A classic house decides exactly as release 26.12.13 did; every part of the
 * computer-player overhaul (modernization/docs/_triage/plan-ai-overhaul-v2.md) runs only for new houses.
 */
namespace AISeat
{
	constexpr int CLASSIC = 0;
	constexpr int NEW = 1;

	// A harness force from SPAWN.INI [Benchmark]: none, or one of the two values.
	constexpr int FORCE_NONE = -1;

	/// The value a computer house is made with, or takes when it takes over a departed player. Campaign houses
	/// and every house when the Definitive rules are off are classic; a harness force decides the rest.
	constexpr int Initial(bool definitive, bool campaign, int forced)
	{
		if (campaign || !definitive) {
			return(CLASSIC);
		}
		if (forced == CLASSIC || forced == NEW) {
			return(forced);
		}
		return(NEW);
	}

	/// The seat a house takes when it loads from a save made before the seat was saved (stamp 0x000248). A computer
	/// is what it would be if it were made now: plan stage 1, "old saves load with an empty search, which starts at
	/// the next pass". Players, observers, passive houses and the horde are not computers here and stay classic.
	constexpr int Old_Save_Seat(bool definitive, bool campaign, bool computer)
	{
		return(computer ? Initial(definitive, campaign, FORCE_NONE) : CLASSIC);
	}

	/// Is a house's saved memory put back on a load outside the campaign? Only for a new house: a classic house starts a
	/// load with no memory, as release 26.12.13 did.
	constexpr bool Restores_Memory(int seat)
	{
		return(seat == NEW);
	}

	/// Is one record of that memory (aimemory.h) put back for a house? In a campaign mission, where every seat is classic,
	/// the ones that hold what a computer has seen; elsewhere all of a new house, and a player's own.
	constexpr bool Restores_Record(int seat, bool human, bool campaign, bool of_humans, bool of_campaign)
	{
		return(campaign ? of_campaign && !human : Restores_Memory(seat) || (of_humans && human));
	}

	/// What the two queries are asked about one house.
	struct Facts
	{
		bool Definitive;	// AIFix::Active()
		int Seat;			// the house's AISeat
		bool Human;			// controlled by a player now
		bool Campaign;		// Session.Type == GAME_NORMAL
		bool Horde;			// the Horde Defence horde itself
		bool SoleSurvivor;
		bool DiscArena;
		bool OrbitalDrop;
		bool HordeMode;		// a Horde Defence match (every house of it, not only the horde)
	};

	inline bool Is_New_Computer(Facts const & facts)
	{
		return(facts.Definitive && facts.Seat == NEW && !facts.Human && !facts.Campaign && !facts.Horde);
	}

	/// Does the search of stage 1a run for the house? featured is its rules key (AINewSearch=).
	inline bool Search_Runs(Facts const & facts, bool featured)
	{
		// Horde Defence: no house of the mode searches; there is no enemy base to find (wave 2400 readings).
		return(featured && Is_New_Computer(facts) && !facts.SoleSurvivor && !facts.DiscArena && !facts.OrbitalDrop && !facts.HordeMode);
	}

	/// Does the defence of stage 2 run for the house? featured is its rules key (AINewDefence=). The computer
	/// allies of Horde Defence have it; the horde does not.
	inline bool Defence_Runs(Facts const & facts, bool featured)
	{
		return(featured && Is_New_Computer(facts));
	}

	/// Do the bigger and sooner attacks of stage 3 run for the house? featured is its rules key (AINewAttack=). Off where
	/// the search is off: the modes with no enemy base to attack.
	inline bool Attack_Runs(Facts const & facts, bool featured)
	{
		return(featured && Is_New_Computer(facts) && !facts.SoleSurvivor && !facts.DiscArena && !facts.OrbitalDrop && !facts.HordeMode);
	}

	/// Is the house a computer that defends in a Horde Defence match (co-op or versus)? Classic and new seats alike; the
	/// horde's own house is none.
	inline bool Horde_Defender(Facts const & facts)
	{
		return(facts.Definitive && facts.HordeMode && !facts.Human && !facts.Campaign && !facts.Horde);
	}

	inline char const * Name(int seat)
	{
		return(seat == NEW ? "new" : "classic");
	}

	/// Reads a harness force: "new", "classic" or anything else for none. Case does not matter.
	inline int Parse_Force(char const * text)
	{
		if (text == nullptr) {
			return(FORCE_NONE);
		}
		auto same = [](char const * a, char const * b) {
			for (; *a != '\0' && *b != '\0'; a++, b++) {
				char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a - 'A' + 'a') : *a;
				if (ca != *b) {
					return(false);
				}
			}
			return(*a == '\0' && *b == '\0');
		};
		if (same(text, "new")) {
			return(NEW);
		}
		if (same(text, "classic")) {
			return(CLASSIC);
		}
		return(FORCE_NONE);
	}
}
