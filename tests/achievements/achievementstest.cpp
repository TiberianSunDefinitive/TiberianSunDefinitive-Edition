/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Verifies the EXPAND99 ACHIEVEMENTS.INI catalog (110 entries, Version 2, mastery
// goals, clean schema/glyphs/categories, zero dev-gated HTOL/TacitusFragments)
// and unit-tests all three achievement logic fixes in achievementslogic.h.

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "achievementslogic.h"
#include "ini.h"
#include "xstraw.h"

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

bool Contains_CI(std::string const & haystack, char const * needle)
{
	std::string h = AchievementsLogic::To_Upper_ASCII(haystack);
	std::string n = AchievementsLogic::To_Upper_ASCII(needle);
	return h.find(n) != std::string::npos;
}

bool Load_File_Text(std::filesystem::path const & path, std::string & out)
{
	std::ifstream file(path, std::ios::binary);
	if (!file.is_open()) return false;
	std::ostringstream ss;
	ss << file.rdbuf();
	out = ss.str();
	return !out.empty();
}

std::vector<std::filesystem::path> Candidate_Expand99_Dirs(void)
{
	return {
		std::filesystem::path("C:/Westwood/SUN-dev/game-src/EXPAND99"),
		std::filesystem::path(OPENTS_TEST_SOURCE_DIR) / "../../game-src/EXPAND99",
		std::filesystem::path(OPENTS_TEST_SOURCE_DIR) / "../game-src/EXPAND99",
		std::filesystem::path(OPENTS_TEST_SOURCE_DIR) / "EXPAND99",
	};
}

bool Has_External_Expand99_Dir(void)
{
	for (auto const & dir : Candidate_Expand99_Dirs()) {
		std::error_code ec;
		if (std::filesystem::exists(dir, ec) && std::filesystem::is_directory(dir, ec)) {
			return true;
		}
	}
	return false;
}

std::filesystem::path Locate_Achievements_INI(void)
{
	for (auto const & dir : Candidate_Expand99_Dirs()) {
		std::filesystem::path const candidate = dir / "ACHIEVEMENTS.INI";
		std::error_code ec;
		if (std::filesystem::exists(candidate, ec) && std::filesystem::is_regular_file(candidate, ec)) {
			return std::filesystem::weakly_canonical(candidate, ec);
		}
	}
	return {};
}

bool In_Set(std::set<std::string> const & valid, char const * value)
{
	return value != nullptr && valid.count(value) > 0;
}

void Test_Catalog_Contract(void)
{
	std::filesystem::path const ini_path = Locate_Achievements_INI();
	if (ini_path.empty() && !Has_External_Expand99_Dir()) {
		std::printf("%-76s SKIPPED (external game-src absent)\n", "Locate ACHIEVEMENTS.INI in EXPAND99");
		return;
	}
	Check(!ini_path.empty(), "Locate ACHIEVEMENTS.INI in EXPAND99");
	if (ini_path.empty()) return;

	std::string raw_text;
	Check(Load_File_Text(ini_path, raw_text), "Read ACHIEVEMENTS.INI bytes");
	if (raw_text.empty()) return;

	INIClass ini;
	BufferStraw straw(raw_text.data(), (int)raw_text.size());
	ini.Load(straw);

	int const catalog_version = ini.Get_Int("Catalog", "Version", 0);
	Check(catalog_version == 2, "[Catalog] Version == 2");

	int const count = ini.Entry_Count("Achievements");
	Check(count == 110, "[Achievements] lists exactly 110 entries");

	std::set<std::string> const valid_categories = {
		"CampaignGDI", "CampaignNod", "Firestorm", "Skirmish", "GameModes",
		"WorldDomination", "Multiplayer", "CombatEconomy", "ExplorationEggs", "Mastery"
	};
	std::set<std::string> const valid_tiers = {"Bronze", "Silver", "Gold", "Single"};
	std::set<std::string> const valid_glyphs = {
		"MEDAL", "CHEVRON", "STAR", "TARGET", "SHIELD", "HELMET", "TANK", "FACTORY",
		"BOLT", "SKULL", "GLOBE", "CRATE", "BIOHAZARD", "RADAR", "EMP", "FLAME", "TACITUS"
	};

	std::set<std::string> seen_ids;
	bool all_sections_valid = true;
	bool order_matches = true;
	bool forbidden_hits = false;

	for (int row = 0; row < count; row++) {
		char const * key = ini.Get_Entry("Achievements", row);
		std::string const id = key != nullptr ? ini.Get_String("Achievements", key) : std::string();
		if (id.empty() || !seen_ids.insert(id).second || !ini.Section_Present(id.c_str())) {
			all_sections_valid = false;
			continue;
		}
		std::string const name = ini.Get_String(id.c_str(), "Name");
		std::string const desc = ini.Get_String(id.c_str(), "Description");
		std::string const cat = ini.Get_String(id.c_str(), "Category");
		std::string const tier = ini.Get_String(id.c_str(), "Tier");
		std::string const type = ini.Get_String(id.c_str(), "Type");
		std::string const event = ini.Get_String(id.c_str(), "Event");
		std::string const glyph = ini.Get_String(id.c_str(), "Glyph");
		int const goal = ini.Get_Int(id.c_str(), "Goal", 0);
		int const order = ini.Get_Int(id.c_str(), "Order", -1);

		if (name.empty() || desc.empty() || event.empty()) all_sections_valid = false;
		if (!In_Set(valid_categories, cat.c_str()) || !In_Set(valid_tiers, tier.c_str()) || !In_Set(valid_glyphs, glyph.c_str())) {
			all_sections_valid = false;
		}
		if (type == "OneShot" && goal != 1) all_sections_valid = false;
		if (type == "Counter" && goal < 2) all_sections_valid = false;
		if (type != "OneShot" && type != "Counter") all_sections_valid = false;
		if (order != row + 1) order_matches = false;

		int const entry_count = ini.Entry_Count(id.c_str());
		for (int e = 0; e < entry_count; e++) {
			char const * ek = ini.Get_Entry(id.c_str(), e);
			std::string const ev = ek != nullptr ? ini.Get_String(id.c_str(), ek) : std::string();
			if (Contains_CI(id, "HTOL") || Contains_CI(ev, "HTOL") ||
				Contains_CI(id, "TacitusFragments") || Contains_CI(ev, "TacitusFragments")) {
				forbidden_hits = true;
			}
		}
	}

	Check((int)seen_ids.size() == 110, "All 110 achievement IDs are unique");
	Check(all_sections_valid, "All 110 sections pass schema, glyph, category, and tier validation");
	Check(order_matches, "Every section Order= matches sequential 1..110 list order");
	Check(!forbidden_hits, "Zero achievements reference dev-gated HTOL or TacitusFragments");

	Check(ini.Get_Int("ACH_MAST_FIFTY_PERCENT", "Goal", 0) == 54, "ACH_MAST_FIFTY_PERCENT Goal == 54 (floor(109/2))");
	Check(ini.Get_Int("ACH_MAST_TACITUS_COMPLETE", "Goal", 0) == 109, "ACH_MAST_TACITUS_COMPLETE Goal == 109 (110 - 1)");
	Check(ini.Get_Int("ACH_MODE_TOUR_OF_DUTY", "Goal", 0) == 16, "ACH_MODE_TOUR_OF_DUTY Goal == 16");
}

void Test_Multiplayer_Fifty_Wins_Past_Ring_Buffer(void)
{
	int stored_progress = 0;
	int lifetime_wins = 0;
	bool no_double_count = true;

	for (int match = 1; match <= 75; match++) {
		int const live_increment = stored_progress + 1;
		lifetime_wins++;
		int const history_count = std::min(match, 60);
		int const reconciled = AchievementsLogic::Reconcile_Monotonic_Progress(
			live_increment, history_count, lifetime_wins);
		if (reconciled != match) no_double_count = false;
		stored_progress = reconciled;
	}

	Check(no_double_count && stored_progress == 75, "MP win progress reaches 75 monotonically with no double-counting");

	// History ring buffer rolled over with skirmishes leaving only 38 human wins in the last 60 matches,
	// while lifetime HumanWins persists at 75. Fresh profile resync recovers 75 >= 50.
	int const fresh_resync = AchievementsLogic::Reconcile_Monotonic_Progress(0, 38, 75);
	Check(fresh_resync == 75 && fresh_resync >= 50, "ACH_MP_FIFTY_WINS survives past 60-match history cap via lifetime totals");
}

void Test_Tour_Of_Duty_Offered_Modes_And_Retired_Filter(void)
{
	std::vector<std::string> const offered_16 = {
		"Battle", "FreeForAll", "TeamAlliance", "Duel",
		"MeatGrinder", "Siege", "UnholyAlliance", "Megawealth", "LandRush",
		"KingOfTheHill", "SoleSurvivor", "SoleSurvivorDeathmatch",
		"OrbitalDrop", "DiscArena", "HordeDefence", "HordeContinuous"
	};

	Check((int)offered_16.size() == 16, "MODES.INI offers 16 skirmish/MP modes");
	Check(!AchievementsLogic::Is_Offered_Mode_Id("SNIPERARENA", offered_16), "SNIPERARENA is rejected as retired mode");
	Check(!AchievementsLogic::Is_Offered_Mode_Id("TACITUSFRAGMENTS", offered_16), "TACITUSFRAGMENTS is rejected as unoffered mode");
	Check(!AchievementsLogic::Is_Offered_Mode_Id("TIMEDBATTLE", offered_16), "TIMEDBATTLE is rejected as retired mode");

	std::vector<std::string> legacy_set = offered_16;
	legacy_set.push_back("SNIPERARENA");
	legacy_set.push_back("MUSICALCHAIRS");
	legacy_set.push_back("TACITUSFRAGMENTS");
	legacy_set.push_back("Battle"); // duplicate entry

	std::vector<std::string> const filtered = AchievementsLogic::Filter_Offered_Modes(legacy_set, offered_16, 64);
	Check((int)filtered.size() == 16, "Filtered distinct modes set equals 16 with retired/duplicate entries stripped");

	std::vector<std::string> const polluted_only = {"Battle", "SNIPERARENA", "Duel"};
	std::vector<std::string> const clean_two = AchievementsLogic::Filter_Offered_Modes(polluted_only, offered_16, 64);
	Check((int)clean_two.size() == 2 && clean_two[0] == "BATTLE" && clean_two[1] == "DUEL",
		"Legacy profile set {Battle, SNIPERARENA, Duel} filters down to 2 offered modes");
}

void Test_Koth_Hold_Victory_Check(void)
{
	// Elimination win with hill active and held part of match: HillDecided=true, Hill_Won_By_Hold=false.
	bool const elim_win = AchievementsLogic::Hill_Victory_Earned(true, false, true, 120000, 300000);
	Check(!elim_win, "KotH elimination win (won_by_hold=false) does NOT award HillVictory");

	// Hold victory won by a different team while player was also active.
	bool const other_team = AchievementsLogic::Hill_Victory_Earned(true, true, false, 120000, 300000);
	Check(!other_team, "KotH hold victory by another team does NOT award HillVictory");

	// Genuine hill hold victory by local player's team.
	bool const true_hold = AchievementsLogic::Hill_Victory_Earned(true, true, true, 300000, 300000);
	Check(true_hold, "Genuine KotH hold victory (won_by_hold=true, team holds) awards HillVictory");

	// Inactive hill guard.
	bool const inactive = AchievementsLogic::Hill_Victory_Earned(false, true, true, 300000, 300000);
	Check(!inactive, "Inactive hill never awards HillVictory");
}

// The match notice's intake as achievements.cpp and the HUD run it: an unlock is queued for the notice
// when Feeds_Match_Notice allows, and the notice shows a queued id only if the match's earned list has it.
struct NoticeModel {
	std::vector<std::string> Fresh;
	std::vector<std::string> Earned;
	bool MatchOpen = false;
	bool ScenarioActive = false;

	void Unlock(char const * id)
	{
		if (AchievementsLogic::Feeds_Match_Notice(MatchOpen, ScenarioActive)) Fresh.push_back(id);
		if (MatchOpen) Earned.push_back(id);
	}

	// What the notice would show (and announce) if the HUD drew a frame now.
	std::vector<std::string> Shown(void)
	{
		std::vector<std::string> shown;
		for (std::string const & id : Fresh) {
			if (std::find(Earned.begin(), Earned.end(), id) != Earned.end()) shown.push_back(id);
		}
		Fresh.clear();
		return(shown);
	}
};


void Test_End_Of_Match_Awards_Stay_With_Their_Match(void)
{
	NoticeModel m;
	m.ScenarioActive = true;
	m.MatchOpen = true;
	m.Unlock("FIRSTBLOOD");
	Check(m.Shown() == std::vector<std::string>{"FIRSTBLOOD"}, "an unlock during play comes up in the match notice");

	// The match ends: ScenarioActive goes first, then the end-of-match awards are made.
	m.ScenarioActive = false;
	m.Unlock("QUICKWIN");
	m.MatchOpen = false;
	Check(m.Earned.size() == 2, "the end-of-match award is still on the score screen's list");

	// A tour result recorded on the map screen awards outside any match.
	m.MatchOpen = true;
	m.Unlock("TOURSTEP");
	m.MatchOpen = false;

	// The next match draws its first frame before its first logic tick resets the earned list.
	m.ScenarioActive = true;
	Check(m.Shown().empty(), "the next match's first frame announces nothing left from the last match");
}

} // namespace

int main(void)
{
	Test_Catalog_Contract();
	Test_Multiplayer_Fifty_Wins_Past_Ring_Buffer();
	Test_Tour_Of_Duty_Offered_Modes_And_Retired_Filter();
	Test_Koth_Hold_Victory_Check();
	Test_End_Of_Match_Awards_Stay_With_Their_Match();

	std::printf("\nSummary: %d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
