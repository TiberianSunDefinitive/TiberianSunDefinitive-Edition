#pragma once

#include <algorithm>
#include <cstdint>

namespace SpawnManager {

inline constexpr int MAX_SPAWN_COUNT = 32;
inline constexpr int DEFAULT_SPAWN_REGEN_RATE = 400;
inline constexpr int DEFAULT_SPAWN_RELOAD_RATE = 200;
inline constexpr int DEFAULT_LAUNCH_COOLDOWN = 9;
inline constexpr int DEFAULT_DOCK_DISTANCE = 192;

enum class NodeStatus : uint8_t {
	Idle = 0,
	TakeOff = 1,
	Preparing = 2,
	Attacking = 3,
	Returning = 4,
	Reloading = 5,
	Dead = 6,
};

enum class SlotAction : uint8_t {
	None = 0,
	Regenerated = 1,
	ReloadComplete = 2,
	OrderReturn = 3,
	DockNow = 4,
	MarkedDead = 5,
};

struct Config {
	bool HasSpawnType = false;
	int SpawnCount = 0;
	int RegenRate = DEFAULT_SPAWN_REGEN_RATE;
	int ReloadRate = DEFAULT_SPAWN_RELOAD_RATE;
	int MaxRandomOffset = 0;
};

struct ValidatedConfig {
	bool Active = false;
	int SpawnCount = 0;
	int RegenRate = DEFAULT_SPAWN_REGEN_RATE;
	int ReloadRate = DEFAULT_SPAWN_RELOAD_RATE;
	int MaxRandomOffset = 0;
	bool WarnMissingType = false;
	bool WarnNonPositiveCount = false;
	bool WarnCountClamped = false;
	bool WarnBadRegen = false;
	bool WarnBadReload = false;
	bool WarnNegativeOffset = false;
};

inline ValidatedConfig Validate_Config(Config const & raw)
{
	ValidatedConfig out{};
	if (!raw.HasSpawnType && raw.SpawnCount == 0) {
		return(out);
	}
	if (!raw.HasSpawnType && raw.SpawnCount != 0) {
		out.WarnMissingType = true;
		out.WarnNonPositiveCount = (raw.SpawnCount <= 0);
		return(out);
	}
	if (raw.SpawnCount <= 0) {
		out.WarnNonPositiveCount = true;
		return(out);
	}

	out.Active = true;
	if (raw.SpawnCount > MAX_SPAWN_COUNT) {
		out.SpawnCount = MAX_SPAWN_COUNT;
		out.WarnCountClamped = true;
	} else {
		out.SpawnCount = raw.SpawnCount;
	}

	if (raw.RegenRate <= 0) {
		out.RegenRate = DEFAULT_SPAWN_REGEN_RATE;
		out.WarnBadRegen = true;
	} else {
		out.RegenRate = raw.RegenRate;
	}

	if (raw.ReloadRate <= 0) {
		out.ReloadRate = DEFAULT_SPAWN_RELOAD_RATE;
		out.WarnBadReload = true;
	} else {
		out.ReloadRate = raw.ReloadRate;
	}

	if (raw.MaxRandomOffset < 0) {
		out.MaxRandomOffset = 0;
		out.WarnNegativeOffset = true;
	} else {
		out.MaxRandomOffset = raw.MaxRandomOffset;
	}
	return(out);
}

struct SlotState {
	NodeStatus Status = NodeStatus::Idle;
	int Timer = 0;
};

struct LaunchOffset {
	int DX = 0;
	int DY = 0;
};

struct PipDisplay {
	int TotalPips = 0;
	int FilledPips = 0;
};

inline constexpr bool Is_Docked(NodeStatus status)
{
	return(status == NodeStatus::Idle || status == NodeStatus::Reloading);
}

inline int Count_Docked(SlotState const * slots, int count)
{
	if (slots == nullptr || count <= 0) {
		return(0);
	}
	int docked = 0;
	for (int i = 0; i < count; ++i) {
		if (Is_Docked(slots[i].Status)) {
			++docked;
		}
	}
	return(docked);
}

inline int Count_Ready(SlotState const * slots, int count)
{
	if (slots == nullptr || count <= 0) {
		return(0);
	}
	int ready = 0;
	for (int i = 0; i < count; ++i) {
		if (slots[i].Status == NodeStatus::Idle) {
			++ready;
		}
	}
	return(ready);
}

inline int Pick_Next_Launch_Slot(SlotState const * slots, int count)
{
	if (slots == nullptr || count <= 0) {
		return(-1);
	}
	for (int i = 0; i < count; ++i) {
		if (slots[i].Status == NodeStatus::Idle) {
			return(i);
		}
	}
	return(-1);
}

inline constexpr bool Can_Launch_Now(
	bool has_target,
	bool owner_active,
	bool owner_in_limbo,
	bool owner_immobilized,
	bool ion_storm_active,
	bool spawn_ion_sensitive,
	int launch_cooldown)
{
	return(has_target && owner_active && !owner_in_limbo && !owner_immobilized && !(ion_storm_active && spawn_ion_sensitive) && launch_cooldown <= 0);
}

inline LaunchOffset Compute_Launch_Offset(int max_random_offset, int rand_x, int rand_y)
{
	if (max_random_offset <= 0) {
		return(LaunchOffset{0, 0});
	}
	uint32_t const span = static_cast<uint32_t>(max_random_offset) * 2u + 1u;
	uint32_t const ux = static_cast<uint32_t>(rand_x) % span;
	uint32_t const uy = static_cast<uint32_t>(rand_y) % span;
	return(LaunchOffset{
		static_cast<int>(ux) - max_random_offset,
		static_cast<int>(uy) - max_random_offset,
	});
}

inline SlotAction Tick_Slot(
	SlotState & slot,
	int regen_rate,
	int reload_rate,
	bool aircraft_alive,
	bool aircraft_in_limbo,
	bool has_target,
	bool aircraft_out_of_ammo,
	bool within_dock_range,
	bool owner_immobilized)
{
	int const safe_regen = (regen_rate > 0) ? regen_rate : DEFAULT_SPAWN_REGEN_RATE;
	switch (slot.Status) {
		case NodeStatus::Dead:
			if (!owner_immobilized) {
				--slot.Timer;
				if (slot.Timer <= 0) {
					slot.Status = NodeStatus::Idle;
					slot.Timer = 0;
					return(SlotAction::Regenerated);
				}
			}
			return(SlotAction::None);

		case NodeStatus::Reloading:
			if (!owner_immobilized) {
				--slot.Timer;
				if (slot.Timer <= 0) {
					slot.Status = NodeStatus::Idle;
					slot.Timer = 0;
					return(SlotAction::ReloadComplete);
				}
			}
			return(SlotAction::None);

		case NodeStatus::Idle:
			return(SlotAction::None);

		case NodeStatus::TakeOff:
		case NodeStatus::Preparing:
			if (!aircraft_alive) {
				slot.Status = NodeStatus::Dead;
				slot.Timer = safe_regen;
				return(SlotAction::MarkedDead);
			}
			if (!has_target) {
				slot.Status = NodeStatus::Returning;
				return(SlotAction::OrderReturn);
			}
			slot.Status = NodeStatus::Attacking;
			return(SlotAction::None);

		case NodeStatus::Attacking:
			if (!aircraft_alive) {
				slot.Status = NodeStatus::Dead;
				slot.Timer = safe_regen;
				return(SlotAction::MarkedDead);
			}
			if (aircraft_out_of_ammo || !has_target || owner_immobilized) {
				slot.Status = NodeStatus::Returning;
				return(SlotAction::OrderReturn);
			}
			return(SlotAction::None);

		case NodeStatus::Returning:
			if (!aircraft_alive) {
				slot.Status = NodeStatus::Dead;
				slot.Timer = safe_regen;
				return(SlotAction::MarkedDead);
			}
			if (aircraft_in_limbo || (!owner_immobilized && within_dock_range)) {
				if (reload_rate > 0) {
					slot.Status = NodeStatus::Reloading;
					slot.Timer = reload_rate;
				} else {
					slot.Status = NodeStatus::Idle;
					slot.Timer = 0;
				}
				return(SlotAction::DockNow);
			}
			return(SlotAction::None);

		default:
			return(SlotAction::None);
	}
}

inline bool Recall_On_Stop(SlotState & slot)
{
	if (slot.Status == NodeStatus::TakeOff || slot.Status == NodeStatus::Preparing || slot.Status == NodeStatus::Attacking) {
		slot.Status = NodeStatus::Returning;
		return(true);
	}
	return(false);
}

inline void Mark_Destroyed(SlotState & slot, int regen_rate)
{
	slot.Status = NodeStatus::Dead;
	slot.Timer = (regen_rate > 0) ? regen_rate : DEFAULT_SPAWN_REGEN_RATE;
}

inline constexpr PipDisplay Pip_Display(int spawn_count, int docked_count)
{
	int const total = std::clamp(spawn_count, 0, MAX_SPAWN_COUNT);
	int const filled = std::clamp(docked_count, 0, total);
	return(PipDisplay{total, filled});
}

inline constexpr bool Is_Spawn_Ion_Sensitive(
	bool spawner_weapon_ion_sensitive,
	bool spawn_weapon_ion_sensitive,
	bool spawn_locomotor_ion_sensitive)
{
	return(spawner_weapon_ion_sensitive || spawn_weapon_ion_sensitive || spawn_locomotor_ion_sensitive);
}

inline constexpr bool Can_Spawner_Weapon_Fire(
	bool has_weapon,
	bool is_spawner_weapon,
	bool has_spawner_config,
	bool ion_storm_active,
	bool spawn_ion_sensitive,
	bool has_ready_or_active_slot)
{
	if (!has_weapon) {
		return(false);
	}
	if (!is_spawner_weapon) {
		return(true);
	}
	return(has_spawner_config && !(ion_storm_active && spawn_ion_sensitive) && has_ready_or_active_slot);
}

}
