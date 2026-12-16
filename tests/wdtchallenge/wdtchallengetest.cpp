/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "wdtchallenge.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

static int Failures = 0;

#define CHECK(expr) \
	do { \
		if (!(expr)) { \
			std::printf("FAIL: %s at %s:%d\n", #expr, __FILE__, __LINE__); \
			Failures++; \
		} \
	} while (0)


static WDTChallengeType Make(int kind, int number = 0)
{
	WDTChallengeType c;
	c.Kind = kind;
	c.Number = number;
	return(c);
}


// A sound win: every figure inside every number the generator's pool uses.
static WDTChallengeFactsType Sound_Win(void)
{
	WDTChallengeFactsType f;
	f.Won = true;
	f.Seconds = 11 * 60 + 5;
	f.StructuresLost = 0;
	f.UnitsLost = 3;
	f.UnitsKilled = 30;
	f.AircraftBuilt = 0;
	f.DefencesBuilt = 0;
	f.StructuresBuilt = 9;
	f.Harvested = 26000;
	f.EliteUnits = 5;
	return(f);
}


static void Test_Parse(void)
{
	for (int kind = 0; kind < WDT_CHALLENGE_COUNT; kind++) {
		WDTChallengeInfoType const & info = WDT_CHALLENGE_INFO[kind];
		std::string const value = info.Number ? std::string(info.Name) + ",12" : std::string(info.Name);
		WDTChallengeType const c = WDT_Parse_Challenge(value.c_str());
		CHECK(c.Kind == kind);
		CHECK(c.Number == (info.Number ? 12 : 0));
		CHECK(WDT_Format_Challenge(c) == value);
		// A number type without its number, or a plain type with one, is no challenge.
		std::string const wrong = info.Number ? std::string(info.Name) : std::string(info.Name) + ",3";
		CHECK(!WDT_Parse_Challenge(wrong.c_str()).Valid());
	}
	CHECK(WDT_Parse_Challenge(" blitz , 18 ").Kind == WDT_CHALLENGE_BLITZ);
	CHECK(WDT_Parse_Challenge("IRONWALL").Kind == WDT_CHALLENGE_IRONWALL);
	CHECK(WDT_Parse_Challenge("Blitz,18").Number == 18);
	CHECK(!WDT_Parse_Challenge("Blitz,0").Valid());
	CHECK(!WDT_Parse_Challenge("Blitz,-3").Valid());
	CHECK(!WDT_Parse_Challenge("Blitz,12x").Valid());
	CHECK(!WDT_Parse_Challenge("Blitz,18,2").Valid());
	CHECK(!WDT_Parse_Challenge("Tycoon,99999999").Valid());
	CHECK(WDT_Parse_Challenge("Tycoon,1000000").Valid());
	CHECK(!WDT_Parse_Challenge("").Valid());
	CHECK(!WDT_Parse_Challenge(nullptr).Valid());
	// The types part H dropped from the pool are no challenge if an old rule file still names them.
	for (char const * dropped : {"Decapitate,15", "Capture,2", "HarvesterHunt,3", "CrateRun,4", "Conventional"}) {
		CHECK(!WDT_Parse_Challenge(dropped).Valid());
	}
	CHECK(WDT_Format_Challenge(WDTChallengeType()).empty());
}


static void Test_Text(void)
{
	CHECK(WDT_Challenge_Text(Make(WDT_CHALLENGE_BLITZ, 18)) == "WIN WITHIN 18 MINUTES");
	CHECK(WDT_Challenge_Text(Make(WDT_CHALLENGE_BLITZ, 1)) == "WIN WITHIN 1 MINUTE");
	CHECK(WDT_Challenge_Text(Make(WDT_CHALLENGE_IRONWALL)) == "LOSE NO STRUCTURE");
	CHECK(WDT_Challenge_Text(Make(WDT_CHALLENGE_EXCHANGE, 3)) == "DESTROY 3 ENEMY UNITS FOR EACH ONE LOST");
	CHECK(WDT_Challenge_Text(Make(WDT_CHALLENGE_ELITE, 2)) == "END WITH 2 ELITE UNITS");
	CHECK(WDT_Challenge_Text(Make(WDT_CHALLENGE_TYCOON, 15000)) == "HARVEST 15000 CREDITS");
	CHECK(WDT_Challenge_Sentence(Make(WDT_CHALLENGE_BLITZ, 18)) == "Win within 18 minutes");
	CHECK(WDT_Challenge_Text(WDTChallengeType()).empty());
	// Every text fits the tour screen's line with its "CHALLENGE . " and ". MET" (WDTTourTerritoryType::Challenge).
	for (int kind = 0; kind < WDT_CHALLENGE_COUNT; kind++) {
		CHECK(WDT_Challenge_Text(Make(kind, WDT_CHALLENGE_NUMBER_MAX)).size() < 64);
	}
}


static void Test_Fits(void)
{
	for (int kind = 0; kind < WDT_CHALLENGE_COUNT; kind++) {
		WDTChallengeType const c = Make(kind, 5);
		WDTChallengeInfoType const & info = WDT_CHALLENGE_INFO[kind];
		CHECK(WDT_Challenge_Fits(c, true, true));
		CHECK(WDT_Challenge_Fits(c, false, true) == !info.NeedsBases);
		CHECK(WDT_Challenge_Fits(c, true, false) == !info.NeedsAircraft);
	}
	CHECK(!WDT_Challenge_Fits(WDTChallengeType(), true, true));
	// Strike Force (no base) keeps Blitz, FewLosses, Exchange and Elite (and KillCount, which the generator leaves out).
	CHECK(WDT_Challenge_Fits(Make(WDT_CHALLENGE_BLITZ, 12), false, true));
	CHECK(!WDT_Challenge_Fits(Make(WDT_CHALLENGE_IRONWALL), false, true));
	CHECK(!WDT_Challenge_Fits(Make(WDT_CHALLENGE_TYCOON, 10000), false, true));
	CHECK(!WDT_Challenge_Fits(Make(WDT_CHALLENGE_GROUNDWAR), true, false));
}


// Every type judged both ways from recorded figures, and never on a loss.
static void Test_Judge(void)
{
	WDTChallengeFactsType const win = Sound_Win();
	struct CaseType {
		WDTChallengeType Challenge;
		void (*Spoil)(WDTChallengeFactsType &);
	};
	CaseType const cases[] = {
		{Make(WDT_CHALLENGE_BLITZ, 12), [](WDTChallengeFactsType & f) {f.Seconds = 12 * 60 + 1;}},
		{Make(WDT_CHALLENGE_IRONWALL), [](WDTChallengeFactsType & f) {f.StructuresLost = 1;}},
		{Make(WDT_CHALLENGE_FEWLOSSES, 4), [](WDTChallengeFactsType & f) {f.UnitsLost = 5;}},
		{Make(WDT_CHALLENGE_KILLCOUNT, 25), [](WDTChallengeFactsType & f) {f.UnitsKilled = 24;}},
		{Make(WDT_CHALLENGE_EXCHANGE, 3), [](WDTChallengeFactsType & f) {f.UnitsLost = 11;}},
		{Make(WDT_CHALLENGE_GROUNDWAR), [](WDTChallengeFactsType & f) {f.AircraftBuilt = 1;}},
		{Make(WDT_CHALLENGE_NODEFENCES), [](WDTChallengeFactsType & f) {f.DefencesBuilt = 1;}},
		{Make(WDT_CHALLENGE_FRUGAL, 10), [](WDTChallengeFactsType & f) {f.StructuresBuilt = 11;}},
		{Make(WDT_CHALLENGE_TYCOON, 25000), [](WDTChallengeFactsType & f) {f.Harvested = 24999;}},
		{Make(WDT_CHALLENGE_ELITE, 5), [](WDTChallengeFactsType & f) {f.EliteUnits = 4;}},
	};
	static_assert(sizeof(cases) / sizeof(cases[0]) == WDT_CHALLENGE_COUNT, "a case for every type");
	for (CaseType const & test : cases) {
		CHECK(WDT_Challenge_Met(test.Challenge, win));
		WDTChallengeFactsType spoiled = win;
		test.Spoil(spoiled);
		CHECK(!WDT_Challenge_Met(test.Challenge, spoiled));
		WDTChallengeFactsType lost = win;
		lost.Won = false;
		CHECK(!WDT_Challenge_Met(test.Challenge, lost));
	}
	// The edges.
	WDTChallengeFactsType f = win;
	f.Seconds = 12 * 60;
	CHECK(WDT_Challenge_Met(Make(WDT_CHALLENGE_BLITZ, 12), f));
	f.Seconds = 0;
	CHECK(!WDT_Challenge_Met(Make(WDT_CHALLENGE_BLITZ, 12), f));
	f = win;
	f.UnitsLost = 10;
	CHECK(WDT_Challenge_Met(Make(WDT_CHALLENGE_EXCHANGE, 3), f));
	f.UnitsLost = 0;
	f.UnitsKilled = 1;
	CHECK(WDT_Challenge_Met(Make(WDT_CHALLENGE_EXCHANGE, 3), f));
	f.UnitsKilled = 0;
	CHECK(!WDT_Challenge_Met(Make(WDT_CHALLENGE_EXCHANGE, 3), f));
	CHECK(!WDT_Challenge_Met(WDTChallengeType(), win));
	CHECK(WDT_Challenge_Figure(Make(WDT_CHALLENGE_BLITZ, 12), win) == "11:05");
	CHECK(WDT_Challenge_Figure(Make(WDT_CHALLENGE_EXCHANGE, 3), win) == "30 DESTROYED, 3 LOST");
}


// The score screen's line: only for a judged challenge while a tour battle is in play, so what a tour battle left
// behind never reaches a later skirmish's or replay's score screen.
static void Test_Score_Line(void)
{
	WDTChallengeFactsType const win = Sound_Win();
	WDTChallengeType const blitz = Make(WDT_CHALLENGE_BLITZ, 12);
	std::string head = "untouched";
	std::string rest = "untouched";
	CHECK(!WDT_Challenge_Score_Line(false, true, blitz, win, true, head, rest));
	CHECK(head == "untouched" && rest == "untouched");
	CHECK(!WDT_Challenge_Score_Line(true, false, blitz, win, true, head, rest));
	CHECK(!WDT_Challenge_Score_Line(true, true, WDTChallengeType(), win, true, head, rest));
	CHECK(head == "untouched" && rest == "untouched");
	CHECK(WDT_Challenge_Score_Line(true, true, blitz, win, true, head, rest));
	CHECK(head == "Challenge met" && rest == "Win within 12 minutes (11:05)");
	WDTChallengeFactsType lost = win;
	lost.Won = false;
	CHECK(WDT_Challenge_Score_Line(true, true, blitz, lost, false, head, rest));
	CHECK(head == "Challenge missed" && rest == "Win within 12 minutes (battle lost)");
}


static void Test_Facts_Line(void)
{
	WDTChallengeFactsType const win = Sound_Win();
	std::string const line = "WDT: challenge Blitz,12 for territory 95: met; facts " + WDT_Format_Challenge_Facts(win);
	WDTChallengeFactsType back;
	CHECK(WDT_Parse_Challenge_Facts(line.c_str(), back));
	CHECK(WDT_Format_Challenge_Facts(back) == WDT_Format_Challenge_Facts(win));
	CHECK(back.Won && back.Seconds == win.Seconds && back.Harvested == win.Harvested && back.EliteUnits == win.EliteUnits);
	WDTChallengeFactsType untouched;
	CHECK(!WDT_Parse_Challenge_Facts("won=1 seconds=5", untouched));
	CHECK(!untouched.Won);
	CHECK(!WDT_Parse_Challenge_Facts(nullptr, untouched));
}


static void Test_List(void)
{
	CHECK(WDT_Parse_Challenge_List("", 360).empty());
	CHECK(WDT_Parse_Challenge_List(nullptr, 360).empty());
	std::vector<int> const list = WDT_Parse_Challenge_List("95, 3,3,x,,400,359,-1,0", 360);
	CHECK((list == std::vector<int>{0, 3, 95, 359}));
	CHECK(WDT_Format_Challenge_List(list) == "0,3,95,359");
	CHECK(WDT_Challenge_List_Has(list, 95));
	CHECK(!WDT_Challenge_List_Has(list, 96));
	std::vector<int> const added = WDT_Challenge_List_Add(list, 96);
	CHECK(WDT_Format_Challenge_List(added) == "0,3,95,96,359");
	CHECK(WDT_Challenge_List_Add(added, 96) == added);
	CHECK(WDT_Challenge_List_Add(added, -1) == added);
	// A full cycle: all 360 slots fit one INI line.
	std::vector<int> all;
	for (int slot = 0; slot < 360; slot++) all = WDT_Challenge_List_Add(all, 359 - slot);
	CHECK(all.size() == 360 && all.front() == 0 && all.back() == 359);
	CHECK(WDT_Parse_Challenge_List(WDT_Format_Challenge_List(all).c_str(), 360) == all);
}


// --rules <WDTRULES.INI>: every territory's Challenge= parses and fits its rules (Bases= and TechLevel= of the
// section or its profile; aircraft from tech level 5 as in the stock rules).
static int Check_Rules(char const * path)
{
	std::ifstream in(path);
	if (!in) {
		std::printf("cannot read %s\n", path);
		return(2);
	}
	std::map<std::string, std::map<std::string, std::string>> ini;
	std::vector<std::string> order;
	std::string section;
	std::string line;
	while (std::getline(in, line)) {
		size_t const semi = line.find(';');
		if (semi != std::string::npos) line = line.substr(0, semi);
		while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
		if (line.empty()) continue;
		if (line[0] == '[') {
			section = line.substr(1, line.find(']') - 1);
			order.push_back(section);
		} else if (line.find('=') != std::string::npos) {
			ini[section][line.substr(0, line.find('='))] = line.substr(line.find('=') + 1);
		}
	}
	auto key = [&](std::string const & sec, char const * name, char const * fallback) {
		auto const & s = ini[sec];
		auto found = s.find(name);
		if (found != s.end()) return(found->second);
		auto profile = s.find("Profile");
		if (profile != s.end() && ini.count(profile->second) && ini[profile->second].count(name)) return(ini[profile->second][name]);
		return(std::string(fallback));
	};
	int sections = 0;
	int bad = 0;
	int counts[WDT_CHALLENGE_COUNT] = {};
	for (std::string const & sec : order) {
		if (!ini[sec].count("Challenge")) continue;
		sections++;
		WDTChallengeType const c = WDT_Parse_Challenge(ini[sec]["Challenge"].c_str());
		bool const bases = key(sec, "Bases", "yes") == "yes";
		bool const aircraft = std::atoi(key(sec, "TechLevel", "10").c_str()) >= 5;
		if (!c.Valid() || !WDT_Challenge_Fits(c, bases, aircraft)) {
			std::printf("[%s] Challenge=%s: %s\n", sec.c_str(), ini[sec]["Challenge"].c_str(), c.Valid() ? "does not fit" : "does not read");
			bad++;
		} else {
			counts[c.Kind]++;
		}
	}
	std::printf("%d sections with Challenge=, %d bad\n", sections, bad);
	for (int kind = 0; kind < WDT_CHALLENGE_COUNT; kind++) {
		std::printf("  %-12s %d\n", WDT_CHALLENGE_INFO[kind].Name, counts[kind]);
	}
	return(bad == 0 && sections > 0 ? 0 : 1);
}


int main(int argc, char ** argv)
{
	if (argc == 3 && std::strcmp(argv[1], "--rules") == 0) {
		return(Check_Rules(argv[2]));
	}
	if (argc == 3) {
		// One recorded battle: the territory's Challenge= value and the facts line from the debug log.
		WDTChallengeType const c = WDT_Parse_Challenge(argv[1]);
		WDTChallengeFactsType f;
		if (!c.Valid() || !WDT_Parse_Challenge_Facts(argv[2], f)) {
			std::printf("%s\n", c.Valid() ? "facts do not read" : "no challenge");
			return(2);
		}
		bool const met = WDT_Challenge_Met(c, f);
		std::printf("%s: %s (%s)\n", WDT_Challenge_Text(c).c_str(), met ? "met" : "missed", WDT_Challenge_Figure(c, f).c_str());
		return(0);
	}
	Test_Parse();
	Test_Text();
	Test_Fits();
	Test_Judge();
	Test_Score_Line();
	Test_Facts_Line();
	Test_List();
	if (Failures != 0) {
		std::printf("%d failures\n", Failures);
		return(1);
	}
	std::printf("wdtchallenge: all passed\n");
	return(0);
}
