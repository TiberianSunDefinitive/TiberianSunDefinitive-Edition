#pragma once

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>

namespace IronCurtain {

inline constexpr int FRAMES_PER_MINUTE = 900;
inline constexpr int DEFAULT_DURATION = 675;
inline constexpr int DEFAULT_RECHARGE_FRAMES = 9900;
inline constexpr int DEFAULT_FLASH_RATE = 8;
inline constexpr int DEFAULT_INTENSITY_MULTIPLIER = 50;
inline constexpr std::array<int, 8> DEFAULT_PULSE_TABLE = {-16, -15, -14, -13, -12, -13, -14, -15};

inline int Clamp_Duration(int frames)
{
	return(frames > 0 ? frames : 0);
}

inline int Parse_Recharge_Frames(double minutes, int current_frames)
{
	if (!std::isfinite(minutes) || minutes < 0.0) {
		return(current_frames);
	}
	if (minutes == 0.0) {
		return(0);
	}
	double const scaled = minutes * static_cast<double>(FRAMES_PER_MINUTE);
	double const clamped = std::clamp(scaled, 0.0, static_cast<double>(INT_MAX));
	return(static_cast<int>(std::llround(clamped)));
}

inline bool Can_House_Activate(int recharge_remaining, bool has_power, bool owns_building, bool forced)
{
	if (forced) {
		return(true);
	}
	return(recharge_remaining <= 0 && has_power && owns_building);
}

inline bool Should_Block_Damage(bool is_protected, int damage, bool forced)
{
	return(is_protected && damage > 0 && !forced);
}

inline bool Should_Auto_Protect(
	bool is_priority_target,
	bool is_protected,
	int effective_damage,
	bool forced,
	int strength,
	int max_strength,
	double condition_yellow,
	bool house_can_activate)
{
	if (!is_priority_target || is_protected || forced || effective_damage <= 0 || !house_can_activate) {
		return(false);
	}
	if (max_strength <= 0 || strength <= 0) {
		return(false);
	}
	double const remaining_ratio = static_cast<double>(strength - effective_damage) / static_cast<double>(max_strength);
	return(remaining_ratio <= condition_yellow);
}

inline int Activate_Duration(int current_remaining, int duration_frames)
{
	int const clamped = Clamp_Duration(duration_frames);
	return(clamped > current_remaining ? clamped : current_remaining);
}

inline int Tick_Timer(int remaining)
{
	return(remaining > 0 ? remaining - 1 : 0);
}

inline int Apply_Pulse_Brightness(
	int base_brightness,
	int remaining_frames,
	int flash_rate,
	int intensity_multiplier,
	int const * pulse_table,
	int pulse_count)
{
	if (remaining_frames <= 0 || pulse_table == nullptr || pulse_count <= 0) {
		return(base_brightness);
	}
	int const rate = (flash_rate > 0) ? flash_rate : 1;
	int const phase = (remaining_frames / rate) % pulse_count;
	long long const delta = static_cast<long long>(pulse_table[phase]) * static_cast<long long>(intensity_multiplier);
	long long const combined = static_cast<long long>(base_brightness) + delta;
	return(static_cast<int>(std::clamp<long long>(combined, 0, 2000)));
}

enum class TriggerOutcome {
	RefusedNoHouse,
	RefusedNotReady,
	Applied,
};

struct TriggerDecision {
	TriggerOutcome Outcome;
	bool ShouldRestartRecharge;
	bool ShouldProtectAttached;
};

inline TriggerDecision Decide_Trigger_Action(
	bool has_house,
	int recharge_remaining,
	bool has_power,
	bool owns_building,
	bool forced)
{
	if (!has_house) {
		if (!forced) {
			return(TriggerDecision{TriggerOutcome::RefusedNoHouse, false, false});
		}
		return(TriggerDecision{TriggerOutcome::Applied, false, true});
	}
	if (!Can_House_Activate(recharge_remaining, has_power, owns_building, forced)) {
		return(TriggerDecision{TriggerOutcome::RefusedNotReady, false, false});
	}
	return(TriggerDecision{TriggerOutcome::Applied, true, true});
}

}
