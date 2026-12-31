/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "commanderbinding.h"
#include "commanderrecord.h"

#include "achievements.h"
#include "campaign.h"
#include "dbgprint.h"
#include "gamedirs.h"
#include "globals.h"
#include "ini.h"
#include "init.h"
#include "playstats.h"
#include "profile.h"
#include "rawfile.h"
#include "saveload.h"
#include "savethumb.h"
#include "savever.h"
#include "shellholo.h"
#include "shellscreen.h"
#include "spawner.h"
#include "stockmissions.h"
#include "vector.h"

namespace Commander {

namespace {

bool Campaign_Record(INIClass & ini)
{
	if (Profiles.Load_Campaign_Record(ini)) return(true);
	return(GetFileAttributesA(Profiles.File_Name("CAMPAIGN.INI").c_str()) == INVALID_FILE_ATTRIBUTES
		&& GetLastError() == ERROR_FILE_NOT_FOUND);
}


bool Capture(Record & record)
{
	if (ScenarioActive) return(false);
	if (Campaigns.Count() == 0) Init_Campaigns();
	Achievements_Refresh();
	if (!Achievements_Can_Sync()) return(false);
	for (int i = 0; i < Achievements_Count(); ++i) {
		auto const & id = Achievements_Def(i)->Id;
		if (Stock_Medal(id) && Achievements_Progress(i).Unlocked) record.Medals.insert(id);
	}

	INIClass ini;
	if (!Campaign_Record(ini)) return(false);
	for (int i = 0; i < 4; ++i) {
		auto const slot = CampaignClass::From_Name(StockMissions::CampaignNames[i]);
		if (slot == CAMPAIGN_NONE) continue;
		for (auto map : StockMissions::Maps[i]) {
			auto const mission = ProfileClass::Mission_Record(ini, slot, (std::string(map) + ".MAP").c_str());
			if (mission.Completed && !mission.Unrated && mission.BestDifficulty >= 0) {
				record.Ranks.emplace(map, mission.BestDifficulty);
			}
		}
	}

	PlayStatsType stats;
	Play_Stats_Load(stats);
	auto const & all = stats.Totals[STATS_ALL];
	record.Totals = {all.Played, all.Wins, all.UnitsKilled, all.WinsGDI, all.WinsNod};
	return(true);
}


bool Restore(Record const & record)
{
	if (!Achievements_Can_Sync() || !record.Valid()) return(false);
	INIClass ini;
	if (!Campaign_Record(ini)) return(false);
	bool changed = false;
	for (auto const & [map, rank] : record.Ranks) {
		auto const slot = CampaignClass::From_Name(StockMissions::CampaignNames[Mission_Campaign(map)]);
		if (slot == CAMPAIGN_NONE) continue;
		if (ProfileClass::Merge_Mission_Rank(ini, slot, (map + ".MAP").c_str(), rank)) changed = true;
	}
	if (changed && !Profiles.Save_Campaign_Record(ini)) return(false);
	return(Achievements_Restore({record.Medals.begin(), record.Medals.end()}));
}


std::string Save_Title(std::string const & name)
{
	if (name.size() > 4 && _stricmp(name.c_str() + name.size() - 4, ".SED") == 0) {
		RawFileClass file(Saved_Game_Name(name.c_str()).c_str());
		INIClass ini;
		if (!file.Is_Available() || !ini.Load(file)) return(std::string());
		return(ini.Get_String("RandomMap", "Description"));
	}
	SaveVersionInfo info;
	if (!Get_Savefile_Info(name.c_str(), &info)) return(std::string());
	return(Save_Display_Title(info.Get_Scenario_Description()));
}


Services Game_Services(void)
{
	std::string const name = Profiles.Name();
	std::string const directory = Profiles.Directory();
	Services game;
	game.Name = name;
	game.Directory = Profiles.Root();
	game.SavesDirectory = Profiles.Saves_Directory();
	game.Active = [name, directory]() {
		return(!ScenarioActive && !name.empty() && name == Profiles.Name() && directory == Profiles.Directory());
	};
	game.Capture = Capture;
	game.Restore = Restore;
	game.Open = P2P::Open_Epic_Profile;
	game.Now = GetTickCount64;
	game.Title = Save_Title;
	game.Account = [](bool epic) {Profiles.Set_Cloud_Account(epic);};
	return(game);
}


std::string Save_Changes(void)
{
	std::string out = Profiles.Name();
	WIN32_FIND_DATAA find;
	HANDLE const handle = FindFirstFileA((Profiles.Saves_Directory() + "\\*").c_str(), &find);
	if (handle == INVALID_HANDLE_VALUE) return(out);
	do {
		if (find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
		out += '|';
		out += find.cFileName;
		for (DWORD const part : {find.nFileSizeLow, find.ftLastWriteTime.dwHighDateTime, find.ftLastWriteTime.dwLowDateTime}) {
			out += ' ' + std::to_string(part);
		}
	} while (FindNextFileA(handle, &find));
	FindClose(handle);
	return(out);
}


AutoBackup & Automatic(void)
{
	static AutoBackup backup({
		[]() {return(!ScenarioActive);},
		Backup_Linked,
		[]() {return(Profiles.Auto_Backup());},
		Save_Changes,
		[]() {return(std::make_unique<Session>());},
		[](Session const & session) {
			auto const saves = session.Remote_Saves();
			Profiles.Note_Backup({"", saves.Count, saves.Bytes, session.Left_Out()});
			DebugString("[Cloud] %s\n", session.Message());
		},
		[](char const * message) {DebugString("[Cloud] Backup failed: %s\n", message);},
		GetTickCount64
	});
	return(backup);
}

}


void Auto_Backup_Service(void) {Automatic().Service();}
void Auto_Backup_Stop(void) {Automatic().Stop();}
void Auto_Backup_Hold(bool hold) {Automatic().Hold(hold);}
void Auto_Backup_Forget(void) {Automatic().Forget();}
void Auto_Backup_Ask(void) {Automatic().Ask();}
bool Auto_Backup_Flush(void) {return(Automatic().Flush());}
BackupNote Auto_Backup_Note(void) {return(ScenarioActive ? BackupNote{} : Automatic().Note());}
std::string Auto_Backup_Error(void) {return(Automatic().Error());}


bool Backup_Linked(void)
{
	return(!Spawner_Is_Active() && !Holo_Shot_Folder() && !Shell_Shot_Folder() && Available()
		&& Binding::Inspect(Profiles.Root(), Profiles.Name()) == Binding::State::Linked);
}


bool Available(void)
{
	return(P2P::Epic_Profile_Available());
}


Session::Session(void) : Session(Game_Services())
{
}

}
