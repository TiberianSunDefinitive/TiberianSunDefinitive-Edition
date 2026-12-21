/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Animation timing, MiddleFrame scheduling, event spawning, crater, visibility, and particle helpers (#299, #300, #301, #317, #340, #341, #344).

#pragma once

#include <algorithm>
#include <vector>

namespace AnimExt {

inline int Parse_Damage_Rate(int ini_rate, int ticks_per_minute)
{
	if (ini_rate < 0) {
		return(-1);
	}
	if (ini_rate == 0) {
		return(0);
	}
	return(std::max(1, ticks_per_minute / ini_rate));
}

inline int Effective_Damage_Delay(int damage_delay, int visual_rate)
{
	return(damage_delay < 0 ? visual_rate : damage_delay);
}

inline int Sanitize_Explosion_Damage(int damage)
{
	return(damage > 0 ? damage : 0);
}

inline bool Should_Trigger_Middle_Explosion(int explosion_damage, bool has_warhead)
{
	return(explosion_damage > 0 && has_warhead);
}

template<typename GetterFn>
inline int List_Value_Or(int index, int count, GetterFn && getter, int fallback)
{
	return((index >= 0 && index < count) ? getter(index) : fallback);
}

template<typename PickFn>
inline int Resolve_Child_Count(bool has_explicit_count, int explicit_count, int min_count, int max_count, PickFn && pick_inclusive)
{
	if (has_explicit_count) {
		return(std::max(0, explicit_count));
	}
	int const lo = std::max(0, std::min(min_count, max_count));
	int const hi = std::max(0, std::max(min_count, max_count));
	if (lo == hi) {
		return(lo);
	}
	return(pick_inclusive(lo, hi));
}

inline int Resolve_Child_Delay(int raw_delay, int parent_rate)
{
	if (raw_delay <= 0) {
		return(0);
	}
	return(parent_rate > 0 ? raw_delay * parent_rate : raw_delay);
}

inline std::vector<int> Sanitize_Raw_Middle_Frames(std::vector<int> const & raw)
{
	std::vector<int> out;
	out.reserve(raw.size());
	for (int value : raw) {
		if (value < -1) {
			continue;
		}
		if (std::find(out.begin(), out.end(), value) == out.end()) {
			out.push_back(value);
		}
	}
	return(out);
}

inline std::vector<int> Resolve_Middle_Frames(std::vector<int> const & raw, int usable_frame_count)
{
	std::vector<int> out;
	out.reserve(raw.size());
	for (int value : raw) {
		int frame = value;
		if (value == -1) {
			if (usable_frame_count <= 0) {
				continue;
			}
			frame = usable_frame_count / 2;
		}
		if (frame < 0) {
			continue;
		}
		if (usable_frame_count > 0 && frame >= usable_frame_count) {
			continue;
		}
		out.push_back(frame);
	}
	std::sort(out.begin(), out.end());
	out.erase(std::unique(out.begin(), out.end()), out.end());
	return(out);
}

inline bool Should_Fire_Start_Middle(bool has_explicit, std::vector<int> const & resolved, int legacy_biggest, bool frame_zero_already_fired)
{
	if (frame_zero_already_fired) {
		return(false);
	}
	if (!has_explicit) {
		return(legacy_biggest == 0);
	}
	return(std::binary_search(resolved.begin(), resolved.end(), 0));
}

inline bool Should_Fire_Step_Middle(bool has_explicit, std::vector<int> const & resolved, int legacy_biggest, int current_frame, int last_middle_frame, bool is_bouncing)
{
	if (is_bouncing) {
		return(false);
	}
	if (!has_explicit) {
		return(legacy_biggest > 0 && current_frame == legacy_biggest);
	}
	return(current_frame > 0 && current_frame != last_middle_frame && std::binary_search(resolved.begin(), resolved.end(), current_frame));
}

inline int Updated_Last_Middle_Frame(int current_frame, int previous_last_middle_frame, bool fired_this_step)
{
	if (fired_this_step) {
		return(current_frame);
	}
	if (current_frame != previous_last_middle_frame) {
		return(-1);
	}
	return(previous_last_middle_frame);
}

inline int Resolve_Middle_Rect_Frame(bool has_explicit, int event_frame, int legacy_biggest, int shape_frame_count)
{
	int const frame = has_explicit ? event_frame : legacy_biggest;
	return((frame >= 0 && frame < shape_frame_count) ? frame : -1);
}

struct CraterParams {
	int Width = 30;
	int Height = 30;
	bool Large = false;
};

inline CraterParams Resolve_Crater_Params(bool force_big_craters, int frame_width, int frame_height)
{
	return(force_big_craters ? CraterParams{300, 300, true} : CraterParams{frame_width, frame_height, false});
}

inline bool Should_Hide_For_Tiberium(bool hide_if_no_tiberium, bool has_cell, int cell_tiberium_value)
{
	return(hide_if_no_tiberium && (!has_cell || cell_tiberium_value <= 0));
}

inline int Sanitize_Particle_Count(int count)
{
	return(count > 0 ? count : 0);
}

inline bool Is_Gas_System_Compatible_Behavior(int behavior, int behavior_gas, int behavior_weakgas, int behavior_smoke)
{
	return(behavior == behavior_gas || behavior == behavior_weakgas || behavior == behavior_smoke);
}

inline bool Should_Spawn_Middle_Particles(bool has_gas_system, bool has_particle_type, bool compatible_behavior, int num_particles)
{
	return(has_gas_system && has_particle_type && compatible_behavior && num_particles > 0);
}

}
