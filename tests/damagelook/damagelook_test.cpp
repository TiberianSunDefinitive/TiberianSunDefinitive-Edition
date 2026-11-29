/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Damage look helpers (damagelook.h): stage to strength, bridge and wall decoding, materials.

#include "damagelook.h"

#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

bool Near(float a, float b)
{
	return a > b - 0.001f && a < b + 0.001f;
}

}

int main()
{
	using namespace DamageLook;

	Check(Ember_Level(0.0f) == 1.0f && Ember_Level(Look::EMBER_LIFE_S - Look::EMBER_FADE_S) == 1.0f, "a broken end's embers hold full at first");
	Check(Near(Ember_Level(Look::EMBER_LIFE_S - Look::EMBER_FADE_S * 0.5f), 0.5f), "they fade out over the last of their life");
	Check(Ember_Level(Look::EMBER_LIFE_S) == 0.0f && Ember_Level(1000000.0f) == 0.0f, "and are gone after it, for good");

	Check(Stage_Strength(0, 3) == 0.0f, "stage 0 is clean");
	Check(Stage_Strength(3, 3) == 1.0f && Stage_Strength(5, 3) == 1.0f, "the last stage and beyond is full");
	Check(Near(Stage_Strength(1, 3), Look::STAGE_FIRST), "stage 1 shows the first strength");
	Check(Near(Stage_Strength(2, 3), Look::STAGE_FIRST + (1.0f - Look::STAGE_FIRST) * 0.5f), "stages between are spaced evenly");
	Check(Stage_Strength(1, 1) == 1.0f, "a single damaged stage is full");
	bool mono = true;
	for (int s = 1; s < 6; ++s) {
		mono = mono && Stage_Strength(s + 1, 6) >= Stage_Strength(s, 6);
	}
	Check(mono, "strength never falls as the stage rises");

	Check(Health_Strength(1.0f) == 0.0f && Health_Strength(0.95f) == 0.0f, "no damage at or above 95 percent health");
	Check(Health_Strength(0.10f) == 1.0f && Health_Strength(0.0f) == 1.0f, "full damage at 10 percent health");
	Check(Near(Health_Strength(0.525f), 0.5f), "health halfway is half damage");

	bool whole = true;
	for (int d = 0; d <= 3; ++d) {
		whole = whole && High_Bridge_Look(d).Stage == 0 && High_Bridge_Look(9 + d).Stage == 0;
	}
	Check(whole, "high bridge frames 0-3 and 9-12 are whole");
	Check(High_Bridge_Look(4).Stage == 1 && High_Bridge_Look(14).Stage == 1, "transition frames are stage 1");
	Check(High_Bridge_Look(6).Sag && High_Bridge_Look(15).Sag && High_Bridge_Look(6).Stage == 2, "damaged frames sag before collapse");
	Check(High_Bridge_Look(7).Broken && High_Bridge_Look(17).Broken && High_Bridge_Look(8).Stage == 3, "end frames are broken ends");
	Check(!High_Bridge_Look(99).Broken && High_Bridge_Look(-1).Stage == 0, "out of range frames read as whole");

	Check(Low_Bridge_Look(3).Stage == 0 && Low_Bridge_Look(12).Stage == 0 && Low_Bridge_Look(19).Stage == 0, "low bridge whole spans and ends");
	Check(Low_Bridge_Look(7).Sag && Low_Bridge_Look(16).Sag, "low bridge pieces one hit from collapse sag");
	Check(Low_Bridge_Look(20).Stage == 2 && !Low_Bridge_Look(20).Sag, "a damaged end is stage 2 without the sag cue");
	Check(Low_Bridge_Look(8).Broken && Low_Bridge_Look(18).Broken && Low_Bridge_Look(27).Stage == 3 && Low_Bridge_Look(28).Broken, "flanks and gaps are broken");
	Check(Bridge_Head_Look(true).Stage == 2 && Bridge_Head_Look(false).Stage == 0, "bridge head follows its damaged flag");

	Check(Wall_Stage(0x23) == 2 && Wall_Stage(0x0F) == 0, "the wall stage is the high nibble");
	Check(Wall_Strength(0x05, 3) == 0.0f, "an undamaged wall is clean");
	Check(Wall_Strength(0x20, 3) == 1.0f, "a wall on its last drawn stage is full");
	Check(Wall_Strength(0x30, 1) == 0.0f, "a wall with one level has no damage frames");
	Check(Near(Wall_Strength(0x10, 4), Stage_Strength(1, 3)), "a wall's last stage is levels - 1");

	Check(Material_Of(ARMOR_WOOD, KIND_STRUCTURE, false) == MATERIAL_WOOD, "wood armor is wood");
	Check(Material_Of(ARMOR_CONCRETE, KIND_WALL, false) == MATERIAL_CONCRETE, "concrete armor is concrete");
	Check(Material_Of(ARMOR_STEEL, KIND_FENCE, false) == MATERIAL_STEEL && Material_Of(ARMOR_STEEL, KIND_STRUCTURE, false) == MATERIAL_METAL, "steel is girders on a fence, metal on a structure");
	Check(Material_Of(ARMOR_NONE, KIND_BRIDGE_HIGH, false) == MATERIAL_DECK, "bridges are deck");
	Check(Material_Of(ARMOR_NONE, KIND_TERRAIN, true) == MATERIAL_WOOD && Material_Of(ARMOR_NONE, KIND_TERRAIN, false) == MATERIAL_ROCK, "terrain objects are wood or rock by flammability");

	int last = -1;
	Check(!Stage_Rose(last, 2) && last == 2, "first sight is a baseline, not a change");
	Check(Stage_Rose(last, 3), "a higher stage is a change");
	Check(!Stage_Rose(last, 3), "the same stage is not");
	Check(!Stage_Rose(last, 0), "a repair is not");

	bool hash_ok = Hash01(7, 9) == Hash01(7, 9) && Hash01(7, 9) != Hash01(7, 10);
	for (unsigned i = 0; i < 100; ++i) {
		float const h = Hash01(i, 3);
		hash_ok = hash_ok && h >= 0.0f && h < 1.0f;
	}
	Check(hash_ok, "the hash is stable and in range");
	Check(Mode_Word(MATERIAL_DECK, 2.0f) < 6.0f && Mode_Word(MATERIAL_DECK, 0.5f) > 5.4f, "the mode word keeps material and seed apart");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
