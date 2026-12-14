/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "achievements.h"
#include "achievementslogic.h"

#include "_map.h"
#include "aircraft.h"
#include "airctype.h"
#include "building.h"
#include "builtype.h"
#include "campaign.h"
#include "ccfile.h"
#include "cell.h"
#include "cheats.h"
#include "computerlevel.h"
#include "dbgprint.h"
#include "gamemode.h"
#include "horde.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "ini.h"
#include "ion.h"
#include "playstats.h"
#include "profile.h"
#include "scenario.h"
#include "session.h"
#include "spawner.h"
#include "stimer.h"
#include "suprtype.h"
#include "techno.h"
#include "unit.h"
#include "unittype.h"
#include "vector.h"
#include "worlddom.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <string>
#include <vector>


namespace {

int const CATALOG_VERSION_DEFAULT = 1;
int const FILE_VERSION = 1;
int const SET_MAX = 64;
int const CAMPAIGN_SLOTS = 16;

char const * const CategoryKeys[ACH_CAT_COUNT] = {
	"CampaignGDI", "CampaignNod", "Firestorm", "Skirmish", "GameModes",
	"WorldDomination", "Multiplayer", "CombatEconomy", "ExplorationEggs", "Mastery"
};
char const * const CategoryNames[ACH_CAT_COUNT] = {
	"CAMPAIGN: GDI", "CAMPAIGN: NOD", "FIRESTORM", "SKIRMISH", "GAME MODES",
	"WORLD DOMINATION", "MULTIPLAYER", "COMBAT & ECONOMY", "EXPLORATION", "MASTERY"
};
char const * const CategoryShort[ACH_CAT_COUNT] = {
	"GDI", "NOD", "FIRESTORM", "SKIRMISH", "GAME MODES",
	"WORLD TOUR", "MULTIPLAYER", "COMBAT", "EXPLORATION", "MASTERY"
};
char const * const TierKeys[ACH_TIER_COUNT] = {"Bronze", "Silver", "Gold", "Single"};

// The Tiberian Sun and Firestorm mission maps, so the campaign record can be read without the
// campaign tables, which are only loaded once the rules are.
char const * const GdiMaps[] = {
	"GDI1A", "GDI2A", "GDI3A", "GDI3B", "GDI4A", "GDI5A", "GDI5B", "GDI5C", "GDI6A", "GDI6B", "GDI7A", "GDI8A",
	"GDI9A", "GDI9B", "GDI9C", "GDI9D", "GDI10A", "GDI10B", "GDI11A", "GDI12A"
};
char const * const NodMaps[] = {
	"NOD1A", "NOD2A", "NOD3A", "NOD3B", "NOD4A", "NOD4B", "NOD5A", "NOD6A", "NOD6B", "NOD6C", "NOD7A", "NOD7B",
	"NOD8A", "NOD9A", "NOD9B", "NOD10A", "NOD11A", "NOD12A", "NOD12B"
};
char const * const FsGdiMaps[] = {
	"FSGDI01", "FSGDI02", "FSGDI03", "FSGDI04", "FSGDI05", "FSGDI06", "FSGDI07", "FSGDI08", "FSGDI09"
};
char const * const FsNodMaps[] = {
	"FSNOD01", "FSNOD02", "FSNOD03", "FSNOD04", "FSNOD05", "FSNOD06", "FSNOD07", "FSNOD08", "FSNOD09"
};
char const * const CampaignNames[4] = {"GDI1", "NOD1", "GDIFS", "NODFS"};
char const * const CampaignPrefix[4] = {"GDI", "NOD", "FSGDI", "FSNOD"};

std::vector<AchievementDefType> Catalog;
std::vector<AchievementProgressType> State;
std::vector<std::vector<std::string>> Sets;
bool CatalogTried = false;
int CatalogVersion = CATALOG_VERSION_DEFAULT;
std::string LoadedProfile;
bool ProfileLoaded = false;
unsigned long long Stamp = 0;
int PendingRetro = 0;
std::vector<std::string> Fresh;

// What the match being played has earned, while one is being recorded.
bool MatchOpen = false;
std::vector<std::string> MatchEarned;


std::string Trim(std::string text)
{
	size_t first = text.find_first_not_of(" \t\r\n");
	if (first == std::string::npos) return(std::string());
	size_t last = text.find_last_not_of(" \t\r\n");
	return(text.substr(first, last - first + 1));
}


std::string Upper(std::string text)
{
	for (char & c : text) c = (char)toupper((unsigned char)c);
	return(text);
}


std::vector<std::string> Split(std::string const & text)
{
	std::vector<std::string> parts;
	size_t start = 0;
	while (start <= text.size()) {
		size_t end = text.find(',', start);
		if (end == std::string::npos) end = text.size();
		parts.push_back(Trim(text.substr(start, end - start)));
		start = end + 1;
	}
	return(parts);
}


bool Is_Yes(std::string const & text)
{
	return(_stricmp(text.c_str(), "yes") == 0 || _stricmp(text.c_str(), "true") == 0 || text == "1");
}


int Parse_Key(char const * const * keys, int count, std::string const & text, int fallback)
{
	for (int index = 0; index < count; index++) {
		if (_stricmp(keys[index], text.c_str()) == 0) return(index);
	}
	return(fallback);
}


std::string Now_Text(void)
{
	char text[32];
	time_t now = time(NULL);
	struct tm local;
	if (localtime_s(&local, &now) != 0 || strftime(text, sizeof(text), "%Y-%m-%dT%H:%M:%S", &local) == 0) {
		return(std::string());
	}
	return(text);
}


// A leading integer, or the fallback when the text holds none.
int Parse_Int(std::string const & text, int fallback)
{
	char const * start = text.c_str();
	char * end = nullptr;
	long value = strtol(start, &end, 10);
	if (end == start) return(fallback);
	return((int)std::clamp(value, -2000000000L, 2000000000L));
}


void Load_Catalog(void)
{
	Catalog.clear();
	CatalogVersion = CATALOG_VERSION_DEFAULT;

	CCFileClass file("ACHIEVEMENTS.INI");
	if (!file.Is_Available()) {
		DebugString("Achievements: ACHIEVEMENTS.INI not found\n");
		return;
	}
	INIClass ini;
	ini.Load(file);
	file.Close();

	CatalogVersion = std::max(1, ini.Get_Int("Catalog", "Version", CATALOG_VERSION_DEFAULT));

	int const listed = ini.Entry_Count("Achievements");
	for (int row = 0; row < listed && row < 1000; row++) {
		char const * key = ini.Get_Entry("Achievements", row);
		if (key == nullptr) continue;
		std::string id = Trim(ini.Get_String("Achievements", key));
		if (id.empty() || !ini.Section_Present(id.c_str())) {
			DebugString("Achievements: %s is listed but has no section\n", id.c_str());
			continue;
		}
		bool duplicate = false;
		for (AchievementDefType const & seen : Catalog) {
			if (_stricmp(seen.Id.c_str(), id.c_str()) == 0) duplicate = true;
		}
		if (duplicate) continue;

		AchievementDefType def;
		def.Id = id;
		def.Name = Trim(ini.Get_String(id.c_str(), "Name"));
		def.Description = Trim(ini.Get_String(id.c_str(), "Description"));
		if (def.Name.empty()) {
			DebugString("Achievements: %s has no Name\n", id.c_str());
			continue;
		}
		int category = Parse_Key(CategoryKeys, ACH_CAT_COUNT, ini.Get_String(id.c_str(), "Category"), -1);
		if (category < 0) {
			DebugString("Achievements: %s has an unknown Category\n", id.c_str());
			continue;
		}
		def.Category = category;
		def.Tier = Parse_Key(TierKeys, ACH_TIER_COUNT, ini.Get_String(id.c_str(), "Tier"), ACH_TIER_BRONZE);
		def.Order = ini.Get_Int(id.c_str(), "Order", row + 1);
		def.Hidden = Is_Yes(ini.Get_String(id.c_str(), "Hidden"));
		def.Counter = _stricmp(ini.Get_String(id.c_str(), "Type").c_str(), "Counter") == 0;
		def.Goal = def.Counter ? std::clamp(ini.Get_Int(id.c_str(), "Goal", 1), 1, 100000000) : 1;
		def.Event = Trim(ini.Get_String(id.c_str(), "Event"));
		def.Glyph = Upper(Trim(ini.Get_String(id.c_str(), "Glyph")));
		def.Group = Trim(ini.Get_String(id.c_str(), "Group"));
		def.Retroactive = Is_Yes(ini.Get_String(id.c_str(), "Retroactive"));

		int const entries = ini.Entry_Count(id.c_str());
		for (int entry = 0; entry < entries && entry < 200; entry++) {
			char const * name = ini.Get_Entry(id.c_str(), entry);
			if (name != nullptr && _strnicmp(name, "Condition.", 10) == 0) {
				def.Conditions.push_back({name + 10, Trim(ini.Get_String(id.c_str(), name))});
			}
		}
		Catalog.push_back(def);
	}

	std::stable_sort(Catalog.begin(), Catalog.end(), [](AchievementDefType const & a, AchievementDefType const & b) {
		return(a.Category != b.Category ? a.Category < b.Category : a.Order < b.Order);
	});
	DebugString("Achievements: %d entries read from ACHIEVEMENTS.INI\n", (int)Catalog.size());
}


int Find(char const * id)
{
	for (int index = 0; index < (int)Catalog.size(); index++) {
		if (_stricmp(Catalog[index].Id.c_str(), id) == 0) return(index);
	}
	return(-1);
}


void Reset_State(void)
{
	State.assign(Catalog.size(), AchievementProgressType());
	Sets.assign(Catalog.size(), std::vector<std::string>());
}


bool Is_Date(std::string const & text)
{
	if (text.size() < 10 || text.size() > 24) return(false);
	for (char c : text) {
		if ((unsigned char)c < 0x20 || (unsigned char)c > 0x7E) return(false);
	}
	return(true);
}


std::vector<std::string> Offered_Mode_Ids(void)
{
	std::vector<std::string> ids;
	int const count = GameModes::Count();
	ids.reserve(count);
	for (int index = 0; index < count; index++) {
		char const * id = GameModes::At(index).ID;
		if (id != nullptr && id[0] != '\0') {
			ids.push_back(id);
		}
	}
	return(ids);
}


// Reads one profile's ACHIEVE.INI, forgiving whatever a hand edit left behind.
void Load_State(void)
{
	Reset_State();
	INIClass ini;
	if (!Profiles.Load_Achievements(ini)) {
		return;
	}

	std::vector<std::string> const offered = Offered_Mode_Ids();
	for (int index = 0; index < (int)Catalog.size(); index++) {
		AchievementDefType const & def = Catalog[index];
		AchievementProgressType & progress = State[index];

		if (ini.Is_Present("Progress", def.Id.c_str())) {
			std::vector<std::string> fields = Split(ini.Get_String("Progress", def.Id.c_str()));
			progress.Unlocked = fields.size() > 0 && Parse_Int(fields[0], 0) != 0;
			progress.Progress = fields.size() > 1 ? Parse_Int(fields[1], 0) : 0;
			if (fields.size() > 3 && Is_Date(fields[3])) progress.Date = fields[3];
			progress.Retroactive = fields.size() > 4 && fields[4] == "R";

			progress.Progress = std::clamp(progress.Progress, 0, def.Goal);
			if (progress.Progress >= def.Goal) progress.Unlocked = true;
			if (progress.Unlocked) progress.Progress = def.Goal;
		}

		if (ini.Is_Present("Sets", def.Id.c_str())) {
			for (std::string const & item : Split(ini.Get_String("Sets", def.Id.c_str()))) {
				if (!AchievementsLogic::Is_Valid_Set_Token(item)) continue;
				std::string name = Upper(item);
				if ((int)Sets[index].size() < SET_MAX
					&& std::find(Sets[index].begin(), Sets[index].end(), name) == Sets[index].end()) {
					Sets[index].push_back(name);
				}
			}
		}

		if (Is_Yes(def.Condition("RequireAllModes"))) {
			if (!offered.empty()) {
				Sets[index] = AchievementsLogic::Filter_Offered_Modes(Sets[index], offered, SET_MAX);
			} else {
				Sets[index].erase(
					std::remove_if(Sets[index].begin(), Sets[index].end(),
						[](std::string const & name) {return(AchievementsLogic::Is_Retired_Mode_Id(name));}),
					Sets[index].end());
			}
			if (!progress.Unlocked) {
				progress.Progress = std::min(progress.Progress, std::min(def.Goal, (int)Sets[index].size()));
			}
		}
	}
}


// Written on top of the file as it is, so entries this version does not know are kept.
void Save_State(void)
{
	INIClass ini;
	Profiles.Load_Achievements(ini);

	ini.Put_Int("Meta", "Version", FILE_VERSION);
	ini.Put_Int("Meta", "CatalogVersion", CatalogVersion);
	ini.Put_String("Meta", "Profile", Profiles.Name().c_str());
	ini.Put_String("Meta", "Updated", Now_Text().c_str());
	ini.Put_Int("Meta", "RetroScanned", 1);

	for (int index = 0; index < (int)Catalog.size(); index++) {
		AchievementDefType const & def = Catalog[index];
		AchievementProgressType const & progress = State[index];
		if (progress.Unlocked || progress.Progress > 0) {
			char line[96];
			snprintf(line, sizeof(line), "%d,%d,%d,%s%s", progress.Unlocked ? 1 : 0, progress.Progress, def.Goal,
				progress.Date.c_str(), progress.Retroactive ? ",R" : "");
			ini.Put_String("Progress", def.Id.c_str(), line);
		}
		if (!Sets[index].empty()) {
			std::string joined;
			for (std::string const & item : Sets[index]) {
				if (!joined.empty()) joined += ",";
				joined += item;
			}
			ini.Put_String("Sets", def.Id.c_str(), joined.c_str());
		}
	}

	Profiles.Save_Achievements(ini);
}


void Unlock(int index, bool retro)
{
	AchievementProgressType & progress = State[index];
	if (progress.Unlocked) return;
	progress.Unlocked = true;
	progress.Progress = Catalog[index].Goal;
	progress.Date = Now_Text();
	progress.Retroactive = retro;
	if (retro) {
		PendingRetro++;
	} else {
		if (AchievementsLogic::Feeds_Match_Notice(MatchOpen, ScenarioActive)) Fresh.push_back(Catalog[index].Id);
		if (MatchOpen) MatchEarned.push_back(Catalog[index].Id);
	}
}


// Raises an entry's progress, never lowers it, and unlocks it at its goal.
bool Raise(int index, int value, bool retro)
{
	AchievementProgressType & progress = State[index];
	value = std::clamp(value, 0, Catalog[index].Goal);
	bool changed = false;
	if (value > progress.Progress) {
		progress.Progress = value;
		changed = true;
	}
	if (progress.Progress >= Catalog[index].Goal && !progress.Unlocked) {
		Unlock(index, retro);
		changed = true;
	}
	return(changed);
}


// Entries that count other entries: the four hard clears, and the halfway and complete marks.
bool Update_Meta(bool retro)
{
	bool any = false;
	for (int pass = 0; pass < 4; pass++) {
		bool changed = false;
		int unlocked = 0;
		for (AchievementProgressType const & progress : State) {
			if (progress.Unlocked) unlocked++;
		}
		for (int index = 0; index < (int)Catalog.size(); index++) {
			AchievementDefType const & def = Catalog[index];
			std::string required = def.Condition("RequireAchievements");
			bool others = Is_Yes(def.Condition("ExcludeSelf"));
			if (required.empty() && !others) continue;

			int count = 0;
			if (!required.empty()) {
				for (std::string const & id : Split(required)) {
					int other = Find(id.c_str());
					if (other >= 0 && other != index && State[other].Unlocked) count++;
				}
			} else {
				count = unlocked - (State[index].Unlocked ? 1 : 0);
			}
			if (Raise(index, count, retro)) changed = true;
		}
		any = any || changed;
		if (!changed) break;
	}
	return(any);
}


// What the retroactive scan reads from the profile's other files.
struct RetroFactsType
{
	std::map<std::string, int> Best;		// Completed mission map, to its best difficulty (-1 when none was kept).
	bool CampaignDone[4] = {false, false, false, false};
	PlayStatsType Stats;
	int WdtSide = 0;
	int WdtCycle = 0;
	unsigned char WdtOwners[60];
};


int Campaign_Of(std::string const & map)
{
	for (int campaign = 3; campaign >= 0; campaign--) {
		size_t length = strlen(CampaignPrefix[campaign]);
		if (_strnicmp(map.c_str(), CampaignPrefix[campaign], length) == 0 && isdigit((unsigned char)map[length])) {
			return(campaign);
		}
	}
	return(-1);
}


// The stage a map belongs to: the number after the side's letters.
int Stage_Of(std::string const & map)
{
	int campaign = Campaign_Of(map);
	return(campaign < 0 ? 0 : atoi(map.c_str() + strlen(CampaignPrefix[campaign])));
}


void Read_Campaign_Facts(RetroFactsType & facts)
{
	INIClass record;
	if (!Profiles.Load_Campaign_Record(record)) {
		return;
	}

	struct {
		char const * const * Maps;
		int Count;
	} const lists[] = {
		{GdiMaps, (int)(sizeof(GdiMaps) / sizeof(GdiMaps[0]))},
		{NodMaps, (int)(sizeof(NodMaps) / sizeof(NodMaps[0]))},
		{FsGdiMaps, (int)(sizeof(FsGdiMaps) / sizeof(FsGdiMaps[0]))},
		{FsNodMaps, (int)(sizeof(FsNodMaps) / sizeof(FsNodMaps[0]))},
	};

	// A mission's record is filed under the campaign's number in the rules, which this scan
	// does not know, so every slot a campaign could hold is looked at.
	for (auto const & list : lists) {
		for (int map = 0; map < list.Count; map++) {
			std::string name = std::string(list.Maps[map]) + ".MAP";
			for (int slot = 0; slot < CAMPAIGN_SLOTS; slot++) {
				ProfileMissionType mission = ProfileClass::Mission_Record(record, slot, name.c_str());
				// A completion from a cheated match is unrated and earns no achievement.
				if (mission.Completed && !mission.Unrated) {
					auto found = facts.Best.find(list.Maps[map]);
					if (found == facts.Best.end()) {
						facts.Best[list.Maps[map]] = mission.BestDifficulty;
					} else {
						found->second = std::max(found->second, mission.BestDifficulty);
					}
				}
			}
		}
	}

	// The campaign's own completion count, found through the rules' names when they are loaded.
	for (int campaign = 0; campaign < 4; campaign++) {
		for (int index = 0; index < Campaigns.Count(); index++) {
			CampaignClass const * entry = Campaigns[index];
			if (entry != nullptr && _stricmp(entry->IniName, CampaignNames[campaign]) == 0) {
				char section[32];
				snprintf(section, sizeof(section), "Campaign.%d", index);
				if (record.Get_Int(section, "TimesCompleted", 0) > 0) facts.CampaignDone[campaign] = true;
			}
		}
	}
	facts.CampaignDone[0] = facts.CampaignDone[0] || facts.Best.count("GDI12A") > 0;
	facts.CampaignDone[1] = facts.CampaignDone[1] || facts.Best.count("NOD12A") > 0 || facts.Best.count("NOD12B") > 0;
	facts.CampaignDone[2] = facts.CampaignDone[2] || facts.Best.count("FSGDI09") > 0;
	facts.CampaignDone[3] = facts.CampaignDone[3] || facts.Best.count("FSNOD09") > 0;
}


void Read_Wdt_Facts(RetroFactsType & facts)
{
	memset(facts.WdtOwners, 255, sizeof(facts.WdtOwners));
	INIClass ini;
	if (!Profiles.Load_WDT(ini)) {
		return;
	}
	facts.WdtSide = ini.Get_Int("Tour", "Side", 0);
	facts.WdtCycle = ini.Get_Int("Tour", "CycleID", 0);

	std::string owners = ini.Get_String("Tour", "Owners");
	int count = 0;
	char const * cursor = owners.c_str();
	while (*cursor != '\0' && count < 60) {
		while (*cursor == ' ' || *cursor == ',') cursor++;
		if (*cursor == '\0') break;
		facts.WdtOwners[count++] = (unsigned char)std::clamp(atoi(cursor), 0, 255);
		while (*cursor != '\0' && *cursor != ',') cursor++;
	}
}


// How many territories the player's side holds in one continent, or -1 when it has not been fought on.
int Wdt_Held(RetroFactsType const & facts, int continent)
{
	if (facts.WdtSide != 2 && facts.WdtSide != 3) return(-1);
	int const side_owner = facts.WdtSide - 1;
	int held = 0;
	for (int slot = 0; slot < 30; slot++) {
		unsigned char owner = facts.WdtOwners[continent * 30 + slot];
		if (owner == 255) return(-1);
		if (owner == side_owner) held++;
	}
	return(held);
}


// The most territories a side can open a continent with: the compiled front (12 of 30) or the
// count WDTRULES.INI gives it, since a record seeded before the rule file changed keeps its front.
int Wdt_Opening(int side, int continent)
{
	int opening = 12;
	CCFileClass file("WDTRULES.INI");
	if (!file.Is_Available()) {
		return(opening);
	}
	INIClass ini;
	ini.Load(file);
	file.Close();

	char key[8];
	snprintf(key, sizeof(key), "%d", continent);
	std::string region = Trim(ini.Get_String("Maps", key));
	if (region.empty()) {
		return(opening);
	}
	int held = 0;
	for (int slot = 0; slot < 30; slot++) {
		char section[96];
		snprintf(section, sizeof(section), "%s%02d", region.c_str(), slot);
		if (_stricmp(Trim(ini.Get_String(section, "Start")).c_str(), side == 2 ? "GDI" : "Nod") == 0) held++;
	}
	return(std::max(opening, held));
}


// Nonzero when the player's side owns an enemy starting Capital in the recorded WDT cycle.
int Wdt_Enemy_Capital_Held(RetroFactsType const & facts)
{
	if (facts.WdtSide != 2 && facts.WdtSide != 3) return(0);
	int const side_owner = facts.WdtSide - 1;
	char const * const own_name = facts.WdtSide == 2 ? "GDI" : "Nod";

	CCFileClass file("WDTRULES.INI");
	if (file.Is_Available()) {
		INIClass ini;
		ini.Load(file);
		file.Close();
		for (int continent = 0; continent < 2; continent++) {
			char key[8];
			snprintf(key, sizeof(key), "%d", continent);
			std::string region = Trim(ini.Get_String("Maps", key));
			if (region.empty()) continue;
			for (int slot = 0; slot < 30; slot++) {
				char section[96];
				snprintf(section, sizeof(section), "%s%02d", region.c_str(), slot);
				if (!Is_Yes(ini.Get_String(section, "Capital"))) continue;
				std::string start = Trim(ini.Get_String(section, "Start"));
				if (_stricmp(start.c_str(), own_name) != 0 && facts.WdtOwners[continent * 30 + slot] == side_owner) {
					return(1);
				}
			}
		}
		return(0);
	}

	int const fallback_slots[2] = {facts.WdtSide == 2 ? 25 : 7, facts.WdtSide == 2 ? 57 : 32};
	for (int slot : fallback_slots) {
		if (facts.WdtOwners[slot] == side_owner) return(1);
	}
	return(0);
}


// The progress the campaign record proves for an entry, or -1 when this entry is not one the
// campaign record decides. fill_set receives the maps or stages that counted.
int Campaign_Progress(AchievementDefType const & def, RetroFactsType const & facts, std::vector<std::string> * fill_set)
{
	std::string campaign_text = def.Condition("Campaign");
	if (campaign_text.empty() || (def.Event != "MISSION_WIN" && def.Event != "CAMPAIGN_COMPLETE")) {
		return(-1);
	}

	bool wanted[4] = {false, false, false, false};
	for (std::string const & name : Split(campaign_text)) {
		int campaign = Parse_Key(CampaignNames, 4, name, -1);
		if (campaign < 0) return(-1);
		wanted[campaign] = true;
	}

	std::string difficulty = def.Condition("MinDifficulty");
	int const minimum = _stricmp(difficulty.c_str(), "Hard") == 0 ? 2 : (_stricmp(difficulty.c_str(), "Normal") == 0 ? 1 : 0);

	// A mission won before its difficulty was kept counts toward completion only.
	auto qualifies = [&](std::string const & map) {
		auto found = facts.Best.find(map);
		return(found != facts.Best.end() && (minimum == 0 || found->second >= minimum));
	};

	if (def.Event == "CAMPAIGN_COMPLETE") {
		if (minimum > 0) return(-1);
		int done = 0;
		for (int campaign = 0; campaign < 4; campaign++) {
			if (wanted[campaign] && facts.CampaignDone[campaign]) done++;
		}
		return(done);
	}

	std::string maps = def.Condition("RequireAllMaps");
	if (!maps.empty()) {
		int count = 0;
		for (std::string const & map : Split(maps)) {
			if (qualifies(Upper(map))) {
				count++;
				if (fill_set != nullptr) fill_set->push_back(Upper(map));
			}
		}
		return(count);
	}

	std::string stages = def.Condition("RequireStages");
	if (!stages.empty()) {
		int const limit = std::clamp(Parse_Int(stages, 0), 0, 64);
		int count = 0;
		for (int stage = 1; stage <= limit; stage++) {
			bool done = false;
			for (auto const & entry : facts.Best) {
				int campaign = Campaign_Of(entry.first);
				if (campaign >= 0 && wanted[campaign] && Stage_Of(entry.first) == stage && qualifies(entry.first)) done = true;
			}
			if (done) {
				count++;
				if (fill_set != nullptr) fill_set->push_back(std::to_string(stage));
			}
		}
		return(count);
	}

	std::string any = def.Condition("Map");
	if (!any.empty()) {
		for (std::string const & map : Split(any)) {
			if (qualifies(Upper(map))) return(1);
		}
		return(0);
	}

	for (auto const & entry : facts.Best) {
		int campaign = Campaign_Of(entry.first);
		if (campaign >= 0 && wanted[campaign] && qualifies(entry.first)) return(1);
	}
	return(0);
}


// The progress the other profile files prove for the entries they decide, or -1.
int Other_Progress(AchievementDefType const & def, RetroFactsType const & facts)
{
	PlayStatsType const & stats = facts.Stats;
	std::string const & id = def.Id;

	if (id == "ACH_SKIRM_FIRST_WIN" || id == "ACH_SKIRM_10_WINS" || id == "ACH_SKIRM_50_WINS") {
		return(stats.Totals[STATS_SKIRMISH].Wins);
	}
	if (id == "ACH_MP_LINK_ESTABLISHED" || id == "ACH_MP_TEN_WINS" || id == "ACH_MP_FIFTY_WINS" || id == "ACH_MP_NO_QUIT") {
		bool const decided = id == "ACH_MP_NO_QUIT";
		int history_count = 0;
		for (PlayStatsMatchType const & match : stats.History) {
			if ((match.Category == STATS_LAN || match.Category == STATS_ONLINE) && match.Opponents >= 1 && match.Difficulty < 0
				&& (match.Result == STATS_WIN || (decided && match.Result == STATS_LOSS))) {
				history_count++;
			}
		}
		int const lifetime = decided ? stats.Totals[STATS_ALL].HumanDecided : stats.Totals[STATS_ALL].HumanWins;
		return(AchievementsLogic::Reconcile_Monotonic_Progress(0, history_count, lifetime));
	}
	if (id == "ACH_FEAT_HARVEST_100K" || id == "ACH_FEAT_HARVEST_1M") {
		return(stats.Totals[STATS_ALL].Harvested);
	}
	if (id == "ACH_MAST_100_KILLS" || id == "ACH_MAST_2500_KILLS") {
		return(stats.Totals[STATS_ALL].UnitsKilled);
	}
	if (id == "ACH_MAST_1000_STRUCTS") {
		return(stats.Totals[STATS_ALL].StructuresDestroyed);
	}
	if (id == "ACH_SKIRM_HARD_AI" || id == "ACH_SKIRM_SPEEDRUN") {
		bool const speed = id == "ACH_SKIRM_SPEEDRUN";
		for (PlayStatsMatchType const & match : stats.History) {
			if (match.Category == STATS_SKIRMISH && match.Result == STATS_WIN && match.Opponents >= 1
				&& (speed ? (match.Seconds > 0 && match.Seconds <= 300) : match.Difficulty == 2)) {
				return(1);
			}
		}
		return(0);
	}

	if (id == "ACH_WDT_FIRST_DROP") {
		// Only a won battle takes a territory, so holding more than either possible opening front
		// proves one. A new cycle proves nothing: changing side starts one.
		for (int continent = 0; continent < 2; continent++) {
			int const held = Wdt_Held(facts, continent);
			if (held >= 0 && held > Wdt_Opening(facts.WdtSide, continent)) return(1);
		}
		return(0);
	}
	if (id == "ACH_WDT_NORTH_AMERICA") return(Wdt_Held(facts, 0) == 30 ? 1 : 0);
	if (id == "ACH_WDT_EUROPE") return(Wdt_Held(facts, 1) == 30 ? 1 : 0);
	if (id == "ACH_WDT_HEGEMONY") return(std::max(Wdt_Held(facts, 0), 0) + std::max(Wdt_Held(facts, 1), 0) >= 45 ? 1 : 0);
	if (id == "ACH_WDT_CYCLE_GDI" || id == "ACH_WDT_CYCLE_NOD") {
		int const side = id == "ACH_WDT_CYCLE_GDI" ? 2 : 3;
		return(facts.WdtSide == side && Wdt_Held(facts, 0) == 30 && Wdt_Held(facts, 1) == 30 ? 1 : 0);
	}
	if (id == "ACH_WDT_TOUR_VICTORY") {
		return((facts.WdtSide == 2 || facts.WdtSide == 3) && Wdt_Held(facts, 0) == 30 && Wdt_Held(facts, 1) == 30 ? 1 : 0);
	}
	if (id == "ACH_WDT_CAPITAL") {
		return(Wdt_Enemy_Capital_Held(facts));
	}
	return(-1);
}


// Unlocks what the profile's campaign record, statistics and tour already prove. Recorded
// without ceremony, the count kept for one summary notice, unless retro is false: then the
// files were just written by the match that ended and what they prove was earned in it.
bool Scan_Retroactive(bool retro = true)
{
	RetroFactsType facts;
	Read_Campaign_Facts(facts);
	Read_Wdt_Facts(facts);
	Play_Stats_Load(facts.Stats);

	bool changed = false;
	for (int index = 0; index < (int)Catalog.size(); index++) {
		AchievementDefType const & def = Catalog[index];
		if (!def.Retroactive) continue;

		std::vector<std::string> set;
		int progress = Campaign_Progress(def, facts, &set);
		if (progress < 0) progress = Other_Progress(def, facts);
		if (progress < 0) continue;

		for (std::string const & item : set) {
			if ((int)Sets[index].size() < SET_MAX && std::find(Sets[index].begin(), Sets[index].end(), item) == Sets[index].end()) {
				Sets[index].push_back(item);
				changed = true;
			}
		}
		if (Raise(index, progress, retro)) changed = true;
	}
	if (Update_Meta(retro)) changed = true;
	return(changed);
}


unsigned long long Source_Stamp(void)
{
	unsigned long long sum = 0;
	for (char const * name : {"CAMPAIGN.INI", "RECORD.INI", "WDT.INI"}) {
		WIN32_FILE_ATTRIBUTE_DATA data;
		if (GetFileAttributesExA(Profiles.File_Name(name).c_str(), GetFileExInfoStandard, &data)) {
			sum = sum * 1000003ULL + (((unsigned long long)data.ftLastWriteTime.dwHighDateTime << 32) | data.ftLastWriteTime.dwLowDateTime)
				+ data.nFileSizeLow;
		} else {
			sum = sum * 1000003ULL + 17ULL;
		}
	}
	return(sum);
}

}


std::string AchievementDefType::Condition(char const * key) const
{
	for (auto const & condition : Conditions) {
		if (_stricmp(condition.first.c_str(), key) == 0) return(condition.second);
	}
	return(std::string());
}


void Achievements_Refresh(bool force)
{
	if (!CatalogTried || (force && Catalog.empty())) {
		CatalogTried = true;
		Load_Catalog();
		Reset_State();
		ProfileLoaded = false;
	}

	std::string const name = Profiles.Name();
	if (Catalog.empty() || name.empty()) {
		return;
	}

	bool const switched = !ProfileLoaded || name != LoadedProfile;
	unsigned long long const stamp = Source_Stamp();
	if (!switched && stamp == Stamp) {
		return;
	}

	bool stale = false;
	if (switched) {
		PendingRetro = 0;
		Fresh.clear();
		Load_State();
		LoadedProfile = name;
		ProfileLoaded = true;

		INIClass meta;
		stale = !Profiles.Load_Achievements(meta) || meta.Get_Int("Meta", "RetroScanned", 0) == 0
			|| meta.Get_Int("Meta", "CatalogVersion", 0) < CatalogVersion;
	}
	bool const changed = Scan_Retroactive();
	Stamp = stamp;
	if (changed || stale) {
		Save_State();
	}
}


int Achievements_Count(void)
{
	return((int)Catalog.size());
}


AchievementDefType const * Achievements_Def(int index)
{
	return(index >= 0 && index < (int)Catalog.size() ? &Catalog[index] : nullptr);
}


AchievementProgressType Achievements_Progress(int index)
{
	if (index >= 0 && index < (int)State.size() && ProfileLoaded) return(State[index]);
	return(AchievementProgressType());
}


int Achievements_Unlocked_Count(void)
{
	int count = 0;
	if (ProfileLoaded) {
		for (AchievementProgressType const & progress : State) {
			if (progress.Unlocked) count++;
		}
	}
	return(count);
}


int Achievements_Category_Count(int category, int * unlocked)
{
	int total = 0;
	int done = 0;
	for (int index = 0; index < (int)Catalog.size(); index++) {
		if (Catalog[index].Category == category) {
			total++;
			if (ProfileLoaded && State[index].Unlocked) done++;
		}
	}
	if (unlocked != nullptr) *unlocked = done;
	return(total);
}


int Achievements_Tier_Count(int tier, int * unlocked)
{
	int total = 0;
	int done = 0;
	for (int index = 0; index < (int)Catalog.size(); index++) {
		if (Catalog[index].Tier == tier) {
			total++;
			if (ProfileLoaded && State[index].Unlocked) done++;
		}
	}
	if (unlocked != nullptr) *unlocked = done;
	return(total);
}


char const * Achievements_Category_Name(int category)
{
	return(category >= 0 && category < ACH_CAT_COUNT ? CategoryNames[category] : "");
}


char const * Achievements_Category_Short(int category)
{
	return(category >= 0 && category < ACH_CAT_COUNT ? CategoryShort[category] : "");
}


char const * Achievements_Tier_Name(int tier)
{
	static char const * const names[ACH_TIER_COUNT] = {"BRONZE", "SILVER", "GOLD", "SINGLE"};
	return(tier >= 0 && tier < ACH_TIER_COUNT ? names[tier] : "");
}


void Achievements_Report(char const * event, int amount)
{
	if (event == nullptr || amount <= 0) {
		return;
	}
	// Nothing counts toward an achievement in a match that used cheats (cheats.h).
	if (ScenarioActive && Cheats::Match_Unrated()) {
		return;
	}
	Achievements_Refresh();
	if (!ProfileLoaded) {
		return;
	}

	bool changed = false;
	for (int index = 0; index < (int)Catalog.size(); index++) {
		AchievementDefType const & def = Catalog[index];
		if (_stricmp(def.Event.c_str(), event) != 0 || !def.Conditions.empty() || State[index].Unlocked) {
			continue;
		}
		if (Raise(index, def.Counter ? State[index].Progress + amount : 1, false)) changed = true;
	}
	if (changed) {
		Update_Meta(false);
		Save_State();
	}
}


std::vector<std::string> Achievements_Take_Unlocked(void)
{
	std::vector<std::string> taken;
	taken.swap(Fresh);
	return(taken);
}


bool Achievements_Take_Notice(std::string & text)
{
	if (PendingRetro <= 0) {
		return(false);
	}
	text = std::to_string(PendingRetro) + (PendingRetro == 1 ? " PRIOR SERVICE RECORD IMPORTED" : " PRIOR SERVICE RECORDS IMPORTED");
	PendingRetro = 0;
	return(true);
}


//---------------------------------------------------------------------------------------
// Match tracking
//---------------------------------------------------------------------------------------

namespace {

int const SAMPLE_FRAMES = 15;			// How often the slower checks look at the field.
int const SURFACE_FRAMES = 3;			// How often burrowing units are looked at.

// One superweapon strike of the local player's, and what has died around it since.
struct StrikeType
{
	std::string Weapon;
	long Frame = 0;
	Coord Where;
	int Kills = 0;
};

// A burrowing unit of the local player's that came up, where and when.
struct SurfacingType
{
	long Frame = 0;
	Coord Where;
};

// Ground one of the local player's weapons broke, and what has died of it.
struct HazardType
{
	int Kind = ACH_HAZARD_ICE;
	long Frame = 0;
	Coord Where;
	int Kills = 0;
};

long const HAZARD_FRAMES = 10L * TICKS_PER_SECOND;	// How long deaths are put down to broken ground.

struct LiveType
{
	bool Started = false;
	bool Eligible = false;			// The local player is a player in a rated game, with a profile.
	bool Unrated = false;			// Cheats went on; what the match awarded has been taken back.
	bool Ended = false;
	bool Changed = false;			// Progress was raised but not yet written.
	long LastFrame = -1;
	int Houses = 0;

	std::vector<AchievementProgressType> Before;
	std::vector<std::vector<std::string>> BeforeSets;

	// The service record's totals at the start, to which the match's own figures are added.
	int BaseKills = 0;
	int BaseStructures = 0;
	int BaseHarvested = 0;

	std::vector<std::string> Built;	// Every structure type the player has owned.
	std::vector<std::string> UnitsOwned;	// Every unit type the player has owned.
	bool HadYard = false;
	int Mcvs = -1;
	bool McvLostEarly = false;
	bool HillHeld = false;
	bool HillBroken = false;
	bool CrateSwap = false;
	bool AnyKill = false;
	bool SawIonStorm = false;
	bool SawSuddenDeath = false;
	int HordeLevelCleared = 0;
	int Weed = -1;
	std::vector<StrikeType> Strikes;
	std::vector<SurfacingType> Surfacings;
	std::map<int, bool> Burrowed;	// Burrowing unit ID, to whether it was below ground at the last look.
	std::vector<HazardType> Hazards;
};

LiveType Live;


bool Live_Ready(void)
{
	return(Live.Started && Live.Eligible && !Live.Unrated && !Live.Ended && PlayerPtr != nullptr);
}


bool Takes_Part(HouseClass const * house)
{
	return(house != nullptr && !house->Class->IsMultiplayPassive && !house->IsObserver && !Horde::Is_Horde(house));
}


bool Is_Enemy(HouseClass const * house)
{
	return(house != nullptr && PlayerPtr != nullptr && house != PlayerPtr && !PlayerPtr->Is_Ally(house));
}


bool In_List(std::string const & list, char const * name)
{
	if (name == nullptr || list.empty()) return(false);
	for (std::string const & item : Split(list)) {
		if (_stricmp(item.c_str(), name) == 0) return(true);
	}
	return(false);
}


char const * Type_Name(ObjectClass const * object)
{
	if (object == nullptr) return("");
	TechnoTypeClass const * type = object->TClass;
	return(type != nullptr ? (char const *)type->IniName : "");
}


// The distance between two places on the ground, in cells, squared.
int Cells_Apart_Squared(Coord const & a, Coord const & b)
{
	int const dx = (a.X - b.X) / CELL_LEPTON_W;
	int const dy = (a.Y - b.Y) / CELL_LEPTON_H;
	return(dx * dx + dy * dy);
}


int Match_Category(void)
{
	switch (Session.Type) {
		case GAME_NORMAL: return(STATS_CAMPAIGN);
		case GAME_SKIRMISH:
		case GAME_WDT: return(STATS_SKIRMISH);
		case GAME_INTERNET: return(Spawner_Is_Tunnelled() ? STATS_ONLINE : STATS_LAN);
		default: return(STATS_LAN);
	}
}


bool Category_Matches(std::string const & list)
{
	if (list.empty()) return(true);
	int const category = Match_Category();
	for (std::string const & item : Split(list)) {
		if (_stricmp(item.c_str(), "Campaign") == 0 && category == STATS_CAMPAIGN) return(true);
		if (_stricmp(item.c_str(), "Skirmish") == 0 && category == STATS_SKIRMISH) return(true);
		if (_stricmp(item.c_str(), "Multiplayer") == 0 && (category == STATS_LAN || category == STATS_ONLINE)) return(true);
	}
	return(false);
}


struct SidesType
{
	int Opponents = 0;
	int Allies = 0;
	int HumanOpponents = 0;
	int HumanAllies = 0;
};


SidesType Count_Sides(void)
{
	SidesType sides;
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass const * house = Houses[index];
		if (!Takes_Part(house) || house == PlayerPtr) continue;
		if (PlayerPtr->Is_Ally(house)) {
			sides.Allies++;
			if (house->IsHuman) sides.HumanAllies++;
		} else {
			sides.Opponents++;
			if (house->IsHuman) sides.HumanOpponents++;
		}
	}
	return(sides);
}


// Writes what the match has raised, if anything.
void Live_Flush(void)
{
	if (Live.Changed) {
		Live.Changed = false;
		Save_State();
	}
}


// Raises an entry for the match, writing the profile at once when it unlocks something.
void Live_Raise(int index, int value)
{
	if (index < 0 || index >= (int)Catalog.size() || State[index].Unlocked) {
		return;
	}
	if (Raise(index, value, false)) {
		Live.Changed = true;
		if (State[index].Unlocked) {
			Update_Meta(false);
			Live_Flush();
		}
	}
}


// The usual case of an event: one-shots unlock, counters count up by one.
void Live_Award(int index)
{
	if (index >= 0 && index < (int)Catalog.size()) {
		Live_Raise(index, Catalog[index].Counter ? State[index].Progress + 1 : 1);
	}
}


// A condition whose value is a whole number, or the fallback when the entry has none.
int Condition_Int(AchievementDefType const & def, char const * key, int fallback)
{
	std::string value = def.Condition(key);
	return(value.empty() ? fallback : Parse_Int(value, fallback));
}


// Awards every entry of the event whose conditions the test accepts. The test is given each
// condition key and value and says whether it holds; a key it does not know fails the entry.
template<typename Test>
void Live_Event(char const * event, Test test)
{
	if (!Live_Ready()) return;
	for (int index = 0; index < (int)Catalog.size(); index++) {
		AchievementDefType const & def = Catalog[index];
		// What the profile's records prove is read from them (Live_Totals and the end of the match).
		if (State[index].Unlocked || def.Retroactive || _stricmp(def.Event.c_str(), event) != 0) continue;
		bool pass = true;
		for (auto const & condition : def.Conditions) {
			if (!test(def, condition.first, condition.second)) {
				pass = false;
				break;
			}
		}
		if (pass) Live_Award(index);
	}
}


void Live_Revert(void)
{
	if (Live.Before.size() == State.size() && Live.BeforeSets.size() == Sets.size()) {
		State = Live.Before;
		Sets = Live.BeforeSets;
		Save_State();
	}
	Live.Changed = false;
	MatchEarned.clear();
	Fresh.clear();
}


void Live_Start(void)
{
	Live = LiveType();
	Live.Started = true;
	Live.Houses = Houses.Count();
	MatchEarned.clear();
	Fresh.clear();
	MatchOpen = false;

	Achievements_Refresh();
	Live.Eligible = ProfileLoaded && !Catalog.empty() && Scen != nullptr && PlayerPtr != nullptr && !PlayerPtr->IsObserver
		&& !Session.Play && !Debug_Map && Spawner_Benchmark_Frames() == 0 && !Profiles.Name().empty();
	if (!Live.Eligible) {
		return;
	}
	MatchOpen = true;
	Live.Before = State;
	Live.BeforeSets = Sets;

	PlayStatsType stats;
	Play_Stats_Load(stats);
	Live.BaseKills = stats.Totals[STATS_ALL].UnitsKilled;
	Live.BaseStructures = stats.Totals[STATS_ALL].StructuresDestroyed;
	Live.BaseHarvested = stats.Totals[STATS_ALL].Harvested;
}


// The lifetime counters the service record keeps, brought up to date with this match.
void Live_Totals(void)
{
	long kills = 0;
	long structures = 0;
	for (int index = 0; index < 20; index++) {
		kills += std::max(PlayerPtr->UnitsKilled[index], 0);
		structures += std::max(PlayerPtr->BuildingsKilled[index], 0);
	}
	long const harvested = (long)std::min<unsigned>(PlayerPtr->HarvestedCredits, 2000000000u);
	for (int index = 0; index < (int)Catalog.size(); index++) {
		AchievementDefType const & def = Catalog[index];
		if (!def.Counter || State[index].Unlocked) continue;
		if (def.Event == "UNIT_KILL" && def.Conditions.empty()) {
			Live_Raise(index, (int)std::min<long>(Live.BaseKills + kills, 2000000000L));
		} else if (def.Event == "UNIT_KILL" && _stricmp(def.Condition("TargetCategory").c_str(), "Building") == 0 && def.Conditions.size() == 1) {
			Live_Raise(index, (int)std::min<long>(Live.BaseStructures + structures, 2000000000L));
		} else if (def.Event == "HARVEST_TOTAL" && def.Conditions.empty()) {
			Live_Raise(index, (int)std::min<long>((long)Live.BaseHarvested + harvested, 2000000000L));
		}
	}
}


void Live_Look(void)
{
	// The structures the player has owned, its construction yard and its MCVs.
	bool yard = false;
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (building == nullptr || !building->IsActive || building->House != PlayerPtr) continue;
		char const * name = Type_Name(building);
		if (std::find_if(Live.Built.begin(), Live.Built.end(), [&](std::string const & seen) {return(_stricmp(seen.c_str(), name) == 0);}) == Live.Built.end()) {
			Live.Built.push_back(name);
		}
		if (building->Class->IsConstructionYard) yard = true;
	}
	int mcvs = 0;
	for (int index = 0; index < Units.Count(); index++) {
		UnitClass const * unit = Units[index];
		if (unit == nullptr || !unit->IsActive || unit->House != PlayerPtr) continue;
		char const * uname = Type_Name(unit);
		if (uname[0] != '\0' && std::find_if(Live.UnitsOwned.begin(), Live.UnitsOwned.end(), [&](std::string const & seen) {return(_stricmp(seen.c_str(), uname) == 0);}) == Live.UnitsOwned.end()) {
			Live.UnitsOwned.push_back(uname);
		}
		if (unit->Class->DeploysInto != nullptr && unit->Class->DeploysInto->IsConstructionYard) mcvs++;
	}
	if (yard) Live.HadYard = true;
	if (!Live.HadYard && Live.Mcvs > 0 && mcvs == 0) Live.McvLostEarly = true;
	Live.Mcvs = mcvs;

	if (IonStormClass::Is_Ion_Storm_Active()) Live.SawIonStorm = true;
	if (GameModes::Sudden_Death_Reached()) Live.SawSuddenDeath = true;

	if (Horde::Is_Active()) {
		HordeStatusType hstatus;
		if (Horde::Status(hstatus)) {
			int cleared = 0;
			if (hstatus.Phase == HORDE_PHASE_WON || hstatus.Phase == HORDE_PHASE_REST) {
				cleared = hstatus.Level;
			} else if (hstatus.Phase == HORDE_PHASE_LEVEL && hstatus.Level > 1) {
				cleared = hstatus.Level - 1;
			}
			if (cleared > Live.HordeLevelCleared) {
				Live.HordeLevelCleared = cleared;
				Live_Event("HORDE_LEVEL", [&](AchievementDefType const &, std::string const & key, std::string const & value) {
					return(_stricmp(key.c_str(), "MinLevel") == 0 && Live.HordeLevelCleared >= Parse_Int(value, 1));
				});
			}
		}
	}

	if (GameModes::Is_Drop_Active()) {
		int const zones = GameModes::Drop_Zone_Count();
		if (zones > 0) {
			bool all_held = true;
			int const self = (int)PlayerPtr->HeapID;
			for (int zone = 0; zone < zones; zone++) {
				if (GameModes::Drop_Zone_Contested(zone)) {
					all_held = false;
					break;
				}
				int const holder = GameModes::Drop_Zone_Holder(zone);
				HouseClass const * hhouse = (holder >= 0 && holder < Houses.Count()) ? Houses[holder] : nullptr;
				if (hhouse == nullptr || (holder != self && !PlayerPtr->Is_Ally(hhouse))) {
					all_held = false;
					break;
				}
			}
			if (all_held) {
				Live_Event("DROP_ZONE_HOLD", [](AchievementDefType const &, std::string const & key, std::string const & value) {
					return(_stricmp(key.c_str(), "AllDropZones") == 0 && Is_Yes(value));
				});
			}
		}
	}

	// A limpet drone of the player's clamped to an enemy harvester.
	for (int index = 0; index < Units.Count(); index++) {
		UnitClass const * unit = Units[index];
		if (unit == nullptr || !unit->IsActive || !Is_Enemy(unit->House)) continue;
		if ((unit->LimpetType & (1u << PlayerPtr->HeapID)) == 0) continue;
		char const * name = Type_Name(unit);
		Live_Event("LIMPET_ATTACH", [&](AchievementDefType const &, std::string const & key, std::string const & value) {
			return(_stricmp(key.c_str(), "TargetType") == 0 && In_List(value, name));
		});
	}

	// Veins a Weed Eater brought to the waste facility.
	int const weed = PlayerPtr->Weed.Get_Total_Amount();
	if (Live.Weed >= 0 && weed > Live.Weed) {
		Live_Event("WEED_HARVEST", [](AchievementDefType const &, std::string const &, std::string const &) {return(false);});
	}
	Live.Weed = weed;

	Live_Totals();
}


// Burrowing units of the player's that come up, for the attack from beneath.
void Live_Burrowers(void)
{
	std::string types;
	for (AchievementDefType const & def : Catalog) {
		if (def.Event == "SUB_DROP_KILL") types += def.Condition("AttackerType") + ",";
	}
	if (types.empty()) return;
	for (int index = 0; index < Units.Count(); index++) {
		UnitClass const * unit = Units[index];
		if (unit == nullptr || !unit->IsActive || unit->IsInLimbo || unit->House != PlayerPtr || !In_List(types, Type_Name(unit))) continue;
		bool const below = unit->In_Which_Layer() == LAYER_UNDERGROUND;
		auto found = Live.Burrowed.find(unit->ID);
		if (found != Live.Burrowed.end() && found->second && !below) {
			SurfacingType surfacing;
			surfacing.Frame = Frame;
			surfacing.Where = unit->Center_Coord();
			Live.Surfacings.push_back(surfacing);
		}
		Live.Burrowed[unit->ID] = below;
	}
}


// An enemy vehicle going down through ice the player's fire broke.
void Live_Ice(void)
{
	for (HazardType const & hazard : Live.Hazards) {
		if (hazard.Kind != ACH_HAZARD_ICE || Frame - hazard.Frame > HAZARD_FRAMES) continue;
		for (int index = 0; index < Units.Count(); index++) {
			UnitClass const * unit = Units[index];
			if (unit == nullptr || !unit->IsActive || !unit->IsSinking || !Is_Enemy(unit->House)) continue;
			if (Cells_Apart_Squared(unit->Center_Coord(), hazard.Where) <= 2 * 2) {
				Live_Event("ICE_KILL", [](AchievementDefType const &, std::string const &, std::string const &) {return(false);});
				return;
			}
		}
	}
}


void Live_Hill(void)
{
	if (!GameModes::Is_Hill_Active() || GameModes::Hill_Decided()) return;
	int const holder = GameModes::Hill_Holder();
	HouseClass const * house = (holder >= 0 && holder < Houses.Count()) ? Houses[holder] : nullptr;
	bool const ours = house != nullptr && (house == PlayerPtr || PlayerPtr->Is_Ally(house));
	if (ours && !GameModes::Hill_Contested()) {
		Live.HillHeld = true;
	} else if (Live.HillHeld) {
		Live.HillBroken = true;
	}
}


// The longest any strike's kills are still put down to it, in game frames.
long Strike_Window(std::string const & weapon)
{
	if (_stricmp(weapon.c_str(), "DropPodSpecial") == 0) {
		int window = 30;
		for (AchievementDefType const & def : Catalog) {
			if (def.Event == "DROP_POD_KILL") window = std::max(window, Condition_Int(def, "WindowSeconds", 30));
		}
		// The pods take a few seconds to come down after the call.
		return((long)(window + 10) * TICKS_PER_SECOND);
	}
	if (_stricmp(weapon.c_str(), "MultiSpecial") == 0 || _stricmp(weapon.c_str(), "ChemicalSpecial") == 0) return(25L * TICKS_PER_SECOND);
	return(8L * TICKS_PER_SECOND);
}


// How far from the aim point a strike's kills are put down to it, in cells.
int Strike_Reach(std::string const & weapon)
{
	if (_stricmp(weapon.c_str(), "DropPodSpecial") == 0) return(12);
	if (_stricmp(weapon.c_str(), "ChemicalSpecial") == 0) return(10);
	if (_stricmp(weapon.c_str(), "MultiSpecial") == 0) return(8);
	return(6);
}

}


void Achievements_Match_Sample(void)
{
	if (Scen == nullptr || PlayerPtr == nullptr) {
		return;
	}

	// A new match, or a saved one picked up part way through, starts the record over.
	if (!Live.Started || Frame < Live.LastFrame || Live.Houses != Houses.Count() || (Live.Ended && ScenarioActive)) {
		Live_Start();
	}
	if (Frame == Live.LastFrame) {
		return;
	}
	Live.LastFrame = Frame;

	if (!Live.Eligible || Live.Unrated || Live.Ended) {
		return;
	}
	if (Cheats::Match_Unrated()) {
		Live.Unrated = true;
		MatchOpen = false;
		Live_Revert();
		return;
	}
	if (PlayerPtr->IsObserver) {
		return;
	}

	if (IonStormClass::Is_Ion_Storm_Active()) Live.SawIonStorm = true;
	if (GameModes::Sudden_Death_Reached()) Live.SawSuddenDeath = true;

	Live_Hill();
	if (Frame % SURFACE_FRAMES == 0) {
		Live_Burrowers();
		Live_Ice();
	}
	if (Frame % SAMPLE_FRAMES == 0) {
		Live_Look();
		long const now = Frame;
		Live.Strikes.erase(std::remove_if(Live.Strikes.begin(), Live.Strikes.end(), [&](StrikeType const & strike) {
			return(now - strike.Frame > Strike_Window(strike.Weapon));
		}), Live.Strikes.end());
		Live.Surfacings.erase(std::remove_if(Live.Surfacings.begin(), Live.Surfacings.end(), [&](SurfacingType const & surfacing) {
			return(now - surfacing.Frame > 60L * TICKS_PER_SECOND);
		}), Live.Surfacings.end());
		Live.Hazards.erase(std::remove_if(Live.Hazards.begin(), Live.Hazards.end(), [&](HazardType const & hazard) {
			return(now - hazard.Frame > HAZARD_FRAMES);
		}), Live.Hazards.end());
	}
}


void Achievements_Match_End(int result)
{
	if (!Live.Started || Live.Ended) {
		return;
	}
	if (!Live_Ready() || Cheats::Match_Unrated() || PlayerPtr->IsObserver) {
		if (Cheats::Match_Unrated() && !Live.Unrated && Live.Eligible) {
			Live.Unrated = true;
			Live_Revert();
		}
		Live.Ended = true;
		MatchOpen = false;
		Fresh.clear();
		return;
	}

	Live_Look();
	int const category = Match_Category();
	SidesType const sides = Count_Sides();
	int const seconds = std::max((int)(Scen->ElapsedTimer.Value() / TIMER_SECOND), 0);
	GameModeType const & mode = GameModes::Active();
	bool const versus = category != STATS_CAMPAIGN;
	int const self = (int)PlayerPtr->HeapID;
	int const holder = GameModes::Is_Hill_Active() ? GameModes::Hill_Holder() : -1;
	HouseClass const * king = holder >= 0 && holder < Houses.Count() ? Houses[holder] : nullptr;
	bool const holder_on_team = king != nullptr && (holder == self || PlayerPtr->Is_Ally(king));
	int const hold_ms = GameModes::Is_Hill_Active() ? GameModes::Hill_Hold_Ms(PlayerPtr) : 0;
	int const target_ms = GameModes::Is_Hill_Active() ? GameModes::Hill_Target_Ms() : 0;
	bool const hill_won = AchievementsLogic::Hill_Victory_Earned(
		GameModes::Is_Hill_Active(),
		GameModes::Hill_Won_By_Hold(),
		holder_on_team,
		hold_ms,
		target_ms);
	bool const ion_storm = Live.SawIonStorm || IonStormClass::Is_Ion_Storm_Active();
	bool const sudden_death = Live.SawSuddenDeath || GameModes::Sudden_Death_Reached();

	int hardest = DIFF_HARD;
	bool any_ai = false;
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass const * house = Houses[index];
		if (!Takes_Part(house) || house == PlayerPtr || PlayerPtr->Is_Ally(house)) continue;
		if (!house->IsHuman) {
			any_ai = true;
			hardest = std::min(hardest, (int)house->Difficulty);
		}
	}
	int const hardest_ai = any_ai ? (int)Computer_Level(hardest) : -1;
	std::vector<std::string> const offered_modes = Offered_Mode_Ids();

	auto built = [&](char const * name) {
		for (std::string const & seen : Live.Built) {
			if (_stricmp(seen.c_str(), name) == 0) return(true);
		}
		return(false);
	};
	auto owned_unit = [&](char const * name) {
		for (std::string const & seen : Live.UnitsOwned) {
			if (_stricmp(seen.c_str(), name) == 0) return(true);
		}
		return(false);
	};
	auto owned_now = [&](char const * name) {
		int count = 0;
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * building = Buildings[index];
			if (building != nullptr && building->IsActive && !building->IsInLimbo && building->House == PlayerPtr && _stricmp(Type_Name(building), name) == 0) count++;
		}
		return(count);
	};

	// Evaluate every MATCH_END achievement (including retroactive counters so progress past
	// the 60-match history ring buffer advances monotonically without waiting on Scan_Retroactive).
	for (int index = 0; index < (int)Catalog.size(); index++) {
		AchievementDefType const & def = Catalog[index];
		if (State[index].Unlocked || def.Event != "MATCH_END") continue;
		bool pass = true;
		bool all_modes = false;
		for (auto const & condition : def.Conditions) {
			char const * key = condition.first.c_str();
			std::string const & value = condition.second;
			int const number = Parse_Int(value, 0);
			bool ok = false;
			if (_stricmp(key, "Category") == 0) ok = Category_Matches(value);
			else if (_stricmp(key, "Result") == 0) ok = _stricmp(value.c_str(), "AnyDecided") == 0 ? (result == STATS_WIN || result == STATS_LOSS) : result == STATS_WIN;
			else if (_stricmp(key, "Mode") == 0) ok = versus && In_List(value, mode.ID);
			else if (_stricmp(key, "MinOpponents") == 0) ok = sides.Opponents >= number;
			else if (_stricmp(key, "MaxAllies") == 0) ok = sides.Allies <= number;
			else if (_stricmp(key, "MinAllies") == 0) ok = sides.Allies >= number;
			else if (_stricmp(key, "MinHumanOpponents") == 0) ok = sides.HumanOpponents >= number;
			else if (_stricmp(key, "MinHumanAllies") == 0) ok = sides.HumanAllies >= number;
			else if (_stricmp(key, "MinDifficulty") == 0) {
				int const req = _stricmp(value.c_str(), "Hard") == 0 ? 2 : (_stricmp(value.c_str(), "Normal") == 0 ? 1 : 0);
				ok = hardest_ai >= req;
			} else if (_stricmp(key, "MaxSeconds") == 0) ok = seconds > 0 && seconds <= number;
			else if (_stricmp(key, "ForceBases") == 0) ok = !Is_Yes(value) || Session.Options.Bases;
			else if (_stricmp(key, "BuiltAll") == 0) {
				ok = true;
				for (std::string const & name : Split(value)) ok = ok && built(name.c_str());
			} else if (_stricmp(key, "OwnedUnit") == 0) {
				ok = true;
				for (std::string const & name : Split(value)) ok = ok && owned_unit(name.c_str());
			} else if (_stricmp(key, "ForbidBuilt") == 0) {
				ok = true;
				for (std::string const & name : Split(value)) ok = ok && !built(name.c_str());
			} else if (_stricmp(key, "MinOwnedAtEnd") == 0) {
				size_t colon = value.find(':');
				ok = colon != std::string::npos && owned_now(Trim(value.substr(0, colon)).c_str()) >= Parse_Int(value.substr(colon + 1), 1);
			} else if (_stricmp(key, "NoMCVLostEarly") == 0) ok = !Is_Yes(value) || ((Live.HadYard || Live.Mcvs > 0) && !Live.McvLostEarly);
			else if (_stricmp(key, "HillVictory") == 0) ok = !Is_Yes(value) || hill_won;
			else if (_stricmp(key, "HillUnbroken") == 0) ok = !Is_Yes(value) || (Live.HillHeld && !Live.HillBroken);
			else if (_stricmp(key, "NoCrateUnitSwap") == 0) ok = !Is_Yes(value) || !Live.CrateSwap;
			else if (_stricmp(key, "IonStorm") == 0) ok = !Is_Yes(value) || ion_storm;
			else if (_stricmp(key, "SuddenDeath") == 0) ok = !Is_Yes(value) || sudden_death;
			else if (_stricmp(key, "RequireAllModes") == 0) ok = all_modes = versus && Is_Yes(value);
			if (!ok) {
				pass = false;
				break;
			}
		}
		if (!pass) continue;
		if (all_modes) {
			bool const allowed = offered_modes.empty()
				? (AchievementsLogic::Is_Valid_Set_Token(mode.ID) && !AchievementsLogic::Is_Retired_Mode_Id(mode.ID))
				: AchievementsLogic::Is_Offered_Mode_Id(mode.ID, offered_modes);
			if (allowed) {
				std::string item = Upper(mode.ID);
				if (std::find(Sets[index].begin(), Sets[index].end(), item) == Sets[index].end() && (int)Sets[index].size() < SET_MAX) {
					Sets[index].push_back(item);
					Live.Changed = true;
				}
			}
			Live_Raise(index, (int)Sets[index].size());
		} else {
			Live_Award(index);
		}
	}

	if (Session.IsWDT && result == STATS_WIN) {
		WDTTerritoryRulesView const wdt_rules = WDT_Territory_Rules(Session.WDTTerritory);
		bool const wdt_strike_force = wdt_rules.FromRuleFile && (!wdt_rules.AllowMCV || _stricmp(wdt_rules.ProfileName, "Strike Force") == 0);
		for (int index = 0; index < (int)Catalog.size(); index++) {
			AchievementDefType const & def = Catalog[index];
			if (def.Retroactive || State[index].Unlocked || def.Event != "WDT_BATTLE_WIN") continue;
			bool pass = true;
			for (auto const & condition : def.Conditions) {
				if (_stricmp(condition.first.c_str(), "WdtStrikeForce") == 0) {
					if (Is_Yes(condition.second) && !wdt_strike_force) {
						pass = false;
						break;
					}
				} else {
					pass = false;
					break;
				}
			}
			if (pass) Live_Award(index);
		}
	}

	Scan_Retroactive(false);
	Live.Changed = true;
	Live_Flush();
	Stamp = Source_Stamp();
	Live.Ended = true;
	MatchOpen = false;
	Fresh.clear();
}


void Achievements_Tour_Recorded(void)
{
	if (!Live.Started || !Live.Eligible || Live.Unrated || !ProfileLoaded || Cheats::Match_Unrated()) {
		return;
	}
	MatchOpen = true;
	if (Scan_Retroactive(false)) {
		Save_State();
	}
	MatchOpen = false;
	Stamp = Source_Stamp();
}


std::vector<std::string> Achievements_Match_Earned(void)
{
	return(MatchEarned);
}


void Achievements_Match_Loaded(void)
{
	Live = LiveType();
	MatchOpen = false;
	MatchEarned.clear();
	Fresh.clear();
}


void Achievements_Note_Kill(TechnoClass const * victim, TechnoClass const * source)
{
	if (!Live_Ready() || victim == nullptr) {
		return;
	}
	// The first kill of the match between any two sides that fight each other.
	bool const first = !Live.AnyKill;
	if (source != nullptr && source->House != nullptr && victim->House != nullptr && source->House != victim->House && !source->House->Is_Ally(victim->House)) {
		Live.AnyKill = true;
	}
	if (!Is_Enemy(victim->House)) {
		return;
	}
	Coord const where = victim->Center_Coord();
	bool const building = victim->RTTI == RTTI_BUILDING;

	// Superweapon strikes take the kills around their aim point when credited to the player (or unattributed).
	HouseClass const * credit = (source == nullptr) ? GameModes::Kill_Credit_House() : source->House;
	bool const ours_or_unattributed = (source != nullptr && source->House == PlayerPtr) || (source == nullptr && (credit == nullptr || credit == PlayerPtr));
	if (ours_or_unattributed) {
		for (StrikeType & strike : Live.Strikes) {
			int const reach = Strike_Reach(strike.Weapon);
			if (Frame - strike.Frame > Strike_Window(strike.Weapon) || Cells_Apart_Squared(where, strike.Where) > reach * reach) continue;
			bool const pods = _stricmp(strike.Weapon.c_str(), "DropPodSpecial") == 0;
			if (pods) {
				// The troopers that came down make the kill themselves.
				if (source == nullptr || source->RTTI != RTTI_INFANTRY || Cells_Apart_Squared(source->Center_Coord(), strike.Where) > reach * reach) continue;
				Live_Event("DROP_POD_KILL", [](AchievementDefType const &, std::string const & key, std::string const &) {
					return(_stricmp(key.c_str(), "WindowSeconds") == 0);
				});
				continue;
			}
			strike.Kills++;
			int const kills = strike.Kills;
			std::string const weapon = strike.Weapon;
			Live_Event("SUPERWEAPON_KILL", [&](AchievementDefType const &, std::string const & key, std::string const & value) {
				if (_stricmp(key.c_str(), "Superweapon") == 0) return(_stricmp(value.c_str(), weapon.c_str()) == 0);
				if (_stricmp(key.c_str(), "MinTargetsHit") == 0) return(kills >= Parse_Int(value, 1));
				return(false);
			});
		}
	}

	// Deaths no weapon is credited with, near ground the player's fire broke just before.
	if (source == nullptr) {
		for (HazardType & hazard : Live.Hazards) {
			if (Frame - hazard.Frame > HAZARD_FRAMES) continue;
			if (hazard.Kind == ACH_HAZARD_BRIDGE && victim->RTTI == RTTI_UNIT && Cells_Apart_Squared(where, hazard.Where) <= 4 * 4) {
				Live_Event("BRIDGE_KILL", [](AchievementDefType const &, std::string const &, std::string const &) {return(false);});
			} else if (hazard.Kind == ACH_HAZARD_CHAIN && Cells_Apart_Squared(where, hazard.Where) <= 6 * 6) {
				int const kills = ++hazard.Kills;
				Live_Event("TIB_CHAIN_KILL", [&](AchievementDefType const &, std::string const & key, std::string const & value) {
					return(_stricmp(key.c_str(), "MinTargetsHit") == 0 && kills >= Parse_Int(value, 1));
				});
			}
		}
	}

	if (source == nullptr || source->House != PlayerPtr) {
		return;
	}

	SidesType const sides = Count_Sides();
	char const * victim_name = Type_Name(victim);
	char const * source_name = Type_Name(source);
	bool const core_defender = victim->RTTI == RTTI_UNIT && ((UnitClass const *)victim)->Class->IsCoreDefender;

	if (source->RTTI == RTTI_BUILDING) {
		BuildingClass const * b = static_cast<BuildingClass const *>(source);
		if (b->Class != nullptr && b->Class->CanBeOccupied && b->Cargo.How_Many() > 0) {
			Live_Event("GARRISON_KILL", [](AchievementDefType const &, std::string const &, std::string const &) {return(false);});
		}
	}

	Live_Event("UNIT_KILL", [&](AchievementDefType const & def, std::string const & key, std::string const & value) {
		char const * name = key.c_str();
		if (def.Counter) return(false);
		if (_stricmp(name, "VictimType") == 0) return(In_List(value, victim_name) || (core_defender && In_List(value, "DEFENDER")));
		if (_stricmp(name, "AttackerType") == 0) return(In_List(value, source_name));
		if (_stricmp(name, "AttackerCategory") == 0) return(_stricmp(value.c_str(), "Infantry") == 0 && source->RTTI == RTTI_INFANTRY);
		// The entry that asks this means the attacker's own rank, as its description says.
		if (_stricmp(name, "TargetElite") == 0) return(!Is_Yes(value) || source->Veterancy.Is_Elite());
		if (_stricmp(name, "TargetCategory") == 0) return(_stricmp(value.c_str(), "Building") == 0 && building);
		if (_stricmp(name, "Category") == 0) return(Category_Matches(value));
		if (_stricmp(name, "MinHumanOpponents") == 0) return(sides.HumanOpponents >= Parse_Int(value, 1));
		if (_stricmp(name, "FirstKill") == 0) return(!Is_Yes(value) || first);
		return(false);
	});

	// A structure brought down soon after a burrowing unit came up nearby.
	if (building) {
		for (SurfacingType const & surfacing : Live.Surfacings) {
			if (Cells_Apart_Squared(where, surfacing.Where) > 10 * 10) continue;
			long const since = Frame - surfacing.Frame;
			Live_Event("SUB_DROP_KILL", [&](AchievementDefType const &, std::string const & key, std::string const & value) {
				if (_stricmp(key.c_str(), "WindowSeconds") == 0) return(since <= (long)Parse_Int(value, 20) * TICKS_PER_SECOND);
				return(_stricmp(key.c_str(), "AttackerType") == 0);
			});
		}
	}
}


void Achievements_Note_Veinhole(TechnoClass const * source)
{
	// The monster is no techno and belongs to no side; whoever brings it down has killed it.
	if (!Live_Ready() || source == nullptr || source->House != PlayerPtr) {
		return;
	}
	Live_Event("UNIT_KILL", [](AchievementDefType const &, std::string const & key, std::string const & value) {
		return(_stricmp(key.c_str(), "VictimType") == 0 && In_List(value, "VEINHOLE"));
	});
}


void Achievements_Note_Capture(TechnoClass const * target, HouseClass const * from, HouseClass const * to, TechnoClass const * by)
{
	if (!Live_Ready() || target == nullptr || to != PlayerPtr || !Is_Enemy(from)) {
		return;
	}
	char const * target_name = Type_Name(target);
	char const * by_name = Type_Name(by);
	Live_Event("UNIT_CAPTURE", [&](AchievementDefType const &, std::string const & key, std::string const & value) {
		if (_stricmp(key.c_str(), "TargetType") == 0) return(In_List(value, target_name));
		if (_stricmp(key.c_str(), "AttackerType") == 0) return(by != nullptr && In_List(value, by_name));
		return(false);
	});
}


void Achievements_Note_Emp(Cell const & center, int spread, TechnoClass const * source)
{
	if (!Live_Ready() || source == nullptr || source->House != PlayerPtr) {
		return;
	}
	// The enemy vehicles inside the pulse, as the pulse itself picks them.
	Coord const middle = center.As_Coord();
	int hit = 0;
	for (int index = 0; index < Units.Count(); index++) {
		UnitClass const * unit = Units[index];
		if (unit == nullptr || !unit->IsActive || unit->IsInLimbo || unit->Strength <= 0 || !Is_Enemy(unit->House)) continue;
		if (unit->Class->IsCoreDefender || unit->Class->IsSmallVisceroid || unit->Class->IsLargeVisceroid) continue;
		if (Cells_Apart_Squared(unit->Center_Coord(), middle) <= spread * spread) hit++;
	}
	Live_Event("EMP_BLAST", [&](AchievementDefType const &, std::string const & key, std::string const & value) {
		return(_stricmp(key.c_str(), "MinTargetsHit") == 0 && hit >= Parse_Int(value, 1));
	});
}


// A proximity limpet mine of the player's set off by an enemy unit counts as the drone's attach.
void Achievements_Note_Limpet(HouseClass const * owner, TechnoClass const * victim)
{
	if (!Live_Ready() || owner == nullptr || owner != PlayerPtr || victim == nullptr || !Is_Enemy(victim->House)) {
		return;
	}
	char const * name = Type_Name(victim);
	Live_Event("LIMPET_ATTACH", [&](AchievementDefType const &, std::string const & key, std::string const & value) {
		return(_stricmp(key.c_str(), "TargetType") == 0 && In_List(value, name));
	});
}


void Achievements_Note_Crate(HouseClass const * house, bool new_unit)
{
	if (!Live_Ready() || house != PlayerPtr) {
		return;
	}
	if (new_unit && GameModes::Active().SoleSurvivor) {
		Live.CrateSwap = true;
	}
	Live_Event("CRATE_PICKUP", [](AchievementDefType const &, std::string const & key, std::string const & value) {
		return(_stricmp(key.c_str(), "Category") == 0 && Category_Matches(value));
	});
}


void Achievements_Note_Super(HouseClass const * house, int super, Cell const & cell)
{
	if (!Live_Ready() || house != PlayerPtr || super < 0 || super >= SuperWeaponTypes.Count()) {
		return;
	}
	StrikeType strike;
	strike.Weapon = (char const *)SuperWeaponTypes[super]->IniName;
	strike.Frame = Frame;
	strike.Where = cell.As_Coord();
	Live.Strikes.push_back(strike);
}


void Achievements_Note_Visceroid(Coord const & where)
{
	if (!Live_Ready()) {
		return;
	}
	// Seen only if the player can see the cell it happens in.
	CellClass const & cell = Map[where.As_Cell()];
	if (!cell.IsMapped || !cell.IsVisible) {
		return;
	}
	Live_Event("VISCEROID_MERGE", [](AchievementDefType const &, std::string const &, std::string const &) {return(false);});
}


void Achievements_Note_Hazard(Coord const & where, TechnoClass const * source, AchievementHazardType kind)
{
	if (!Live_Ready() || source == nullptr || source->House != PlayerPtr || Live.Hazards.size() >= 64) {
		return;
	}
	HazardType hazard;
	hazard.Kind = kind;
	hazard.Frame = Frame;
	hazard.Where = where;
	Live.Hazards.push_back(hazard);
}


void Achievements_Note_Firestorm(HouseClass const * wall_owner, ObjectClass const * object)
{
	if (!Live_Ready() || wall_owner != PlayerPtr || object == nullptr) {
		return;
	}
	// A shell stopped by the wall counts whoever fired it, since a bullet does not say.
	if (object->Is_Techno() ? !Is_Enemy(((TechnoClass const *)object)->House) : object->RTTI != RTTI_BULLET) {
		return;
	}
	Live_Event("FIRESTORM_BLOCK", [](AchievementDefType const &, std::string const &, std::string const &) {return(false);});
}


void Achievements_Note_Garrison_Breach(TechnoClass const * by, HouseClass const * victim_house)
{
	if (!Live_Ready() || by == nullptr || by->House != PlayerPtr || !Is_Enemy(victim_house)) {
		return;
	}
	Live_Event("GARRISON_BREACH", [](AchievementDefType const &, std::string const &, std::string const &) {return(false);});
}


void Achievements_Note_Spy(BuildingClass const * target, HouseClass const * spy_owner, bool ion_hijacked)
{
	if (!Live_Ready() || target == nullptr || spy_owner != PlayerPtr || !Is_Enemy(target->House)) {
		return;
	}
	bool const valuable = target->Class != nullptr
		&& (target->Class->IsRadar || target->Class->Power > 0 || target->Class->IsRefinery || target->Class->Capacity > 0 || ion_hijacked);
	if (valuable) {
		Live_Event("SPY_INFILTRATE", [](AchievementDefType const &, std::string const &, std::string const &) {return(false);});
	}
	if (ion_hijacked) {
		Live_Event("SPY_ION_HIJACK", [](AchievementDefType const &, std::string const &, std::string const &) {return(false);});
	}
}


void Achievements_Note_Carryall(AircraftClass const * carrier, UnitClass const * cargo)
{
	if (!Live_Ready() || carrier == nullptr || carrier->House != PlayerPtr || cargo == nullptr || cargo->House != PlayerPtr) {
		return;
	}
	if (carrier->Class == nullptr || !carrier->Class->IsCarryall) {
		return;
	}
	Live_Event("CARRYALL_DROP", [](AchievementDefType const &, std::string const &, std::string const &) {return(false);});
}


void Achievements_Note_Commandeer(UnitClass const * vehicle, InfantryClass const * driver)
{
	if (!Live_Ready() || vehicle == nullptr || driver == nullptr || driver->House != PlayerPtr) {
		return;
	}
	Live_Event("VEHICLE_COMMANDEER", [](AchievementDefType const &, std::string const &, std::string const &) {return(false);});
}
