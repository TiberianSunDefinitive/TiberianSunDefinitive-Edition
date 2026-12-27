/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure-C++ selection status classification and badge selection for infantry and vehicles
// in the FieldHUD selection well (BAR_SELECTION) and multi-select #squad strip (hud.cpp).
// Read-only presentation logic with no Win32, bgfx, or engine-class dependencies so unit
// tests can verify every state, combination, and priority rule directly.

#pragma once

#include "mission.hh"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace HudUnitStatus {

enum StatusBit : uint8_t {
	BIT_NONE           = 0u,
	BIT_ATTACKING      = 1u << 0,
	BIT_PRONE          = 1u << 1,
	BIT_MOVING         = 1u << 2,
	BIT_HOLDING_GROUND = 1u << 3,
	BIT_HEALING        = 1u << 4,
	BIT_HARVESTING     = 1u << 5,
};

enum StatusKind : int {
	STATUS_NONE           = -1,
	STATUS_ATTACKING      = 0,
	STATUS_PRONE          = 1,
	STATUS_MOVING         = 2,
	STATUS_HOLDING_GROUND = 3,
	STATUS_HEALING        = 4,
	STATUS_HARVESTING     = 5,
	STATUS_COUNT          = 6,
};

// Maximum simultaneous badges drawn on one cameo tile or selection well.
inline constexpr int MAX_BADGES = 2;

// Canonical display priority (highest urgency first -> rightmost anchor badge).
inline constexpr StatusKind PRIORITY_ORDER[STATUS_COUNT] = {
	STATUS_ATTACKING,
	STATUS_HEALING,
	STATUS_HARVESTING,
	STATUS_MOVING,
	STATUS_HOLDING_GROUND,
	STATUS_PRONE,
};

// Slot offset in HUD_ICONS_CLASSIC.PNG (1024x768, 8x6 grid; slots 42..47).
inline constexpr int ICON_SLOT_BASE = 42;

inline constexpr uint8_t Bit_Of(StatusKind kind)
{
	return (kind >= 0 && kind < STATUS_COUNT) ? static_cast<uint8_t>(1u << kind) : BIT_NONE;
}

inline constexpr int Priority_Rank(StatusKind kind)
{
	for (int i = 0; i < STATUS_COUNT; ++i) {
		if (PRIORITY_ORDER[i] == kind) return i;
	}
	return STATUS_COUNT;
}

inline constexpr int Studio_Slot(StatusKind kind)
{
	return (kind >= 0 && kind < STATUS_COUNT) ? (ICON_SLOT_BASE + static_cast<int>(kind)) : -1;
}

inline constexpr unsigned Accent_Rgb(StatusKind kind)
{
	switch (kind) {
		case STATUS_ATTACKING:      return 0xFF5238u;
		case STATUS_PRONE:          return 0xE5AE38u;
		case STATUS_MOVING:         return 0x62E656u;
		case STATUS_HOLDING_GROUND: return 0xF1B238u;
		case STATUS_HEALING:        return 0xFF4C44u;
		case STATUS_HARVESTING:     return 0x4AD95Au;
		default:                    return 0xC7CCBFu;
	}
}

inline constexpr char const * Label(StatusKind kind)
{
	switch (kind) {
		case STATUS_ATTACKING:      return "Attacking";
		case STATUS_PRONE:          return "Prone";
		case STATUS_MOVING:         return "Moving";
		case STATUS_HOLDING_GROUND: return "Holding ground";
		case STATUS_HEALING:        return "Healing";
		case STATUS_HARVESTING:     return "Harvesting";
		default:                    return "";
	}
}

/// <summary>
/// Cameo stem suffix for state-swapping animated selection cameos (Cameos\<STEM><SUFFIX>_ANIM.DDS).
/// </summary>
inline constexpr char const * Cameo_Suffix(StatusKind kind)
{
	switch (kind) {
		case STATUS_ATTACKING:      return "_ATK";
		case STATUS_PRONE:          return "_PRONE";
		case STATUS_MOVING:         return "_MOVE";
		case STATUS_HOLDING_GROUND: return "_HOLD";
		case STATUS_HEALING:        return "_HEAL";
		case STATUS_HARVESTING:     return "_HARV";
		default:                    return "";
	}
}

struct UnitFacts {
	bool IsInfantry = false;
	bool IsVehicle = false;
	bool IsAircraft = false;
	int Mission = MISSION_NONE;
	bool HasTarCom = false;
	bool TarComIsAlly = false;
	bool IsHealer = false;
	bool IsProne = false;
	bool IsHoldingProne = false;
	bool IsHoldingGround = false;
	bool HasNavCom = false;
	bool LocoMoving = false;
	bool HasThrottle = false;
	bool IsHarvester = false;
	bool IsHarvestingFlag = false;
	bool IsDumping = false;
	bool IsDamaged = false;
	bool IsYellowOrWorse = false;
	int TechHealIndicator = 0;
	bool DockedAtRepairBay = false;
	bool SelfHealing = false;
	bool TiberiumHealing = false;
};

/// <summary>
/// Returns a bitmask of active StatusBit flags for a single infantryman, vehicle, or aircraft.
/// Buildings and idle units return BIT_NONE so HUD tiles stay uncluttered.
/// </summary>
inline uint8_t Classify(UnitFacts const & f)
{
	if (!(f.IsInfantry || f.IsVehicle || f.IsAircraft)) {
		return BIT_NONE;
	}

	uint8_t mask = BIT_NONE;

	bool const harvesting = f.IsHarvester && (
		f.Mission == MISSION_HARVEST
		|| f.Mission == MISSION_RETURN
		|| f.IsHarvestingFlag
		|| (f.Mission == MISSION_UNLOAD && f.IsDumping)
	);
	if (harvesting) {
		mask |= BIT_HARVESTING;
	}

	bool const healing_ally = f.IsHealer && f.HasTarCom && f.TarComIsAlly;
	bool const being_healed =
		f.Mission == MISSION_REPAIR
		|| (f.IsDamaged && (
			f.TechHealIndicator != 0
			|| f.DockedAtRepairBay
			|| (f.SelfHealing && f.IsYellowOrWorse)
			|| f.TiberiumHealing
		));
	if (healing_ally || being_healed) {
		mask |= BIT_HEALING;
	}

	bool const attacking = !healing_ally && (
		(!f.IsHealer && (f.Mission == MISSION_ATTACK || f.HasTarCom))
		|| (f.IsHealer && f.HasTarCom && !f.TarComIsAlly)
	);
	if (attacking) {
		mask |= BIT_ATTACKING;
	}

	bool const move_mission =
		f.Mission == MISSION_MOVE
		|| f.Mission == MISSION_QMOVE
		|| f.Mission == MISSION_RETREAT
		|| f.Mission == MISSION_PATROL
		|| f.Mission == MISSION_ENTER
		|| f.Mission == MISSION_CAPTURE
		|| f.Mission == MISSION_SABOTAGE;
	bool const phys_moving = f.LocoMoving || f.HasThrottle || f.HasNavCom;
	bool const moving = !harvesting && !f.DockedAtRepairBay && f.Mission != MISSION_REPAIR
		&& (move_mission || (phys_moving && f.Mission != MISSION_ATTACK));
	if (moving) {
		mask |= BIT_MOVING;
	}

	if (f.IsHoldingGround) {
		mask |= BIT_HOLDING_GROUND;
	}

	if (f.IsInfantry && (f.IsProne || f.IsHoldingProne)) {
		mask |= BIT_PRONE;
	}

	return mask;
}

struct BadgeList {
	int Count = 0;
	StatusKind Kinds[MAX_BADGES] = { STATUS_NONE, STATUS_NONE };

	unsigned Pack_Key(void) const
	{
		unsigned const a = (Count > 0 && Kinds[0] >= 0) ? static_cast<unsigned>(Kinds[0] + 1) : 0u;
		unsigned const b = (Count > 1 && Kinds[1] >= 0) ? static_cast<unsigned>(Kinds[1] + 1) : 0u;
		return (a & 0xFu) | ((b & 0xFu) << 4);
	}
};

/// <summary>
/// Picks up to MAX_BADGES status icons for a single unit bitmask in canonical priority order
/// (Kinds[0] is highest priority and sits in the rightmost anchor slot).
/// </summary>
inline BadgeList Pick_Badges(uint8_t mask)
{
	BadgeList out;
	for (int i = 0; i < STATUS_COUNT && out.Count < MAX_BADGES; ++i) {
		StatusKind const kind = PRIORITY_ORDER[i];
		if ((mask & Bit_Of(kind)) != 0u) {
			out.Kinds[out.Count++] = kind;
		}
	}
	return out;
}

/// <summary>
/// Picks up to MAX_BADGES representative badges for a multi-unit selection from per-status unit counts.
/// Chooses the most prevalent active statuses (breaking ties by tactical priority), then orders
/// the selected badges into canonical priority order so the most urgent state anchors rightmost.
/// </summary>
inline BadgeList Aggregate_Selection(int const counts[STATUS_COUNT])
{
	BadgeList out;
	if (counts == nullptr) {
		return out;
	}
	bool picked[STATUS_COUNT] = {};
	for (int slot = 0; slot < MAX_BADGES; ++slot) {
		StatusKind best = STATUS_NONE;
		int best_count = 0;
		for (int i = 0; i < STATUS_COUNT; ++i) {
			StatusKind const kind = PRIORITY_ORDER[i];
			if (picked[kind]) continue;
			if (counts[kind] > best_count) {
				best_count = counts[kind];
				best = kind;
			}
		}
		if (best == STATUS_NONE) break;
		picked[best] = true;
		out.Kinds[out.Count++] = best;
	}
	if (out.Count == 2 && Priority_Rank(out.Kinds[1]) < Priority_Rank(out.Kinds[0])) {
		std::swap(out.Kinds[0], out.Kinds[1]);
	}
	return out;
}

/// <summary>
/// Formats a unit's active status labels in priority order (e.g., "Attacking, Prone") for tooltips.
/// </summary>
inline std::string Format_Labels(uint8_t mask)
{
	std::string text;
	for (int i = 0; i < STATUS_COUNT; ++i) {
		StatusKind const kind = PRIORITY_ORDER[i];
		if ((mask & Bit_Of(kind)) == 0u) continue;
		if (!text.empty()) text += ", ";
		text += Label(kind);
	}
	return text;
}

/// <summary>
/// Returns ordered cameo stem candidates for a unit selection: state-specific variants first
/// (including combined _PRONE_ATK when prone and firing simultaneously), ending with base_stem.
/// Callers pick the first stem that exists on disk/archive for seamless state-swapping cameos.
/// </summary>
inline std::vector<std::string> Candidate_Cameo_Stems(std::string const & base_stem, BadgeList const & badges)
{
	std::vector<std::string> out;
	if (base_stem.empty()) {
		return out;
	}
	bool has_atk = false;
	bool has_prone = false;
	for (int i = 0; i < badges.Count; ++i) {
		if (badges.Kinds[i] == STATUS_ATTACKING) has_atk = true;
		if (badges.Kinds[i] == STATUS_PRONE) has_prone = true;
	}
	if (has_atk && has_prone) {
		out.push_back(base_stem + "_PRONE_ATK");
	}
	for (int i = 0; i < badges.Count; ++i) {
		char const * suffix = Cameo_Suffix(badges.Kinds[i]);
		if (suffix != nullptr && suffix[0] != '\0') {
			out.push_back(base_stem + suffix);
		}
	}
	out.push_back(base_stem);
	return out;
}

}	// namespace HudUnitStatus
