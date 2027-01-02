// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "mapcatalog.h"
#include "maplogic.h"
#include "waypointname.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace {

using MapLogic::AITrigger;
using MapLogic::Base;
using MapLogic::CellTag;
using MapLogic::Kind;
using MapLogic::Map;
using MapLogic::MapObject;
using MapLogic::Member;
using MapLogic::Place;
using MapLogic::Project;
using MapLogic::Reference;
using MapLogic::Row;
using MapLogic::Script;
using MapLogic::Step;
using MapLogic::Tag;
using MapLogic::TaskForce;
using MapLogic::Trigger;
using MapLogic::Variable;
using MapLogic::Waypoint;
using MapText::Document;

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

bool Equals_CI(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) return false;
	for (std::size_t i = 0; i < a.size(); ++i) {
		char ca = (a[i] >= 'A' && a[i] <= 'Z') ? static_cast<char>(a[i] - 'A' + 'a') : a[i];
		char cb = (b[i] >= 'A' && b[i] <= 'Z') ? static_cast<char>(b[i] - 'A' + 'a') : b[i];
		if (ca != cb) return false;
	}
	return true;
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
	for (char & ch : ext) {
		if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
	}
	return ext == ".map";
}

int Count_Different_Lines(std::string const & a, std::string const & b)
{
	auto split = [](std::string const & s) {
		std::vector<std::string> lines;
		std::size_t pos = 0;
		while (pos < s.size()) {
			std::size_t nl = s.find('\n', pos);
			if (nl == std::string::npos) nl = s.size();
			else ++nl;
			lines.push_back(s.substr(pos, nl - pos));
			pos = nl;
		}
		return lines;
	};
	auto const la = split(a);
	auto const lb = split(b);
	int diff = 0;
	std::size_t const m = std::min(la.size(), lb.size());
	for (std::size_t i = 0; i < m; ++i) {
		if (la[i] != lb[i]) ++diff;
	}
	diff += static_cast<int>(std::max(la.size(), lb.size()) - m);
	return diff;
}

// --- Reusable full-map integrity snapshot ---
// Captures every item of every kind AND the resolved target of every numeric/ID reference in the map.
struct Snapshot {
	std::map<std::string, Trigger> Triggers;
	std::map<std::string, Tag> Tags;
	std::map<std::string, std::map<std::string, std::string>> Teams;
	std::map<std::string, TaskForce> TaskForces;
	std::map<std::string, Script> Scripts;
	std::map<std::string, AITrigger> AITriggers;
	std::map<int, Variable> Variables;
	std::map<std::string, std::map<std::string, std::string>> Houses;
	std::map<int, Place> Waypoints;
	std::vector<CellTag> CellTags;
	std::vector<MapObject> Objects;

	// Resolved semantic targets of numeric references: key -> resolved target name/id (empty if none/unresolved).
	std::map<std::string, std::string> ResolvedRefs;
};

bool Is_Spawn_Num(int n)
{
	return (n >= 50 && n <= 57) || (n >= 4475 && n <= 4482);
}

std::string Resolve_Number(Map const & map, Kind kind, std::string const & raw)
{
	char * endp = nullptr;
	long long v = std::strtoll(raw.c_str(), &endp, 10);
	if (endp == raw.c_str() || *endp != '\0') return raw;
	int const n = static_cast<int>(v);
	if (n < 0) return raw;
	if (kind == Kind::HOUSE && Is_Spawn_Num(n)) return raw;
	return map.By_Number(kind, n);
}

std::string Resolve_Action_Ref(Map const & map, Kind kind, std::string const & p1)
{
	if (p1 == "-1") return {};
	if (p1.size() < 3) return Resolve_Number(map, kind, p1);
	return p1;
}

Snapshot Take_Snapshot(Map const & map)
{
	Snapshot snap;
	for (Row const & r : map.List(Kind::TRIGGER)) {
		if (auto t = map.Get_Trigger(r.Id)) {
			// Record resolved semantic targets of events and actions.
			for (std::size_t i = 0; i < t->Events.size(); ++i) {
				Step const & ev = t->Events[i];
				int const code = std::atoi(ev.Get(1).c_str());
				if (code == 1) {
					snap.ResolvedRefs["ev:" + r.Id + ":" + std::to_string(i) + ":team"] = ev.Get(2);
				} else if (code == 0) {
					if (auto const * e = MapCatalog::Event(ev.Id())) {
						for (auto const & p : e->Params) {
							if (p.Kind == MapCatalog::Value::HOUSE) {
								snap.ResolvedRefs["ev:" + r.Id + ":" + std::to_string(i) + ":house"] =
									Resolve_Number(map, Kind::HOUSE, ev.Get(static_cast<std::size_t>(p.Slot)));
							} else if (p.Kind == MapCatalog::Value::WAYPOINT) {
								snap.ResolvedRefs["ev:" + r.Id + ":" + std::to_string(i) + ":wp"] =
									ev.Get(static_cast<std::size_t>(p.Slot));
							} else if (p.Kind == MapCatalog::Value::LOCAL) {
								snap.ResolvedRefs["ev:" + r.Id + ":" + std::to_string(i) + ":loc" + std::to_string(p.Slot)] =
									ev.Get(static_cast<std::size_t>(p.Slot));
							}
						}
					}
				}
			}
			for (std::size_t i = 0; i < t->Actions.size(); ++i) {
				Step const & act = t->Actions[i];
				int const code = std::atoi(act.Get(1).c_str());
				if (code == 1 || code == 4) {
					snap.ResolvedRefs["act:" + r.Id + ":" + std::to_string(i) + ":team"] =
						Resolve_Action_Ref(map, Kind::TEAM, act.Get(2));
				} else if (code == 2) {
					snap.ResolvedRefs["act:" + r.Id + ":" + std::to_string(i) + ":trig"] =
						Resolve_Action_Ref(map, Kind::TRIGGER, act.Get(2));
				} else if (code == 3) {
					snap.ResolvedRefs["act:" + r.Id + ":" + std::to_string(i) + ":tag"] =
						Resolve_Action_Ref(map, Kind::TAG, act.Get(2));
				} else if (code == 0) {
					if (auto const * a = MapCatalog::Action(act.Id())) {
						for (auto const & p : a->Params) {
							if (p.Kind == MapCatalog::Value::HOUSE) {
								snap.ResolvedRefs["act:" + r.Id + ":" + std::to_string(i) + ":house"] =
									Resolve_Number(map, Kind::HOUSE, act.Get(static_cast<std::size_t>(p.Slot)));
							} else if (p.Kind == MapCatalog::Value::WAYPOINT) {
								snap.ResolvedRefs["act:" + r.Id + ":" + std::to_string(i) + ":wp"] =
									act.Get(static_cast<std::size_t>(p.Slot));
							} else if (p.Kind == MapCatalog::Value::LOCAL) {
								snap.ResolvedRefs["act:" + r.Id + ":" + std::to_string(i) + ":loc" + std::to_string(p.Slot)] =
									act.Get(static_cast<std::size_t>(p.Slot));
							}
						}
					}
				}
				if (code != 4) {
					if (auto const * a = MapCatalog::Action(act.Id())) {
						for (auto const & p : a->Params) {
							if (p.Kind == MapCatalog::Value::WAYPOINT_LETTER) {
								snap.ResolvedRefs["act:" + r.Id + ":" + std::to_string(i) + ":wplet"] =
									act.Get(static_cast<std::size_t>(p.Slot));
							}
						}
					}
				}
			}
			snap.Triggers[r.Id] = std::move(*t);
		}
	}
	for (Row const & r : map.List(Kind::TAG)) {
		if (auto t = map.Get_Tag(r.Id)) snap.Tags[r.Id] = std::move(*t);
	}
	for (Row const & r : map.List(Kind::TEAM)) {
		std::map<std::string, std::string> fields;
		for (auto const & e : map.Document().Entries(r.Id)) fields[e.Key] = e.Value;
		snap.Teams[r.Id] = std::move(fields);
	}
	for (Row const & r : map.List(Kind::TASKFORCE)) {
		if (auto tf = map.Get_TaskForce(r.Id)) snap.TaskForces[r.Id] = std::move(*tf);
	}
	for (Row const & r : map.List(Kind::SCRIPT)) {
		if (auto sc = map.Get_Script(r.Id)) {
			for (std::size_t i = 0; i < sc->Steps.size(); ++i) {
				Step const & st = sc->Steps[i];
				if (auto const * sa = MapCatalog::Script_Action(st.Id())) {
					for (auto const & p : sa->Params) {
						std::string const raw = st.Get(static_cast<std::size_t>(p.Slot));
						if (p.Kind == MapCatalog::Value::SCRIPT) {
							snap.ResolvedRefs["sc:" + r.Id + ":" + std::to_string(i) + ":sc"] = Resolve_Number(map, Kind::SCRIPT, raw);
						} else if (p.Kind == MapCatalog::Value::TEAM) {
							snap.ResolvedRefs["sc:" + r.Id + ":" + std::to_string(i) + ":tm"] = Resolve_Number(map, Kind::TEAM, raw);
						} else if (p.Kind == MapCatalog::Value::HOUSE) {
							snap.ResolvedRefs["sc:" + r.Id + ":" + std::to_string(i) + ":h"] = Resolve_Number(map, Kind::HOUSE, raw);
						} else if (p.Kind == MapCatalog::Value::WAYPOINT) {
							snap.ResolvedRefs["sc:" + r.Id + ":" + std::to_string(i) + ":wp"] = raw;
						} else if (p.Kind == MapCatalog::Value::LOCAL) {
							snap.ResolvedRefs["sc:" + r.Id + ":" + std::to_string(i) + ":loc"] = raw;
						}
					}
				}
			}
			snap.Scripts[r.Id] = std::move(*sc);
		}
	}
	for (Row const & r : map.List(Kind::AI_TRIGGER)) {
		if (auto a = map.Get_AITrigger(r.Id)) snap.AITriggers[r.Id] = std::move(*a);
	}
	for (Row const & r : map.List(Kind::VARIABLE)) {
		int const idx = std::atoi(r.Id.c_str());
		if (auto v = map.Get_Variable(idx)) snap.Variables[idx] = std::move(*v);
	}
	for (Row const & r : map.List(Kind::HOUSE)) {
		std::map<std::string, std::string> fields;
		for (auto const & e : map.Document().Entries(r.Id)) fields[e.Key] = e.Value;
		if (auto it = fields.find("ActsLike"); it != fields.end()) {
			snap.ResolvedRefs["house:" + r.Id + ":actslike"] = Resolve_Number(map, Kind::HOUSE, it->second);
		}
		snap.Houses[r.Id] = std::move(fields);
	}
	for (Waypoint const & w : map.Waypoints()) snap.Waypoints[w.Number] = w.At;
	snap.CellTags = map.Cell_Tags();
	snap.Objects = map.Objects();
	return snap;
}

// Verifies that every surviving semantic reference still points to the same target (ignoring keys in skip_refs).
void Verify_Refs_Preserved(
	Snapshot const & before,
	Snapshot const & after,
	std::unordered_set<std::string> const & skip_refs,
	char const * context)
{
	bool ok = true;
	for (auto const & [k, old_target] : before.ResolvedRefs) {
		if (skip_refs.count(k)) continue;
		auto const it = after.ResolvedRefs.find(k);
		if (it == after.ResolvedRefs.end()) {
			std::printf("FAILED (%s): ref %s vanished (was '%s')\n", context, k.c_str(), old_target.c_str());
			ok = false;
		} else if (!Equals_CI(it->second, old_target)) {
			std::printf("FAILED (%s): ref %s drifted from '%s' to '%s'\n", context, k.c_str(), old_target.c_str(), it->second.c_str());
			ok = false;
		}
	}
	Check(ok, context);
}

// Verifies that all kinds NOT in allow_kind_change stayed identical, and all non-skipped items in the edited kind stayed identical.
void Verify_Untouched_Equal(
	Snapshot const & before,
	Snapshot const & after,
	std::unordered_set<std::string> const & changed_triggers,
	std::unordered_set<std::string> const & changed_tags,
	std::unordered_set<std::string> const & changed_teams,
	std::unordered_set<std::string> const & changed_tfs,
	std::unordered_set<std::string> const & changed_scripts,
	std::unordered_set<std::string> const & changed_aits,
	std::unordered_set<int> const & changed_vars,
	std::unordered_set<std::string> const & changed_houses,
	bool allow_wp_change,
	bool allow_ct_change,
	bool allow_obj_change,
	char const * context)
{
	bool ok = true;
	auto check_map = [&](auto const & bm, auto const & am, auto const & skip, char const * label) {
		for (auto const & [k, v] : bm) {
			if (skip.count(k)) continue;
			auto it = am.find(k);
			if (it == am.end() || !(it->second == v)) {
				std::printf("FAILED (%s): %s item changed unexpectedly\n", context, label);
				ok = false;
			}
		}
	};
	check_map(before.Triggers, after.Triggers, changed_triggers, "Trigger");
	check_map(before.Tags, after.Tags, changed_tags, "Tag");
	check_map(before.Teams, after.Teams, changed_teams, "Team");
	check_map(before.TaskForces, after.TaskForces, changed_tfs, "TaskForce");
	check_map(before.Scripts, after.Scripts, changed_scripts, "Script");
	check_map(before.AITriggers, after.AITriggers, changed_aits, "AITrigger");
	check_map(before.Variables, after.Variables, changed_vars, "Variable");
	check_map(before.Houses, after.Houses, changed_houses, "House");
	if (!allow_wp_change && before.Waypoints != after.Waypoints) {
		std::printf("FAILED (%s): Waypoints changed unexpectedly\n", context);
		ok = false;
	}
	if (!allow_ct_change) {
		bool same = before.CellTags.size() == after.CellTags.size();
		for (std::size_t i = 0; same && i < before.CellTags.size(); ++i) {
			if (!(before.CellTags[i].At == after.CellTags[i].At && before.CellTags[i].Tag == after.CellTags[i].Tag)) same = false;
		}
		if (!same) {
			std::printf("FAILED (%s): CellTags changed unexpectedly\n", context);
			ok = false;
		}
	}
	if (!allow_obj_change) {
		bool same = before.Objects.size() == after.Objects.size();
		for (std::size_t i = 0; same && i < before.Objects.size(); ++i) {
			auto const & x = before.Objects[i];
			auto const & y = after.Objects[i];
			if (x.Section != y.Section || x.Key != y.Key || x.House != y.House || x.Type != y.Type || x.Tag != y.Tag || !(x.At == y.At)) same = false;
		}
		if (!same) {
			std::printf("FAILED (%s): Objects changed unexpectedly\n", context);
			ok = false;
		}
	}
	Check(ok, context);
}

Base Make_Base()
{
	Base b;
	b.Houses = {"GDI", "Nod", "Neutral", "Special"};
	b.Teams = {"BASETEAM0", "BASETEAM1"};
	b.TeamsAfterMap = {"AFTERTEAM0", "AFTERTEAM1"};
	b.Scripts = {"BASESCR0", "BASESCR1"};
	b.TaskForces = {"BASETF0"};
	b.AITriggers = {"BASEAIT0"};
	return b;
}

std::string Make_Rich_Map()
{
	// Base teams: 0=BASETEAM0, 1=BASETEAM1
	// Map teams:  2=TM_ALPHA,  3=TM_BETA
	// AfterMap:   4=AFTERTEAM0, 5=AFTERTEAM1
	// Base scripts: 0=BASESCR0, 1=BASESCR1
	// Map scripts:  2=SC_ALPHA, 3=SC_BETA
	// Base houses: 0=GDI, 1=Nod, 2=Neutral, 3=Special
	// Map houses:  4=Mutants, 5=Cabal
	return
		"[Basic]\r\n"
		"Name=TestMap\r\n"
		"Player=Mutants\r\n"
		"NewINIFormat=4\r\n"
		"\r\n"
		"[Houses]\r\n"
		"0=GDI\r\n"
		"1=Nod\r\n"
		"2=Neutral\r\n"
		"3=Special\r\n"
		"4=Mutants\r\n"
		"5=Cabal\r\n"
		"\r\n"
		"[GDI]\r\n"
		"IQ=0\r\n"
		"Edge=North\r\n"
		"Credits=100\r\n"
		"Color=Gold\r\n"
		"ActsLike=0\r\n"
		"Allies=GDI,Mutants\r\n"
		"PlayerControl=no\r\n"
		"\r\n"
		"[Mutants]\r\n"
		"IQ=2\r\n"
		"Edge=South\r\n"
		"Credits=50\r\n"
		"Color=Green\r\n"
		"ActsLike=4\r\n"
		"Allies=Mutants,GDI\r\n"
		"PlayerControl=yes\r\n"
		"\r\n"
		"[Cabal]\r\n"
		"IQ=5\r\n"
		"Edge=East\r\n"
		"Credits=200\r\n"
		"Color=Red\r\n"
		"ActsLike=4\r\n"
		"Allies=Cabal,Mutants\r\n"
		"PlayerControl=no\r\n"
		"\r\n"
		"[Spawn1]\r\n"
		"Allies=Mutants,Cabal\r\n"
		"\r\n"
		"[Triggers]\r\n"
		"TR_ALPHA=Mutants,TR_BETA,Alpha Trig,0,1,1,1,0\r\n"
		"TR_BETA=Cabal,<none>,Beta Trig,0,1,0,1,1\r\n"
		"TR_GAMMA=GDI,<none>,Gamma Trig,1,1,1,1,0\r\n"
		"\r\n"
		"[Events]\r\n"
		"TR_ALPHA=3,1,0,4,23,1,TM_ALPHA,34,0,12\r\n"
		"TR_BETA=3,1,0,50,1,0,-4,36,0,0\r\n"
		"TR_GAMMA=2,68,4,1,2,5,44,0,5\r\n"
		"\r\n"
		"[Actions]\r\n"
		"TR_ALPHA=4,4,1,TM_ALPHA,0,0,0,0,A,53,2,TR_BETA,0,0,0,0,A,70,3,TG_BETA,0,0,0,0,A,80,1,TM_BETA,0,0,0,0,M\r\n"
		"TR_BETA=4,4,1,2,0,0,0,0,A,4,1,4,0,0,0,0,A,101,4,TM_ALPHA,0,0,0,0,45,17,0,12,0,0,0,0,A\r\n"
		"TR_GAMMA=4,54,2,0,0,0,0,0,A,70,3,1,0,0,0,0,A,14,0,4,0,0,0,0,A,56,0,0,0,0,0,0,A\r\n"
		"\r\n"
		"[Tags]\r\n"
		"TG_ALPHA=0,Alpha Tag,TR_ALPHA\r\n"
		"TG_BETA=1,Beta Tag,TR_BETA\r\n"
		"TG_EXTRA=2,Extra Alpha Tag,TR_ALPHA\r\n"
		"\r\n"
		"[TeamTypes]\r\n"
		"0=TM_ALPHA\r\n"
		"1=TM_BETA\r\n"
		"\r\n"
		"[TM_ALPHA]\r\n"
		"Name=Team Alpha\r\n"
		"House=Mutants\r\n"
		"TaskForce=TF_ALPHA\r\n"
		"Script=SC_ALPHA\r\n"
		"Tag=TG_ALPHA\r\n"
		"Waypoint=M\r\n"
		"VeteranLevel=2\r\n"
		"Priority=10\r\n"
		"Max=2\r\n"
		"Group=-1\r\n"
		"Aggressive=yes\r\n"
		"\r\n"
		"[TM_BETA]\r\n"
		"Name=Team Beta\r\n"
		"House=Cabal\r\n"
		"TaskForce=TF_BETA\r\n"
		"Script=SC_BETA\r\n"
		"Tag=TG_BETA\r\n"
		"Waypoint=N\r\n"
		"\r\n"
		"[TaskForces]\r\n"
		"0=TF_ALPHA\r\n"
		"1=TF_BETA\r\n"
		"\r\n"
		"[TF_ALPHA]\r\n"
		"Name=TF Alpha\r\n"
		"0=2,E1\r\n"
		"1=1,TITAN\r\n"
		"Group=-1\r\n"
		"\r\n"
		"[TF_BETA]\r\n"
		"Name=TF Beta\r\n"
		"0=3,E2\r\n"
		"Group=4\r\n"
		"\r\n"
		"[ScriptTypes]\r\n"
		"0=SC_ALPHA\r\n"
		"1=SC_BETA\r\n"
		"\r\n"
		"[SC_ALPHA]\r\n"
		"Name=Script Alpha\r\n"
		"0=3,12\r\n"
		"1=17,3\r\n"
		"2=18,3\r\n"
		"3=18,4\r\n"
		"4=20,4\r\n"
		"5=20,50\r\n"
		"6=39,0\r\n"
		"\r\n"
		"[SC_BETA]\r\n"
		"Name=Script Beta\r\n"
		"0=16,13\r\n"
		"1=17,2\r\n"
		"2=18,2\r\n"
		"3=20,5\r\n"
		"4=40,1\r\n"
		"\r\n"
		"[AITriggerTypes]\r\n"
		"AI_ALPHA=AI Alpha,TM_ALPHA,Mutants,1,0,GAPOWR,0100000002000000000000000000000000000000000000000000000000000000,50.000000,10.000000,70.000000,1,0,1,0,TM_BETA,1,1,1\r\n"
		"AI_BETA=AI Beta,TM_BETA,Cabal,2,1,<none>,0000000000000000000000000000000000000000000000000000000000000000,30.000000,10.000000,50.000000,0,0,2,1,<none>,1,0,1\r\n"
		"\r\n"
		"[AITriggerTypesEnable]\r\n"
		"AI_ALPHA=yes\r\n"
		"AI_BETA=no\r\n"
		"\r\n"
		"[VariableNames]\r\n"
		"0=LocalZero,0\r\n"
		"1=LocalOne,7\r\n"
		"\r\n"
		"[Waypoints]\r\n"
		"0=10010\r\n"
		"12=20030\r\n"
		"13=25040\r\n"
		"\r\n"
		"[CellTags]\r\n"
		"20030=TG_ALPHA\r\n"
		"25040=TG_BETA\r\n"
		"\r\n"
		"[Units]\r\n"
		"0=Mutants,TITAN,256,30,20,0,Guard,TG_ALPHA,0,-1,0,-1,1,1\r\n"
		"\r\n"
		"[Infantry]\r\n"
		"0=Cabal,E1,256,31,20,2,Guard,0,TG_BETA,0,-1,0,1,1\r\n"
		"\r\n"
		"[Structures]\r\n"
		"0=Mutants,GAPOWR,256,32,20,0,TG_EXTRA,0,0,1,0,0,None,None,None,0,0\r\n"
		"\r\n"
		"[Aircraft]\r\n"
		"0=Mutants,ORCA,256,33,20,0,Guard,None,0,-1,1,1\r\n"
		"\r\n"
		"[Terrain]\r\n"
		"20035=TREE01\r\n"
		"\r\n"
		"[Digest]\r\n"
		"1=NhbK+lo9l+X8FYEk8IBhyM244bU=\r\n";
}

void Test_Step_And_Project()
{
	Step s;
	Check(s.Id() == -1 && s.Get(0).empty(), "empty Step returns -1 and empty slot");
	s.Set(2, "val2");
	Check(s.Slot.size() == 3 && s.Get(2) == "val2" && s.Id() == -1, "Set resizes and keeps Id -1 on empty slot 0");
	s.Set(0, "42");
	Check(s.Id() == 42, "Step::Id parses integer slot 0");
	s.Set(0, "bad");
	Check(s.Id() == -1, "Step::Id returns -1 on non-integer");

	std::string const init = "[Basic]\r\nName=Start\r\nNewINIFormat=4\r\n";
	Project proj(init);
	Check(!proj.Is_Unsaved() && !proj.Is_Ahead_Of_Battle(), "fresh Project is saved and synced with battle");
	Check(proj.Undo_Name().empty() && proj.Redo_Name().empty(), "fresh Project has empty undo/redo");
	Check(!proj.Undo() && !proj.Redo(), "Undo/Redo false when empty");

	// No-op change leaves nothing behind.
	Check(!proj.Change("Noop", [](Document & d) { d.Set("Basic", "Name", "Start"); }), "no-op Change returns false");
	Check(!proj.Is_Unsaved() && proj.Undo_Name().empty(), "no-op Change does not dirty or record undo");

	// Real change.
	Check(proj.Change("Rename map", [](Document & d) { d.Set("Basic", "Name", "Step1"); }), "first Change succeeds");
	Check(proj.Is_Unsaved() && proj.Is_Ahead_Of_Battle(), "Change marks unsaved and ahead of battle");
	Check(proj.Undo_Name() == "Rename map" && proj.Redo_Name().empty(), "Undo_Name tracks label");

	// Undo back to saved state counts as saved.
	Check(proj.Undo() && proj.Text().Bytes() == init, "Undo restores exact bytes");
	Check(!proj.Is_Unsaved() && !proj.Is_Ahead_Of_Battle(), "undoing back to saved/battle counts as clean");
	Check(proj.Redo_Name() == "Rename map", "Redo_Name tracks undone label");

	// No-op while redo stack exists must NOT clear redo stack.
	Check(!proj.Change("Noop2", [](Document &) {}), "second no-op returns false");
	Check(proj.Redo_Name() == "Rename map", "no-op preserves redo stack");

	// Throwing change rolls back completely and leaves nothing behind.
	bool caught = false;
	try {
		proj.Change("Explode", [](Document & d) {
			d.Set("Basic", "Name", "Corrupt");
			throw std::runtime_error("boom");
		});
	} catch (std::runtime_error const &) {
		caught = true;
	}
	Check(caught && proj.Text().Bytes() == init, "throwing Change rolls back text");
	Check(proj.Undo_Name().empty() && proj.Redo_Name() == "Rename map", "throwing Change preserves undo/redo stacks");

	// Redo + Mark_Saved + Mark_Battle + 220 steps undo/redo.
	Check(proj.Redo() && proj.Text().Get("Basic", "Name") == "Step1", "Redo reapplies change");
	proj.Mark_Saved();
	Check(!proj.Is_Unsaved() && proj.Is_Ahead_Of_Battle(), "Mark_Saved clears only unsaved");
	proj.Mark_Battle();
	Check(!proj.Is_Ahead_Of_Battle(), "Mark_Battle clears battle flag");

	std::string const mark_bytes = proj.Text().Bytes();
	for (int i = 0; i < 220; ++i) {
		std::string const lbl = "Edit " + std::to_string(i);
		Check(proj.Change(lbl, [i](Document & d) { d.Set("Basic", "Name", "N" + std::to_string(i)); }), "220-step Change");
	}
	std::string const end_bytes = proj.Text().Bytes();
	for (int i = 219; i >= 0; --i) {
		Check(proj.Undo_Name() == "Edit " + std::to_string(i) && proj.Undo(), "220-step Undo");
	}
	Check(proj.Text().Bytes() == mark_bytes && !proj.Is_Unsaved() && !proj.Is_Ahead_Of_Battle(), "220 undos reach saved/battle mark");
	for (int i = 0; i < 220; ++i) {
		Check(proj.Redo(), "220-step Redo");
	}
	Check(proj.Text().Bytes() == end_bytes, "220 redos reach exact end bytes");

	// The cells of one drag are one step. The next drag is its own, and one that ends where it began leaves none.
	auto const tag = [](char const * key, char const * value) {return [=](Document & d) {d.Set("CellTags", key, value);};};
	Check(proj.Change("Tag cell", tag("1001", "A")), "a drag begins");
	Check(proj.Change("Tag cell", tag("1002", "A"), true) && proj.Change("Tag cell", tag("999", "A"), true), "and goes on");
	std::string const first_drag = proj.Text().Bytes();
	Check(proj.Change("Tag cell", tag("2001", "A")) && proj.Change("Tag cell", tag("2002", "A"), true), "a second drag");
	std::string const second_drag = proj.Text().Bytes();
	Check(proj.Undo() && proj.Text().Bytes() == first_drag, "undo takes the second drag back");
	Check(proj.Undo() && proj.Text().Bytes() == end_bytes, "and then the whole first one");
	Check(proj.Redo() && proj.Text().Bytes() == first_drag && proj.Redo() && proj.Text().Bytes() == second_drag, "redo brings both again");
	Check(proj.Change("Other", tag("3001", "A")) && proj.Change("Set field", tag("3002", "B"), true) && proj.Undo_Name() == "Set field"
		&& proj.Undo() && proj.Text().Bytes() == second_drag, "two different changes joined go back together");

	// Tags the teams and the trigger actions name are counted before the list.
	Document tags("[TeamTypes]\r\n0=TM\r\n[TM]\r\nTag=TAG_C\r\n[Triggers]\r\nTR=GDI,<none>,One,0,1,1,1,0\r\n[Events]\r\nTR=1,13,0,5\r\n"
		"[Actions]\r\nTR=2,53,3,TAG_B,0,0,0,0,A,53,3,0,0,0,0,0,A\r\n[Tags]\r\nTAG_A=0,A,TR\r\nTAG_B=0,B,TR\r\nTAG_C=0,C,TR\r\n");
	Map tagged(tags, {});
	Check(tagged.Number(Kind::TAG, "TAG_C") == 0 && tagged.Number(Kind::TAG, "TAG_B") == 1 && tagged.Number(Kind::TAG, "TAG_A") == 2, "tags in the order the game makes them");
	Check(tagged.Set_Field(Kind::TEAM, "TM", "Tag", ""), "the team lets go of its tag");
	Check(tagged.Number(Kind::TAG, "TAG_C") == 2 && tagged.Get_Trigger("TR")->Actions[1].Get(2) == "2", "and an action that names it by number follows");

	Document men("[Basic]\r\nNewINIFormat=4\r\n[Infantry]\r\n0=GDI,E1,256,10,20,2,Guard,0,None,0,-1,0,0,0\r\n1=GDI,E1,256,10,20,3,Guard,0,None,0,-1,0,0,0\r\n");
	auto const spots = Map(men, {}).Objects();
	Check(spots.size() == 2 && spots[0].Spot == 2 && spots[1].Spot == 3, "soldiers of one cell are told apart by their spot");
}

void Test_Lossless_Unusual_Formatting()
{
	std::string const src =
		"[Basic]\r\n"
		"NewINIFormat=4\r\n"
		"\r\n"
		"[Triggers]\r\n"
		"T1=GDI, <none>, My Trigger , 01, +1, 1, 00, 0, extra1, extra2\r\n"
		"\r\n"
		"[Events]\r\n"
		"T1=02, 13, 0, 05, 1, 0, +1, tailEv\r\n"
		"\r\n"
		"[Actions]\r\n"
		"T1=01, 4, 1, TM000001, 00, +0, 0, 0, A, tailAct\r\n"
		"\r\n"
		"[Tags]\r\n"
		"G1=01, My Tag , T1, extraTag\r\n"
		"\r\n"
		"[TaskForces]\r\n"
		"0=TF1\r\n"
		"\r\n"
		"[TF1]\r\n"
		"Name=Force, One\r\n"
		"0=01, E1\r\n"
		"2=03, TITAN\r\n"
		"Group=+2\r\n"
		"CustomKey=KeepMe\r\n"
		"\r\n"
		"[ScriptTypes]\r\n"
		"0=SC1\r\n"
		"\r\n"
		"[SC1]\r\n"
		"Name=Run, Hide\r\n"
		"0=03, 09\r\n"
		"2=5, +10\r\n"
		"CustomScriptKey=Stay\r\n"
		"\r\n"
		"[AITriggerTypes]\r\n"
		"A1=AI One , <none>, <all>, +1, 0, GAPOWR, 0200000003000000AABBCCDDEEFF00112233445566778899AABBCCDDEEFF0011, 50.0, 10.0, 70.0, 01, SPAREVAL, 01, 0, <none>, 1, +1, 0, extraAI\r\n"
		"\r\n"
		"[AITriggerTypesEnable]\r\n"
		"A1=1\r\n"
		"\r\n"
		"[VariableNames]\r\n"
		"01=FlagA\r\n"
		"02=FlagB, +05\r\n"
		"\r\n"
		"[Waypoints]\r\n"
		"0=005012\r\n"
		"1=$1394\r\n"
		"\r\n"
		"[CellTags]\r\n"
		"001005=G1\r\n"
		"\r\n"
		"[Units]\r\n"
		"0=GDI,TITAN,256,5,1,0,Guard,none,0,-1,0,-1,1,1\r\n";

	Base const base = Make_Base();
	Document doc(src);
	Map map(doc, base);

	// 1. Round-trip every single item -> 0 bytes changed!
	auto t = map.Get_Trigger("T1");
	Check(t.has_value() && t->House == "GDI" && t->Linked.empty() && t->Name == " My Trigger " && t->Disabled && t->Easy && t->Medium && !t->Hard && !t->Inherit,
		"Trigger parses unusual spacing and number forms");
	Check(t->Events.size() == 2 && t->Actions.size() == 1, "Events and Actions parsed with trailing tokens");
	Check(map.Put(*t) && doc.Bytes() == src, "Put(Get_Trigger) lossless on unusual formatting");

	auto g = map.Get_Tag("G1");
	Check(g.has_value() && g->Repeat == 1 && g->Name == " My Tag " && g->Trigger == "T1", "Tag parses unusual formatting");
	Check(map.Put(*g) && doc.Bytes() == src, "Put(Get_Tag) lossless");

	auto tf = map.Get_TaskForce("TF1");
	Check(tf.has_value() && tf->Name == "Force, One" && tf->Group == 2 && tf->Members.size() == 2, "TaskForce parses commas/gaps/spaces");
	Check(map.Put(*tf) && doc.Bytes() == src, "Put(Get_TaskForce) lossless");

	auto sc = map.Get_Script("SC1");
	Check(sc.has_value() && sc->Name == "Run, Hide" && sc->Steps.size() == 2, "Script parses commas/gaps/spaces");
	Check(map.Put(*sc) && doc.Bytes() == src, "Put(Get_Script) lossless");

	auto ai = map.Get_AITrigger("A1");
	Check(ai.has_value() && ai->Name == "AI One " && ai->Number == 2 && ai->Compare == 3 && ai->Spare == " SPAREVAL" && ai->Enabled,
		"AITrigger parses unusual formatting, LE params, and Spare");
	Check(map.Put(*ai) && doc.Bytes() == src, "Put(Get_AITrigger) lossless");

	auto v1 = map.Get_Variable(1);
	auto v2 = map.Get_Variable(2);
	Check(v1.has_value() && v1->Name == "FlagA" && v1->Initial == 0, "Variable without comma parses");
	Check(v2.has_value() && v2->Name == "FlagB" && v2->Initial == 5, "Variable with +05 parses");
	Check(map.Put(*v1) && map.Put(*v2) && doc.Bytes() == src, "Put(Get_Variable) lossless");

	Check(map.Get_Waypoint(0) == (Place{12, 5}) && map.Get_Waypoint(1) == (Place{12, 5}), "Waypoints parse leading zeros and $hex");
	Check(map.Put_Waypoint(0, {12, 5}) && map.Put_Waypoint(1, {12, 5}) && doc.Bytes() == src, "Put_Waypoint unchanged is lossless");

	auto cts = map.Cell_Tags();
	Check(cts.size() == 1 && cts[0].At == (Place{5, 1}) && cts[0].Tag == "G1", "CellTags parse leading-zero key");
	Check(map.Put_Cell_Tag({5, 1}, "G1") && doc.Bytes() == src, "Put_Cell_Tag unchanged is lossless");

	Check(map.Put_Object_Tag("Units", "0", "") && doc.Bytes() == src, "Put_Object_Tag unchanged on lowercase none is lossless");

	// 2. Edit a single field and verify unchanged fields and extra tokens stay byte-for-byte!
	std::string before = doc.Bytes();
	t->Medium = false;
	Check(map.Put(*t), "Put modified Trigger succeeds");
	Check(Count_Different_Lines(before, doc.Bytes()) == 1, "changing Trigger::Medium changes only 1 line");
	Check(doc.Get("Triggers", "T1") == "GDI, <none>, My Trigger , 01, +1,0, 00, 0, extra1, extra2",
		"Trigger preserves unchanged fields, number forms, spaces, and extra tokens");

	// Edit one event slot -> count "02", unchanged event, and " tailEv" stay verbatim.
	before = doc.Bytes();
	t->Events[0].Set(2, "99");
	Check(map.Put(*t), "Put modified event slot succeeds");
	Check(Count_Different_Lines(before, doc.Bytes()) == 1, "changing 1 event slot changes only 1 line");
	Check(doc.Get("Events", "T1") == "02, 13, 0,99, 1, 0, +1, tailEv", "Events preserves count, unchanged tokens, and tail");

	// Edit AITrigger::Number -> keeps bytes 8..31 of ParamsHex, Spare, extraAI, and AITriggerTypesEnable "1".
	before = doc.Bytes();
	ai->Number = 9;
	Check(map.Put(*ai), "Put modified AITrigger succeeds");
	Check(Count_Different_Lines(before, doc.Bytes()) == 1, "changing AITrigger::Number changes only 1 line");
	auto const ai_line = doc.Get("AITriggerTypes", "A1");
	Check(ai_line.has_value()
		&& ai_line->find("0900000003000000aabbccddeeff00112233445566778899aabbccddeeff0011") != std::string::npos
		&& ai_line->find(", SPAREVAL, 01, 0, <none>, 1, +1, 0, extraAI") != std::string::npos,
		"AITrigger preserves tail hex bytes, Spare, number forms, and extra field");
	Check(doc.Get("AITriggerTypesEnable", "A1") == "1", "unchanged AITriggerTypesEnable keeps spelling '1'");

	// Edit Variable 2 Name only -> preserves ", +05" and key "02".
	before = doc.Bytes();
	v2->Name = "FlagB2";
	Check(map.Put(*v2), "Put modified Variable succeeds");
	Check(Count_Different_Lines(before, doc.Bytes()) == 1 && doc.Get("VariableNames", "02") == "FlagB2, +05",
		"Variable edit keeps key '02' and initial spelling ', +05'");
}

void Test_Per_Kind_Lifecycle_And_Numbers()
{
	Base const base = Make_Base();
	std::string const orig = Make_Rich_Map();
	Project proj(orig);

	auto run = [&](std::string_view what, auto && fn) {
		return proj.Change(what, [&](Document & d) {
			Map m(d, base);
			fn(m);
		});
	};

	// Check initial Number / By_Number ordering with Base + map + TeamsAfterMap.
	{
		Document copy(proj.Text().Bytes());
		Map m(copy, base);
		Check(m.Number(Kind::HOUSE, "GDI") == 0 && m.Number(Kind::HOUSE, "Mutants") == 4 && m.Number(Kind::HOUSE, "Cabal") == 5, "House numbering");
		Check(m.By_Number(Kind::HOUSE, 4) == "Mutants" && m.By_Number(Kind::HOUSE, 5) == "Cabal", "House By_Number");
		Check(m.Number(Kind::TEAM, "BASETEAM0") == 0 && m.Number(Kind::TEAM, "TM_ALPHA") == 2
			&& m.Number(Kind::TEAM, "TM_BETA") == 3 && m.Number(Kind::TEAM, "AFTERTEAM0") == 4
			&& m.Number(Kind::TEAM, "AFTERTEAM1") == 5, "Team numbering includes Base, map, and TeamsAfterMap");
		Check(m.Number(Kind::SCRIPT, "BASESCR0") == 0 && m.Number(Kind::SCRIPT, "SC_ALPHA") == 2 && m.Number(Kind::SCRIPT, "SC_BETA") == 3,
			"Script numbering includes Base then map");
		Check(m.Number(Kind::TRIGGER, "TR_ALPHA") == 0 && m.Number(Kind::TRIGGER, "TR_BETA") == 1 && m.Number(Kind::TRIGGER, "TR_GAMMA") == 2,
			"Trigger numbering");
		Check(m.Number(Kind::TAG, "TG_ALPHA") == 0 && m.Number(Kind::TAG, "TG_BETA") == 1 && m.Number(Kind::TAG, "TG_EXTRA") == 2,
			"Tag numbering");

		// Verify References(TRIGGER, TR_ALPHA) includes its tags AND cells/objects/teams hanging on those tags!
		auto const tr_refs = m.References(Kind::TRIGGER, "TR_ALPHA");
		bool saw_act = false, saw_tag_a = false, saw_tag_e = false, saw_team = false, saw_cell = false, saw_unit = false, saw_bldg = false;
		for (Reference const & ref : tr_refs) {
			if (ref.From == Reference::By::TRIGGER_ACTION && ref.Id == "TR_GAMMA" && ref.Where == 0) saw_act = true;
			if (ref.From == Reference::By::TAG && ref.Id == "TG_ALPHA") saw_tag_a = true;
			if (ref.From == Reference::By::TAG && ref.Id == "TG_EXTRA") saw_tag_e = true;
			if (ref.From == Reference::By::TEAM && ref.Id == "TM_ALPHA") saw_team = true;
			if (ref.From == Reference::By::CELL && ref.Id == "20030") saw_cell = true;
			if (ref.From == Reference::By::OBJECT && ref.Section == "Units" && ref.Id == "0") saw_unit = true;
			if (ref.From == Reference::By::OBJECT && ref.Section == "Structures" && ref.Id == "0") saw_bldg = true;
		}
		Check(saw_act && saw_tag_a && saw_tag_e && saw_team && saw_cell && saw_unit && saw_bldg,
			"References(TRIGGER) covers short action ref, tags, teams, cells, and objects");

		// Verify References(WAYPOINT, "12") covers event 34, action 17 (num), action 80 (letter M), script 3, and team Waypoint=M!
		auto const wp_refs = m.References(Kind::WAYPOINT, "12");
		bool wp_ev = false, wp_act_let = false, wp_act_num = false, wp_sc = false, wp_tm = false;
		for (Reference const & ref : wp_refs) {
			if (ref.From == Reference::By::TRIGGER_EVENT && ref.Id == "TR_ALPHA" && ref.Where == 2) wp_ev = true;
			if (ref.From == Reference::By::TRIGGER_ACTION && ref.Id == "TR_ALPHA" && ref.Where == 3) wp_act_let = true;
			if (ref.From == Reference::By::TRIGGER_ACTION && ref.Id == "TR_BETA" && ref.Where == 3) wp_act_num = true;
			if (ref.From == Reference::By::SCRIPT && ref.Id == "SC_ALPHA" && ref.Where == 0) wp_sc = true;
			if (ref.From == Reference::By::TEAM && ref.Id == "TM_ALPHA") wp_tm = true;
		}
		Check(wp_ev && wp_act_let && wp_act_num && wp_sc && wp_tm,
			"References(WAYPOINT) covers events, numeric & letter actions, scripts, and teams");
	}

	auto snap_now = [&]() {
		Document copy(proj.Text().Bytes());
		Map m(copy, base);
		return Take_Snapshot(m);
	};

	// --- 1. TEAM: Add (must shift TeamsAfterMap 4 -> 5!), Set_Field, Clone, Rename, Move, Remove ---
	std::string new_team;
	{
		Snapshot before = snap_now();
		Check(run("Add team", [&](Map & m) { new_team = m.Add(Kind::TEAM, "Fresh Team"); }), "Add(TEAM)");
		Check(new_team == "01000000", "first generated ID is 01000000");
		Snapshot after = snap_now();
		Verify_Refs_Preserved(before, after, {}, "Add(TEAM) preserves all refs including TeamsAfterMap");
		// Specifically check AFTERTEAM0 moved from 4 -> 5 in SC_ALPHA step 3 and TR_BETA action 1!
		Check(after.Scripts["SC_ALPHA"].Steps[3].Get(1) == "5", "Add(TEAM) shifted script 18 TeamsAfterMap 4 -> 5");
		Check(after.Triggers["TR_BETA"].Actions[1].Get(2) == "5", "Add(TEAM) shifted short action TeamsAfterMap 4 -> 5");
		Verify_Untouched_Equal(before, after, {"TR_BETA"}, {}, {new_team}, {}, {"SC_ALPHA"}, {}, {}, {}, false, false, false, "Add(TEAM) isolation");
	}
	{
		Snapshot before = snap_now();
		Check(run("Edit team fields", [&](Map & m) {
			Check(m.Set_Field(Kind::TEAM, new_team, "House", "GDI"), "Set_Field Team House");
			Check(m.Set_Field(Kind::TEAM, new_team, "Priority", "12"), "Set_Field Team Priority");
			Check(m.Set_Field(Kind::TEAM, new_team, "Aggressive", "yes"), "Set_Field Team Aggressive");
			Check(m.Set_Field(Kind::TEAM, new_team, "Waypoint", "N"), "Set_Field Team Waypoint");
			Check(m.Get_Field(Kind::TEAM, new_team, "Priority") == "12", "Get_Field reads Priority");
		}), "Team Set_Field");
		Snapshot after = snap_now();
		Verify_Refs_Preserved(before, after, {}, "Team Set_Field refs");
		Verify_Untouched_Equal(before, after, {}, {}, {new_team}, {}, {}, {}, {}, {}, false, false, false, "Team Set_Field isolation");
	}
	std::string cloned_team;
	{
		Snapshot before = snap_now();
		Check(run("Clone team", [&](Map & m) { cloned_team = m.Clone(Kind::TEAM, new_team); }), "Clone(TEAM)");
		Snapshot after = snap_now();
		Verify_Refs_Preserved(before, after, {}, "Clone(TEAM) shifts TeamsAfterMap 5 -> 6");
		Check(after.Scripts["SC_ALPHA"].Steps[3].Get(1) == "6", "Clone(TEAM) shifted script 18 TeamsAfterMap 5 -> 6");
	}
	{
		Snapshot before = snap_now();
		Check(run("Rename team", [&](Map & m) { Check(m.Rename(Kind::TEAM, cloned_team, "Cloned Team"), "Rename(TEAM)"); }), "Rename(TEAM)");
		Snapshot after = snap_now();
		Verify_Refs_Preserved(before, after, {}, "Rename(TEAM) refs");
		Check(after.Teams[cloned_team]["Name"] == "Cloned Team", "Rename(TEAM) updated Name");
	}
	{
		// Move TM_BETA up before TM_ALPHA -> swaps team indices 2/3 AND swaps script indices 2/3 (team-ref order)!
		Snapshot before = snap_now();
		Check(run("Move team", [&](Map & m) { m.Move(Kind::TEAM, "TM_BETA", -1); }), "Move(TEAM)");
		Snapshot after = snap_now();
		Verify_Refs_Preserved(before, after, {}, "Move(TEAM) keeps all team and script numbers pointing at same targets");
		Check(after.Triggers["TR_BETA"].Actions[0].Get(2) == "3", "Move(TEAM) updated short action ref to TM_ALPHA (2 -> 3)");
		Check(after.Scripts["SC_ALPHA"].Steps[2].Get(1) == "2", "Move(TEAM) updated script 18 ref to TM_BETA (3 -> 2)");
		Check(after.Scripts["SC_BETA"].Steps[2].Get(1) == "3", "Move(TEAM) updated script 18 ref to TM_ALPHA (2 -> 3)");
		Check(after.Scripts["SC_ALPHA"].Steps[1].Get(1) == "2", "Move(TEAM) updated script 17 ref to SC_BETA (3 -> 2)");
		Check(after.Scripts["SC_BETA"].Steps[1].Get(1) == "3", "Move(TEAM) updated script 17 ref to SC_ALPHA (2 -> 3)");
	}
	{
		// Remove cloned_team and new_team -> TeamsAfterMap shifts back 6 -> 4!
		Snapshot before = snap_now();
		Check(run("Remove teams", [&](Map & m) {
			Check(m.Remove(Kind::TEAM, cloned_team), "Remove cloned_team");
			Check(m.Remove(Kind::TEAM, new_team), "Remove new_team");
		}), "Remove(TEAM) temp teams");
		Snapshot after = snap_now();
		Verify_Refs_Preserved(before, after, {}, "Remove temp teams shifts TeamsAfterMap back to 4");
		Check(after.Scripts["SC_ALPHA"].Steps[3].Get(1) == "4", "TeamsAfterMap back at 4");
	}

	// --- 2. SCRIPT: Add, Put, Clone, Rename, Move (unreferenced scripts remap script 17!), Remove ---
	std::string new_sc, cloned_sc;
	{
		Snapshot before = snap_now();
		Check(run("Add script", [&](Map & m) { new_sc = m.Add(Kind::SCRIPT, "Fresh Script"); }), "Add(SCRIPT)");
		Snapshot after = snap_now();
		Verify_Refs_Preserved(before, after, {}, "Add(SCRIPT) refs");
		Verify_Untouched_Equal(before, after, {}, {}, {}, {}, {new_sc}, {}, {}, {}, false, false, false, "Add(SCRIPT) isolation");
	}
	{
		Snapshot before = snap_now();
		Check(run("Edit script", [&](Map & m) {
			auto sc = m.Get_Script(new_sc);
			Check(sc.has_value(), "Get_Script");
			Step st;
			st.Slot = {"3", "12"};
			sc->Steps.push_back(st);
			Check(m.Put(*sc), "Put(Script)");
		}), "Put(Script)");
		Snapshot after = snap_now();
		Verify_Refs_Preserved(before, after, {}, "Put(Script) refs");
	}
	{
		Check(run("Clone script", [&](Map & m) { cloned_sc = m.Clone(Kind::SCRIPT, new_sc); }), "Clone(SCRIPT)");
		Check(run("Rename script", [&](Map & m) { Check(m.Rename(Kind::SCRIPT, cloned_sc, "Cloned Script"), "Rename(SCRIPT)"); }), "Rename(SCRIPT)");
	}
	{
		// Add a script 17 reference to new_sc (unreferenced by teams, at idx 4) then move cloned_sc (idx 5) before new_sc!
		Check(run("Add ref to unreferenced script", [&](Map & m) {
			auto sc = m.Get_Script(new_sc);
			sc->Steps.push_back(Step{{"17", std::to_string(m.Number(Kind::SCRIPT, cloned_sc))}});
			Check(m.Put(*sc), "Put script 17 ref to cloned_sc");
		}), "Add ref to unreferenced script");
		Snapshot before = snap_now();
		Check(run("Move unreferenced script", [&](Map & m) { m.Move(Kind::SCRIPT, cloned_sc, -1); }), "Move(SCRIPT)");
		Snapshot after = snap_now();
		Verify_Refs_Preserved(before, after, {}, "Move(SCRIPT) keeps script 17 pointing at same unreferenced script");
		Check(after.Scripts[new_sc].Steps[1].Get(1) == "4", "Move(SCRIPT) shifted script 17 ref to cloned_sc (5 -> 4)");
	}
	{
		Snapshot before = snap_now();
		Check(run("Remove scripts", [&](Map & m) {
			Check(m.Remove(Kind::SCRIPT, cloned_sc), "Remove cloned_sc");
			Check(m.Remove(Kind::SCRIPT, new_sc), "Remove new_sc");
		}), "Remove temp scripts");
		Snapshot after = snap_now();
		std::unordered_set<std::string> const removed_refs = {
			"sc:" + new_sc + ":0:wp",
			"sc:" + new_sc + ":1:sc",
			"sc:" + cloned_sc + ":0:wp"
		};
		Verify_Refs_Preserved(before, after, removed_refs, "Remove temp scripts preserves remaining refs");
	}

	// --- 3. TASKFORCE: Add, Put, Clone, Rename, Move, Remove ---
	std::string new_tf, cloned_tf;
	{
		Snapshot before = snap_now();
		Check(run("Add tf", [&](Map & m) { new_tf = m.Add(Kind::TASKFORCE, "Fresh TF"); }), "Add(TASKFORCE)");
		Check(run("Edit tf", [&](Map & m) {
			auto tf = m.Get_TaskForce(new_tf);
			Check(tf.has_value(), "Get_TaskForce");
			tf->Group = 3;
			tf->Members.push_back(Member{4, "E1"});
			Check(m.Put(*tf), "Put(TaskForce)");
		}), "Put(TaskForce)");
		Check(run("Clone tf", [&](Map & m) { cloned_tf = m.Clone(Kind::TASKFORCE, new_tf); }), "Clone(TASKFORCE)");
		Check(run("Rename tf", [&](Map & m) { Check(m.Rename(Kind::TASKFORCE, cloned_tf, "Cloned TF"), "Rename(TASKFORCE)"); }), "Rename(TASKFORCE)");
		Check(run("Move tf", [&](Map & m) { m.Move(Kind::TASKFORCE, cloned_tf, -2); }), "Move(TASKFORCE)");
		Check(run("Remove tf", [&](Map & m) {
			Check(m.Remove(Kind::TASKFORCE, cloned_tf), "Remove cloned_tf");
			Check(m.Remove(Kind::TASKFORCE, new_tf), "Remove new_tf");
		}), "Remove temp taskforces");
		Snapshot after = snap_now();
		Verify_Refs_Preserved(before, after, {}, "TaskForce lifecycle preserves all refs");
	}

	// --- 4. AI_TRIGGER: Add, Put (each field), Clone, Rename, Move, Remove ---
	std::string new_ai, cloned_ai;
	{
		Snapshot before = snap_now();
		Check(run("Add ai", [&](Map & m) { new_ai = m.Add(Kind::AI_TRIGGER, "Fresh AI"); }), "Add(AI_TRIGGER)");
		Check(run("Edit ai", [&](Map & m) {
			auto a = m.Get_AITrigger(new_ai);
			Check(a.has_value() && a->Enabled && a->House == "<all>", "Get_AITrigger new defaults");
			a->Team = "TM_ALPHA";
			a->SecondTeam = "TM_BETA";
			a->House = "Mutants";
			a->Object = "GAPOWR";
			a->TechLevel = 3;
			a->Condition = 1;
			a->Number = 4;
			a->Compare = 3;
			a->Weight = "60.000000";
			a->Lowest = "20.000000";
			a->Highest = "80.000000";
			a->Skirmish = false;
			a->BaseDefense = true;
			a->Side = 1;
			a->Easy = false;
			a->Medium = true;
			a->Hard = false;
			a->Enabled = false;
			Check(m.Put(*a), "Put(AITrigger)");
		}), "Put(AITrigger)");
		Check(run("Clone ai", [&](Map & m) { cloned_ai = m.Clone(Kind::AI_TRIGGER, new_ai); }), "Clone(AI_TRIGGER)");
		Check(run("Rename ai", [&](Map & m) { Check(m.Rename(Kind::AI_TRIGGER, cloned_ai, "Cloned AI"), "Rename(AI_TRIGGER)"); }), "Rename(AI_TRIGGER)");
		Check(run("Move ai", [&](Map & m) { m.Move(Kind::AI_TRIGGER, cloned_ai, -2); }), "Move(AI_TRIGGER)");
		Check(run("Remove ai", [&](Map & m) {
			Check(m.Remove(Kind::AI_TRIGGER, cloned_ai), "Remove cloned_ai");
			Check(m.Remove(Kind::AI_TRIGGER, new_ai), "Remove new_ai");
		}), "Remove temp aitriggers");
		Snapshot after = snap_now();
		Verify_Refs_Preserved(before, after, {}, "AITrigger lifecycle preserves all refs");
	}

	// --- 5. VARIABLE: Add, Put, Clone, Rename, Remove ---
	std::string new_var, cloned_var;
	{
		Snapshot before = snap_now();
		Check(run("Add var", [&](Map & m) { new_var = m.Add(Kind::VARIABLE, "FlagTwo"); }), "Add(VARIABLE)");
		Check(new_var == "2", "first free variable index is 2");
		Check(run("Edit var", [&](Map & m) {
			auto v = m.Get_Variable(2);
			Check(v.has_value() && v->Name == "FlagTwo" && v->Initial == 0, "Get_Variable");
			v->Initial = -42;
			Check(m.Put(*v), "Put(Variable)");
		}), "Put(Variable)");
		Check(run("Clone var", [&](Map & m) { cloned_var = m.Clone(Kind::VARIABLE, new_var); }), "Clone(VARIABLE)");
		Check(cloned_var == "3", "cloned variable gets index 3");
		Check(run("Rename var", [&](Map & m) { Check(m.Rename(Kind::VARIABLE, cloned_var, "FlagThree"), "Rename(VARIABLE)"); }), "Rename(VARIABLE)");
		Check(run("Remove var", [&](Map & m) {
			Check(m.Remove(Kind::VARIABLE, cloned_var), "Remove cloned_var");
			Check(m.Remove(Kind::VARIABLE, new_var), "Remove new_var");
		}), "Remove temp variables");
		Snapshot after = snap_now();
		Verify_Refs_Preserved(before, after, {}, "Variable lifecycle preserves all refs");
	}

	// --- 6. TRIGGER & TAG: Add, Put, Clone (no attachments!), Rename, Move (remaps short action refs!), Remove ---
	std::string new_tr, cloned_tr, new_tag;
	{
		Snapshot before = snap_now();
		Check(run("Add trigger", [&](Map & m) {
			new_tr = m.Add(Kind::TRIGGER, "Fresh Trig");
			Check(m.Tags_Of(new_tr).size() == 1, "Add(TRIGGER) creates its tag");
		}), "Add(TRIGGER)");
		Check(run("Clone trigger", [&](Map & m) {
			cloned_tr = m.Clone(Kind::TRIGGER, "TR_ALPHA");
			Check(m.Tags_Of(cloned_tr).size() == 2, "Clone(TRIGGER) clones its tags");
			// Must NOT clone cell, object, or team attachments!
			for (Reference const & ref : m.References(Kind::TRIGGER, cloned_tr)) {
				Check(ref.From == Reference::By::TAG, "cloned trigger has no cell/object/team attachments");
			}
		}), "Clone(TRIGGER)");
		Check(run("Rename trigger", [&](Map & m) { Check(m.Rename(Kind::TRIGGER, new_tr, "Renamed Trig"), "Rename(TRIGGER)"); }), "Rename(TRIGGER)");
		// Move TR_BETA up before TR_ALPHA -> short action ref in TR_GAMMA (action 0 -> TR_ALPHA at 0) must follow to 1!
		Check(run("Move trigger", [&](Map & m) { m.Move(Kind::TRIGGER, "TR_BETA", -1); }), "Move(TRIGGER)");
		Snapshot after_move = snap_now();
		Verify_Refs_Preserved(before, after_move, {}, "Move(TRIGGER) preserves short trigger ref");
		Check(after_move.Triggers["TR_GAMMA"].Actions[0].Get(2) == "1", "TR_GAMMA short ref to TR_ALPHA moved 0 -> 1");

		// Move TG_BETA up before TG_ALPHA -> short tag ref in TR_GAMMA (action 1 -> TG_BETA at 1) must follow to 0!
		Check(run("Move tag", [&](Map & m) { m.Move(Kind::TAG, "TG_BETA", -1); }), "Move(TAG)");
		Snapshot after_tag_move = snap_now();
		Verify_Refs_Preserved(before, after_tag_move, {}, "Move(TAG) preserves short tag ref");
		Check(after_tag_move.Triggers["TR_GAMMA"].Actions[1].Get(2) == "0", "TR_GAMMA short ref to TG_BETA moved 1 -> 0");

		// Standalone Tag Add/Rename/Clone/Remove.
		Check(run("Tag ops", [&](Map & m) {
			new_tag = m.Add(Kind::TAG, "Loose Tag");
			Check(m.Rename(Kind::TAG, new_tag, "Renamed Tag"), "Rename(TAG)");
			std::string c = m.Clone(Kind::TAG, new_tag);
			Check(!c.empty() && m.Remove(Kind::TAG, c) && m.Remove(Kind::TAG, new_tag), "Clone/Remove(TAG)");
			Check(m.Remove(Kind::TRIGGER, cloned_tr) && m.Remove(Kind::TRIGGER, new_tr), "Remove temp triggers");
		}), "Tag & Trigger cleanup");
		Snapshot after = snap_now();
		Verify_Refs_Preserved(before, after, {}, "Trigger/Tag lifecycle preserves all refs");
	}

	// --- 7. HOUSE: Add, Set_Field, Clone, Rename (all refs follow, Spawn1 untouched!), Move (remaps numbers!) ---
	std::string new_house, cloned_house;
	{
		Snapshot before = snap_now();
		Check(run("Add house", [&](Map & m) { new_house = m.Add(Kind::HOUSE, "Rebels"); }), "Add(HOUSE)");
		Check(new_house == "Rebels", "Add(HOUSE) returns name");
		Check(run("Edit house", [&](Map & m) {
			Check(m.Set_Field(Kind::HOUSE, "Rebels", "Credits", "75"), "Set_Field House Credits");
			Check(m.Set_Field(Kind::HOUSE, "Rebels", "IQ", "3"), "Set_Field House IQ");
			Check(m.Set_Field(Kind::HOUSE, "Rebels", "Color", "Blue"), "Set_Field House Color");
			Check(m.Get_Field(Kind::HOUSE, "Rebels", "Credits") == "75", "Get_Field House Credits");
		}), "Set_Field House");
		Check(run("Clone house", [&](Map & m) { cloned_house = m.Clone(Kind::HOUSE, "Rebels"); }), "Clone(HOUSE)");
		Check(cloned_house == "Rebels 2", "Clone(HOUSE) generates unique name");

		// Rename Mutants -> Forgotten: must update [Houses], section, Allies, [Basic] Player, Triggers, Teams, AITriggerTypes, Objects, NOT [Spawn1]!
		Check(run("Rename house", [&](Map & m) { Check(m.Rename(Kind::HOUSE, "Mutants", "Forgotten"), "Rename(HOUSE)"); }), "Rename(HOUSE)");
		{
			Document const & d = proj.Text();
			Check(!d.Has("Mutants") && d.Has("Forgotten"), "house section moved");
			Check(d.Get("Basic", "Player") == "Forgotten", "[Basic] Player followed house rename");
			Check(d.Get("GDI", "Allies") == "GDI,Forgotten", "[GDI] Allies followed house rename");
			Check(d.Get("Forgotten", "Allies") == "Forgotten,GDI", "[Forgotten] own Allies followed house rename");
			Check(d.Get("Cabal", "Allies") == "Cabal,Forgotten", "[Cabal] Allies followed house rename");
			Check(d.Get("Spawn1", "Allies") == "Mutants,Cabal", "[Spawn1] untouched by house rename");
			Check(d.Get("TM_ALPHA", "House") == "Forgotten", "Team House followed house rename");
			Document copy(d.Bytes());
			Map m(copy, base);
			Check(m.Get_Trigger("TR_ALPHA")->House == "Forgotten", "Trigger House followed house rename");
			Check(m.Get_AITrigger("AI_ALPHA")->House == "Forgotten", "AITrigger House followed house rename");
			auto objs = m.Objects();
			bool unit_ok = false, bldg_ok = false, air_ok = false;
			for (MapObject const & o : objs) {
				if (o.Section == "Units" && o.Key == "0" && o.House == "Forgotten") unit_ok = true;
				if (o.Section == "Structures" && o.Key == "0" && o.House == "Forgotten") bldg_ok = true;
				if (o.Section == "Aircraft" && o.Key == "0" && o.House == "Forgotten") air_ok = true;
			}
			Check(unit_ok && bldg_ok && air_ok, "Units, Structures, and Aircraft followed house rename");
			// Case-only rename works too!
			Check(m.Rename(Kind::HOUSE, "Forgotten", "FORGOTTEN"), "case-only house rename succeeds");
		}

		// Move Cabal up before Forgotten -> indices 4 and 5 swap; events, actions, script 20, and ActsLike must all follow, Spawn 50 and -4 untouched!
		Snapshot before_move = snap_now();
		Check(run("Move house", [&](Map & m) { m.Move(Kind::HOUSE, "Cabal", -1); }), "Move(HOUSE)");
		Snapshot after_move = snap_now();
		Verify_Refs_Preserved(before_move, after_move, {}, "Move(HOUSE) keeps all house numbers pointing at same houses");
		Check(after_move.Triggers["TR_ALPHA"].Events[0].Get(2) == "5", "Event house number shifted 4 -> 5");
		Check(after_move.Triggers["TR_BETA"].Events[0].Get(2) == "50", "Spawn house 50 untouched by Move(HOUSE)");
		Check(after_move.Triggers["TR_BETA"].Events[1].Get(2) == "-4", "Any human -4 untouched by Move(HOUSE)");
		Check(after_move.Triggers["TR_GAMMA"].Events[1].Get(2) == "4", "Event house number shifted 5 -> 4");
		Check(after_move.Triggers["TR_GAMMA"].Actions[2].Get(2) == "5", "Action house number shifted 4 -> 5");
		Check(after_move.Scripts["SC_ALPHA"].Steps[4].Get(1) == "5", "Script 20 house number shifted 4 -> 5");
		Check(after_move.Scripts["SC_ALPHA"].Steps[5].Get(1) == "50", "Script 20 spawn house 50 untouched");
		Check(after_move.Scripts["SC_BETA"].Steps[3].Get(1) == "4", "Script 20 house number shifted 5 -> 4");
		Check(after_move.Houses["Cabal"]["ActsLike"] == "5", "ActsLike shifted 4 -> 5");
		Check(after_move.Houses["Forgotten"]["ActsLike"] == "5", "ActsLike shifted 4 -> 5");

		Check(run("Remove temp houses", [&](Map & m) {
			Check(m.Remove(Kind::HOUSE, cloned_house), "Remove cloned_house");
			Check(m.Remove(Kind::HOUSE, new_house), "Remove new_house");
		}), "Remove temp houses");
	}

	// --- 8. Destructive Remove checks (Trigger with tags, Team referenced everywhere, Script referenced in script 17, Waypoint, Variable, House) ---
	{
		// Remove Waypoint 12 -> clears event 34 (-1), action 17 (-1), action 80 slot 7 ("0"), script 3 (-1), team Waypoint key removed!
		Check(run("Remove waypoint 12", [&](Map & m) { Check(m.Remove(Kind::WAYPOINT, "12"), "Remove(WAYPOINT, 12)"); }), "Remove(WAYPOINT)");
		Document copy(proj.Text().Bytes());
		Map m(copy, base);
		Check(!m.Get_Waypoint(12).has_value() && m.References(Kind::WAYPOINT, "12").empty(), "Waypoint 12 gone with 0 refs");
		Check(m.Get_Trigger("TR_ALPHA")->Events[2].Get(2) == "-1", "Event 34 cleared to -1");
		Check(m.Get_Trigger("TR_ALPHA")->Actions[3].Get(7) == "0", "Action 80 waypoint letter cleared to 0");
		Check(m.Get_Trigger("TR_BETA")->Actions[3].Get(2) == "-1", "Action 17 waypoint num cleared to -1");
		Check(m.Get_Script("SC_ALPHA")->Steps[0].Get(1) == "-1", "Script 3 waypoint cleared to -1");
		Check(m.Get_Field(Kind::TEAM, "TM_ALPHA", "Waypoint").empty(), "Team Waypoint key removed");
	}
	{
		// Remove Trigger TR_ALPHA -> takes TG_ALPHA & TG_EXTRA with it, frees cell 20030, unit 0 (None), structure 0 (None), team Tag key, actions!
		Check(run("Remove trigger TR_ALPHA", [&](Map & m) { Check(m.Remove(Kind::TRIGGER, "TR_ALPHA"), "Remove(TRIGGER, TR_ALPHA)"); }), "Remove(TRIGGER)");
		Document copy(proj.Text().Bytes());
		Map m(copy, base);
		Check(!m.Has(Kind::TRIGGER, "TR_ALPHA") && !m.Has(Kind::TAG, "TG_ALPHA") && !m.Has(Kind::TAG, "TG_EXTRA"),
			"Remove(TRIGGER) removed trigger and all its tags");
		Check(m.Has(Kind::TAG, "TG_BETA"), "unrelated tag survived");
		Check(m.References(Kind::TRIGGER, "TR_ALPHA").empty(), "0 refs left to removed trigger");
		Check(m.Get_Field(Kind::TEAM, "TM_ALPHA", "Tag").empty(), "team Tag key removed");
		// TR_GAMMA action 0 was code=2,0 (pointing to TR_ALPHA which was at 1) -> now code=0, val=0!
		auto g = m.Get_Trigger("TR_GAMMA");
		Check(g->Actions[0].Get(1) == "0" && g->Actions[0].Get(2) == "0", "action ref to removed trigger became code=0, val=0");
		// Cell 20030 removed, cell 25040 intact.
		auto cts = m.Cell_Tags();
		Check(cts.size() == 1 && cts[0].Tag == "TG_BETA", "CellTag of removed trigger freed");
		// Unit 0 and Structure 0 tags became "None" in raw text, empty in Objects().
		Check(copy.Get("Units", "0")->find(",None,") != std::string::npos, "Unit tag field became None");
		Check(copy.Get("Structures", "0")->find(",None,") != std::string::npos, "Structure tag field became None");
	}
	{
		// Remove Team TM_ALPHA -> script 18 becomes -1, action 101 (code=4) becomes 4,-1 keeping frames=45, action 4 becomes 0,0, AITrigger becomes <none>!
		Check(run("Remove team TM_ALPHA", [&](Map & m) { Check(m.Remove(Kind::TEAM, "TM_ALPHA"), "Remove(TEAM, TM_ALPHA)"); }), "Remove(TEAM)");
		Document copy(proj.Text().Bytes());
		Map m(copy, base);
		Check(!m.Has(Kind::TEAM, "TM_ALPHA") && m.References(Kind::TEAM, "TM_ALPHA").empty(), "TM_ALPHA gone with 0 refs");
		auto tb = m.Get_Trigger("TR_BETA");
		Check(tb->Actions[0].Get(1) == "0" && tb->Actions[0].Get(2) == "0", "short action 4 ref to removed team -> 0,0");
		Check(tb->Actions[2].Get(1) == "4" && tb->Actions[2].Get(2) == "-1" && tb->Actions[2].Get(7) == "45",
			"action 101 (code=4) ref to removed team -> code=4, -1, frames=45 kept");
		Check(m.Get_Script("SC_BETA")->Steps[2].Get(1) == "-1", "script 18 ref to removed team -> -1");
		Check(m.Get_AITrigger("AI_ALPHA")->Team.empty(), "AITrigger Team1 cleared to <none>");
		// AFTERTEAM0 must STILL resolve accurately after TM_ALPHA removal (now at index 3)!
		Check(m.Number(Kind::TEAM, "AFTERTEAM0") == 3, "AFTERTEAM0 now at index 3");
		Check(m.Get_Script("SC_ALPHA")->Steps[3].Get(1) == "3", "script 18 AFTERTEAM0 remapped to 3");
		Check(tb->Actions[1].Get(2) == "3", "action 4 AFTERTEAM0 remapped to 3");
	}
	{
		// Remove Script SC_BETA -> TM_BETA loses Script key, SC_ALPHA step 1 (script 17) becomes -1!
		Check(run("Remove script SC_BETA", [&](Map & m) { Check(m.Remove(Kind::SCRIPT, "SC_BETA"), "Remove(SCRIPT, SC_BETA)"); }), "Remove(SCRIPT)");
		Document copy(proj.Text().Bytes());
		Map m(copy, base);
		Check(!m.Has(Kind::SCRIPT, "SC_BETA") && m.References(Kind::SCRIPT, "SC_BETA").empty(), "SC_BETA gone with 0 refs");
		Check(m.Get_Field(Kind::TEAM, "TM_BETA", "Script").empty(), "TM_BETA lost Script key");
		Check(m.Get_Script("SC_ALPHA")->Steps[1].Get(1) == "-1", "script 17 ref to removed script -> -1");
	}
	{
		// Remove Variable 0 -> TR_BETA event 2, TR_GAMMA action 3, SC_ALPHA step 6 become -1!
		Check(run("Remove variable 0", [&](Map & m) { Check(m.Remove(Kind::VARIABLE, "0"), "Remove(VARIABLE, 0)"); }), "Remove(VARIABLE)");
		Document copy(proj.Text().Bytes());
		Map m(copy, base);
		Check(!m.Has(Kind::VARIABLE, "0") && m.References(Kind::VARIABLE, "0").empty(), "Variable 0 gone with 0 refs");
		Check(m.Get_Trigger("TR_BETA")->Events[2].Get(2) == "-1", "Event 36 local 0 -> -1");
		Check(m.Get_Trigger("TR_GAMMA")->Actions[3].Get(2) == "-1", "Action 56 local 0 -> -1");
		Check(m.Get_Script("SC_ALPHA")->Steps[6].Get(1) == "-1", "Script 39 local 0 -> -1");
	}
	{
		// Remove House Cabal -> Forgotten moves from 5 -> 4; Cabal refs cleared, Forgotten refs remapped to 4!
		Check(run("Remove house Cabal", [&](Map & m) { Check(m.Remove(Kind::HOUSE, "Cabal"), "Remove(HOUSE, Cabal)"); }), "Remove(HOUSE)");
		Document copy(proj.Text().Bytes());
		Map m(copy, base);
		Check(!m.Has(Kind::HOUSE, "Cabal") && m.References(Kind::HOUSE, "Cabal").empty(), "Cabal gone with 0 refs");
		Check(m.Number(Kind::HOUSE, "Forgotten") == 4, "Forgotten shifted 5 -> 4");
		Check(m.Get_Trigger("TR_BETA")->House.empty(), "TR_BETA house cleared to <none>");
		Check(m.Get_Trigger("TR_GAMMA")->Events[1].Get(2) == "-1", "Event 44 Cabal -> -1");
		Check(m.Get_Trigger("TR_GAMMA")->Actions[2].Get(2) == "4", "Action 14 Forgotten shifted 5 -> 4");
		Check(m.Get_Field(Kind::TEAM, "TM_BETA", "House").empty(), "TM_BETA lost House key");
		Check(m.Get_AITrigger("AI_BETA")->House == "<none>", "AI_BETA house -> <none>");
		Check(m.Get_Field(Kind::HOUSE, "Forgotten", "ActsLike") == "4", "Forgotten ActsLike shifted 5 -> 4");
		Check(m.Get_Script("SC_ALPHA")->Steps[4].Get(1) == "4", "SC_ALPHA Forgotten shifted 5 -> 4");
		Check(m.Get_Script("SC_ALPHA")->Steps[5].Get(1) == "50", "SC_ALPHA spawn 50 untouched");
	}

	// --- 9. Undo EVERYTHING back to the exact original bytes, and Redo back! ---
	std::string const final_bytes = proj.Text().Bytes();
	int undos = 0;
	while (proj.Undo()) ++undos;
	Check(undos > 15 && proj.Text().Bytes() == orig, "full Undo stack restores exact original bytes");
	Check(!proj.Is_Unsaved() && !proj.Is_Ahead_Of_Battle(), "full Undo returns to clean saved/battle state");
	int redos = 0;
	while (proj.Redo()) ++redos;
	Check(redos == undos && proj.Text().Bytes() == final_bytes, "full Redo stack restores exact final bytes");
}

void Test_Team_Script_And_Undeclared_House_Order()
{
	// Engine order (scenario.cpp:2942, 2971, 3042-3068; teamtype.cpp:716, 759-760; ccini.cpp:1303-1319):
	// - Scripts: Base.Scripts -> map teams' Script= in [TeamTypes] order (including dangling names without section) -> rest of [ScriptTypes].
	// - TaskForces: Base.TaskForces -> map teams' TaskForce= in [TeamTypes] order -> rest of [TaskForces].
	// - Houses: Base.Houses -> [Houses] -> undeclared [Basic] Player -> undeclared team House= in [TeamTypes] order.
	Base base;
	base.Houses = {"GDI", "Nod"};
	base.Scripts = {"BASE_SC0"};
	base.TaskForces = {"BASE_TF0"};
	base.Teams = {"BASE_TM0"};
	base.TeamsAfterMap = {"AFTER_TM0"};

	std::string const src =
		"[Basic]\r\n"
		"NewINIFormat=4\r\n"
		"Player=PlayerHouse\r\n"
		"\r\n"
		"[Houses]\r\n"
		"0=GDI\r\n"
		"1=Nod\r\n"
		"2=DeclaredHouse\r\n"
		"\r\n"
		"[DeclaredHouse]\r\n"
		"ActsLike=4\r\n"
		"\r\n"
		"[TeamTypes]\r\n"
		"0=TM1\r\n"
		"1=TM2\r\n"
		"2=TM3\r\n"
		"\r\n"
		"[TM1]\r\n"
		"Name=Team 1\r\n"
		"House=TeamHouseA\r\n"
		"Script=DANGLING_SC\r\n"
		"TaskForce=TF_SECOND\r\n"
		"\r\n"
		"[TM2]\r\n"
		"Name=Team 2\r\n"
		"House=TeamHouseB\r\n"
		"Script=SC_THIRD\r\n"
		"TaskForce=TF_FIRST\r\n"
		"\r\n"
		"[TM3]\r\n"
		"Name=Team 3\r\n"
		"House=Spawn1\r\n"
		"\r\n"
		"[TaskForces]\r\n"
		"0=TF_FIRST\r\n"
		"1=TF_SECOND\r\n"
		"\r\n"
		"[TF_FIRST]\r\nName=TF1\r\nGroup=-1\r\n\r\n"
		"[TF_SECOND]\r\nName=TF2\r\nGroup=-1\r\n\r\n"
		"[ScriptTypes]\r\n"
		"0=SC_FIRST\r\n"
		"1=SC_SECOND\r\n"
		"2=SC_THIRD\r\n"
		"\r\n"
		"[SC_FIRST]\r\n"
		"Name=First\r\n"
		"0=17,2\r\n"	// points to SC_THIRD (idx 2: BASE_SC0=0, DANGLING_SC=1, SC_THIRD=2, SC_FIRST=3, SC_SECOND=4)
		"1=17,4\r\n"	// points to SC_SECOND (idx 4)
		"2=17,1\r\n"	// points to DANGLING_SC (idx 1)
		"3=20,3\r\n"	// points to PlayerHouse (idx 3: GDI=0, Nod=1, DeclaredHouse=2, PlayerHouse=3, TeamHouseA=4, TeamHouseB=5)
		"4=20,4\r\n"	// points to TeamHouseA (idx 4)
		"5=20,5\r\n"	// points to TeamHouseB (idx 5)
		"\r\n"
		"[SC_SECOND]\r\n"
		"Name=Second\r\n"
		"0=17,3\r\n"	// points to SC_FIRST (idx 3)
		"\r\n"
		"[SC_THIRD]\r\n"
		"Name=Third\r\n"
		"0=17,4\r\n"	// points to SC_SECOND (idx 4)
		"\r\n"
		"[Triggers]\r\n"
		"T1=GDI,<none>,T1,0,1,1,1,0\r\n\r\n"
		"[Events]\r\n"
		"T1=2,1,0,4,1,0,5\r\n\r\n"
		"[Actions]\r\n"
		"T1=1,14,0,3,0,0,0,0,A\r\n";

	Document doc(src);
	Map map(doc, base);

	// Verify exact engine order for SCRIPT, TASKFORCE, and HOUSE!
	Check(map.Number(Kind::SCRIPT, "BASE_SC0") == 0
		&& map.Number(Kind::SCRIPT, "DANGLING_SC") == 1
		&& map.Number(Kind::SCRIPT, "SC_THIRD") == 2
		&& map.Number(Kind::SCRIPT, "SC_FIRST") == 3
		&& map.Number(Kind::SCRIPT, "SC_SECOND") == 4,
		"SCRIPT engine order: Base -> TeamTypes Script= (incl. dangling) -> rest of [ScriptTypes]");
	Check(map.By_Number(Kind::SCRIPT, 1) == "DANGLING_SC" && map.By_Number(Kind::SCRIPT, 2) == "SC_THIRD",
		"SCRIPT By_Number matches engine order");

	Check(map.Number(Kind::TASKFORCE, "BASE_TF0") == 0
		&& map.Number(Kind::TASKFORCE, "TF_SECOND") == 1
		&& map.Number(Kind::TASKFORCE, "TF_FIRST") == 2,
		"TASKFORCE engine order: Base -> TeamTypes TaskForce= -> rest of [TaskForces]");

	Check(map.Number(Kind::HOUSE, "GDI") == 0 && map.Number(Kind::HOUSE, "Nod") == 1
		&& map.Number(Kind::HOUSE, "DeclaredHouse") == 2
		&& map.Number(Kind::HOUSE, "PlayerHouse") == 3
		&& map.Number(Kind::HOUSE, "TeamHouseA") == 4
		&& map.Number(Kind::HOUSE, "TeamHouseB") == 5
		&& map.Number(Kind::HOUSE, "Spawn1") == -1,
		"HOUSE engine order: Base -> [Houses] -> [Basic] Player -> TeamTypes House= (skipping Spawn1)");

	// 1. Change TM3's Script= from empty to SC_SECOND -> SC_SECOND jumps from 4 -> 3, SC_FIRST shifts 3 -> 4!
	{
		Snapshot before = Take_Snapshot(map);
		Check(map.Set_Field(Kind::TEAM, "TM3", "Script", "SC_SECOND"), "Set_Field Team Script=SC_SECOND");
		Check(map.Number(Kind::SCRIPT, "SC_SECOND") == 3 && map.Number(Kind::SCRIPT, "SC_FIRST") == 4,
			"setting TM3 Script=SC_SECOND promoted SC_SECOND before SC_FIRST");
		Verify_Refs_Preserved(before, Take_Snapshot(map), {}, "Set_Field Team Script= rewrote script 17 refs");
		Check(map.Get_Script("SC_FIRST")->Steps[1].Get(1) == "3", "SC_FIRST step 1 (SC_SECOND) updated 4 -> 3");
		Check(map.Get_Script("SC_SECOND")->Steps[0].Get(1) == "4", "SC_SECOND step 0 (SC_FIRST) updated 3 -> 4");
	}

	// 2. Move TM2 above TM1 -> swaps DANGLING_SC/SC_THIRD AND swaps TeamHouseA/TeamHouseB!
	{
		Snapshot before = Take_Snapshot(map);
		map.Move(Kind::TEAM, "TM2", -1);
		Check(map.Number(Kind::SCRIPT, "SC_THIRD") == 1 && map.Number(Kind::SCRIPT, "DANGLING_SC") == 2,
			"Move(TEAM) swapped SC_THIRD and DANGLING_SC");
		Check(map.Number(Kind::HOUSE, "TeamHouseB") == 4 && map.Number(Kind::HOUSE, "TeamHouseA") == 5,
			"Move(TEAM) swapped undeclared TeamHouseB and TeamHouseA");
		Verify_Refs_Preserved(before, Take_Snapshot(map), {}, "Move(TEAM) rewrote both script 17 and undeclared house refs");
		Check(map.Get_Field(Kind::HOUSE, "DeclaredHouse", "ActsLike") == "5", "ActsLike followed TeamHouseA 4 -> 5");
	}

	// 3. Add a declared house -> inserts at index 3, shifting PlayerHouse(3->4), TeamHouseB(4->5), TeamHouseA(5->6)!
	{
		Snapshot before = Take_Snapshot(map);
		Check(map.Add(Kind::HOUSE, "NewDeclared") == "NewDeclared", "Add(HOUSE) declared house");
		Check(map.Number(Kind::HOUSE, "NewDeclared") == 3 && map.Number(Kind::HOUSE, "PlayerHouse") == 4
			&& map.Number(Kind::HOUSE, "TeamHouseB") == 5 && map.Number(Kind::HOUSE, "TeamHouseA") == 6,
			"Add(HOUSE) shifted undeclared houses by +1");
		Verify_Refs_Preserved(before, Take_Snapshot(map), {}, "Add(HOUSE) rewrote refs to undeclared houses");
	}

	// 4. Clear TM1's Script= (was DANGLING_SC) -> DANGLING_SC disappears (step 2 becomes -1), SC_SECOND/SC_FIRST shift down!
	{
		Snapshot before = Take_Snapshot(map);
		Check(map.Set_Field(Kind::TEAM, "TM1", "Script", ""), "clear TM1 Script=DANGLING_SC");
		Check(map.Number(Kind::SCRIPT, "DANGLING_SC") == -1, "DANGLING_SC removed from script numbering");
		Check(map.Get_Script("SC_FIRST")->Steps[2].Get(1) == "-1", "script 17 to cleared DANGLING_SC became -1");
		Verify_Refs_Preserved(before, Take_Snapshot(map), {"sc:SC_FIRST:2:sc"}, "clearing dangling Script= remapped remaining scripts");
	}

	// 5. Remove TM2 (the only team naming SC_THIRD and TeamHouseB) -> SC_THIRD moves back to [ScriptTypes] end, TeamHouseB disappears!
	{
		Snapshot before = Take_Snapshot(map);
		Check(map.Remove(Kind::TEAM, "TM2"), "Remove(TEAM, TM2)");
		Check(map.Number(Kind::SCRIPT, "SC_SECOND") == 1 && map.Number(Kind::SCRIPT, "SC_FIRST") == 2 && map.Number(Kind::SCRIPT, "SC_THIRD") == 3,
			"removing TM2 moved SC_THIRD back to [ScriptTypes] order");
		Check(map.Number(Kind::HOUSE, "TeamHouseB") == -1 && map.Number(Kind::HOUSE, "TeamHouseA") == 5,
			"removing TM2 removed undeclared TeamHouseB and shifted TeamHouseA 6 -> 5");
		Verify_Refs_Preserved(before, Take_Snapshot(map), {"sc:SC_FIRST:5:h", "ev:T1:1:house"}, "Remove(TEAM) rewrote script 17 and undeclared houses");
		Check(map.Get_Script("SC_FIRST")->Steps[5].Get(1) == "-1", "script 20 to vanished TeamHouseB became -1");
		Check(map.Get_Trigger("T1")->Events[1].Get(2) == "-2", "an entry event of vanished TeamHouseB names no house instead of any house");
	}

	// 6. Verify real fsnod09.map and tunnel.map order (embedded minimal replicas always run; full corpus files also checked in Test_Corpus).
	{
		std::string const tunnel_replica =
			"[Basic]\r\nNewINIFormat=4\r\n\r\n"
			"[TeamTypes]\r\n0=0A3E5060\r\n\r\n"
			"[0A3E5060]\r\nName=TunnelTeam\r\nHouse=Neutral\r\nScript=0A3E6DF0\r\n\r\n"
			"[ScriptTypes]\r\n0=UNREF_FIRST\r\n1=0A3E6DF0\r\n\r\n"
			"[UNREF_FIRST]\r\nName=Unref\r\n0=17,1\r\n\r\n"
			"[0A3E6DF0]\r\nName=Used\r\n0=3,0\r\n";
		Document tdoc(tunnel_replica);
		Map tmap(tdoc, base);
		Check(tmap.Number(Kind::SCRIPT, "0A3E6DF0") == 1 && tmap.Number(Kind::SCRIPT, "UNREF_FIRST") == 2,
			"tunnel.map pattern: team-referenced 0A3E6DF0 precedes unreferenced first [ScriptTypes] entry");
		Check(tmap.Number(Kind::HOUSE, "Neutral") == 2, "tunnel.map pattern: undeclared team House=Neutral appended");
	}
}

void Test_Free_Id_And_Every_Field()
{
	// Case-insensitive free ID collision check across Base, TeamsAfterMap, sections, keys, and list values.
	Base base = Make_Base();
	base.Teams.push_back("01000000");
	base.TeamsAfterMap.push_back("01000005");
	base.Scripts.push_back("0100000a"); // lowercase must still block 0100000A

	std::string const src =
		"[Basic]\r\nNewINIFormat=4\r\n01000002=key_collision\r\n\r\n"
		"[01000001]\r\nX=1\r\n\r\n"
		"[TaskForces]\r\n0=01000003\r\n\r\n"
		"[01000003]\r\nName=TF\r\nGroup=-1\r\n\r\n"
		"[Triggers]\r\n01000004=GDI,<none>,T,0,1,1,1,0\r\n\r\n"
		"[TeamTypes]\r\n0=AFTERTEAM0\r\n\r\n"
		"[AFTERTEAM0]\r\nName=Override AfterMap\r\n\r\n"
		"[ScriptTypes]\r\n0=SC_REF\r\n\r\n"
		"[SC_REF]\r\nName=Ref\r\n0=18,2\r\n"; // points to AFTERTEAM0 currently overridden at map index 2

	Document doc(src);
	Map map(doc, base);
	std::string const first_free = map.Add(Kind::TAG, "First Free");
	Check(first_free == "01000006", "Next_Free_Id skips Base, TeamsAfterMap, sections, keys, and list values");

	// Fill 01000007..01000009 and confirm 0100000a in Base.Scripts blocks 0100000A -> picks 0100000B.
	Check(map.Add(Kind::TAG, "t7") == "01000007", "free id 01000007");
	Check(map.Add(Kind::TAG, "t8") == "01000008", "free id 01000008");
	Check(map.Add(Kind::TAG, "t9") == "01000009", "free id 01000009");
	Check(map.Add(Kind::TAG, "tB") == "0100000B", "lowercase 0100000a in Base blocks 0100000A");

	// Removing local override of TeamsAfterMap entry AFTERTEAM0 keeps it in Base.TeamsAfterMap and remaps script 18!
	// Before remove: Base.Teams = [BASETEAM0(0), BASETEAM1(1), 01000000(2)], Map = [AFTERTEAM0(3)], AfterMap = [AFTERTEAM1(4), 01000005(5)]
	// Add a map team TM_NEW so AFTERTEAM0 moves past TM_NEW when its local override is removed!
	std::string const tm_new = map.Add(Kind::TEAM, "Map Team");
	Check(map.Number(Kind::TEAM, "AFTERTEAM0") == 3 && map.Number(Kind::TEAM, tm_new) == 4, "overridden AFTERTEAM0 at 3, TM_NEW at 4");
	auto sc = map.Get_Script("SC_REF");
	sc->Steps[0].Set(1, "3");
	Check(map.Put(*sc), "set SC_REF step 0 to AFTERTEAM0 (3)");
	Check(map.Remove(Kind::TEAM, "AFTERTEAM0"), "remove local override of AFTERTEAM0");
	Check(!map.Has(Kind::TEAM, "AFTERTEAM0") && map.Number(Kind::TEAM, "AFTERTEAM0") == 4,
		"AFTERTEAM0 reverted to TeamsAfterMap at index 4 after TM_NEW(3)");
	Check(map.Get_Script("SC_REF")->Steps[0].Get(1) == "4",
		"removing local override of TeamsAfterMap team remapped script 18 to its TeamsAfterMap index");

	// Change EVERY single field of Trigger one by one, checking only 1 line changes each time.
	std::string const tid = map.Add(Kind::TRIGGER, "AllFields");
	Trigger tr = *map.Get_Trigger(tid);
	auto check_tr_field = [&](auto && mut, char const * lbl) {
		std::string const b = doc.Bytes();
		mut(tr);
		Check(map.Put(tr) && Count_Different_Lines(b, doc.Bytes()) == 1, lbl);
		Check(*map.Get_Trigger(tid) == tr, lbl);
	};
	check_tr_field([](Trigger & x) { x.House = "Nod"; }, "Trigger::House single-line edit");
	check_tr_field([](Trigger & x) { x.Linked = "01000004"; }, "Trigger::Linked single-line edit");
	check_tr_field([](Trigger & x) { x.Name = "Renamed AllFields"; }, "Trigger::Name single-line edit");
	check_tr_field([](Trigger & x) { x.Disabled = true; }, "Trigger::Disabled single-line edit");
	check_tr_field([](Trigger & x) { x.Easy = false; }, "Trigger::Easy single-line edit");
	check_tr_field([](Trigger & x) { x.Medium = false; }, "Trigger::Medium single-line edit");
	check_tr_field([](Trigger & x) { x.Hard = false; }, "Trigger::Hard single-line edit");
	check_tr_field([](Trigger & x) { x.Inherit = true; }, "Trigger::Inherit single-line edit");
	check_tr_field([](Trigger & x) { x.Events.push_back(Step{{"13", "0", "30"}}); }, "Trigger::Events single-line edit");
	check_tr_field([](Trigger & x) { x.Actions.push_back(Step{{"1", "0", "0", "0", "0", "0", "0", "A"}}); }, "Trigger::Actions single-line edit");
}

void Test_Short_Action_Overflow_To_Name()
{
	// Verify that when a short (<3 char) action param shifts from index 99 to 100, it upgrades to IniName
	// because taction.cpp:529 treats strlen >= 3 as Find_Or_Make!
	Base base;
	base.Teams.reserve(99);
	for (int i = 0; i < 99; ++i) base.Teams.push_back("BT_" + std::to_string(i));
	base.TeamsAfterMap = {"AFTER_AT_99"};

	std::string const src =
		"[Basic]\r\nNewINIFormat=4\r\n\r\n"
		"[Triggers]\r\nT1=GDI,<none>,T1,0,1,1,1,0\r\n\r\n"
		"[Actions]\r\nT1=1,4,1,99,0,0,0,0,A\r\n";

	Document doc(src);
	Map map(doc, base);
	Check(map.Number(Kind::TEAM, "AFTER_AT_99") == 99, "AFTER_AT_99 starts at 99");
	std::string const added = map.Add(Kind::TEAM, "Map Team");
	Check(!added.empty(), "Add(TEAM) shifts AFTER_AT_99 to 100");
	Check(map.Number(Kind::TEAM, "AFTER_AT_99") == 100, "AFTER_AT_99 is now 100");
	Check(map.Get_Trigger("T1")->Actions[0].Get(2) == "AFTER_AT_99",
		"short action ref 99 -> 100 upgrades to IniName instead of 3-digit '100'");
}

void Test_Waypoints_CellTags_Objects_And_Formats()
{
	Base const base = Make_Base();

	// Test NewINIFormat=3 (stride 128 for CellTags, Terrain, and 1-field cell + shifted tag slot for objects;
	// Waypoints ALWAYS stride 1000 per scenario.cpp:6229,6240).
	std::string const old_fmt =
		"[Basic]\r\n"
		"NewINIFormat=3\r\n"
		"\r\n"
		"[Waypoints]\r\n"
		"0=10025\r\n"
		"101=20035\r\n"
		"05=30045\r\n"
		"\r\n"
		"[CellTags]\r\n"
		"266=TAG1\r\n"
		"00266=TAG2\r\n"
		"\r\n"
		"[Units]\r\n"
		"0=GDI,TITAN,256,266,0,Guard,TAG1,0,-1,0,-1,1,1\r\n"
		"\r\n"
		"[Infantry]\r\n"
		"0=GDI,E1,256,266,2,Guard,0,TAG1,0,-1,0,1,1\r\n"
		"\r\n"
		"[Structures]\r\n"
		"0=GDI,GAPOWR,256,266,0,TAG1,0,0,1,0,0,None,None,None,0,0\r\n"
		"\r\n"
		"[Aircraft]\r\n"
		"0=GDI,ORCA,256,266,0,Guard,None,0,-1,1,1\r\n"
		"\r\n"
		"[Terrain]\r\n"
		"266=TREE01\r\n";

	Document doc(old_fmt);
	Map map(doc, base);

	// Waypoints: 0 -> (25, 10), 101 -> (35, 20); "05" ignored because Entry_Number rejects leading zeros.
	auto wps = map.Waypoints();
	Check(wps.size() == 2 && wps[0].Number == 0 && wps[0].At == (Place{25, 10})
		&& wps[1].Number == 101 && wps[1].At == (Place{35, 20}), "Waypoints read 0 and 101 with stride 1000, ignore '05'");
	Check(map.Put_Waypoint(0, {25, 10}) && doc.Bytes() == old_fmt, "Put_Waypoint unchanged is lossless");

	// CellTags on NewINIFormat=3: 266 = 2*128 + 10 -> (10, 2); first entry TAG1 wins over duplicate 00266=TAG2.
	auto cts = map.Cell_Tags();
	Check(cts.size() == 1 && cts[0].At == (Place{10, 2}) && cts[0].Tag == "TAG1", "CellTags decode stride 128 and first wins");
	Check(map.Put_Cell_Tag({10, 2}, "TAG1") && doc.Bytes() == old_fmt, "Put_Cell_Tag unchanged is lossless");
	Check(map.Put_Cell_Tag({11, 2}, "TAG3") && doc.Get("CellTags", "267") == "TAG3", "Put_Cell_Tag writes stride 128 on NewINIFormat=3");
	Check(map.Put_Cell_Tag({11, 2}, "") && !doc.Get("CellTags", "267").has_value(), "Put_Cell_Tag empty removes cell tag");

	// Objects on NewINIFormat=3: 266 -> (10, 2) and tag slot shifted by -1!
	auto objs = map.Objects();
	Check(objs.size() == 5, "Objects reads all 5 sections");
	for (MapObject const & o : objs) {
		Check(o.At == (Place{10, 2}), "NewINIFormat=3 object cell decoded with stride 128");
		if (o.Section == "Units" || o.Section == "Infantry" || o.Section == "Structures") {
			Check(o.Tag == "TAG1", "NewINIFormat=3 shifted tag slot read");
		} else {
			Check(o.Tag.empty(), "Aircraft None / Terrain have empty tag");
		}
	}
	Check(map.Put_Object_Tag("Aircraft", "0", "TAG1") && doc.Get("Aircraft", "0") == "GDI,ORCA,256,266,0,Guard,TAG1,0,-1,1,1",
		"Put_Object_Tag updates shifted slot on NewINIFormat=3");
	Check(map.Put_Object_Tag("Aircraft", "0", "") && doc.Bytes() == old_fmt, "clearing Aircraft tag restores exact bytes");

	// Free_Waypoint: starts at 8, skips 98, 99, 100!
	Document wp_doc("[Basic]\r\nNewINIFormat=4\r\n");
	Map wp_map(wp_doc, base);
	Check(wp_map.Free_Waypoint() == 8, "Free_Waypoint starts at 8");
	for (int i = 8; i < 98; ++i) Check(wp_map.Put_Waypoint(i, {i, 1}), "fill waypoints 8..97");
	Check(wp_map.Free_Waypoint() == 101, "Free_Waypoint skips 98..100 and returns 101");
}

void Test_Skirmish_And_Base_Houses()
{
	Base const base = Make_Base();
	std::string const skirmish =
		"[Basic]\r\n"
		"Name=Skirmish\r\n"
		"NewINIFormat=4\r\n"
		"\r\n"
		"[Waypoints]\r\n"
		"0=10010\r\n"
		"1=20020\r\n";

	Document doc(skirmish);
	Map map(doc, base);
	Check(map.List(Kind::HOUSE).empty(), "skirmish map with no [Houses] lists 0 houses");
	Check(map.Number(Kind::HOUSE, "GDI") == 0 && map.By_Number(Kind::HOUSE, 1) == "Nod", "Base houses still numbered on skirmish map");

	// Non-house sections must be refused!
	Check(map.Get_Field(Kind::HOUSE, "Basic", "Name").empty(), "Get_Field refuses non-house section [Basic]");
	Check(!map.Set_Field(Kind::HOUSE, "Basic", "Name", "Hacked"), "Set_Field refuses non-house section [Basic]");
	Check(!map.Rename(Kind::HOUSE, "Basic", "Other"), "Rename refuses non-house section [Basic]");
	Check(!map.Remove(Kind::HOUSE, "Basic"), "Remove refuses non-house section [Basic]");
	Check(doc.Bytes() == skirmish, "refused non-house operations changed 0 bytes");

	// Base house can get a section via Set_Field, but cannot be renamed or removed!
	Check(!map.Rename(Kind::HOUSE, "GDI", "Allies"), "Base house cannot be renamed");
	Check(!map.Remove(Kind::HOUSE, "GDI"), "Base house cannot be removed");
	Check(map.Set_Field(Kind::HOUSE, "GDI", "Credits", "250"), "Base house may gain a section in the map");
	Check(map.Has(Kind::HOUSE, "GDI") && map.Get_Field(Kind::HOUSE, "GDI", "Credits") == "250", "Base house section readable");
	Check(map.List(Kind::HOUSE).size() == 1 && map.List(Kind::HOUSE)[0].Id == "GDI", "Base house with section appears in List");
	Check(!map.Rename(Kind::HOUSE, "GDI", "Allies") && !map.Remove(Kind::HOUSE, "GDI"), "Base house with section still cannot be renamed/removed");

	// Trigger added on skirmish map gets a valid default house (from Base.Houses).
	std::string const tid = map.Add(Kind::TRIGGER, "Skirmish Trig");
	Check(!tid.empty() && map.Get_Trigger(tid)->House == "GDI", "Add(TRIGGER) on skirmish map picks Base house");
}

void Test_Refusals()
{
	Base const base = Make_Base();
	std::string const src = Make_Rich_Map();
	Document doc(src);
	Map map(doc, base);

	std::string const name49(49, 'A');
	std::string const name40(40, 'B');
	std::string const id25(25, 'X');
	std::string const id24(24, 'Y');

	// Trigger refusals.
	Trigger t = *map.Get_Trigger("TR_ALPHA");
	{ Trigger x = t; x.Id = id25; Check(!map.Put(x), "refuse Trigger id > 24"); }
	{ Trigger x = t; x.Name = ""; Check(!map.Put(x), "refuse Trigger empty name"); }
	{ Trigger x = t; x.Name = name49; Check(!map.Put(x), "refuse Trigger name > 48"); }
	{ Trigger x = t; x.Name = "a,b"; Check(!map.Put(x), "refuse Trigger comma in name"); }
	{ Trigger x = t; x.Name = "a;b"; Check(!map.Put(x), "refuse Trigger semicolon in name"); }
	{ Trigger x = t; x.Name = "a\nb"; Check(!map.Put(x), "refuse Trigger newline in name"); }
	{ Trigger x = t; x.Linked = "TR_ALPHA"; Check(!map.Put(x), "refuse Trigger self-link"); }
	{
		// TR_ALPHA links to TR_BETA, so TR_BETA linking to TR_ALPHA forms a cycle!
		Trigger x = *map.Get_Trigger("TR_BETA");
		x.Linked = "TR_ALPHA";
		Check(!map.Put(x), "refuse Trigger link cycle");
	}
	{
		Trigger x = t;
		x.Events.assign(33, Step{{"8", "0", "0"}});
		Check(!map.Put(x), "refuse > 32 events");
	}
	{
		Trigger x = t;
		x.Events = {Step{{"56", "4", "0", "2"}}}; // code 4 needs 5 slots
		Check(!map.Put(x), "refuse wrong event slot count");
	}
	{
		Trigger x = t;
		x.Actions = {Step{{"4", "1", "TM_ALPHA", "0", "0", "0", "0"}}}; // needs 8 slots
		Check(!map.Put(x), "refuse wrong action slot count");
	}
	{
		Trigger x = t;
		x.Actions = {Step{{"4", "1", "", "0", "0", "0", "0", "A"}}}; // empty slot
		Check(!map.Put(x), "refuse empty action slot");
	}

	// Tag refusals.
	Tag g = *map.Get_Tag("TG_ALPHA");
	{ Tag x = g; x.Id = id25; Check(!map.Put(x), "refuse Tag id > 24"); }
	{ Tag x = g; x.Repeat = 3; Check(!map.Put(x), "refuse Tag Repeat 3"); }
	{ Tag x = g; x.Repeat = -1; Check(!map.Put(x), "refuse Tag Repeat -1"); }
	{ Tag x = g; x.Name = name49; Check(!map.Put(x), "refuse Tag name > 48"); }
	{ Tag x = g; x.Name = "x,y"; Check(!map.Put(x), "refuse Tag comma in name"); }

	// TaskForce refusals.
	TaskForce tf = *map.Get_TaskForce("TF_ALPHA");
	{ TaskForce x = tf; x.Id = id24; Check(!map.Put(x), "refuse TaskForce id > 23"); }
	{ TaskForce x = tf; x.Id = "Basic"; Check(!map.Put(x), "refuse TaskForce colliding with [Basic]"); }
	{ TaskForce x = tf; x.Name = name49; Check(!map.Put(x), "refuse TaskForce name > 48"); }
	{ TaskForce x = tf; x.Members.assign(7, Member{1, "E1"}); Check(!map.Put(x), "refuse > 6 TaskForce members"); }
	{ TaskForce x = tf; x.Members = {Member{0, "E1"}}; Check(!map.Put(x), "refuse TaskForce member Count <= 0"); }
	{ TaskForce x = tf; x.Members = {Member{1, "E1 E2"}}; Check(!map.Put(x), "refuse space in TaskForce member type"); }

	// Script refusals.
	Script sc = *map.Get_Script("SC_ALPHA");
	{ Script x = sc; x.Id = id24; Check(!map.Put(x), "refuse Script id > 23"); }
	{ Script x = sc; x.Name = name49; Check(!map.Put(x), "refuse Script name > 48"); }
	{ Script x = sc; x.Steps.assign(51, Step{{"3", "0"}}); Check(!map.Put(x), "refuse > 50 script steps"); }
	{ Script x = sc; x.Steps = {Step{{"abc", "0"}}}; Check(!map.Put(x), "refuse non-int script step"); }
	{ Script x = sc; x.Steps = {Step{{"3"}}}; Check(!map.Put(x), "refuse 1-slot script step"); }

	// AITrigger refusals.
	AITrigger ai = *map.Get_AITrigger("AI_ALPHA");
	{ AITrigger x = ai; x.Id = id25; Check(!map.Put(x), "refuse AITrigger id > 24"); }
	{ AITrigger x = ai; x.Name = name49; Check(!map.Put(x), "refuse AITrigger name > 48"); }
	{ AITrigger x = ai; x.Name = " Leading"; Check(!map.Put(x), "refuse AITrigger leading space in name"); }
	{ AITrigger x = ai; x.Team = id24; Check(!map.Put(x), "refuse AITrigger team > 23"); }
	{ AITrigger x = ai; x.Condition = 5; Check(!map.Put(x), "refuse AITrigger condition 5"); }
	{ AITrigger x = ai; x.Compare = 6; Check(!map.Put(x), "refuse AITrigger compare 6"); }
	{ AITrigger x = ai; x.Side = 3; Check(!map.Put(x), "refuse AITrigger side 3"); }
	{ AITrigger x = ai; x.Weight = "-5"; Check(!map.Put(x), "refuse AITrigger negative weight"); }

	// Variable refusals.
	Check(!map.Put(Variable{-1, "Bad", 0}), "refuse Variable index -1");
	Check(!map.Put(Variable{500, "Bad", 0}), "refuse Variable index 500");
	Check(!map.Put(Variable{5, name40, 0}), "refuse Variable name >= 40");
	Check(!map.Put(Variable{5, "a,b", 0}), "refuse Variable comma in name");

	// Field / House / Waypoint / CellTag / Object refusals.
	Check(!map.Set_Field(Kind::TEAM, "TM_ALPHA", "House", "<none>"), "refuse Team House=<none>");
	Check(!map.Set_Field(Kind::TEAM, "TM_ALPHA", "VeteranLevel", "9"), "refuse Team VeteranLevel=9");
	Check(!map.Set_Field(Kind::TEAM, "TM_ALPHA", "Aggressive", "maybe"), "refuse Team invalid bool");
	Check(!map.Set_Field(Kind::TEAM, "TM_ALPHA", "Waypoint", "123"), "refuse Team invalid Waypoint");
	Check(!map.Set_Field(Kind::HOUSE, "Mutants", "IQ", "6"), "refuse House IQ > 5");
	Check(!map.Set_Field(Kind::HOUSE, "Spawn1", "Allies", "GDI"), "refuse Set_Field on [Spawn1]");
	Check(map.Add(Kind::HOUSE, id24).empty(), "refuse House name > 23");
	Check(map.Add(Kind::HOUSE, "Spawn1").empty(), "refuse House name Spawn1");
	Check(map.Add(Kind::HOUSE, "<Player @ A>").empty(), "refuse House name <Player @ A>");
	Check(map.Add(Kind::HOUSE, "Basic").empty(), "refuse House colliding with [Basic]");
	Check(!map.Put_Waypoint(0, {0, 0}), "refuse Waypoint at (0,0)");
	Check(!map.Put_Waypoint(-1, {5, 5}) && !map.Put_Waypoint(32767, {5, 5}), "refuse out-of-range Waypoint");
	Check(!map.Put_Waypoint(5, {1000, 5}), "refuse Waypoint X >= 1000");
	Check(!map.Put_Cell_Tag({1000, 5}, "TG_ALPHA"), "refuse CellTag X >= 1000");
	Check(!map.Put_Object_Tag("Terrain", "20035", "TG_ALPHA"), "refuse Put_Object_Tag on Terrain");
	Check(!map.Put_Object_Tag("Units", "999", "TG_ALPHA"), "refuse Put_Object_Tag on missing key");

	// EVERY refusal must have left the map byte-for-byte identical!
	Check(doc.Bytes() == src, "all refusals left map bytes completely untouched");
}

void Test_Speed_700_Triggers()
{
	Base const base = Make_Base();
	std::string big;
	big.reserve(200000);
	big += "[Basic]\r\nName=Bench\r\nNewINIFormat=4\r\n\r\n[Triggers]\r\n";
	for (int i = 0; i < 700; ++i) {
		char id[16];
		std::snprintf(id, sizeof(id), "0100%04X", i);
		big += id;
		big += "=GDI,<none>,Trigger ";
		big += std::to_string(i);
		big += ",0,1,1,1,0\r\n";
	}
	big += "\r\n[Events]\r\n";
	for (int i = 0; i < 700; ++i) {
		char id[16];
		std::snprintf(id, sizeof(id), "0100%04X", i);
		big += id;
		big += "=1,13,0,10\r\n";
	}
	big += "\r\n[Actions]\r\n";
	for (int i = 0; i < 700; ++i) {
		char id[16];
		std::snprintf(id, sizeof(id), "0100%04X", i);
		big += id;
		big += "=1,53,2,01000000,0,0,0,0,A\r\n";
	}
	big += "\r\n[Tags]\r\n";
	for (int i = 0; i < 700; ++i) {
		char tid[16], gid[16];
		std::snprintf(tid, sizeof(tid), "0100%04X", i);
		std::snprintf(gid, sizeof(gid), "0200%04X", i);
		big += gid;
		big += "=0,Tag ";
		big += std::to_string(i);
		big += ",";
		big += tid;
		big += "\r\n";
	}

	Document doc(big);
	Map map(doc, base);

	constexpr int ITERS = 20;
	auto const t0 = std::chrono::steady_clock::now();
	std::size_t listed = 0;
	for (int i = 0; i < ITERS; ++i) listed = map.List(Kind::TRIGGER).size();
	auto const t1 = std::chrono::steady_clock::now();

	std::optional<Trigger> got;
	for (int i = 0; i < 1000; ++i) got = map.Get_Trigger("0100015E");
	auto const t2 = std::chrono::steady_clock::now();

	std::size_t ref_count = 0;
	for (int i = 0; i < ITERS; ++i) ref_count = map.References(Kind::TRIGGER, "01000000").size();
	auto const t3 = std::chrono::steady_clock::now();

	double const list_ms = std::chrono::duration<double, std::milli>(t1 - t0).count() / ITERS;
	double const get_ms = std::chrono::duration<double, std::milli>(t2 - t1).count() / 1000.0;
	double const refs_ms = std::chrono::duration<double, std::milli>(t3 - t2).count() / ITERS;

	std::printf("700-trigger map: List %.3f ms, Get %.4f ms, References %.3f ms (refs=%zu)\n",
		list_ms, get_ms, refs_ms, ref_count);
	Check(listed == 700 && got.has_value() && ref_count == 701, "700-trigger benchmark results valid");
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
	Check(list_ms < 1.0 * scale && get_ms < 1.0 * scale && refs_ms < 5.0 * scale, "700-trigger speed within budget");
#endif
}

void Test_Action_140_Change_House_Color()
{
	// S-02: TACTION_CHANGE_HOUSE_COLOR (140) is registered in MapCatalog with color-scheme parameter in slot 2.
	MapCatalog::Entry const * act = MapCatalog::Action(140);
	Check(act != nullptr, "MapCatalog::Action(140) is registered");
	if (act != nullptr) {
		Check(act->Id == 140, "Action 140 has Id 140");
		Check(!act->Dead, "Action 140 is active (not Dead)");
		Check(act->Code == 0, "Action 140 uses PARAM_CODE_OTHER (0)");
		Check(act->Params.size() == 1, "Action 140 has 1 parameter");
		if (act->Params.size() == 1) {
			Check(act->Params[0].Slot == 2, "Action 140 color parameter sits in slot 2");
			Check(act->Params[0].Kind == MapCatalog::Value::COLOUR_NAME, "Action 140 parameter kind is COLOUR_NAME");
		}
	}
	Check(MapCatalog::Actions().size() == 141, "MapCatalog::Actions() holds 141 actions (0..140)");
	Check(MapCatalog::Action(141) == nullptr, "Out-of-range Action(141) returns null");

	// Round-trip a trigger carrying Action 140 through MapLogic::Map without altering tokens.
	std::string const raw =
		"[Houses]\r\n"
		"0=GDI\r\n"
		"1=Nod\r\n\r\n"
		"[Triggers]\r\n"
		"01000000=GDI,<none>,Recolor GDI,0,1,1,1,0\r\n\r\n"
		"[Events]\r\n"
		"01000000=1,8,0,0\r\n\r\n"
		"[Actions]\r\n"
		"01000000=1,140,0,NeonPink,0,0,0,0,A\r\n";

	Document doc(raw);
	Map map(doc, {});
	auto trig = map.Get_Trigger("01000000");
	Check(trig.has_value() && trig->Actions.size() == 1, "Trigger with action 140 parses");
	if (trig && trig->Actions.size() == 1) {
		Check(trig->Actions[0].Id() == 140 && trig->Actions[0].Get(1) == "0" && trig->Actions[0].Get(2) == "NeonPink",
			"Action 140 tokens preserved on read");
		trig->Actions[0].Set(2, "LightBlue");
		Check(map.Put(*trig), "Put updates action 140 color");
		auto trig2 = map.Get_Trigger("01000000");
		Check(trig2.has_value() && trig2->Actions.size() == 1 && trig2->Actions[0].Get(2) == "LightBlue",
			"Action 140 updated color round-trips cleanly");
	}
}

void Test_Corpus()
{
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4996)
#endif
	char const * env = std::getenv("MAP_CORPUS");
#ifdef _MSC_VER
#pragma warning(pop)
#endif
	if (env == nullptr || env[0] == '\0') {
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
	for (auto const & entry : std::filesystem::recursive_directory_iterator(root, ec)) {
		if (entry.is_regular_file(ec) && Ends_With_Map(entry.path())) maps.push_back(entry.path());
	}
	std::sort(maps.begin(), maps.end());
	if (maps.empty()) {
		std::printf("Corpus skipped: no .map files in %s.\n", env);
		return;
	}

	Base const base = Make_Base();
	int maps_ok = 0;
	int items_checked = 0;
	std::string largest_name;
	std::size_t largest_bytes = 0;
	std::string largest_data;
	std::string busiest_name;
	std::size_t busiest_trigs = 0;
	std::string busiest_data;

	for (std::filesystem::path const & path : maps) {
		std::string const orig = Read_File(path);
		if (orig.empty()) {
			Check(false, "corpus map readable");
			continue;
		}
		if (orig.size() > largest_bytes) {
			largest_bytes = orig.size();
			largest_name = path.filename().string();
			largest_data = orig;
		}

		Document doc(orig);
		Map map(doc, base);
		bool ok = true;

		auto const trig_rows = map.List(Kind::TRIGGER);
		if (trig_rows.size() > busiest_trigs) {
			busiest_trigs = trig_rows.size();
			busiest_name = path.filename().string();
			busiest_data = orig;
		}

		// Explicit engine script-order verification on fsnod09.map and tunnel.map.
		std::string const fname = path.filename().string();
		if (Equals_CI(fname, "fsnod09.map")) {
			int const scatter_num = map.Number(Kind::SCRIPT, "SCATTER");
			int const other_num = map.Number(Kind::SCRIPT, "09995670");
			Check(scatter_num >= 0 && other_num >= 0 && scatter_num < other_num,
				"fsnod09.map: team-referenced SCATTER precedes 09995670 despite being last in [ScriptTypes]");
		} else if (Equals_CI(fname, "tunnel.map")) {
			int const used_num = map.Number(Kind::SCRIPT, "0A3E6DF0");
			int const base_sc = static_cast<int>(base.Scripts.size());
			Check(used_num == base_sc && map.By_Number(Kind::SCRIPT, base_sc) == "0A3E6DF0",
				"tunnel.map: team-referenced 0A3E6DF0 precedes unreferenced first [ScriptTypes] entry");
		}

		for (Row const & r : map.List(Kind::TRIGGER)) {
			auto item = map.Get_Trigger(r.Id);
			if (!item.has_value() || !map.Put(*item)) {
				std::printf("FAILED: Trigger roundtrip %s %s\n", path.filename().string().c_str(), r.Id.c_str());
				ok = false;
			}
			++items_checked;
		}
		for (Row const & r : map.List(Kind::TAG)) {
			auto item = map.Get_Tag(r.Id);
			if (!item.has_value() || !map.Put(*item)) {
				std::printf("FAILED: Tag roundtrip %s %s\n", path.filename().string().c_str(), r.Id.c_str());
				ok = false;
			}
			++items_checked;
		}
		for (Row const & r : map.List(Kind::TASKFORCE)) {
			auto item = map.Get_TaskForce(r.Id);
			if (!item.has_value() || !map.Put(*item)) {
				std::printf("FAILED: TaskForce roundtrip %s %s\n", path.filename().string().c_str(), r.Id.c_str());
				ok = false;
			}
			++items_checked;
		}
		for (Row const & r : map.List(Kind::SCRIPT)) {
			auto item = map.Get_Script(r.Id);
			if (!item.has_value() || !map.Put(*item)) {
				std::printf("FAILED: Script roundtrip %s %s\n", path.filename().string().c_str(), r.Id.c_str());
				ok = false;
			}
			++items_checked;
		}
		for (Row const & r : map.List(Kind::AI_TRIGGER)) {
			auto item = map.Get_AITrigger(r.Id);
			if (!item.has_value() || !map.Put(*item)) {
				std::printf("FAILED: AITrigger roundtrip %s %s\n", path.filename().string().c_str(), r.Id.c_str());
				ok = false;
			}
			++items_checked;
		}
		for (Row const & r : map.List(Kind::VARIABLE)) {
			int const idx = std::atoi(r.Id.c_str());
			auto item = map.Get_Variable(idx);
			if (!item.has_value() || !map.Put(*item)) {
				std::printf("FAILED: Variable roundtrip %s %s\n", path.filename().string().c_str(), r.Id.c_str());
				ok = false;
			}
			++items_checked;
		}
		for (Row const & r : map.List(Kind::TEAM)) {
			for (MapText::Entry const & e : doc.Entries(r.Id)) {
				if (!map.Set_Field(Kind::TEAM, r.Id, e.Key, map.Get_Field(Kind::TEAM, r.Id, e.Key))) {
					std::printf("FAILED: Team field roundtrip %s %s.%s\n", path.filename().string().c_str(), r.Id.c_str(), e.Key.c_str());
					ok = false;
				}
			}
			++items_checked;
		}
		for (Row const & r : map.List(Kind::HOUSE)) {
			for (MapText::Entry const & e : doc.Entries(r.Id)) {
				if (!map.Set_Field(Kind::HOUSE, r.Id, e.Key, map.Get_Field(Kind::HOUSE, r.Id, e.Key))) {
					std::printf("FAILED: House field roundtrip %s %s.%s\n", path.filename().string().c_str(), r.Id.c_str(), e.Key.c_str());
					ok = false;
				}
			}
			++items_checked;
		}
		for (Waypoint const & w : map.Waypoints()) {
			if (!map.Put_Waypoint(w.Number, w.At)) {
				std::printf("FAILED: Waypoint roundtrip %s %d\n", path.filename().string().c_str(), w.Number);
				ok = false;
			}
			++items_checked;
		}
		for (CellTag const & ct : map.Cell_Tags()) {
			if (!map.Put_Cell_Tag(ct.At, ct.Tag)) {
				std::printf("FAILED: CellTag roundtrip %s (%d,%d)\n", path.filename().string().c_str(), ct.At.X, ct.At.Y);
				ok = false;
			}
			++items_checked;
		}
		for (MapObject const & o : map.Objects()) {
			if (o.Section == "Terrain") continue;
			if (!map.Put_Object_Tag(o.Section, o.Key, o.Tag)) {
				std::printf("FAILED: ObjectTag roundtrip %s [%s] %s\n", path.filename().string().c_str(), o.Section.c_str(), o.Key.c_str());
				ok = false;
			}
			++items_checked;
		}

		if (doc.Bytes() != orig) {
			std::printf("FAILED: lossless mismatch in %s\n", path.filename().string().c_str());
			ok = false;
		}

		// Quick edit + undo roundtrip on every corpus map.
		Project p(orig);
		p.Change("Add probe trigger", [&](Document & d) {
			Map m(d, base);
			std::string tid = m.Add(Kind::TRIGGER, "Probe");
			if (tid.empty()) ok = false;
		});
		if (!p.Undo() || p.Text().Bytes() != orig) ok = false;

		if (ok) {
			++maps_ok;
			++Passed;
		} else {
			++Failures;
		}
	}

	std::printf("Corpus: %d/%zu maps lossless, %d items round-tripped.\n", maps_ok, maps.size(), items_checked);

	// Speed benchmarks on largest-by-bytes map AND busiest-logic map (most triggers).
	auto bench_map = [&](std::string const & label, std::string const & name, std::string const & data) {
		if (data.empty()) return;
		Document doc(data);
		Map map(doc, base);
		auto const trigs = map.List(Kind::TRIGGER);
		std::string const sample_trig = trigs.empty() ? std::string{} : trigs.front().Id;
		constexpr int ITERS = 20;

		auto const t0 = std::chrono::steady_clock::now();
		for (int i = 0; i < ITERS; ++i) (void)map.List(Kind::TRIGGER);
		auto const t1 = std::chrono::steady_clock::now();
		if (!sample_trig.empty()) {
			for (int i = 0; i < 1000; ++i) (void)map.Get_Trigger(sample_trig);
		}
		auto const t2 = std::chrono::steady_clock::now();
		std::size_t refs_tr = 0, refs_h = 0;
		for (int i = 0; i < ITERS; ++i) {
			if (!sample_trig.empty()) refs_tr = map.References(Kind::TRIGGER, sample_trig).size();
			refs_h = map.References(Kind::HOUSE, "GDI").size();
		}
		auto const t3 = std::chrono::steady_clock::now();

		double const list_ms = std::chrono::duration<double, std::milli>(t1 - t0).count() / ITERS;
		double const get_ms = std::chrono::duration<double, std::milli>(t2 - t1).count() / 1000.0;
		double const refs_ms = std::chrono::duration<double, std::milli>(t3 - t2).count() / (ITERS * 2.0);
		std::printf("%s (%s, %zu bytes, %zu triggers): List %.3f ms, Get %.4f ms, References %.3f ms (trig=%zu, GDI=%zu)\n",
			label.c_str(), name.c_str(), data.size(), trigs.size(), list_ms, get_ms, refs_ms, refs_tr, refs_h);
		Check(list_ms < 1.0 && get_ms < 1.0 && refs_ms < 5.0, "corpus map speed within budget");
	};
	bench_map("Largest map", largest_name, largest_data);
	bench_map("Busiest map", busiest_name, busiest_data);
}

} // namespace

int main()
{
	Test_Step_And_Project();
	Test_Lossless_Unusual_Formatting();
	Test_Per_Kind_Lifecycle_And_Numbers();
	Test_Team_Script_And_Undeclared_House_Order();
	Test_Free_Id_And_Every_Field();
	Test_Short_Action_Overflow_To_Name();
	Test_Waypoints_CellTags_Objects_And_Formats();
	Test_Skirmish_And_Base_Houses();
	Test_Refusals();
	Test_Action_140_Change_House_Color();
	Test_Speed_700_Triggers();
	Test_Corpus();
	std::printf("MapLogic: %d checks passed, %d failed.\n", Passed, Failures);
	return Failures == 0 ? 0 : 1;
}
