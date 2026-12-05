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
		case KIND_BRIDGE_LOW:
		case KIND_BRIDGE_HEAD:
			return MATERIAL_DECK;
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
