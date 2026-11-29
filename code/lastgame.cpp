/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "lastgame.h"

#include "_rect.h"
#include "_rules.h"
#include "_surface.h"
#include "addon.h"
#include "bgfxbackend.h"
#include "cheats.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "imagefile.h"
#include "observerzoom.h"
#include "profile.h"
#include "scenario.h"
#include "session.h"
#include "surface.h"
#include "win.h"
#include "horde.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>


namespace {

void Game_Path(char * path, int size, char const * name)
{
	GetModuleFileNameA(NULL, path, size);
	char * slash = strrchr(path, '\\');
	if (slash != nullptr) {
		slash[1] = '\0';
	} else {
		path[0] = '\0';
	}
	std::string legacy = std::string(path) + name;

	// The record belongs to the active player. The copy kept beside Game.exe from before
	// profiles existed goes to the default profile, once, and is left where it was.
	if (!Profiles.Name().empty()) {
		std::string own = Profiles.File_Name(name);
		if (_stricmp(Profiles.Name().c_str(), ProfileClass::Default_Name()) == 0) {
			CopyFileA(legacy.c_str(), own.c_str(), TRUE);
		}
		strncpy(path, own.c_str(), size - 1);
		path[size - 1] = '\0';
		return;
	}
	strncpy(path, legacy.c_str(), size - 1);
	path[size - 1] = '\0';
}


void Put_Int(char const * section, char const * key, int value, char const * path)
{
	char buffer[32];
	sprintf(buffer, "%d", value);
	WritePrivateProfileStringA(section, key, buffer, path);
}


int Get_Int(char const * section, char const * key, int fallback, char const * path)
{
	return((int)GetPrivateProfileIntA(section, key, fallback, path));
}

}


/// <summary>
/// Asks the renderer to save the next presented frame's battlefield as LASTGAME.JPG.
/// The caller must present a frame afterward for the still to be taken.
/// </summary>
void Last_Game_Request_Snapshot(void)
{
	if (HiddenSurface == nullptr || !TacticalRect.Is_Valid()) {
		return;
	}

	char path[MAX_PATH];
	Game_Path(path, MAX_PATH, "LASTGAME.JPG");
	Rect const & area = Tactical_Screen_Rect();	// The whole battlefield on screen, zoomed or not (observerzoom.h).
	Backend_Request_Screenshot(path, area.X, area.Y, area.Width, area.Height,
		HiddenSurface->Get_Width(), HiddenSurface->Get_Height());
}


/// <summary>
/// Writes the outcome of the skirmish that just ended to LASTGAME.INI and folds it into
/// the player's running record.
/// </summary>
/// <param name="won">Did the local player win?</param>
void Last_Game_Record(bool won)
{
	char path[MAX_PATH];
	Game_Path(path, MAX_PATH, "LASTGAME.INI");

	// A match that used cheats is shown as the last game but left out of the running record (cheats.h).
	int const counted = Cheats::Match_Unrated() ? 0 : 1;
	int played = Get_Int("Record", "Played", 0, path) + counted;
	int wins = Get_Int("Record", "Wins", 0, path) + (won ? counted : 0);
	int losses = Get_Int("Record", "Losses", 0, path) + (won ? 0 : counted);
	int streak = Get_Int("Record", "Streak", 0, path);
	if (counted != 0) {
		streak = won ? (streak > 0 ? streak + 1 : 1) : (streak < 0 ? streak - 1 : -1);
	}

	// The game section is rewritten whole so players from an older, larger game do not linger.
	WritePrivateProfileStringA("LastGame", NULL, NULL, path);
	for (int index = 0; index < LAST_GAME_MAX_PLAYERS; index++) {
		char section[16];
		sprintf(section, "Player%d", index);
		WritePrivateProfileStringA(section, NULL, NULL, path);
	}

	Put_Int("Record", "Played", played, path);
	Put_Int("Record", "Wins", wins, path);
	Put_Int("Record", "Losses", losses, path);
	Put_Int("Record", "Streak", streak, path);

	char const * map = (Scen != nullptr && Scen->Description[0] != '\0') ? Scen->Description : (Scen != nullptr ? Scen->ScenarioName : "");
	WritePrivateProfileStringA("LastGame", "Map", map, path);
	WritePrivateProfileStringA("LastGame", "Result", won ? "Victory" : "Defeat", path);
	Put_Int("LastGame", "Seconds", Scen != nullptr ? (int)(Scen->ElapsedTimer.Value() / TIMER_SECOND) : 0, path);
	WritePrivateProfileStringA("LastGame", "Rules", Addon_Enabled(ADDON_FIRESTORM) ? "Firestorm" : "TiberianSun", path);

	char when[32];
	time_t now = time(nullptr);
	strftime(when, sizeof(when), "%Y-%m-%d %H:%M", localtime(&now));
	WritePrivateProfileStringA("LastGame", "When", when, path);

	char handle[32] = "Commander";
	ConfigINI.Get_String("MultiPlayer", "Handle", "Commander", handle, sizeof(handle));

	int count = 0;
	for (int index = 0; index < Houses.Count() && count < LAST_GAME_MAX_PLAYERS; index++) {
		HouseClass * house = Houses[index];
		if (house == nullptr || house->Class->IsMultiplayPassive || house->IsObserver || Horde::Is_Horde(house)) {
			continue;
		}

		char section[16];
		sprintf(section, "Player%d", count++);

		bool local = (house == PlayerPtr);
		WritePrivateProfileStringA(section, "Name", local ? handle : (char const *)house->IniName, path);
		WritePrivateProfileStringA(section, "Side", house->ActLike == HOUSE_BAD ? "Nod" : "GDI", path);

		char color[16];
		sprintf(color, "%06X", (house->RemapColorRGB.Get_Red() << 16) | (house->RemapColorRGB.Get_Green() << 8) | house->RemapColorRGB.Get_Blue());
		WritePrivateProfileStringA(section, "Color", color, path);
		WritePrivateProfileStringA(section, "Local", local ? "yes" : "no", path);
		WritePrivateProfileStringA(section, "Survived", (local ? won : !house->IsDefeated) ? "yes" : "no", path);

		int kills = 0;
		for (int other = 0; other < 20; other++) {
			kills += house->UnitsKilled[other] + house->BuildingsKilled[other];
		}
		Put_Int(section, "Kills", kills, path);
		Put_Int(section, "Lost", house->UnitsLost + house->BuildingsLost, path);
		Put_Int(section, "Harvested", (int)house->HarvestedCredits, path);
		Put_Int(section, "Spent", (int)house->CreditsSpent, path);
	}
	Put_Int("LastGame", "Players", count, path);
}


/// <summary>
/// Reads the remembered skirmish. The record is filled even when no game has been kept.
/// </summary>
/// <returns>bool; Was a game remembered?</returns>
bool Last_Game_Load(LastGameType & game)
{
	memset(&game, '\0', sizeof(game));

	char path[MAX_PATH];
	Game_Path(path, MAX_PATH, "LASTGAME.INI");

	game.Played = Get_Int("Record", "Played", 0, path);
	game.Wins = Get_Int("Record", "Wins", 0, path);
	game.Losses = Get_Int("Record", "Losses", 0, path);
	game.Streak = Get_Int("Record", "Streak", 0, path);

	char result[32];
	GetPrivateProfileStringA("LastGame", "Result", "", result, sizeof(result), path);
	if (result[0] == '\0') {
		return(false);
	}

	game.Won = (_stricmp(result, "Victory") == 0);
	GetPrivateProfileStringA("LastGame", "Map", "", game.Map, sizeof(game.Map), path);
	GetPrivateProfileStringA("LastGame", "When", "", game.When, sizeof(game.When), path);
	game.Seconds = Get_Int("LastGame", "Seconds", 0, path);

	char rules[32];
	GetPrivateProfileStringA("LastGame", "Rules", "", rules, sizeof(rules), path);
	game.Firestorm = (_stricmp(rules, "Firestorm") == 0);

	game.PlayerCount = std::min(Get_Int("LastGame", "Players", 0, path), LAST_GAME_MAX_PLAYERS);
	for (int index = 0; index < game.PlayerCount; index++) {
		char section[16];
		sprintf(section, "Player%d", index);
		LastGamePlayerType & player = game.Players[index];

		char buffer[32];
		GetPrivateProfileStringA(section, "Name", "", player.Name, sizeof(player.Name), path);
		GetPrivateProfileStringA(section, "Side", "GDI", buffer, sizeof(buffer), path);
		player.IsGDI = (_stricmp(buffer, "Nod") != 0);
		GetPrivateProfileStringA(section, "Color", "ECEEF0", buffer, sizeof(buffer), path);
		player.Color = (unsigned)strtoul(buffer, nullptr, 16);
		GetPrivateProfileStringA(section, "Local", "no", buffer, sizeof(buffer), path);
		player.IsLocal = (_stricmp(buffer, "yes") == 0);
		GetPrivateProfileStringA(section, "Survived", "no", buffer, sizeof(buffer), path);
		player.Survived = (_stricmp(buffer, "yes") == 0);
		player.Kills = Get_Int(section, "Kills", 0, path);
		player.Lost = Get_Int(section, "Lost", 0, path);
		player.Harvested = Get_Int(section, "Harvested", 0, path);
		player.Spent = Get_Int(section, "Spent", 0, path);
	}

	game.IsValid = true;
	return(true);
}


/// <summary>
/// Loads the battlefield still taken at the end of the last skirmish.
/// </summary>
/// <returns>bool; Was a still found and read?</returns>
bool Last_Game_Load_Snapshot(std::vector<uint32_t> & pixels, int & width, int & height)
{
	// Stills from before the JPEG format are plain bitmaps; they are still read.
	// The render thread writes the still a frame or so after the request.
	Backend_Wait_Screenshots(1000);
	char path[MAX_PATH];
	Game_Path(path, MAX_PATH, "LASTGAME.JPG");
	if (Image_Read(path, pixels, width, height)) {
		return(true);
	}
	Game_Path(path, MAX_PATH, "LASTGAME.BMP");
	return(Image_Read(path, pixels, width, height));
}
