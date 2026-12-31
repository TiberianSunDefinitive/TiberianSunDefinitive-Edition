#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <span>

namespace HealerSupport {

inline constexpr int CARDINAL_CONTACT_LEPTONS = 300;
inline constexpr int DIAGONAL_CONTACT_LEPTONS = 400;

struct CellOffset {
	int DX = 0;
	int DY = 0;
};

constexpr bool Is_Crane_Repairer(bool is_unit, bool has_turret, bool negative_damage, bool use_spark_particles)
{
	return is_unit && !has_turret && negative_damage && use_spark_particles;
}

constexpr bool Should_Close_For_Contact(bool is_crane_repairer, bool stays_put, int distance_leptons)
{
	return is_crane_repairer && !stays_put && distance_leptons > CARDINAL_CONTACT_LEPTONS;
}

constexpr bool Should_Abort_Path_At_Range(bool is_crane_repairer, int distance_leptons, bool nav_is_contact_cell_and_clear)
{
	if (!is_crane_repairer) {
		return true;
	}
	if (distance_leptons <= CARDINAL_CONTACT_LEPTONS) {
		return true;
	}
	return !nav_is_contact_cell_and_clear;
}

// Orders the 4 cardinal or 4 diagonal neighbor offsets around (tx, ty) closest to (hx, hy) first.
inline std::array<CellOffset, 4> Order_Ring_Offsets(int hx, int hy, int tx, int ty, bool diagonal)
{
	std::array<CellOffset, 4> offsets = diagonal
		? std::array<CellOffset, 4>{ { { 1, 1 }, { 1, -1 }, { -1, 1 }, { -1, -1 } } }
		: std::array<CellOffset, 4>{ { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } } };
	auto dist_sq = [&](CellOffset const & o) -> int {
		int const dx = (tx + o.DX) - hx;
		int const dy = (ty + o.DY) - hy;
		return dx * dx + dy * dy;
	};
	std::stable_sort(offsets.begin(), offsets.end(), [&](CellOffset const & a, CellOffset const & b) {
		return dist_sq(a) < dist_sq(b);
	});
	return offsets;
}

// Picks a stationary tracked-hull heading (16-bit signed DirType::Facing) that swings a rear-mounted
// repair crane into full-contact reach: broadside (+-90 deg) from a cardinal cell, rear (+-165 deg)
// from a diagonal cell. Returns false when already in the working arc or outside contact range.
constexpr bool Crane_Hull_Desired_Facing(std::int16_t hull_facing, std::int16_t to_target_facing, int distance_leptons, std::int16_t & out_desired)
{
	int const diff = static_cast<int>(static_cast<std::int16_t>(to_target_facing - hull_facing));
	int const abs_diff = diff < 0 ? -diff : diff;
	if (distance_leptons <= CARDINAL_CONTACT_LEPTONS) {
		if (abs_diff >= 13653) {
			return false;
		}
		int const turn = (diff >= 0) ? -16384 : 16384;
		out_desired = static_cast<std::int16_t>(to_target_facing + turn);
		return true;
	}
	if (distance_leptons <= DIAGONAL_CONTACT_LEPTONS) {
		if (abs_diff >= 26396) {
			return false;
		}
		int const turn = (diff >= 0) ? -30037 : 30037;
		out_desired = static_cast<std::int16_t>(to_target_facing + turn);
		return true;
	}
	return false;
}

struct Candidate {
	int ObjectId = -1;
	int X = 0;
	int Y = 0;
	bool IsSelf = false;
	bool IsActive = false;
	bool IsDown = false;
	bool InLimbo = false;
	bool SameHouse = false;
	bool IsBuilding = false;
	bool IsWeaponEquipped = false;
	int CombatDamage = 0;
};

inline bool Is_Eligible_Combatant(Candidate const & c)
{
	return !c.IsSelf
		&& c.IsActive
		&& c.IsDown
		&& !c.InLimbo
		&& c.SameHouse
		&& !c.IsBuilding
		&& c.IsWeaponEquipped
		&& c.CombatDamage > 0;
}

inline int Select_Guard_Target_Index(int healer_x, int healer_y, std::span<Candidate const> candidates)
{
	int best_index = -1;
	std::uint64_t best_dist_sq = 0;
	int best_id = 0;

	for (std::size_t i = 0; i < candidates.size(); ++i) {
		Candidate const & c = candidates[i];
		if (!Is_Eligible_Combatant(c)) {
			continue;
		}
		std::int64_t const dx = static_cast<std::int64_t>(c.X) - static_cast<std::int64_t>(healer_x);
		std::int64_t const dy = static_cast<std::int64_t>(c.Y) - static_cast<std::int64_t>(healer_y);
		std::uint64_t const dist_sq = static_cast<std::uint64_t>(dx * dx) + static_cast<std::uint64_t>(dy * dy);

		if (best_index < 0
			|| dist_sq < best_dist_sq
			|| (dist_sq == best_dist_sq && c.ObjectId < best_id)) {
			best_index = static_cast<int>(i);
			best_dist_sq = dist_sq;
			best_id = c.ObjectId;
		}
	}
	return best_index;
}

}
