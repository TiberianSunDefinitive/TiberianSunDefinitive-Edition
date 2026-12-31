/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The light of a structure's panels and signs, and which of its lamps are exceptions (structlightrules.h).

#include "structlightrules.h"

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

}

int main(void)
{
	// A frame of a sign: the clear colour outweighs the white of its letters, and faint or thin texels give nothing.
	{
		PanelLight l;
		l.Add(10, 0, 255, 0, 200, 255, 255);
		l.Add(30, 4, 255, 255, 255, 255, 255);
		l.Add(90, 90, 0, 255, 0, 20, 255);
		l.Add(90, 90, 0, 255, 0, 255, 40);
		float rgb[3] = {};
		float dx = 0.0f, dy = 0.0f;
		l.Place(dx, dy);
		Check(l.Colour(rgb) && rgb[0] == 1.0f && rgb[1] < 0.35f && rgb[2] > 0.8f, "panel: magenta letters with a white one throw magenta");
		Check(dx == 20.0f && dy == 2.0f, "panel: its light stands in the middle of what shines");
		Check(!PanelLight().Colour(rgb), "panel: a dark frame has no colour");
	}

	// The thrown light follows the picture's colour, and a dark moment keeps the last one.
	{
		PanelLight red, green, dark;
		red.Add(0, 0, 255, 0, 0, 255, 255);
		green.Add(0, 0, 0, 255, 0, 255, 255);
		float held[3] = { 1.0f, 0.0f, 0.0f };
		Panel_Colour_Step(green, nullptr, 0.0f, 1.0f, held);
		Check(held[0] == 0.0f && held[1] == 1.0f, "panel: the light turns green with the picture");
		Panel_Colour_Step(dark, nullptr, 0.0f, 1.0f, held);
		Check(held[1] == 1.0f, "panel: a dark frame keeps the last colour");
		Panel_Colour_Step(red, nullptr, 0.0f, 0.5f, held);
		Check(held[0] == 0.5f && held[1] == 0.5f, "panel: it goes there in steps");
		Panel_Colour_Step(red, &green, 0.5f, 1.0f, held);
		Check(held[0] == 1.0f && held[1] == 1.0f, "panel: a picture between two frames throws both colours");
	}

	Check(Structure_Anim_Is_Board("TKAN_TS1") && Structure_Anim_Is_Board("tkan_re4d") && Structure_Anim_Is_Board("TKAN_TRAC") && Structure_Anim_Is_Board("TKAN_TRAED"), "the boards of the three stations are panels, damaged too");
	Check(!Structure_Anim_Is_Board("TKAN_CRAN") && !Structure_Anim_Is_Board("TKAN_TS") && !Structure_Anim_Is_Board("TKAN_TS12") && !Structure_Anim_Is_Board("GAPOWR_A") && !Structure_Anim_Is_Board(nullptr), "other animations are not");

	Check(Structure_Anim_Has_No_Ground_Light("NAREFN_C") && Structure_Anim_Has_No_Ground_Light("NAREFN_CD"), "the refinery top lights throw no ground light");
	Check(Structure_Anim_Has_No_Ground_Light("NAWEAP_A") && Structure_Anim_Has_No_Ground_Light("naweap_ad")
		&& Structure_Anim_Has_No_Ground_Light("NTWEAP_A") && Structure_Anim_Has_No_Ground_Light("NTWEAP_AD"),
		"Nod war factory production blinks throw no ground light");
	Check(!Structure_Anim_Has_No_Ground_Light("GAPOWR_A") && !Structure_Anim_Has_No_Ground_Light(nullptr), "other animations keep their ground light");
	Check(Structure_Anim_Ground_Light_Share("NAHAND_B") == 0.5f && Structure_Anim_Ground_Light_Share("nahand_bd") == 0.5f,
		"the Hand of Nod antenna lamps keep half their ground light, damaged too");
	Check(Structure_Anim_Ground_Light_Share("NAHAND_A") == 1.0f && Structure_Anim_Ground_Light_Share("NAPOWR_A") == 1.0f
		&& Structure_Anim_Ground_Light_Share("body") == 1.0f && Structure_Anim_Ground_Light_Share(nullptr) == 1.0f,
		"the hand light, other animations and body lamps keep their whole ground light");

	// Exceptions.
	Check(Structure_Is_Crash_Asset("CACRSH03", nullptr) && Structure_Is_Crash_Asset("c_kodiak", "C_KODIAK") && Structure_Is_Crash_Asset("UFO", "UFO"), "crash sites, the Kodiak crash and the Scrin ship are crash assets");
	Check(Structure_Is_Crash_Asset("SOMEWRECK2", nullptr) && Structure_Is_Crash_Asset("X", "BIGDEBRIS"), "a crash word anywhere in a name counts");
	Check(!Structure_Is_Crash_Asset("GAPOWR", "GAPOWR") && !Structure_Is_Crash_Asset("NAWEAP", "NAWEAP") && !Structure_Is_Crash_Asset(nullptr, nullptr), "ordinary structures are not crash assets");

	Check(Structure_Has_No_Streak("GAGATE_A", nullptr) && Structure_Has_No_Streak("gagate_b", "GAGATE_B") && Structure_Has_No_Streak("NAGATE_A", "NAGATE_A") && Structure_Has_No_Streak("X", "NAGATE_B"),
		"every gate (GDI and Nod, both facings) throws no streak");
	Check(Structure_Has_No_Streak("CA0018", nullptr) && Structure_Has_No_Streak("CA0019", nullptr) && Structure_Has_No_Streak("CA0020", "CA0020") && Structure_Has_No_Streak("CA0021", nullptr), "every solar panel throws no streak");
	Check(!Structure_Has_No_Streak("GAPOWR", "GAPOWR") && !Structure_Has_No_Streak("CA0017", nullptr) && !Structure_Has_No_Streak("CA0022", nullptr) && !Structure_Has_No_Streak("GAGATE", nullptr) && !Structure_Has_No_Streak(nullptr, nullptr),
		"other structures keep their streaks, and names match whole");
	Check(!Structure_Is_Crash_Asset("GAGATE_A", "GAGATE_A") && !Structure_Is_Crash_Asset("CA0018", nullptr), "gates and solar panels are not crash assets: they keep their other lamp effects");

	StructureLampTint const * const tint = Structure_Lamp_Tint("gapowr_ad");
	Check(tint != nullptr && tint->Blue < 1.0f && Structure_Lamp_Tint("GAPOWR_B") == nullptr && Structure_Lamp_Tint(nullptr) == nullptr, "a listed tower light and its damaged variant take the listed colour");

	// Flags and banners are cloth, not light fixtures (owner picture 10: the Civilian Armory flag).
	Check(Structure_Anim_Is_Flag("CAARMR_A") && Structure_Anim_Is_Flag("caarmr_a"), "the Armory flag is a flag");
	Check(!Structure_Anim_Is_Flag("GAPILE_A") && !Structure_Anim_Is_Flag("GASPOT_A") && !Structure_Anim_Is_Flag(nullptr), "beacon and tower lamps are not flags");

	// The Nod Radar dish highlight is a glint, healthy and damaged, so the 2D dish throws no flickering flares.
	Check(Structure_Anim_Is_Glint("NARADR_A") && Structure_Anim_Is_Glint("naradr_ad"), "the Nod Radar dish, healthy and damaged, is a glint");
	Check(!Structure_Anim_Is_Glint("GARADR_A") && !Structure_Anim_Is_Glint("NARADR") && !Structure_Anim_Is_Glint(nullptr), "other animations are not glints, and names match whole");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
