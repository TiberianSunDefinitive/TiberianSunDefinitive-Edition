/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The random map generator spreads tech structures across roles and judges sites fairly.

#include "rmgtech.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


struct Lcg
{
	unsigned State;
	int operator()(int lo, int hi)
	{
		State = State * 1664525u + 1013904223u;
		return(lo + (int)((State >> 8) % (unsigned)(hi - lo + 1)));
	}
};


int Count_Of(std::vector<int> const & slots, int role)
{
	int count = 0;
	for (int slot : slots) {
		if (slot == role) count++;
	}
	return(count);
}


using Section = std::map<std::string, std::string>;
using IniFile = std::map<std::string, Section>;


std::string Upper(std::string text)
{
	for (char & c : text) {
		c = (char)std::toupper((unsigned char)c);
	}
	return(text);
}


std::string Trim(std::string const & text)
{
	size_t const first = text.find_first_not_of(" \t\r\n");
	if (first == std::string::npos) return(std::string());
	size_t const last = text.find_last_not_of(" \t\r\n");
	return(text.substr(first, last - first + 1));
}


bool Read_Ini(std::string const & path, IniFile & ini)
{
	std::ifstream file(path);
	if (!file) return(false);
	std::string line;
	std::string section;
	while (std::getline(file, line)) {
		size_t const comment = line.find(';');
		if (comment != std::string::npos) line.erase(comment);
		line = Trim(line);
		if (line.empty()) continue;
		if (line.front() == '[') {
			size_t const close = line.find(']');
			section = Upper(Trim(line.substr(1, close == std::string::npos ? std::string::npos : close - 1)));
			ini[section];
			continue;
		}
		size_t const equals = line.find('=');
		if (section.empty() || equals == std::string::npos) continue;
		ini[section][Upper(Trim(line.substr(0, equals)))] = Trim(line.substr(equals + 1));
	}
	return(true);
}


bool Yes(Section const & keys, char const * key)
{
	auto found = keys.find(key);
	if (found == keys.end() || found->second.empty()) return(false);
	char const c = (char)std::toupper((unsigned char)found->second[0]);
	return(c == 'Y' || c == 'T' || c == '1');
}


int Number(Section const & keys, char const * key)
{
	auto found = keys.find(key);
	return(found == keys.end() ? 0 : std::atoi(found->second.c_str()));
}


// Building types a rule file lists, upper case, in order.
std::vector<std::string> Building_Types(IniFile const & ini)
{
	std::vector<std::string> names;
	auto list = ini.find("BUILDINGTYPES");
	if (list == ini.end()) return(names);
	for (auto const & entry : list->second) {
		names.push_back(Upper(entry.second));
	}
	return(names);
}


RMGTech::TypeKeys Keys_Of(Section const & keys)
{
	RMGTech::TypeKeys out;
	out.Hospital = Yes(keys, "HOSPITAL");
	out.TechBuilding = Yes(keys, "TECHBUILDING");
	out.Armory = Yes(keys, "ARMORY");
	// Under the Definitive rules a hospital or armory is capturable unless its Capturable= says otherwise.
	out.Capturable = keys.count("CAPTURABLE") != 0 ? Yes(keys, "CAPTURABLE") : (out.Hospital || out.Armory);
	out.GrantsVeterancy = Number(keys, "GRANTSVETERANCY");
	out.ProduceCashAmount = Number(keys, "PRODUCECASHAMOUNT");
	return(out);
}


void Merge(IniFile & into, IniFile const & from)
{
	for (auto const & section : from) {
		for (auto const & entry : section.second) {
			into[section.first][entry.first] = entry.second;
		}
	}
}


// Every tech structure type in the game's rule files must be one the generator sees: defined by
// the rule files the Definitive ruleset loads (a type only a mode overlay defines never reaches
// the generator) and accepted by its pool.
void Check_Game_Rules()
{
	char const * env = std::getenv("OPENTS_GAME_DIR");
	std::string const dir = std::string(env != NULL && *env != '\0' ? env : RMGTECH_GAME_DIR) + "/";

	IniFile chain;
	if (!Read_Ini(dir + "rules.ini", chain)) {
		std::printf("%-64s %s\n", "game rule files not found, rule scan", "skipped");
		return;
	}
	std::vector<std::string> definitive = Building_Types(chain);
	char const * const chain_files[] = {"firestrm.ini", "YRPARITY.INI", "TSPIKE.INI"};
	for (char const * name : chain_files) {
		IniFile file;
		if (!Read_Ini(dir + name, file) && std::string(name) == "YRPARITY.INI") {
			Read_Ini(dir + "YRPARITY_COMPLETE.INI", file);
		}
		for (std::string const & type : Building_Types(file)) {
			if (std::find(definitive.begin(), definitive.end(), type) == definitive.end()) definitive.push_back(type);
		}
		Merge(chain, file);
	}

	std::vector<std::string> overlays;
	IniFile modes;
	if (Read_Ini(dir + "MODES.INI", modes)) {
		for (auto const & section : modes) {
			auto rules = section.second.find("RULES");
			if (rules == section.second.end()) continue;
			std::stringstream list(rules->second);
			std::string name;
			while (std::getline(list, name, ',')) {
				name = Trim(name);
				if (!name.empty() && std::find(overlays.begin(), overlays.end(), Upper(name)) == overlays.end()) {
					overlays.push_back(Upper(name));
				}
			}
		}
	}

	int tech_count = 0;
	bool all_accepted = true;
	for (std::string const & type : definitive) {
		auto keys = chain.find(type);
		if (keys == chain.end()) continue;
		RMGTech::TypeKeys const flags = Keys_Of(keys->second);
		if (RMGTech::Is_Tech(flags)) {
			tech_count++;
			std::printf("  tech structure %s\n", type.c_str());
		} else if (flags.TechBuilding || flags.Hospital || flags.Armory || flags.GrantsVeterancy > 0 || flags.ProduceCashAmount > 0) {
			std::printf("  %s has a tech key but the generator rejects it (not capturable)\n", type.c_str());
			all_accepted = false;
		}
	}
	Check(tech_count > 0, "the Definitive rules hold tech structures");
	Check(all_accepted, "every type with a tech key is accepted by the generator");

	bool all_known = true;
	for (std::string const & overlay : overlays) {
		IniFile file;
		if (!Read_Ini(dir + overlay, file)) continue;
		IniFile merged = chain;
		Merge(merged, file);
		for (std::string const & type : Building_Types(file)) {
			auto keys = merged.find(type);
			if (keys == merged.end() || !RMGTech::Is_Tech(Keys_Of(keys->second))) continue;
			if (std::find(definitive.begin(), definitive.end(), type) == definitive.end()) {
				std::printf("  %s (in %s) is unknown to the generator\n", type.c_str(), overlay.c_str());
				all_known = false;
			}
		}
	}
	Check(all_known, "every tech structure a mode defines is in the Definitive rules");
	Check(std::find(definitive.begin(), definitive.end(), "TSPIKE") != definitive.end()
		&& RMGTech::Is_Tech(Keys_Of(chain["TSPIKE"])), "the Tiberium Spike is a Definitive tech structure");
	Check(std::find(definitive.begin(), definitive.end(), "CAOLDWF") != definitive.end()
		&& RMGTech::Is_Tech(Keys_Of(chain["CAOLDWF"])), "the Abandoned War Factory is a Definitive tech structure");
	if (std::find(definitive.begin(), definitive.end(), "CASILO") != definitive.end()) {
		Check(RMGTech::Is_Tech(Keys_Of(chain["CASILO"])), "the Civilian Silo is a Definitive tech structure");
	}
	if (std::find(definitive.begin(), definitive.end(), "CAPLAT") != definitive.end()) {
		Check(RMGTech::Is_Tech(Keys_Of(chain["CAPLAT"])), "the Processing Platform is a Definitive tech structure");
	}
	if (std::find(definitive.begin(), definitive.end(), "CAOSLO") != definitive.end()) {
		Check(RMGTech::Is_Tech(Keys_Of(chain["CAOSLO"])), "the OLL Tiberium Silo is a Definitive tech structure");
	}
	if (chain.count("GAOLLW")) {
		Check(std::find(definitive.begin(), definitive.end(), "GAOLLW") != definitive.end()
			&& RMGTech::Is_Tech(Keys_Of(chain["GAOLLW"])), "the OLL War Factory is a Definitive tech structure");
	}
	if (chain.count("CAMACH")) {
		Check(std::find(definitive.begin(), definitive.end(), "CAMACH") != definitive.end()
			&& RMGTech::Is_Tech(Keys_Of(chain["CAMACH"])), "the Tech Mech Bay is a Definitive tech structure");
	}

	char const * const excluded_modes[] = {"DROPSHIP.INI", "DISCARENA.INI"};
	for (char const * mode_file : excluded_modes) {
		IniFile overlay;
		if (!Read_Ini(dir + mode_file, overlay)) continue;
		IniFile merged = chain;
		Merge(merged, overlay);
		auto it = merged.find("CAOLDWF");
		Check(it != merged.end() && !RMGTech::Is_Tech(Keys_Of(it->second)), "mode overlay with Capturable=no excludes CAOLDWF");
		if (merged.count("GAOLLW")) {
			auto it_ollw = merged.find("GAOLLW");
			Check(!RMGTech::Is_Tech(Keys_Of(it_ollw->second)), "mode overlay with Capturable=no excludes GAOLLW");
		}
	}
}

}


int main()
{
	Check(RMGTech::Role_Cap(1) == 1 && RMGTech::Role_Cap(4) == 1, "one of each role up to four structures");
	Check(RMGTech::Role_Cap(5) == 2 && RMGTech::Role_Cap(8) == 2, "two of each role above four");
	Check(RMGTech::Role_Cap(99) == 2 && RMGTech::Role_Cap(-3) == 1, "slider count clamped");

	{
		std::vector<int> slots = RMGTech::Plan_Slots(5, RMGTech::Role_Cap(4), Lcg{7});
		bool each_once = slots.size() == 5;
		for (int role = 0; role < 5; role++) {
			each_once = each_once && Count_Of(slots, role) == 1;
		}
		Check(each_once, "four structures: every role offered once");
	}
	{
		std::vector<int> slots = RMGTech::Plan_Slots(5, RMGTech::Role_Cap(8), Lcg{11});
		bool first_pass_distinct = slots.size() == 10;
		for (int role = 0; role < 5 && first_pass_distinct; role++) {
			first_pass_distinct = Count_Of(std::vector<int>(slots.begin(), slots.begin() + 5), role) == 1;
		}
		bool second_pass_same = true;
		for (int i = 0; i < 5 && slots.size() == 10; i++) {
			second_pass_same = second_pass_same && slots[i] == slots[i + 5];
		}
		Check(first_pass_distinct, "eight structures: no repeat before every role had one");
		Check(second_pass_same, "eight structures: second copies in the same order");
	}
	{
		std::vector<int> a = RMGTech::Plan_Slots(6, RMGTech::Role_Cap(8), Lcg{3});
		std::vector<int> b = RMGTech::Plan_Slots(6, RMGTech::Role_Cap(8), Lcg{3});
		Check(a == b, "same random stream, same plan");
	}
	{
		int calls = 0;
		RMGTech::Plan_Slots(5, RMGTech::Role_Cap(2), [&](int lo, int) { calls++; return(lo); });
		Check(calls == 4, "shuffle draws role_count - 1 numbers");
		calls = 0;
		std::vector<int> many = RMGTech::Plan_Slots(5, 15, [&](int lo, int) { calls++; return(lo); });
		Check(calls == 4, "more copies draw no further numbers");
		bool fifteen = many.size() == 75;
		for (int role = 0; role < 5; role++) {
			fifteen = fifteen && Count_Of(many, role) == 15;
		}
		Check(fifteen, "a large map offers every role as often as its cap says");
	}
	{
		bool reserved_first = true;
		for (unsigned seed = 1; seed <= 12 && reserved_first; seed++) {
			std::vector<int> slots = RMGTech::Plan_Slots(5, RMGTech::Role_Cap(1), Lcg{seed}, 3);
			if (slots.size() != 5 || slots[0] != 3) reserved_first = false;
			for (int role = 0; role < 5 && reserved_first; role++) {
				if (Count_Of(slots, role) != 1) reserved_first = false;
			}
		}
		Check(reserved_first, "reserved role always takes slot 0 before first pass continues");

		std::vector<int> multi = RMGTech::Plan_Slots(5, RMGTech::Role_Cap(8), Lcg{19}, 4);
		Check(multi.size() == 10 && multi[0] == 4 && multi[5] == 4, "reserved role keeps slot 0 across repeated copies");
	}

	Check(!RMGTech::Want_Pair(4, RMGTech::Role_Cap(8), 8, 0), "no pairs with four starts");
	Check(!RMGTech::Want_Pair(2, RMGTech::Role_Cap(4), 4, 0), "no pairs at four structures or fewer");
	Check(RMGTech::Want_Pair(2, RMGTech::Role_Cap(6), 6, 4), "pair when the budget covers the roles still to come");
	Check(!RMGTech::Want_Pair(2, RMGTech::Role_Cap(6), 4, 3), "no pair when it would crowd out a role");

	{
		int score = 0;
		int even[] = {60, 62, 61, 60};
		int lopsided[] = {40, 80};
		int unreachable[] = {60, -1};
		int too_close[] = {20, 21};
		Check(RMGTech::Contested_Score(even, 4, score), "even distances accepted");
		Check(!RMGTech::Contested_Score(lopsided, 2, score), "one-sided site rejected");
		Check(!RMGTech::Contested_Score(unreachable, 2, score), "unreachable site rejected");
		Check(!RMGTech::Contested_Score(too_close, 2, score), "site beside the starts rejected");

		int middle[] = {50, 50};
		int outer[] = {80, 80};
		int middle_score = 0;
		int outer_score = 0;
		RMGTech::Contested_Score(middle, 2, middle_score);
		RMGTech::Contested_Score(outer, 2, outer_score);
		Check(middle_score < outer_score, "equally fair: the nearer middle wins");
	}

	{
		int score = 0;
		int a[] = {40, 60};
		int b[] = {61, 41};
		int skewed[] = {80, 30};
		int wrong_side[] = {30, 50};
		Check(RMGTech::Pair_Score(a, b, score), "mirrored pair accepted");
		Check(!RMGTech::Pair_Score(a, skewed, score), "unmirrored pair rejected");
		Check(!RMGTech::Pair_Score(a, wrong_side, score), "both on one side rejected");
	}

	{
		int first = -1;
		int second = -1;
		int score = 0;
		int ring[] = {90, 41, 40, 88};
		int one_sided[] = {30, 70, 90};
		int beside[] = {10, 60, 60};
		Check(RMGTech::Shared_Score(ring, 4, first, second, score) && first == 2 && second == 1, "site shared by its two nearest starts");
		Check(!RMGTech::Shared_Score(one_sided, 3, first, second, score), "site nearer one start is not shared");
		Check(!RMGTech::Shared_Score(beside, 3, first, second, score), "shared site beside a start rejected");
		Check(RMGTech::Shared_Rank(0, 500) < RMGTech::Shared_Rank(1, 40), "starts served least come first");
		Check(RMGTech::Shared_Rank(1, 40) < RMGTech::Shared_Rank(1, 41), "then the better score");
	}

	Check(RMGTech::Settlement_Cap(3) == 1 && RMGTech::Settlement_Cap(16) == 2, "settlement holds one, a large one two");
	Check(RMGTech::Fits_Setting(RMGTech::Setting::Civic, 2, 1, false), "civic site in a settlement");
	Check(!RMGTech::Fits_Setting(RMGTech::Setting::Civic, 0, 0, true), "civic site in the open rejected");
	Check(RMGTech::Fits_Setting(RMGTech::Setting::Industrial, 0, 0, true), "industrial site by a road");
	Check(!RMGTech::Fits_Setting(RMGTech::Setting::Standalone, 3, 1, true), "standalone site beside houses rejected");
	Check(RMGTech::Has_Fallback_Setting(RMGTech::Setting::Industrial, true)
		&& RMGTech::Fallback_Setting(RMGTech::Setting::Industrial, true) == RMGTech::Setting::Standalone,
		"unit factory falls back from Industrial to Standalone");
	Check(!RMGTech::Has_Fallback_Setting(RMGTech::Setting::Industrial, false)
		&& RMGTech::Fallback_Setting(RMGTech::Setting::Industrial, false) == RMGTech::Setting::Industrial,
		"non-factory industrial buildings stay roadside");
	Check(RMGTech::Has_Fallback_Setting(RMGTech::Setting::Tiberium, false)
		&& RMGTech::Fallback_Setting(RMGTech::Setting::Tiberium, false) == RMGTech::Setting::Standalone,
		"income structure falls back from Tiberium to Standalone");

	{
		RMGTech::TypeKind hospital;
		hospital.Hospital = true;
		RMGTech::TypeKind armory;
		armory.Armory = true;
		RMGTech::TypeKind mech;
		mech.MechBay = true;
		RMGTech::TypeKind solar;
		solar.CivilianArray = true;
		RMGTech::TypeKind factory;
		factory.UnitFactory = true;
		RMGTech::TypeKind other;
		Check(RMGTech::Role_Of(hospital, 7).Key == 1 && RMGTech::Role_Of(hospital, 7).Where == RMGTech::Setting::Civic, "hospitals share a civic role");
		Check(RMGTech::Role_Of(armory, 7).Key == 2 && RMGTech::Role_Of(armory, 7).Where == RMGTech::Setting::Standalone, "armories share a standalone role");
		Check(RMGTech::Role_Of(mech, 7).Key == 3 && RMGTech::Role_Of(mech, 7).Where == RMGTech::Setting::Industrial, "mech bays share an industrial role");
		Check(RMGTech::Role_Of(solar, 7).Key == 107 && RMGTech::Role_Of(solar, 7).Where == RMGTech::Setting::Standalone, "civilian array stands alone");
		Check(RMGTech::Role_Of(factory, 9).Key == 109 && RMGTech::Role_Of(factory, 9).Where == RMGTech::Setting::Industrial, "abandoned war factory by a road");
		RMGTech::TypeKind vet_factory;
		vet_factory.Armory = true;
		vet_factory.UnitFactory = true;
		Check(RMGTech::Role_Of(vet_factory, 11).Key == 111 && RMGTech::Role_Of(vet_factory, 11).Where == RMGTech::Setting::Industrial, "veteran war factory keeps industrial factory role");
		Check(RMGTech::Role_Of(other, 9).Key == 109 && RMGTech::Role_Of(other, 9).Where == RMGTech::Setting::Civic, "other type in a settlement");
		RMGTech::TypeKind spike;
		spike.Income = true;
		Check(RMGTech::Role_Of(spike, 12).Key == 5 && RMGTech::Role_Of(spike, 12).Where == RMGTech::Setting::Tiberium, "income structures share a Tiberium role");
		RMGTech::TypeKind silo;
		silo.Silo = true;
		Check(RMGTech::Role_Of(silo, 14).Key == 6 && RMGTech::Role_Of(silo, 14).Where == RMGTech::Setting::Tiberium, "tech silos share a Tiberium role");
		RMGTech::TypeKind blue_silo;
		blue_silo.BlueSilo = true;
		blue_silo.Silo = true;
		Check(RMGTech::Role_Of(blue_silo, 16).Key == 8 && RMGTech::Role_Of(blue_silo, 16).Where == RMGTech::Setting::Tiberium, "blue tech silos share their own Tiberium role");
		RMGTech::TypeKind platform;
		platform.Water = true;
		platform.Income = true;
		platform.Silo = true;
		Check(RMGTech::Role_Of(platform, 15).Key == 7 && RMGTech::Role_Of(platform, 15).Where == RMGTech::Setting::Water, "water-bound platforms share a water role");
		Check(!RMGTech::Has_Fallback_Setting(RMGTech::Setting::Water, false), "water tech structures never fall back to land");
		Check(RMGTech::Fits_Setting(RMGTech::Setting::Water, 0, 0, false, false, true), "water tech site accepted on coastal water");
		Check(!RMGTech::Fits_Setting(RMGTech::Setting::Water, 0, 0, false, false, false), "water tech site rejected on land");
		Check(!RMGTech::Fits_Setting(RMGTech::Setting::Standalone, 0, 0, false, false, true), "land standalone site rejected on water");
		Check(RMGTech::Is_Coastal_Shallow_Shore(true, false, false), "beach cell is coastal shallow shore");
		Check(RMGTech::Is_Coastal_Shallow_Shore(false, true, true), "shore-tagged water tile is coastal shallow shore");
		Check(!RMGTech::Is_Coastal_Shallow_Shore(false, false, true), "open water is not shallow shore");
		Check(RMGTech::Can_Step_Shore_Height(0, 0, 0, 0), "level shore step allowed");
		Check(RMGTech::Can_Step_Shore_Height(1, 0, 0, 1), "step down onto ramped shore allowed");
		Check(!RMGTech::Can_Step_Shore_Height(1, 0, 0, 0), "sheer drop onto flat water blocked");
		Check(!RMGTech::Can_Step_Shore_Height(2, 1, 0, 1), "two-level drop blocked");
	}

	Check(RMGTech::Initial_Tech_Silo_Bails(true, true, 120) == 60, "neutral tech silo starts half full of Riparius");
	Check(RMGTech::Initial_Tech_Silo_Bails(false, true, 60) == 0, "non-tech silo starts empty");
	Check(RMGTech::Initial_Tech_Silo_Bails(true, false, 120) == 0, "faction-owned tech silo starts empty");
	Check(RMGTech::Initial_Tech_Silo_Bails(true, true, 0) == 0, "tech structure without storage holds no bails");
	Check(RMGTech::Initial_Tech_Silo_Tiberium(2, 4) == 2, "configured Vinifera index preserved");
	Check(RMGTech::Initial_Tech_Silo_Tiberium(-1, 4) == 0, "negative initial Tiberium falls back to Riparius");
	Check(RMGTech::Initial_Tech_Silo_Tiberium(4, 4) == 0, "out-of-range initial Tiberium falls back to Riparius");
	Check(RMGTech::Is_Superseded_Mech_Bay(true, false, true), "gas-station mech bay superseded when CAMACH present");
	Check(!RMGTech::Is_Superseded_Mech_Bay(true, true, true), "CAMACH itself is never superseded");
	Check(!RMGTech::Is_Superseded_Mech_Bay(true, false, false), "gas-station mech bay kept when CAMACH absent");
	Check(!RMGTech::Is_Superseded_Mech_Bay(false, false, true), "non-mech-bay unaffected by CAMACH");

	Check(RMGTech::Fits_Setting(RMGTech::Setting::Tiberium, 0, 0, false, true), "spike site beside Tiberium");
	Check(!RMGTech::Fits_Setting(RMGTech::Setting::Tiberium, 0, 0, false, false), "spike site away from Tiberium rejected");
	Check(!RMGTech::Fits_Setting(RMGTech::Setting::Tiberium, 3, 1, false, true), "spike site beside houses rejected");
	Check(RMGTech::Fits_Setting(RMGTech::Setting::Tiberium, 8, 4, false, true, false, true), "Tokyo containment silo pad beside downtown towers accepted");
	Check(!RMGTech::Fits_Setting(RMGTech::Setting::Tiberium, 8, 4, false, false, false, true), "containment pad without nearby Tiberium still rejected");
	Check(!RMGTech::Fits_Setting(RMGTech::Setting::Tiberium, 8, 4, false, true, true, true), "containment pad flag rejected on water");

	// Substantial water-body filtering for offshore OLL rigs (CAPLAT*):
	// narrow urban canals and small park ponds are rejected; wide Tokyo Bay / big lakes pass.
	{
		int const W = 50, H = 50;
		std::vector<uint8_t> wmask(size_t(W * H), 0);
		// 1) Narrow 4x42 urban canal (168 cells >= 120 area, but minor span = 4 < 6).
		for (int y = 2; y < 44; ++y) {
			for (int x = 2; x < 6; ++x) {
				wmask[size_t(y * W + x)] = 1;
			}
		}
		// 2) Small 8x8 park pond (64 cells < 120 minimum area, though spans = 8x8).
		for (int y = 4; y < 12; ++y) {
			for (int x = 12; x < 20; ++x) {
				wmask[size_t(y * W + x)] = 1;
			}
		}
		// 3) Substantial 12x14 Tokyo Bay cove / lake (168 cells >= 120, spans 12x14 >= 6x8).
		for (int y = 20; y < 34; ++y) {
			for (int x = 25; x < 37; ++x) {
				wmask[size_t(y * W + x)] = 1;
			}
		}
		std::vector<int> bid, bcells;
		RMGTech::Compute_Water_Basin_Sizes(W, H, wmask, bid, bcells);
		Check(RMGTech::Has_Any_Substantial_Water(bcells), "substantial water detected when bay present");
		Check(!RMGTech::Is_Substantial_Water_Site(W, H, wmask, bcells, 2, 15, 3, 3), "narrow 4-cell urban canal rejected for offshore rig");
		Check(!RMGTech::Is_Substantial_Water_Site(W, H, wmask, bcells, 14, 6, 3, 3), "small 64-cell park pond rejected for offshore rig");
		Check(RMGTech::Is_Substantial_Water_Site(W, H, wmask, bcells, 29, 25, 3, 3), "substantial 12x14 bay/lake accepted for offshore rig");
	}

	// Tokyo Blue-Zone OLL / Civilian Silo / Offshore Rig quotas, spacing, and priority slot planner.
	{
		Check(RMGTech::Effective_Role_Spacing(32, 6, true) == RMGTech::TOKYO_SILO_RIG_SPACING
			&& RMGTech::Effective_Role_Spacing(32, 7, true) == RMGTech::TOKYO_SILO_RIG_SPACING
			&& RMGTech::Effective_Role_Spacing(32, 8, true) == RMGTech::TOKYO_SILO_RIG_SPACING,
			"Tokyo relaxes silo and offshore-rig role spacing to 18");
		Check(RMGTech::Effective_Role_Spacing(32, 1, true) == 32
			&& RMGTech::Effective_Role_Spacing(32, 6, false) == 32,
			"non-silo roles and non-Tokyo biomes keep full role spacing");
		Check(RMGTech::Effective_Settlement_Cap(20, true) == 4 && RMGTech::Effective_Settlement_Cap(20, false) == 2,
			"Tokyo dense urban span allows 4 tech structures without relaxing rural towns");

		int const xl_cells = 175 * 175;
		int const huge_cells = 230 * 230;
		int const gig_cells = 350 * 350;
		int const col_cells = 480 * 480;
		Check(RMGTech::Tokyo_Total_Budget(8, xl_cells, true) == 14, "Tokyo XL with substantial water adds OLL/Silo/Rig headroom");
		Check(RMGTech::Tokyo_Role_Cap(2, 6, false, xl_cells) >= 4
			&& RMGTech::Tokyo_Role_Cap(2, 8, false, xl_cells) >= 4, "Tokyo XL allows at least 4 Civilian and 4 OLL Blue silos");
		Check(RMGTech::Tokyo_Role_Cap(3, 8, false, huge_cells) >= 7
			&& RMGTech::Tokyo_Role_Cap(8, 8, false, gig_cells) >= 16
			&& RMGTech::Tokyo_Role_Cap(15, 8, false, col_cells) >= 30, "Tokyo silo role caps scale across Huge, Gigantic, and Colossal");
		Check(RMGTech::Tokyo_Role_Cap(2, 7, false, gig_cells) >= 8
			&& RMGTech::Tokyo_Role_Cap(2, 118, true, gig_cells) >= 8, "Tokyo offshore OLL rigs and GAOLLW caps scale on Giant maps");

		std::vector<RMGTech::TokyoRoleMeta> metas = {
			{ 1, false },	// 0: Hospital
			{ 2, false },	// 1: Armory
			{ 109, false },	// 2: Old WF (CAOLDWF)
			{ 6, false },	// 3: Civilian Silo (CASILO*)
			{ 7, false },	// 4: Offshore OLL Rig (CAPLAT*)
			{ 118, true },	// 5: OLL War Factory (GAOLLW)
			{ 8, false },	// 6: OLL Blue Silo (CAOSLO*)
			{ 3, false }	// 7: Tech Mech Bay (CAMACH)
		};
		std::vector<int> s1 = RMGTech::Plan_Tokyo_Slots(metas, 3, Lcg{42});
		std::vector<int> s2 = RMGTech::Plan_Tokyo_Slots(metas, 3, Lcg{42});
		Check(s1 == s2 && s1.size() == 24, "Plan_Tokyo_Slots is deterministic and covers all passes");
		Check(s1[0] == 6 && s1[1] == 3 && s1[2] == 5 && s1[3] == 4 && s1[4] == 7,
			"Plan_Tokyo_Slots front-loads CAOSLO -> CASILO -> GAOLLW -> CAPLAT -> CAMACH");
	}

	{
		RMGTech::TypeKeys spike;
		spike.Capturable = true;
		spike.TechBuilding = true;
		spike.ProduceCashAmount = 20;
		RMGTech::TypeKeys plain;
		plain.Capturable = true;
		RMGTech::TypeKeys armory;
		armory.Capturable = true;
		armory.GrantsVeterancy = 1;
		Check(RMGTech::Is_Tech(spike), "income structure offered by the generator");
		Check(RMGTech::Is_Tech(armory), "veterancy structure offered by the generator");
		Check(!RMGTech::Is_Tech(plain), "capturable base building is not tech");
		RMGTech::TypeKeys hut;
		hut.Capturable = true;
		hut.TechBuilding = true;
		hut.BridgeRepairHut = true;
		Check(!RMGTech::Is_Tech(hut), "bridge repair hut is not tech");
	}

	Check_Game_Rules();

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
