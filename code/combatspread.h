/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Warhead CellSpread, cell effects, snapping, volumetric, and boundary rules (#310, #313, #314, #315, #319).

#pragma once

#include <algorithm>
#include <cmath>
#include <utility>

namespace CombatSpread {

inline double Sanitize_Cell_Spread(double value)
{
	return(std::isfinite(value) ? value : -1.0);
}

inline bool Use_Cell_Spread(double cell_spread)
{
	return(std::isfinite(cell_spread) && cell_spread >= 0.0);
}

inline double Sanitize_Percent_At_Max(double value)
{
	return((std::isfinite(value) && value >= 0.0) ? value : 1.0);
}

inline double Sanitize_Chance(double value)
{
	return(std::isfinite(value) ? std::clamp(value, 0.0, 1.0) : 0.0);
}

inline int Range_Leptons(double cell_spread, int cell_lepton_w)
{
	return(Use_Cell_Spread(cell_spread)
		? static_cast<int>(cell_spread * cell_lepton_w)
		: (cell_lepton_w + (cell_lepton_w >> 1)));
}

inline int Search_Cell_Radius(int range_leptons, int cell_lepton_w)
{
	return(range_leptons > 0 ? (range_leptons + cell_lepton_w - 1) / cell_lepton_w : 0);
}

inline double Linear_Percent_At_Max(double value, int range_leptons, int distance_leptons, double percent_at_max)
{
	if (range_leptons <= 0 || percent_at_max == 1.0) {
		return(value);
	}
	double const at_max = value * percent_at_max;
	double const result = (value - at_max) * static_cast<double>(range_leptons - distance_leptons) / static_cast<double>(range_leptons) + at_max;
	return(std::max(0.0, result));
}

inline int Scale_Damage_By_Cell_Spread(int damage, int range_leptons, int distance_leptons, double percent_at_max)
{
	if (damage <= 0) {
		return(damage);
	}
	return(static_cast<int>(Linear_Percent_At_Max(static_cast<double>(damage), range_leptons, distance_leptons, percent_at_max)));
}

inline int Apply_Cell_Spread_Damage(
	int damage,
	double cell_spread,
	double percent_at_max,
	double armor_modifier,
	int distance_leptons,
	int cell_lepton_w,
	int min_damage,
	int max_damage)
{
	int const range_leptons = Range_Leptons(cell_spread, cell_lepton_w);
	int scaled = Scale_Damage_By_Cell_Spread(damage, range_leptons, distance_leptons, percent_at_max);
	scaled = static_cast<int>(static_cast<double>(scaled) * armor_modifier);
	scaled = std::max(scaled, min_damage);
	scaled = std::min(scaled, max_damage);
	return(scaled);
}

inline double Effective_Cell_Chance(double base_chance, int range_leptons, int distance_leptons, double percent_at_max)
{
	if (!std::isfinite(base_chance) || base_chance <= 0.0) {
		return(0.0);
	}
	return(std::clamp(Linear_Percent_At_Max(base_chance, range_leptons, distance_leptons, percent_at_max), 0.0, 1.0));
}

struct CellEffectOutcome {
	bool SpawnScorch = false;
	bool SpawnCrater = false;
	bool SpawnAnim = false;
};

template<typename RollFn>
inline CellEffectOutcome Evaluate_Cell_Effects(
	double scorch_chance,
	double crater_chance,
	double anim_chance,
	bool has_anim_candidates,
	RollFn && roll_prob)
{
	CellEffectOutcome out;
	if (scorch_chance > 0.0 && roll_prob(scorch_chance)) {
		out.SpawnScorch = true;
	} else if (crater_chance > 0.0 && roll_prob(crater_chance)) {
		out.SpawnCrater = true;
	}
	if (anim_chance > 0.0 && has_anim_candidates && roll_prob(anim_chance)) {
		out.SpawnAnim = true;
	}
	return(out);
}

inline void Snap_XY_To_Cell_Center(int & x, int & y, int cell_lepton_w, int cell_lepton_h)
{
	x = (x / cell_lepton_w) * cell_lepton_w + cell_lepton_w / 2;
	y = (y / cell_lepton_h) * cell_lepton_h + cell_lepton_h / 2;
}

inline bool Should_Collect_Airborne(bool is_volumetric, int ground_z, int explosion_z)
{
	return(is_volumetric || ground_z < explosion_z);
}

inline int Scale_Aircraft_Distance(int distance, bool is_aircraft, bool in_air, bool airborne_only)
{
	return((is_aircraft && (!airborne_only || in_air)) ? (distance / 2) : distance);
}

inline bool Within_Explosion_Range(int distance, int range, bool use_cell_spread, bool edge_inclusive)
{
	return((use_cell_spread || edge_inclusive) ? (distance <= range) : (distance < range));
}

template<typename DistanceFn>
inline int Nearest_Occupied_Cell_Distance(int count, DistanceFn && distance_at, int fallback_distance)
{
	if (count <= 0) {
		return(fallback_distance);
	}
	int best = distance_at(0);
	for (int i = 1; i < count; i++) {
		best = std::min(best, distance_at(i));
	}
	return(best);
}

}
