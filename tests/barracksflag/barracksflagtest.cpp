/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Selection logic and TC32 sidecar binding for the GDI Barracks house-owned flag swap.

#include "barracksflaglogic.h"
#include "garrisonlook.h"
#include "tc32/tc_registry.hpp"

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


void Test_Anim_Matching(void)
{
	Check(BarracksFlagLogic::Is_Barracks_Flag_Anim("GAPILE_C", "GAPILE_C"), "matches intact GAPILE_C");
	Check(BarracksFlagLogic::Is_Barracks_Flag_Anim("GAPILE_CD", "GAPILE_C"), "matches damaged GAPILE_CD");
	Check(BarracksFlagLogic::Is_Barracks_Flag_Anim("gapile_cd", ""), "matches case-insensitively on anim name");
	Check(BarracksFlagLogic::Is_Barracks_Flag_Anim("CUSTOM_FLAG", "gapile_c"), "matches custom anim using GAPILE_C graphic");
	Check(!BarracksFlagLogic::Is_Barracks_Flag_Anim("GAPILE_A", "GAPILE_A"), "ignores barracks light anim A");
	Check(!BarracksFlagLogic::Is_Barracks_Flag_Anim("GAPILE_B", "GAPILE_B"), "ignores barracks light anim B");
	Check(!BarracksFlagLogic::Is_Barracks_Flag_Anim("GARADR_A", "GARADR_A"), "ignores unrelated building anim");
	Check(!BarracksFlagLogic::Is_Barracks_Flag_Anim(nullptr, nullptr), "handles null names safely");
}


void Test_House_Side_Selection(void)
{
	Check(!BarracksFlagLogic::Use_Nod_Flag(false, false, false), "GDI house keeps GDI flag");
	Check(BarracksFlagLogic::Use_Nod_Flag(false, false, true), "Nod house swaps to Nod flag");
	Check(!BarracksFlagLogic::Use_Nod_Flag(true, false, true), "Neutral/Special keeps GDI flag even if nod bit set");
	Check(!BarracksFlagLogic::Use_Nod_Flag(false, true, true), "Mutant house keeps GDI flag");
}


void Test_Ink_Variant_And_Tc32_Binding(void)
{
	bool const red_white = GarrisonLook::Art_White_Ink(215, 25, 25);
	bool const gold_white = GarrisonLook::Art_White_Ink(230, 185, 30);
	bool const blue_white = GarrisonLook::Art_White_Ink(40, 70, 220);
	Check(!red_white && std::strcmp(BarracksFlagLogic::Nod_Flag_File(red_white), "GAPILE_CN.SHP") == 0,
		"Red Nod house picks black-ink GAPILE_CN.SHP");
	Check(!gold_white && std::strcmp(BarracksFlagLogic::Nod_Flag_File(gold_white), "GAPILE_CN.SHP") == 0,
		"Gold Nod house picks black-ink GAPILE_CN.SHP");
	Check(blue_white && std::strcmp(BarracksFlagLogic::Nod_Flag_File(blue_white), "GAPILE_CNW.SHP") == 0,
		"Blue Nod house picks white-ink GAPILE_CNW.SHP");

	Files.clear();
	Files["GAPILE_CN.TC32"] = Picture(BarracksFlagLogic::FLAG_WIDTH, BarracksFlagLogic::FLAG_HEIGHT, BarracksFlagLogic::FLAG_FRAMES);
	Files["GAPILE_CNW.TC32"] = Picture(BarracksFlagLogic::FLAG_WIDTH, BarracksFlagLogic::FLAG_HEIGHT, BarracksFlagLogic::FLAG_FRAMES);

	tc32::TcRegistry & registry = tc32::TcRegistry::Instance();
	registry.ResetForTests();
	registry.SetReader(Read);

	ShapeHead cn = { { 0, BarracksFlagLogic::FLAG_WIDTH, BarracksFlagLogic::FLAG_HEIGHT, BarracksFlagLogic::FLAG_FRAMES } };
	ShapeHead cnw = { { 0, BarracksFlagLogic::FLAG_WIDTH, BarracksFlagLogic::FLAG_HEIGHT, BarracksFlagLogic::FLAG_FRAMES } };

	registry.OnShpRetrieved("GAPILE_CN.SHP", &cn, { .read_now = false, .mixed = true });
	registry.OnShpRetrieved("GAPILE_CNW.SHP", &cnw, { .read_now = false, .mixed = true });

	tc32::TcSprite const * const sp_cn = registry.Find(&cn);
	tc32::TcSprite const * const sp_cnw = registry.Find(&cnw);
	Check(sp_cn != nullptr && sp_cn->name == "GAPILE_CN.TC32", "GAPILE_CN.SHP binds GAPILE_CN.TC32");
	Check(sp_cnw != nullptr && sp_cnw->name == "GAPILE_CNW.TC32", "GAPILE_CNW.SHP binds GAPILE_CNW.TC32");

	// Toggling HD artwork off and back on reloads the sidecar cleanly.
	Check(registry.Release(), "releasing sidecars when HD turns off succeeds");
	tc32::TcSprite const * const sp_cn_again = registry.Find(&cn);
	Check(sp_cn_again != nullptr && sp_cn_again->name == "GAPILE_CN.TC32", "GAPILE_CN.TC32 rebinds after HD reload");
}


void Test_Buildup_Swap_And_Tc32_Binding(void)
{
	Check(BarracksFlagLogic::Is_Barracks_Buildup("GAPILE", "GAPILEMK"), "matches GAPILE buildup");
	Check(BarracksFlagLogic::Is_Barracks_Buildup("CUSTOM_BRK", "gapilemk"), "matches custom building using GAPILEMK buildup");
	Check(!BarracksFlagLogic::Is_Barracks_Buildup("NAHAND", "NAHANDMK"), "ignores Hand of Nod buildup");
	Check(!BarracksFlagLogic::Is_Barracks_Buildup(nullptr, nullptr), "handles null buildup names safely");

	Check(BarracksFlagLogic::Buildup_Flag_Frame(0) == -1, "buildup frame 0 has no flag");
	Check(BarracksFlagLogic::Buildup_Flag_Frame(13) == -1, "buildup frame 13 (bare pole) has no flag");
	Check(BarracksFlagLogic::Buildup_Flag_Frame(14) == 0, "buildup frame 14 maps to local frame 0");
	Check(BarracksFlagLogic::Buildup_Flag_Frame(19) == 5, "buildup frame 19 maps to local frame 5");
	Check(BarracksFlagLogic::Buildup_Flag_Frame(20) == -1, "buildup frame 20 (shadow half) is out of range");

	Check(std::strcmp(BarracksFlagLogic::Nod_Buildup_File(false, false), "GTPILEMN.SHP") == 0, "temperate black-ink buildup uses GTPILEMN.SHP");
	Check(std::strcmp(BarracksFlagLogic::Nod_Buildup_File(false, true), "GTPILEMW.SHP") == 0, "temperate white-ink buildup uses GTPILEMW.SHP");
	Check(std::strcmp(BarracksFlagLogic::Nod_Buildup_File(true, false), "GAPILEMN.SHP") == 0, "snow black-ink buildup uses GAPILEMN.SHP");
	Check(std::strcmp(BarracksFlagLogic::Nod_Buildup_File(true, true), "GAPILEMW.SHP") == 0, "snow white-ink buildup uses GAPILEMW.SHP");

	Files.clear();
	Files["GTPILEMN.TC32"] = Picture(BarracksFlagLogic::FLAG_WIDTH, BarracksFlagLogic::FLAG_HEIGHT, BarracksFlagLogic::BUILDUP_FLAG_TOTAL_FRAMES);
	Files["GAPILEMW.TC32"] = Picture(BarracksFlagLogic::FLAG_WIDTH, BarracksFlagLogic::FLAG_HEIGHT, BarracksFlagLogic::BUILDUP_FLAG_TOTAL_FRAMES);

	tc32::TcRegistry & registry = tc32::TcRegistry::Instance();
	registry.ResetForTests();
	registry.SetReader(Read);

	ShapeHead mn = { { 0, BarracksFlagLogic::FLAG_WIDTH, BarracksFlagLogic::FLAG_HEIGHT, BarracksFlagLogic::BUILDUP_FLAG_TOTAL_FRAMES } };
	ShapeHead mw = { { 0, BarracksFlagLogic::FLAG_WIDTH, BarracksFlagLogic::FLAG_HEIGHT, BarracksFlagLogic::BUILDUP_FLAG_TOTAL_FRAMES } };

	registry.OnShpRetrieved("GTPILEMN.SHP", &mn, { .read_now = false, .mixed = true });
	registry.OnShpRetrieved("GAPILEMW.SHP", &mw, { .read_now = false, .mixed = true });

	tc32::TcSprite const * const sp_mn = registry.Find(&mn);
	tc32::TcSprite const * const sp_mw = registry.Find(&mw);
	Check(sp_mn != nullptr && sp_mn->name == "GTPILEMN.TC32", "GTPILEMN.SHP binds GTPILEMN.TC32");
	Check(sp_mw != nullptr && sp_mw->name == "GAPILEMW.TC32", "GAPILEMW.SHP binds GAPILEMW.TC32");
}

}  // namespace


int main(void)
{
	Test_Anim_Matching();
	Test_House_Side_Selection();
	Test_Ink_Variant_And_Tc32_Binding();
	Test_Buildup_Swap_And_Tc32_Binding();
	return Failures ? 1 : 0;
}
