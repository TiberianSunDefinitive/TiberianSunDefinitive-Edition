// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "mapcatalog.h"
#include "maplogic.h"
#include "maptext.h"
#include "mapvalue.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace {

using MapCatalog::Entry;
using MapCatalog::Field;
using MapCatalog::Param;
using MapCatalog::Value;
using MapValue::Choice;
using MapValue::Family;
using MapValue::Item;
using MapValue::Shown;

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
		auto it = Data.find(kind);
		return it != Data.end() ? it->second : Empty;
	}
};


FakeLists Make_Lists()
{
	FakeLists lists;
	lists.Data[Value::BUILDING] = {
		{0, "GAPOWR", "Power Plant"},
		{1, "NAPOWR", "Power Plant"},
		{2, "NAHAND", "Hand of Nod"},
		{3, "GAPILE", ""},
	};
	lists.Data[Value::UNIT] = {
		{0, "MMCH", "Titan"},
		{1, "HTNK", "Tick Tank"},
	};
	lists.Data[Value::INFANTRY] = {
		{0, "E1", "Light Infantry"},
	};
	lists.Data[Value::AIRCRAFT] = {
		{0, "ORCA", "Orca Fighter"},
	};
	lists.Data[Value::SUPERWEAPON] = {
		{0, "IonCannonSpecial", "Ion Cannon"},
	};
	lists.Data[Value::WEAPON] = {
		{25, "Vulcan", "Vulcan Cannon"},
	};
	lists.Data[Value::ANIMATION] = {
		{0, "EXPLOSML", "Small Explosion"},
		{1, "FIRE1", "Fire"},
	};
	lists.Data[Value::VOXEL_ANIMATION] = {
		{7, "METEOR01", "Large Meteor"},
	};
	lists.Data[Value::PARTICLE] = {
		{6, "GasCloudSys", "Tiberium Gas"},
	};
	lists.Data[Value::COLOUR] = {
		{0, "Gold", "Gold"},
		{1, "Red", "Red"},
		{2, "Blue", "Blue"},
	};
	lists.Data[Value::MOVIE] = {
		{12, "INTRO", "Intro Movie"},
	};
	lists.Data[Value::TEXT] = {
		{298, "298", "Destroy the Nod base before reinforcements arrive."},
		{300, "LONG_MSG", "This is a very long tutorial briefing message that should be truncated cleanly for single line list display."},
	};
	lists.Data[Value::SPEECH] = {
		{0, "EVA_MissionAccomplished", "Mission accomplished"},
		{491, "EVA_BridgeDestroyed", "Bridge destroyed"},
	};
	lists.Data[Value::SOUND] = {
		{10, "BOOM1", "Explosion"},
		{84, "SIREN1", "Base Alarm"},
	};
	lists.Data[Value::THEME] = {
		{16, "DUSK", "Dusk Hour"},
		{29, "VALVE", "Valve"},
	};
	lists.Data[Value::GLOBAL] = {
		{0, "0", "Mission started"},
		{8, "8", "Bridge intact"},
	};
	lists.Data[Value::TEAM] = {
		{0, "09000000-G", "Global Patrol"},
	};
	lists.Data[Value::SCRIPT] = {
		{0, "09000001-G", "Global Attack"},
	};
	lists.Data[Value::TASKFORCE] = {
		{0, "09000002-G", "Global Squad"},
	};
	return lists;
}


MapLogic::Base Make_Base()
{
	MapLogic::Base base;
	base.Houses = {"GDI", "Nod", "Neutral", "Special"};
	base.Teams = {"09000000-G"};
	base.Scripts = {"09000001-G"};
	base.TaskForces = {"09000002-G"};
	base.TeamsAfterMap = {"09000099-G"};
	return base;
}


std::string Sample_Map_Text()
{
	return
		"[Houses]\n"
		"0=GDI\n"
		"1=Nod\n"
		"2=CABAL\n"
		"\n"
		"[Triggers]\n"
		"01000000=GDI,<none>,Start Mission,0,1,1,1,0\n"
		"01000001=Nod,<none>,Send Wave,0,1,1,1,0\n"
		"\n"
		"[Tags]\n"
		"02000000=0,Start Tag,01000000\n"
		"\n"
		"[TeamTypes]\n"
		"0=03000000\n"
		"1=03000001\n"
		"2=03000002\n"
		"\n"
		"[03000000]\n"
		"Name=Convoy\n"
		"House=GDI\n"
		"\n"
		"[03000001]\n"
		"Name=Patrol\n"
		"House=Nod\n"
		"\n"
		"[03000002]\n"
		"Name=Patrol\n"
		"House=Nod\n"
		"\n"
		"[ScriptTypes]\n"
		"0=04000000\n"
		"\n"
		"[04000000]\n"
		"Name=Move In\n"
		"0=3,14\n"
		"\n"
		"[TaskForces]\n"
		"0=05000000\n"
		"\n"
		"[05000000]\n"
		"Name=Convoy Force\n"
		"0=2,MMCH\n"
		"\n"
		"[VariableNames]\n"
		"0=Bridge down,0\n"
		"3=Stage,0\n"
		"4=Stage,1\n"
		"\n"
		"[Waypoints]\n"
		"0=10010\n"
		"14=63050\n"
		"33=80040\n";
}


void Catalog_Tables()
{
	Check(MapCatalog::Events().size() == 81, "81 events in catalog");
	Check(MapCatalog::Actions().size() == 141, "141 actions in catalog");
	Check(MapCatalog::Script_Actions().size() == 53, "53 script actions in catalog");
	Check(MapCatalog::Event(-1) == nullptr && MapCatalog::Event(81) == nullptr, "out-of-range Event returns null");
	Check(MapCatalog::Action(-1) == nullptr && MapCatalog::Action(141) == nullptr, "out-of-range Action returns null");
	Check(MapCatalog::Action(140) != nullptr && MapCatalog::Action(140)->Id == 140, "Action 140 (Change house color) registered");
	Check(MapCatalog::Script_Action(-1) == nullptr && MapCatalog::Script_Action(53) == nullptr, "out-of-range Script_Action returns null");

	Check(MapCatalog::Event(0)->Dead && MapCatalog::Event(2)->Dead && MapCatalog::Event(3)->Dead && MapCatalog::Event(18)->Dead,
		"dead events flagged");
	Check(MapCatalog::Action(0)->Dead && MapCatalog::Action(39)->Dead, "dead actions flagged");
	Check(MapCatalog::Event(1)->Params[0].AnyHouse && MapCatalog::Event(1)->Params[0].AnyHuman, "Event 1 allows any house and human");
	Check(!MapCatalog::Event(44)->Params[0].AnyHouse && !MapCatalog::Event(44)->Params[0].AnyHuman, "Event 44 rejects -1/-4");

	auto has_field = [](std::span<Field const> fields, std::string_view key) -> Field const * {
		for (Field const & f : fields) {
			if (key == f.Key) return &f;
		}
		return nullptr;
	};
	Check(has_field(MapCatalog::Team_Fields(), "Name") == nullptr, "Team Name is not a field");
	Check(has_field(MapCatalog::House_Fields(), "Name") == nullptr, "House Name is not a field");
	Check(has_field(MapCatalog::House_Fields(), "NodeCount") == nullptr, "Base nodes are not house fields");
	Field const * recruitable = has_field(MapCatalog::Team_Fields(), "AreTeamMembersRecruitable");
	Check(recruitable && std::string_view(recruitable->Default) == "yes", "AreTeamMembersRecruitable defaults yes");
	Field const * loose = has_field(MapCatalog::Team_Fields(), "LooseRecruit");
	Check(loose && loose->Unused, "LooseRecruit marked unused");
	Field const * iq = has_field(MapCatalog::House_Fields(), "IQ");
	Check(iq && iq->Lowest == 0 && iq->Highest == 5, "House IQ bounds 0..5");
	Field const * edge = has_field(MapCatalog::House_Fields(), "Edge");
	Check(edge && edge->Kind == Value::CHOICE_NAME && edge->Choices.size() == 5, "House Edge choices");
	Field const * wall = has_field(MapCatalog::House_Fields(), "WallOwner");
	Check(wall && std::string_view(wall->Default) == "yes", "WallOwner defaults yes");

	Check(MapCatalog::AI_Conditions().size() == 6, "6 AI conditions");
	Check(MapCatalog::AI_Compares().size() == 6, "6 AI compares");
	Check(MapCatalog::AI_Sides().size() == 3, "3 AI sides");
	Check(MapCatalog::Repeats().size() == 3, "3 tag repeats");

	// Action 48 scroll speed includes Instant (-1) from tactical.cpp:4249.
	Entry const * center = MapCatalog::Action(48);
	Check(center && !center->Params.empty() && center->Params[0].Choices.size() == 6 && center->Params[0].Choices[0].Number == -1,
		"Center camera includes Instant (-1)");
}


void Waypoints()
{
	Check(MapValue::Waypoint_Letters(-1).empty(), "negative waypoint gives empty");
	Check(MapValue::Waypoint_Letters(32767).empty(), "out-of-range waypoint gives empty");
	Check(MapValue::Waypoint_Letters(0) == "A", "0 -> A");
	Check(MapValue::Waypoint_Letters(25) == "Z", "25 -> Z");
	Check(MapValue::Waypoint_Letters(26) == "AA", "26 -> AA");
	Check(MapValue::Waypoint_Letters(33) == "AH", "33 -> AH");
	Check(MapValue::Waypoint_Letters(701) == "ZZ", "701 -> ZZ");
	Check(MapValue::Waypoint_Letters(702) == "AAA", "702 -> AAA");
	Check(MapValue::Waypoint_Letters(32766) == "AVLG", "32766 -> AVLG");

	Check(MapValue::Waypoint_Number("") == -1, "empty letters -> -1");
	Check(MapValue::Waypoint_Number("0") == -1, "digit 0 -> -1");
	Check(MapValue::Waypoint_Number("a") == 0, "lowercase a -> 0");
	Check(MapValue::Waypoint_Number(" ah ") == 33, "trimmed lowercase ah -> 33");
	Check(MapValue::Waypoint_Number("AVLH") == -1, "AVLH out of range -> -1");

	bool all_ok = true;
	for (int n = 0; n < 32767; ++n) {
		if (MapValue::Waypoint_Number(MapValue::Waypoint_Letters(n)) != n) {
			all_ok = false;
			break;
		}
	}
	Check(all_ok, "all 32767 waypoints round-trip");
}


void Show_Values()
{
	MapText::Document doc(Sample_Map_Text());
	MapLogic::Base const base = Make_Base();
	MapLogic::Map const map(doc, base);
	FakeLists const lists = Make_Lists();

	// Units and numbers.
	Check(MapValue::Show(map, lists, Value::SECONDS, {}, "120") .Text == "120 seconds", "seconds unit");
	Check(MapValue::Show(map, lists, Value::SECONDS, {}, "1").Text == "1 second", "singular second");
	Check(MapValue::Show(map, lists, Value::CREDITS, {}, "2000").Text == "2,000 credits", "grouped credits");
	Check(MapValue::Show(map, lists, Value::CREDITS, {}, "-1500").Text == "-1,500 credits", "negative grouped credits");
	Check(MapValue::Show(map, lists, Value::FRAMES, {}, "120").Text == "8 seconds (120 frames)", "frames as seconds + count");
	Check(MapValue::Show(map, lists, Value::FRAMES, {}, "50").Text == "3.3 seconds (50 frames)", "fractional frames");
	Check(MapValue::Show(map, lists, Value::FLOAT_BITS, {}, "1036831948").Text == "0.1", "float bits 0.1");
	Check(MapValue::Show(map, lists, Value::FLOAT_BITS, {}, "1061997772").Text == "0.8", "float bits 0.8");
	Check(MapValue::Show(map, lists, Value::CELL, {}, "101063").Text == "Cell 63, 101", "packed cell");

	// Waypoints placed vs unplaced.
	Shown const wp_ok = MapValue::Show(map, lists, Value::WAYPOINT, {}, "14");
	Check(wp_ok.Text == "Waypoint 14" && !wp_ok.Missing, "placed waypoint");
	Shown const wp_miss = MapValue::Show(map, lists, Value::WAYPOINT_LETTER, {}, "X");
	Check(wp_miss.Text == "Waypoint 23" && wp_miss.Missing, "unplaced waypoint flagged missing");

	// Disambiguation: unique name vs duplicate name vs id-only.
	Check(MapValue::Show(map, lists, Value::BUILDING, {}, "2").Text == "Hand of Nod", "unique building shows name");
	Check(MapValue::Show(map, lists, Value::BUILDING, {}, "0").Text == "Power Plant (GAPOWR)", "duplicate building shows Name (ID)");
	Check(MapValue::Show(map, lists, Value::BUILDING, {}, "1").Text == "Power Plant (NAPOWR)", "second duplicate building shows Name (ID)");
	Check(MapValue::Show(map, lists, Value::BUILDING, {}, "3").Text == "GAPILE", "nameless building falls back to ID");

	// Teams: map unique, map duplicate, global, empty code=0, missing, script index.
	MapLogic::Step const team_act{{"7", "1", "03000000", "0", "0", "0", "0", "A"}};
	Check(MapValue::Show(map, lists, MapCatalog::Action(7)->Params[0], team_act).Text == "Convoy", "unique map team");
	MapLogic::Step const dup_team{{"7", "1", "03000001", "0", "0", "0", "0", "A"}};
	Check(MapValue::Show(map, lists, MapCatalog::Action(7)->Params[0], dup_team).Text == "Patrol (03000001)", "duplicate map team disambiguated");
	MapLogic::Step const empty_team{{"4", "0", "0", "0", "0", "0", "0", "A"}};
	Shown const et = MapValue::Show(map, lists, MapCatalog::Action(4)->Params[0], empty_team);
	Check(et.Text.empty() && !et.Missing, "code=0 empty team shows empty not missing");
	MapLogic::Step const glob_team{{"7", "1", "09000000-G", "0", "0", "0", "0", "A"}};
	Check(MapValue::Show(map, lists, MapCatalog::Action(7)->Params[0], glob_team).Text == "Global Patrol", "global team resolved");
	MapLogic::Step const script_team{{"18", "1"}};
	Check(MapValue::Show(map, lists, MapCatalog::Script_Action(18)->Params[0], script_team).Text == "Convoy", "script action 18 numeric team");

	// Houses: AnyHouse/AnyHuman enforced per param, spawn aliases, ActsLike.
	MapLogic::Step const ev1_any{{"1", "0", "-1"}};
	Shown const h_any = MapValue::Show(map, lists, MapCatalog::Event(1)->Params[0], ev1_any);
	Check(h_any.Text == "Any house" && !h_any.Missing, "Event 1 -1 is Any house");
	MapLogic::Step const ev1_hum{{"1", "0", "-4"}};
	Shown const h_hum = MapValue::Show(map, lists, MapCatalog::Event(1)->Params[0], ev1_hum);
	Check(h_hum.Text == "Any human player" && !h_hum.Missing, "Event 1 -4 is Any human player");
	MapLogic::Step const ev44_bad{{"44", "0", "-1"}};
	Check(MapValue::Show(map, lists, MapCatalog::Event(44)->Params[0], ev44_bad).Missing, "Event 44 -1 is missing");
	Check(MapValue::Show(map, lists, Value::HOUSE, {}, "50").Text == "Player at A", "spawn alias 50");
	Check(MapValue::Show(map, lists, Value::HOUSE, {}, "4476").Text == "Player at B", "spawn alias 4476");
	Field const * acts_like = nullptr;
	for (Field const & f : MapCatalog::House_Fields()) if (std::string_view(f.Key) == "ActsLike") acts_like = &f;
	Check(acts_like && MapValue::Show(map, lists, acts_like->Kind, acts_like->Choices, "-1").Text == "Own house", "ActsLike -1 is Own house");

	// Speech/sound/theme numeric and named.
	MapLogic::Step const sp_num{{"21", "0", "491", "0", "0", "0", "0", "A"}};
	Check(MapValue::Show(map, lists, MapCatalog::Action(21)->Params[0], sp_num).Text == "Bridge destroyed", "numeric speech");
	MapLogic::Step const sp_name{{"21", "5", "EVA_BridgeDestroyed", "0", "0", "0", "0", "A"}};
	Check(MapValue::Show(map, lists, MapCatalog::Action(21)->Params[0], sp_name).Text == "Bridge destroyed", "named speech");
	MapLogic::Step const snd_name{{"19", "6", "SIREN1", "0", "0", "0", "0", "A"}};
	Check(MapValue::Show(map, lists, MapCatalog::Action(19)->Params[0], snd_name).Text == "Base Alarm", "named sound");
	MapLogic::Step const thm_name{{"20", "7", "DUSK", "0", "0", "0", "0", "A"}};
	Check(MapValue::Show(map, lists, MapCatalog::Action(20)->Params[0], thm_name).Text == "Dusk Hour", "named theme");

	// Texts: lookup vs literal on 133 vs missing on 11.
	MapLogic::Step const txt_11{{"11", "0", "298", "0", "0", "0", "0", "A"}};
	Check(MapValue::Show(map, lists, MapCatalog::Action(11)->Params[0], txt_11).Text == "Destroy the Nod base before reinforcements arrive.",
		"Action 11 shows text words");
	MapLogic::Step const txt_11_miss{{"11", "0", "NO_SUCH_KEY", "0", "0", "0", "0", "A"}};
	Check(MapValue::Show(map, lists, MapCatalog::Action(11)->Params[0], txt_11_miss).Missing, "Action 11 flags unknown key");
	MapLogic::Step const txt_133_lit{{"133", "0", "Wave {{l_Stage}}", "0", "0", "0", "0", "A"}};
	Shown const s133 = MapValue::Show(map, lists, MapCatalog::Action(133)->Params[0], txt_133_lit);
	Check(s133.Text == "Wave {{l_Stage}}" && !s133.Missing, "Action 133 allows literal template");

	// Locals & globals: named, duplicate, unnamed 0..499, out-of-range.
	Check(MapValue::Show(map, lists, Value::LOCAL, {}, "0").Text == "Bridge down", "named local");
	Check(MapValue::Show(map, lists, Value::LOCAL, {}, "3").Text == "Stage (3)", "duplicate local disambiguated");
	Shown const loc_unnamed = MapValue::Show(map, lists, Value::LOCAL, {}, "12");
	Check(loc_unnamed.Text == "Variable 12" && !loc_unnamed.Missing, "unnamed local 12");
	Check(MapValue::Show(map, lists, Value::LOCAL, {}, "500").Missing, "local 500 out of range");
	Check(MapValue::Show(map, lists, Value::GLOBAL, {}, "8").Text == "Bridge intact", "named global");
	Check(MapValue::Show(map, lists, Value::GLOBAL, {}, "42").Text == "Variable 42", "unnamed global");

	// Packed script parameters.
	Check(MapValue::Show(map, lists, Value::BUILDING_PROPERTY, {}, std::to_string((2 << 16) | 2)).Text == "Hand of Nod (Nearest)",
		"packed building + property");
	Check(MapValue::Show(map, lists, Value::ANIMATION_LOOPS, {}, std::to_string((3 << 16) | 1)).Text == "Fire (3 loops)",
		"packed anim + loops");

	// Action 105 legacy code=1 leaves slot 7 as waypoint letter 'A' -> Bubble shows None.
	MapLogic::Step const talk_legacy{{"105", "1", "03000000", "0", "0", "0", "0", "A"}};
	Shown const tb = MapValue::Show(map, lists, MapCatalog::Action(105)->Params[1], talk_legacy);
	Check(tb.Text == "None" && !tb.Missing, "Action 105 code=1 treats slot 7 as None");
}


void Choices_Tests()
{
	MapText::Document doc(Sample_Map_Text());
	MapLogic::Base const base = Make_Base();
	MapLogic::Map const map(doc, base);
	FakeLists const lists = Make_Lists();

	// Plain numbers give empty choices.
	MapLogic::Step const delay{{"13", "0", "60"}};
	Check(MapValue::Choices(map, lists, MapCatalog::Event(13)->Params[0], delay).empty(), "seconds choices empty");

	// Dead step gives empty choices.
	MapLogic::Step const dead_ev{{"3", "0", "0"}};
	Check(MapValue::Choices(map, lists, MapCatalog::Event(3)->Params[0], dead_ev).empty(), "dead event choices empty");

	// Map items come before global items.
	MapLogic::Step const act7{{"7", "1", "09000000-G", "0", "0", "0", "0", "A"}};
	std::vector<Choice> const teams = MapValue::Choices(map, lists, MapCatalog::Action(7)->Params[0], act7);
	Check(teams.size() >= 5 && teams[0].Raw == "03000000" && teams[0].Name == "Convoy", "map team stands first");
	Check(teams[3].Raw == "09000000-G" && teams[3].Now, "global team after map teams and marked Now");

	// Missing value stands first with Now=true.
	MapLogic::Step const bad_trig{{"54", "2", "DEADBEEF", "0", "0", "0", "0", "A"}};
	std::vector<Choice> const trigs = MapValue::Choices(map, lists, MapCatalog::Action(54)->Params[0], bad_trig);
	Check(!trigs.empty() && trigs[0].Raw == "DEADBEEF" && trigs[0].Now, "missing trigger stands first");

	// Unnamed local variable appears as "Variable 12".
	MapLogic::Step const set_loc{{"56", "0", "12", "0", "0", "0", "0", "A"}};
	std::vector<Choice> const locs = MapValue::Choices(map, lists, MapCatalog::Action(56)->Params[0], set_loc);
	Check(!locs.empty() && locs[0].Raw == "12" && locs[0].Name == "Variable 12" && locs[0].Now, "unnamed local 12 offered and marked");

	// Speech/sound form preservation vs new named form.
	MapLogic::Step const stock_sp{{"21", "0", "491", "0", "0", "0", "0", "A"}};
	std::vector<Choice> const stock_choices = MapValue::Choices(map, lists, MapCatalog::Action(21)->Params[0], stock_sp);
	Check(stock_choices.size() == 2 && stock_choices[1].Raw == "491" && stock_choices[1].Now, "stock speech keeps numeric Raw");

	MapLogic::Step const new_sp = MapValue::Make(Family::ACTION, 21);
	std::vector<Choice> const new_choices = MapValue::Choices(map, lists, MapCatalog::Action(21)->Params[0], new_sp);
	Check(new_choices.size() == 2 && new_choices[1].Raw == "EVA_BridgeDestroyed", "new speech uses named Raw");

	// YESNO Raw differs between Param (0/1) and Field (no/yes), and empty Field marks Default.
	MapLogic::Step const auto_base{{"30", "0", "1", "0", "0", "0", "0", "A"}};
	std::vector<Choice> const yn_param = MapValue::Choices(map, lists, MapCatalog::Action(30)->Params[0], auto_base);
	Check(yn_param.size() == 2 && yn_param[0].Raw == "0" && yn_param[1].Raw == "1" && yn_param[1].Now, "YESNO param uses 0/1");

	Field const * recruitable = nullptr;
	for (Field const & f : MapCatalog::Team_Fields()) if (std::string_view(f.Key) == "AreTeamMembersRecruitable") recruitable = &f;
	std::vector<Choice> const yn_field = MapValue::Choices(map, lists, *recruitable, "");
	Check(yn_field.size() == 2 && yn_field[0].Raw == "no" && yn_field[1].Raw == "yes" && yn_field[1].Now,
		"YESNO field uses no/yes and marks default yes");

	// Action 105 (Talk bubble) team is optional: offers "None" and clears back to code=0, val=0.
	Entry const * talk105 = MapCatalog::Action(105);
	Check(talk105 && !talk105->Params.empty() && talk105->Params[0].Optional, "Action 105 Team param marked Optional");
	MapLogic::Step talk_set{{"105", "4", "03000000", "0", "0", "0", "0", "1"}};
	std::vector<Choice> const talk_ch = MapValue::Choices(map, lists, talk105->Params[0], talk_set);
	Check(!talk_ch.empty() && talk_ch[0].Raw.empty() && talk_ch[0].Name == "None" && !talk_ch[0].Now,
		"Action 105 offers None choice when a team is set");
	MapValue::Set(*talk105, talk105->Params[0], talk_set, talk_ch[0].Raw);
	Check(talk_set.Get(1) == "0" && talk_set.Get(2) == "0", "Action 105 picking None clears team to code=0 val=0");
	std::vector<Choice> const talk_cleared = MapValue::Choices(map, lists, talk105->Params[0], talk_set);
	Check(!talk_cleared.empty() && talk_cleared[0].Raw.empty() && talk_cleared[0].Now,
		"Action 105 marks None when cleared");
	// Legacy team index 0 with code=1 on Action 105 must not be omitted as default.
	MapLogic::Step const talk_zero{{"105", "1", "0", "0", "0", "0", "0", "A"}};
	Check(MapValue::Line(map, lists, Family::ACTION, talk_zero) == "Talk bubble: Global Patrol",
		"Action 105 team index 0 with code=1 still shown in Line");

	// Duplicate names disambiguated via O(N) count map in Choices.
	Check(teams.size() >= 3 && teams[0].Name == "Convoy" && teams[1].Name == "Patrol (03000001)" && teams[2].Name == "Patrol (03000002)",
		"Choices disambiguates duplicate team names");
	MapLogic::Step const bldg_ev{{"19", "0", "0"}};
	std::vector<Choice> const bldgs = MapValue::Choices(map, lists, MapCatalog::Event(19)->Params[0], bldg_ev);
	Check(bldgs.size() >= 3 && bldgs[0].Name == "Power Plant (GAPOWR)" && bldgs[1].Name == "Power Plant (NAPOWR)" && bldgs[2].Name == "Hand of Nod",
		"Choices disambiguates duplicate building names");
	MapLogic::Step const loc_ev{{"36", "0", "3"}};
	std::vector<Choice> const loc_ch = MapValue::Choices(map, lists, MapCatalog::Event(36)->Params[0], loc_ev);
	Check(loc_ch.size() >= 3 && loc_ch[0].Name == "Bridge down" && loc_ch[1].Name == "Stage (3)" && loc_ch[2].Name == "Stage (4)",
		"Choices disambiguates duplicate local variable names");
}


void Set_And_Make()
{
	// Mirrored waypoints: slot 2 -> slot 7 and slot 7 -> slot 2.
	MapLogic::Step rev = MapValue::Make(Family::ACTION, 17);
	MapValue::Set(*MapCatalog::Action(17), MapCatalog::Action(17)->Params[0], rev, "14");
	Check(rev.Slot == (std::vector<std::string>{"17", "0", "14", "0", "0", "0", "0", "O"}), "Action 17 mirrors slot 2 -> slot 7");

	MapLogic::Step dz = MapValue::Make(Family::ACTION, 8);
	MapValue::Set(*MapCatalog::Action(8), MapCatalog::Action(8)->Params[0], dz, "AH");
	Check(dz.Slot == (std::vector<std::string>{"8", "0", "33", "0", "0", "0", "0", "AH"}), "Action 8 mirrors slot 7 -> slot 2");

	// Non-mirrored 2-param waypoint action leaves slot 2 alone.
	MapLogic::Step reinf = MapValue::Make(Family::ACTION, 80);
	MapValue::Set(*MapCatalog::Action(80), MapCatalog::Action(80)->Params[0], reinf, "03000000");
	MapValue::Set(*MapCatalog::Action(80), MapCatalog::Action(80)->Params[1], reinf, "O");
	Check(reinf.Slot == (std::vector<std::string>{"80", "1", "03000000", "0", "0", "0", "0", "O"}), "Action 80 sets team and waypoint independently");

	// Clearing team/trigger sets code=0, val=0.
	MapValue::Set(*MapCatalog::Action(80), MapCatalog::Action(80)->Params[0], reinf, "");
	Check(reinf.Get(1) == "0" && reinf.Get(2) == "0", "clearing team writes code=0 val=0");

	// Speech/sound/theme keep numeric when numeric, use named code when named.
	MapLogic::Step sp = MapValue::Make(Family::ACTION, 21);
	MapValue::Set(*MapCatalog::Action(21), MapCatalog::Action(21)->Params[0], sp, "EVA_BridgeDestroyed");
	Check(sp.Slot == (std::vector<std::string>{"21", "5", "EVA_BridgeDestroyed", "0", "0", "0", "0", "A"}), "named speech sets code 5");
	MapValue::Set(*MapCatalog::Action(21), MapCatalog::Action(21)->Params[0], sp, "491");
	Check(sp.Slot == (std::vector<std::string>{"21", "0", "491", "0", "0", "0", "0", "A"}), "numeric speech sets code 0");

	// Action 105 upgrades code 1 -> 4 when bubble is set.
	MapLogic::Step talk{{"105", "1", "03000000", "0", "0", "0", "0", "A"}};
	MapValue::Set(*MapCatalog::Action(105), MapCatalog::Action(105)->Params[1], talk, "2");
	Check(talk.Slot == (std::vector<std::string>{"105", "4", "03000000", "0", "0", "0", "0", "2"}), "Action 105 upgrades code 1 -> 4");

	// Float bits and packed cell encoding.
	MapLogic::Step fade = MapValue::Make(Family::ACTION, 71);
	MapValue::Set(*MapCatalog::Action(71), MapCatalog::Action(71)->Params[0], fade, "0.5");
	Check(fade.Get(2) == "1056964608", "0.5 encodes to IEEE-754 bits");
	MapValue::Set(*MapCatalog::Action(71), MapCatalog::Action(71)->Params[0], fade, "1036831948");
	Check(fade.Get(2) == "1036831948", "raw float bits preserved verbatim");

	MapLogic::Step move_cell = MapValue::Make(Family::SCRIPT, 4);
	MapValue::Set(*MapCatalog::Script_Action(4), MapCatalog::Script_Action(4)->Params[0], move_cell, "63, 101");
	Check(move_cell.Slot == (std::vector<std::string>{"4", "101063"}), "Move to cell encodes x,y");

	// Make preserves compatible parameters across type switches.
	MapLogic::Step const create_team{{"4", "1", "03000000", "0", "0", "0", "0", "A"}};
	MapLogic::Step const to_reinf = MapValue::Make(Family::ACTION, 7, &create_team);
	Check(to_reinf.Slot == (std::vector<std::string>{"7", "1", "03000000", "0", "0", "0", "0", "A"}),
		"Create team -> Reinforcements keeps team");
	MapLogic::Step const to_flash = MapValue::Make(Family::ACTION, 101, &create_team);
	Check(to_flash.Slot == (std::vector<std::string>{"101", "4", "03000000", "0", "0", "0", "0", "60"}),
		"Create team -> Flash team keeps team with code 4");
	MapLogic::Step const rev_to_ion = MapValue::Make(Family::ACTION, 94, &rev);
	Check(rev_to_ion.Slot == (std::vector<std::string>{"94", "0", "14", "0", "0", "0", "0", "O"}),
		"Reveal around waypoint -> Ion cannon keeps waypoint and mirrors");
	MapLogic::Step const snd_num{{"19", "0", "84", "0", "0", "0", "0", "A"}};
	MapLogic::Step const snd_at = MapValue::Make(Family::ACTION, 99, &snd_num);
	Check(snd_at.Get(1) == "0" && snd_at.Get(2) == "84", "Play sound -> Play sound at waypoint keeps numeric form");

	MapLogic::Step const ev_any{{"1", "0", "-1"}};
	MapLogic::Step const ev_atk = MapValue::Make(Family::EVENT, 44, &ev_any);
	Check(ev_atk.Get(2) == "0", "Entered by (-1) -> Attacked by drops disallowed -1");

	MapLogic::Step const ev_cmp{{"56", "4", "8", "2", "5"}};
	MapLogic::Step const ev_lcmp = MapValue::Make(Family::EVENT, 68, &ev_cmp);
	Check(ev_lcmp.Slot == (std::vector<std::string>{"68", "4", "0", "2", "5"}),
		"Global compares -> Local compares keeps operator and number");
}


void Line_Tests()
{
	MapText::Document doc(Sample_Map_Text());
	MapLogic::Base const base = Make_Base();
	MapLogic::Map const map(doc, base);
	FakeLists const lists = Make_Lists();

	Check(MapValue::Line(map, lists, Family::ACTION, {{"7", "1", "03000000", "0", "0", "0", "0", "A"}}) == "Reinforcements: Convoy",
		"Line Reinforcements");
	Check(MapValue::Line(map, lists, Family::ACTION, {{"21", "0", "491", "0", "0", "0", "0", "A"}}) == "Play speech: Bridge destroyed",
		"Line Play speech");
	Check(MapValue::Line(map, lists, Family::EVENT, {{"13", "0", "120"}}) == "Elapsed time: 120 seconds",
		"Line Elapsed time");
	Check(MapValue::Line(map, lists, Family::ACTION, {{"56", "0", "0", "0", "0", "0", "0", "A"}}) == "Set local: Bridge down",
		"Line Set local");
	Check(MapValue::Line(map, lists, Family::ACTION, {{"16", "0", "0", "0", "0", "0", "0", "A"}}) == "Reveal entire map",
		"Line omits default optional param");
	Check(MapValue::Line(map, lists, Family::ACTION, {{"16", "0", "1", "0", "0", "0", "0", "A"}}) == "Reveal entire map: Reveal shroud only",
		"Line includes non-default optional param");
	Check(MapValue::Line(map, lists, Family::EVENT, {{"56", "4", "8", "2", "5"}}) == "Global compares to number: Bridge intact Equals 5",
		"Line 3-param infix");

	std::string const long_line = MapValue::Line(map, lists, Family::ACTION, {{"11", "0", "LONG_MSG", "0", "0", "0", "0", "A"}});
	Check(long_line.starts_with("Show text: ") && long_line.ends_with("...") && (long_line.size() - 11) <= 60,
		"Line cuts long text at ~60 letters");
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


bool Ends_With_Map(std::filesystem::path const & path)
{
	std::string ext = path.extension().string();
	for (char & ch : ext) if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
	return ext == ".map";
}


std::string Join_Slots(std::vector<std::string> const & slots)
{
	std::string out;
	for (std::size_t i = 0; i < slots.size(); ++i) {
		if (i > 0) out.push_back(',');
		out += slots[i];
	}
	return out;
}


void Corpus_RoundTrip()
{
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4996)
#endif
	char const * env = std::getenv("MAP_CORPUS");
#ifdef _MSC_VER
#pragma warning(pop)
#endif
	if (!env || env[0] == '\0') {
		std::printf("Corpus skipped: MAP_CORPUS is not set.\n");
		return;
	}
	std::filesystem::path const root(env);
	std::error_code ec;
	if (!std::filesystem::exists(root, ec) || !std::filesystem::is_directory(root, ec)) {
		std::printf("Corpus skipped: folder not found (%s).\n", env);
		return;
	}

	std::vector<std::filesystem::path> maps;
	for (auto const & ent : std::filesystem::recursive_directory_iterator(root, ec)) {
		if (ent.is_regular_file(ec) && Ends_With_Map(ent.path())) maps.push_back(ent.path());
	}
	std::sort(maps.begin(), maps.end());
	if (maps.empty()) {
		std::printf("Corpus skipped: no .map files.\n");
		return;
	}

	FakeLists const lists = Make_Lists();
	MapLogic::Base const base = Make_Base();

	int maps_ok = 0;
	int events_checked = 0;
	int actions_checked = 0;
	int scripts_checked = 0;
	int inplace_event_diffs = 0;
	int inplace_action_diffs = 0;
	std::map<std::string, int> fresh_diff_classes;

	for (std::filesystem::path const & path : maps) {
		MapText::Document doc(Read_File(path));
		MapLogic::Map const map(doc, base);
		++maps_ok;

		for (MapLogic::Row const & row : map.List(MapLogic::Kind::TRIGGER)) {
			auto const trig = map.Get_Trigger(row.Id);
			if (!trig) continue;

			for (MapLogic::Step const & ev : trig->Events) {
				++events_checked;
				Entry const * entry = MapCatalog::Event(ev.Id());
				Check(entry != nullptr, "corpus event exists in catalog");
				if (!entry) continue;

				MapLogic::Step copy = ev;
				MapLogic::Step by_choice = ev;
				MapLogic::Step fresh = MapValue::Make(Family::EVENT, ev.Id());
				for (Param const & p : entry->Params) {
					(void)MapValue::Show(map, lists, p, ev);
					std::string const raw = ev.Get(static_cast<std::size_t>(p.Slot));
					MapValue::Set(*entry, p, copy, raw);
					MapValue::Set(*entry, p, fresh, raw);
					std::vector<Choice> const ch = MapValue::Choices(map, lists, p, ev);
					for (Choice const & c : ch) {
						if (c.Now) {
							MapValue::Set(*entry, p, by_choice, c.Raw);
							break;
						}
					}
				}
				if (copy != ev || by_choice != ev) {
					++inplace_event_diffs;
					std::printf("EVENT INPLACE DIFF %s %s: %s -> copy:%s choice:%s\n",
						path.filename().string().c_str(), row.Id.c_str(),
						Join_Slots(ev.Slot).c_str(), Join_Slots(copy.Slot).c_str(), Join_Slots(by_choice.Slot).c_str());
				}
				if (fresh != ev) {
					std::string cls = "event_" + std::to_string(ev.Id());
					++fresh_diff_classes[cls];
				}
				std::string const line = MapValue::Line(map, lists, Family::EVENT, ev);
				if (line.empty()) Check(false, "corpus event Line non-empty");
			}

			for (MapLogic::Step const & act : trig->Actions) {
				++actions_checked;
				Entry const * entry = MapCatalog::Action(act.Id());
				Check(entry != nullptr, "corpus action exists in catalog");
				if (!entry) continue;

				MapLogic::Step copy = act;
				MapLogic::Step by_choice = act;
				MapLogic::Step fresh = MapValue::Make(Family::ACTION, act.Id());
				for (Param const & p : entry->Params) {
					(void)MapValue::Show(map, lists, p, act);
					std::string const raw = act.Get(static_cast<std::size_t>(p.Slot));
					MapValue::Set(*entry, p, copy, raw);
					MapValue::Set(*entry, p, fresh, raw);
					std::vector<Choice> const ch = MapValue::Choices(map, lists, p, act);
					for (Choice const & c : ch) {
						if (c.Now) {
							MapValue::Set(*entry, p, by_choice, c.Raw);
							break;
						}
					}
				}
				if (copy != act || by_choice != act) {
					++inplace_action_diffs;
					std::printf("ACTION INPLACE DIFF %s %s: %s -> copy:%s choice:%s\n",
						path.filename().string().c_str(), row.Id.c_str(),
						Join_Slots(act.Slot).c_str(), Join_Slots(copy.Slot).c_str(), Join_Slots(by_choice.Slot).c_str());
				}
				if (fresh != act) {
					// Classify why a freshly constructed action differs from stock tokens.
					std::string reason = "action_" + std::to_string(act.Id());
					if (act.Get(7) == "0" && fresh.Get(7) == "A") reason += "_slot7_zero";
					else if (act.Get(7) != fresh.Get(7)) reason += "_stale_slot7";
					else if (act.Get(2) != fresh.Get(2)) reason += "_stale_slot2";
					else reason += "_other";
					++fresh_diff_classes[reason];
				}
				std::string const line = MapValue::Line(map, lists, Family::ACTION, act);
				if (line.empty()) Check(false, "corpus action Line non-empty");
			}
		}

		for (MapLogic::Row const & row : map.List(MapLogic::Kind::SCRIPT)) {
			auto const sc = map.Get_Script(row.Id);
			if (!sc) continue;
			for (MapLogic::Step const & st : sc->Steps) {
				++scripts_checked;
				Entry const * entry = MapCatalog::Script_Action(st.Id());
				if (!entry) continue;
				MapLogic::Step copy = st;
				for (Param const & p : entry->Params) {
					(void)MapValue::Show(map, lists, p, st);
					MapValue::Set(*entry, p, copy, st.Get(static_cast<std::size_t>(p.Slot)));
				}
				if (copy != st) Check(false, "corpus script round-trip");
				if (MapValue::Line(map, lists, Family::SCRIPT, st).empty()) Check(false, "corpus script Line non-empty");
			}
		}
	}

	Check(inplace_event_diffs == 0, "all corpus events round-trip identically via Set");
	Check(inplace_action_diffs == 0, "all corpus actions round-trip identically via Set");
	std::printf("Corpus: %d maps, %d events, %d actions, %d script steps; in-place diffs: %d events, %d actions.\n",
		maps_ok, events_checked, actions_checked, scripts_checked, inplace_event_diffs, inplace_action_diffs);
	if (!fresh_diff_classes.empty()) {
		std::printf("Fresh Make+Set diffs (unused stock-map slot leftovers):\n");
		for (auto const & [k, v] : fresh_diff_classes) {
			std::printf("  %s: %d\n", k.c_str(), v);
		}
	}
}

}


int main()
{
	Catalog_Tables();
	Waypoints();
	Show_Values();
	Choices_Tests();
	Set_And_Make();
	Line_Tests();
	Corpus_RoundTrip();
	std::printf("MapValue: %d checks passed, %d failed.\n", Passed, Failures);
	return Failures == 0 ? 0 : 1;
}
