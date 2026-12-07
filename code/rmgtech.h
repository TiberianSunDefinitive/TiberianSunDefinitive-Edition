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
#include <cstdlib>
#include <vector>

// Which tech structures the random map generator places, how many of each, and how fair a site
// is to the start positions. Integer arithmetic only, so every machine generates the same map;
// the map scan that feeds it lives in MapGeneratorClass::Generate_Tech_Structures.
//
// A role is one kind of tech structure (hospital, armory, mech bay, or a type of its own).
namespace RMGTech
{
	enum class Setting
	{
		Civic,			// In or at the edge of a settlement.
		Industrial,		// Beside a road or pavement.
		Standalone,		// Clear of every civilian building.
		Tiberium		// Beside a Tiberium field; standalone on a map without Tiberium.
	};

	constexpr int SLIDER_MIN = 1;
	constexpr int SLIDER_MAX = 8;
	constexpr int SINGLE_COPY_TOTAL = 4;		// Up to this many structures, one of each role.
	constexpr int MAX_COPIES = 2;

	constexpr int START_CLEAR_CELLS = 20;		// Straight-line distance kept from every start.
	constexpr int START_CLEAR_PATH = 24;		// Path distance kept from every start.
	constexpr int TECH_SPACING = 12;			// Any two tech structures.
	constexpr int ROLE_SPACING_DEFAULT = 32;	// Two of one role; [General] TechStructureSpacing=.
	constexpr int ROLE_SPACING_MAX = 1024;
	constexpr int SETTLEMENT_RADIUS = 8;		// Civilian buildings this close make a site part of a settlement.
	constexpr int SETTLEMENT_MIN_BUILDINGS = 2;
	constexpr int SETTLEMENT_SPAN = 16;			// Tech structures this close share a settlement.
	constexpr int LARGE_SETTLEMENT_BUILDINGS = 16;	// Civilian buildings within the span that allow a second.
	constexpr int STANDALONE_CLEAR = 6;
	constexpr int ROADSIDE_REACH = 3;			// Cells beyond the footprint's half size.
	constexpr int TIBERIUM_REACH = 4;			// Cells beyond the footprint's half size.
	constexpr int MIN_ACCESS = 3;				// Open cells around the footprint.
	constexpr int PAIR_CANDIDATES = 24;			// Best own-side sites tried when mirroring a pair.

	inline int Clamp_Count(int count)
	{
		return(std::clamp(count, SLIDER_MIN, SLIDER_MAX));
	}

	inline int Role_Cap(int total)
	{
		return(Clamp_Count(total) <= SINGLE_COPY_TOTAL ? 1 : MAX_COPIES);
	}

	// The order roles are tried in: every role once in a shuffled order, then, when the cap
	// allows a second copy, every role again in the same order. pick(lo, hi) returns an inclusive
	// random integer and is called role_count - 1 times.
	template<class Pick>
	std::vector<int> Plan_Slots(int role_count, int total, Pick && pick, int reserved_role = -1)
	{
		std::vector<int> order;
		for (int role = 0; role < role_count; role++) {
			order.push_back(role);
		}
		for (int i = role_count - 1; i > 0; i--) {
			int const j = pick(0, i);
			std::swap(order[i], order[j]);
		}
		if (reserved_role >= 0 && reserved_role < role_count) {
			auto it = std::find(order.begin(), order.end(), reserved_role);
			if (it != order.end() && it != order.begin()) {
				std::rotate(order.begin(), it, it + 1);
			}
		}

		std::vector<int> slots;
		int const cap = Role_Cap(total);
		for (int copy = 0; copy < cap; copy++) {
			slots.insert(slots.end(), order.begin(), order.end());
		}
		return(slots);
	}

	// Whether a role's first copy should be a mirrored pair, one on each side of a two-player
	// map, rather than one contested structure. Each role still to come in the first pass keeps
	// a place in the budget.
	inline bool Want_Pair(int starts, int total, int budget_left, int roles_after)
	{
		return(starts == 2 && Role_Cap(total) >= 2 && budget_left - roles_after >= 2);
	}

	inline int Tolerance(int distance)
	{
		return(std::max(3, distance / 8));
	}

	// Scores a site that every start should reach about equally (lower is better, nearer the
	// middle wins ties of fairness). Distances below zero mean unreachable. False when the site is
	// unreachable from a start, too close to one, or clearly nearer one start than another.
	inline bool Contested_Score(int const * dist, int count, int & score)
	{
		if (count <= 0) return(false);
		int closest = dist[0];
		int farthest = dist[0];
		for (int i = 0; i < count; i++) {
			if (dist[i] < START_CLEAR_PATH) return(false);
			closest = std::min(closest, dist[i]);
			farthest = std::max(farthest, dist[i]);
		}
		int const spread = farthest - closest;
		if (spread > Tolerance(farthest)) return(false);
		score = spread * 8 + farthest;
		return(true);
	}

	// Scores a site shared by its two nearest starts (first and second, indexes into dist), for
	// maps where no site is even to every start. False when the site is unreachable from a
	// start, too close to one, or clearly nearer one of the two.
	inline bool Shared_Score(int const * dist, int count, int & first, int & second, int & score)
	{
		if (count < 2) return(false);
		int near_a = -1;
		int near_b = -1;
		for (int i = 0; i < count; i++) {
			if (dist[i] < START_CLEAR_PATH) return(false);
			if (near_a < 0 || dist[i] < dist[near_a]) {
				near_b = near_a;
				near_a = i;
			} else if (near_b < 0 || dist[i] < dist[near_b]) {
				near_b = i;
			}
		}
		int const spread = dist[near_b] - dist[near_a];
		if (spread > Tolerance(dist[near_b])) return(false);
		first = near_a;
		second = near_b;
		score = spread * 8 + dist[near_b];
		return(true);
	}

	// Orders shared sites: the starts with the fewest structures so far first, then the score.
	inline int Shared_Rank(int served, int score)
	{
		constexpr int SCORE_LIMIT = 1 << 20;
		return(std::min(served, 1023) * SCORE_LIMIT + std::min(score, SCORE_LIMIT - 1));
	}

	// Scores a site meant for one start on a two-start map: nearer its owner than the other,
	// ideally 40% of the way from its owner to the other start.
	inline bool Own_Side_Score(int own, int other, int & score)
	{
		if (own < START_CLEAR_PATH || other < 0 || own >= other) return(false);
		score = std::abs(10 * own - 4 * (own + other));
		return(true);
	}

	// Scores a pair: site a for start 0 and site b for start 1, each given as its distances to
	// both starts. False unless each sits on its owner's side and the two mirror each other within
	// the tolerance.
	inline bool Pair_Score(int const * a, int const * b, int & score)
	{
		int own_a = 0;
		int own_b = 0;
		if (!Own_Side_Score(a[0], a[1], own_a) || !Own_Side_Score(b[1], b[0], own_b)) return(false);
		int const near_gap = std::abs(a[0] - b[1]);
		int const far_gap = std::abs(a[1] - b[0]);
		int const tolerance = Tolerance(std::max(a[1], b[0]));
		if (near_gap > tolerance || far_gap > tolerance) return(false);
		score = (near_gap + far_gap) * 8 + (own_a + own_b) / 10;
		return(true);
	}

	// How many tech structures a settlement may hold, from the civilian buildings within
	// SETTLEMENT_SPAN of the site.
	inline int Settlement_Cap(int civilian_buildings)
	{
		return(civilian_buildings >= LARGE_SETTLEMENT_BUILDINGS ? 2 : 1);
	}

	inline bool Fits_Setting(Setting setting, int civilians_near, int civilians_close, bool roadside, bool tiberium_near = false)
	{
		switch (setting) {
			case Setting::Civic:
				return(civilians_near >= SETTLEMENT_MIN_BUILDINGS);
			case Setting::Industrial:
				return(roadside);
			case Setting::Standalone:
				return(civilians_close == 0);
			case Setting::Tiberium:
				return(tiberium_near && civilians_close == 0);
		}
		return(false);
	}

	inline bool Has_Fallback_Setting(Setting setting, bool unit_factory)
	{
		return(setting == Setting::Tiberium || (unit_factory && setting == Setting::Industrial));
	}

	inline Setting Fallback_Setting(Setting setting, bool unit_factory)
	{
		return(Has_Fallback_Setting(setting, unit_factory) ? Setting::Standalone : setting);
	}

	// The rule keys that make a building type a tech structure.
	struct TypeKeys
	{
		bool Capturable = false;		// Capturable=, or Hospital=, which implies it.
		bool TechBuilding = false;
		bool Hospital = false;
		bool Armory = false;
		int GrantsVeterancy = 0;
		int ProduceCashAmount = 0;
		bool BridgeRepairHut = false;	// BridgeRepairHut=: never a tech structure.
	};

	// Every type this accepts is offered by the generator; tests/rmgtech checks the game's rule
	// files against it, so a new tech type needs only its rule keys.
	inline bool Is_Tech(TypeKeys const & keys)
	{
		return(!keys.BridgeRepairHut
			&& keys.Capturable
			&& (keys.TechBuilding || keys.Hospital || keys.Armory || keys.GrantsVeterancy > 0 || keys.ProduceCashAmount > 0));
	}

	// What a tech structure type is, as far as its role and setting go.
	struct TypeKind
	{
		bool Hospital = false;
		bool Armory = false;			// Armory= or GrantsVeterancy=.
		bool MechBay = false;
		bool OilDerrick = false;
		bool Income = false;			// ProduceCashAmount=, the Tiberium Spike.
		bool CivilianArray = false;
		bool UnitFactory = false;		// Factory=UnitType, the Abandoned War Factory.
	};

	struct Role
	{
		int Key;
		Setting Where;
	};

	// Types with one key share a role; any other type is a role of its own, keyed 100 + its type index.
	inline Role Role_Of(TypeKind const & kind, int type_index)
	{
		if (kind.Hospital) return(Role{1, Setting::Civic});
		if (kind.Armory) return(Role{2, Setting::Standalone});
		if (kind.MechBay) return(Role{3, Setting::Industrial});
		if (kind.OilDerrick) return(Role{4, Setting::Industrial});
		if (kind.Income) return(Role{5, Setting::Tiberium});
		if (kind.CivilianArray) return(Role{100 + type_index, Setting::Standalone});
		if (kind.UnitFactory) return(Role{100 + type_index, Setting::Industrial});
		return(Role{100 + type_index, Setting::Civic});
	}
}
