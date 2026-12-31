/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <string>
#include <vector>

class INIClass;

/*
 * What the profile holds about one campaign mission. A mission is ranked by the hardest
 * difficulty it has been won on: 0 easy, 1 normal, 2 hard, or -1 when it was won before
 * ranks were kept and nothing says how hard it was.
 */
struct ProfileMissionType
{
	bool Completed = false;
	bool Attempted = false;			// Has it been played at all, won or lost?
	int BestDifficulty = -1;
	int LastDifficulty = -1;
	int BestSeconds = 0;			// The quickest win, or 0 when no time was kept.
	int Wins = 0;
	bool Unrated = false;			// Completed only in matches that used cheats: no rank, time or win count.
	std::string LastCompleted;		// Local time, YYYY-MM-DD HH:MM:SS.
};

/*
 * The last finished cloud backup of a profile.
 */
struct ProfileBackupType
{
	std::string When;		// Local time, YYYY-MM-DD HH:MM:SS; empty when there has been none.
	int Saves = 0;
	unsigned long long Bytes = 0;
	int LeftOut = 0;		// Files the cloud had no room for.
};

/*
 * A player profile is a folder under the user directory, Profiles\<name>\, holding what
 * belongs to one player: saved games, key bindings, gameplay options, campaign progress and
 * statistics. Video and audio settings stay in the shared SUN.INI, since they describe the
 * machine rather than the player.
 *
 * Every file is an INI written through the engine's own INI class. Files are replaced
 * atomically, with the previous copy kept as a .bak, so an interrupted write never leaves a
 * half-written profile behind.
 */
class ProfileClass
{
	public:
		static char const * Default_Name(void);
		static bool Is_Valid_Name(char const * name);

		/*
		 * Chooses the profile to play as: the one the command line asked for, else the last
		 * one used, else the default. Creates it, and on first run brings the player's
		 * existing saved games and key bindings across into the default profile.
		 */
		void Init(char const * requested);

		bool Select(char const * name);
		bool Create(char const * name);
		int Menu_Theme(char const * name, int fallback) const;

		// Whether this profile backs itself up to the cloud in the menus, and its last backup.
		bool Auto_Backup(void) const;
		void Set_Auto_Backup(bool on) const;
		// Whether the last sign-in was with an Epic account, which a backup needs to be restored on another PC.
		bool Cloud_Account(void) const;
		void Set_Cloud_Account(bool on) const;
		ProfileBackupType Last_Backup(void) const;
		void Note_Backup(ProfileBackupType const & backup) const;	// Stamped with the current time.
		std::vector<std::string> List(void) const;

		std::string const & Name(void) const {return(ActiveName);}
		std::string Root(void) const;
		std::string Directory(void) const;
		std::string Saves_Directory(void) const;
		std::string File_Name(char const * file) const;

		/*
		 * The gameplay options kept per profile. Applied over the shared settings when they
		 * are read, and written back when the settings are saved.
		 */
		void Overlay_Options(INIClass & settings) const;
		void Store_Options(INIClass const & settings) const;

		/*
		 * Campaign progress and statistics.
		 */
		void Record_Mission_Won(int campaign, char const * scenario_name, int seconds, int difficulty, int computer_difficulty) const;
		void Record_Mission_Completed_Unrated(int campaign, char const * scenario_name) const;
		void Record_Mission_Lost(int campaign, char const * scenario_name, int seconds) const;
		void Record_Resume(int campaign, int scenario, char const * scenario_name) const;
		void Record_Campaign_Complete(int campaign) const;
		void Record_Skirmish(bool won, int seconds) const;
		bool Get_Resume(int & campaign, int & scenario, std::string & scenario_name) const;

		/*
		 * The campaign record as it stands, read once, and one mission looked up in it. The
		 * record is the profile's CAMPAIGN.INI; a profile with none reads as nothing completed.
		 */
		bool Load_Campaign_Record(INIClass & ini) const;
		bool Save_Campaign_Record(INIClass const & ini) const;
		static ProfileMissionType Mission_Record(INIClass const & ini, int campaign, char const * scenario_name);
		static bool Merge_Mission_Rank(INIClass & ini, int campaign, char const * scenario_name, int rank);

		// The skirmish setup the player left behind: map, seats, rules, money. Kept whole in
		// SKIRMISH.INI so the screen can put every choice back the way it was.
		bool Load_Skirmish(INIClass & ini) const;
		bool Save_Skirmish(INIClass const & ini) const;

		// The same for the map editor's page, MAPEDIT.INI. Load_Live_Play is false when the profile has none yet.
		bool Load_Live_Play(INIClass & ini) const;
		bool Save_Live_Play(INIClass const & ini) const;

		// The World Domination Tour record, WDT.INI. Load_WDT is false when the profile has none yet.
		bool Load_WDT(INIClass & ini) const;
		bool Save_WDT(INIClass const & ini) const;

		// The achievements earned, ACHIEVE.INI. Load_Achievements is false when the profile has none yet.
		bool Load_Achievements(INIClass & ini) const;
		bool Save_Achievements(INIClass const & ini) const;

		// Stage 8 commander profile memory, COMMANDERS.INI.
		bool Load_Commanders(INIClass & ini) const;
		bool Save_Commanders(INIClass const & ini) const;
		bool Reset_Commanders(void) const;

	private:
		void Migrate_From_Legacy(void) const;

		std::string ActiveName;
};

extern ProfileClass Profiles;

/*
 * Where saved games go for the active profile, for the file layer that names them.
 */
std::string Profile_Saves_Folder(void);
