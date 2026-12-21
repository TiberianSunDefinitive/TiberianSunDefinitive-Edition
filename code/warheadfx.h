/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>

namespace WarheadFX {

inline constexpr int LEGACY_FLASH_MIN = 21;
inline constexpr int LEGACY_FLASH_MAX = 63;

inline double Sanitize_Light_Size(double raw) noexcept
{
	return (std::isfinite(raw) && raw > 0.0) ? std::min(raw, 1.0) : 0.0;
}

inline int Flash_Size(int damage, double combat_light_size) noexcept
{
	if (std::isfinite(combat_light_size) && combat_light_size > 0.0) {
		double const clamped = std::min(combat_light_size, 1.0);
		return std::clamp(static_cast<int>(std::lround(clamped * static_cast<double>(LEGACY_FLASH_MAX))), 0, LEGACY_FLASH_MAX);
	}
	damage *= 64;
	int size = damage >> 8;
	if (size >= LEGACY_FLASH_MAX) {
		size = LEGACY_FLASH_MAX;
	} else if (size <= LEGACY_FLASH_MIN) {
		size = LEGACY_FLASH_MIN;
	}
	return size;
}

inline constexpr bool Has_Screen_Shake(int x_lo, int x_hi, int y_lo, int y_hi) noexcept
{
	return x_lo != 0 || x_hi != 0 || y_lo != 0 || y_hi != 0;
}

}
