/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Smart multi-engineer dispatch across clustered capture and repair targets.
// Kept free of engine types so standalone unit tests can verify every rule.

#pragma once

#include "engineermulti.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace EngineerDispatch
{

constexpr int CLUSTER_RADIUS_CELLS = 8;
constexpr int MAX_MULTI_ENGINEERS_PER_TARGET = 16;

enum TaskKind : unsigned char
{
	TASK_NONE = 0,
	TASK_CAPTURE_ENEMY,
	TASK_CAPTURE_NEUTRAL,
	TASK_REPAIR_ALLY,
	TASK_REPAIR_BRIDGE,
};

struct EngineerSample
{
	int X = 0;
	int Y = 0;
	int Zone = -1;
	bool AlreadyOnClicked = false;
};

struct BuildingFacts
{
	bool Valid = false;
	bool Visible = false;
	bool BridgeRepairHut = false;
	bool BridgeBroken = false;
	bool Allied = false;
	bool CapturableAlly = false;
	bool PassiveOwner = false;
	bool Insignificant = false;
	bool TechBuilding = false;
	bool Repairable = false;
	bool Capturable = false;
	bool Indestructible = false;
	bool MultiEngineerRule = false;
	int Strength = 1;
	int MaxStrength = 1;
	float CaptureLevel = EngineerMulti::DEFAULT_CAPTURE_LEVEL;
	float EngineerDamage = EngineerMulti::DEFAULT_DAMAGE;
	int Cost = 0;
	int InboundEngineers = 0;
	int X = 0;
	int Y = 0;
	int Zone = -1;
};

struct TargetSlot
{
	int BuildingIndex = -1;
	TaskKind Kind = TASK_NONE;
	int RawNeeded = 0;
	int Needed = 0;
	int HealthPermille = 1000;
	int Cost = 0;
	int X = 0;
	int Y = 0;
	int Zone = -1;
};

struct Assignment
{
	int EngineerIndex = -1;
	int BuildingIndex = -1;
};


inline int Octile_Cell_Distance(int x0, int y0, int x1, int y1)
{
	int const dx = std::abs(x1 - x0);
	int const dy = std::abs(y1 - y0);
	return(std::max(dx, dy) + std::min(dx, dy) / 2);
}


inline int Engineers_Needed_For_Capture(
	bool multi_engineer,
	bool indestructible,
	int strength,
	int max_strength,
	float capture_level,
	float engineer_damage)
{
	if (strength <= 0 || max_strength <= 0) {
		return(0);
	}
	if (!multi_engineer || indestructible) {
		return(1);
	}

	int sim_strength = strength;
	for (int count = 1; count <= MAX_MULTI_ENGINEERS_PER_TARGET; count++) {
		double const ratio = static_cast<double>(sim_strength) / static_cast<double>(max_strength);
		if (!EngineerMulti::Should_Damage(true, false, ratio, capture_level)) {
			return(count);
		}
		int const dmg = EngineerMulti::Damage_Amount(sim_strength, max_strength, capture_level, engineer_damage);
		if (dmg <= 0) {
			return(count);
		}
		sim_strength = std::max(1, sim_strength - dmg);
	}
	return(MAX_MULTI_ENGINEERS_PER_TARGET);
}


inline TargetSlot Evaluate_Target(BuildingFacts const & facts, int building_index, bool is_clicked)
{
	TargetSlot slot;
	slot.BuildingIndex = building_index;
	slot.X = facts.X;
	slot.Y = facts.Y;
	slot.Zone = facts.Zone;
	slot.Cost = facts.Cost;
	int const max_str = std::max(1, facts.MaxStrength);
	slot.HealthPermille = (std::clamp(facts.Strength, 0, max_str) * 1000) / max_str;

	if (!facts.Valid || (!is_clicked && !facts.Visible)) {
		return(slot);
	}

	if (facts.BridgeRepairHut) {
		if (facts.BridgeBroken) {
			slot.Kind = TASK_REPAIR_BRIDGE;
			slot.RawNeeded = 1;
		}
	} else if (facts.Allied && !facts.CapturableAlly) {
		if (facts.Repairable && facts.Strength < max_str) {
			slot.Kind = TASK_REPAIR_ALLY;
			slot.RawNeeded = 1;
		}
	} else if (facts.Capturable) {
		bool const neutral_like = facts.CapturableAlly || facts.PassiveOwner;
		slot.Kind = neutral_like ? TASK_CAPTURE_NEUTRAL : TASK_CAPTURE_ENEMY;
		slot.RawNeeded = Engineers_Needed_For_Capture(
			facts.MultiEngineerRule,
			facts.Indestructible,
			facts.Strength,
			max_str,
			facts.CaptureLevel,
			facts.EngineerDamage);
	}

	if (slot.Kind != TASK_NONE) {
		slot.Needed = is_clicked ? slot.RawNeeded : std::max(0, slot.RawNeeded - std::max(0, facts.InboundEngineers));
	}
	return(slot);
}


inline bool Sibling_Matches_Clicked(
	TargetSlot const & clicked,
	BuildingFacts const & clicked_facts,
	TargetSlot const & sibling,
	BuildingFacts const & sibling_facts,
	int radius_cells = CLUSTER_RADIUS_CELLS)
{
	if (clicked.Kind == TASK_NONE || sibling.Kind != clicked.Kind || sibling.Needed <= 0) {
		return(false);
	}
	if (Octile_Cell_Distance(clicked.X, clicked.Y, sibling.X, sibling.Y) > radius_cells) {
		return(false);
	}
	if (clicked.Kind == TASK_CAPTURE_ENEMY && sibling_facts.Insignificant && !sibling_facts.TechBuilding && !clicked_facts.Insignificant) {
		return(false);
	}
	return(true);
}


// Assigns engineers to `clicked` first, then to ordered `siblings`. Engineers already heading to
// `clicked` keep their assignment (counted toward `clicked.RawNeeded`). When `clicked` already has
// its full quota from the selection and no sibling takes an engineer, one extra engineer is peeled
// off onto `clicked` so an intentional repeat click sends one backup engineer at a time.
inline std::vector<Assignment> Plan_Assignments(
	EngineerSample const * engineers,
	int engineer_count,
	TargetSlot const & clicked,
	TargetSlot const * siblings,
	int sibling_count)
{
	std::vector<Assignment> result;
	if (engineers == nullptr || engineer_count <= 0 || clicked.Kind == TASK_NONE || clicked.RawNeeded <= 0) {
		return(result);
	}

	std::vector<bool> used((size_t)engineer_count, false);
	int already_on_clicked = 0;
	for (int i = 0; i < engineer_count; i++) {
		if (engineers[i].AlreadyOnClicked) {
			used[(size_t)i] = true;
			already_on_clicked++;
		}
	}

	auto pick_nearest = [&](TargetSlot const & target, bool allow_cross_zone) -> int {
		int best = -1;
		int best_dist = 0x7FFFFFFF;
		for (int i = 0; i < engineer_count; i++) {
			if (used[(size_t)i]) {
				continue;
			}
			bool const zone_ok = (target.Zone < 0 || engineers[i].Zone < 0 || engineers[i].Zone == target.Zone);
			if (!zone_ok && !allow_cross_zone) {
				continue;
			}
			int const dist = Octile_Cell_Distance(engineers[i].X, engineers[i].Y, target.X, target.Y);
			if (dist < best_dist) {
				best_dist = dist;
				best = i;
			}
		}
		return(best);
	};

	struct SlotPick
	{
		TargetSlot Slot;
		bool AllowCrossZone = false;
		int EngineerIndex = -1;
	};

	std::vector<SlotPick> picks;
	auto zone_compatible = [&](int eng_idx, TargetSlot const & target, bool allow_cross_zone) -> bool {
		if (allow_cross_zone) {
			return(true);
		}
		return(target.Zone < 0 || engineers[eng_idx].Zone < 0 || engineers[eng_idx].Zone == target.Zone);
	};
	auto dist_sq = [&](int eng_idx, TargetSlot const & target) -> int {
		int const dx = engineers[eng_idx].X - target.X;
		int const dy = engineers[eng_idx].Y - target.Y;
		return(dx * dx + dy * dy);
	};

	int const need_clicked = std::max(0, clicked.RawNeeded - already_on_clicked);
	for (int n = 0; n < need_clicked; n++) {
		bool cross_zone = false;
		int pick = pick_nearest(clicked, false);
		if (pick < 0) {
			pick = pick_nearest(clicked, true);
			cross_zone = true;
		}
		if (pick < 0) {
			break;
		}
		used[(size_t)pick] = true;
		picks.push_back(SlotPick{clicked, cross_zone, pick});
	}

	std::vector<int> order;
	if (siblings != nullptr && sibling_count > 0) {
		order.reserve((size_t)sibling_count);
		for (int i = 0; i < sibling_count; i++) {
			if (siblings[i].Kind == clicked.Kind && siblings[i].Needed > 0) {
				order.push_back(i);
			}
		}
		std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
			TargetSlot const & sa = siblings[a];
			TargetSlot const & sb = siblings[b];
			if (clicked.Kind == TASK_REPAIR_ALLY) {
				if (sa.HealthPermille != sb.HealthPermille) {
					return(sa.HealthPermille < sb.HealthPermille);
				}
			}
			int const da = Octile_Cell_Distance(clicked.X, clicked.Y, sa.X, sa.Y);
			int const db = Octile_Cell_Distance(clicked.X, clicked.Y, sb.X, sb.Y);
			if (da != db) {
				return(da < db);
			}
			if (sa.Cost != sb.Cost) {
				return(sa.Cost > sb.Cost);
			}
			return(sa.BuildingIndex < sb.BuildingIndex);
		});
	}

	int sibling_assigned = 0;
	for (int idx : order) {
		TargetSlot const & target = siblings[idx];
		for (int n = 0; n < target.Needed; n++) {
			int const pick = pick_nearest(target, false);
			if (pick < 0) {
				break;
			}
			used[(size_t)pick] = true;
			picks.push_back(SlotPick{target, false, pick});
			sibling_assigned++;
		}
	}

	if (already_on_clicked >= clicked.RawNeeded && need_clicked == 0 && sibling_assigned == 0) {
		bool cross_zone = false;
		int pick = pick_nearest(clicked, false);
		if (pick < 0) {
			pick = pick_nearest(clicked, true);
			cross_zone = true;
		}
		if (pick >= 0) {
			used[(size_t)pick] = true;
			picks.push_back(SlotPick{clicked, cross_zone, pick});
		}
	}

	// Uncross assigned routes and prefer strictly closer unused engineers so symmetric ties on an
	// earlier target never steal an engineer standing beside a later sibling.
	bool improved = true;
	while (improved) {
		improved = false;
		for (size_t a = 0; a < picks.size(); a++) {
			for (size_t b = a + 1; b < picks.size(); b++) {
				int const ea = picks[a].EngineerIndex;
				int const eb = picks[b].EngineerIndex;
				if (!zone_compatible(ea, picks[b].Slot, picks[b].AllowCrossZone)
					|| !zone_compatible(eb, picks[a].Slot, picks[a].AllowCrossZone)) {
					continue;
				}
				int const before = dist_sq(ea, picks[a].Slot) + dist_sq(eb, picks[b].Slot);
				int const after = dist_sq(ea, picks[b].Slot) + dist_sq(eb, picks[a].Slot);
				if (after < before) {
					picks[a].EngineerIndex = eb;
					picks[b].EngineerIndex = ea;
					improved = true;
				}
			}
			for (int u = 0; u < engineer_count; u++) {
				if (used[(size_t)u] || !zone_compatible(u, picks[a].Slot, picks[a].AllowCrossZone)) {
					continue;
				}
				int const cur = picks[a].EngineerIndex;
				if (dist_sq(u, picks[a].Slot) < dist_sq(cur, picks[a].Slot)) {
					used[(size_t)cur] = false;
					used[(size_t)u] = true;
					picks[a].EngineerIndex = u;
					improved = true;
				}
			}
		}
	}

	result.reserve(picks.size());
	for (SlotPick const & item : picks) {
		result.push_back(Assignment{item.EngineerIndex, item.Slot.BuildingIndex});
	}

	return(result);
}

}
