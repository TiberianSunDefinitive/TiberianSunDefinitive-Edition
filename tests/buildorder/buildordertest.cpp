/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The sidebar build list order and the counterpart table that hides the other side's duplicates.

#include "buildorder.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>


namespace {

using namespace BuildOrder;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


struct Entry
{
	char const * Name;
	Key SortKey;
};


enum { KIND_UNIT = 1, KIND_AIRCRAFT = 2, KIND_BUILDING = 3 };


Entry Unit(char const * name, int index, CategoryKind category, bool armed, int level, int cost, bool harvester = false, bool base = false)
{
	UnitTraits t;
	t.Category = category;
	t.IsArmed = armed;
	t.IsHarvester = harvester;
	t.IsBaseUnit = base;
	return(Entry{name, Key{Unit_Group(t), level, cost, KIND_UNIT, index}});
}


Entry Aircraft(char const * name, int index, int level, int cost)
{
	UnitTraits t;
	t.IsAircraft = true;
	t.IsArmed = true;
	t.Category = CAT_AIR;
	return(Entry{name, Key{Unit_Group(t), level, cost, KIND_AIRCRAFT, index}});
}


Entry Building(char const * name, int index, BuildingTraits t, int level, int cost)
{
	return(Entry{name, Key{Building_Group(t), level, cost, KIND_BUILDING, index}});
}


std::string Order(std::vector<Entry> list)
{
	std::stable_sort(list.begin(), list.end(), [](Entry const & a, Entry const & b) { return(Less(a.SortKey, b.SortKey)); });
	std::string text;
	for (Entry const & e : list) {
		if (!text.empty()) text += ' ';
		text += e.Name;
	}
	return(text);
}


void Test_Unit_Groups(void)
{
	UnitTraits t;
	t.IsHarvester = true;
	t.Category = CAT_SUPPORT;
	Check(Unit_Group(t) == GROUP_SUPPORT, "a harvester is support");
	t = {};
	t.Category = CAT_COMBAT;
	t.IsArmed = true;
	Check(Unit_Group(t) == GROUP_MAIN_BATTLE, "an armed AFV is main battle");
	t.IsArmed = false;
	Check(Unit_Group(t) == GROUP_SPECIAL, "an unarmed AFV (drone, stealth generator) is special");
	t = {};
	t.Category = CAT_ARTILLERY;
	t.IsArmed = true;
	Check(Unit_Group(t) == GROUP_ARTILLERY, "LRFS is artillery");
	t = {};
	t.IsNaval = true;
	t.IsArmed = true;
	t.Category = CAT_COMBAT;
	Check(Unit_Group(t) == GROUP_NAVAL, "a boat is naval whatever its category");
	t = {};
	t.IsInfantry = true;
	t.Category = CAT_VIP;
	Check(Unit_Group(t) == GROUP_INFANTRY, "infantry stays one group");
	Check(GROUP_INFANTRY < GROUP_SUPPORT && GROUP_SUPPORT < GROUP_SCOUT && GROUP_SCOUT < GROUP_MAIN_BATTLE
		&& GROUP_MAIN_BATTLE < GROUP_ARTILLERY && GROUP_ARTILLERY < GROUP_SPECIAL && GROUP_SPECIAL < GROUP_AIRCRAFT
		&& GROUP_AIRCRAFT < GROUP_NAVAL, "unit groups run infantry, support, scout, main, artillery, special, air, naval");
	Check(Group_From_Name("mainbattle") == GROUP_MAIN_BATTLE && Group_From_Name("Main") == GROUP_COUNT, "group names match whole and without case");
}


void Test_Nod_Vehicles(void)
{
	// The Nod vehicle roster with the stock rules values (TechLevel, Cost, Category, weapon).
	std::vector<Entry> list = {
		Unit("HARV", 1, CAT_SUPPORT, false, 1, 1400, true),
		Unit("BIKE", 5, CAT_RECON, true, 5, 600),
		Unit("SAPC", 6, CAT_TRANSPORT, false, 6, 800),
		Unit("STNK", 10, CAT_COMBAT, true, 8, 1100),
		Unit("ART2", 13, CAT_ARTILLERY, true, 6, 975),
		Unit("TTNK", 14, CAT_COMBAT, true, 3, 800),
		Unit("REPAIR", 19, CAT_SUPPORT, true, 7, 1000),
		Unit("SUBTANK", 23, CAT_COMBAT, true, 7, 750),
		Unit("BGGY", 24, CAT_RECON, true, 2, 500),
		Unit("WEED", 32, CAT_SUPPORT, false, 10, 1400, true),
		Unit("NLPST", 35, CAT_SUPPORT, false, 6, 950),
		Unit("NMCV", 36, CAT_SUPPORT, false, 10, 2500, false, true),
		Unit("REAPER", 40, CAT_COMBAT, true, 6, 1100),
		Unit("LIMPET", 42, CAT_COMBAT, false, 3, 550),
		Unit("SGEN", 44, CAT_COMBAT, false, 9, 1600),
		Unit("MOBWARN", 46, CAT_SUPPORT, false, 10, 1800),
		Unit("XAPC", 101, CAT_TRANSPORT, false, 6, 800),
		Aircraft("SCRIN", 3, 9, 1250),
		Aircraft("APACHE", 4, 5, 800),
	};
	std::string const want = "HARV SAPC XAPC NLPST REPAIR WEED MOBWARN NMCV BGGY BIKE TTNK REAPER SUBTANK STNK ART2 LIMPET SGEN APACHE SCRIN";
	std::string const got = Order(list);
	Check(got == want, "Nod vehicles: support, scouts, main battle, artillery, special, aircraft");
	if (got != want) std::printf("  got  %s\n  want %s\n", got.c_str(), want.c_str());

	std::reverse(list.begin(), list.end());
	Check(Order(list) == want, "the order does not depend on the order the strips hold the types");

	// A lost war factory takes its units off the list; what is left keeps its relative order.
	std::vector<Entry> without;
	for (Entry const & e : list) {
		if (e.SortKey.Group != GROUP_SUPPORT) without.push_back(e);
	}
	Check(Order(without) == "BGGY BIKE TTNK REAPER SUBTANK STNK ART2 LIMPET SGEN APACHE SCRIN", "the list re-sorts the same way when types leave it");

	std::vector<Entry> ties = {Unit("B", 7, CAT_COMBAT, true, 3, 800), Unit("A", 2, CAT_COMBAT, true, 3, 800)};
	Check(Order(ties) == "A B", "full ties fall back to the rules order");
}


void Test_Structures(void)
{
	BuildingTraits power;
	power.IsPowerPlant = true;
	BuildingTraits factory;
	factory.IsProduction = true;
	factory.IsPowerPlant = false;
	BuildingTraits refinery;
	refinery.IsEconomy = true;
	BuildingTraits radar;
	radar.IsTech = true;
	BuildingTraits depot;
	BuildingTraits wall;
	wall.IsDefenceTab = true;
	wall.IsWall = true;
	BuildingTraits tower;
	tower.IsDefenceTab = true;
	BuildingTraits sensor;
	sensor.IsDefenceTab = true;
	sensor.IsDefenceSupport = true;
	BuildingTraits silo;
	silo.IsDefenceTab = true;
	silo.IsSuperweapon = true;

	std::vector<Entry> bld = {
		Building("PROC", 1, refinery, 1, 2000),
		Building("GASILO", 2, refinery, 1, 150),
		Building("GADEPT", 9, depot, 7, 1200),
		Building("GATECH", 10, radar, 6, 1500),
		Building("GAWEAP", 11, factory, 2, 2000),
		Building("GAHPAD", 12, factory, 5, 500),
		Building("GAPILE", 3, factory, 1, 300),
		Building("GARADR", 40, radar, 3, 1000),
		Building("GAPOWR", 0, power, 1, 300),
	};
	Check(Order(bld) == "GAPOWR GAPILE GAWEAP GAHPAD GASILO PROC GARADR GATECH GADEPT", "structures: power, production, economy, tech, support");

	std::vector<Entry> def = {
		Building("NAMISL", 29, silo, 10, 1300),
		Building("NAOBEL", 28, tower, 9, 1500),
		Building("NASTLH", 22, sensor, 9, 2500),
		Building("NALASR", 32, tower, 2, 300),
		Building("NAWALL", 23, wall, 6, 50),
		Building("NAGATE_A", 25, wall, 6, 250),
	};
	Check(Order(def) == "NAWALL NAGATE_A NALASR NAOBEL NASTLH NAMISL", "defences: walls, towers, sensors and cloaking, superweapons");

	BuildingTraits yard_power = factory;
	yard_power.IsPowerPlant = true;
	Check(Building_Group(yard_power) == GROUP_PRODUCTION, "a factory that also makes power is production");
}


void Test_Counterparts(void)
{
	std::vector<Pair> const pairs = {{"GAWEAP", "NAWEAP"}, {"MCV", "NMCV"}, {"GARADR", "NARADR"}};

	Check(Own_Counterpart(pairs, "gaweap", true) != nullptr && std::strcmp(Own_Counterpart(pairs, "gaweap", true), "NAWEAP") == 0, "a Nod house maps the GDI war factory to its own");
	Check(Own_Counterpart(pairs, "NAWEAP", true) == nullptr, "a Nod house's own war factory has nothing to defer to");
	Check(std::strcmp(Own_Counterpart(pairs, "NMCV", false), "MCV") == 0, "a GDI house maps the Nod MCV to its own");
	Check(Own_Counterpart(pairs, "TTNK", false) == nullptr, "a type with no pair (Tick Tank) always shows");

	std::vector<std::string> list = {"GAWEAP", "NAWEAP", "MCV", "NMCV", "GARADR", "MMCH", "TTNK"};
	auto on_list = [&list](char const * name) {
		for (std::string const & s : list) {
			if (Same_Name(s, name)) return(true);
		}
		return(false);
	};
	std::string shown;
	for (std::string const & s : list) {
		if (!Is_Hidden(pairs, s.c_str(), true, on_list)) {
			if (!shown.empty()) shown += ' ';
			shown += s;
		}
	}
	Check(shown == "NAWEAP NMCV GARADR MMCH TTNK", "Nod with a captured GDI yard: one war factory, one MCV, captured uniques stay");

	list = {"GAWEAP", "GARADR", "MCV"};
	Check(!Is_Hidden(pairs, "GAWEAP", true, on_list), "the other side's type shows while the own one is not buildable");
	Check(!Is_Hidden({}, "GAWEAP", true, on_list), "an empty table (Classic, CnCNet) hides nothing");

	Check(!May_Hide(false, false, false), "captured house types are never hidden outside DualFaction");
	Check(!May_Hide(false, true, false), "a factory of the other side is never hidden");
	Check(!May_Hide(false, false, true), "a prerequisite of the other side is never hidden");
	Check(!May_Hide(true, false, false), "nothing is hidden when every player has both tech trees");
}

}


int main(void)
{
	Test_Unit_Groups();
	Test_Nod_Vehicles();
	Test_Structures();
	Test_Counterparts();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
