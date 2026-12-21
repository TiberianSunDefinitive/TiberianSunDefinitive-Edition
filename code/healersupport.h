#pragma once

#include <cstdint>
#include <span>

namespace HealerSupport {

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
