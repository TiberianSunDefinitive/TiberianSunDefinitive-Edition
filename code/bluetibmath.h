/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Deterministic Blue Tiberium field chain-reaction and loaded-harvester detonation rules.

#pragma once

#include <algorithm>
#include <cctype>
#include <cstddef>

namespace BlueTibMath
{

inline constexpr int BASE_HARV_BLAST_LEPTONS = 384;	// 1.5 cells (stock Harvester blast radius).
inline constexpr int MAX_HARV_BLAST_LEPTONS = 768;	// 3.0 cells at full Blue Tiberium load.
inline constexpr int MAX_SLOTS = 16;

struct CellDetonationSpec
{
	bool CanDetonate = false;
	bool ClearsCell = false;
	int TriggerChancePercent = 0;
	int ConsumedLevels = 0;
	int BlastDamage = 0;
	int GuaranteedShards = 0;
	int ExtraShardChancePercent = 0;
	int NeighborChancePercent = 0;
	int NeighborDelayMinTicks = 15;
	int NeighborDelayMaxTicks = 120;
};

struct HarvesterBlastPlan
{
	bool HasBlueLoad = false;
	int TotalAmount = 0;
	int BlueAmount = 0;
	int TotalPower = 0;
	int BluePower = 0;
	int EffectiveBlastPower = 0;
	int BlastRadiusLeptons = BASE_HARV_BLAST_LEPTONS;
	int ShardCount = 0;
	int SecondaryBlastCount = 0;
	int ScreenShake = 0;
	float BlueLoadRatio = 0.0f;
	float VisualScale = 0.0f;
};


inline bool Contains_ICase(char const * haystack, char const * needle)
{
	if (haystack == nullptr || needle == nullptr || *needle == '\0') {
		return false;
	}
	for (char const * p = haystack; *p != '\0'; ++p) {
		char const * h = p;
		char const * n = needle;
		while (*h != '\0' && *n != '\0' &&
			std::toupper(static_cast<unsigned char>(*h)) == std::toupper(static_cast<unsigned char>(*n))) {
			++h;
			++n;
		}
		if (*n == '\0') {
			return true;
		}
	}
	return false;
}


/// <summary>
/// Identifies Blue Tiberium species from the type's color scheme name, falling back to the
/// stock Cruentus (slot 1) and Vinifera (slot 2) indices when no conflicting scheme is named.
/// </summary>
inline bool Is_Blue_Tiberium(int slot, char const * color_scheme_name)
{
	if (color_scheme_name != nullptr && *color_scheme_name != '\0') {
		if (Contains_ICase(color_scheme_name, "Green") || Contains_ICase(color_scheme_name, "Red")) {
			return false;
		}
		if (Contains_ICase(color_scheme_name, "Blue") || Contains_ICase(color_scheme_name, "Cyan")) {
			return true;
		}
	}
	return slot == 1 || slot == 2;
}


/// <summary>
/// Computes deterministic ignition odds, consumed stages, blast damage, crystal shard tosses,
/// and neighbor propagation delays for a Blue Tiberium cell under the Definitive ruleset.
/// </summary>
inline CellDetonationSpec Evaluate_Cell_Detonation(int overlay_data, int frame_count, int power, int tib_explosion_damage)
{
	CellDetonationSpec spec;
	int const base_expl = std::max(0, tib_explosion_damage);
	int const safe_power = std::max(0, power);

	if (frame_count <= 1) {
		if (overlay_data < 0) {
			return spec;
		}
		spec.CanDetonate = true;
		spec.ClearsCell = true;
		spec.TriggerChancePercent = 90;
		spec.ConsumedLevels = overlay_data + 1;
		spec.BlastDamage = std::max(base_expl * 2, 12 * std::max(safe_power, 15));
		spec.GuaranteedShards = 2;
		spec.ExtraShardChancePercent = 45;
		spec.NeighborChancePercent = 85;
		spec.NeighborDelayMinTicks = 4;
		spec.NeighborDelayMaxTicks = 14;
		return spec;
	}

	if (overlay_data < 1) {
		return spec;
	}

	spec.CanDetonate = true;
	spec.ClearsCell = false;
	spec.TriggerChancePercent = std::clamp(40 + 5 * overlay_data, 45, 95);
	spec.ConsumedLevels = std::max(1, (overlay_data + 1) / 2);
	spec.BlastDamage = std::max(spec.ConsumedLevels * std::max(safe_power, 25), std::max(1, base_expl / 2));
	spec.GuaranteedShards = (overlay_data >= 8) ? 1 : 0;
	spec.ExtraShardChancePercent = (overlay_data >= 8) ? 45 : ((overlay_data >= 4) ? 65 : 35);
	spec.NeighborChancePercent = 85;
	spec.NeighborDelayMinTicks = 4;
	spec.NeighborDelayMaxTicks = 16;
	return spec;
}


inline bool Can_Neighbor_Propagate(int neighbor_overlay_data, int neighbor_frame_count, bool definitive_blue)
{
	if (!definitive_blue) {
		return neighbor_overlay_data > 2;
	}
	if (neighbor_frame_count <= 1) {
		return neighbor_overlay_data >= 0;
	}
	return neighbor_overlay_data >= 1;
}


/// <summary>
/// Evaluates a destroyed vehicle's carried Tiberium compartments, scaling blast radius,
/// shard launches, secondary perimeter blasts, and presentation intensity for Blue Tiberium loads.
/// </summary>
inline HarvesterBlastPlan Evaluate_Harvester_Load(
	int const * amounts,
	int const * powers,
	bool const * is_blue,
	int slot_count,
	int capacity)
{
	HarvesterBlastPlan plan;
	if (amounts == nullptr || powers == nullptr || is_blue == nullptr || slot_count <= 0) {
		return plan;
	}

	int const count = std::min(slot_count, MAX_SLOTS);
	int effective_power = 0;
	for (int i = 0; i < count; ++i) {
		int const amt = std::max(0, amounts[i]);
		if (amt <= 0) {
			continue;
		}
		int const pwr = std::max(0, powers[i]);
		plan.TotalAmount += amt;
		plan.TotalPower += amt * pwr;
		if (is_blue[i]) {
			plan.BlueAmount += amt;
			plan.BluePower += amt * pwr;
			effective_power += amt * std::max(pwr, 35);
		} else {
			effective_power += amt * pwr;
		}
	}

	plan.EffectiveBlastPower = effective_power;
	if (plan.BlueAmount <= 0) {
		plan.EffectiveBlastPower = plan.TotalPower;
		return plan;
	}

	plan.HasBlueLoad = true;
	int const eff_cap = std::max({ 1, capacity, plan.BlueAmount });
	int const clamped_blue = std::min(plan.BlueAmount, eff_cap);

	plan.BlastRadiusLeptons = BASE_HARV_BLAST_LEPTONS
		+ ((MAX_HARV_BLAST_LEPTONS - BASE_HARV_BLAST_LEPTONS) * clamped_blue) / eff_cap;
	plan.ShardCount = 2 + (6 * clamped_blue) / eff_cap;
	plan.SecondaryBlastCount = 2 + (4 * clamped_blue) / eff_cap;
	plan.ScreenShake = 6 + (4 * clamped_blue) / eff_cap;
	plan.BlueLoadRatio = std::clamp(static_cast<float>(clamped_blue) / static_cast<float>(eff_cap), 0.0f, 1.0f);
	plan.VisualScale = 1.20f + 0.65f * plan.BlueLoadRatio;
	return plan;
}


inline int Ignited_Scatter_Cells(int blue_scatter_cells)
{
	if (blue_scatter_cells <= 0) {
		return 0;
	}
	return (blue_scatter_cells + 1) / 2;
}

}
