#pragma once

#include <array>
#include <span>

namespace UpgradePreq {

struct HostSnapshot {
	bool InLimbo = false;
	bool SameHouse = false;
	bool IsOn = false;
	bool Deconstructing = false;
	std::array<int, 3> UpgradeIds = { -1, -1, -1 };
};

inline bool Is_Eligible_Host(bool in_limbo, bool same_house, bool is_on, bool deconstructing)
{
	return !in_limbo && same_house && is_on && !deconstructing;
}

inline bool Has_Installed_Upgrade(std::span<HostSnapshot const> hosts, int required_upgrade_id)
{
	if (required_upgrade_id < 0) {
		return false;
	}
	for (HostSnapshot const & host : hosts) {
		if (!Is_Eligible_Host(host.InLimbo, host.SameHouse, host.IsOn, host.Deconstructing)) {
			continue;
		}
		for (int id : host.UpgradeIds) {
			if (id == required_upgrade_id) {
				return true;
			}
		}
	}
	return false;
}

inline bool Is_Aux_Building_Satisfied(
	bool has_aux,
	bool aux_is_upgrade,
	int active_building_count,
	bool has_installed_upgrade)
{
	if (!has_aux) {
		return true;
	}
	if (aux_is_upgrade) {
		return has_installed_upgrade;
	}
	return active_building_count > 0;
}

}
