/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "pip.hh"

#include <algorithm>
#include <array>
#include <optional>

namespace PipStyle {

inline constexpr int MAX_DISPLAY_PIPS = 64;

// Order matches [AudioVisual] MaxPips=Ammo,Tiberium,Passengers,Power,Charge.
using GlobalMaxPips = std::array<int, 5>;
inline constexpr GlobalMaxPips DEFAULT_GLOBAL_MAX_PIPS{5, 5, 5, 10, 8};

inline void Apply_Global_Max_Pips(GlobalMaxPips & current, int const * values, int count) noexcept
{
	if (values == nullptr || count <= 0) {
		return;
	}
	int const limit = std::min(count, static_cast<int>(current.size()));
	for (int i = 0; i < limit; ++i) {
		if (values[i] >= 0) {
			current[static_cast<std::size_t>(i)] = std::clamp(values[i], 0, MAX_DISPLAY_PIPS);
		}
	}
}

inline constexpr std::optional<int> Parse_Type_Max_Pips(int raw) noexcept
{
	if (raw >= 0) {
		return std::clamp(raw, 0, MAX_DISPLAY_PIPS);
	}
	return std::nullopt;
}

inline constexpr int Resolve_Techno_Max_Pips(
	PipScaleType scale,
	std::optional<int> type_max_pips,
	GlobalMaxPips const & global,
	int max_ammo,
	int max_passengers,
	int pip_wrap) noexcept
{
	switch (scale) {
		case PIPSCALE_POWER:
			return type_max_pips.value_or(global[3]);

		case PIPSCALE_AMMO:
			if (pip_wrap > 0) {
				return std::max(0, max_ammo);
			}
			return std::min(std::max(0, max_ammo), type_max_pips.value_or(global[0]));

		case PIPSCALE_TIBERIUM:
			return type_max_pips.value_or(global[1]);

		case PIPSCALE_PASSENGERS:
			return std::min(std::max(0, max_passengers), type_max_pips.value_or(global[2]));

		case PIPSCALE_CHARGE:
			return type_max_pips.value_or(global[4]);

		default:
			return 0;
	}
}

inline constexpr int Resolve_Building_Max_Pips(
	PipScaleType scale,
	std::optional<int> type_max_pips,
	int width_cap,
	bool is_weeder,
	int weed_capacity,
	int capacity,
	int base_max_pips) noexcept
{
	int const safe_cap = std::max(0, width_cap);
	switch (scale) {
		case PIPSCALE_TIBERIUM:
			if (type_max_pips.has_value()) {
				return std::clamp(*type_max_pips, 0, safe_cap);
			}
			return std::clamp(is_weeder ? weed_capacity : capacity, 0, safe_cap);

		case PIPSCALE_POWER:
			if (type_max_pips.has_value()) {
				return std::clamp(*type_max_pips, 0, safe_cap);
			}
			return safe_cap;

		default:
			return base_max_pips;
	}
}

struct SpecialPipChoice {
	bool Draw = false;
	int Frame = -1;
	bool UseHdMedic = false;
};

inline constexpr SpecialPipChoice Resolve_Special_Pip(
	int special_pip_index,
	bool is_infantry,
	int combat_damage,
	int pip_shape_count,
	bool unit_ind_active) noexcept
{
	if (special_pip_index >= 0) {
		if (special_pip_index < pip_shape_count) {
			return SpecialPipChoice{
				true,
				special_pip_index,
				unit_ind_active && special_pip_index == static_cast<int>(PIP_MEDIC)
			};
		}
		return SpecialPipChoice{};
	}
	if (is_infantry && combat_damage < 0) {
		if (unit_ind_active) {
			return SpecialPipChoice{true, static_cast<int>(PIP_MEDIC), true};
		}
		if (static_cast<int>(PIP_MEDIC) < pip_shape_count) {
			return SpecialPipChoice{true, static_cast<int>(PIP_MEDIC), false};
		}
	}
	return SpecialPipChoice{};
}

}
