/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "profile.h"

#include "cdfile.h"
#include "dbgprint.h"
#include "gamedirs.h"
#include "ini.h"
#include "rawfile.h"

#include <cctype>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

ProfileClass Profiles;

static char const * const DefaultProfileName = "Default";
static char const * const ProfilesFolder = "Profiles";
static char const * const SavesFolder = "Saves";
static char const * const IndexFile = "PROFILES.INI";
static char const * const ProfileFile = "PROFILE.INI";
static char const * const CampaignFile = "CAMPAIGN.INI";
static char const * const StatsFile = "STATS.INI";
static int const FormatVersion = 1;

/*
 * The sections of the shared settings that belong to the player rather than the machine: the
 * gameplay options, and the multiplayer handle, colour and side.
 */
static char const * const ProfileSections[] = {"Options", "MultiPlayer", "CnCNet", "HostGame"};


/// <summary>
/// Reads an INI from the disk. A missing file leaves the INI empty.
/// </summary>
/// <returns>bool; Was the file there?</returns>
static bool Load_Ini(std::string const & path, INIClass & ini)
{
	RawFileClass file(path.c_str());
	if (!file.Is_Available()) {
		return(false);
	}

	ini.Load(file);
	return(true);
}


/// <summary>
/// Replaces an INI on the disk atomically. The new contents are written beside it first and
/// moved into place only when complete, and the copy being replaced is kept as a .bak.
/// </summary>
/// <returns>bool; Was the file replaced?</returns>
static bool Save_Ini(std::string const & path, INIClass const & ini)
{
	std::string const temp = path + ".tmp";
	DeleteFileA(temp.c_str());

	{
		RawFileClass file(temp.c_str());
		ini.Save(file);
		file.Close();
	}

	WIN32_FILE_ATTRIBUTE_DATA data;
	if (!GetFileAttributesExA(temp.c_str(), GetFileExInfoStandard, &data)
		|| (data.nFileSizeLow == 0 && data.nFileSizeHigh == 0)) {
		DeleteFileA(temp.c_str());
		DebugString("[Profile] Could not write %s.\n", path.c_str());
		return(false);
	}

	if (GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
		CopyFileA(path.c_str(), (path + ".bak").c_str(), FALSE);
	}

	if (!MoveFileExA(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
		DeleteFileA(temp.c_str());
		DebugString("[Profile] Could not replace %s.\n", path.c_str());
		return(false);
	}

	return(true);
}


static bool Is_Directory(std::string const & path)
{
	DWORD attributes = GetFileAttributesA(path.c_str());
	return(attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
}


static std::string Now_Text(void)
{
	char text[32];
	time_t now = time(NULL);
	struct tm local;

	if (localtime_s(&local, &now) != 0 || strftime(text, sizeof(text), "%Y-%m-%d %H:%M:%S", &local) == 0) {
		return(std::string());
	}
	return(text);
}


char const * ProfileClass::Default_Name(void)
{
	return(DefaultProfileName);
}


/// <summary>
/// A profile name becomes a folder name, so it must be one Windows accepts and one that cannot
/// climb out of the profiles folder.
/// </summary>
bool ProfileClass::Is_Valid_Name(char const * name)
{
	if (name == NULL) return(false);

	size_t const length = strlen(name);
	if (length == 0 || length > 32) return(false);
	if (name[0] == ' ' || name[length - 1] == ' ') return(false);

	for (size_t index = 0; index < length; index++) {
		unsigned char c = (unsigned char)name[index];
		if (!std::isalnum(c) && c != ' ' && c != '_' && c != '-') return(false);
	}

	static char const * const reserved[] = {"CON", "PRN", "AUX", "NUL"};
	for (char const * word : reserved) {
		if (_stricmp(name, word) == 0) return(false);
	}

	if ((_strnicmp(name, "COM", 3) == 0 || _strnicmp(name, "LPT", 3) == 0) && length == 4 && std::isdigit((unsigned char)name[3])) {
		return(false);
	}

	return(true);
}


std::string ProfileClass::Root(void) const
{
	return(User_Directory_Name() + ProfilesFolder + '\\');
}


std::string ProfileClass::Directory(void) const
{
	return(Root() + ActiveName + '\\');
}


std::string ProfileClass::Saves_Directory(void) const
{
	return(Directory() + SavesFolder);
}


std::string ProfileClass::File_Name(char const * file) const
{
	return(Directory() + file);
}


std::vector<std::string> ProfileClass::List(void) const
{
	std::vector<std::string> names;
	WIN32_FIND_DATAA find;
	HANDLE handle = FindFirstFileA((Root() + "*").c_str(), &find);

	if (handle == INVALID_HANDLE_VALUE) {
		return(names);
	}

	do {
		if ((find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0 && find.cFileName[0] != '.' && Is_Valid_Name(find.cFileName)) {
			names.push_back(find.cFileName);
		}
	} while (FindNextFileA(handle, &find));

	FindClose(handle);
	return(names);
}


int ProfileClass::Menu_Theme(char const * name, int fallback) const
{
	INIClass ini;
	if (!Is_Valid_Name(name) || !Load_Ini(Root() + name + '\\' + ProfileFile, ini)) return(fallback);
	return(ini.Get_Int("Options", "ShellTheme", fallback));
}


bool ProfileClass::Auto_Backup(void) const
{
	INIClass ini;
	return(!ActiveName.empty() && Load_Ini(File_Name(ProfileFile), ini) && ini.Get_Bool("Cloud", "AutoBackup", false));
}


void ProfileClass::Set_Auto_Backup(bool on) const
{
	INIClass ini;
	if (ActiveName.empty() || !Load_Ini(File_Name(ProfileFile), ini)) return;
	ini.Put_Bool("Cloud", "AutoBackup", on);
	Save_Ini(File_Name(ProfileFile), ini);
}


bool ProfileClass::Cloud_Account(void) const
{
	INIClass ini;
	return(!ActiveName.empty() && Load_Ini(File_Name(ProfileFile), ini) && ini.Get_Bool("Cloud", "EpicAccount", false));
}


void ProfileClass::Set_Cloud_Account(bool on) const
{
	INIClass ini;
	if (ActiveName.empty() || !Load_Ini(File_Name(ProfileFile), ini) || ini.Get_Bool("Cloud", "EpicAccount", false) == on) return;
	ini.Put_Bool("Cloud", "EpicAccount", on);
	Save_Ini(File_Name(ProfileFile), ini);
}


ProfileBackupType ProfileClass::Last_Backup(void) const
{
	INIClass ini;
	if (ActiveName.empty() || !Load_Ini(File_Name(ProfileFile), ini)) return {};
	ProfileBackupType out;
	out.When = ini.Get_String("Cloud", "LastBackup");
	out.Saves = ini.Get_Int("Cloud", "LastBackupSaves", 0);
	out.Bytes = (unsigned long long)ini.Get_Int("Cloud", "LastBackupKB", 0) * 1024;
	out.LeftOut = ini.Get_Int("Cloud", "LastBackupLeftOut", 0);
	return(out);
}


void ProfileClass::Note_Backup(ProfileBackupType const & backup) const
{
	INIClass ini;
	if (ActiveName.empty() || !Load_Ini(File_Name(ProfileFile), ini)) return;
	ini.Put_String("Cloud", "LastBackup", Now_Text().c_str());
	ini.Put_Int("Cloud", "LastBackupSaves", backup.Saves);
	ini.Put_Int("Cloud", "LastBackupKB", (int)((backup.Bytes + 1023) / 1024));
	ini.Put_Int("Cloud", "LastBackupLeftOut", backup.LeftOut);
	Save_Ini(File_Name(ProfileFile), ini);
}


bool ProfileClass::Create(char const * name)
{
	if (!Is_Valid_Name(name)) return(false);

	for (std::string const & existing : List()) {
		if (_stricmp(existing.c_str(), name) == 0) return(false);
	}

	CreateDirectoryA(Root().c_str(), NULL);
	std::string const folder = Root() + name;
	if (!CreateDirectoryA(folder.c_str(), NULL)) return(false);
	CreateDirectoryA((folder + '\\' + SavesFolder).c_str(), NULL);

	INIClass ini;
	ini.Put_Int("Profile", "Version", FormatVersion);
	ini.Put_String("Profile", "Name", name);
	ini.Put_String("Profile", "Created", Now_Text().c_str());
	return(Save_Ini(folder + '\\' + ProfileFile, ini));
}


void ProfileClass::Init(char const * requested)
{
	CreateDirectoryA(Root().c_str(), NULL);

	std::vector<std::string> const names = List();
	std::string choice;

	auto find = [&](char const * wanted) -> std::string {
		if (wanted != NULL && *wanted != '\0') {
			for (std::string const & name : names) {
				if (_stricmp(name.c_str(), wanted) == 0) return(name);
			}
		}
		return(std::string());
	};

	if (requested != NULL && *requested != '\0') {
		choice = find(requested);
		if (choice.empty() && Create(requested)) {
			choice = requested;
		}
	}

	if (choice.empty()) {
		INIClass index;
		Load_Ini(Root() + IndexFile, index);
		choice = find(index.Get_String("Profiles", "LastUsed").c_str());
	}

	if (choice.empty()) {
		choice = DefaultProfileName;
	}

	if (!Select(choice.c_str())) {
		DebugString("[Profile] Could not open profile %s.\n", choice.c_str());
	}
}


bool ProfileClass::Select(char const * name)
{
	if (!Is_Valid_Name(name)) return(false);

	CreateDirectoryA(Root().c_str(), NULL);

	std::string const folder = Root() + name;
	CreateDirectoryA(folder.c_str(), NULL);
	CreateDirectoryA((folder + '\\' + SavesFolder).c_str(), NULL);
	if (!Is_Directory(folder)) return(false);

	ActiveName = name;
	CDFileClass::Set_Profile_Path(Directory().c_str());

	INIClass profile;
	bool const present = Load_Ini(File_Name(ProfileFile), profile);
	bool changed = !present;

	if (!present) {
		profile.Put_Int("Profile", "Version", FormatVersion);
		profile.Put_String("Profile", "Name", name);
		profile.Put_String("Profile", "Created", Now_Text().c_str());
	}

	if (_stricmp(name, DefaultProfileName) == 0 && !profile.Get_Bool("Profile", "Migrated", false)) {
		Migrate_From_Legacy();
		profile.Put_Bool("Profile", "Migrated", true);
		changed = true;
	}

	if (changed) {
		Save_Ini(File_Name(ProfileFile), profile);
	}

	INIClass index;
	Load_Ini(Root() + IndexFile, index);
	if (_stricmp(index.Get_String("Profiles", "LastUsed").c_str(), name) != 0) {
		index.Put_String("Profiles", "LastUsed", name);
		Save_Ini(Root() + IndexFile, index);
	}

	DebugString("[Profile] Active profile is %s.\n", name);
	return(true);
}


/// <summary>
/// Brings what a player had before profiles existed into the default profile. The originals
/// are copied, not moved, and nothing already in the profile is overwritten.
/// </summary>
void ProfileClass::Migrate_From_Legacy(void) const
{
	std::string const user = User_Directory_Name();
	std::string const legacy = user + "Saved Games\\";
	std::string const saves = Saves_Directory() + '\\';
	int copied = 0;

	WIN32_FIND_DATAA find;
	HANDLE handle = FindFirstFileA((legacy + "*").c_str(), &find);
	if (handle != INVALID_HANDLE_VALUE) {
		do {
			if ((find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
				if (CopyFileA((legacy + find.cFileName).c_str(), (saves + find.cFileName).c_str(), TRUE)) {
					copied++;
				}
			}
		} while (FindNextFileA(handle, &find));
		FindClose(handle);
	}

	if (CopyFileA((user + "Keyboard.ini").c_str(), File_Name("KEYBOARD.INI").c_str(), TRUE)) {
		copied++;
	}

	DebugString("[Profile] Brought %d existing files into the default profile.\n", copied);
}


/// <summary>
/// Applies this profile's gameplay options over the shared settings, entry by entry. An entry
/// the profile does not have keeps the shared value, which is also how a new profile starts.
/// </summary>
void ProfileClass::Overlay_Options(INIClass & settings) const
{
	INIClass profile;
	if (ActiveName.empty() || !Load_Ini(File_Name(ProfileFile), profile)) return;

	for (char const * section : ProfileSections) {
		for (int index = 0; index < profile.Entry_Count(section); index++) {
			char const * entry = profile.Get_Entry(section, index);
			settings.Put_String(section, entry, profile.Get_String(section, entry).c_str());
		}
	}
}


/// <summary>
/// Writes the gameplay options the shared settings currently hold into this profile.
/// </summary>
void ProfileClass::Store_Options(INIClass const & settings) const
{
	if (ActiveName.empty()) return;

	INIClass profile;
	Load_Ini(File_Name(ProfileFile), profile);

	for (char const * section : ProfileSections) {
		profile.Clear(section);

		for (int index = 0; index < settings.Entry_Count(section); index++) {
			char const * entry = settings.Get_Entry(section, index);
			profile.Put_String(section, entry, settings.Get_String(section, entry).c_str());
		}
	}

	Save_Ini(File_Name(ProfileFile), profile);
}


bool ProfileClass::Load_Skirmish(INIClass & ini) const
{
	return(!ActiveName.empty() && Load_Ini(File_Name("SKIRMISH.INI"), ini));
}


bool ProfileClass::Save_Skirmish(INIClass const & ini) const
{
	return(!ActiveName.empty() && Save_Ini(File_Name("SKIRMISH.INI"), ini));
}


bool ProfileClass::Load_Live_Play(INIClass & ini) const
{
	return(!ActiveName.empty() && Load_Ini(File_Name("MAPEDIT.INI"), ini));
}


bool ProfileClass::Save_Live_Play(INIClass const & ini) const
{
	return(!ActiveName.empty() && Save_Ini(File_Name("MAPEDIT.INI"), ini));
}


bool ProfileClass::Load_WDT(INIClass & ini) const
{
	return(!ActiveName.empty() && Load_Ini(File_Name("WDT.INI"), ini));
}


bool ProfileClass::Save_WDT(INIClass const & ini) const
{
	return(!ActiveName.empty() && Save_Ini(File_Name("WDT.INI"), ini));
}


bool ProfileClass::Load_Achievements(INIClass & ini) const
{
	return(!ActiveName.empty() && Load_Ini(File_Name("ACHIEVE.INI"), ini));
}


bool ProfileClass::Save_Achievements(INIClass const & ini) const
{
	return(!ActiveName.empty() && Save_Ini(File_Name("ACHIEVE.INI"), ini));
}


bool ProfileClass::Load_Commanders(INIClass & ini) const
{
	if (ActiveName.empty()) {
		return(false);
	}
	std::string const path = File_Name("COMMANDERS.INI");
	if (Load_Ini(path, ini) && ini.Is_Present("Commanders", "Version")) {
		return(true);
	}
	ini.Clear();
	return(Load_Ini(path + ".bak", ini) && ini.Is_Present("Commanders", "Version"));
}


bool ProfileClass::Save_Commanders(INIClass const & ini) const
{
	return(!ActiveName.empty() && Save_Ini(File_Name("COMMANDERS.INI"), ini));
}


bool ProfileClass::Reset_Commanders(void) const
{
	if (ActiveName.empty()) {
		return(false);
	}
	std::string const path = File_Name("COMMANDERS.INI");
	DeleteFileA((path + ".tmp").c_str());
	DeleteFileA((path + ".bak").c_str());
	DeleteFileA(path.c_str());
	return(true);
}


static std::string Mission_Section(int campaign, char const * scenario_name)
{
	return("Mission." + std::to_string(campaign) + '.' + (scenario_name != NULL ? scenario_name : ""));
}


static void Add_Stats(int seconds, char const * counter, std::string const & path)
{
	INIClass stats;
	Load_Ini(path, stats);

	stats.Put_Int("Stats", "Version", FormatVersion);
	stats.Put_Int("Stats", "PlayTimeSeconds", stats.Get_Int("Stats", "PlayTimeSeconds", 0) + (seconds > 0 ? seconds : 0));
	if (counter != NULL) {
		stats.Put_Int("Stats", counter, stats.Get_Int("Stats", counter, 0) + 1);
	}
	stats.Put_String("Stats", "LastPlayed", Now_Text().c_str());

	Save_Ini(path, stats);
}


void ProfileClass::Record_Mission_Won(int campaign, char const * scenario_name, int seconds, int difficulty, int computer_difficulty) const
{
	if (ActiveName.empty()) return;

	std::string const path = File_Name(CampaignFile);
	INIClass ini;
	Load_Ini(path, ini);

	std::string const section = Mission_Section(campaign, scenario_name);
	int const best = ini.Get_Int(section.c_str(), "BestTimeSeconds", 0);

	/*
	 * The mission's rank is the hardest difficulty it has been won on. Winning it again can
	 * raise the rank and never lowers it. A mission won before ranks were kept has only the
	 * difficulty of its last win to go by, so that is where its rank starts.
	 */
	int const rank = ProfileClass::Mission_Record(ini, campaign, scenario_name).BestDifficulty;
	if (difficulty >= 0 && difficulty <= 2 && difficulty > rank) {
		ini.Put_Int(section.c_str(), "BestDifficulty", difficulty);
		ini.Put_String(section.c_str(), "BestDifficultyDate", Now_Text().c_str());
	} else if (rank >= 0 && !ini.Is_Present(section.c_str(), "BestDifficulty")) {
		ini.Put_Int(section.c_str(), "BestDifficulty", rank);
	}

	ini.Put_Int("Campaign", "Version", FormatVersion);
	ini.Put_String(section.c_str(), "State", "Completed");
	if (ini.Is_Present(section.c_str(), "Unrated")) ini.Put_Int(section.c_str(), "Unrated", 0);
	ini.Put_Int(section.c_str(), "Attempts", ini.Get_Int(section.c_str(), "Attempts", 0) + 1);
	ini.Put_Int(section.c_str(), "Wins", ini.Get_Int(section.c_str(), "Wins", 0) + 1);
	ini.Put_Int(section.c_str(), "LastDifficulty", difficulty);
	ini.Put_Int(section.c_str(), "LastComputerDifficulty", computer_difficulty);
	if (seconds > 0 && (best <= 0 || seconds < best)) {
		ini.Put_Int(section.c_str(), "BestTimeSeconds", seconds);
	}
	ini.Put_String(section.c_str(), "LastCompleted", Now_Text().c_str());

	Save_Ini(path, ini);
	Add_Stats(seconds, "MissionsWon", File_Name(StatsFile));
}


/// <summary>
/// Marks a mission completed by a match that used cheats. It unlocks what completion unlocks and
/// carries no rank, time, win count or statistics; a mission already completed is left untouched.
/// </summary>
void ProfileClass::Record_Mission_Completed_Unrated(int campaign, char const * scenario_name) const
{
	if (ActiveName.empty()) return;

	std::string const path = File_Name(CampaignFile);
	INIClass ini;
	Load_Ini(path, ini);

	std::string const section = Mission_Section(campaign, scenario_name);
	if (_stricmp(ini.Get_String(section.c_str(), "State").c_str(), "Completed") == 0) return;

	ini.Put_Int("Campaign", "Version", FormatVersion);
	ini.Put_String(section.c_str(), "State", "Completed");
	ini.Put_Int(section.c_str(), "Unrated", 1);

	Save_Ini(path, ini);
}


void ProfileClass::Record_Mission_Lost(int campaign, char const * scenario_name, int seconds) const
{
	if (ActiveName.empty()) return;

	std::string const path = File_Name(CampaignFile);
	INIClass ini;
	Load_Ini(path, ini);

	std::string const section = Mission_Section(campaign, scenario_name);

	ini.Put_Int("Campaign", "Version", FormatVersion);
	if (!ini.Is_Present(section.c_str(), "State")) {
		ini.Put_String(section.c_str(), "State", "Available");
	}
	ini.Put_Int(section.c_str(), "Attempts", ini.Get_Int(section.c_str(), "Attempts", 0) + 1);
	ini.Put_Int(section.c_str(), "Losses", ini.Get_Int(section.c_str(), "Losses", 0) + 1);

	Save_Ini(path, ini);
	Add_Stats(seconds, "MissionsLost", File_Name(StatsFile));
}


/// <summary>
/// Remembers which mission the campaign goes on to next, so it can be resumed without a save.
/// The mission is named as well as numbered, since the name is what stays stable if the
/// campaign list is ever reordered.
/// </summary>
void ProfileClass::Record_Resume(int campaign, int scenario, char const * scenario_name) const
{
	if (ActiveName.empty()) return;

	std::string const path = File_Name(CampaignFile);
	INIClass ini;
	Load_Ini(path, ini);

	ini.Put_Int("Campaign", "Version", FormatVersion);
	ini.Put_Int("Resume", "Campaign", campaign);
	ini.Put_Int("Resume", "Scenario", scenario);
	ini.Put_String("Resume", "ScenarioName", scenario_name != NULL ? scenario_name : "");

	Save_Ini(path, ini);
}


void ProfileClass::Record_Campaign_Complete(int campaign) const
{
	if (ActiveName.empty()) return;

	std::string const path = File_Name(CampaignFile);
	INIClass ini;
	Load_Ini(path, ini);

	std::string const section = "Campaign." + std::to_string(campaign);

	ini.Put_Int("Campaign", "Version", FormatVersion);
	ini.Put_Int(section.c_str(), "TimesCompleted", ini.Get_Int(section.c_str(), "TimesCompleted", 0) + 1);
	ini.Put_String(section.c_str(), "LastCompleted", Now_Text().c_str());
	ini.Clear("Resume");

	Save_Ini(path, ini);
}


void ProfileClass::Record_Skirmish(bool won, int seconds) const
{
	if (ActiveName.empty()) return;

	Add_Stats(seconds, won ? "SkirmishWon" : "SkirmishLost", File_Name(StatsFile));
}


bool ProfileClass::Get_Resume(int & campaign, int & scenario, std::string & scenario_name) const
{
	INIClass ini;
	if (ActiveName.empty() || !Load_Ini(File_Name(CampaignFile), ini) || !ini.Is_Present("Resume", "ScenarioName")) {
		return(false);
	}

	campaign = ini.Get_Int("Resume", "Campaign", 0);
	scenario = ini.Get_Int("Resume", "Scenario", 0);
	scenario_name = ini.Get_String("Resume", "ScenarioName");
	return(!scenario_name.empty());
}


bool ProfileClass::Load_Campaign_Record(INIClass & ini) const
{
	return(!ActiveName.empty() && Load_Ini(File_Name(CampaignFile), ini));
}


bool ProfileClass::Save_Campaign_Record(INIClass const & ini) const
{
	return(!ActiveName.empty() && Save_Ini(File_Name(CampaignFile), ini));
}


// A restored rank carries no new win, completion time or resume point.
bool ProfileClass::Merge_Mission_Rank(INIClass & ini, int campaign, char const * scenario_name, int rank)
{
	if (rank < 0 || rank > 2) return(false);
	auto const mission = Mission_Record(ini, campaign, scenario_name);
	if (mission.Completed && !mission.Unrated && mission.BestDifficulty >= rank) return(false);
	auto const section = Mission_Section(campaign, scenario_name);
	ini.Put_Int("Campaign", "Version", FormatVersion);
	ini.Put_String(section.c_str(), "State", "Completed");
	ini.Put_Int(section.c_str(), "BestDifficulty", rank);
	ini.Clear(section.c_str(), "BestDifficultyDate");
	ini.Clear(section.c_str(), "Unrated");
	return(true);
}


/// <summary>
/// Looks one mission up in a campaign record already read. The rank is the hardest difficulty
/// the mission is known to have been won on; a record written before ranks were kept falls
/// back on the difficulty of its last win, and has no rank when even that is missing.
/// </summary>
ProfileMissionType ProfileClass::Mission_Record(INIClass const & ini, int campaign, char const * scenario_name)
{
	ProfileMissionType mission;
	std::string const section = Mission_Section(campaign, scenario_name);

	mission.Attempted = ini.Is_Present(section.c_str(), "State");
	mission.Completed = _stricmp(ini.Get_String(section.c_str(), "State").c_str(), "Completed") == 0;
	if (!mission.Completed) {
		return(mission);
	}

	mission.LastDifficulty = ini.Get_Int(section.c_str(), "LastDifficulty", -1);
	if (mission.LastDifficulty < 0 || mission.LastDifficulty > 2) mission.LastDifficulty = -1;

	mission.BestDifficulty = ini.Get_Int(section.c_str(), "BestDifficulty", mission.LastDifficulty);
	if (mission.BestDifficulty < 0 || mission.BestDifficulty > 2) mission.BestDifficulty = -1;

	mission.BestSeconds = ini.Get_Int(section.c_str(), "BestTimeSeconds", 0);
	mission.Wins = ini.Get_Int(section.c_str(), "Wins", 0);
	mission.Unrated = ini.Get_Int(section.c_str(), "Unrated", 0) != 0;
	mission.LastCompleted = ini.Get_String(section.c_str(), "LastCompleted");
	return(mission);
}


std::string Profile_Saves_Folder(void)
{
	return(Profiles.Saves_Directory());
}
