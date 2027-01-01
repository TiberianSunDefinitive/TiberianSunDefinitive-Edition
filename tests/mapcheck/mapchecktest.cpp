// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "mapcheck.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace {

using MapCatalog::Value;
using MapCheck::Finding;
using MapLogic::Base;
using MapLogic::Kind;
using MapLogic::Reference;
using MapValue::Item;

int Failures = 0;
int Passed = 0;

void Check(bool ok, char const * what)
{
	if (ok) {
		++Passed;
	} else {
		std::printf("FAILED: %s\n", what);
		++Failures;
	}
}


class FakeLists final : public MapValue::Lists {
public:
	std::map<Value, std::vector<Item>> Data;
	std::vector<Item> Empty;

	std::vector<Item> const & All(Value kind) const override
	{
		auto const it = Data.find(kind);
		return it != Data.end() ? it->second : Empty;
	}
};


class EmptyLists final : public MapValue::Lists {
public:
	std::vector<Item> Empty;
	std::vector<Item> const & All(Value) const override {return Empty;}
};


FakeLists Make_Lists()
{
	FakeLists lists;
	lists.Data[Value::BUILDING] = {
		{0, "GAPOWR", "GDI Power Plant"},
		{1, "NAPOWR", "Nod Power Plant"},
		{2, "NAHAND", "Hand of Nod"},
	};
	lists.Data[Value::UNIT] = {
		{0, "MMCH", "Titan"},
		{1, "HTNK", "Tick Tank"},
	};
	lists.Data[Value::INFANTRY] = {
		{0, "E1", "Light Infantry"},
		{1, "E2", "Disc Thrower"},
	};
	lists.Data[Value::AIRCRAFT] = {
		{0, "ORCA", "Orca Fighter"},
	};
	lists.Data[Value::SUPERWEAPON] = {
		{0, "IonCannonSpecial", "Ion Cannon"},
	};
	lists.Data[Value::WEAPON] = {
		{0, "Vulcan", "Vulcan"},
	};
	lists.Data[Value::ANIMATION] = {
		{0, "EXPLOSML", "Small Explosion"},
		{1, "FIRE1", "Fire"},
	};
	lists.Data[Value::VOXEL_ANIMATION] = {
		{7, "METEOR01", "Meteor"},
	};
	lists.Data[Value::PARTICLE] = {
		{0, "GasCloudSys", "Gas Cloud"},
	};
	lists.Data[Value::COLOUR] = {
		{0, "Gold", "Gold"},
		{1, "Red", "Red"},
		{2, "Blue", "Blue"},
	};
	lists.Data[Value::MOVIE] = {
		{0, "INTRO", "Intro"},
	};
	lists.Data[Value::TEXT] = {
		{10, "10", "Hold the line."},
		{11, "HELLO", "Hello commander."},
	};
	lists.Data[Value::SPEECH] = {
		{0, "EVA_MissionAccomplished", "Mission accomplished"},
		{1, "EVA_ReinforcementsHaveArrived", "Reinforcements have arrived"},
	};
	lists.Data[Value::SOUND] = {
		{0, "BOOM1", "Boom"},
		{1, "SIREN1", "Siren"},
	};
	lists.Data[Value::THEME] = {
		{0, "DUSK", "Dusk Hour"},
	};
	return lists;
}


Base Make_Corpus_Base(bool firestorm)
{
	Base base;
	base.Houses = {"GDI", "Nod", "Neutral", "Special"};

	static char const * const kTsTeams[] = {
		"073A8070-G", "073A95D0-G", "073A9BF0-G", "073A9D80-G", "073A9E50-G", "073AE6C0-G",
		"073AF400-G", "07E7F0E0-G", "07E89580-G", "07E89DD0-G", "07E8CF50-G", "07ECE560-G",
		"080CFC20-G", "0832D440-G", "0832E160-G", "0832E300-G", "0832E3D0-G", "0832E770-G",
		"084D4730-G", "084D7830-G", "084DAA80-G", "084DB800-G", "084DB8D0-G", "084DB9A0-G",
		"084DBB40-G", "084DBDB0-G", "084DF640-G", "084E0090-G", "084E0B90-G", "084EB730-G",
		"090E0620-G", "0964EA20-G", "0964EBC0-G", "0A9BBA70-G", "0A9BBB40-G", "0A9BBC10-G",
	};
	static char const * const kFsExtraTeams[] = {
		"041A74B0-G", "08823850-G", "08823C40-G", "08824090-G",
		"095E1CA0-G", "09E4FE60-G", "0A70E770-G", "0A70FB30-G",
	};
	static char const * const kScripts[] = {
		"075ABE00-G", "075AD760-G", "0786DA60-G", "07E686F0-G", "07F76BE0-G",
		"07F7B2A0-G", "07F7C5E0-G", "07F7E3B0-G", "08462780-G", "08463030-G",
	};
	static char const * const kTaskForces[] = {
		"073A8CF0-G", "073A9510-G", "073AACA0-G", "075E2180-G", "075E2310-G",
		"07E04DC0-G", "07EA4290-G", "07ECC200-G", "07ECE4A0-G", "0804C530-G",
		"08063D20-G", "085EC2D0-G", "09EF0540-G",
	};

	for (char const * id : kTsTeams) base.Teams.emplace_back(id);
	if (firestorm) {
		for (char const * id : kFsExtraTeams) base.Teams.emplace_back(id);
	}
	std::size_t const want_teams = firestorm ? 420u : 388u;
	while (base.Teams.size() < want_teams) {
		base.Teams.push_back("GTEAM_" + std::to_string(base.Teams.size()));
	}
	for (int i = 0; i < 8; ++i) {
		base.TeamsAfterMap.push_back("GAFTER_" + std::to_string(i));
	}
	for (char const * id : kScripts) base.Scripts.emplace_back(id);
	while (base.Scripts.size() < 19u) {
		base.Scripts.push_back("GSCRIPT_" + std::to_string(base.Scripts.size()));
	}
	for (char const * id : kTaskForces) base.TaskForces.emplace_back(id);
	std::size_t const want_tfs = firestorm ? 90u : 86u;
	while (base.TaskForces.size() < want_tfs) {
		base.TaskForces.push_back("GTF_" + std::to_string(base.TaskForces.size()));
	}
	return base;
}


Base Make_Base()
{
	Base base;
	base.Houses = {"GDI", "Nod", "Neutral", "Special"};
	base.Teams = {"09000000-G"};
	base.Scripts = {"09000001-G"};
	base.TaskForces = {"09000002-G"};
	base.TeamsAfterMap = {"09000099-G"};
	return base;
}


bool Has_Finding(
	std::vector<Finding> const & list,
	bool serious,
	Kind kind,
	std::string_view id,
	std::string_view text_substr,
	int where = -999)
{
	for (Finding const & f : list) {
		if (f.Serious != serious) continue;
		if (f.Kind != kind) continue;
		if (!id.empty() && f.Id != id) continue;
		if (where != -999 && f.Where != where) continue;
		if (f.Text.find(text_substr) != std::string::npos) return true;
	}
	return false;
}


void Check_Invariants(std::vector<Finding> const & list, char const * label)
{
	bool seen_hint = false;
	for (Finding const & f : list) {
		if (!f.Serious) seen_hint = true;
		else if (seen_hint) {
			std::printf("FAILED: serious finding after hint in %s: %s\n", label, f.Text.c_str());
			++Failures;
			return;
		}
		if (f.Text.empty() || f.Text.back() != '.') {
			std::printf("FAILED: text not a sentence in %s: '%s'\n", label, f.Text.c_str());
			++Failures;
			return;
		}
	}
	++Passed;
}


std::vector<Finding> Run_Check(std::string const & ini, MapValue::Lists const & lists, Base const & base = Make_Base())
{
	MapText::Document doc(ini);
	MapLogic::Map const map(doc, base);
	std::vector<Finding> res = MapCheck::Check(map, lists);
	Check_Invariants(res, "synthetic");
	return res;
}


std::string Read_File(std::filesystem::path const & path)
{
	std::ifstream file(path, std::ios::binary);
	if (!file) return {};
	file.seekg(0, std::ios::end);
	std::streamoff const size = file.tellg();
	if (size <= 0) return {};
	file.seekg(0, std::ios::beg);
	std::string bytes(static_cast<std::size_t>(size), '\0');
	file.read(bytes.data(), size);
	return bytes;
}


std::string Lower_Ascii(std::string_view s)
{
	std::string out(s);
	for (char & ch : out) {
		if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
	}
	return out;
}


void Clean_Map_Has_No_Findings()
{
	FakeLists const lists = Make_Lists();
	std::string const ini =
		"[Basic]\r\nNewINIFormat=4\r\n"
		"[Houses]\r\n0=GDI\r\n1=Nod\r\n"
		"[GDI]\r\nAllies=Nod\r\nActsLike=0\r\nColor=Gold\r\nNodeCount=2\r\n000=GAPOWR,10,10\r\n001=-1,12,12\r\n"
		"[Waypoints]\r\n0=10010\r\n1=15015\r\n"
		"[VariableNames]\r\n0=Alerted,0\r\n1=BannerVar,1\r\n"
		"[Tutorial]\r\n10=Value {{l_BannerVar}}\r\n"
		"[TaskForces]\r\n0=01000010\r\n"
		"[01000010]\r\nName=Scout Squad\r\n0=2,E1\r\n1=1,MMCH\r\n"
		"[ScriptTypes]\r\n0=01000020\r\n"
		"[01000020]\r\nName=Patrol\r\n0=3,1\r\n1=6,1\r\n"
		"[TeamTypes]\r\n0=01000030\r\n"
		"[01000030]\r\nName=Alpha\r\nHouse=GDI\r\nTaskForce=01000010\r\nScript=01000020\r\nWaypoint=B\r\nMax=2\r\nTag=01000050\r\n"
		"[AITriggerTypes]\r\n"
		"01000040=Build Alpha,01000030,GDI,1,0,GAPOWR,0100000003000000000000000000000000000000000000000000000000000000,50,10,100,1,0,1,0,<none>,1,1,1\r\n"
		"[Triggers]\r\n"
		"01000001=GDI,<none>,Start Wave,0,1,1,1,0\r\n"
		"01000002=Spawn1,<none>,Unit Dies,0,1,1,1,0\r\n"
		"[Events]\r\n"
		"01000001=2,13,0,5,36,0,0\r\n"
		"01000002=1,7,0,0\r\n"
		"[Actions]\r\n"
		"01000001=3,7,1,01000030,0,0,0,0,A,56,0,0,0,0,0,0,A,11,0,10,0,0,0,0,A\r\n"
		"01000002=2,19,6,BOOM1,0,0,0,0,A,105,0,0,0,0,0,0,A\r\n"
		"[Tags]\r\n"
		"01000050=0,Unit Dies Tag,01000002\r\n"
		"01000051=0,Start Wave Tag,01000001\r\n"
		"[Structures]\r\n"
		"0=GDI,GAPOWR,256,10,10,0,01000050,0,0,1,0,0,None,None,None,0,0\r\n";

	auto const res = Run_Check(ini, lists);
	if (!res.empty()) {
		for (Finding const & f : res) {
			std::printf("  UNEXPECTED: [%s] id=%s text=%s\n", f.Serious ? "SERIOUS" : "HINT", f.Id.c_str(), f.Text.c_str());
		}
	}
	Check(res.empty(), "clean valid map produces 0 findings");
}


void Missing_References_Serious()
{
	FakeLists const lists = Make_Lists();
	std::string const ini =
		"[Basic]\r\nNewINIFormat=4\r\n"
		"[Houses]\r\n0=GDI\r\n"
		"[GDI]\r\nAllies=GhostHouse\r\nActsLike=99\r\nColor=Ultraviolet\r\nNodeCount=1\r\n000=NO_SUCH_BLDG,5,5\r\n"
		"[Waypoints]\r\n0=10010\r\n"
		"[TaskForces]\r\n0=01000010\r\n"
		"[01000010]\r\nName=Bad Force\r\n0=2,NO_UNIT\r\n1=1,GAPOWR\r\n2=0,E1\r\n"
		"[ScriptTypes]\r\n0=01000020\r\n"
		"[01000020]\r\nName=Bad Script\r\n0=3,77\r\n1=17,99\r\n2=18,99\r\n3=20,99\r\n4=46,99\r\n5=24,99\r\n6=51,99\r\n"
		"[TeamTypes]\r\n0=01000030\r\n1=01000031\r\n"
		"[01000030]\r\nName=Bad Team\r\nHouse=NoHouse\r\nTaskForce=NoTF\r\nScript=NoScript\r\nTag=NoTag\r\nWaypoint=Z\r\nMax=1\r\n"
		"[01000031]\r\nName=Empty Refs Team\r\nHouse=GDI\r\nMax=1\r\n"
		"[AITriggerTypes]\r\n"
		"01000040=Bad AI,NoTeam1,NoHouse,1,0,NO_OBJ,0100000003000000000000000000000000000000000000000000000000000000,50,10,100,1,0,1,0,NoTeam2,1,1,1\r\n"
		"01000041=Empty AI,<none>,<all>,1,0,<none>,0100000003000000000000000000000000000000000000000000000000000000,50,10,100,1,0,1,0,<none>,1,1,1\r\n"
		"[Triggers]\r\n"
		"01000001=NoHouse,NoLink,Bad Trig,0,1,1,1,0\r\n"
		"[Events]\r\n"
		"01000001=6,44,0,-1,23,1,NoTeam,34,0,77,19,0,99,36,0,600,999,0,0\r\n"
		"[Actions]\r\n"
		"01000001=12,1,0,99,0,0,0,0,A,4,0,0,0,0,0,0,A,53,2,NoTrig,0,0,0,0,A,70,3,NoTag,0,0,0,0,A,17,0,77,0,0,0,0,A,48,0,0,0,0,0,0,Z,41,0,99,0,0,0,0,A,19,6,NO_SND,0,0,0,0,A,21,5,NO_VOX,0,0,0,0,A,20,7,NO_THM,0,0,0,0,A,11,0,NO_TXT,99,0,0,0,A,999,0,0,0,0,0,0,A\r\n"
		"[Tags]\r\n"
		"01000050=0,Bad Tag,NoTrig\r\n"
		"01000051=0,Empty Tag,<none>\r\n"
		"[CellTags]\r\n"
		"10010=NoCellTag\r\n"
		"[Units]\r\n"
		"0=BadObjHouse,NO_VEH,256,10,10,0,Guard,NoObjTag,0,-1,0,-1,1,1\r\n";

	auto const res = Run_Check(ini, lists);
	Check(Has_Finding(res, true, Kind::HOUSE, "GDI", "ally house"), "missing ally house");
	Check(Has_Finding(res, true, Kind::HOUSE, "GDI", "Acts like"), "invalid ActsLike");
	Check(Has_Finding(res, true, Kind::HOUSE, "GDI", "color"), "unknown house color");
	Check(Has_Finding(res, true, Kind::HOUSE, "GDI", "base node"), "unknown base node building");
	Check(Has_Finding(res, true, Kind::TASKFORCE, "01000010", "Member 1 names a unit"), "unknown taskforce unit");
	Check(Has_Finding(res, true, Kind::TASKFORCE, "01000010", "Member 2 names a unit"), "building rejected in taskforce");
	Check(Has_Finding(res, true, Kind::TASKFORCE, "01000010", "Member 3 has a count of zero"), "taskforce qty <= 0");
	Check(Has_Finding(res, true, Kind::SCRIPT, "01000020", "Line 1 names a waypoint", 0), "script unplaced waypoint");
	Check(Has_Finding(res, true, Kind::SCRIPT, "01000020", "Line 2 names a script", 1), "script missing script index");
	Check(Has_Finding(res, true, Kind::SCRIPT, "01000020", "Line 3 names a team", 2), "script missing team index");
	Check(Has_Finding(res, true, Kind::SCRIPT, "01000020", "Line 4 names a house", 3), "script missing house index");
	Check(Has_Finding(res, true, Kind::SCRIPT, "01000020", "Line 5 names a building", 4), "script unknown building");
	Check(Has_Finding(res, true, Kind::SCRIPT, "01000020", "Line 6 names a speech", 5), "script unknown speech");
	Check(Has_Finding(res, true, Kind::SCRIPT, "01000020", "Line 7 names an animation", 6), "script unknown animation");
	Check(Has_Finding(res, true, Kind::TEAM, "01000030", "house that does not exist"), "team missing house");
	Check(Has_Finding(res, true, Kind::TEAM, "01000030", "task force that does not exist"), "team missing taskforce");
	Check(Has_Finding(res, true, Kind::TEAM, "01000030", "script that does not exist"), "team missing script");
	Check(Has_Finding(res, true, Kind::TEAM, "01000030", "tag that does not exist"), "team missing tag");
	Check(Has_Finding(res, true, Kind::TEAM, "01000030", "waypoint that is not placed"), "team unplaced waypoint");
	Check(Has_Finding(res, true, Kind::TEAM, "01000031", "Has no task force"), "team without taskforce");
	Check(Has_Finding(res, true, Kind::TEAM, "01000031", "Has no script"), "team without script");
	Check(Has_Finding(res, true, Kind::AI_TRIGGER, "01000040", "Primary team does not exist"), "ai missing primary team");
	Check(Has_Finding(res, true, Kind::AI_TRIGGER, "01000040", "Secondary team does not exist"), "ai missing secondary team");
	Check(Has_Finding(res, true, Kind::AI_TRIGGER, "01000040", "house that does not exist"), "ai missing house");
	Check(Has_Finding(res, true, Kind::AI_TRIGGER, "01000040", "unit or building that does not exist"), "ai missing object");
	Check(Has_Finding(res, true, Kind::AI_TRIGGER, "01000041", "Has no primary team"), "ai empty primary team");
	Check(Has_Finding(res, true, Kind::AI_TRIGGER, "01000041", "needs a unit or building"), "ai condition 0 without object");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "house that does not exist"), "trigger missing house");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "linked trigger that does not exist"), "trigger missing linked");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Event 1 names a house", 0), "event 44 house -1 rejected");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Event 2 names a team", 1), "event missing team");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Event 3 names a waypoint", 2), "event unplaced waypoint");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Event 4 names a building", 3), "event unknown building");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Event 5 names a variable", 4), "event variable out of range");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Event 6 is not recognized", 5), "unknown event id");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Action 1 names a house", 0), "action missing house");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Action 2 names a team", 1), "action empty team code 0");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Action 3 names a trigger", 2), "action dangling trigger");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Action 4 names a tag", 3), "action dangling tag");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Action 5 names a waypoint", 4), "action unplaced numeric waypoint");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Action 6 names a waypoint", 5), "action unplaced letter waypoint");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Action 7 names an animation", 6), "action unknown animation");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Action 8 names a sound", 7), "action unknown named sound");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Action 9 names a speech", 8), "action unknown named speech");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Action 10 names a music", 9), "action unknown named theme");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Action 11 names a text", 10), "action unknown text");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Action 11 names a color", 10), "action unknown color");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Action 12 is not recognized", 11), "unknown action id");
	Check(Has_Finding(res, true, Kind::TAG, "01000050", "trigger that does not exist"), "tag missing trigger");
	Check(Has_Finding(res, true, Kind::TAG, "01000051", "Has no trigger"), "tag empty trigger");
	Check(Has_Finding(res, true, Kind::TAG, "NoCellTag", "map cell"), "celltag missing tag");
	Check(Has_Finding(res, true, Kind::HOUSE, "BadObjHouse", "house that does not exist"), "object missing house");
	Check(Has_Finding(res, true, Kind::HOUSE, "BadObjHouse", "vehicle that does not exist"), "object unknown type");
	Check(Has_Finding(res, true, Kind::TAG, "NoObjTag", "map object"), "object missing tag");

	// Empty lists must skip all list-dependent checks.
	EmptyLists const empty_lists;
	auto const res_empty = Run_Check(ini, empty_lists);
	Check(!Has_Finding(res_empty, true, Kind::TASKFORCE, "01000010", "names a unit"), "empty lists skip taskforce unit check");
	Check(!Has_Finding(res_empty, true, Kind::AI_TRIGGER, "01000040", "unit or building that does not exist"), "empty lists skip ai object check");
	Check(!Has_Finding(res_empty, true, Kind::HOUSE, "GDI", "base node"), "empty lists skip base node check");
	Check(!Has_Finding(res_empty, true, Kind::TRIGGER, "01000001", "Event 4 names a building"), "empty lists skip event building check");
	Check(!Has_Finding(res_empty, true, Kind::TRIGGER, "01000001", "Action 7 names an animation"), "empty lists skip action anim check");
	Check(!Has_Finding(res_empty, true, Kind::TRIGGER, "01000001", "Action 11 names a text"), "empty lists skip action text check");
	Check(!Has_Finding(res_empty, true, Kind::HOUSE, "BadObjHouse", "vehicle that does not exist"), "empty lists skip object type check");
}


void Limits_Loops_Jumps_Max0_Wp100_Duplicates()
{
	FakeLists const lists = Make_Lists();

	// Build 33 events, 7 task force members, 51 script steps.
	std::string ev33 = "33";
	for (int i = 0; i < 33; ++i) ev33 += ",13,0,5";

	std::string tf7 = "[01000010]\r\nName=Seven Members\r\n";
	for (int i = 0; i < 7; ++i) tf7 += std::to_string(i) + "=1,E1\r\n";

	std::string sc51 = "[01000020]\r\nName=Long Script\r\n";
	for (int i = 0; i < 51; ++i) sc51 += std::to_string(i) + "=5,1\r\n";

	std::string const name49(49, 'A');
	std::string const name40(40, 'V');
	std::string const id25(25, 'X');
	std::string const id24(24, 'Y');

	std::string const ini =
		"[Basic]\r\nNewINIFormat=4\r\n"
		"[Houses]\r\n0=GDI\r\n1=gdi\r\n"
		"[Waypoints]\r\n0=10010\r\n100=20020\r\n"
		"[VariableNames]\r\n"
		"0=" + name40 + ",0\r\n"
		"500=TooHigh,0\r\n"
		"[TaskForces]\r\n0=01000010\r\n1=" + id24 + "\r\n2=01000010\r\n"
		+ tf7 +
		"[" + id24 + "]\r\nName=" + name49 + "\r\n0=1,E1\r\n"
		"[ScriptTypes]\r\n0=01000020\r\n1=01000021\r\n2=01000030\r\n"
		+ sc51 +
		"[01000021]\r\nName=Bad Jumps\r\n0=6,0\r\n1=6,3\r\n"
		"[01000030]\r\nName=Collide\r\n0=5,1\r\n"
		"[TeamTypes]\r\n0=01000030\r\n1=01000031\r\n"
		"[01000031]\r\nName=ZeroMax\r\nHouse=GDI\r\nTaskForce=01000010\r\nScript=01000021\r\nWaypoint=CW\r\nMax=0\r\n"
		"[AITriggerTypes]\r\n"
		"01000040=ZeroMaxAI,01000031,GDI,1,-1,<none>,0000000000000000000000000000000000000000000000000000000000000000,50,10,100,1,0,1,0,<none>,1,1,1\r\n"
		"[Triggers]\r\n"
		"01000001=GDI,01000001,SelfLink,0,1,1,1,0\r\n"
		"01000002=GDI,01000003,LoopA,0,1,1,1,0\r\n"
		"01000003=GDI,01000002,LoopB,0,1,1,1,0\r\n"
		"01000004=GDI,<none>,SelfEnable,1,1,1,1,0\r\n"
		"01000005=GDI,<none>,NoEventsNoActions,0,1,1,1,0\r\n"
		"01000006=GDI,<none>,ManyEvents,0,1,1,1,0\r\n"
		"01000006=GDI,<none>,RawDup,0,1,1,1,0\r\n"
		"0100abcd=GDI,<none>,Case1,0,1,1,1,0\r\n"
		"0100ABCD=GDI,<none>,Case2,0,1,1,1,0\r\n"
		+ id25 + "=GDI,<none>," + name49 + ",0,1,1,1,0\r\n"
		"[Events]\r\n"
		"01000001=1,34,0,100\r\n"
		"01000002=1,13,0,5\r\n"
		"01000003=1,13,0,5\r\n"
		"01000004=1,13,0,5\r\n"
		"01000005=0\r\n"
		"01000006=" + ev33 + "\r\n"
		"0100abcd=1,13,0,5\r\n"
		"0100ABCD=1,13,0,5\r\n"
		+ id25 + "=1,13,0,5\r\n"
		"[Actions]\r\n"
		"01000001=2,17,0,100,0,0,0,0,A,48,0,0,0,0,0,0,CW\r\n"
		"01000002=1,16,0,0,0,0,0,0,A\r\n"
		"01000003=1,16,0,0,0,0,0,0,A\r\n"
		"01000004=1,53,2,01000004,0,0,0,0,A\r\n"
		"01000005=0\r\n"
		"01000006=1,16,0,0,0,0,0,0,A\r\n"
		"0100abcd=1,16,0,0,0,0,0,0,A\r\n"
		"0100ABCD=1,16,0,0,0,0,0,0,A\r\n"
		+ id25 + "=1,16,0,0,0,0,0,0,A\r\n";

	auto const res = Run_Check(ini, lists);
	Check(Has_Finding(res, true, Kind::WAYPOINT, "100", "reserved"), "waypoint 100 placed");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Event 1 uses waypoint 100", 0), "event uses waypoint 100");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Action 1 uses waypoint 100", 0), "numeric action uses waypoint 100");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Action 2 uses waypoint 100", 1), "letter action uses waypoint 100");
	Check(Has_Finding(res, true, Kind::TEAM, "01000031", "Uses waypoint 100"), "team uses waypoint 100");
	Check(Has_Finding(res, true, Kind::TEAM, "01000031", "Maximum active is 0"), "AI trigger team Max=0");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000001", "Links to itself"), "self-linked trigger");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000002", "form a loop"), "linked cycle A");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000003", "form a loop"), "linked cycle B");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000004", "only switches itself on", 0), "self-enabling trigger serious");
	Check(!Has_Finding(res, false, Kind::TRIGGER, "01000004", "never switches it on"), "self-enabling not double-reported as hint");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000005", "Has no events"), "trigger without events");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000005", "Has no actions"), "trigger without actions");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000006", "more than 32 events"), "trigger > 32 events");
	Check(Has_Finding(res, true, Kind::TRIGGER, "01000006", "more than once"), "raw duplicate key");
	Check(Has_Finding(res, true, Kind::TRIGGER, "0100ABCD", "Shares an ID"), "case-only duplicate trigger id");
	Check(Has_Finding(res, true, Kind::HOUSE, "gdi", "Shares an ID"), "duplicate house");
	Check(Has_Finding(res, true, Kind::TASKFORCE, "01000010", "Shares an ID"), "duplicate taskforce in list");
	Check(Has_Finding(res, true, Kind::TEAM, "01000030", "another kind of item")
		|| Has_Finding(res, true, Kind::SCRIPT, "01000030", "another kind of item"), "cross-section id collision");
	Check(Has_Finding(res, true, Kind::TASKFORCE, "01000010", "more than 6 members"), "taskforce > 6 members");
	Check(Has_Finding(res, true, Kind::TASKFORCE, id24, "ID is too long"), "taskforce id > 23");
	Check(Has_Finding(res, true, Kind::TASKFORCE, id24, "Name is too long"), "taskforce name > 48");
	Check(Has_Finding(res, true, Kind::SCRIPT, "01000020", "more than 50 lines"), "script > 50 lines");
	Check(Has_Finding(res, true, Kind::SCRIPT, "01000021", "Line 1 jumps to a line that does not exist", 0), "script jump to 0");
	Check(Has_Finding(res, true, Kind::SCRIPT, "01000021", "Line 2 jumps to a line that does not exist", 1), "script jump past end");
	Check(Has_Finding(res, true, Kind::TRIGGER, id25, "ID is too long"), "trigger id > 24");
	Check(Has_Finding(res, true, Kind::TRIGGER, id25, "Name is too long"), "trigger name > 48");
	Check(Has_Finding(res, true, Kind::VARIABLE, "0", "Name is too long"), "variable name >= 40");
	Check(Has_Finding(res, true, Kind::VARIABLE, "500", "out of range"), "variable index >= 500");
}


void Hints_All_Rules()
{
	FakeLists const lists = Make_Lists();
	std::string const ini =
		"[Basic]\r\nNewINIFormat=4\r\n"
		"[Houses]\r\n0=GDI\r\n"
		"[VariableNames]\r\n0=UnusedVar,0\r\n"
		"[TaskForces]\r\n0=01000010\r\n1=09000002-G\r\n"
		"[01000010]\r\nName=Unused TF\r\n0=1,E1\r\n"
		"[09000002-G]\r\nName=Global Override TF\r\n0=1,E1\r\n"
		"[ScriptTypes]\r\n0=01000020\r\n1=09000001-G\r\n"
		"[01000020]\r\nName=Unused Script\r\n0=5,1\r\n"
		"[09000001-G]\r\nName=Global Override Script\r\n0=5,1\r\n"
		"[TeamTypes]\r\n0=01000030\r\n1=09000000-G\r\n"
		"[01000030]\r\nName=Unused Team\r\nHouse=GDI\r\nTaskForce=09000002-G\r\nScript=09000001-G\r\nMax=1\r\n"
		"[09000000-G]\r\nName=Global Override Team\r\nHouse=GDI\r\nTaskForce=09000002-G\r\nScript=09000001-G\r\nMax=1\r\n"
		"[AITriggerTypes]\r\n"
		"01000040=NoDiffAI,09000000-G,GDI,1,-1,<none>,0000000000000000000000000000000000000000000000000000000000000000,50,10,100,1,0,1,0,<none>,0,0,0\r\n"
		"[Triggers]\r\n"
		"01000001=GDI,<none>,DisabledUnused,1,1,1,1,0\r\n"
		"01000002=GDI,<none>,NeedCell,0,1,1,1,0\r\n"
		"01000003=GDI,<none>,NeedObj,0,1,1,1,0\r\n"
		"01000004=GDI,<none>,NeedEither,0,1,1,1,0\r\n"
		"01000005=GDI,<none>,AttachedViaLinkHead,0,1,1,1,0\r\n"
		"01000006=GDI,01000005,LinkTailNotUnattached,0,1,1,1,0\r\n"
		"01000007=GDI,<none>,NoDiff,0,0,0,0,0\r\n"
		"01000008=GDI,01000009,EasyOnly,0,1,0,0,0\r\n"
		"01000009=GDI,<none>,HardOnly,0,0,0,1,0\r\n"
		"0100000A=GDI,<none>,DeadEvAct,0,1,1,1,0\r\n"
		"[Events]\r\n"
		"01000001=1,13,0,5\r\n"
		"01000002=1,31,0,0\r\n"
		"01000003=1,7,0,0\r\n"
		"01000004=1,1,0,-1\r\n"
		"01000005=1,31,0,0\r\n"
		"01000006=1,13,0,5\r\n"
		"01000007=1,13,0,5\r\n"
		"01000008=1,13,0,5\r\n"
		"01000009=1,13,0,5\r\n"
		"0100000A=2,0,0,0,2,0,0\r\n"
		"[Actions]\r\n"
		"01000001=1,16,0,0,0,0,0,0,A\r\n"
		"01000002=1,16,0,0,0,0,0,0,A\r\n"
		"01000003=1,16,0,0,0,0,0,0,A\r\n"
		"01000004=1,16,0,0,0,0,0,0,A\r\n"
		"01000005=1,16,0,0,0,0,0,0,A\r\n"
		"01000006=1,16,0,0,0,0,0,0,A\r\n"
		"01000007=1,16,0,0,0,0,0,0,A\r\n"
		"01000008=1,53,2,01000009,0,0,0,0,A\r\n"
		"01000009=1,16,0,0,0,0,0,0,A\r\n"
		"0100000A=2,0,0,0,0,0,0,0,A,39,0,0,0,0,0,0,A\r\n"
		"[Tags]\r\n"
		"01000050=0,ObjTagOnCellOnly,01000002\r\n"
		"01000051=0,CellTagOnObjOnly,01000003\r\n"
		"01000052=0,LinkedCellTag,01000006\r\n"
		"[CellTags]\r\n"
		"10010=01000051\r\n"
		"10011=01000052\r\n"
		"[Units]\r\n"
		"0=GDI,MMCH,256,10,10,0,Guard,01000050,0,-1,0,-1,1,1\r\n";

	auto const res = Run_Check(ini, lists);
	Check(Has_Finding(res, false, Kind::TRIGGER, "01000001", "nothing ever switches it on"), "disabled never enabled hint");
	Check(Has_Finding(res, false, Kind::TRIGGER, "01000002", "needs a cell", 0), "cell-only event not satisfied by object");
	Check(Has_Finding(res, false, Kind::TRIGGER, "01000003", "needs an object", 0), "object-only event not satisfied by cell");
	Check(Has_Finding(res, false, Kind::TRIGGER, "01000004", "needs a cell or object", 0), "cell-or-object event unattached");
	Check(!Has_Finding(res, false, Kind::TRIGGER, "01000005", "needs a cell"), "cell attachment propagates via linked trigger");
	Check(Has_Finding(res, false, Kind::TRIGGER, "01000007", "Not enabled on any difficulty"), "trigger with no difficulty");
	Check(Has_Finding(res, false, Kind::AI_TRIGGER, "01000040", "Not enabled on any difficulty"), "AI trigger with no difficulty");
	Check(Has_Finding(res, false, Kind::TRIGGER, "01000008", "Linked trigger is never enabled on the same difficulty"), "linked difficulty mismatch");
	Check(Has_Finding(res, false, Kind::TRIGGER, "01000008", "Action 1 targets a trigger that is never enabled on the same difficulty", 0), "action difficulty mismatch");
	Check(Has_Finding(res, false, Kind::TRIGGER, "0100000A", "Event 1 does nothing", 0), "dead event 0");
	Check(Has_Finding(res, false, Kind::TRIGGER, "0100000A", "Event 2 does nothing", 1), "dead event 2");
	Check(Has_Finding(res, false, Kind::TRIGGER, "0100000A", "Action 1 does nothing", 0), "dead action 0");
	Check(Has_Finding(res, false, Kind::TRIGGER, "0100000A", "Action 2 does nothing", 1), "dead action 39");
	Check(Has_Finding(res, false, Kind::TEAM, "01000030", "Nobody uses this team"), "unused local team");
	Check(Has_Finding(res, false, Kind::TASKFORCE, "01000010", "Nobody uses this task force"), "unused local task force");
	Check(Has_Finding(res, false, Kind::SCRIPT, "01000020", "Nobody uses this script"), "unused local script");
	Check(Has_Finding(res, false, Kind::VARIABLE, "0", "Nobody uses this variable"), "unused local variable");
	Check(!Has_Finding(res, false, Kind::TEAM, "09000000-G", "Nobody uses"), "global override team not flagged unused");
	Check(!Has_Finding(res, false, Kind::TASKFORCE, "09000002-G", "Nobody uses"), "global override task force not flagged unused");
	Check(!Has_Finding(res, false, Kind::SCRIPT, "09000001-G", "Nobody uses"), "global override script not flagged unused");
}


void Append_Unique_List(MapText::Document const & doc, char const * section, std::vector<std::string> & out, std::unordered_set<std::string> & seen)
{
	for (MapText::Entry const & e : doc.Entries(section)) {
		std::string const low = Lower_Ascii(e.Value);
		if (!low.empty() && seen.insert(low).second) out.push_back(e.Value);
	}
}


void Append_Unique_Keys(MapText::Document const & doc, char const * section, std::vector<std::string> & out, std::unordered_set<std::string> & seen)
{
	for (MapText::Entry const & e : doc.Entries(section)) {
		std::string const low = Lower_Ascii(e.Key);
		if (!low.empty() && seen.insert(low).second) out.push_back(e.Key);
	}
}


void Fill_Items_From_List(std::vector<std::string> const & ids, std::vector<Item> & out)
{
	out.clear();
	out.reserve(ids.size());
	for (std::size_t i = 0; i < ids.size(); ++i) {
		out.push_back(Item{static_cast<int>(i), ids[i], ids[i]});
	}
}


void Collect_Weapons_From_Doc(MapText::Document const & doc, std::vector<std::string> & out, std::unordered_set<std::string> & seen)
{
	static char const * const keys[] = {"Primary", "Secondary", "Elite", "Weapon", "DeathWeapon", "Weapon1", "Weapon2"};
	for (std::string const & sec : doc.Sections()) {
		for (char const * k : keys) {
			if (auto const v = doc.Get(sec, k)) {
				std::string const low = Lower_Ascii(*v);
				if (!low.empty() && low != "none" && low != "<none>" && seen.insert(low).second) {
					out.push_back(*v);
				}
			}
		}
	}
}


struct RulesBundle {
	Base GlobalBase;
	FakeLists GlobalLists;
	bool Loaded = false;
};


RulesBundle Load_Rules_Bundle(std::filesystem::path const & dir, bool firestorm)
{
	RulesBundle b;
	std::string const rules_txt = Read_File(dir / "rules.ini");
	std::string const ai_txt = Read_File(dir / "AI.INI");
	if (rules_txt.empty() || ai_txt.empty()) return b;

	MapText::Document rules(rules_txt);
	MapText::Document ai(ai_txt);
	std::string const fs_txt = firestorm ? Read_File(dir / "firestrm.ini") : std::string{};
	std::string const aifs_txt = firestorm ? Read_File(dir / "AIFS.INI") : std::string{};
	MapText::Document fs(fs_txt);
	MapText::Document aifs(aifs_txt);

	auto load_vec = [&](char const * sec) {
		std::vector<std::string> v;
		std::unordered_set<std::string> seen;
		Append_Unique_List(rules, sec, v, seen);
		if (firestorm) Append_Unique_List(fs, sec, v, seen);
		return v;
	};

	b.GlobalBase.Houses = load_vec("Houses");

	std::unordered_set<std::string> after_set;
	for (MapText::Entry const & e : ai.Entries("TeamTypesAfterMap")) after_set.insert(Lower_Ascii(e.Key));
	if (firestorm) {
		for (MapText::Entry const & e : aifs.Entries("TeamTypesAfterMap")) after_set.insert(Lower_Ascii(e.Key));
	}
	std::unordered_set<std::string> seen_tm;
	for (MapText::Entry const & e : ai.Entries("TeamTypes")) {
		std::string const low = Lower_Ascii(e.Value);
		if (!low.empty() && !after_set.contains(low) && seen_tm.insert(low).second) b.GlobalBase.Teams.push_back(e.Value);
	}
	if (firestorm) {
		for (MapText::Entry const & e : aifs.Entries("TeamTypes")) {
			std::string const low = Lower_Ascii(e.Value);
			if (!low.empty() && !after_set.contains(low) && seen_tm.insert(low).second) b.GlobalBase.Teams.push_back(e.Value);
		}
	}
	for (MapText::Entry const & e : ai.Entries("TeamTypesAfterMap")) b.GlobalBase.TeamsAfterMap.push_back(e.Key);
	if (firestorm) {
		for (MapText::Entry const & e : aifs.Entries("TeamTypesAfterMap")) b.GlobalBase.TeamsAfterMap.push_back(e.Key);
	}

	{
		std::unordered_set<std::string> seen;
		Append_Unique_List(ai, "ScriptTypes", b.GlobalBase.Scripts, seen);
		if (firestorm) Append_Unique_List(aifs, "ScriptTypes", b.GlobalBase.Scripts, seen);
	}
	{
		std::unordered_set<std::string> seen;
		Append_Unique_List(ai, "TaskForces", b.GlobalBase.TaskForces, seen);
		if (firestorm) Append_Unique_List(aifs, "TaskForces", b.GlobalBase.TaskForces, seen);
	}
	{
		std::unordered_set<std::string> seen;
		Append_Unique_Keys(ai, "AITriggerTypes", b.GlobalBase.AITriggers, seen);
		if (firestorm) Append_Unique_Keys(aifs, "AITriggerTypes", b.GlobalBase.AITriggers, seen);
	}

	Fill_Items_From_List(load_vec("BuildingTypes"), b.GlobalLists.Data[Value::BUILDING]);
	Fill_Items_From_List(load_vec("VehicleTypes"), b.GlobalLists.Data[Value::UNIT]);
	Fill_Items_From_List(load_vec("InfantryTypes"), b.GlobalLists.Data[Value::INFANTRY]);
	Fill_Items_From_List(load_vec("AircraftTypes"), b.GlobalLists.Data[Value::AIRCRAFT]);
	Fill_Items_From_List(load_vec("SuperWeaponTypes"), b.GlobalLists.Data[Value::SUPERWEAPON]);
	Fill_Items_From_List(load_vec("Animations"), b.GlobalLists.Data[Value::ANIMATION]);
	Fill_Items_From_List(load_vec("VoxelAnims"), b.GlobalLists.Data[Value::VOXEL_ANIMATION]);
	Fill_Items_From_List(load_vec("ParticleSystems"), b.GlobalLists.Data[Value::PARTICLE]);

	{
		std::vector<std::string> cols;
		std::unordered_set<std::string> seen;
		Append_Unique_Keys(rules, "Colors", cols, seen);
		if (firestorm) Append_Unique_Keys(fs, "Colors", cols, seen);
		Fill_Items_From_List(cols, b.GlobalLists.Data[Value::COLOUR]);
	}
	{
		std::vector<std::string> weps;
		std::unordered_set<std::string> seen;
		Collect_Weapons_From_Doc(rules, weps, seen);
		if (firestorm) Collect_Weapons_From_Doc(fs, weps, seen);
		Fill_Items_From_List(weps, b.GlobalLists.Data[Value::WEAPON]);
	}

	// Fill generous numeric ranges for audio/movie tables (exact counts depend on sound/art/theme INIs).
	auto fill_range = [&](Value kind, int count) {
		auto & vec = b.GlobalLists.Data[kind];
		vec.reserve(static_cast<std::size_t>(count));
		for (int i = 0; i < count; ++i) vec.push_back(Item{i, std::to_string(i), ""});
	};
	fill_range(Value::SPEECH, 600);
	fill_range(Value::SOUND, 600);
	fill_range(Value::THEME, 100);
	fill_range(Value::MOVIE, 100);

	b.Loaded = true;
	return b;
}


void Augment_Lists_For_Map(MapText::Document const & doc, FakeLists & lists)
{
	auto add_sec = [&](char const * sec, Value kind) {
		auto & vec = lists.Data[kind];
		std::unordered_set<std::string> seen;
		for (Item const & it : vec) seen.insert(Lower_Ascii(it.Id));
		for (MapText::Entry const & e : doc.Entries(sec)) {
			std::string const low = Lower_Ascii(e.Value);
			if (!low.empty() && seen.insert(low).second) {
				vec.push_back(Item{static_cast<int>(vec.size()), e.Value, e.Value});
			}
		}
	};
	add_sec("BuildingTypes", Value::BUILDING);
	add_sec("VehicleTypes", Value::UNIT);
	add_sec("InfantryTypes", Value::INFANTRY);
	add_sec("AircraftTypes", Value::AIRCRAFT);
	add_sec("SuperWeaponTypes", Value::SUPERWEAPON);
	add_sec("Animations", Value::ANIMATION);
	add_sec("VoxelAnims", Value::VOXEL_ANIMATION);
	add_sec("ParticleSystems", Value::PARTICLE);
	{
		auto & vec = lists.Data[Value::COLOUR];
		std::unordered_set<std::string> seen;
		for (Item const & it : vec) seen.insert(Lower_Ascii(it.Id));
		for (MapText::Entry const & e : doc.Entries("Colors")) {
			std::string const low = Lower_Ascii(e.Key);
			if (!low.empty() && seen.insert(low).second) {
				vec.push_back(Item{static_cast<int>(vec.size()), e.Key, e.Key});
			}
		}
	}
	{
		std::vector<std::string> weps;
		std::unordered_set<std::string> seen;
		for (Item const & it : lists.Data[Value::WEAPON]) {
			weps.push_back(it.Id);
			seen.insert(Lower_Ascii(it.Id));
		}
		Collect_Weapons_From_Doc(doc, weps, seen);
		Fill_Items_From_List(weps, lists.Data[Value::WEAPON]);
	}
}


std::string Normalize_Finding_Class(Finding const & f)
{
	std::string out = f.Serious ? "SERIOUS " : "HINT    ";
	switch (f.Kind) {
	case Kind::TRIGGER: out += "[Trigger] "; break;
	case Kind::TAG: out += "[Tag] "; break;
	case Kind::TEAM: out += "[Team] "; break;
	case Kind::TASKFORCE: out += "[TaskForce] "; break;
	case Kind::SCRIPT: out += "[Script] "; break;
	case Kind::AI_TRIGGER: out += "[AITrigger] "; break;
	case Kind::VARIABLE: out += "[Variable] "; break;
	case Kind::HOUSE: out += "[House] "; break;
	case Kind::WAYPOINT: out += "[Waypoint] "; break;
	}
	// Strip line/event/action/member numbers so identical rule classes group cleanly.
	std::string text = f.Text;
	for (char const * prefix : {"Event ", "Action ", "Line ", "Member "}) {
		std::string_view const p(prefix);
		if (text.starts_with(p)) {
			std::size_t pos = p.size();
			while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9') ++pos;
			text = std::string(p) + "N" + text.substr(pos);
			break;
		}
	}
	return out + text;
}


std::string Get_Env(char const * name)
{
#ifdef _MSC_VER
	char * buf = nullptr;
	std::size_t len = 0;
	if (_dupenv_s(&buf, &len, name) != 0 || !buf) return {};
	std::string out(buf);
	std::free(buf);
	return out;
#else
	char const * val = std::getenv(name);
	return val ? std::string(val) : std::string{};
#endif
}


void Ordering_And_Speed_Synthetic()
{
	FakeLists const lists = Make_Lists();
	// Verify serious-first then file order across sections.
	std::string const order_ini =
		"[Basic]\r\nNewINIFormat=4\r\n"
		"[VariableNames]\r\n0=UnusedFirst,0\r\n"
		"[Waypoints]\r\n100=10010\r\n"
		"[Triggers]\r\n"
		"01000001=GDI,<none>,FirstTrig,0,1,1,1,0\r\n"
		"01000002=GDI,<none>,SecondTrig,1,1,1,1,0\r\n"
		"[Events]\r\n"
		"01000001=0\r\n"
		"01000002=1,13,0,5\r\n"
		"[Actions]\r\n"
		"01000001=1,16,0,0,0,0,0,0,A\r\n"
		"01000002=0\r\n";

	auto const res = Run_Check(order_ini, lists);
	Check(res.size() == 5, "ordering test finding count");
	if (res.size() == 5) {
		// Serious in file order: Waypoint 100 -> Trigger 1 (no events) -> Trigger 2 (no actions).
		Check(res[0].Serious && res[0].Kind == Kind::WAYPOINT && res[0].Id == "100", "order 0: serious waypoint first");
		Check(res[1].Serious && res[1].Kind == Kind::TRIGGER && res[1].Id == "01000001", "order 1: serious trigger 1");
		Check(res[2].Serious && res[2].Kind == Kind::TRIGGER && res[2].Id == "01000002", "order 2: serious trigger 2");
		// Hints in file order: Variable 0 -> Trigger 2 (disabled never enabled).
		Check(!res[3].Serious && res[3].Kind == Kind::VARIABLE && res[3].Id == "0", "order 3: hint variable first");
		Check(!res[4].Serious && res[4].Kind == Kind::TRIGGER && res[4].Id == "01000002", "order 4: hint trigger 2");
	}

	// Synthetic 700-trigger stress test: must stay well under 20 ms.
	std::string big = "[Basic]\r\nNewINIFormat=4\r\n[Waypoints]\r\n0=10010\r\n[Triggers]\r\n";
	std::string evs = "[Events]\r\n";
	std::string acts = "[Actions]\r\n";
	std::string tags = "[Tags]\r\n";
	for (int i = 0; i < 700; ++i) {
		char tid[16], tagid[16];
		std::snprintf(tid, sizeof(tid), "0100%04X", i);
		std::snprintf(tagid, sizeof(tagid), "0200%04X", i);
		big += std::string(tid) + "=GDI,<none>,Wave " + std::to_string(i) + ",0,1,1,1,0\r\n";
		evs += std::string(tid) + "=1,13,0,10\r\n";
		acts += std::string(tid) + "=2,17,0,0,0,0,0,0,A,16,0,0,0,0,0,0,A\r\n";
		tags += std::string(tagid) + "=0,Tag " + std::to_string(i) + "," + tid + "\r\n";
	}
	big += evs + acts + tags;
	MapText::Document doc(big);
	Base const base = Make_Base();
	MapLogic::Map const map(doc, base);
	auto const t0 = std::chrono::steady_clock::now();
	auto const big_res = MapCheck::Check(map, lists);
	auto const t1 = std::chrono::steady_clock::now();
	double const ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
	Check(big_res.empty(), "700-trigger clean map has 0 findings");
#if defined(NDEBUG)
	bool in_ci = false;
#ifdef _MSC_VER
	char * ci_buf = nullptr;
	std::size_t ci_len = 0;
	if (_dupenv_s(&ci_buf, &ci_len, "CI") == 0 && ci_buf != nullptr) {
		in_ci = (ci_buf[0] != '\0');
		std::free(ci_buf);
	}
#else
	if (char const * env = std::getenv("CI")) in_ci = (env[0] != '\0');
#endif
	double const scale = in_ci ? 4.0 : 1.0;
	Check(ms < 20.0 * scale, "700-trigger map checks within budget");
#endif
	std::printf("Synthetic 700-trigger map: %.2f ms\n", ms);
}


void Corpus_Run()
{
	std::string const env = Get_Env("MAP_CORPUS");
	if (env.empty()) {
		std::printf("Corpus skipped: MAP_CORPUS not set.\n");
		return;
	}
	std::filesystem::path const root(env);
	std::error_code ec;
	if (!std::filesystem::exists(root, ec) || !std::filesystem::is_directory(root, ec)) {
		std::printf("Corpus skipped: folder not found (%s).\n", env.c_str());
		return;
	}

	std::vector<std::filesystem::path> maps;
	for (auto const & ent : std::filesystem::recursive_directory_iterator(root, ec)) {
		if (!ent.is_regular_file(ec)) continue;
		if (Lower_Ascii(ent.path().extension().string()) == ".map") maps.push_back(ent.path());
	}
	std::sort(maps.begin(), maps.end());
	if (maps.empty()) {
		std::printf("Corpus skipped: no .map files.\n");
		return;
	}

	RulesBundle ts_rules, fs_rules;
	if (std::string const rules_env = Get_Env("MAP_RULES"); !rules_env.empty()) {
		ts_rules = Load_Rules_Bundle(rules_env, false);
		fs_rules = Load_Rules_Bundle(rules_env, true);
	}
	EmptyLists const empty_lists;
	Base const ts_fallback_base = Make_Corpus_Base(false);
	Base const fs_fallback_base = Make_Corpus_Base(true);

	double max_ms = 0.0;
	double total_ms = 0.0;
	std::string slowest_map;
	std::size_t max_bytes = 0;
	std::string largest_map;
	double largest_ms = 0.0;

	std::map<std::string, int> counts;
	std::map<std::string, std::set<std::string>> map_counts;
	int total_serious = 0;
	int total_hints = 0;

	for (std::filesystem::path const & path : maps) {
		std::string const bytes = Read_File(path);
		MapText::Document doc(bytes);
		bool const use_fs = (doc.Get("Basic", "RequiredAddOn").value_or("0") != "0")
			|| (Lower_Ascii(path.parent_path().filename().string()) == "firestorm");

		Base const * base_ptr = use_fs ? &fs_fallback_base : &ts_fallback_base;
		FakeLists map_lists;
		MapValue::Lists const * lists_ptr = &empty_lists;
		if (ts_rules.Loaded) {
			RulesBundle const & bundle = use_fs ? fs_rules : ts_rules;
			base_ptr = &bundle.GlobalBase;
			map_lists = bundle.GlobalLists;
			Augment_Lists_For_Map(doc, map_lists);
			lists_ptr = &map_lists;
		}

		MapLogic::Map const map(doc, *base_ptr);
		auto const t0 = std::chrono::steady_clock::now();
		std::vector<Finding> const res = MapCheck::Check(map, *lists_ptr);
		auto const t1 = std::chrono::steady_clock::now();
		double const ms = std::chrono::duration<double, std::milli>(t1 - t0).count();

		total_ms += ms;
		if (ms > max_ms) {
			max_ms = ms;
			slowest_map = path.parent_path().filename().string() + "/" + path.filename().string();
		}
		if (bytes.size() > max_bytes) {
			max_bytes = bytes.size();
			largest_map = path.parent_path().filename().string() + "/" + path.filename().string();
			largest_ms = ms;
		}

		std::string const mlabel = path.parent_path().filename().string() + "/" + path.filename().string();
		Check_Invariants(res, mlabel.c_str());

		for (Finding const & f : res) {
			if (f.Serious) ++total_serious;
			else ++total_hints;
			std::string const cls = Normalize_Finding_Class(f);
			++counts[cls];
			map_counts[cls].insert(mlabel);
		}
	}

	Check(max_ms < 20.0, "every stock map checks in under 20 ms");
	std::printf("Corpus (%zu maps, rules=%s): total %.2f ms, slowest %s %.2f ms, largest %s (%zu B) %.2f ms\n",
		maps.size(), ts_rules.Loaded ? "loaded" : "built-in", total_ms,
		slowest_map.c_str(), max_ms, largest_map.c_str(), max_bytes, largest_ms);
	std::printf("Findings: %d serious, %d hints.\n", total_serious, total_hints);
	for (auto const & [cls, cnt] : counts) {
		std::printf("  %4d (%2zu maps)  %s\n", cnt, map_counts[cls].size(), cls.c_str());
	}
}

}


int main()
{
	Clean_Map_Has_No_Findings();
	Missing_References_Serious();
	Limits_Loops_Jumps_Max0_Wp100_Duplicates();
	Hints_All_Rules();
	Ordering_And_Speed_Synthetic();
	Corpus_Run();
	std::printf("MapCheck: %d checks passed, %d failed.\n", Passed, Failures);
	return Failures == 0 ? 0 : 1;
}
