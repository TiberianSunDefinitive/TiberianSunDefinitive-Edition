/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Multi-engineer capture threshold, damage calculation, and rules normalization.

#pragma once

#include <algorithm>

namespace EngineerMulti {

inline constexpr float DEFAULT_CAPTURE_LEVEL = 0.25f;
inline constexpr float DEFAULT_DAMAGE = 1.0f / 3.0f;


/// <summary>
/// Reports whether an engineer should damage rather than immediately capture a structure under
/// the Multi-Engineer rule. Indestructible targets are never eligible for pre-capture damage.
/// </summary>
inline bool Should_Damage(bool multi_engineer, bool indestructible, double health_ratio, float capture_level)
{
	return multi_engineer && !indestructible && health_ratio > static_cast<double>(capture_level);
}


/// <summary>
/// Computes Multi-Engineer damage from EngineerDamage= while leaving at least half of
/// EngineerCaptureLevel= HP so engineers wear a structure into capture range without destroying it.
/// </summary>
inline int Damage_Amount(int strength, int max_strength, float capture_level, float engineer_damage)
{
	if (strength <= 0 || max_strength <= 0 || engineer_damage <= 0.0f) {
		return 0;
	}
	int const floor_hp = static_cast<int>(static_cast<double>(max_strength) * (static_cast<double>(capture_level) / 2.0));
	int const max_damage = std::max(0, strength - floor_hp);
	int const desired = static_cast<int>(static_cast<double>(max_strength) * static_cast<double>(engineer_damage));
	return std::min(desired, max_damage);
}


/// <summary>
/// Restores pre-Firestorm EngineerCaptureLevel and EngineerDamage if FIRESTRM.INI's unused
/// (1.0f, 0.0f) pair overwrote them without altering the rules INI object or its CRC.
/// </summary>
inline bool Normalize_Firestorm_Defaults(float before_capture, float before_damage, float & capture_level, float & engineer_damage)
{
	if (capture_level == 1.0f && engineer_damage == 0.0f) {
		capture_level = before_capture;
		engineer_damage = before_damage;
		return true;
	}
	return false;
}

}
