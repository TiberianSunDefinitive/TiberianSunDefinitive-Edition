// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "mapland.h"
#include "maplogic.h"
#include "mapobjects.h"
#include "mapsettings.h"
#include "overlay.hh"

#define LIVEPLAY_OBJECTS_RULES_ONLY
#include "liveplayobjects.cpp"
#undef LIVEPLAY_OBJECTS_RULES_ONLY

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

int Passed = 0;
int Failed = 0;

void Check(bool ok, char const * msg)
{
	if (ok) {
		++Passed;
	} else {
		++Failed;
		std::printf("FAIL: %s\n", msg);
	}
}


double Ms_Since(std::chrono::steady_clock::time_point t0)
{
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}


std::string Get_Env(char const * name)
{
#ifdef _MSC_VER
	char * buf = nullptr;
	std::size_t len = 0;
	if (_dupenv_s(&buf, &len, name) != 0 || buf == nullptr) return {};
	std::string out(buf);
	std::free(buf);
	return out;
#else
	char const * val = std::getenv(name);
	return val != nullptr ? std::string(val) : std::string();
#endif
}


bool Read_File_Bytes(std::filesystem::path const & path, std::string & out)
{
	std::ifstream f(path, std::ios::binary);
	if (!f) return false;
	f.seekg(0, std::ios::end);
	auto const sz = f.tellg();
	if (sz < 0) return false;
	out.resize(static_cast<std::size_t>(sz));
	f.seekg(0, std::ios::beg);
	if (sz > 0) f.read(out.data(), sz);
	return static_cast<bool>(f);
}


void Test_Helpers_And_Formats()
{
	using namespace MapObjects;

	Check(Section_From_Name("Units") == Section::UNITS, "Section_From_Name Units");
	Check(Section_From_Name("infantry") == Section::INFANTRY, "Section_From_Name case-insensitive infantry");
	Check(Section_From_Name("AIRCRAFT") == Section::AIRCRAFT, "Section_From_Name AIRCRAFT");
	Check(Section_From_Name("Structures") == Section::STRUCTURES, "Section_From_Name Structures");
	Check(Section_From_Name("Terrain") == Section::TERRAIN, "Section_From_Name Terrain");
	Check(Section_From_Name("Smudge") == Section::SMUDGE, "Section_From_Name Smudge");
	Check(Section_From_Name("Unknown") == Section::NONE, "Section_From_Name Unknown");

	Check(Compass_Dir(0) == 0 && Compass_Dir(2) == 64 && Compass_Dir(-1) == 224, "Compass_Dir wrapping");
	Check(Nearest_Compass(0) == 0 && Nearest_Compass(31) == 1 && Nearest_Compass(245) == 0, "Nearest_Compass rounding");
	Check(std::string(Rank_Label(0)) == "Rookie" && std::string(Rank_Label(100)) == "Veteran" && std::string(Rank_Label(200)) == "Elite", "Rank_Label");
	Check(Step_Rank(0, 1) == 100 && Step_Rank(200, 1) == 0 && Step_Rank(0, -1) == 200, "Step_Rank cycle");

	// Format 4 (X,Y / stride 1000) with Extra trailing fields and comments.
	std::string const raw4 =
		"[Basic]\r\nNewINIFormat=4\r\n\r\n"
		"[Units]\r\n"
		"0=GDI,MMCH,256,30,40,64,Guard,None,100,2,1,-1,1,0,ModA,ModB ; keep comment\r\n"
		"1=Nod,TTNK,200,31,41,128,Hunt,TAG1,0,-1,0,0,1,1\r\n\r\n"
		"[Infantry]\r\n"
		"0=GDI,E1,256,25,26,3,Area Guard,192,None,200,1,0,1,1,InfEx\r\n\r\n"
		"[Aircraft]\r\n"
		"0=GDI,ORCA,256,20,21,32,Guard,None,100,0,1,0,AirEx\r\n\r\n"
		"[Structures]\r\n"
		"0=GDI,GACTWR,256,40,50,0,None,0,1,1,2,1,None,GAROCK,None,1,0,StrEx\r\n\r\n"
		"[Terrain]\r\n"
		"55044=TREE01\r\n\r\n"
		"[Smudge]\r\n"
		"0=CRATER01,18,19,0\r\n";

	MapText::Document doc4(raw4);
	Check(Uses_Two_Cell_Format(doc4), "NewINIFormat=4 uses two-cell format");

	auto const units = Read_Units(doc4);
	Check(units.size() == 2, "Read 2 units");
	Check(units[0].House == "GDI" && units[0].Type == "MMCH" && units[0].At == Place{30, 40}
		&& units[0].Facing == 64 && units[0].Rank == 100 && units[0].Group == 2 && units[0].OnBridge
		&& units[0].Follows == -1 && units[0].Recruitable && !units[0].Autocreate
		&& units[0].Extra == std::vector<std::string>({"ModA", "ModB"}), "Unit 0 fields and Extra parsed");
	Check(units[1].Follows == 0 && units[1].Tag == "TAG1", "Unit 1 Follows and Tag parsed");

	auto const inf = Read_Infantry(doc4);
	Check(inf.size() == 1 && inf[0].Spot == 3 && inf[0].Mission == "Area Guard" && inf[0].Facing == 192
		&& inf[0].Rank == 200 && inf[0].Extra == std::vector<std::string>({"InfEx"}), "Infantry fields and Extra parsed");

	auto const air = Read_Aircraft(doc4);
	Check(air.size() == 1 && air[0].At == Place{20, 21} && air[0].Facing == 32 && air[0].Extra == std::vector<std::string>({"AirEx"}),
		"Aircraft fields and Extra parsed");

	auto const structs = Read_Structures(doc4);
	Check(structs.size() == 1 && structs[0].UpgradeCount == 2 && structs[0].Upgrades[0] == "None"
		&& structs[0].Upgrades[1] == "GAROCK" && structs[0].Upgrades[2] == "None"
		&& structs[0].Spotlight == 1 && structs[0].AIRepairs && structs[0].Rebuild
		&& structs[0].Extra == std::vector<std::string>({"StrEx"}), "Structure fields and Extra parsed");

	auto const terr = Read_Terrain(doc4);
	Check(terr.size() == 1 && terr[0].At == Place{44, 55} && terr[0].Type == "TREE01", "Terrain stride 1000 parsed");

	auto const smudges = Read_Smudges(doc4);
	Check(smudges.size() == 1 && smudges[0].Type == "CRATER01" && smudges[0].At == Place{18, 19} && smudges[0].Data == 0, "Smudge parsed");

	// Unchanged Put_* leaves bytes verbatim.
	Check(Put_Unit(doc4, units[0]) && Put_Infantry(doc4, inf[0]) && Put_Aircraft(doc4, air[0]) && Put_Structure(doc4, structs[0]),
		"Unchanged Put_* succeeds");
	Check(doc4.Bytes() == raw4, "Unchanged Put_* keeps file byte-for-byte identical");

	// Surgical edit on Unit 0 preserves Extra and leaves Unit 1 untouched.
	Unit u0_mod = units[0];
	u0_mod.Facing = 128;
	Check(Put_Unit(doc4, u0_mod), "Put_Unit modified facing");
	auto const u0_back = Get_Unit(doc4, "0");
	Check(u0_back.has_value() && u0_back->Facing == 128 && u0_back->Extra == std::vector<std::string>({"ModA", "ModB"}),
		"Put_Unit preserves Extra trailing fields");
	Check(doc4.Bytes().find("; keep comment") != std::string::npos, "Put_Unit preserves inline comment");

	// Move_Object across all 6 sections.
	ObjectRef moved_ref;
	Check(Move_Object(doc4, {Section::TERRAIN, "55044"}, {45, 56}, -1, false, &moved_ref), "Move Terrain");
	Check(moved_ref == ObjectRef{Section::TERRAIN, "56045"}, "Terrain key renamed to new cell");
	Check(!Find_Terrain_At(doc4, {44, 55}).has_value() && Find_Terrain_At(doc4, {45, 56}) == moved_ref, "Find_Terrain_At updated");

	Check(Move_Object(doc4, {Section::INFANTRY, "0"}, {28, 29}, 1, true), "Move Infantry with spot and bridge");
	auto const inf_moved = Get_Infantry(doc4, "0");
	Check(inf_moved.has_value() && inf_moved->At == Place{28, 29} && inf_moved->Spot == 1 && inf_moved->OnBridge, "Infantry move applied");
	Check(Move_Object(doc4, {Section::INFANTRY, "0"}, {28, 30}, -1, false), "Move Infantry keeping spot");
	Check(Get_Infantry(doc4, "0")->Spot == 1, "spot=-1 preserves existing Infantry spot");

	Check(Move_Object(doc4, {Section::SMUDGE, "0"}, {22, 23}), "Move Smudge");
	Check(Find_Smudge_At(doc4, {22, 23}) == std::optional<ObjectRef>(ObjectRef{Section::SMUDGE, "0"}), "Find_Smudge_At updated");

	// Format 3 (legacy single cell, stride 128).
	std::string const raw3 =
		"[Basic]\r\nNewINIFormat=3\r\n\r\n"
		"[Units]\r\n"
		"0=GDI,MMCH,256,1290,0,Guard,None,0,-1,0,-1,1,1\r\n"
		"1=GDI,HMEC,256,1291,64,Guard,None,0,-1,0,0,1,1\r\n\r\n"
		"[Terrain]\r\n"
		"2570=TREE02\r\n";
	MapText::Document doc3(raw3);
	Check(!Uses_Two_Cell_Format(doc3), "NewINIFormat=3 uses single-cell format");
	auto const u3 = Read_Units(doc3);
	Check(u3.size() == 2 && u3[0].At == Place{10, 10} && u3[1].At == Place{11, 10} && u3[1].Follows == 0,
		"Format 3 units decoded with stride 128");
	auto const t3 = Read_Terrain(doc3);
	Check(t3.size() == 1 && t3[0].At == Place{10, 20}, "Format 3 terrain decoded with stride 128");

	Unit add3;
	add3.House = "Nod";
	add3.Type = "BGGY";
	add3.At = Place{12, 15};
	std::string const k3 = Add_Unit(doc3, add3);
	Check(!k3.empty() && Get_Unit(doc3, k3)->At == Place{12, 15}, "Format 3 Add_Unit round-trips stride 128");
	Terrain nt3;
	nt3.At = Place{7, 9};
	nt3.Type = "TREE03";
	std::string const tk3 = Add_Terrain(doc3, nt3);
	Check(tk3 == std::to_string(9 * 128 + 7) && Find_Terrain_At(doc3, {7, 9}).has_value(), "Format 3 Add_Terrain uses stride 128");
}


void Test_Follows_Remap_And_Cycles()
{
	using namespace MapObjects;

	MapText::Document doc("[Basic]\r\nNewINIFormat=4\r\n\r\n[Units]\r\n"
		"10=GDI,MMCH,256,10,10,0,Guard,None,0,-1,0,-1,1,1\r\n"
		"20=GDI,MMCH,256,11,10,0,Guard,None,0,-1,0,0,1,1\r\n"
		"30=GDI,MMCH,256,12,10,0,Guard,None,0,-1,0,1,1,1\r\n"
		"40=GDI,MMCH,256,13,10,0,Guard,None,0,-1,0,2,1,1\r\n"
		"50=GDI,MMCH,256,14,10,0,Guard,None,0,-1,0,3,1,1\r\n");

	auto const before = Read_Units(doc);
	Check(before.size() == 5, "5 units in convoy");

	// Cycle detection on convoy 0 <- 1 <- 2 <- 3 <- 4.
	Check(Follows_Creates_Cycle(before, 0, 0), "Self-follow creates cycle");
	Check(Follows_Creates_Cycle(before, 0, 1), "Direct 2-cycle detected");
	Check(Follows_Creates_Cycle(before, 0, 4), "5-unit ring cycle detected");
	Check(Follows_Creates_Cycle(before, 1, 3), "Sub-chain cycle detected");
	Check(!Follows_Creates_Cycle(before, 4, 0), "Shortcutting chain toward leader is not a cycle");
	Check(!Follows_Creates_Cycle(before, 2, -1), "Clearing Follows is never a cycle");

	// Remove index 1 (key "20"):
	// Old idx 0 (key "10"): Follows -1 -> -1
	// Old idx 2 (key "30", now idx 1): Follows 1 (removed!) -> -1
	// Old idx 3 (key "40", now idx 2): Follows 2 -> 1
	// Old idx 4 (key "50", now idx 3): Follows 3 -> 2
	Check(Remove_Object(doc, {Section::UNITS, "20"}), "Remove middle unit key 20");
	auto const after = Read_Units(doc);
	Check(after.size() == 4, "4 units remain");
	Check(after[0].Key == "10" && after[0].Follows == -1, "Leader Follows stays -1");
	Check(after[1].Key == "30" && after[1].Follows == -1, "Unit following removed unit resets to -1");
	Check(after[2].Key == "40" && after[2].Follows == 1, "Unit 40 Follows remaps 2 -> 1");
	Check(after[3].Key == "50" && after[3].Follows == 2, "Unit 50 Follows remaps 3 -> 2");

	// Legacy format 3 Follows remapping.
	MapText::Document doc3("[Basic]\r\nNewINIFormat=3\r\n\r\n[Units]\r\n"
		"0=GDI,MMCH,256,1290,0,Guard,None,0,-1,0,-1,1,1\r\n"
		"1=GDI,MMCH,256,1291,0,Guard,None,0,-1,0,0,1,1\r\n"
		"2=GDI,MMCH,256,1292,0,Guard,None,0,-1,0,1,1,1\r\n");
	Check(Remove_Object(doc3, {Section::UNITS, "0"}), "Remove index 0 in Format 3");
	auto const a3 = Read_Units(doc3);
	Check(a3.size() == 2 && a3[0].Follows == -1 && a3[1].Follows == 0, "Format 3 Follows remapped");
}


void Test_Upgrades_And_Property_Patch()
{
	using namespace MapObjects;

	MapText::Document doc("[Basic]\r\nNewINIFormat=4\r\n\r\n"
		"[Units]\r\n"
		"0=GDI,MMCH,256,10,10,0,Guard,None,0,-1,0,-1,1,1\r\n"
		"1=GDI,HMEC,128,11,10,64,Hunt,TAG1,100,3,1,0,0,1\r\n\r\n"
		"[Infantry]\r\n"
		"0=GDI,E1,256,12,10,2,Guard,0,None,0,-1,0,1,1\r\n\r\n"
		"[Aircraft]\r\n"
		"0=Nod,SCRIN,256,13,10,0,Guard,None,0,-1,1,1\r\n\r\n"
		"[Structures]\r\n"
		"0=GDI,GAPOWR,256,20,20,0,None,0,0,1,0,0,None,None,None,0,0\r\n");

	// Structure upgrades.
	Check(Add_Structure_Upgrade(doc, "0", "GAPOWRUP", 2), "Add upgrade slot 0");
	Check(Add_Structure_Upgrade(doc, "0", "GAPOWRUP", 2), "Add upgrade slot 1");
	Check(!Add_Structure_Upgrade(doc, "0", "GAPOWRUP", 2), "Refuse upgrade past max_slots=2");
	auto st = Get_Structure(doc, "0");
	Check(st.has_value() && st->UpgradeCount == 2 && st->Upgrades[0] == "GAPOWRUP" && st->Upgrades[1] == "GAPOWRUP" && st->Upgrades[2] == "None",
		"UpgradeCount and slots consistent after Add_Structure_Upgrade");

	Check(Set_Structure_Upgrade(doc, "0", 0, "None"), "Clear slot 0 while slot 1 stays set");
	st = Get_Structure(doc, "0");
	Check(st.has_value() && st->UpgradeCount == 2 && st->Upgrades[0] == "None" && st->Upgrades[1] == "GAPOWRUP",
		"UpgradeCount stays 2 when slot 1 is still populated");

	Check(Set_Structure_Upgrade(doc, "0", 1, ""), "Clear slot 1 with empty string");
	st = Get_Structure(doc, "0");
	Check(st.has_value() && st->UpgradeCount == 0 && st->Upgrades[1] == "None", "UpgradeCount drops to 0 when all slots cleared");

	// Summarize mixed selection across all 4 techno sections.
	std::vector<ObjectRef> const sel = {
		{Section::UNITS, "0"},
		{Section::UNITS, "1"},
		{Section::INFANTRY, "0"},
		{Section::AIRCRAFT, "0"},
		{Section::STRUCTURES, "0"},
	};
	SelectionSummary const sum = Summarize_Selection(doc, sel);
	Check(sum.Count == 5 && sum.SameSection == Section::NONE && sum.SameType.empty(), "Mixed selection counts and meta");
	Check(sum.HasUnits && sum.HasInfantry && sum.HasAircraft && sum.HasStructures, "All 4 section flags set");
	Check(sum.House.Present && sum.House.Mixed, "House mixed (GDI vs Nod)");
	Check(sum.Health.Present && sum.Health.Mixed, "Health mixed (256 vs 128)");
	Check(sum.Facing.Present && sum.Facing.Mixed, "Facing mixed (0 vs 64)");
	Check(sum.Rank.Present && sum.Rank.Mixed, "Rank mixed (0 vs 100)");
	Check(sum.Follows.Present && sum.Follows.Mixed, "Follows mixed (-1 vs 0)");
	Check(sum.Powered.Present && !sum.Powered.Mixed && sum.Powered.Value == true, "Structure-only Powered shared");
	Check(sum.Sellable.Present && !sum.Sellable.Mixed && sum.Sellable.Value == false, "Structure-only Sellable shared");

	// Same-section summary for Units only.
	SelectionSummary const usum = Summarize_Selection(doc, {{Section::UNITS, "0"}, {Section::UNITS, "1"}});
	Check(usum.Count == 2 && usum.SameSection == Section::UNITS && usum.House.Present && !usum.House.Mixed && usum.House.Value == "GDI",
		"Same-section selection shares GDI house");
	Check(!usum.Powered.Present && !usum.Sellable.Present && !usum.Upgrades[0].Present, "Structure fields absent for unit selection");

	// Apply partial patch: change Health, Rank, Powered, Spotlight, Upgrade[0], and attempt cyclic Follows=1 on unit 0.
	PropertyPatch patch;
	patch.Health = 200;
	patch.Rank = RANK_ELITE;
	patch.Powered = false;
	patch.Spotlight = 2;
	patch.Upgrades[0] = "GAPOWRUP";
	patch.Follows = 1;		// Unit 1 already follows Unit 0 -> cyclic for Unit 0 and self-cyclic for Unit 1!

	Check(Apply_Property_Patch(doc, sel, patch), "Apply_Property_Patch returns true");

	auto const u0 = Get_Unit(doc, "0");
	auto const u1 = Get_Unit(doc, "1");
	auto const inf0 = Get_Infantry(doc, "0");
	auto const air0 = Get_Aircraft(doc, "0");
	auto const st0 = Get_Structure(doc, "0");

	Check(u0->Health == 200 && u0->Rank == RANK_ELITE && u0->House == "GDI" && u0->Facing == 0 && u0->Follows == -1,
		"Unit 0 patched only set fields and rejected cyclic Follows");
	Check(u1->Health == 200 && u1->Rank == RANK_ELITE && u1->Facing == 64 && u1->Follows == 0 && u1->Tag == "TAG1",
		"Unit 1 kept untouched Facing/Tag and rejected self-Follows");
	Check(inf0->Health == 200 && inf0->Rank == RANK_ELITE && inf0->Spot == 2, "Infantry patched Health and Rank only");
	Check(air0->Health == 200 && air0->Rank == RANK_ELITE && air0->House == "Nod", "Aircraft patched Health and Rank only");
	Check(st0->Health == 200 && !st0->Powered && st0->Spotlight == 2 && st0->UpgradeCount == 1 && st0->Upgrades[0] == "GAPOWRUP",
		"Structure patched Health, Powered, Spotlight, Upgrade[0] and UpgradeCount");
}


void Test_Starts_And_Base_Nodes()
{
	using namespace MapObjects;

	MapText::Document doc("[Basic]\r\nNewINIFormat=4\r\n\r\n[Houses]\r\n0=GDI\r\n1=Nod\r\n");
	Check(Set_Start(doc, 0, {25, 35}) && Set_Start(doc, 7, {40, 50}), "Set start positions 0 and 7");
	Check(!Set_Start(doc, -1, {20, 20}) && !Set_Start(doc, 8, {20, 20}), "Out-of-range start index rejected");
	auto const starts = Read_Starts(doc);
	Check(starts.size() == 2 && starts[0].Index == 0 && starts[0].At == Place{25, 35}
		&& starts[1].Index == 7 && starts[1].At == Place{40, 50}, "Read_Starts returns 0 and 7");
	Check(Find_Start_At(doc, {40, 50}) == 7 && Find_Start_At(doc, {99, 99}) == -1, "Find_Start_At");
	Check(Remove_Start(doc, 0) && Read_Starts(doc).size() == 1, "Remove_Start removes waypoint 0");

	// Base nodes.
	Check(Set_Percent_Built(doc, "Spawn1", 75) && Get_Percent_Built(doc, "Spawn1") == 75, "PercentBuilt round-trip");
	Check(Add_Base_Node(doc, "Spawn1", "NAPOWR", {30, 30}, true) == 0, "Add base node 000 with MP nodes enabled");
	Check(Add_Base_Node(doc, "Spawn1", "-1", {32, 30}, false) == 1, "Add defense node -1");
	Check(Add_Base_Node(doc, "Spawn1", "NAHAND", {34, 30}, false) == 2, "Add base node 002");
	Check(Add_Base_Node(doc, "Spawn1", "-4", {35, 30}, false) == -1, "Invalid negative node -4 rejected");
	Check(doc.Get("Basic", "UseMPAIBaseNodes") == std::optional<std::string>("yes"), "enable_mp_nodes sets UseMPAIBaseNodes=yes");

	auto const houses = Base_Node_Houses(doc);
	Check(houses.size() == 1 && houses[0] == "Spawn1", "Base_Node_Houses finds Spawn1");
	auto nodes = Read_Base_Nodes(doc, "Spawn1");
	Check(nodes.size() == 3 && nodes[0].Type == "NAPOWR" && nodes[1].Type == "-1" && nodes[2].Type == "NAHAND",
		"Read_Base_Nodes returns all 3 nodes");

	Check(Remove_Base_Node(doc, "Spawn1", 1), "Remove middle base node 001");
	nodes = Read_Base_Nodes(doc, "Spawn1");
	Check(nodes.size() == 2 && nodes[0].Type == "NAPOWR" && nodes[1].Type == "NAHAND" && nodes[1].Index == 1
		&& doc.Get("Spawn1", "NodeCount") == std::optional<std::string>("2")
		&& !doc.Get("Spawn1", "002").has_value(), "Remove_Base_Node compacts keys and updates NodeCount");
}


void Test_Overlay_Planners()
{
	using namespace MapObjects;

	// 1. Wall_Line_Cells.
	auto const l_single = Wall_Line_Cells({20, 20}, {20, 20});
	Check(l_single.size() == 1 && l_single[0] == Place{20, 20}, "Wall_Line_Cells single cell");

	auto const l_xfirst = Wall_Line_Cells({20, 20}, {24, 22});
	Check(l_xfirst.size() == 7 && l_xfirst[0] == Place{20, 20} && l_xfirst[4] == Place{24, 20} && l_xfirst[6] == Place{24, 22},
		"Wall_Line_Cells prefers longer X axis first");

	auto const l_yfirst = Wall_Line_Cells({20, 20}, {21, 24});
	Check(l_yfirst.size() == 6 && l_yfirst[0] == Place{20, 20} && l_yfirst[4] == Place{20, 24} && l_yfirst[5] == Place{21, 24},
		"Wall_Line_Cells prefers longer Y axis first");

	// 2. Plan_Wall_Line & Clear_Overlay_At 4-bit N=1,E=2,S=4,W=8 frames.
	MapLand::Land land;
	Check(land.Create(40, 40, "TEMPERATE", 0, 0), "Create 40x40 test land");

	WallSpec brick{OVERLAY_BRICK_WALL, {}};
	auto p_h = Plan_Wall_Line(land, brick, {35, 35}, {37, 35});
	Check(p_h.Can() && land.Apply(p_h.Cells), "Lay 3-cell horizontal brick wall");
	Check(land.Get(35, 35)->Overlay == OVERLAY_BRICK_WALL && land.Get(35, 35)->OverlayData == 2, "West end E=2");
	Check(land.Get(36, 35)->Overlay == OVERLAY_BRICK_WALL && land.Get(36, 35)->OverlayData == 10, "Middle E|W=10");
	Check(land.Get(37, 35)->Overlay == OVERLAY_BRICK_WALL && land.Get(37, 35)->OverlayData == 8, "East end W=8");

	// Cross vertically through (36, 35): (36, 34) .. (36, 36) -> center becomes N|E|S|W = 15!
	auto p_v = Plan_Wall_Line(land, brick, {36, 34}, {36, 36});
	Check(p_v.Can() && land.Apply(p_v.Cells), "Lay intersecting vertical brick wall");
	Check(land.Get(36, 34)->OverlayData == 4, "North arm S=4");
	Check(land.Get(36, 35)->OverlayData == 15, "4-way wall cross N|E|S|W=15");
	Check(land.Get(36, 36)->OverlayData == 1, "South arm N=1");

	// Clear center cell (36,35): all 4 arms drop back to isolated frame 0!
	auto p_clr = Clear_Overlay_At(land, {36, 35});
	Check(p_clr.Can() && land.Apply(p_clr.Cells), "Clear center of wall cross");
	Check(land.Get(36, 35)->Overlay == MapLand::OVERLAY_NONE, "Center cleared");
	Check(land.Get(35, 35)->OverlayData == 0 && land.Get(37, 35)->OverlayData == 0
		&& land.Get(36, 34)->OverlayData == 0 && land.Get(36, 36)->OverlayData == 0,
		"All 4 adjacent wall arms updated to frame 0");

	// Preserves high damage nibble when updating existing adjacent wall.
	MapLand::Cell dmg = *land.Get(35, 35);
	dmg.OverlayData = 0x20u;	// Damage stage 2, frame 0.
	land.Set(35, 35, dmg);
	auto p_join = Plan_Wall_Line(land, brick, {36, 35}, {36, 35});
	Check(p_join.Can() && land.Apply(p_join.Cells), "Re-join damaged wall");
	Check(land.Get(35, 35)->OverlayData == (0x20u | 2u), "High damage nibble preserved while low nibble updates to E=2");

	// ConnectWith links matching wall/gate overlay IDs.
	MapLand::Cell gate = *land.Get(38, 35);
	gate.Overlay = OVERLAY_SANDBAG_WALL;
	gate.OverlayData = 0;
	land.Set(38, 35, gate);
	WallSpec brick_conn{OVERLAY_BRICK_WALL, {OVERLAY_SANDBAG_WALL}};
	auto p_conn = Plan_Wall_Line(land, brick_conn, {37, 35}, {37, 35});
	Check(p_conn.Can() && land.Apply(p_conn.Cells), "Wall ConnectWith joins adjacent overlay");
	Check((land.Get(37, 35)->OverlayData & 2u) != 0 && (land.Get(38, 35)->OverlayData & 8u) != 0,
		"ConnectWith sets E on brick wall and W on connected overlay");

	// Refusals: bridge, building, water, rock.
	MapLand::Cell br = *land.Get(45, 45);
	br.Overlay = OVERLAY_BRIDGE1;
	br.OverlayData = OVERLAYDATA_BRIDGE_EW_FULL1;
	land.Set(45, 45, br);

	LandPlan::Standing bldg{"Structures", "0", "GAPOWR", {{42, 42}}};
	LandPlan::Standing water{"Water", "", "", {{43, 42}}};
	LandPlan::Standing rock{"Rock", "", "", {{44, 42}}};
	std::vector<LandPlan::Standing> const stands = {bldg, water, rock};

	auto r_br = Plan_Wall_Line(land, brick, {45, 45}, {46, 45}, stands);
	Check(!r_br.Can() && !r_br.Why.empty() && !r_br.Shown.empty(), "Wall line refuses bridge with Why and Shown");
	auto r_bldg = Plan_Wall_Line(land, brick, {42, 42}, {42, 42}, stands);
	Check(!r_bldg.Can() && !r_bldg.Why.empty() && !r_bldg.Shown.empty(), "Wall line refuses building");
	auto r_wat = Plan_Wall_Line(land, brick, {43, 42}, {43, 42}, stands);
	Check(!r_wat.Can() && !r_wat.Why.empty() && !r_wat.Shown.empty(), "Wall line refuses water");
	auto r_clr_br = Clear_Overlay_At(land, {45, 45});
	Check(!r_clr_br.Can() && !r_clr_br.Why.empty(), "Clear_Overlay_At refuses bridge");

	// 3. Paint_Tiberium & Clear_Tiberium: exact Tiberium_Adjust(false) table {0,1,3,4,6,7,8,10,11} + sparsity.
	MapLand::Land tland;
	Check(tland.Create(50, 50, "TEMPERATE", 0, 0), "Create 50x50 land for Tiberium tests");
	TiberiumBrush tib{OVERLAY_TIBERIUM01, 20, 12};

	// Verify exact 0..8 neighbour stage table by progressively surrounding center (50, 50).
	static constexpr int NB_DX[8] = {0, 1, 1, 1, 0, -1, -1, -1};
	static constexpr int NB_DY[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
	static constexpr std::uint8_t EXPECTED_STAGE[9] = {0, 1, 3, 4, 6, 7, 8, 10, 11};

	auto pt0 = Paint_Tiberium(tland, {{50, 50}}, tib, TiberiumDensity::FULL, 12345u);
	Check(pt0.Can() && tland.Apply(pt0.Cells), "Paint center Tiberium cell");
	Check(tland.Get(50, 50)->OverlayData == EXPECTED_STAGE[0], "0 neighbours -> stage 0");

	bool all_stages_ok = true;
	for (int k = 0; k < 8; ++k) {
		auto ptk = Paint_Tiberium(tland, {{50 + NB_DX[k], 50 + NB_DY[k]}}, tib, TiberiumDensity::FULL, 12345u);
		if (!ptk.Can() || !tland.Apply(ptk.Cells)) all_stages_ok = false;
		if (tland.Get(50, 50)->OverlayData != EXPECTED_STAGE[k + 1]) all_stages_ok = false;
	}
	Check(all_stages_ok, "Tiberium_Adjust parity matches {0,1,3,4,6,7,8,10,11} for 1..8 neighbours");

	// Clear 3 neighbours and verify center drops from 8 -> 5 neighbours (stage 7).
	auto ct = Clear_Tiberium(tland, {{50, 49}, {51, 49}, {51, 50}}, tib);
	Check(ct.Can() && tland.Apply(ct.Cells), "Clear 3 Tiberium neighbours");
	Check(tland.Get(50, 50)->OverlayData == EXPECTED_STAGE[5], "Center re-adjusted to 5 neighbours -> stage 7");

	// Sparsity test over 20x20 = 400 clear cells.
	MapLand::Land sland;
	Check(sland.Create(60, 60, "TEMPERATE", 0, 0), "Create 60x60 land for sparsity test");
	std::vector<Place> patch;
	for (int y = 50; y < 70; ++y) {
		for (int x = 50; x < 70; ++x) patch.push_back({x, y});
	}
	auto const p_light1 = Paint_Tiberium(sland, patch, tib, TiberiumDensity::LIGHT, 42u);
	auto const p_light2 = Paint_Tiberium(sland, patch, tib, TiberiumDensity::LIGHT, 42u);
	auto const p_med = Paint_Tiberium(sland, patch, tib, TiberiumDensity::MEDIUM, 42u);
	auto const p_full = Paint_Tiberium(sland, patch, tib, TiberiumDensity::FULL, 42u);

	Check(p_light1.Cells == p_light2.Cells, "Paint_Tiberium is deterministic for same seed");
	Check(p_light1.Shown.size() >= 100 && p_light1.Shown.size() <= 180, "Light Tiberium ~35% of 400 cells");
	Check(p_med.Shown.size() >= 220 && p_med.Shown.size() <= 300, "Medium Tiberium ~65% of 400 cells");
	Check(p_full.Shown.size() == 400, "Full Tiberium 100% of 400 cells");

	// Blocked Tiberium refusal when all cells are blocked.
	auto const p_tib_blk = Paint_Tiberium(land, {{45, 45}, {42, 42}}, tib, TiberiumDensity::FULL, 1u, stands);
	Check(!p_tib_blk.Can() && !p_tib_blk.Why.empty() && p_tib_blk.Shown.size() == 2,
		"Paint_Tiberium refuses when all cells are blocked by bridge/building");

	// 4. Paint_Veins & Place_Overlay.
	auto const pv = Paint_Veins(sland, {{55, 55}, {56, 55}}, OVERLAY_VEINS);
	Check(pv.Can() && pv.Cells.Size() == 2 && pv.Cells.Edits[0].After.OverlayData == VEIN_SOLID_DATA,
		"Paint_Veins writes VEIN_SOLID_DATA (48)");

	auto const po = Place_Overlay(sland, OVERLAY_CRATE, 0, {55, 55});
	Check(po.Can() && po.Cells.Size() == 1 && po.Cells.Edits[0].After.Overlay == OVERLAY_CRATE, "Place_Overlay places crate");
	auto const po_br = Place_Overlay(sland, OVERLAY_BRIDGE1, 0, {55, 55});
	Check(!po_br.Can() && !po_br.Why.empty(), "Place_Overlay refuses bridge overlay ID");
	auto const po_wat_ok = Place_Overlay(land, OVERLAY_WATER_CRATE, 0, {43, 42}, false, stands);
	Check(po_wat_ok.Can(), "Place_Overlay allows water crate on water");
	auto const po_land_wat = Place_Overlay(land, OVERLAY_CRATE, 0, {43, 42}, false, stands);
	Check(!po_land_wat.Can(), "Place_Overlay refuses land crate on water");
}


void Test_LivePlay_Overlay_Filter_And_RailPillar_Rules()
{
	using namespace LivePlay::Objects::Rules;

	// E-02: Raw JPRAIL overlay (254) and DUMMY* overlays are hidden from FeatureKind::OVERLAYS;
	// TRACKS01..12 and normal overlays stay visible.
	Check(Is_Hidden_Overlay_Name("JPRAIL"), "JPRAIL hidden from FeatureKind::OVERLAYS");
	Check(Is_Hidden_Overlay_Name("jprail"), "jprail (lowercase) hidden from FeatureKind::OVERLAYS");
	Check(Is_Hidden_Overlay_Name("JpRail"), "JpRail (mixed case) hidden from FeatureKind::OVERLAYS");
	Check(Is_Hidden_Overlay_Name("DUMMY"), "DUMMY hidden from FeatureKind::OVERLAYS");
	Check(Is_Hidden_Overlay_Name("DUMMY01"), "DUMMY01 hidden from FeatureKind::OVERLAYS");
	Check(!Is_Hidden_Overlay_Name("TRACKS01"), "TRACKS01 remains visible in FeatureKind::OVERLAYS");
	Check(!Is_Hidden_Overlay_Name("TRACKS12"), "TRACKS12 remains visible in FeatureKind::OVERLAYS");
	Check(!Is_Hidden_Overlay_Name("CRATE"), "CRATE remains visible in FeatureKind::OVERLAYS");

	// E-01: IsRailPillar placement beneath elevated viaduct spans (Is_Overlay_Elevated_Rail) and on water (TKPIWM/TKPIWH).
	// Args: (is_rail_pillar, is_water_based, is_under_bridge, is_elevated_rail, is_other_bridge, has_blocker, is_water, is_rock, is_wall)
	Check(Terrain_Cell_Block_Reason(true, false, true, true, false, false, false, false, false) == nullptr,
		"IsRailPillar allowed beneath elevated viaduct on land");
	Check(Terrain_Cell_Block_Reason(true, false, true, true, false, false, true, false, false) == nullptr,
		"IsRailPillar (TKPIWM/TKPIWH) allowed beneath elevated viaduct on water");
	Check(Terrain_Cell_Block_Reason(true, false, false, false, false, false, true, false, false) == nullptr,
		"IsRailPillar allowed on open water");
	Check(Terrain_Cell_Block_Reason(true, false, true, false, false, false, false, false, false) != nullptr,
		"IsRailPillar still blocked under non-elevated-rail stock bridge");
	Check(Terrain_Cell_Block_Reason(true, false, false, false, true, false, false, false, false) != nullptr,
		"IsRailPillar still blocked on stock bridge overlay");
	Check(Terrain_Cell_Block_Reason(true, false, true, true, false, true, false, false, false) != nullptr,
		"IsRailPillar still blocked when building/terrain/occupier occupies cell");
	Check(Terrain_Cell_Block_Reason(true, false, false, false, false, false, false, true, false) != nullptr,
		"IsRailPillar blocked on cliff rock");
	Check(Terrain_Cell_Block_Reason(true, false, false, false, false, false, false, false, true) != nullptr,
		"IsRailPillar blocked on wall");

	// Non-pillar terrain keeps exact existing restrictions.
	Check(Terrain_Cell_Block_Reason(false, false, true, true, false, false, false, false, false) != nullptr,
		"Ordinary tree still blocked beneath elevated viaduct");
	Check(Terrain_Cell_Block_Reason(false, false, false, false, false, false, true, false, false) != nullptr,
		"Ordinary tree still blocked on water");
	Check(Terrain_Cell_Block_Reason(false, true, false, false, false, false, true, false, false) == nullptr,
		"Water-based terrain allowed on water");
	Check(Terrain_Cell_Block_Reason(false, true, false, false, false, false, false, false, false) != nullptr,
		"Water-based terrain refused on dry land");
}


bool Find_Free_Ground_Cell(MapLand::Land const & land, MapText::Document const & doc, MapObjects::Place & out)
{
	std::vector<MapObjects::Place> starts;
	for (auto const & sp : MapObjects::Read_Starts(doc)) starts.push_back(sp.At);

	auto is_start = [&](int x, int y) {
		for (auto const & s : starts) if (s.X == x && s.Y == y) return true;
		return false;
	};

	int const ext = land.Extent();
	for (int y = 2; y < ext - 2; ++y) {
		for (int x = 2; x < ext - 2; ++x) {
			MapLand::Cell const * c = land.Get(x, y);
			MapLand::Cell const * ce = land.Get(x + 1, y);
			if (c == nullptr || ce == nullptr) continue;
			if (!c->Present || !ce->Present) continue;
			if (c->Overlay != MapLand::OVERLAY_NONE || ce->Overlay != MapLand::OVERLAY_NONE) continue;
			if (c->Ice != 0 || ce->Ice != 0) continue;
			if (is_start(x, y) || MapObjects::Find_Terrain_At(doc, {x, y}).has_value()) continue;
			// Ensure not under a bridge deck or on a tube mouth.
			bool tube = false;
			for (auto const & t : land.Tubes()) {
				if (t.Enter == MapObjects::Place{x, y} || t.Exit == MapObjects::Place{x, y}
					|| t.Enter == MapObjects::Place{x + 1, y} || t.Exit == MapObjects::Place{x + 1, y}) {
					tube = true;
					break;
				}
			}
			if (tube) continue;
			// Quick check that surrounding cells aren't high bridge decks.
			bool near_bridge = false;
			for (int dy = -2; dy <= 2 && !near_bridge; ++dy) {
				for (int dx = -2; dx <= 2; ++dx) {
					MapLand::Cell const * nb = land.Get(x + dx, y + dy);
					if (nb && nb->Overlay != MapLand::OVERLAY_NONE) {
						OverlayType const ov = static_cast<OverlayType>(nb->Overlay);
						if (Overlay_Is_High_Deck(ov) || Overlay_Is_Any_Low_Bridge(ov)) {
							near_bridge = true;
							break;
						}
					}
				}
			}
			if (near_bridge) continue;
			out = {x, y};
			return true;
		}
	}
	return false;
}


void Test_Corpus_100_Maps()
{
	using namespace MapObjects;

	std::string const env = Get_Env("MAP_CORPUS");
	std::filesystem::path root = env;
	if (root.empty() || !std::filesystem::exists(root)) {
		std::printf("Corpus skipped: folder not found (%s).\n", root.string().c_str());
		return;
	}

	std::vector<std::filesystem::path> maps;
	for (auto const & entry : std::filesystem::recursive_directory_iterator(root)) {
		if (entry.is_regular_file() && entry.path().extension() == ".map") {
			maps.push_back(entry.path());
		}
	}
	std::sort(maps.begin(), maps.end());

	auto const t0 = std::chrono::steady_clock::now();
	int parse_ok = 0;
	int unchanged_put_ok = 0;
	int base_node_maps = 0;
	int total_base_nodes = 0;
	int base_node_rt_ok = 0;
	int place_undo_ok = 0;
	int total_units = 0, total_inf = 0, total_air = 0, total_str = 0, total_ter = 0, total_smu = 0, total_starts = 0;

	for (std::filesystem::path const & path : maps) {
		std::string raw;
		if (!Read_File_Bytes(path, raw)) {
			Check(false, "Read corpus map file");
			continue;
		}
		std::string const fname = path.filename().string();
		MapText::Document doc(raw);

		// 1. Read, write, compare: every object section parses cleanly and unchanged Put_* is byte-identical.
		auto const units = Read_Units(doc);
		auto const inf = Read_Infantry(doc);
		auto const air = Read_Aircraft(doc);
		auto const structs = Read_Structures(doc);
		auto const terr = Read_Terrain(doc);
		auto const smudges = Read_Smudges(doc);
		auto const starts = Read_Starts(doc);

		bool const counts_match =
			units.size() == doc.Entries("Units").size()
			&& inf.size() == doc.Entries("Infantry").size()
			&& air.size() == doc.Entries("Aircraft").size()
			&& structs.size() == doc.Entries("Structures").size()
			&& terr.size() == doc.Entries("Terrain").size()
			&& smudges.size() == doc.Entries("Smudge").size();

		if (counts_match) {
			++parse_ok;
		} else {
			std::printf("FAIL corpus parse counts %s\n", fname.c_str());
			++Failed;
		}

		total_units += static_cast<int>(units.size());
		total_inf += static_cast<int>(inf.size());
		total_air += static_cast<int>(air.size());
		total_str += static_cast<int>(structs.size());
		total_ter += static_cast<int>(terr.size());
		total_smu += static_cast<int>(smudges.size());
		total_starts += static_cast<int>(starts.size());

		// Unchanged Put_* must preserve bytes verbatim.
		MapText::Document doc_put(raw);
		bool puts_ok = true;
		for (auto const & u : units) if (!Put_Unit(doc_put, u)) puts_ok = false;
		for (auto const & i : inf) if (!Put_Infantry(doc_put, i)) puts_ok = false;
		for (auto const & a : air) if (!Put_Aircraft(doc_put, a)) puts_ok = false;
		for (auto const & s : structs) if (!Put_Structure(doc_put, s)) puts_ok = false;
		if (puts_ok && doc_put.Bytes() == raw) {
			++unchanged_put_ok;
		} else {
			std::printf("FAIL corpus unchanged Put_* %s\n", fname.c_str());
			++Failed;
		}

		// Base nodes round-trip across all maps with base nodes.
		auto const bn_houses = Base_Node_Houses(doc);
		if (!bn_houses.empty()) {
			++base_node_maps;
			bool map_bn_ok = true;
			for (std::string const & h : bn_houses) {
				auto const nodes = Read_Base_Nodes(doc, h);
				total_base_nodes += static_cast<int>(nodes.size());
				// Round-trip: remove all from a copy and re-add in order, verify identical parsed list.
				MapText::Document bn_doc(raw);
				while (Remove_Base_Node(bn_doc, h, 0)) {}
				if (!Read_Base_Nodes(bn_doc, h).empty()) map_bn_ok = false;
				for (auto const & nd : nodes) {
					if (Add_Base_Node(bn_doc, h, nd.Type, nd.At, false) < 0) map_bn_ok = false;
				}
				if (Read_Base_Nodes(bn_doc, h) != nodes) map_bn_ok = false;
			}
			if (map_bn_ok) {
				++base_node_rt_ok;
			} else {
				std::printf("FAIL corpus base nodes round-trip %s\n", fname.c_str());
				++Failed;
			}
		}

		// 2. Place, undo, compare through MapLogic::Project (Change + Undo -> exact original bytes).
		MapLand::Land base_land;
		std::string lerr;
		Place free_cell;
		if (!base_land.Read(doc, lerr) || !Find_Free_Ground_Cell(base_land, doc, free_cell)) {
			std::printf("FAIL corpus free cell search %s: %s\n", fname.c_str(), lerr.c_str());
			++Failed;
			continue;
		}

		MapLogic::Project proj(raw);
		bool all_steps_ok = true;
		auto verify_step = [&](char const * label, auto && fn) {
			bool const changed = proj.Change(label, fn);
			bool const changed_bytes = (proj.Text().Bytes() != raw);
			bool const undone = proj.Undo();
			bool const restored = (proj.Text().Bytes() == raw);
			if (!changed || !changed_bytes || !undone || !restored) {
				std::printf("FAIL corpus place+undo %s [%s]: chg=%d diff=%d undo=%d eq=%d\n",
					fname.c_str(), label, changed ? 1 : 0, changed_bytes ? 1 : 0, undone ? 1 : 0, restored ? 1 : 0);
				all_steps_ok = false;
			}
		};

		// 1. Unit
		verify_step("Place unit", [&](MapText::Document & d) {
			Unit u;
			u.House = "GDI";
			u.Type = "MMCH";
			u.At = free_cell;
			Add_Unit(d, u);
		});
		// 2. Infantry
		verify_step("Place infantry", [&](MapText::Document & d) {
			Infantry inf_item;
			inf_item.House = "GDI";
			inf_item.Type = "E1";
			inf_item.At = free_cell;
			inf_item.Spot = 2;
			Add_Infantry(d, inf_item);
		});
		// 3. Aircraft
		verify_step("Place aircraft", [&](MapText::Document & d) {
			Aircraft air_item;
			air_item.House = "GDI";
			air_item.Type = "ORCA";
			air_item.At = free_cell;
			Add_Aircraft(d, air_item);
		});
		// 4. Structure + upgrade
		verify_step("Place structure+upgrade", [&](MapText::Document & d) {
			Structure s;
			s.House = "GDI";
			s.Type = "GAPOWR";
			s.At = free_cell;
			std::string const key = Add_Structure(d, s);
			Add_Structure_Upgrade(d, key, "GAPOWRUP");
		});
		// 5. Terrain
		verify_step("Place terrain", [&](MapText::Document & d) {
			Terrain t;
			t.At = free_cell;
			t.Type = "TREE01";
			Add_Terrain(d, t);
		});
		// 6. Smudge
		verify_step("Place smudge", [&](MapText::Document & d) {
			Smudge sm;
			sm.Type = "CRATER01";
			sm.At = free_cell;
			Add_Smudge(d, sm);
		});
		// 7. Wall line
		verify_step("Place wall line", [&](MapText::Document & d) {
			MapLand::Land wl = base_land;
			auto const plan = Plan_Wall_Line(wl, WallSpec{OVERLAY_BRICK_WALL, {}}, free_cell, {free_cell.X + 1, free_cell.Y});
			if (plan.Can() && wl.Apply(plan.Cells)) wl.Write(d);
		});
		// 8. Tiberium brush
		verify_step("Paint Tiberium", [&](MapText::Document & d) {
			MapLand::Land tl = base_land;
			TiberiumBrush const tib{OVERLAY_TIBERIUM01, 20, 12};
			auto const plan = Paint_Tiberium(tl, {free_cell, {free_cell.X + 1, free_cell.Y}}, tib, TiberiumDensity::FULL, 7u);
			if (plan.Can() && tl.Apply(plan.Cells)) tl.Write(d);
		});
		// 9. Start position
		verify_step("Set start", [&](MapText::Document & d) {
			Set_Start(d, 7, free_cell);
		});
		// 10. Base node
		verify_step("Add base node", [&](MapText::Document & d) {
			Add_Base_Node(d, "Spawn1", "GAPOWR", free_cell, true);
		});
		// 11. Map settings change
		verify_step("Edit map settings", [&](MapText::Document & d) {
			MapSettings::Settings const before_s = MapSettings::Read(d);
			MapSettings::Settings after_s = before_s;
			after_s.Author = "Map Editor Test";
			after_s.Basic.FreeRadar = !before_s.Basic.FreeRadar;
			MapSettings::Write(d, before_s, after_s);
		});

		if (all_steps_ok) {
			++place_undo_ok;
		} else {
			++Failed;
		}
	}

	int const n = static_cast<int>(maps.size());
	double const ms = Ms_Since(t0);
	Check(n == 100, "Found all 100 corpus maps");
	Check(parse_ok == n, "All 100 corpus maps parse every object section cleanly");
	Check(unchanged_put_ok == n, "All 100 corpus maps unchanged Put_* byte-for-byte identical");
	Check(base_node_maps == 13 && total_base_nodes == 474 && base_node_rt_ok == 13,
		"All 474 base nodes across 13 maps round-trip cleanly");
	Check(place_undo_ok == n, "All 100 corpus maps pass 11 place+undo byte-identical checks");

	std::printf("Objects corpus (%d maps, %.1f ms): units=%d inf=%d air=%d str=%d ter=%d smu=%d starts=%d nodes=%d/%d maps; parse=%d/%d put=%d/%d place+undo=%d/%d\n",
		n, ms, total_units, total_inf, total_air, total_str, total_ter, total_smu, total_starts,
		total_base_nodes, base_node_maps, parse_ok, n, unchanged_put_ok, n, place_undo_ok, n);
}

} // namespace


int main()
{
	Test_Helpers_And_Formats();
	Test_Follows_Remap_And_Cycles();
	Test_Upgrades_And_Property_Patch();
	Test_Starts_And_Base_Nodes();
	Test_Overlay_Planners();
	Test_LivePlay_Overlay_Filter_And_RailPillar_Rules();
	Test_Corpus_100_Maps();

	std::printf("MapObjects: %d checks passed, %d failed.\n", Passed, Failed);
	return Failed == 0 ? 0 : 1;
}
