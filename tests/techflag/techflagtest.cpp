/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Selection policy, armory pole/anim matching, ink contrast, wave math, and TC32 binding
// for the yellow wrench tech structure flag.

#include "techflaglogic.h"
#include "tc32/tc_registry.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-80s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


std::map<std::string, std::vector<std::uint8_t>> Files;


bool Read(char const * name, std::vector<std::uint8_t> & out)
{
	auto const found = Files.find(name);
	if (found == Files.end()) {
		return false;
	}
	out = found->second;
	return true;
}


std::vector<std::uint8_t> Picture(int width, int height, int frames)
{
	tc32::Tc32File file;
	file.canvas_w = std::uint16_t(width);
	file.canvas_h = std::uint16_t(height);
	file.frames.resize(std::size_t(frames));
	return file.Serialize();
}


struct ShapeHead
{
	short Head[4];
};


void Test_Type_Selection(void)
{
	TechFlagLogic::TypeFacts base;
	base.IsTechStructure = true;
	base.OwnedOnlyByPassiveHouses = true;
	Check(TechFlagLogic::Should_Fly_Tech_Flag(base), "accepts functional tech structure (including remappable/armory)");

	TechFlagLogic::TypeFacts named;
	named.IsNamedTech = true;
	named.OwnedOnlyByPassiveHouses = true;
	Check(TechFlagLogic::Should_Fly_Tech_Flag(named), "accepts named tech structure");

	TechFlagLogic::TypeFacts array;
	array.IsOriginalCivilianArray = true;
	array.OwnedOnlyByPassiveHouses = true;
	Check(TechFlagLogic::Should_Fly_Tech_Flag(array), "accepts original civilian array when eligible");

	TechFlagLogic::TypeFacts faction = base;
	faction.OwnedOnlyByPassiveHouses = false;
	Check(!TechFlagLogic::Should_Fly_Tech_Flag(faction), "rejects player-faction-owned structures");

	TechFlagLogic::TypeFacts faction_tech = faction;
	faction_tech.IsUnbuildableTechBuilding = true;
	Check(TechFlagLogic::Should_Fly_Tech_Flag(faction_tech), "accepts unbuildable faction-owned TechBuilding structures");

	TechFlagLogic::TypeFacts wall = base;
	wall.IsWall = true;
	Check(!TechFlagLogic::Should_Fly_Tech_Flag(wall), "rejects walls");

	TechFlagLogic::TypeFacts gate = base;
	gate.IsGate = true;
	Check(!TechFlagLogic::Should_Fly_Tech_Flag(gate), "rejects gates");

	TechFlagLogic::TypeFacts lamp = base;
	lamp.HasLight = true;
	Check(!TechFlagLogic::Should_Fly_Tech_Flag(lamp), "rejects light posts");

	TechFlagLogic::TypeFacts invis = base;
	invis.IsInvisible = true;
	Check(!TechFlagLogic::Should_Fly_Tech_Flag(invis), "rejects invisible structures");

	TechFlagLogic::TypeFacts hut = base;
	hut.IsBridgeRepairHut = true;
	Check(!TechFlagLogic::Should_Fly_Tech_Flag(hut), "rejects bridge repair huts");

	TechFlagLogic::TypeFacts plain;
	plain.OwnedOnlyByPassiveHouses = true;
	Check(!TechFlagLogic::Should_Fly_Tech_Flag(plain), "rejects plain non-tech civilian buildings");
}


void Test_Armory_Pole_And_Anim(void)
{
	Check(TechFlagLogic::Use_Built_In_Armory_Pole("CAARMR"), "CAARMR uses built-in courtyard pole");
	Check(TechFlagLogic::Use_Built_In_Armory_Pole("caarmr"), "armory check is case-insensitive");
	Check(!TechFlagLogic::Use_Built_In_Armory_Pole("CAHOSP"), "CAHOSP uses ground corner pole");
	Check(!TechFlagLogic::Use_Built_In_Armory_Pole(nullptr), "null ini name safe");
	Check(TechFlagLogic::ARMORY_ZADJUST_EXTRA > 0, "CAARMR extra depth offset pulls flag forward");
	Check(TechFlagLogic::Use_Deck_Mast("CAPLATN") && TechFlagLogic::Use_Deck_Mast("caplatw"), "platform variants mount on deck");
	Check(!TechFlagLogic::Use_Deck_Mast("CAP") && !TechFlagLogic::Use_Deck_Mast(nullptr), "short and null names are safe");
	Check(TechFlagLogic::Use_Roof_Pole("gaollw") && !TechFlagLogic::Use_Roof_Pole("GAOLLW_A"), "GAOLLW uses a roof pole, excluding its animation");
	Check(TechFlagLogic::ROOF_POLE_X > 0 && TechFlagLogic::ROOF_POLE_Y < 0, "pole stands on the east roof corner");

	Check(TechFlagLogic::Use_Hospital_Corner_Anchor("CAHOSP"), "CAHOSP uses tucked east wall anchor");
	Check(TechFlagLogic::Use_Hospital_Corner_Anchor("cahosp"), "hospital anchor check is case-insensitive");
	Check(!TechFlagLogic::Use_Hospital_Corner_Anchor("CAARMR"), "CAARMR does not use hospital anchor");

	Check(TechFlagLogic::Is_Armory_Flag_Anim("CAARMR_A", "CTARMR_A"), "matches CAARMR_A / CTARMR_A");
	Check(TechFlagLogic::Is_Armory_Flag_Anim("CUSTOM", "ctarmr_a"), "matches custom anim using CTARMR_A graphic");
	Check(!TechFlagLogic::Is_Armory_Flag_Anim("CAHOSP_A", "CAHOSP_A"), "ignores CAHOSP_A");
	Check(!TechFlagLogic::Is_Armory_Flag_Anim("CAARAY_A", "CAARAY_A"), "ignores CAARAY_A");
}


void Test_Scheme_Ink_And_Wave_Math(void)
{
	auto const defaults = TechFlagLogic::Default_Scheme_Names();
	Check(std::strcmp(defaults[0], "DarkGold") == 0, "default neutral scheme starts with DarkGold yellow");

	Check(!TechFlagLogic::Use_White_Ink(true, 0, 0, 0), "neutral yellow always uses black ink");
	Check(!TechFlagLogic::Use_White_Ink(false, 255, 223, 95), "Gold house uses black ink");
	Check(!TechFlagLogic::Use_White_Ink(false, 255, 20, 20), "DarkRed house uses black ink");
	Check(!TechFlagLogic::Use_White_Ink(false, 255, 144, 0), "Orange house uses black ink");
	Check(TechFlagLogic::Use_White_Ink(false, 38, 58, 179), "DarkBlue house uses white ink");
	Check(TechFlagLogic::Use_White_Ink(false, 185, 20, 255), "Purple house uses white ink");
	Check(TechFlagLogic::Use_White_Ink(false, 70, 70, 70), "Charcoal house uses white ink");

	Check(std::strcmp(TechFlagLogic::Flag_File(false), "TECHFLAG.SHP") == 0, "black ink selects TECHFLAG.SHP");
	Check(std::strcmp(TechFlagLogic::Flag_File(true), "TECHFLGW.SHP") == 0, "white ink selects TECHFLGW.SHP");

	float const calm = TechFlagLogic::Wave_Cycles_Per_Second(-1.0f);
	float const mid = TechFlagLogic::Wave_Cycles_Per_Second(0.5f);
	float const storm = TechFlagLogic::Wave_Cycles_Per_Second(2.0f);
	Check(std::fabs(calm - TechFlagLogic::CALM_CYCLES_PER_SEC) < 1e-5f, "negative wind clamps to calm speed");
	Check(std::fabs(storm - TechFlagLogic::STORM_CYCLES_PER_SEC) < 1e-5f, "excess wind clamps to storm speed");
	Check(mid > calm && mid < storm, "storm wind speeds up wave smoothly");

	int const f0 = TechFlagLogic::Wave_Frame(0.0, 0, false);
	int const f1 = TechFlagLogic::Wave_Frame(0.0, 5, false);
	int const d0 = TechFlagLogic::Wave_Frame(0.0, 0, true);
	Check(f0 == 0, "zero cycles, id 0 starts at intact frame 0");
	Check(f1 >= 0 && f1 < TechFlagLogic::FLAG_LOOP && f1 != f0, "different building IDs offset wave phase");
	Check(d0 == TechFlagLogic::FLAG_LOOP, "damaged frame shifts by FLAG_LOOP");
	Check(TechFlagLogic::Shadow_Frame(f0) == TechFlagLogic::FLAG_BODY_FRAMES, "shadow frame shifts by FLAG_BODY_FRAMES");
	Check(TechFlagLogic::Shadow_Frame(d0) == TechFlagLogic::FLAG_BODY_FRAMES + TechFlagLogic::FLAG_LOOP,
		"damaged shadow frame aligns with damaged body frame");
	int const wrap = TechFlagLogic::Wave_Frame(12.37, 99, false);
	Check(wrap >= 0 && wrap < TechFlagLogic::FLAG_LOOP, "wave frame wraps within intact loop");
}


void Test_Tc32_Binding(void)
{
	Files.clear();
	Files["TECHFLAG.TC32"] = Picture(TechFlagLogic::FLAG_WIDTH, TechFlagLogic::FLAG_HEIGHT, TechFlagLogic::FLAG_TOTAL_FRAMES);
	Files["TECHFLGW.TC32"] = Picture(TechFlagLogic::FLAG_WIDTH, TechFlagLogic::FLAG_HEIGHT, TechFlagLogic::FLAG_TOTAL_FRAMES);

	tc32::TcRegistry & registry = tc32::TcRegistry::Instance();
	registry.ResetForTests();
	registry.SetReader(Read);

	ShapeHead b = { { 0, TechFlagLogic::FLAG_WIDTH, TechFlagLogic::FLAG_HEIGHT, TechFlagLogic::FLAG_TOTAL_FRAMES } };
	ShapeHead w = { { 0, TechFlagLogic::FLAG_WIDTH, TechFlagLogic::FLAG_HEIGHT, TechFlagLogic::FLAG_TOTAL_FRAMES } };

	registry.OnShpRetrieved("TECHFLAG.SHP", &b, { .read_now = false, .mixed = true });
	registry.OnShpRetrieved("TECHFLGW.SHP", &w, { .read_now = false, .mixed = true });

	tc32::TcSprite const * const sp_b = registry.Find(&b);
	tc32::TcSprite const * const sp_w = registry.Find(&w);
	Check(sp_b != nullptr && sp_b->name == "TECHFLAG.TC32", "TECHFLAG.SHP binds TECHFLAG.TC32");
	Check(sp_w != nullptr && sp_w->name == "TECHFLGW.TC32", "TECHFLGW.SHP binds TECHFLGW.TC32");

	Check(registry.Release(), "releasing sidecars when HD toggles off succeeds");
	tc32::TcSprite const * const sp_b_again = registry.Find(&b);
	Check(sp_b_again != nullptr && sp_b_again->name == "TECHFLAG.TC32", "TECHFLAG.TC32 rebinds after HD reload");
}

}  // namespace


int main(void)
{
	Test_Type_Selection();
	Test_Armory_Pole_And_Anim();
	Test_Scheme_Ink_And_Wave_Math();
	Test_Tc32_Binding();
	return Failures ? 1 : 0;
}
