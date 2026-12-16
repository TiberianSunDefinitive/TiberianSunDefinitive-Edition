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
#include <cstdint>

/*
 * Damage look of structures, bridges, walls and terrain objects in the GPU world view
 * (docs/gpu_damage_look.md). Pure functions of the state the simulation already keeps (an overlay
 * frame, a wall stage, a health ratio, an armor class); no engine types, nothing saved, nothing
 * the simulation reads. damagefx.cpp turns the results into sprite tags (fs_gpusprite.sc
 * Damage_Structure) and effects; tests/damagelook checks them.
 */
namespace DamageLook {

// The sprite shader's mode numbers (fs_gpusprite.sc Damage_Colour): 0 and 1 are the vehicle and infantry looks.
enum Material {
	MATERIAL_METAL = 0,
	MATERIAL_FLESH = 1,
	MATERIAL_CONCRETE = 2,
	MATERIAL_WOOD = 3,
	MATERIAL_ROCK = 4,
	MATERIAL_DECK = 5,		// Bridge deck: concrete over steel, with exposed rebar.
	MATERIAL_STEEL = 6		// Girders and trusses: rust, dents, bare steel.
};

// ObjectTypeClass::Armor values (armor.hh), repeated so this header stays free of engine types.
enum ArmorClass { ARMOR_NONE = 0, ARMOR_WOOD = 1, ARMOR_ALUMINUM = 2, ARMOR_STEEL = 3, ARMOR_CONCRETE = 4 };

// What an overlay or object is, for the material and the look's scale.
enum Kind {
	KIND_STRUCTURE = 0,
	KIND_BRIDGE_HIGH,
	KIND_BRIDGE_LOW,
	KIND_BRIDGE_HEAD,
	KIND_WALL,
	KIND_FENCE,
	KIND_TERRAIN,
	KIND_TREE
};

// Tuning constants (every value is a guess until seen on screen).
namespace Look {
	// Health to damage, as the building look has always done (damagefx.h DamageFxLook START_HEALTH / FULL_HEALTH).
	static constexpr float START_HEALTH = 0.95f;
	static constexpr float FULL_HEALTH = 0.10f;
	// Stage to strength: the first damaged stage already shows FIRST, the last reaches 1.
	static constexpr float STAGE_FIRST = 0.30f;
	// Bridges: how much of the deck's darkening a whole bridge keeps (age grime), so a repaired span does not look new.
	static constexpr float BRIDGE_GRIME = 0.0f;
	// Strength the structure look takes by kind, scaled to the object's size (a wall piece is a small sprite).
	static constexpr float SCALE_STRUCTURE = 1.00f;
	static constexpr float SCALE_BRIDGE = 1.05f;
	static constexpr float SCALE_WALL = 0.95f;
	static constexpr float SCALE_FENCE = 0.80f;
	static constexpr float SCALE_TERRAIN = 0.90f;
	static constexpr float SCALE_TREE = 0.70f;
	// Terrain objects: below this share of strength a tree or rock shows its first marks.
	static constexpr float TERRAIN_START = 0.97f;
	static constexpr float TERRAIN_FULL = 0.15f;
	// Cue codes carried in the sprite tag's p10.x (values 0 .. 5; a facing is 10 and above).
	static constexpr float CUE_NONE = 0.0f;
	static constexpr float CUE_SAG = 1.0f;			// The stage before collapse: a light dip and a slow flicker.
	static constexpr float CUE_BROKEN = 2.0f;		// A broken end: smouldering edges.
	// Stage change: dust and debris.
	static constexpr float CHANGE_LIFE_S = 1.6f;	// Seconds the dust hangs.
	static constexpr int CHANGE_PUFFS = 4;
	static constexpr int CHANGE_DEBRIS = 5;
	static constexpr float CHANGE_PUFF_A = 0.30f;	// Dust alpha at its start.
	static constexpr float CHANGE_DEBRIS_A = 0.80f;	// Chip alpha.
	static constexpr int MAX_CHANGES = 192;			// Stage changes remembered at once.
	// Recent hit scorch on walls and bridge cells: how long it stays, game frames.
	static constexpr int HIT_FRAMES = 60;
	// Smouldering broken ends.
	static constexpr float SMOULDER_GLOW_A = 0.35f;
	static constexpr float SMOULDER_SMOKE_A = 0.22f;
	static constexpr int MAX_SMOULDERS = 160;
	// How long the embers of a bridge end last after the stage that broke it, seconds; the last EMBER_FADE_S of it fade out.
	static constexpr float EMBER_LIFE_S = 20.0f;
	static constexpr float EMBER_FADE_S = 8.0f;
	// Persistent render-only bridge stress / blast scorch accumulation and neighbor spread (damagelook.h / damagefx.cpp).
	static constexpr float BRIDGE_STRESS_MAX = 1.15f;
	static constexpr float BRIDGE_SCORCH_MAX = 1.00f;
	static constexpr float BRIDGE_NEIGHBOR_STRESS_1 = 0.42f;
	static constexpr float BRIDGE_NEIGHBOR_STRESS_2 = 0.16f;
	static constexpr float BRIDGE_NEIGHBOR_SCORCH_1 = 0.35f;
	static constexpr float BRIDGE_NEIGHBOR_SCORCH_2 = 0.12f;
	static constexpr float BRIDGE_TRICKLE_MIN_STRESS = 0.45f;
	static constexpr int MAX_BRIDGE_SEGMENTS = 2048;
}

inline float Clamp01(float v)
{
	return std::min(1.0f, std::max(0.0f, v));
}

// Strength 0 .. 1 of a broken bridge end's embers, glow and smoke `age_seconds` after it broke: full, then fading out, then none.
inline float Ember_Level(float age_seconds)
{
	if (age_seconds <= Look::EMBER_LIFE_S - Look::EMBER_FADE_S) {
		return 1.0f;
	}
	return Clamp01((Look::EMBER_LIFE_S - age_seconds) / Look::EMBER_FADE_S);
}

// Damage 0 .. 1 from a health ratio (1 whole, 0 dead): nothing above start, full at full.
inline float Health_Strength(float ratio, float start = Look::START_HEALTH, float full = Look::FULL_HEALTH)
{
	return Clamp01((start - ratio) / (start - full));
}

/*
 * Damage 0 .. 1 of a stage counted from 0 (whole). last is the stage that has the most damage (a wall's
 * DamageLevels - 1; a bridge's broken stage). Stage 0 is clean; stage 1 shows STAGE_FIRST, the last stage 1, the
 * stages between spaced evenly.
 */
inline float Stage_Strength(int stage, int last)
{
	if (stage <= 0 || last <= 0) {
		return 0.0f;
	}
	if (stage >= last) {
		return 1.0f;
	}
	if (last == 1) {
		return 1.0f;
	}
	float const t = static_cast<float>(stage - 1) / static_cast<float>(last - 1);
	return Look::STAGE_FIRST + (1.0f - Look::STAGE_FIRST) * t;
}

// A bridge piece's decoded state.
struct BridgeLook
{
	int Stage;			// 0 whole, 1 one side broken, 2 both sides broken (the next hit collapses it), 3 an end left by a destroyed span.
	bool Sag;			// The stage before collapse.
	bool Broken;		// A broken end (edges smoulder) or a gap's remains.
};

static constexpr int HIGH_LAST_STAGE = 3;

/*
 * A high bridge deck piece by its OverlayData (overlay.hh OVERLAYDATA_BRIDGE_*): east-west 0 .. 8, north-south 9 .. 17.
 * 0-3 whole (four look-alike frames), 4-5 transition, 6 damaged, 7-8 end.
 */
inline BridgeLook High_Bridge_Look(int overlay_data)
{
	int const k = (overlay_data >= 9) ? overlay_data - 9 : overlay_data;
	if (k < 0 || k > 8) {
		return { 0, false, false };
	}
	if (k <= 3) {
		return { 0, false, false };
	}
	if (k <= 5) {
		return { 1, false, false };
	}
	if (k == 6) {
		return { 2, true, false };
	}
	return { 3, false, true };
}

static constexpr int LOW_LAST_STAGE = 3;

/*
 * A low bridge piece by its overlay's place in the family: 1 for OVERLAY_LOWBRIDGE_01 .. 28 for _28
 * (map.cpp Damage_Low_Bridge_EW / _NS): 1-6 and 10-15 whole spans, 7 and 16 damaged (the next hit destroys the span),
 * 8-9 and 17-18 the flanks left beside a gap, 19, 21, 23, 25 whole ends, 20, 22, 24, 26 damaged ends, 27 and 28 the gap.
 */
inline BridgeLook Low_Bridge_Look(int index)
{
	if (index < 1 || index > 28) {
		return { 0, false, false };
	}
	if ((index >= 1 && index <= 6) || (index >= 10 && index <= 15) || index == 19 || index == 21 || index == 23 || index == 25) {
		return { 0, false, false };
	}
	if (index == 7 || index == 16) {
		return { 2, true, false };
	}
	if (index == 20 || index == 22 || index == 24 || index == 26) {
		return { 2, false, false };
	}
	return { 3, false, true };
}

// A bridge head tile (CellClass::IsBridgeDamaged picks the cracked variant).
inline BridgeLook Bridge_Head_Look(bool damaged)
{
	return damaged ? BridgeLook{ 2, false, true } : BridgeLook{ 0, false, false };
}

// Damage 0 .. 1 of a bridge piece.
inline float Bridge_Strength(BridgeLook const & b, int last)
{
	return Stage_Strength(b.Stage, last);
}

// A wall overlay's stage (the high nibble of OverlayData) and the strength it shows; levels is OverlayType::DamageLevels.
inline int Wall_Stage(int overlay_data)
{
	return (overlay_data >> 4) & 0x0F;
}

inline float Wall_Strength(int overlay_data, int levels)
{
	// The wall is removed on reaching the last level, so the last drawn stage is levels - 1.
	int const last = std::max(1, levels - 1);
	if (levels <= 1) {
		return 0.0f;
	}
	return Stage_Strength(Wall_Stage(overlay_data), last);
}

// The material look for an object from its armor class and what it is.
inline int Material_Of(int armor, int kind, bool flammable)
{
	switch (kind) {
		case KIND_BRIDGE_HIGH:
		case KIND_BRIDGE_HEAD:
			if (armor == ARMOR_STEEL || armor == ARMOR_ALUMINUM) {
				return MATERIAL_STEEL;
			}
			if (armor == ARMOR_WOOD) {
				return MATERIAL_WOOD;
			}
			return MATERIAL_DECK;
		case KIND_BRIDGE_LOW:
			if (armor == ARMOR_STEEL || armor == ARMOR_ALUMINUM) {
				return MATERIAL_STEEL;
			}
			if (armor == ARMOR_CONCRETE) {
				return MATERIAL_DECK;
			}
			return MATERIAL_WOOD;
		case KIND_TREE:
			return MATERIAL_WOOD;
		case KIND_TERRAIN:
			return flammable ? MATERIAL_WOOD : MATERIAL_ROCK;
		default:
			break;
	}
	switch (armor) {
		case ARMOR_WOOD:
			return MATERIAL_WOOD;
		case ARMOR_CONCRETE:
			return MATERIAL_CONCRETE;
		case ARMOR_STEEL:
		case ARMOR_ALUMINUM:
			return (kind == KIND_FENCE) ? MATERIAL_STEEL : MATERIAL_METAL;
		default:
			return (kind == KIND_WALL) ? MATERIAL_CONCRETE : MATERIAL_METAL;
	}
}

// Bridge visual material style across concrete, steel rail, and timber spans.
enum BridgeStyle {
	BRIDGE_STYLE_NONE = 0,
	BRIDGE_STYLE_HIGH = 1,		// Concrete high bridges (BRIDGE1/2, BRIDGB1/2) -> MATERIAL_DECK
	BRIDGE_STYLE_RAIL = 2,		// Steel train bridges (RAIL_BRIDGE1/2 / RAILBRDG1/2) -> MATERIAL_STEEL
	BRIDGE_STYLE_LOW = 3,		// Wooden low bridges (LOBRDG*, NLOBRDG*, OLOBRDG*, LOWBRIDGE) -> MATERIAL_WOOD
	BRIDGE_STYLE_LOW_END = 4	// Wooden low bridge shore ends (LOBRDGE1..4, NLOBRDGE*, OLOBRDGE*) -> MATERIAL_WOOD
};

enum BridgeAxis : uint8_t {
	BRIDGE_AXIS_NONE = 0,
	BRIDGE_AXIS_EW = 1,			// East-West span (+X)
	BRIDGE_AXIS_NS = 2,			// North-South span (+Y)
	BRIDGE_AXIS_DIAG_NE = 3,	// Diagonal NE-SW (+X, -Y)
	BRIDGE_AXIS_DIAG_NW = 4		// Diagonal NW-SE (+X, +Y)
};

namespace detail {

inline char Ascii_Upper(char c)
{
	return (c >= 'a' && c <= 'z') ? static_cast<char>(c - ('a' - 'A')) : c;
}

inline bool Contains_NoCase(char const * haystack, char const * needle)
{
	if (haystack == nullptr || needle == nullptr || *needle == '\0') {
		return false;
	}
	for (char const * p = haystack; *p != '\0'; ++p) {
		char const * a = p;
		char const * b = needle;
		while (*a != '\0' && *b != '\0' && Ascii_Upper(*a) == Ascii_Upper(*b)) {
			++a;
			++b;
		}
		if (*b == '\0') {
			return true;
		}
	}
	return false;
}

inline char const * Find_Prefix_NoCase(char const * text, char const * prefix)
{
	if (text == nullptr || prefix == nullptr) {
		return nullptr;
	}
	for (char const * p = text; *p != '\0'; ++p) {
		char const * a = p;
		char const * b = prefix;
		while (*a != '\0' && *b != '\0' && Ascii_Upper(*a) == Ascii_Upper(*b)) {
			++a;
			++b;
		}
		if (*b == '\0') {
			return a;
		}
	}
	return nullptr;
}

}	// namespace detail

// Parses a numbered low-bridge piece suffix (`LOBRDG01..28`, `NLOBRDG01..28` or `OLOBRDG01..28`); returns 1..28 or 0.
inline int Parse_Low_Bridge_Index(char const * name)
{
	if (name == nullptr) {
		return 0;
	}
	char const * suffix = detail::Find_Prefix_NoCase(name, "NLOBRDG");
	if (suffix == nullptr) {
		suffix = detail::Find_Prefix_NoCase(name, "LOBRDG");
	}
	if (suffix == nullptr || detail::Ascii_Upper(suffix[0]) == 'E') {
		return 0;
	}
	if (suffix[0] < '0' || suffix[0] > '9') {
		return 0;
	}
	int val = suffix[0] - '0';
	if (suffix[1] >= '0' && suffix[1] <= '9') {
		val = val * 10 + (suffix[1] - '0');
	}
	return (val >= 1 && val <= 28) ? val : 0;
}

// Parses a low-bridge shore end suffix (`LOBRDGE1..4`, `NLOBRDGE1..4` or `OLOBRDGE1..4`); returns 1..4 or 0.
inline int Parse_Low_Bridge_End_Index(char const * name)
{
	if (name == nullptr) {
		return 0;
	}
	char const * suffix = detail::Find_Prefix_NoCase(name, "NLOBRDGE");
	if (suffix == nullptr) {
		suffix = detail::Find_Prefix_NoCase(name, "LOBRDGE");
	}
	if (suffix == nullptr || suffix[0] < '1' || suffix[0] > '4') {
		return 0;
	}
	return suffix[0] - '0';
}

inline bool Is_Low_Bridge_Gap_Index(int index)
{
	return index == 27 || index == 28;
}

inline BridgeAxis Low_Bridge_Axis(int index)
{
	if ((index >= 1 && index <= 9) || (index >= 19 && index <= 22) || index == 27) {
		return BRIDGE_AXIS_EW;
	}
	if ((index >= 10 && index <= 18) || (index >= 23 && index <= 26) || index == 28) {
		return BRIDGE_AXIS_NS;
	}
	return BRIDGE_AXIS_NONE;
}

// Classifies an overlay by INI/graphic name alone (supports BRIDGE*, BRIDGB*, RAILBRDG*, LOBRDG*, NLOBRDG*, OLOBRDG*).
inline BridgeStyle Classify_Bridge_Names(char const * ini_name, char const * graphic_name = nullptr)
{
	auto has = [&](char const * pat) {
		return detail::Contains_NoCase(ini_name, pat) || detail::Contains_NoCase(graphic_name, pat);
	};
	if (has("RAILBRDG") || has("RAIL_BRIDGE") || has("RAILBRIDGE")) {
		return BRIDGE_STYLE_RAIL;
	}
	if (Parse_Low_Bridge_End_Index(ini_name) > 0 || Parse_Low_Bridge_End_Index(graphic_name) > 0 || has("LOBRDGE") || has("NLOBRDGE")) {
		return BRIDGE_STYLE_LOW_END;
	}
	if (Parse_Low_Bridge_Index(ini_name) > 0 || Parse_Low_Bridge_Index(graphic_name) > 0 || has("NLOBRDG") || has("LOBRDG") || has("LOWBRIDGE")) {
		return BRIDGE_STYLE_LOW;
	}
	if (has("BRIDGB") || (has("BRIDGE") && !has("LOW"))) {
		return BRIDGE_STYLE_HIGH;
	}
	return BRIDGE_STYLE_NONE;
}

// Classifies an overlay by compile-time enum IDs first, falling back safely to overlay names/attributes.
inline BridgeStyle Classify_Bridge_Overlay(
	char const * ini_name,
	char const * graphic_name,
	int overlay_id,
	int low_first,
	int low_last,
	int low_end_first,
	int low_end_last,
	int bridge1,
	int bridge2,
	int rail1,
	int rail2)
{
	if (overlay_id >= 0) {
		if (overlay_id == rail1 || overlay_id == rail2) {
			return BRIDGE_STYLE_RAIL;
		}
		if (overlay_id == bridge1 || overlay_id == bridge2) {
			return BRIDGE_STYLE_HIGH;
		}
		if (overlay_id >= low_first && overlay_id <= low_last) {
			return BRIDGE_STYLE_LOW;
		}
		if (overlay_id >= low_end_first && overlay_id <= low_end_last) {
			return BRIDGE_STYLE_LOW_END;
		}
	}
	return Classify_Bridge_Names(ini_name, graphic_name);
}

inline int Bridge_Material(BridgeStyle style, int armor = ARMOR_NONE)
{
	switch (style) {
		case BRIDGE_STYLE_RAIL:
			return MATERIAL_STEEL;
		case BRIDGE_STYLE_LOW:
		case BRIDGE_STYLE_LOW_END:
			return (armor == ARMOR_STEEL || armor == ARMOR_ALUMINUM) ? MATERIAL_STEEL : MATERIAL_WOOD;
		case BRIDGE_STYLE_HIGH:
			return (armor == ARMOR_STEEL || armor == ARMOR_ALUMINUM) ? MATERIAL_STEEL : MATERIAL_DECK;
		default:
			return Material_Of(armor, KIND_BRIDGE_HIGH, false);
	}
}

/*
 * Encodes sag, broken-end ember fade, and persistent scorch (0 .. 1) in cue (< 5.0):
 * - scorch <= 0 uses exact legacy values: 0, 1, or 2 .. 2.49 (so non-bridge objects stay identical).
 * - intact + scorch: 0.49 * scorch in (0, 0.49]
 * - sag + scorch:    1.0 + 0.49 * scorch in [1.0, 1.49]
 * - broken + scorch: 3.0 + sq * 0.125 + 0.060 * (1 - ember) in [3.125, 4.935], sq in 1..15
 */
inline float Pack_Bridge_Cue(bool sag, bool broken, float ember, float scorch)
{
	float const s = Clamp01(scorch);
	float const e = Clamp01(ember);
	if (broken) {
		if (s <= 0.001f) {
			return (e > 0.0f) ? (Look::CUE_BROKEN + 0.49f * (1.0f - e)) : Look::CUE_NONE;
		}
		int const sq = std::clamp(static_cast<int>(std::lround(s * 15.0f)), 1, 15);
		return 3.0f + static_cast<float>(sq) * 0.125f + 0.060f * (1.0f - e);
	}
	if (sag) {
		return Look::CUE_SAG + 0.49f * s;
	}
	return 0.49f * s;
}

// Warhead attributes normalized into bridge impact stress & scorch weights (free of engine types).
struct WarheadProfile
{
	float ConcreteMod = 1.0f;
	float WoodMod = 1.0f;
	float SteelMod = 1.0f;
	bool IsWallDestroyer = false;
	bool IsWoodDestroyer = false;
	bool IsFire = false;
	bool IsSparky = false;
	bool IsEMEffect = false;
	bool IsConventional = true;
	bool IsBright = false;
	bool IsOrganic = false;
	bool IsPlasmaOrEnergy = false;
};

struct BridgeImpactWeights
{
	float StressDelta = 0.0f;
	float ScorchDelta = 0.0f;
};

inline BridgeImpactWeights Warhead_Bridge_Weights(WarheadProfile const & wp, int strength, BridgeStyle style = BRIDGE_STYLE_HIGH)
{
	// Only warheads with IsWallDestroyer can damage bridges in TS combat; small-arms / non-wall-destroyers deal 0 visual stress/scorch.
	if (strength <= 0 || wp.IsEMEffect || !wp.IsWallDestroyer) {
		return { 0.0f, 0.0f };
	}
	// Scale visual impact proportionally with real weapon strength (0 at 0 damage, ramping smoothly with heavy ordnance).
	float const base = 0.36f * Clamp01(static_cast<float>(strength) / 160.0f);
	float style_armor = wp.ConcreteMod;
	if (style == BRIDGE_STYLE_RAIL) {
		style_armor = wp.SteelMod;
	} else if (style == BRIDGE_STYLE_LOW || style == BRIDGE_STYLE_LOW_END) {
		style_armor = wp.WoodMod;
	}
	float const armor_factor = std::clamp(0.45f + 0.70f * std::max(0.0f, style_armor), 0.30f, 1.45f);

	float stress_mult = 1.25f;
	float scorch_mult = 0.95f;
	if (wp.IsFire || wp.IsPlasmaOrEnergy) {
		stress_mult += 0.28f;
		scorch_mult += 0.75f;
	} else if (wp.IsSparky || wp.IsBright) {
		stress_mult += 0.20f;
		scorch_mult += 0.52f;
	}
	if (style == BRIDGE_STYLE_LOW || style == BRIDGE_STYLE_LOW_END) {
		if (wp.IsWoodDestroyer || wp.IsFire) {
			stress_mult *= 1.25f;
			scorch_mult *= 1.25f;
		}
	}
	if (wp.IsOrganic && !wp.IsFire) {
		stress_mult *= 0.25f;
		scorch_mult *= 0.25f;
	}
	return {
		Clamp01(base * armor_factor * stress_mult / Look::BRIDGE_STRESS_MAX) * Look::BRIDGE_STRESS_MAX,
		Clamp01(base * armor_factor * scorch_mult)
	};
}

// Strongly boosts fracture stress & blast char on intact bridge cells bordering a destroyed gap.
inline void Gap_Edge_Boost(float & stress, float & scorch, bool borders_destroyed_gap)
{
	if (!borders_destroyed_gap) {
		return;
	}
	stress = std::min(Look::BRIDGE_STRESS_MAX, std::max(stress + 0.35f, 0.72f));
	scorch = std::min(Look::BRIDGE_SCORCH_MAX, std::max(scorch + 0.30f, 0.62f));
}

// Canonical bridge segment identity along EW, NS, or diagonal bridge spans (invariant to destroyed gaps).
struct BridgeSegmentKey
{
	uint8_t Axis = BRIDGE_AXIS_NONE;
	int16_t OriginX = 0;
	int16_t OriginY = 0;
	int16_t SegOffset = 0;

	bool Valid(void) const { return Axis != BRIDGE_AXIS_NONE; }

	bool operator==(BridgeSegmentKey const & other) const
	{
		return Axis == other.Axis && OriginX == other.OriginX && OriginY == other.OriginY && SegOffset == other.SegOffset;
	}
};

inline void Bridge_Step(BridgeAxis axis, int & dx, int & dy)
{
	switch (axis) {
		case BRIDGE_AXIS_EW: dx = 1; dy = 0; break;
		case BRIDGE_AXIS_NS: dx = 0; dy = 1; break;
		case BRIDGE_AXIS_DIAG_NE: dx = 1; dy = -1; break;
		case BRIDGE_AXIS_DIAG_NW: dx = 1; dy = 1; break;
		default: dx = 0; dy = 0; break;
	}
}

inline BridgeSegmentKey Make_Bridge_Key(BridgeAxis axis, int cell_x, int cell_y)
{
	switch (axis) {
		case BRIDGE_AXIS_EW:
			return { static_cast<uint8_t>(axis), 0, static_cast<int16_t>(cell_y), static_cast<int16_t>(cell_x) };
		case BRIDGE_AXIS_NS:
			return { static_cast<uint8_t>(axis), static_cast<int16_t>(cell_x), 0, static_cast<int16_t>(cell_y) };
		case BRIDGE_AXIS_DIAG_NE:
			return { static_cast<uint8_t>(axis), 0, static_cast<int16_t>(cell_x + cell_y), static_cast<int16_t>(cell_x) };
		case BRIDGE_AXIS_DIAG_NW:
			return { static_cast<uint8_t>(axis), 0, static_cast<int16_t>(cell_y - cell_x), static_cast<int16_t>(cell_x) };
		default:
			return {};
	}
}

inline BridgeSegmentKey Offset_Bridge_Key(BridgeSegmentKey const & key, int delta)
{
	BridgeSegmentKey out = key;
	out.SegOffset = static_cast<int16_t>(static_cast<int>(key.SegOffset) + delta);
	return out;
}

inline bool Cell_From_Bridge_Key(BridgeSegmentKey const & key, int & cell_x, int & cell_y)
{
	switch (static_cast<BridgeAxis>(key.Axis)) {
		case BRIDGE_AXIS_EW:
			cell_x = key.OriginX + key.SegOffset;
			cell_y = key.OriginY;
			return true;
		case BRIDGE_AXIS_NS:
			cell_x = key.OriginX;
			cell_y = key.OriginY + key.SegOffset;
			return true;
		case BRIDGE_AXIS_DIAG_NE:
			cell_x = key.OriginX + key.SegOffset;
			cell_y = key.OriginY - key.SegOffset;
			return true;
		case BRIDGE_AXIS_DIAG_NW:
			cell_x = key.OriginX + key.SegOffset;
			cell_y = key.OriginY + key.SegOffset;
			return true;
		default:
			return false;
	}
}

struct BridgeSegmentState
{
	float Stress = 0.0f;
	float Scorch = 0.0f;
	int LastStage = -1;
	uint32_t LastSeq = 0;
	bool WasDestroyed = false;
	bool BorderedGap = false;
};

inline uint32_t Mix(uint32_t a, uint32_t b);

/*
 * Bounded, deterministic render-only bridge stress & blast scorch table (no pointer keys, no RNG).
 * Supports cumulative hit accumulation, +-1 / +-2 span & head neighbor spread, and span-wide repair reset.
 */
class BridgeAccumTable
{
public:
	static constexpr int MAX_ENTRIES = Look::MAX_BRIDGE_SEGMENTS;
	static constexpr int TABLE_SLOTS = 4096;

	struct SlotEntry
	{
		BridgeSegmentKey Key;
		BridgeSegmentState State;
		bool Used = false;
	};

	BridgeAccumTable() { Clear(); }

	void Clear(void)
	{
		for (int i = 0; i < MAX_ENTRIES; ++i) {
			Entries[i].Used = false;
			Entries[i].Key = {};
			Entries[i].State = {};
			FreeStack[i] = static_cast<int16_t>(MAX_ENTRIES - 1 - i);
		}
		FreeTop = MAX_ENTRIES;
		ActiveCount = 0;
		HighWater = 0;
		Tombstones = 0;
		SeqCounter = 1;
		for (int i = 0; i < TABLE_SLOTS; ++i) {
			Buckets[i] = -1;
		}
	}

	int Count(void) const { return ActiveCount; }
	int Active_High_Water(void) const { return HighWater; }
	SlotEntry const & Entry_At(int idx) const { return Entries[idx]; }

	BridgeSegmentState const * Find(BridgeSegmentKey const & key) const
	{
		int const slot = Find_Slot(key);
		if (slot < 0) {
			return nullptr;
		}
		return &Entries[Buckets[slot]].State;
	}

	BridgeSegmentState & Get_Or_Create(BridgeSegmentKey const & key)
	{
		int const slot = Find_Slot(key);
		if (slot >= 0) {
			int const idx = Buckets[slot];
			Entries[idx].State.LastSeq = SeqCounter++;
			return Entries[idx].State;
		}
		if (FreeTop == 0) {
			Evict_Oldest();
		}
		if (Tombstones > 1024) {
			Rebuild_Buckets();
		}
		int const idx = FreeStack[--FreeTop];
		Entries[idx].Used = true;
		Entries[idx].Key = key;
		Entries[idx].State = {};
		Entries[idx].State.LastSeq = SeqCounter++;
		ActiveCount++;
		if (idx + 1 > HighWater) {
			HighWater = idx + 1;
		}
		Insert_Bucket(key, idx);
		return Entries[idx].State;
	}

	// Applies cumulative hit at key (attenuated by scale) and spreads fracture & scorch to +-1 and +-2 neighbors.
	void Apply_Hit(BridgeSegmentKey const & key, float stress_delta, float scorch_delta, float scale = 1.0f)
	{
		if (!key.Valid() || scale <= 0.0f || (stress_delta <= 0.0f && scorch_delta <= 0.0f)) {
			return;
		}
		auto accum = [&](BridgeSegmentKey const & target, float ws, float wc) {
			float const ds = stress_delta * scale * ws;
			float const dc = scorch_delta * scale * wc;
			if (ds <= 0.0f && dc <= 0.0f) {
				return;
			}
			BridgeSegmentState & st = Get_Or_Create(target);
			st.Stress = std::min(Look::BRIDGE_STRESS_MAX, st.Stress + ds);
			st.Scorch = std::min(Look::BRIDGE_SCORCH_MAX, st.Scorch + dc);
		};
		accum(key, 1.0f, 1.0f);
		accum(Offset_Bridge_Key(key, -1), Look::BRIDGE_NEIGHBOR_STRESS_1, Look::BRIDGE_NEIGHBOR_SCORCH_1);
		accum(Offset_Bridge_Key(key, 1), Look::BRIDGE_NEIGHBOR_STRESS_1, Look::BRIDGE_NEIGHBOR_SCORCH_1);
		accum(Offset_Bridge_Key(key, -2), Look::BRIDGE_NEIGHBOR_STRESS_2, Look::BRIDGE_NEIGHBOR_SCORCH_2);
		accum(Offset_Bridge_Key(key, 2), Look::BRIDGE_NEIGHBOR_STRESS_2, Look::BRIDGE_NEIGHBOR_SCORCH_2);
	}

	void Remove(BridgeSegmentKey const & key)
	{
		int const slot = Find_Slot(key);
		if (slot < 0) {
			return;
		}
		int const idx = Buckets[slot];
		Buckets[slot] = -2;
		Tombstones++;
		Entries[idx].Used = false;
		Entries[idx].Key = {};
		Entries[idx].State = {};
		FreeStack[FreeTop++] = static_cast<int16_t>(idx);
		ActiveCount--;
	}

	// Resets a contiguous offset range [min_offset, max_offset] sharing (Axis, OriginX, OriginY) back to pristine.
	void Reset_Span(BridgeSegmentKey const & anchor, int min_offset, int max_offset)
	{
		if (!anchor.Valid() || min_offset > max_offset) {
			return;
		}
		for (int off = min_offset; off <= max_offset; ++off) {
			BridgeSegmentKey k = anchor;
			k.SegOffset = static_cast<int16_t>(off);
			Remove(k);
		}
	}

private:
	SlotEntry Entries[MAX_ENTRIES];
	int16_t Buckets[TABLE_SLOTS];
	int16_t FreeStack[MAX_ENTRIES];
	int FreeTop = MAX_ENTRIES;
	int ActiveCount = 0;
	int HighWater = 0;
	int Tombstones = 0;
	uint32_t SeqCounter = 1;

	static uint32_t Key_Hash(BridgeSegmentKey const & k)
	{
		uint32_t a = (static_cast<uint32_t>(k.Axis) << 16) ^ static_cast<uint16_t>(k.OriginX);
		uint32_t b = (static_cast<uint32_t>(static_cast<uint16_t>(k.OriginY)) << 16) ^ static_cast<uint16_t>(k.SegOffset);
		return Mix(a, b);
	}

	int Find_Slot(BridgeSegmentKey const & key) const
	{
		if (!key.Valid()) {
			return -1;
		}
		uint32_t const mask = static_cast<uint32_t>(TABLE_SLOTS - 1);
		uint32_t pos = Key_Hash(key) & mask;
		for (int probe = 0; probe < TABLE_SLOTS; ++probe) {
			int const idx = Buckets[pos];
			if (idx == -1) {
				return -1;
			}
			if (idx >= 0 && Entries[idx].Used && Entries[idx].Key == key) {
				return static_cast<int>(pos);
			}
			pos = (pos + 1u) & mask;
		}
		return -1;
	}

	void Insert_Bucket(BridgeSegmentKey const & key, int entry_idx)
	{
		uint32_t const mask = static_cast<uint32_t>(TABLE_SLOTS - 1);
		uint32_t pos = Key_Hash(key) & mask;
		int first_tomb = -1;
		for (int probe = 0; probe < TABLE_SLOTS; ++probe) {
			int const cur = Buckets[pos];
			if (cur == -1) {
				int const target = (first_tomb >= 0) ? first_tomb : static_cast<int>(pos);
				if (first_tomb >= 0) {
					Tombstones--;
				}
				Buckets[target] = static_cast<int16_t>(entry_idx);
				return;
			}
			if (cur == -2 && first_tomb < 0) {
				first_tomb = static_cast<int>(pos);
			}
			pos = (pos + 1u) & mask;
		}
		if (first_tomb >= 0) {
			Tombstones--;
			Buckets[first_tomb] = static_cast<int16_t>(entry_idx);
		}
	}

	void Rebuild_Buckets(void)
	{
		for (int i = 0; i < TABLE_SLOTS; ++i) {
			Buckets[i] = -1;
		}
		Tombstones = 0;
		for (int i = 0; i < HighWater; ++i) {
			if (Entries[i].Used) {
				Insert_Bucket(Entries[i].Key, i);
			}
		}
	}

	void Evict_Oldest(void)
	{
		int victim = -1;
		uint32_t oldest = 0xFFFFFFFFu;
		for (int i = 0; i < HighWater; ++i) {
			if (Entries[i].Used && Entries[i].State.LastSeq <= oldest) {
				oldest = Entries[i].State.LastSeq;
				victim = i;
			}
		}
		if (victim >= 0) {
			Remove(Entries[victim].Key);
		}
	}
};

// The size scale of the look by kind.
inline float Kind_Scale(int kind)
{
	switch (kind) {
		case KIND_BRIDGE_HIGH:
		case KIND_BRIDGE_LOW:
		case KIND_BRIDGE_HEAD:
			return Look::SCALE_BRIDGE;
		case KIND_WALL:
			return Look::SCALE_WALL;
		case KIND_FENCE:
			return Look::SCALE_FENCE;
		case KIND_TERRAIN:
			return Look::SCALE_TERRAIN;
		case KIND_TREE:
			return Look::SCALE_TREE;
		default:
			return Look::SCALE_STRUCTURE;
	}
}

// The tag's mode word: material + seed (0 .. 0.999), as the shader splits it.
inline float Mode_Word(int material, float seed01)
{
	return static_cast<float>(material) + std::min(0.999f, std::max(0.0f, seed01));
}

// A hash of integers, 0 .. 1: map-fixed variation without a random number generator.
inline uint32_t Mix(uint32_t a, uint32_t b)
{
	uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12;
	h *= 0x297A2D39u;
	h ^= h >> 15;
	return h;
}

inline float Hash01(uint32_t a, uint32_t b = 0)
{
	return static_cast<float>(Mix(a, b) & 0xFFFFFFu) / 16777216.0f;
}

/*
 * Stage changes: a piece seen at one stage and then a higher one has just been hit. The first sight of a piece is a
 * baseline, never a change (a map loaded with damaged bridges is quiet), and a drop in stage (a repair) is not one.
 * Returns true when dust and debris should play; last is updated to the stage now seen.
 */
inline bool Stage_Rose(int & last, int now)
{
	bool const rose = last >= 0 && now > last;
	last = now;
	return rose;
}

// Age of an effect 0 .. 1 over its life in seconds (clamped); negative before it starts.
inline float Life_Fraction(float age_seconds, float life_seconds)
{
	if (life_seconds <= 0.0f) {
		return 1.0f;
	}
	return age_seconds / life_seconds;
}

}	// namespace DamageLook
