/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "playstats.h"

#include "addon.h"
#include "aiprofilectl.h"
#include "campaign.h"
#include "cheats.h"
#include "computerlevel.h"
#include "dbgprint.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "ini.h"
#include "profile.h"
#include "rawfile.h"
#include "scenario.h"
#include "session.h"
#include "shellscore.h"
#include "spawner.h"
#include "horde.h"
#include "cmdstats.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <string>
#include <vector>


namespace {

char const * const RecordFile = "RECORD.INI";
int const FormatVersion = 1;
size_t const MAP_NAME_MAX = 60;

char const * const CategoryKeys[STATS_CATEGORY_COUNT] = {"All", "Campaign", "Skirmish", "LAN", "Online"};
char const * const CategoryNames[STATS_CATEGORY_COUNT] = {"ALL", "CAMPAIGN", "SKIRMISH", "LAN", "ONLINE"};
char const * const CampaignKeys[STATS_CAMPAIGN_COUNT] = {"GDI", "Nod", "FirestormGDI", "FirestormNod"};
char const * const CampaignNames[STATS_CAMPAIGN_COUNT] = {"GDI", "NOD", "FIRESTORM GDI", "FIRESTORM NOD"};
char const * const ResultKeys[STATS_RESULT_COUNT] = {"Win", "Loss", "Abort", "Disconnect"};

bool Armed = false;


std::string Path(void)
{
	return(Profiles.File_Name(RecordFile));
}


/// <summary>
/// Reads an INI from the disk. A missing file leaves the INI empty.
/// </summary>
/// <returns>bool; Was the file there?</returns>
bool Load_Ini(std::string const & path, INIClass & ini)
{
	RawFileClass file(path.c_str());
	if (!file.Is_Available()) {
		return(false);
	}
	ini.Load(file);
	return(true);
}


/// <summary>
/// Reads the record, falling back on the copy kept from the write before when the file is
/// missing its header, as a file cut short or damaged would be.
/// </summary>
void Load_Record(INIClass & ini)
{
	std::string const path = Path();
	if (Load_Ini(path, ini) && ini.Get_Int("Record", "Version", 0) > 0) {
		return;
	}

	INIClass backup;
	if (Load_Ini(path + ".bak", backup) && backup.Get_Int("Record", "Version", 0) > 0) {
		DebugString("[Stats] %s was unreadable; using the copy from the write before.\n", path.c_str());
		ini.Clear();
		Load_Ini(path + ".bak", ini);
	}
}


/// <summary>
/// Replaces the record atomically: written beside the old one, then moved into place, with
/// the copy it replaces kept as a .bak.
/// </summary>
bool Save_Record(INIClass const & ini)
{
	std::string const path = Path();
	std::string const temp = path + ".tmp";
	DeleteFileA(temp.c_str());
	{
		RawFileClass file(temp.c_str());
		ini.Save(file);
		file.Close();
	}

	WIN32_FILE_ATTRIBUTE_DATA data;
	if (!GetFileAttributesExA(temp.c_str(), GetFileExInfoStandard, &data) || (data.nFileSizeLow == 0 && data.nFileSizeHigh == 0)) {
		DeleteFileA(temp.c_str());
		DebugString("[Stats] Could not write %s.\n", path.c_str());
		return(false);
	}
	if (GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
		CopyFileA(path.c_str(), (path + ".bak").c_str(), FALSE);
	}
	if (!MoveFileExA(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
		DeleteFileA(temp.c_str());
		DebugString("[Stats] Could not replace %s.\n", path.c_str());
		return(false);
	}
	return(true);
}


int Add(int a, int b)
{
	if (b <= 0) return(std::max(a, 0));
	return(a > INT_MAX - b ? INT_MAX : std::max(a, 0) + b);
}


int Read(INIClass const & ini, char const * section, char const * entry)
{
	return(std::max(ini.Get_Int(section, entry, 0), 0));
}


std::string Now_Text(void)
{
	char text[32];
	time_t now = time(nullptr);
	struct tm local;
	if (localtime_s(&local, &now) != 0 || strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &local) == 0) {
		return(std::string());
	}
	return(text);
}


/// <summary>
/// Makes a map's name safe to use as an INI key and as a field of a history line.
/// </summary>
std::string Clean_Name(char const * name)
{
	std::string text;
	for (char const * at = name; at != nullptr && *at != '\0'; at++) {
		unsigned char c = (unsigned char)*at;
		if (c < 32 || c == '=' || c == ';' || c == '[' || c == ']' || c == '|' || c == ',') {
			c = ' ';
		}
		if (c == ' ' && (text.empty() || text.back() == ' ')) continue;
		text.push_back((char)c);
	}
	while (!text.empty() && text.back() == ' ') text.pop_back();
	if (text.size() > MAP_NAME_MAX) text.resize(MAP_NAME_MAX);
	return(text.empty() ? std::string("Unknown") : text);
}


std::vector<std::string> Split(std::string const & text, char separator)
{
	std::vector<std::string> fields;
	size_t start = 0;
	for (;;) {
		size_t end = text.find(separator, start);
		fields.push_back(text.substr(start, end == std::string::npos ? std::string::npos : end - start));
		if (end == std::string::npos) break;
		start = end + 1;
	}
	return(fields);
}


int Field_Int(std::vector<std::string> const & fields, size_t index, int fallback = 0)
{
	return(index < fields.size() && !fields[index].empty() ? atoi(fields[index].c_str()) : fallback);
}


void Read_Totals(INIClass const & ini, char const * section, PlayStatsTotalsType & totals)
{
	totals.Played = Read(ini, section, "Played");
	totals.Wins = Read(ini, section, "Wins");
	totals.Losses = Read(ini, section, "Losses");
	totals.Aborts = Read(ini, section, "Aborts");
	totals.Disconnects = Read(ini, section, "Disconnects");
	totals.Seconds = Read(ini, section, "Seconds");
	totals.Longest = Read(ini, section, "Longest");
	totals.Tracked = Read(ini, section, "Tracked");
	totals.UnitsBuilt = Read(ini, section, "UnitsBuilt");
	totals.UnitsKilled = Read(ini, section, "UnitsKilled");
	totals.UnitsLost = Read(ini, section, "UnitsLost");
	totals.StructuresBuilt = Read(ini, section, "StructuresBuilt");
	totals.StructuresDestroyed = Read(ini, section, "StructuresDestroyed");
	totals.StructuresLost = Read(ini, section, "StructuresLost");
	totals.Harvested = Read(ini, section, "Harvested");
	totals.Spent = Read(ini, section, "Spent");
	totals.AsGDI = Read(ini, section, "AsGDI");
	totals.AsNod = Read(ini, section, "AsNod");
	totals.WinsGDI = Read(ini, section, "WinsGDI");
	totals.WinsNod = Read(ini, section, "WinsNod");
	totals.HumanWins = Read(ini, section, "HumanWins");
	totals.HumanDecided = std::max(Read(ini, section, "HumanDecided"), totals.HumanWins);
	totals.Streak = ini.Get_Int(section, "Streak", 0);
	totals.BestStreak = Read(ini, section, "BestStreak");
	totals.WorstStreak = Read(ini, section, "WorstStreak");
	totals.LastPlayed = ini.Get_String(section, "LastPlayed");

	// A hand-edited or damaged file may disagree with itself; the parts never exceed the whole.
	totals.Played = std::max(totals.Played, totals.Wins + totals.Losses + totals.Aborts + totals.Disconnects);
	totals.Longest = std::min(totals.Longest, std::max(totals.Seconds, 0));
}


void Write_Totals(INIClass & ini, char const * section, PlayStatsTotalsType const & totals)
{
	ini.Put_Int(section, "Played", totals.Played);
	ini.Put_Int(section, "Wins", totals.Wins);
	ini.Put_Int(section, "Losses", totals.Losses);
	ini.Put_Int(section, "Aborts", totals.Aborts);
	ini.Put_Int(section, "Disconnects", totals.Disconnects);
	ini.Put_Int(section, "Seconds", totals.Seconds);
	ini.Put_Int(section, "Longest", totals.Longest);
	ini.Put_Int(section, "Tracked", totals.Tracked);
	ini.Put_Int(section, "UnitsBuilt", totals.UnitsBuilt);
	ini.Put_Int(section, "UnitsKilled", totals.UnitsKilled);
	ini.Put_Int(section, "UnitsLost", totals.UnitsLost);
	ini.Put_Int(section, "StructuresBuilt", totals.StructuresBuilt);
	ini.Put_Int(section, "StructuresDestroyed", totals.StructuresDestroyed);
	ini.Put_Int(section, "StructuresLost", totals.StructuresLost);
	ini.Put_Int(section, "Harvested", totals.Harvested);
	ini.Put_Int(section, "Spent", totals.Spent);
	ini.Put_Int(section, "AsGDI", totals.AsGDI);
	ini.Put_Int(section, "AsNod", totals.AsNod);
	ini.Put_Int(section, "WinsGDI", totals.WinsGDI);
	ini.Put_Int(section, "WinsNod", totals.WinsNod);
	ini.Put_Int(section, "HumanWins", totals.HumanWins);
	ini.Put_Int(section, "HumanDecided", totals.HumanDecided);
	ini.Put_Int(section, "Streak", totals.Streak);
	ini.Put_Int(section, "BestStreak", totals.BestStreak);
	ini.Put_Int(section, "WorstStreak", totals.WorstStreak);
	ini.Put_String(section, "LastPlayed", totals.LastPlayed.c_str());
}


std::vector<PlayStatsMapType> Read_Maps(INIClass const & ini, char const * section)
{
	std::vector<PlayStatsMapType> maps;
	int count = ini.Entry_Count(section);
	for (int index = 0; index < count; index++) {
		char const * name = ini.Get_Entry(section, index);
		if (name == nullptr || *name == '\0') continue;
		std::vector<std::string> fields = Split(ini.Get_String(section, name), ',');
		PlayStatsMapType map;
		map.Name = name;
		map.Played = std::max(Field_Int(fields, 0), 0);
		map.Wins = std::max(Field_Int(fields, 1), 0);
		map.Losses = std::max(Field_Int(fields, 2), 0);
		map.Seconds = std::max(Field_Int(fields, 3), 0);
		if (map.Played > 0) maps.push_back(map);
	}
	return(maps);
}


void Sort_Maps(std::vector<PlayStatsMapType> & maps)
{
	std::stable_sort(maps.begin(), maps.end(), [](PlayStatsMapType const & a, PlayStatsMapType const & b) {
		if (a.Played != b.Played) return(a.Played > b.Played);
		return(_stricmp(a.Name.c_str(), b.Name.c_str()) < 0);
	});
}


std::string History_Key(int index)
{
	char key[8];
	snprintf(key, sizeof(key), "%02d", index + 1);
	return(key);
}


std::vector<PlayStatsMatchType> Read_History(INIClass const & ini)
{
	std::vector<PlayStatsMatchType> history;
	for (int index = 0; index < PLAY_STATS_HISTORY_MAX; index++) {
		std::string line = ini.Get_String("History", History_Key(index).c_str());
		if (line.empty()) continue;
		std::vector<std::string> fields = Split(line, '|');
		if (fields.size() < 6) continue;

		PlayStatsMatchType match;
		match.When = fields[0];
		match.Category = STATS_SKIRMISH;
		for (int category = STATS_CAMPAIGN; category < STATS_CATEGORY_COUNT; category++) {
			if (_stricmp(fields[1].c_str(), CategoryKeys[category]) == 0) match.Category = category;
		}
		match.Map = fields[2];
		match.Nod = _stricmp(fields[3].c_str(), "Nod") == 0;
		match.Result = STATS_LOSS;
		for (int result = 0; result < STATS_RESULT_COUNT; result++) {
			if (_stricmp(fields[4].c_str(), ResultKeys[result]) == 0) match.Result = result;
		}
		match.Seconds = std::max(Field_Int(fields, 5), 0);
		match.Opponents = std::clamp(Field_Int(fields, 6), 0, 7);
		match.Difficulty = std::clamp(Field_Int(fields, 7, -1), -1, 2);
		match.Apm = std::max(Field_Int(fields, 8, -1), -1);
		if (fields.size() > 9) {
			std::vector<std::string> const figures = Split(fields[9], ',');
			if (figures.size() >= 9) {
				int * const targets[] = {&match.UnitsBuilt, &match.UnitsLost, &match.UnitsKilled, &match.StructuresBuilt, &match.StructuresLost, &match.StructuresKilled, &match.Earned, &match.Spent, &match.PeakArmy};
				for (int index = 0; index < 9; index++) *targets[index] = std::max(Field_Int(figures, (size_t)index, -1), -1);
			}
		}
		if (fields.size() > 10 && !fields[10].empty()) {
			std::vector<std::string> const curve = Split(fields[10], ';');
			for (size_t index = 0; index < curve.size() && (int)match.ApmCurve.size() < PLAY_STATS_CURVE_MAX; index++) {
				match.ApmCurve.push_back(std::max(atoi(curve[index].c_str()), 0));
			}
		}
		history.push_back(match);
	}
	return(history);
}


std::string History_Line(PlayStatsMatchType const & match)
{
	char numbers[64];
	snprintf(numbers, sizeof(numbers), "%d|%d|%d", match.Seconds, match.Opponents, match.Difficulty);
	std::string line = match.When + '|' + CategoryKeys[match.Category] + '|' + match.Map + '|' + (match.Nod ? "Nod" : "GDI") + '|' + ResultKeys[match.Result] + '|' + numbers;
	if (match.Apm < 0) {
		return(line);
	}
	char figures[160];
	snprintf(figures, sizeof(figures), "|%d|%d,%d,%d,%d,%d,%d,%d,%d,%d|", match.Apm, match.UnitsBuilt, match.UnitsLost, match.UnitsKilled,
		match.StructuresBuilt, match.StructuresLost, match.StructuresKilled, match.Earned, match.Spent, match.PeakArmy);
	line += figures;
	for (size_t index = 0; index < match.ApmCurve.size(); index++) {
		if (index > 0) line += ';';
		line += std::to_string(match.ApmCurve[index]);
	}
	return(line);
}


/// <summary>
/// The kind of game being played, from how it was started.
/// </summary>
int Current_Category(void)
{
	switch (Session.Type) {
		case GAME_NORMAL:
			return(STATS_CAMPAIGN);

		case GAME_SKIRMISH:
		case GAME_WDT:
			return(STATS_SKIRMISH);

		// A match launched through a CnCNet relay is played online; one whose machines reach
		// each other directly, as the client's LAN mode arranges, is a local network game.
		case GAME_INTERNET:
			return(Spawner_Is_Tunnelled() ? STATS_ONLINE : STATS_LAN);

		default:
			return(STATS_LAN);
	}
}


int Current_Campaign(bool nod)
{
	bool firestorm = false;
	if (Scen->Campaign >= 0 && Scen->Campaign < Campaigns.Count() && Campaigns[Scen->Campaign] != nullptr) {
		CampaignClass const * campaign = Campaigns[Scen->Campaign];
		firestorm = campaign->RequiredAddon == ADDON_FIRESTORM || campaign->CDNumber == 2;
	} else {
		firestorm = Addon_Enabled(ADDON_FIRESTORM);
	}
	if (firestorm) return(nod ? STATS_CAMPAIGN_FS_NOD : STATS_CAMPAIGN_FS_GDI);
	return(nod ? STATS_CAMPAIGN_NOD : STATS_CAMPAIGN_GDI);
}


bool Takes_Part(HouseClass const * house)
{
	return(house != nullptr && !house->Class->IsMultiplayPassive && !house->IsObserver && !Horde::Is_Horde(house));
}


void Fold(PlayStatsTotalsType & totals, PlayStatsResultType result, bool nod, int seconds, bool tracked,
	int ubuilt, int ukilled, int ulost, int sbuilt, int skilled, int slost, int harvested, int spent, std::string const & when,
	bool human_only = false)
{
	totals.Played = Add(totals.Played, 1);
	switch (result) {
		case STATS_WIN:
			totals.Wins = Add(totals.Wins, 1);
			totals.Streak = totals.Streak > 0 ? totals.Streak + 1 : 1;
			break;
		case STATS_LOSS:
			totals.Losses = Add(totals.Losses, 1);
			totals.Streak = totals.Streak < 0 ? totals.Streak - 1 : -1;
			break;
		case STATS_ABORT:
			// Leaving a game ends a run of wins, as a loss would.
			totals.Aborts = Add(totals.Aborts, 1);
			totals.Streak = std::min(totals.Streak, 0);
			break;
		default:
			// A lost connection is nobody's result, so a run carries on past it.
			totals.Disconnects = Add(totals.Disconnects, 1);
			break;
	}
	totals.BestStreak = std::max(totals.BestStreak, totals.Streak);
	totals.WorstStreak = std::max(totals.WorstStreak, -totals.Streak);

	totals.Seconds = Add(totals.Seconds, seconds);
	totals.Longest = std::max(totals.Longest, seconds);
	if (tracked) {
		totals.Tracked = Add(totals.Tracked, 1);
		totals.UnitsBuilt = Add(totals.UnitsBuilt, ubuilt);
		totals.StructuresBuilt = Add(totals.StructuresBuilt, sbuilt);
	}
	totals.UnitsKilled = Add(totals.UnitsKilled, ukilled);
	totals.UnitsLost = Add(totals.UnitsLost, ulost);
	totals.StructuresDestroyed = Add(totals.StructuresDestroyed, skilled);
	totals.StructuresLost = Add(totals.StructuresLost, slost);
	totals.Harvested = Add(totals.Harvested, harvested);
	totals.Spent = Add(totals.Spent, spent);
	if (nod) {
		totals.AsNod = Add(totals.AsNod, 1);
		if (result == STATS_WIN) totals.WinsNod = Add(totals.WinsNod, 1);
	} else {
		totals.AsGDI = Add(totals.AsGDI, 1);
		if (result == STATS_WIN) totals.WinsGDI = Add(totals.WinsGDI, 1);
	}
	if (human_only) {
		if (result == STATS_WIN) {
			totals.HumanWins = Add(totals.HumanWins, 1);
			totals.HumanDecided = Add(totals.HumanDecided, 1);
		} else if (result == STATS_LOSS) {
			totals.HumanDecided = Add(totals.HumanDecided, 1);
		}
	}
	totals.LastPlayed = when;
}

}


char const * Play_Stats_Category_Name(int category)
{
	return(category >= 0 && category < STATS_CATEGORY_COUNT ? CategoryNames[category] : "");
}


char const * Play_Stats_Campaign_Name(int campaign)
{
	return(campaign >= 0 && campaign < STATS_CAMPAIGN_COUNT ? CampaignNames[campaign] : "");
}


char const * Play_Stats_Difficulty_Name(int difficulty)
{
	switch (difficulty) {
		case DIFF_EASY: return("EASY");
		case DIFF_NORMAL: return("NORMAL");
		case DIFF_HARD: return("HARD");
	}
	return("");
}


bool Play_Stats_Load(PlayStatsType & stats)
{
	stats = PlayStatsType();
	if (Profiles.Name().empty()) {
		return(false);
	}

	INIClass ini;
	Load_Record(ini);

	for (int category = 0; category < STATS_CATEGORY_COUNT; category++) {
		std::string section = std::string("Totals.") + CategoryKeys[category];
		Read_Totals(ini, section.c_str(), stats.Totals[category]);
		if (category != STATS_ALL) {
			std::string maps = std::string("Maps.") + CategoryKeys[category];
			stats.Maps[category] = Read_Maps(ini, maps.c_str());
		}
	}

	// Every category's maps together, a map played in more than one counted once.
	std::map<std::string, PlayStatsMapType> merged;
	for (int category = STATS_CAMPAIGN; category < STATS_CATEGORY_COUNT; category++) {
		for (PlayStatsMapType const & map : stats.Maps[category]) {
			std::string key = map.Name;
			for (char & c : key) c = (char)toupper((unsigned char)c);
			PlayStatsMapType & into = merged[key];
			if (into.Name.empty()) into.Name = map.Name;
			into.Played = Add(into.Played, map.Played);
			into.Wins = Add(into.Wins, map.Wins);
			into.Losses = Add(into.Losses, map.Losses);
			into.Seconds = Add(into.Seconds, map.Seconds);
		}
	}
	for (auto const & entry : merged) stats.Maps[STATS_ALL].push_back(entry.second);
	for (int category = 0; category < STATS_CATEGORY_COUNT; category++) Sort_Maps(stats.Maps[category]);

	stats.History = Read_History(ini);

	for (int campaign = 0; campaign < STATS_CAMPAIGN_COUNT; campaign++) {
		std::string section = std::string("Campaign.") + CampaignKeys[campaign];
		PlayStatsCampaignRecordType & record = stats.Campaigns[campaign];
		record.Won = Read(ini, section.c_str(), "Won");
		record.Lost = Read(ini, section.c_str(), "Lost");
		record.Seconds = Read(ini, section.c_str(), "Seconds");
		record.BestSeconds = Read(ini, section.c_str(), "BestSeconds");
		record.BestMission = ini.Get_String(section.c_str(), "BestMission");
		record.LastDifficulty = std::clamp(ini.Get_Int(section.c_str(), "LastDifficulty", -1), -1, 2);
	}
	stats.CampaignWinsByDifficulty[0] = Read(ini, "Campaign.Difficulty", "Easy");
	stats.CampaignWinsByDifficulty[1] = Read(ini, "Campaign.Difficulty", "Normal");
	stats.CampaignWinsByDifficulty[2] = Read(ini, "Campaign.Difficulty", "Hard");

	return(stats.Totals[STATS_ALL].Played > 0);
}


std::vector<int> Play_Stats_Apm_Curve(HouseClass const * house, int points)
{
	std::vector<int> curve;
	if (house == nullptr || points <= 0 || Frame <= 0) {
		return(curve);
	}
	int const full = Frame / TICKS_PER_MINUTE;
	int const into = Frame % TICKS_PER_MINUTE;
	std::vector<float> minutes;
	for (int minute = 0; minute < full; minute++) {
		minutes.push_back((float)CommandStats::In_Minute(house, minute));
	}
	if (into * 4 >= TICKS_PER_MINUTE) {
		minutes.push_back(CommandStats::In_Minute(house, full) * (float)TICKS_PER_MINUTE / (float)std::max(into, 1));
	}
	int const count = (int)minutes.size();
	int const shown = std::min(count, points);
	for (int point = 0; point < shown; point++) {
		int const first = point * count / shown;
		int const last = std::max((point + 1) * count / shown, first + 1);
		float sum = 0.0f;
		for (int minute = first; minute < last; minute++) sum += minutes[minute];
		curve.push_back((int)(sum / (float)(last - first) + 0.5f));
	}
	return(curve);
}


void Play_Stats_Arm(void)
{
	Armed = true;
}


/// <summary>
/// Folds the game that is ending into the active profile's record. Called as the outcome is
/// decided and before anything else is torn down; it only reads the game, and writes the
/// record once.
/// </summary>
/// <param name="result">How the game ended for the local player.</param>
void Play_Stats_Record(PlayStatsResultType result)
{
	if (!Armed) {
		return;
	}
	Armed = false;

	// A match that used cheats is unrated (cheats.h).
	if (Cheats::Match_Unrated()) {
		return;
	}
	if (Session.Play || Scen == nullptr || PlayerPtr == nullptr || PlayerPtr->IsObserver || Profiles.Name().empty()) {
		return;
	}
	if (Spawner_Benchmark_Frames() > 0) {
		return;
	}

	int const category = Current_Category();
	int const seconds = std::max((int)(Scen->ElapsedTimer.Value() / TIMER_SECOND), 0);
	bool const nod = PlayerPtr->Class->Side == SIDE_NOD;
	std::string const when = Now_Text();
	if (result == STATS_WIN || result == STATS_LOSS) {
		AIProfileControl::Match_End(result == STATS_WIN, when.c_str());
	}
	std::string const map = Clean_Name(Scen->Description[0] != '\0' ? Scen->Description : Scen->ScenarioName);

	int ukilled = 0;
	int skilled = 0;
	for (int index = 0; index < 20; index++) {
		ukilled += std::max(PlayerPtr->UnitsKilled[index], 0);
		skilled += std::max(PlayerPtr->BuildingsKilled[index], 0);
	}
	// What was built comes from the score screen's watcher, which saw the whole game.
	int ubuilt = 0;
	int sbuilt = 0;
	bool tracked = false;
	ShellScoreRecordType watched;
	int const self = (int)PlayerPtr->HeapID;
	if (Shell_Score_Record(watched) && self >= 0 && self < (int)watched.UnitsBuilt.size() && self < (int)watched.StructuresBuilt.size()) {
		ubuilt = watched.UnitsBuilt[self];
		sbuilt = watched.StructuresBuilt[self];
		tracked = true;
	}

	// A match against computers is recorded at the level of the hardest one, read from the
	// handicap its house played on rather than from what a menu asked for.
	int opponents = 0;
	bool computers = false;
	int hardest = DIFF_HARD;
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass const * house = Houses[index];
		if (!Takes_Part(house) || house == PlayerPtr) continue;
		if (category == STATS_CAMPAIGN || !PlayerPtr->Is_Ally(house)) {
			if (category != STATS_CAMPAIGN) opponents++;
			if (!house->IsHuman) {
				computers = true;
				hardest = std::min(hardest, (int)house->Difficulty);
			}
		}
	}
	int difficulty = -1;
	if (category == STATS_CAMPAIGN) {
		difficulty = (int)Scen->Difficulty;
	} else if (computers) {
		difficulty = (int)Computer_Level(hardest);
	}
	if (difficulty < DIFF_EASY || difficulty > DIFF_HARD) difficulty = -1;

	INIClass ini;
	Load_Record(ini);
	ini.Put_Int("Record", "Version", FormatVersion);
	ini.Put_String("Record", "Profile", Profiles.Name().c_str());
	ini.Put_String("Record", "Updated", when.c_str());

	bool const human_only = (category == STATS_LAN || category == STATS_ONLINE) && opponents >= 1 && !computers;
	int const folds[] = {STATS_ALL, category};
	for (int target : folds) {
		std::string section = std::string("Totals.") + CategoryKeys[target];
		PlayStatsTotalsType totals;
		Read_Totals(ini, section.c_str(), totals);
		Fold(totals, result, nod, seconds, tracked, ubuilt, ukilled, PlayerPtr->UnitsLost, sbuilt, skilled,
			PlayerPtr->BuildingsLost, (int)std::min<unsigned>(PlayerPtr->HarvestedCredits, INT_MAX),
			(int)std::min<unsigned>(PlayerPtr->CreditsSpent, INT_MAX), when, human_only);
		Write_Totals(ini, section.c_str(), totals);
	}

	// The map's own record: name = played, wins, losses, seconds.
	std::string const mapsection = std::string("Maps.") + CategoryKeys[category];
	std::vector<std::string> fields = Split(ini.Get_String(mapsection.c_str(), map.c_str()), ',');
	char value[96];
	snprintf(value, sizeof(value), "%d,%d,%d,%d",
		Add(std::max(Field_Int(fields, 0), 0), 1),
		Add(std::max(Field_Int(fields, 1), 0), result == STATS_WIN ? 1 : 0),
		Add(std::max(Field_Int(fields, 2), 0), result == STATS_LOSS ? 1 : 0),
		Add(std::max(Field_Int(fields, 3), 0), seconds));
	ini.Put_String(mapsection.c_str(), map.c_str(), value);

	if (category == STATS_CAMPAIGN) {
		int const campaign = Current_Campaign(nod);
		std::string const section = std::string("Campaign.") + CampaignKeys[campaign];
		if (result == STATS_WIN) {
			ini.Put_Int(section.c_str(), "Won", Add(Read(ini, section.c_str(), "Won"), 1));
			int best = Read(ini, section.c_str(), "BestSeconds");
			if (seconds > 0 && (best <= 0 || seconds < best)) {
				ini.Put_Int(section.c_str(), "BestSeconds", seconds);
				ini.Put_String(section.c_str(), "BestMission", map.c_str());
			}
			if (difficulty >= DIFF_EASY) {
				static char const * const _keys[] = {"Easy", "Normal", "Hard"};
				ini.Put_Int("Campaign.Difficulty", _keys[difficulty], Add(Read(ini, "Campaign.Difficulty", _keys[difficulty]), 1));
			}
		} else if (result == STATS_LOSS) {
			ini.Put_Int(section.c_str(), "Lost", Add(Read(ini, section.c_str(), "Lost"), 1));
		}
		ini.Put_Int(section.c_str(), "Seconds", Add(Read(ini, section.c_str(), "Seconds"), seconds));
		ini.Put_Int(section.c_str(), "LastDifficulty", difficulty);
	}

	// The newest match first, the oldest falling off the end.
	PlayStatsMatchType match;
	match.When = when;
	match.Category = category;
	match.Map = map;
	match.Nod = nod;
	match.Result = result;
	match.Seconds = seconds;
	match.Opponents = opponents;
	match.Difficulty = difficulty;
	match.Apm = std::max(CommandStats::Average_APM(PlayerPtr), 0);
	match.ApmCurve = Play_Stats_Apm_Curve(PlayerPtr, PLAY_STATS_CURVE_MAX);
	match.UnitsBuilt = tracked ? ubuilt : -1;
	match.UnitsLost = std::max(PlayerPtr->UnitsLost, 0);
	match.UnitsKilled = ukilled;
	match.StructuresBuilt = tracked ? sbuilt : -1;
	match.StructuresLost = std::max(PlayerPtr->BuildingsLost, 0);
	match.StructuresKilled = skilled;
	match.Earned = (int)std::min<unsigned>(PlayerPtr->HarvestedCredits, INT_MAX);
	match.Spent = (int)std::min<unsigned>(PlayerPtr->CreditsSpent, INT_MAX);
	if (tracked && self < (int)watched.Army.size()) {
		for (int value : watched.Army[self]) match.PeakArmy = std::max(match.PeakArmy, value);
	}
	std::vector<PlayStatsMatchType> history = Read_History(ini);
	history.insert(history.begin(), match);
	if ((int)history.size() > PLAY_STATS_HISTORY_MAX) history.resize(PLAY_STATS_HISTORY_MAX);
	ini.Clear("History");
	for (int index = 0; index < (int)history.size(); index++) {
		ini.Put_String("History", History_Key(index).c_str(), History_Line(history[index]).c_str());
	}

	Save_Record(ini);
	DebugString("[Stats] Recorded %s %s on %s, %d s.\n", CategoryKeys[category], ResultKeys[result], map.c_str(), seconds);
}
