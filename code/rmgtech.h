/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rmgsize.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <queue>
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
		Tiberium,		// Beside a Tiberium field; standalone on a map without Tiberium.
		Water			// On coastal water reachable from shore; skipped on dry maps.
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

	// Substantial water-body thresholds for offshore processing rigs (CAPLAT*) and Tokyo urban tech spacing.
	constexpr int SUBSTANTIAL_WATER_MIN_CELLS = 120;	// Rejects narrow 4-cell urban canals and small park ponds.
	constexpr int SUBSTANTIAL_WATER_MIN_SPAN  = 6;		// Minimum minor orthogonal water span across a 3x3 rig center.
	constexpr int SUBSTANTIAL_WATER_MAJOR_SPAN = 8;		// Minimum major orthogonal water span across a 3x3 rig center.
	constexpr int OPEN_BAY_WATER_MIN_CELLS    = 260;	// Massive bay / giant lake threshold allowing open-water rigs.
	constexpr int TOKYO_SILO_RIG_SPACING      = 18;		// Allows adjacent walled compounds / bay coves to each host silos/rigs.

	inline int Clamp_Count(int count)
	{
		return(std::clamp(count, SLIDER_MIN, SLIDER_MAX));
	}

	inline int Role_Cap(int total)
	{
		return(Clamp_Count(total) <= SINGLE_COPY_TOTAL ? 1 : MAX_COPIES);
	}

	// The order roles are tried in: every role once in a shuffled order, then every role again in
	// the same order for each further copy the cap allows. pick(lo, hi) returns an inclusive
	// random integer and is called role_count - 1 times.
	template<class Pick>
	std::vector<int> Plan_Slots(int role_count, int cap, Pick && pick, int reserved_role = -1)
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
		for (int copy = 0; copy < cap; copy++) {
			slots.insert(slots.end(), order.begin(), order.end());
		}
		return(slots);
	}

	// Whether a role's first copy should be a mirrored pair, one on each side of a two-player
	// map, rather than one contested structure. Each role still to come in the first pass keeps
	// a place in the budget.
	inline bool Want_Pair(int starts, int cap, int budget_left, int roles_after)
	{
		return(starts == 2 && cap >= 2 && budget_left - roles_after >= 2);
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

	inline int Effective_Settlement_Cap(int civilian_buildings, bool is_tokyo_urban)
	{
		if (!is_tokyo_urban) {
			return(Settlement_Cap(civilian_buildings));
		}
		return(civilian_buildings >= LARGE_SETTLEMENT_BUILDINGS ? 4 : 2);
	}

	inline int Effective_Role_Spacing(int base_spacing, int role_key, bool is_tokyo_urban)
	{
		if (is_tokyo_urban && (role_key == 6 || role_key == 7 || role_key == 8)) {
			return(std::max(TECH_SPACING, std::min(base_spacing, TOKYO_SILO_RIG_SPACING)));
		}
		return(base_spacing);
	}

	inline bool Fits_Setting(Setting setting, int civilians_near, int civilians_close, bool roadside, bool tiberium_near = false, bool water_site = false, bool urban_containment_pad = false)
	{
		switch (setting) {
			case Setting::Civic:
				return(!water_site && civilians_near >= SETTLEMENT_MIN_BUILDINGS);
			case Setting::Industrial:
				return(!water_site && roadside);
			case Setting::Standalone:
				return(!water_site && civilians_close == 0);
			case Setting::Tiberium:
				return(!water_site && tiberium_near && (civilians_close == 0 || urban_containment_pad));
			case Setting::Water:
				return(water_site);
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
		bool Silo = false;				// Storage= above 0, the Civilian Silo.
		bool BlueSilo = false;			// Storage= above 0 with InitialTiberium=Vinifera, the OLL Silo.
		bool Water = false;				// WaterBound=yes (Speed=SPEED_FLOAT), offshore platforms.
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
		if (kind.Water) return(Role{7, Setting::Water});
		if (kind.UnitFactory) return(Role{100 + type_index, Setting::Industrial});
		if (kind.Hospital) return(Role{1, Setting::Civic});
		if (kind.Armory) return(Role{2, Setting::Standalone});
		if (kind.MechBay) return(Role{3, Setting::Industrial});
		if (kind.OilDerrick) return(Role{4, Setting::Industrial});
		if (kind.Income) return(Role{5, Setting::Tiberium});
		if (kind.BlueSilo) return(Role{8, Setting::Tiberium});
		if (kind.Silo) return(Role{6, Setting::Tiberium});
		if (kind.CivilianArray) return(Role{100 + type_index, Setting::Standalone});
		return(Role{100 + type_index, Setting::Civic});
	}

	// Shallow shore edge tiles separating walkable land from deep water in TS shorelines.
	inline bool Is_Coastal_Shallow_Shore(bool is_beach, bool is_tile_shore, bool is_water)
	{
		return(is_beach || (is_tile_shore && is_water));
	}

	// Elevation step rule matching FootClass::Can_Reach for scoring coastal water approaches.
	inline bool Can_Step_Shore_Height(int height_a, int ramp_a, int height_b, int ramp_b)
	{
		if (height_a == height_b) {
			return(true);
		}
		if (height_a == height_b + 1) {
			return(ramp_b != 0);
		}
		if (height_b == height_a + 1) {
			return(ramp_a != 0);
		}
		return(false);
	}

	// Initial bails pre-stored in a newly placed neutral or civilian tech silo.
	inline int Initial_Tech_Silo_Bails(bool is_tech_building, bool passive_owner, int capacity)
	{
		if (!is_tech_building || !passive_owner || capacity <= 0) {
			return(0);
		}
		return(capacity / 2);
	}

	// Which Tiberium heap index a tech silo pre-stocks (falls back to Riparius = 0 if out of range).
	inline int Initial_Tech_Silo_Tiberium(int configured, int tiberium_count)
	{
		if (configured >= 0 && configured < tiberium_count) {
			return(configured);
		}
		return(0);
	}

	// Once a dedicated machine-shop Tech Mech Bay (CAMACH) is available in the theater, drop the
	// gas-station placeholder mech bays (ABAN16/CITY19) from the random map generator pool.
	inline bool Is_Superseded_Mech_Bay(bool is_mech_bay, bool is_machine_shop, bool has_machine_shop)
	{
		return(is_mech_bay && !is_machine_shop && has_machine_shop);
	}

	// Deterministic 4-connected flood-fill labeling every water cell with its contiguous basin ID and cell count.
	inline void Compute_Water_Basin_Sizes(
		int width,
		int height,
		std::vector<uint8_t> const & water_mask,
		std::vector<int> & out_basin_id,
		std::vector<int> & out_basin_cells)
	{
		size_t const total = (width > 0 && height > 0) ? (size_t(width) * size_t(height)) : 0;
		out_basin_id.assign(total, -1);
		out_basin_cells.assign(total, 0);
		if (total == 0 || water_mask.size() < total) {
			return;
		}

		int next_id = 0;
		std::vector<size_t> comp;
		std::queue<std::pair<int, int>> q;
		for (int y = 0; y < height; ++y) {
			for (int x = 0; x < width; ++x) {
				size_t const k0 = size_t(y) * size_t(width) + size_t(x);
				if (water_mask[k0] == 0 || out_basin_id[k0] >= 0) continue;
				int const bid = next_id++;
				comp.clear();
				out_basin_id[k0] = bid;
				q.push({ x, y });
				while (!q.empty()) {
					auto const [cx, cy] = q.front();
					q.pop();
					comp.push_back(size_t(cy) * size_t(width) + size_t(cx));
					static int const DX[4] = { 1, -1, 0, 0 };
					static int const DY[4] = { 0, 0, 1, -1 };
					for (int d = 0; d < 4; ++d) {
						int const nx = cx + DX[d];
						int const ny = cy + DY[d];
						if (nx < 0 || ny < 0 || nx >= width || ny >= height) continue;
						size_t const nk = size_t(ny) * size_t(width) + size_t(nx);
						if (water_mask[nk] != 0 && out_basin_id[nk] < 0) {
							out_basin_id[nk] = bid;
							q.push({ nx, ny });
						}
					}
				}
				int const sz = int(comp.size());
				for (size_t idx : comp) {
					out_basin_cells[idx] = sz;
				}
			}
		}
	}

	inline bool Has_Any_Substantial_Water(std::vector<int> const & basin_cells, int min_cells = SUBSTANTIAL_WATER_MIN_CELLS)
	{
		for (int c : basin_cells) {
			if (c >= min_cells) return(true);
		}
		return(false);
	}

	// Verifies that an offshore platform (3x3 CAPLAT*) sits inside a substantial open water body
	// (>= SUBSTANTIAL_WATER_MIN_CELLS and wide enough across both axes that it cannot jam narrow canals).
	inline bool Is_Substantial_Water_Site(
		int width,
		int height,
		std::vector<uint8_t> const & water_mask,
		std::vector<int> const & basin_cells,
		int anchor_x,
		int anchor_y,
		int foot_w = 3,
		int foot_h = 3)
	{
		if (width <= 0 || height <= 0 || foot_w <= 0 || foot_h <= 0) return(false);
		size_t const total = size_t(width) * size_t(height);
		if (water_mask.size() < total || basin_cells.size() < total) return(false);
		if (anchor_x < 0 || anchor_y < 0 || anchor_x + foot_w > width || anchor_y + foot_h > height) return(false);

		for (int dy = 0; dy < foot_h; ++dy) {
			for (int dx = 0; dx < foot_w; ++dx) {
				size_t const k = size_t(anchor_y + dy) * size_t(width) + size_t(anchor_x + dx);
				if (water_mask[k] == 0 || basin_cells[k] < SUBSTANTIAL_WATER_MIN_CELLS) {
					return(false);
				}
			}
		}

		int const cx = anchor_x + foot_w / 2;
		int const cy = anchor_y + foot_h / 2;
		int span_x = 1;
		for (int step = 1; step <= 24 && cx - step >= 0 && water_mask[size_t(cy) * size_t(width) + size_t(cx - step)] != 0; ++step) ++span_x;
		for (int step = 1; step <= 24 && cx + step < width && water_mask[size_t(cy) * size_t(width) + size_t(cx + step)] != 0; ++step) ++span_x;

		int span_y = 1;
		for (int step = 1; step <= 24 && cy - step >= 0 && water_mask[size_t(cy - step) * size_t(width) + size_t(cx)] != 0; ++step) ++span_y;
		for (int step = 1; step <= 24 && cy + step < height && water_mask[size_t(cy + step) * size_t(width) + size_t(cx)] != 0; ++step) ++span_y;

		int const minor_s = std::min(span_x, span_y);
		int const major_s = std::max(span_x, span_y);
		return(minor_s >= SUBSTANTIAL_WATER_MIN_SPAN && major_s >= SUBSTANTIAL_WATER_MAJOR_SPAN);
	}

	// Tokyo Blue-Zone tech budget & OLL / Civilian Silo / Offshore Rig prioritization.
	struct TokyoRoleMeta
	{
		int Key = 0;
		bool IsOllFactory = false;
	};

	inline int Tokyo_Total_Budget(int base_total, int playable_cells, bool has_substantial_water)
	{
		int const bonus_base = 4 + (has_substantial_water ? 2 : 0);
		return(std::max(1, base_total) + RMGSize::Scaled(bonus_base, playable_cells));
	}

	inline int Tokyo_Role_Cap(int base_cap, int role_key, bool is_oll_factory, int playable_cells)
	{
		if (role_key == 6 || role_key == 8) {
			// Civilian Riparius Silos (CASILO*) and OLL Vinifera Silos (CAOSLO*): at least 4 on Classic, scaled up on Giant maps.
			return(std::max(base_cap, RMGSize::Scaled(4, playable_cells)));
		}
		if (role_key == 7 || is_oll_factory) {
			// Offshore OLL Processing Platforms (CAPLAT*) and OLL War Factory (GAOLLW): at least 2 on Classic, scaled up on Giant maps.
			return(std::max(base_cap, RMGSize::Scaled(2, playable_cells)));
		}
		return(base_cap);
	}

	// Priority slot planner for BIOME_TOKYO: front-loads OLL Blue Silos (8), Civilian Silos (6),
	// OLL War Factory (GAOLLW), Offshore Water Rigs (7), and Tech Mech Bay (3), then offers all
	// remaining roles once in shuffled order before interleaving repeated OLL/Silo/Rig copies.
	template<class Pick>
	std::vector<int> Plan_Tokyo_Slots(std::vector<TokyoRoleMeta> const & metas, int max_cap, Pick && pick)
	{
		int const n = int(metas.size());
		std::vector<int> slots;
		if (n <= 0 || max_cap <= 0) {
			return(slots);
		}

		auto is_priority = [&](int r) -> int {
			if (metas[size_t(r)].Key == 8) return(1);			// OLL Blue-Tiberium Silo (CAOSLO*)
			if (metas[size_t(r)].Key == 6) return(2);			// Civilian Tiberium Silo (CASILO*)
			if (metas[size_t(r)].IsOllFactory) return(3);		// OLL War Factory (GAOLLW)
			if (metas[size_t(r)].Key == 7) return(4);			// Offshore OLL Water Rig (CAPLAT*)
			if (metas[size_t(r)].Key == 3) return(5);			// Tech Machine Shop (CAMACH)
			return(0);
		};

		std::vector<int> pri;
		std::vector<int> rest;
		for (int r = 0; r < n; ++r) {
			if (is_priority(r) > 0) pri.push_back(r);
			else rest.push_back(r);
		}
		std::sort(pri.begin(), pri.end(), [&](int a, int b) {
			int const pa = is_priority(a), pb = is_priority(b);
			return(pa < pb || (pa == pb && a < b));
		});
		for (int i = int(rest.size()) - 1; i > 0; --i) {
			int const j = pick(0, i);
			std::swap(rest[size_t(i)], rest[size_t(j)]);
		}

		std::vector<int> full_pass;
		full_pass.reserve(size_t(n));
		full_pass.insert(full_pass.end(), pri.begin(), pri.end());
		full_pass.insert(full_pass.end(), rest.begin(), rest.end());

		for (int copy = 0; copy < max_cap; ++copy) {
			slots.insert(slots.end(), full_pass.begin(), full_pass.end());
		}
		return(slots);
	}
}
