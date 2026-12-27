/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Deterministic healer capability classification, patient triage scoring, emergency preemption,
// and escort post geometry. Kept free of engine types so tests link it standalone.

#pragma once

#include <algorithm>
#include <cstdlib>

namespace HealerTriage
{

enum Kind : unsigned char
{
	KIND_NONE = 0,
	KIND_ORGANIC = 1 << 0,
	KIND_MECHANICAL = 1 << 1,
	KIND_TIBERIUM_ORGANIC = 1 << 2,
};

struct Patient
{
	int Strength = 0;
	int MaxStrength = 1;
	int DistanceLeptons = 0;
	int WeaponRangeLeptons = 256;
	int Cost = 0;
	int VeteranRank = 0;
	bool IsConditionRed = false;
	bool IsConditionYellow = false;
	bool Engaged = false;
	bool OnDamagingHazard = false;
};

struct Point
{
	int X = 0;
	int Y = 0;
};

struct MemberSample
{
	Point Position;
	bool HasThreat = false;
	Point Threat;
	bool HasHeading = false;
	Point Heading;
};

constexpr int LEPTONS_PER_CELL = 256;
constexpr int COHORT_CLUSTER_LEPTONS = 18 * LEPTONS_PER_CELL;
constexpr int PREEMPT_RED_MARGIN = 2500;
constexpr int PREEMPT_YELLOW_MARGIN = 5500;
constexpr int PREEMPT_IN_RANGE_RED_MARGIN = 1500;


constexpr unsigned char Classify(bool negative_damage, bool has_warhead, bool affects_armor_none, bool affects_armor_heavy, bool shooter_is_infantry, bool tiberium_heal_only = false)
{
	if (!negative_damage) {
		return(KIND_NONE);
	}
	if (has_warhead) {
		unsigned char kind = KIND_NONE;
		if (affects_armor_none) {
			kind |= tiberium_heal_only ? KIND_TIBERIUM_ORGANIC : KIND_ORGANIC;
		}
		if (affects_armor_heavy) {
			kind |= KIND_MECHANICAL;
		}
		if (kind != KIND_NONE) {
			return(kind);
		}
	}
	return(shooter_is_infantry ? (tiberium_heal_only ? KIND_TIBERIUM_ORGANIC : KIND_ORGANIC) : KIND_MECHANICAL);
}


constexpr bool Treats_Infantry(unsigned char kind)
{
	return((kind & (KIND_ORGANIC | KIND_TIBERIUM_ORGANIC)) != 0);
}


constexpr bool Can_Treat_Kind(
	unsigned char kind,
	bool target_is_infantry,
	bool target_is_aircraft,
	bool target_considered_vehicle,
	bool target_not_underground,
	bool aircraft_altitude_ok,
	bool aircraft_on_building,
	bool target_tiberium_healable = false)
{
	if (kind == KIND_NONE) {
		return(false);
	}
	if (target_is_infantry) {
		if ((kind & KIND_ORGANIC) != 0) {
			return(true);
		}
		return((kind & KIND_TIBERIUM_ORGANIC) != 0 && target_tiberium_healable);
	}
	if (target_is_aircraft) {
		if ((kind & KIND_MECHANICAL) == 0) {
			return(false);
		}
		return(aircraft_altitude_ok && !aircraft_on_building);
	}
	return((kind & KIND_MECHANICAL) != 0 && target_considered_vehicle && target_not_underground);
}


constexpr int Patient_Score(Patient const & patient)
{
	int const max_strength = std::max(1, patient.MaxStrength);
	int const strength = std::clamp(patient.Strength, 0, max_strength);
	int const missing_permille = ((max_strength - strength) * 1000) / max_strength;
	if (missing_permille <= 0) {
		return(0);
	}

	int score = 10000 + missing_permille * 12;
	if (patient.IsConditionRed) {
		score += 8000;
	} else if (patient.IsConditionYellow) {
		score += 2500;
	}
	if (patient.Engaged) {
		score += 2000;
	}

	int const clamped_cost = std::clamp(patient.Cost, 0, 3000);
	score += (clamped_cost * 3) / 4;
	score += std::clamp(patient.VeteranRank, 0, 2) * 750;

	int const distance = std::max(0, patient.DistanceLeptons);
	int const range = std::max(0, patient.WeaponRangeLeptons);
	if (distance <= range) {
		score += 1500;
	}
	score -= std::min(9000, distance * 3);

	if (patient.OnDamagingHazard && distance > range) {
		score -= 9000;
	}
	return(std::max(1, score));
}


constexpr bool Should_Preempt(Patient const & current, int current_score, Patient const & challenger, int challenger_score)
{
	if (challenger_score <= current_score) {
		return(false);
	}
	bool const current_in_range = current.DistanceLeptons <= current.WeaponRangeLeptons;
	bool const challenger_in_range = challenger.DistanceLeptons <= challenger.WeaponRangeLeptons;

	if (current.IsConditionRed) {
		return(!current_in_range && challenger_in_range && challenger.IsConditionRed
			&& challenger_score >= current_score + PREEMPT_IN_RANGE_RED_MARGIN);
	}
	if (challenger.IsConditionRed) {
		return(challenger_score >= current_score + PREEMPT_RED_MARGIN);
	}
	if (!current.IsConditionYellow && challenger.IsConditionYellow && (challenger.Engaged || challenger_in_range)) {
		return(challenger_score >= current_score + PREEMPT_YELLOW_MARGIN);
	}
	return(false);
}


inline int Octile_Distance(Point a, Point b)
{
	long long const dx = std::llabs((long long)a.X - (long long)b.X);
	long long const dy = std::llabs((long long)a.Y - (long long)b.Y);
	long long const hi = std::max(dx, dy);
	long long const lo = std::min(dx, dy);
	long long const dist = hi + lo / 2;
	return(dist > 0x3FFFFFFFLL ? 0x3FFFFFFF : (int)dist);
}


inline int Integer_Sqrt64(long long value)
{
	if (value <= 0) {
		return(0);
	}
	long long x = value;
	long long y = (x + 1) / 2;
	while (y < x) {
		x = y;
		y = (x + value / x) / 2;
	}
	return(x > 0x3FFFFFFFLL ? 0x3FFFFFFF : (int)x);
}


// Picks the post `back_leptons` behind the escorted cohort, opposite the centroid of threats the
// cohort fights (or trailing behind the march destination while advancing unengaged). Distant
// outliers beyond `cluster_leptons` of the healer are left out when a nearer cohort cluster exists.
inline Point Compute_Escort_Post(
	Point healer,
	MemberSample const * samples,
	int count,
	int back_leptons,
	int cluster_leptons = COHORT_CLUSTER_LEPTONS)
{
	if (samples == nullptr || count <= 0) {
		return(healer);
	}

	int near_count = 0;
	for (int i = 0; i < count; i++) {
		if (Octile_Distance(healer, samples[i].Position) <= cluster_leptons) {
			near_count++;
		}
	}
	bool const filter_near = (near_count > 0 && near_count < count);

	long long sum_x = 0;
	long long sum_y = 0;
	int used = 0;
	long long threat_x = 0;
	long long threat_y = 0;
	int threat_count = 0;
	long long head_x = 0;
	long long head_y = 0;
	int head_count = 0;

	for (int i = 0; i < count; i++) {
		if (filter_near && Octile_Distance(healer, samples[i].Position) > cluster_leptons) {
			continue;
		}
		sum_x += samples[i].Position.X;
		sum_y += samples[i].Position.Y;
		used++;
		if (samples[i].HasThreat) {
			threat_x += samples[i].Threat.X;
			threat_y += samples[i].Threat.Y;
			threat_count++;
		}
		if (samples[i].HasHeading) {
			head_x += samples[i].Heading.X;
			head_y += samples[i].Heading.Y;
			head_count++;
		}
	}

	if (used <= 0) {
		return(healer);
	}

	Point const center{(int)(sum_x / used), (int)(sum_y / used)};
	Point away_from = center;
	bool has_direction = false;
	if (threat_count > 0) {
		away_from = Point{(int)(threat_x / threat_count), (int)(threat_y / threat_count)};
		has_direction = true;
	} else if (head_count > 0) {
		away_from = Point{(int)(head_x / head_count), (int)(head_y / head_count)};
		has_direction = true;
	}

	if (!has_direction || back_leptons <= 0) {
		return(center);
	}

	long long const dx = (long long)away_from.X - (long long)center.X;
	long long const dy = (long long)away_from.Y - (long long)center.Y;
	int const length = Integer_Sqrt64(dx * dx + dy * dy);
	if (length <= 0) {
		return(center);
	}

	return(Point{
		(int)(center.X - (dx * back_leptons) / length),
		(int)(center.Y - (dy * back_leptons) / length)
	});
}

}
