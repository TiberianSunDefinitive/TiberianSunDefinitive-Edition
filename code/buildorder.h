/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cctype>
#include <string>
#include <vector>

/*
 * The order of the sidebar build list and the table of types the two sides share in function, free
 * of engine types so that tests/buildorder runs them alone. Both read rules data only, so every
 * machine and every replay sees the same list. Both are display: they decide which cameo sits where
 * and which cameo is shown, never what a house may build.
 */
namespace BuildOrder
{
	// Role groups, in list order. A tab only ever holds groups of one kind.
	enum GroupType : int
	{
		GROUP_INFANTRY,

		GROUP_SUPPORT,			// Harvesters, construction vehicles, transports, repair and sensor vehicles.
		GROUP_SCOUT,
		GROUP_MAIN_BATTLE,
		GROUP_ARTILLERY,
		GROUP_SPECIAL,			// Commandos, drones, unarmed combat types and anything unclassified.
		GROUP_AIRCRAFT,
		GROUP_NAVAL,

		GROUP_POWER,
		GROUP_PRODUCTION,
		GROUP_ECONOMY,
		GROUP_TECH,
		GROUP_BASE_SUPPORT,

		GROUP_WALL,				// Defence tab: walls, gates, fences.
		GROUP_DEFENCE,
		GROUP_DEFENCE_SUPPORT,	// Sensors and cloaking.
		GROUP_SUPERWEAPON,

		GROUP_COUNT
	};

	// The rules Category= values the unit roles read.
	enum CategoryKind : int
	{
		CAT_NONE,
		CAT_SOLDIER,
		CAT_VIP,
		CAT_RECON,
		CAT_COMBAT,			// AFV, IFV.
		CAT_ARTILLERY,		// LRFS.
		CAT_SUPPORT,
		CAT_TRANSPORT,
		CAT_AIR,			// AirPower, AirLift.
		CAT_CIVILIAN,
	};

	struct UnitTraits
	{
		bool IsInfantry = false;
		bool IsAircraft = false;
		bool IsNaval = false;			// Moves on water only.
		bool IsHarvester = false;
		bool IsBaseUnit = false;		// Deploys into a Construction Yard.
		bool IsArmed = false;
		CategoryKind Category = CAT_NONE;
	};

	struct BuildingTraits
	{
		bool IsDefenceTab = false;
		bool IsWall = false;			// Wall, gate, laser or firestorm fence piece.
		bool IsSuperweapon = false;
		bool IsDefenceSupport = false;	// Sensor array, stealth generator.
		bool IsProduction = false;		// Builds something: yard, barracks, war factory, helipad.
		bool IsPowerPlant = false;		// Adds power and builds nothing.
		bool IsEconomy = false;			// Refines or stores Tiberium.
		bool IsTech = false;			// Radar or tech prerequisite.
	};


	inline GroupType Unit_Group(UnitTraits const & t)
	{
		if (t.IsInfantry) return(GROUP_INFANTRY);
		if (t.IsNaval) return(GROUP_NAVAL);
		if (t.IsAircraft || t.Category == CAT_AIR) return(GROUP_AIRCRAFT);
		if (t.IsHarvester || t.IsBaseUnit) return(GROUP_SUPPORT);
		switch (t.Category) {
			case CAT_SUPPORT:
			case CAT_TRANSPORT:
				return(GROUP_SUPPORT);
			case CAT_RECON:
				return(t.IsArmed ? GROUP_SCOUT : GROUP_SPECIAL);
			case CAT_COMBAT:
				return(t.IsArmed ? GROUP_MAIN_BATTLE : GROUP_SPECIAL);
			case CAT_ARTILLERY:
				return(GROUP_ARTILLERY);
			default:
				return(GROUP_SPECIAL);
		}
	}


	inline GroupType Building_Group(BuildingTraits const & t)
	{
		if (t.IsDefenceTab) {
			if (t.IsSuperweapon) return(GROUP_SUPERWEAPON);
			if (t.IsWall) return(GROUP_WALL);
			if (t.IsDefenceSupport) return(GROUP_DEFENCE_SUPPORT);
			return(GROUP_DEFENCE);
		}
		if (t.IsProduction) return(GROUP_PRODUCTION);
		if (t.IsPowerPlant) return(GROUP_POWER);
		if (t.IsEconomy) return(GROUP_ECONOMY);
		if (t.IsTech) return(GROUP_TECH);
		return(GROUP_BASE_SUPPORT);
	}


	// Reads a group override name from the rules (SidebarGroup table); GROUP_COUNT when unknown.
	inline GroupType Group_From_Name(char const * name)
	{
		static char const * const _names[GROUP_COUNT] = {
			"Infantry", "Support", "Scout", "MainBattle", "Artillery", "Special", "Aircraft", "Naval",
			"Power", "Production", "Economy", "Tech", "BaseSupport",
			"Wall", "Defence", "DefenceSupport", "Superweapon",
		};
		if (name == nullptr) return(GROUP_COUNT);
		for (int g = 0; g < GROUP_COUNT; g++) {
			char const * a = _names[g];
			char const * b = name;
			while (*a != '\0' && *b != '\0' && std::tolower((unsigned char)*a) == std::tolower((unsigned char)*b)) {
				a++;
				b++;
			}
			if (*a == '\0' && *b == '\0') return(GroupType(g));
		}
		return(GROUP_COUNT);
	}


	struct Key
	{
		int Group = 0;
		int TechLevel = 0;
		int Cost = 0;
		int Kind = 0;		// The type's list (RTTI): units before aircraft when the rest ties.
		int Index = 0;		// Position in the rules type list.
		bool HasExplicitSortOrder = false;
		int ExplicitSortOrder = 0;
	};


	// Explicit CameoSortOrder first, then role group, tech level, cost, kind, and rules order.
	inline bool Less(Key const & a, Key const & b)
	{
		if (a.HasExplicitSortOrder != b.HasExplicitSortOrder) return(a.HasExplicitSortOrder);
		if (a.HasExplicitSortOrder && a.ExplicitSortOrder != b.ExplicitSortOrder) return(a.ExplicitSortOrder < b.ExplicitSortOrder);
		if (a.Group != b.Group) return(a.Group < b.Group);
		if (a.TechLevel != b.TechLevel) return(a.TechLevel < b.TechLevel);
		if (a.Cost != b.Cost) return(a.Cost < b.Cost);
		if (a.Kind != b.Kind) return(a.Kind < b.Kind);
		return(a.Index < b.Index);
	}


	struct SuperKey
	{
		bool HasExplicitSortOrder = false;
		int ExplicitSortOrder = 0;
		int RechargeTime = 0;
		int Index = 0;
	};


	// Explicit CameoSortOrder first, then optional recharge time, then rules order.
	inline bool Super_Less(SuperKey const & a, SuperKey const & b, bool sort_by_recharge)
	{
		if (a.HasExplicitSortOrder != b.HasExplicitSortOrder) return(a.HasExplicitSortOrder);
		if (a.HasExplicitSortOrder && a.ExplicitSortOrder != b.ExplicitSortOrder) return(a.ExplicitSortOrder < b.ExplicitSortOrder);
		if (sort_by_recharge && a.RechargeTime != b.RechargeTime) return(a.RechargeTime < b.RechargeTime);
		return(a.Index < b.Index);
	}


	/*
	 * Counterpart pairs: the first name is the GDI type, the second the Nod type that fills the same
	 * role. A house shows the member of its own side and hides the other side's member while its own
	 * is on the list. Names compare without case.
	 */
	struct Pair
	{
		std::string Gdi;
		std::string Nod;
	};


	inline bool Same_Name(std::string const & a, char const * b)
	{
		if (b == nullptr || a.size() != std::char_traits<char>::length(b)) return(false);
		for (size_t i = 0; i < a.size(); i++) {
			if (std::tolower((unsigned char)a[i]) != std::tolower((unsigned char)b[i])) return(false);
		}
		return(true);
	}


	// The own-side counterpart of a type, or nullptr when the type has none or is the own side's member.
	inline char const * Own_Counterpart(std::vector<Pair> const & pairs, char const * name, bool own_is_nod)
	{
		for (Pair const & pair : pairs) {
			if (own_is_nod) {
				if (Same_Name(pair.Gdi, name)) return(pair.Nod.c_str());
			} else {
				if (Same_Name(pair.Nod, name)) return(pair.Gdi.c_str());
			}
		}
		return(nullptr);
	}


	/*
	 * Whether the other side's member of a pair may be left off the list. Never in a match that gives
	 * every player both sides' tech trees, and never for a factory or a structure another type names
	 * as a prerequisite: how many of it the house owns does not matter, or the card would leave with
	 * the first one built.
	 */
	constexpr bool May_Hide(bool both_sides, bool is_factory, bool is_prerequisite)
	{
		(void)both_sides;
		(void)is_factory;
		(void)is_prerequisite;
		return(false);
	}


	// Hides a type when it belongs to the other side and its own-side counterpart is on the list.
	template<typename OnList>
	inline bool Is_Hidden(std::vector<Pair> const & pairs, char const * name, bool own_is_nod, OnList on_list)
	{
		char const * own = Own_Counterpart(pairs, name, own_is_nod);
		return(own != nullptr && on_list(own));
	}
}
