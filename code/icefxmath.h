/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure classification, hover-risk evaluation, tooltip wording, and animation envelopes for breakable ice presentation.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace IceFXMath {

enum class TileKind : uint8_t {
	None = 0,
	Intact,
	Cracked,
	Edge
};

enum class HoverRisk : uint8_t {
	None = 0,
	SafeIce,
	CrackedNeutral,
	WillCrack,
	ColumnBreak,
	WillBreak,
	WeaponCrack,
	WeaponBreak
};

struct SelectionProfile {
	int CrackingVehicleCount = 0;
	int BreakingVehicleCount = 0;
	bool HasIceBreakerWeapon = false;
	bool ForceAttack = false;
};

struct MarkVisual {
	uint8_t Red = 0;
	uint8_t Green = 0;
	uint8_t Blue = 0;
	float FillAlpha = 0.0f;
	float EdgeAlpha = 0.0f;
	bool Cross = false;
};

struct CellXY {
	int X = 0;
	int Y = 0;
};

namespace Look {
	inline constexpr int CRACK_POOL = 48;
	inline constexpr int BREAK_POOL = 32;
	inline constexpr int REFREEZE_POOL = 48;
	inline constexpr float CRACK_DURATION_S = 2.0f;
	inline constexpr float BREAK_DURATION_S = 5.4f;
	inline constexpr float REFREEZE_DURATION_S = 1.4f;
	inline constexpr float CRACK_FLASH_S = 0.34f;
	inline constexpr float BREAK_FLASH_S = 0.50f;
	inline constexpr float CRACK_SHAKE_S = 0.16f;
	inline constexpr float BREAK_SHAKE_S = 0.28f;
	inline constexpr float CRACK_LIGHT_REACH_LEPTONS = 320.0f;
	inline constexpr float BREAK_LIGHT_REACH_LEPTONS = 480.0f;
}

inline uint32_t Hash_U32(uint32_t x)
{
	x ^= x >> 16;
	x *= 0x7feb352du;
	x ^= x >> 15;
	x *= 0x846ca68bu;
	x ^= x >> 16;
	return x;
}

inline float Hash01(uint32_t seed, uint32_t salt)
{
	return static_cast<float>(Hash_U32(seed ^ (salt * 0x9e3779b9u)) & 0x00ffffffu) / 16777216.0f;
}

inline TileKind Classify_Tile(
	bool snow_theater,
	int ittype,
	int ice1_set,
	int ice2_set,
	int ice3_set,
	int ice_cracked,
	int ice_edge,
	int ice_count)
{
	if (!snow_theater || ittype < 0 || ice_cracked <= 0 || ice_edge <= ice_cracked || ice_count <= ice_edge) {
		return TileKind::None;
	}
	int const sets[3] = { ice1_set, ice2_set, ice3_set };
	for (int const base : sets) {
		if (base < 0) {
			continue;
		}
		int const off = ittype - base;
		if (off < 0 || off >= ice_count) {
			continue;
		}
		if (off < ice_cracked) {
			return TileKind::Intact;
		}
		if (off == ice_cracked) {
			return TileKind::Cracked;
		}
		return TileKind::Edge;
	}
	return TileKind::None;
}

inline HoverRisk Evaluate_Hover_Risk(TileKind tile, bool on_bridge, SelectionProfile const & sel)
{
	if (on_bridge || tile == TileKind::None || tile == TileKind::Edge) {
		return HoverRisk::None;
	}
	if (sel.ForceAttack && sel.HasIceBreakerWeapon) {
		return (tile == TileKind::Cracked) ? HoverRisk::WeaponBreak : HoverRisk::WeaponCrack;
	}
	if (tile == TileKind::Cracked) {
		if (sel.BreakingVehicleCount > 0 || sel.CrackingVehicleCount > 0) {
			return HoverRisk::WillBreak;
		}
		return HoverRisk::CrackedNeutral;
	}
	if (sel.BreakingVehicleCount > 0) {
		return HoverRisk::WillBreak;
	}
	if (sel.CrackingVehicleCount >= 2) {
		return HoverRisk::ColumnBreak;
	}
	if (sel.CrackingVehicleCount == 1) {
		return HoverRisk::WillCrack;
	}
	return HoverRisk::SafeIce;
}

inline bool Is_Active_Risk(HoverRisk risk)
{
	return risk == HoverRisk::WillCrack
		|| risk == HoverRisk::ColumnBreak
		|| risk == HoverRisk::WillBreak
		|| risk == HoverRisk::WeaponCrack
		|| risk == HoverRisk::WeaponBreak;
}

inline char const * Tooltip_Text(TileKind tile, HoverRisk risk)
{
	switch (risk) {
		case HoverRisk::SafeIce:
			return "Thin Ice";
		case HoverRisk::CrackedNeutral:
			return "Cracked Ice";
		case HoverRisk::WillCrack:
			return "Thin Ice (Cracks Under Weight)";
		case HoverRisk::ColumnBreak:
			return "Thin Ice (Breaks in Column)";
		case HoverRisk::WillBreak:
			return (tile == TileKind::Cracked) ? "Cracked Ice (Will Break)" : "Thin Ice (Will Break)";
		case HoverRisk::WeaponCrack:
			return "Thin Ice (Breakable)";
		case HoverRisk::WeaponBreak:
			return "Cracked Ice (Breaks on Hit)";
		case HoverRisk::None:
		default:
			return nullptr;
	}
}

inline char const * Cursor_Tag(TileKind tile, HoverRisk risk)
{
	switch (risk) {
		case HoverRisk::WillCrack:
			return "THIN ICE - CRACKS";
		case HoverRisk::ColumnBreak:
			return "THIN ICE - 2ND VEHICLE BREAKS";
		case HoverRisk::WillBreak:
			return (tile == TileKind::Cracked) ? "CRACKED ICE - BREAKS" : "THIN ICE - BREAKS";
		case HoverRisk::WeaponCrack:
			return "CRACK ICE";
		case HoverRisk::WeaponBreak:
			return "SHATTER ICE";
		case HoverRisk::SafeIce:
		case HoverRisk::CrackedNeutral:
		case HoverRisk::None:
		default:
			return nullptr;
	}
}

inline MarkVisual Mark_Style(HoverRisk risk, float pulse_01, bool reduce_flashes)
{
	float const p = reduce_flashes ? 0.5f : std::clamp(pulse_01, 0.0f, 1.0f);
	switch (risk) {
		case HoverRisk::WillBreak:
		case HoverRisk::WeaponBreak:
			return { 255, 68, 56, 0.20f + 0.14f * p, 0.78f + 0.18f * p, true };
		case HoverRisk::ColumnBreak:
			return { 255, 148, 42, 0.17f + 0.10f * p, 0.74f + 0.16f * p, false };
		case HoverRisk::WillCrack:
			return { 255, 204, 64, 0.14f + 0.08f * p, 0.68f + 0.16f * p, false };
		case HoverRisk::WeaponCrack:
			return { 112, 224, 255, 0.14f + 0.08f * p, 0.72f + 0.16f * p, false };
		case HoverRisk::CrackedNeutral:
			return { 235, 92, 82, 0.10f, 0.56f, false };
		case HoverRisk::SafeIce:
		case HoverRisk::None:
		default:
			return {};
	}
}

inline MarkVisual Nearby_Cracked_Style(float pulse_01, bool reduce_flashes)
{
	float const p = reduce_flashes ? 0.5f : std::clamp(pulse_01, 0.0f, 1.0f);
	return { 245, 76, 62, 0.11f + 0.07f * p, 0.54f + 0.14f * p, true };
}

inline unsigned Tag_RGB(HoverRisk risk)
{
	switch (risk) {
		case HoverRisk::WillBreak:
		case HoverRisk::WeaponBreak:
			return 0xff5a4cu;
		case HoverRisk::ColumnBreak:
			return 0xffa63cu;
		case HoverRisk::WillCrack:
			return 0xffd65cu;
		case HoverRisk::WeaponCrack:
			return 0x8ce8ffu;
		default:
			return 0xdce8f2u;
	}
}

inline int Unique_Break_Cells(CellXY const * in_cells, int in_count, CellXY * out_cells, int out_cap)
{
	if (in_cells == nullptr || in_count <= 0 || out_cells == nullptr || out_cap <= 0) {
		return 0;
	}
	int written = 0;
	for (int i = 0; i < in_count && written < out_cap; ++i) {
		bool dup = false;
		for (int j = 0; j < written; ++j) {
			if (out_cells[j].X == in_cells[i].X && out_cells[j].Y == in_cells[i].Y) {
				dup = true;
				break;
			}
		}
		if (!dup) {
			out_cells[written++] = in_cells[i];
		}
	}
	return written;
}

inline float Crack_Web_Alpha(float age_s)
{
	if (age_s < 0.0f || age_s >= Look::CRACK_DURATION_S) {
		return 0.0f;
	}
	float const rise = std::clamp(age_s / 0.08f, 0.0f, 1.0f);
	float const fade = std::clamp((Look::CRACK_DURATION_S - age_s) / 0.85f, 0.0f, 1.0f);
	return rise * fade;
}

inline float Crack_Flash_Strength(float age_s)
{
	if (age_s < 0.0f || age_s >= Look::CRACK_FLASH_S) {
		return 0.0f;
	}
	float const u = age_s / Look::CRACK_FLASH_S;
	return (1.0f - u) * (1.0f - u);
}

inline float Break_Flash_Strength(float age_s)
{
	if (age_s < 0.0f || age_s >= Look::BREAK_FLASH_S) {
		return 0.0f;
	}
	float const u = age_s / Look::BREAK_FLASH_S;
	return (1.0f - u) * (1.0f - u);
}

inline float Break_Floe_Alpha(float age_s)
{
	if (age_s < 0.0f || age_s >= Look::BREAK_DURATION_S) {
		return 0.0f;
	}
	float const rise = std::clamp(age_s / 0.08f, 0.0f, 1.0f);
	float const fade = std::clamp((Look::BREAK_DURATION_S - age_s) / 1.3f, 0.0f, 1.0f);
	return rise * fade;
}

inline float Break_Floe_Spread(float age_s)
{
	if (age_s <= 0.0f) {
		return 0.0f;
	}
	float const u = std::clamp(age_s / 1.45f, 0.0f, 1.0f);
	return 1.0f - (1.0f - u) * (1.0f - u);
}

inline float Refreeze_Alpha(float age_s)
{
	if (age_s < 0.0f || age_s >= Look::REFREEZE_DURATION_S) {
		return 0.0f;
	}
	float const u = age_s / Look::REFREEZE_DURATION_S;
	return std::sin(3.14159265f * u);
}

inline float Shake_Envelope(float age_s, float duration_s, float amplitude_px)
{
	if (age_s < 0.0f || duration_s <= 0.0f || age_s >= duration_s || amplitude_px <= 0.0f) {
		return 0.0f;
	}
	float const u = age_s / duration_s;
	return amplitude_px * (1.0f - u) * (1.0f - u);
}

}	// namespace IceFXMath
