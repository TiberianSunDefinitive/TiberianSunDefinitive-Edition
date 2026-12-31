/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "worlddom.h"

#include "_mixfile.h"
#include "_pk.h"
#include "_rules.h"
#include "addon.h"
#include "aiprofilectl.h"
#include "ccfile.h"
#include "computerlevel.h"
#include "conquer.h"
#include "gamemode.h"
#include "grphmenu.h"
#include "ini.h"
#include "init.h"
#include "language/language.h"
#include "mapgen.h"
#include "mixfile.h"
#include "mplayer.h"
#include "msgbox.h"
#include "profile.h"
#include "rules.h"
#include "rmgstarts.h"
#include "netshare.h"
#include "savestream.h"
#include "ownrdraw.h"
#include "preview.h"
#include "session.h"
#include "shellmapsel.h"
#include "shellmenu.h"
#include "shellmissions.h"
#include "wdtchallenge.h"
#include "wdtchallengectl.h"
#include "wdtcommanders.h"
#include "wdtnet.h"
#include "data.h"
#include "dbgprint.h"
#include "win.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>

#include "holotour.h"


using namespace WorldDominationTour;


// The name a tour campaign is recorded under. The online service that supplied it is
// gone, so it stays empty until a tour server can be reached again.
static char g_NickName[40];


extern WDTPointer<WDTState> g_WDTNewState;
extern WDTPointer<WDTState> g_WDTResumedState;
extern WDTPointer<void> g_WDTUnusedPointer1;
extern WDTPointer<void> g_WDTUnusedPointer2;
extern WDTPointer<Campaign> g_WDTNewCampaign;
extern WDTPointer<Campaign> g_WDTResumedCampaign;



/// <summary>
/// Handles the dialog messages for the tour side choice menu.
/// This routine gives the owner draw default handler first refusal and, for a button it
/// does not consume, records the player's choice in the dialog result.
/// </summary>
/// <returns>
/// Returns with the result of the owner draw handler, or FALSE if it left the message alone.
/// </returns>
INT_PTR CALLBACK WDT_Faction_Choice_Menu_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
	int* retval;

	INT_PTR rc = OwnerDraw::Default_Dialog_Proc(window, message, wparam, lparam);

	if (rc == 0) {

		switch (message) {
			case WM_COMMAND: {
				retval = (int *)GetWindowLongPtr(window, DWLP_USER);
				switch (LOWORD(wparam)) {
					case IDC_PICKCLAN_JOIN:
						*retval = 1;
						break;

					case IDC_PICKCLAN_GDI:
						*retval = 2;
						break;

					case IDC_PICKCLAN_NOD:
						*retval = 3;
						break;

					case IDC_CANCEL:
						*retval = 4;
						break;
				}
				break;
			}
		}
		return(FALSE);
	}
	return(rc);
}


/// <summary>
/// Asks the player which side to fight for using the owner-draw dialog.
/// The graphic side menu lives in the tour mix, so this is what a Firestorm
/// install that never copied that mix can still present.
/// </summary>
/// <returns>Returns with the side the player chose, or zero if the choice was declined.</returns>
static int Do_WDT_Faction_Choice_Dialog(void)
{
	int retval = -1;
	HWND dialog = OwnerDraw::Begin_Dialog(IDD_WDT_PICK_CLAN, WDT_Faction_Choice_Menu_Proc);
	if (dialog == 0) {
		return(2);
	}

	SetWindowLongPtr(dialog, DWLP_USER, (LONG_PTR)&retval);
	OwnerDraw::Display_Dialog(dialog);

	while (retval == -1) {
		if (OwnerDraw::Dialog_Message_Handler() == true) {
			break;
		}
		Title_Screen_Restore(false);
	}

	ShowWindow(dialog, SW_HIDE);
	UpdateWindow(MainWindow);
	OwnerDraw::End_Dialog(dialog);

	switch (retval) {
		case 1:
		case 2:
			return(2);

		case 3:
			return(3);
	}
	return(0);
}


/// <summary>
/// Asks the player which side to fight for in the tour.
/// This routine runs the graphic menu when its control file is present, and the
/// side-choice dialog otherwise.
/// </summary>
/// <returns>Returns with the side the player chose, or zero if the choice was declined.</returns>
int Do_WDT_Faction_Choice_Menu(void)
{
	GraphicMenu *gmenu = Do_Graphic_Menu("WDTChoice.ini", "WDTFactionChoiceMenu");
	if (gmenu != NULL) {
		int rc = gmenu->Presentation();
		delete gmenu;
		switch (rc) {
			case 1: return(2);
			case 2: return(3);
		}
		return(0);
	}
	return(Do_WDT_Faction_Choice_Dialog());
}

int g_WDTChosenSide = 0;


/*
 * The territory record carries its biome and time of day in the tour server's numbering,
 * which the map generator translates (MapSeedClass::Fixup_WDT_Settings). It is not the
 * generator's own BIOME_ and TIME_OF_DAY_ numbering.
 */
enum {
	WDT_WIRE_TUNDRA = 0,
	WDT_WIRE_DESERT,
	WDT_WIRE_TAIGA,
	WDT_WIRE_TEMPERATE,
	WDT_WIRE_MUTATED,
	WDT_WIRE_PACIFICNW,
	WDT_WIRE_TOKYO
};

enum {
	WDT_WIRE_AFTERNOON = 0,
	WDT_WIRE_DUSK,
	WDT_WIRE_MORNING,
	WDT_WIRE_NIGHT
};


/*
 * WDTRULES.INI, beside the game: the rule profile, set map and neighbours of every
 * territory. The server that once supplied a territory's battle settings is gone, so this
 * file stands in for it. Without the file the compiled rules below are used and the front
 * is a line through the territory list.
 */
#define WDT_MAX_ADJACENT 12

struct WDTRuleRecord
{
	bool Valid;
	char Name[40];				// Name=, shown for the territories of the theatres without compiled names.
	char Profile[40];
	char ProfileName[48];
	char Summary[128];
	int Start;
	int AdjacentCount;
	unsigned char Adjacent[WDT_MAX_ADJACENT];
	bool Capital;
	bool IonStorms;

	bool AllowMCV;
	bool Superweapons;

	// Read for the loadout screen; nothing applies it yet.
	int LoadoutBudget;

	// The territory's commanders (roster names, aiprofile.h) and the style its enemy seats play (wdtcommanders.h).
	char CommanderGDI[32];
	char CommanderNod[32];
	char Style[16];

	char Challenge[40];			// Challenge=<Type>[,<number>] (wdtchallenge.h); empty for none.
};

static WDTRuleRecord WDTRules[MAX_WDT_TERRITORIES];
static int WDTRulesMap = -1;
static int WDTRulesCount = 0;
static int WDTFrontSize = 4;
static bool WDTLockMap = true;

// While a WDTRuleFileBatch lives, WDT_Load_Rule_File parses WDTRULES.INI once and every theatre read in the
// batch takes its rules from that parse (the tour screen reads all theatres twice as it opens).
struct WDTRuleFileBatch
{
	WDTRuleFileBatch(void);
	~WDTRuleFileBatch(void);
	INIClass Ini;
	int Read;			// 0 not yet, 1 parsed, -1 the file is missing
	bool Owner;			// false for a batch inside another, which leaves the outer one's parse in place
};
static WDTRuleFileBatch * WDTRuleBatch = NULL;

WDTRuleFileBatch::WDTRuleFileBatch(void) : Read(0), Owner(WDTRuleBatch == NULL)
{
	if (Owner) WDTRuleBatch = this;
}

WDTRuleFileBatch::~WDTRuleFileBatch(void)
{
	if (Owner) WDTRuleBatch = NULL;
}


static int WDT_Rule_Int(INIClass const & ini, char const * territory, char const * profile, char const * key, int defvalue)
{
	if (ini.Is_Present(territory, key)) {
		return(ini.Get_Int(territory, key, defvalue));
	}
	if (profile[0] != '\0' && ini.Is_Present(profile, key)) {
		return(ini.Get_Int(profile, key, defvalue));
	}
	return(defvalue);
}


static bool WDT_Rule_Bool(INIClass const & ini, char const * territory, char const * profile, char const * key, bool defvalue)
{
	if (ini.Is_Present(territory, key)) {
		return(ini.Get_Bool(territory, key, defvalue));
	}
	if (profile[0] != '\0' && ini.Is_Present(profile, key)) {
		return(ini.Get_Bool(profile, key, defvalue));
	}
	return(defvalue);
}


static void WDT_Rule_String(INIClass const & ini, char const * territory, char const * profile, char const * key, char const * defvalue, char * buffer, int size)
{
	if (ini.Is_Present(territory, key)) {
		ini.Get_String(territory, key, defvalue, buffer, size);
	} else if (profile[0] != '\0' && ini.Is_Present(profile, key)) {
		ini.Get_String(profile, key, defvalue, buffer, size);
	} else {
		strncpy(buffer, defvalue, size - 1);
		buffer[size - 1] = '\0';
	}
}


static unsigned char WDT_Clamp_Percent(int value)
{
	return((unsigned char)(value < 0 ? 0 : (value > 100 ? 100 : value)));
}


/// <summary>
/// Reads one continent's territories from the tour rule file.
/// Each territory names a profile; a key in the territory's own section overrides the
/// profile's. The battle settings go into the territory records, and the start side,
/// neighbours and loadout keys into the rule table.
/// </summary>
/// <param name="map_id">The continent, as numbered under [Maps] in the rule file.</param>
/// <param name="state">The cycle whose territory records are to be filled in.</param>
/// <returns>bool; Were the rules of every territory read from the file?</returns>
static bool WDT_Load_Rule_File(int map_id, WDTState * state)
{
	WDTRulesMap = -1;
	WDTRulesCount = 0;
	memset(WDTRules, 0, sizeof(WDTRules));

	if (state == NULL) {
		return(false);
	}
	int count = state->Territories.Count();
	if (count <= 0 || count > MAX_WDT_TERRITORIES) {
		return(false);
	}

	INIClass local;
	INIClass * source = &local;
	if (WDTRuleBatch != NULL) {
		if (WDTRuleBatch->Read == 0) {
			CCFileClass file("WDTRULES.INI");
			WDTRuleBatch->Read = file.Is_Available() ? 1 : -1;
			if (WDTRuleBatch->Read == 1) {
				WDTRuleBatch->Ini.Load(file);
				file.Close();
			}
		}
		if (WDTRuleBatch->Read != 1) {
			return(false);
		}
		source = &WDTRuleBatch->Ini;
	} else {
		CCFileClass file("WDTRULES.INI");
		if (!file.Is_Available()) {
			return(false);
		}
		local.Load(file);
		file.Close();
	}
	INIClass & ini = *source;

	char entry[16];
	char region[64];
	sprintf(entry, "%d", map_id);
	if (ini.Get_String("Maps", entry, "", region, sizeof(region)) <= 0) {
		return(false);
	}

	WDTFrontSize = ini.Get_Int("Tour", "FrontSize", 4);
	if (WDTFrontSize < 1) {
		WDTFrontSize = 1;
	}
	WDTLockMap = ini.Get_Bool("Tour", "LockMap", true);

	for (int i = 0; i < count; i++) {
		char section[80];
		sprintf(section, "%s%02d", region, i);
		if (!ini.Is_Present(section)) {
			DebugString("WDT: rule file has no [%s], using the compiled rules\n", section);
			memset(WDTRules, 0, sizeof(WDTRules));
			return(false);
		}
	}

	for (int i = 0; i < count; i++) {
		WDTTerritory * territory = state->Territories[i];
		WDTRuleRecord & rule = WDTRules[i];
		char section[80];
		char buffer[128];
		sprintf(section, "%s%02d", region, i);

		ini.Get_String(section, "Name", "", rule.Name, sizeof(rule.Name));
		ini.Get_String(section, "Profile", "", rule.Profile, sizeof(rule.Profile));
		char const * profile = rule.Profile;
		if (profile[0] != '\0' && !ini.Is_Present(profile)) {
			DebugString("WDT: [%s] names unknown profile %s\n", section, profile);
			rule.Profile[0] = '\0';
		}
		ini.Get_String(profile, "Name", profile, rule.ProfileName, sizeof(rule.ProfileName));
		ini.Get_String(profile, "Summary", "", rule.Summary, sizeof(rule.Summary));

		territory->Index = i;
		territory->Seed = (unsigned short)WDT_Rule_Int(ini, section, profile, "Seed", 0);
		territory->UnitCount = (unsigned char)std::clamp(WDT_Rule_Int(ini, section, profile, "UnitCount", 6), 0, 10);
		territory->TechLevel = (unsigned char)std::clamp(WDT_Rule_Int(ini, section, profile, "TechLevel", 10), 1, 10);
		territory->StartingCredits = (unsigned short)std::clamp(WDT_Rule_Int(ini, section, profile, "Credits", 10000), 0, 65000);
		territory->NumPlayers = (WDT_Rule_Int(ini, section, profile, "Players", 2) >= 4) ? 4 : 2;
		territory->Width = (unsigned char)std::clamp(WDT_Rule_Int(ini, section, profile, "Width", 1), 0, 3);
		territory->Height = (unsigned char)std::clamp(WDT_Rule_Int(ini, section, profile, "Height", 1), 0, 3);
		territory->Veinholes = (unsigned char)std::clamp(WDT_Rule_Int(ini, section, profile, "Veinholes", 0), 0, 5);

		WDT_Rule_String(ini, section, profile, "Biome", "Temperate", buffer, sizeof(buffer));
		territory->Biome = WDT_WIRE_TEMPERATE;
		if (stricmp(buffer, "Tundra") == 0) territory->Biome = WDT_WIRE_TUNDRA;
		if (stricmp(buffer, "Desert") == 0) territory->Biome = WDT_WIRE_DESERT;
		if (stricmp(buffer, "Taiga") == 0) territory->Biome = WDT_WIRE_TAIGA;
		if (stricmp(buffer, "Mutated") == 0) territory->Biome = Addon_Enabled(ADDON_FIRESTORM) ? WDT_WIRE_MUTATED : WDT_WIRE_TEMPERATE;
		if (stricmp(buffer, "PacificNW") == 0) territory->Biome = Biome_Is_Offered(BIOME_PACIFICNW) ? WDT_WIRE_PACIFICNW : WDT_WIRE_TEMPERATE;
		if (stricmp(buffer, "Tokyo") == 0) territory->Biome = Biome_Is_Offered(BIOME_TOKYO) ? WDT_WIRE_TOKYO : WDT_WIRE_TEMPERATE;

		WDT_Rule_String(ini, section, profile, "Time", "Afternoon", buffer, sizeof(buffer));
		territory->Time = WDT_WIRE_AFTERNOON;
		if (stricmp(buffer, "Dusk") == 0) territory->Time = WDT_WIRE_DUSK;
		if (stricmp(buffer, "Morning") == 0) territory->Time = WDT_WIRE_MORNING;
		if (stricmp(buffer, "Night") == 0) territory->Time = WDT_WIRE_NIGHT;

		territory->CliffsDefault = WDT_Clamp_Percent(WDT_Rule_Int(ini, section, profile, "Cliffs", 35));
		territory->AccessibilityDefault = WDT_Clamp_Percent(WDT_Rule_Int(ini, section, profile, "Accessibility", 50));
		territory->HillsDefault = WDT_Clamp_Percent(WDT_Rule_Int(ini, section, profile, "Hills", 40));
		territory->WaterDefault = WDT_Clamp_Percent(WDT_Rule_Int(ini, section, profile, "Water", 40));
		territory->TiberiumAmountDefault = WDT_Clamp_Percent(WDT_Rule_Int(ini, section, profile, "Tiberium", 50));
		territory->TiberiumFieldsDefault = WDT_Clamp_Percent(WDT_Rule_Int(ini, section, profile, "TiberiumFields", 45));
		territory->VegetationDefault = WDT_Clamp_Percent(WDT_Rule_Int(ini, section, profile, "Vegetation", 45));
		territory->CitiesDefault = WDT_Clamp_Percent(WDT_Rule_Int(ini, section, profile, "Cities", 30));
		if (territory->TiberiumAmountDefault < 1) {
			territory->TiberiumAmountDefault = 1;
		}

		territory->Booleans = 0;
		territory->TimeTransitions = false;
		territory->AlliesAllowed = false;
		territory->HarvTruce = WDT_Rule_Bool(ini, section, profile, "HarvesterTruce", false);
		territory->BridgeDestruction = WDT_Rule_Bool(ini, section, profile, "BridgeDestruction", true);
		territory->CrapEngineer = WDT_Rule_Bool(ini, section, profile, "MultiEngineer", false);
		territory->TiberiumCreatures = WDT_Rule_Bool(ini, section, profile, "TiberiumCreatures", false);
		territory->Bases = WDT_Rule_Bool(ini, section, profile, "Bases", true);
		territory->MCVRedeploy = WDT_Rule_Bool(ini, section, profile, "MCVRedeploy", true);
		territory->FogOfWar = WDT_Rule_Bool(ini, section, profile, "FogOfWar", false);
		territory->Goodies = WDT_Rule_Bool(ini, section, profile, "Crates", false);
		territory->BlueTiberium = WDT_Rule_Bool(ini, section, profile, "BlueTiberium", false);
		territory->ShortGame = WDT_Rule_Bool(ini, section, profile, "ShortGame", true);

		// A set map: nothing about the battlefield or its rules is the player's to change,
		// and the generator's limits are closed around the territory's own amounts.
		if (WDTLockMap) {
			territory->UserModBooleans = 0;
			territory->CliffsMin = territory->CliffsMax = territory->CliffsDefault;
			territory->AccessibilityMin = territory->AccessibilityMax = territory->AccessibilityDefault;
			territory->HillsMin = territory->HillsMax = territory->HillsDefault;
			territory->WaterMin = territory->WaterMax = territory->WaterDefault;
			territory->TiberiumAmountMin = territory->TiberiumAmountMax = territory->TiberiumAmountDefault;
			territory->TiberiumFieldsMin = territory->TiberiumFieldsMax = territory->TiberiumFieldsDefault;
			territory->VegetationMin = territory->VegetationMax = territory->VegetationDefault;
			territory->CitiesMin = territory->CitiesMax = territory->CitiesDefault;
		}

		WDT_Rule_String(ini, section, profile, "IonStorms", "None", buffer, sizeof(buffer));
		rule.IonStorms = !(stricmp(buffer, "None") == 0 || stricmp(buffer, "no") == 0 || buffer[0] == '\0');
		rule.Capital = ini.Get_Bool(section, "Capital", false);
		rule.AllowMCV = WDT_Rule_Bool(ini, section, profile, "AllowMCV", true);
		rule.Superweapons = WDT_Rule_Bool(ini, section, profile, "Superweapons", false);
		rule.LoadoutBudget = WDT_Rule_Int(ini, section, profile, "LoadoutBudget", 0);
		WDT_Rule_String(ini, section, profile, "CommanderGDI", "", rule.CommanderGDI, sizeof(rule.CommanderGDI));
		WDT_Rule_String(ini, section, profile, "CommanderNod", "", rule.CommanderNod, sizeof(rule.CommanderNod));
		WDT_Rule_String(ini, section, profile, "Style", "", rule.Style, sizeof(rule.Style));
		WDT_Rule_String(ini, section, profile, "Challenge", "", rule.Challenge, sizeof(rule.Challenge));

		ini.Get_String(section, "Start", "", buffer, sizeof(buffer));
		rule.Start = WDTState::UNASSIGNED;
		if (stricmp(buffer, "GDI") == 0) rule.Start = WDTState::GDI;
		if (stricmp(buffer, "Nod") == 0) rule.Start = WDTState::NOD;
		if (stricmp(buffer, "Contested") == 0) rule.Start = WDTState::CONTESTED;

		ini.Get_String(section, "Adjacent", "", buffer, sizeof(buffer));
		for (char const * cursor = buffer; *cursor != '\0' && rule.AdjacentCount < WDT_MAX_ADJACENT; ) {
			while (*cursor == ' ' || *cursor == ',') {
				cursor++;
			}
			if (*cursor == '\0') {
				break;
			}
			int other = atoi(cursor);
			if (other >= 0 && other < count && other != i) {
				rule.Adjacent[rule.AdjacentCount++] = (unsigned char)other;
			}
			while (*cursor != '\0' && *cursor != ',') {
				cursor++;
			}
		}

		rule.Valid = true;
	}

	WDTRulesMap = map_id;
	WDTRulesCount = count;
	DebugString("WDT: rules for %s read from WDTRULES.INI (%d territories, front of %d)\n", region, count, WDTFrontSize);
	return(true);
}


/// <summary>
/// Is this territory of the current cycle fought under ion storms?
/// </summary>
bool WDT_Territory_Uses_Ion_Storms(int index)
{
	return(index >= 0 && index < WDTRulesCount && WDTRules[index].Valid && WDTRules[index].IonStorms);
}


/// <summary>
/// Fetches the name of the rule profile a territory of the current cycle is fought under.
/// </summary>
/// <returns>The profile's display name, or an empty string when the rule file is not in use.</returns>
char const * WDT_Territory_Profile_Name(int index)
{
	if (index >= 0 && index < WDTRulesCount && WDTRules[index].Valid) {
		return(WDTRules[index].ProfileName);
	}
	return("");
}


/// <summary>
/// Fetches the rules a territory of the current cycle is fought under.
/// </summary>
/// <returns>The territory's rules; without the rule file, MCVs and superweapons are allowed and
/// the strings are empty.</returns>
// A territory's challenge as its rules give it, or none when Challenge= is missing, does not read, or asks
// for what the territory's battle cannot fairly test (wdtchallenge.h).
static WDTChallengeType WDT_Rule_Challenge(WDTRuleRecord const * rule, WDTTerritory const * territory)
{
	if (rule == NULL || !rule->Valid) {
		return(WDTChallengeType());
	}
	WDTChallengeType const challenge = WDT_Parse_Challenge(rule->Challenge);
	bool const bases = territory == NULL || territory->Bases;
	int const tech = territory != NULL ? territory->TechLevel : 10;
	return(WDT_Challenge_Fits(challenge, bases, WDT_Challenge_Aircraft_At(tech)) ? challenge : WDTChallengeType());
}


WDTTerritoryRulesView WDT_Territory_Rules(int index)
{
	static_assert(WDT_RULES_VIEW_MAX_ADJACENT == WDT_MAX_ADJACENT, "adjacency limits must agree");

	WDTTerritoryRulesView view = {};
	view.ProfileName = "";
	view.Summary = "";
	view.AllowMCV = true;
	view.Superweapons = true;
	view.LockMap = WDTLockMap;
	if (index >= 0 && index < WDTRulesCount && WDTRules[index].Valid) {
		WDTRuleRecord const & rule = WDTRules[index];
		view.FromRuleFile = true;
		view.ProfileName = rule.ProfileName;
		view.Summary = rule.Summary;
		view.AllowMCV = rule.AllowMCV;
		view.Superweapons = rule.Superweapons;
		view.IonStorms = rule.IonStorms;
		view.Capital = rule.Capital;
		view.LoadoutBudget = rule.LoadoutBudget;
		view.AdjacentCount = rule.AdjacentCount;
		memcpy(view.Adjacent, rule.Adjacent, sizeof(view.Adjacent));
	}
	return(view);
}


static char const * const WDTNorthAmericaNames[30] = {
	"North Pacific", "Northern Rockies", "Dakotas", "Black Hills", "Lake Superior",
	"Lawrence", "Northern Gulf", "New England", "Sierra Nevada", "Salt Lake",
	"Great Divide", "Great Plains", "Western Gateway", "Great Lakes", "Appalachians",
	"Southern Cal", "Southern Desert", "White Sands", "Dodge", "Ozarks",
	"Ohio River", "Roanoke", "Gila Desert", "Panhandle", "Texas Gulf",
	"Gulf Coast", "Savannah", "Baja", "Sierra Madre", "Southern Gulf"
};

static char const * const WDTEuropeNames[30] = {
	"Eire", "Britannia", "Norway", "Sweden", "Finland",
	"Bay of Biscay", "La Seine", "Germany", "Poland", "Baltic",
	"Belarus", "Ukraine", "North Atlantic", "Ebro", "Gulf of Lions",
	"Alps", "Liguria", "Adriatic Coast", "Danube Delta", "Black Sea",
	"Sierra Morena", "Sardinia", "Tyrrhenia", "Aegean Coast", "Dardanelles",
	"Mesopotamia", "Gibraltar", "South Med", "Sahara", "Tunisia"
};

// The Red Alert 2 tour's East Asia theatre, in its own order.
static char const * const WDTEastAsiaNames[30] = {
	"Xinjiang", "Gansu", "Nei Mongol", "Heilongjiang", "Jilin",
	"Liaoning", "Republic of Korea", "Japan", "Japan Islands", "Eastern Tibet",
	"Xizang", "Qinghai", "Yunnan", "Sichuan", "Shaanxi",
	"Shanxi", "Hebei", "Henan", "Shandong", "Jiangsu",
	"Nanjing", "Hubei", "Hunan", "Guangxi", "Guangdong",
	"Taiwan", "South China Sea", "Hainan", "Philippines", "Guizhou"
};


static void WDT_Set_Player_Name(void)
{
	char const * handle = Session.Handle;
	if (handle[0] == '\0' || strchr(handle, '[') != NULL || strchr(handle, ']') != NULL) {
		handle = "Player";
	}
	strncpy(g_NickName, handle, sizeof(g_NickName) - 1);
	g_NickName[sizeof(g_NickName) - 1] = '\0';
}


/// <summary>
/// The name of a territory of a theatre. The first three theatres' names are compiled in; a later
/// theatre's come from WDTRULES.INI (Name=) while that theatre's rules are loaded, and are otherwise
/// the theatre's name and the index ("Arctic 07").
/// </summary>
static char const * WDT_Local_Territory_Name(int map_id, int index)
{
	if (index < 0) {
		return("Territory");
	}
	int const part = WDT_Map_Part(map_id);
	if (part < WDT_TOUR_COMPILED_THEATRES) {
		char const * const * const names[WDT_TOUR_COMPILED_THEATRES] = {WDTNorthAmericaNames, WDTEuropeNames, WDTEastAsiaNames};
		return(names[part][index % WDT_TOUR_SLICE]);
	}
	index %= WDT_TOUR_SLICE;
	if (WDTRulesMap == map_id && index < WDTRulesCount && WDTRules[index].Valid && WDTRules[index].Name[0] != '\0') {
		return(WDTRules[index].Name);
	}
	static std::vector<std::string> const fallback = [] {
		std::vector<std::string> names;
		for (int slot = 0; slot < WDT_TOUR_SLOTS; slot++) names.push_back(WDT_Fallback_Territory_Name(slot));
		return(names);
	}();
	return(fallback[(size_t)(part * WDT_TOUR_SLICE + index)].c_str());
}


static char const * WDT_Local_Map_Name(int map_id)
{
	return(WDT_Theatre(WDT_Map_Part(map_id)).Name);
}


static void WDT_Apply_Territory_Rules(WDTTerritory * territory, int map_id, int index)
{
	char const * name = WDT_Local_Territory_Name(map_id, index);
	territory->Index = index;
	territory->UnitCount = (unsigned char)(4 + (index % 7));
	territory->TechLevel = (unsigned char)(6 + (index % 5));
	territory->StartingCredits = (unsigned short)(5000 + (index % 5) * 2500);
	territory->NumPlayers = ((index % 5) == 4) ? 4 : 2;
	territory->Width = (unsigned char)(1 + (index % 3));
	territory->Height = (unsigned char)(1 + ((index / 2) % 3));
	territory->Time = (unsigned char)(index % 4);
	territory->Veinholes = (unsigned char)(index % 3);
	territory->Biome = WDT_WIRE_TEMPERATE;
	territory->WaterDefault = 40;
	territory->HillsDefault = 40;
	territory->CliffsDefault = 35;
	territory->VegetationDefault = 45;
	territory->CitiesDefault = 30;
	territory->TiberiumAmountDefault = 50;
	territory->TiberiumFieldsDefault = 45;

	if (strstr(name, "Desert") || strstr(name, "Sahara") || strstr(name, "Gila") ||
		strstr(name, "Baja") || strstr(name, "White Sands") || strstr(name, "Cal")) {
		territory->Biome = WDT_WIRE_DESERT;
		territory->WaterDefault = 15;
		territory->VegetationDefault = 15;
		territory->HillsDefault = 45;
	} else if (strstr(name, "Norway") || strstr(name, "Sweden") || strstr(name, "Finland") ||
		strstr(name, "Dakotas") || strstr(name, "Rockies")) {
		territory->Biome = WDT_WIRE_TUNDRA;
		territory->WaterDefault = 35;
		territory->HillsDefault = 60;
		territory->VegetationDefault = 25;
	} else if (strstr(name, "Alps") || strstr(name, "Hills") || strstr(name, "Divide") ||
		strstr(name, "Sierra") || strstr(name, "Appalach")) {
		territory->Biome = WDT_WIRE_TAIGA;
		territory->HillsDefault = 75;
		territory->CliffsDefault = 70;
		territory->AccessibilityDefault = 30;
	}

	if (strstr(name, "Gulf") || strstr(name, "Pacific") || strstr(name, "Atlantic") ||
		strstr(name, "Baltic") || strstr(name, "Med") || strstr(name, "Coast") ||
		strstr(name, "Lake") || strstr(name, "Sea") || strstr(name, "Biscay")) {
		territory->WaterDefault = 80;
	}

	if (Addon_Enabled(ADDON_FIRESTORM) && (index % 11) == 10) {
		territory->Biome = WDT_WIRE_MUTATED;
	}
}


static void WDT_Seed_Front_Line(unsigned char * owners, int count)
{
	// The rule file names each territory's start side. It is used only when it places
	// every territory and leaves something to fight over.
	if (WDTRulesCount == count) {
		bool complete = true;
		bool contested = false;
		for (int i = 0; i < count; i++) {
			if (WDTRules[i].Start == WDTState::UNASSIGNED) {
				complete = false;
			}
			if (WDTRules[i].Start == WDTState::CONTESTED) {
				contested = true;
			}
		}
		if (complete && contested) {
			for (int i = 0; i < count; i++) {
				owners[i] = (unsigned char)WDTRules[i].Start;
			}
			return;
		}
	}

	int first_contested = (count * 2) / 5;
	int first_nod = (count * 3) / 5;
	if (first_nod <= first_contested) {
		first_nod = first_contested + 1;
	}
	for (int i = 0; i < count; i++) {
		if (i < first_contested) {
			owners[i] = WDTState::GDI;
		} else if (i < first_nod) {
			owners[i] = WDTState::CONTESTED;
		} else {
			owners[i] = WDTState::NOD;
		}
	}
}


static void WDT_Advance_Front(unsigned char * owners, int count, int captured, int winner)
{
	if (owners == NULL || captured < 0 || captured >= count) {
		return;
	}
	owners[captured] = (unsigned char)winner;
	int loser = (winner == WDTState::GDI) ? WDTState::NOD : WDTState::GDI;

	// With the rule file's graph the front moves to the loser's ground next to what was
	// just taken, and holds no more than the front size at once.
	if (WDTRulesCount == count) {
		int contested = 0;
		for (int i = 0; i < count; i++) {
			if (owners[i] == WDTState::CONTESTED) {
				contested++;
			}
		}

		WDTRuleRecord const & rule = WDTRules[captured];
		for (int i = 0; i < rule.AdjacentCount && contested < WDTFrontSize; i++) {
			int other = rule.Adjacent[i];
			if (owners[other] == loser) {
				owners[other] = WDTState::CONTESTED;
				contested++;
			}
		}

		// The front closed while the loser still holds ground: reopen it wherever the two
		// sides touch, so the war ends only when one side holds nothing.
		if (contested == 0) {
			for (int i = 0; i < count && contested < WDTFrontSize; i++) {
				if (owners[i] != loser) {
					continue;
				}
				for (int j = 0; j < WDTRules[i].AdjacentCount; j++) {
					if (owners[WDTRules[i].Adjacent[j]] == winner) {
						owners[i] = WDTState::CONTESTED;
						contested++;
						break;
					}
				}
			}
		}
		return;
	}

	if (captured > 0 && owners[captured - 1] == loser) {
		owners[captured - 1] = WDTState::CONTESTED;
	}
	if (captured + 1 < count && owners[captured + 1] == loser) {
		owners[captured + 1] = WDTState::CONTESTED;
	}
}


static unsigned char * WDT_Current_Owners(WDTState * state)
{
	if (state == NULL || state->OwnerHistory == NULL || state->NumTicks < 1) {
		return(NULL);
	}
	return(state->OwnerHistory[state->NumTicks - 1]);
}


static int WDT_Count_Contested(WDTState * state)
{
	unsigned char * owners = WDT_Current_Owners(state);
	if (owners == NULL) {
		return(0);
	}
	int count = 0;
	for (int i = 0; i < (int)state->NumTerritories; i++) {
		if (owners[i] == WDTState::CONTESTED) {
			count++;
		}
	}
	return(count);
}


static int WDT_Count_Map_Territories(INIClass const & ini, char const * region)
{
	char entry[32];
	char buffer[64];
	int count = 0;
	for (int i = 0; i < MAX_WDT_TERRITORIES; i++) {
		sprintf(entry, "Territory%02d", i);
		if (ini.Get_String(region, entry, "", buffer, sizeof(buffer)) <= 0) {
			break;
		}
		count++;
	}
	return(count);
}


// WDTMAP.INI numbers continents from 0; a 1-based scan misses North America.
static int WDT_List_Maps(INIClass const & ini, int * map_ids, char names[][64], int * counts, int max_maps)
{
	int maps = 0;
	int entries = ini.Entry_Count("MAPS");
	for (int i = 0; i < entries && maps < max_maps; i++) {
		char const * entry = ini.Get_Entry("MAPS", i);
		if (entry == NULL || entry[0] == '\0') {
			continue;
		}

		char section[64];
		if (ini.Get_String("MAPS", entry, "", section, sizeof(section)) <= 0) {
			continue;
		}

		map_ids[maps] = atoi(entry);
		if (counts != NULL) {
			counts[maps] = WDT_Count_Map_Territories(ini, section);
		}

		if (ini.Get_String(section, "RegionName", "", names[maps], sizeof(names[maps])) <= 0) {
			strncpy(names[maps], section, sizeof(names[maps]) - 1);
			names[maps][sizeof(names[maps]) - 1] = '\0';
		}
		maps++;
	}
	return(maps);
}


static void WDT_Refresh_Campaign(void)
{
	if (*g_WDTNewState == NULL) {
		return;
	}
	g_WDTNewCampaign = new Campaign(g_NickName, *g_WDTNewState);
}


// The tour record keeps one owners list over every theatre, 30 territories each in the order of
// WDT_THEATRES. A theatre not yet fought on holds WDT_TOUR_UNVISITED; a record from before a
// theatre was added ends before it (60 values before East Asia, 90 before the world tour).
#define WDT_TOUR_UNVISITED 255

static_assert(WDT_TOUR_LOG_SIZE > HoloTour::LOG_TEXT_MAX, "[Tour] Log= must hold the longest battle log");

static char const * const WDT_Tour_Section = "Tour";


static WDTTourSetupType WDT_Read_Tour_Setup(INIClass const & ini)
{
	return(WDT_Stored_Tour_Setup(ini.Get_Int(WDT_Tour_Section, "CycleID", 0), ini.Get_Int(WDT_Tour_Section, "Side", 0),
		ini.Get_Int(WDT_Tour_Section, "Difficulty", DIFF_NORMAL)));
}


static int WDT_Parse_Owners(char const * text, unsigned char * owners, int max_count);


static int WDT_Continent_Index(int map_id)
{
	return(WDT_Map_Part(map_id));
}


// Fills all[WDT_TOUR_SLOTS] from the record's list; slots it does not cover stay as passed in.
static void WDT_Read_Tour_Owners(INIClass const & ini, unsigned char * all)
{
	std::string const text = ini.Get_String(WDT_Tour_Section, "Owners");
	if (!text.empty()) {
		WDT_Parse_Owners(text.c_str(), all, WDT_TOUR_SLOTS);
	}
}


static void WDT_Write_Tour_Owners(INIClass & ini, unsigned char const * all)
{
	ini.Put_String(WDT_Tour_Section, "Owners", WDT_Format_Owner_List(all, WDT_TOUR_SLOTS).c_str());
}


// Copies one continent's owners out of the record and returns how many territories it holds,
// 0 when that continent has not been fought on.
static int WDT_Tour_Slice(INIClass const & ini, int map_id, unsigned char * out)
{
	unsigned char all[WDT_TOUR_SLOTS];
	memset(all, WDT_TOUR_UNVISITED, sizeof(all));
	WDT_Read_Tour_Owners(ini, all);

	int base = WDT_Continent_Index(map_id) * WDT_TOUR_SLICE;
	int count = 0;
	while (count < WDT_TOUR_SLICE && all[base + count] != WDT_TOUR_UNVISITED) {
		out[count] = all[base + count];
		count++;
	}
	return(count);
}


// On success `source` is the legacy file as it was found, which is in the player's own directory when there is one.
static bool WDT_Import_Legacy_Tour(INIClass & ini, char const * handle, std::string & source)
{
	CDFileClass file("WDTHist.ini");
	if (!file.Is_Available()) {
		return(false);
	}
	source = file.File_Name();
	INIClass legacy;
	legacy.Load(file);
	file.Close();

	// The legacy file once held a malformed [[NONAME] section; only the named sections are read.
	char const * names[2] = {handle, "Player"};
	for (int n = 0; n < 2; n++) {
		char const * name = names[n];
		if (name == NULL || name[0] == '\0' || strchr(name, '[') != NULL || strchr(name, ']') != NULL) {
			continue;
		}
		char text[512];
		if (legacy.Get_String(name, "Owners", "", text, sizeof(text)) <= 0) {
			continue;
		}
		unsigned char owners[WDT_TOUR_SLICE];
		int count = WDT_Parse_Owners(text, owners, WDT_TOUR_SLICE);
		int cycle_id = legacy.Get_Int(name, "CampaignID", 0);
		if (count < 2 || cycle_id <= 0) {
			continue;
		}

		int map_id = legacy.Get_Int(name, "MapID", 0);
		unsigned char all[WDT_TOUR_SLOTS];
		memset(all, WDT_TOUR_UNVISITED, sizeof(all));
		memcpy(all + WDT_Continent_Index(map_id) * WDT_TOUR_SLICE, owners, count);

		ini.Put_Int(WDT_Tour_Section, "Version", 1, 0);
		ini.Put_Int(WDT_Tour_Section, "Side", legacy.Get_Int(name, "PlayerFaction", 0), 0);
		ini.Put_Int(WDT_Tour_Section, "CycleID", cycle_id, 0);
		ini.Put_Int(WDT_Tour_Section, "Previous", legacy.Get_Int(name, "Previous", 0), 0);
		ini.Put_Int(WDT_Tour_Section, "Continent", map_id, 0);
		WDT_Write_Tour_Owners(ini, all);
		return(true);
	}
	return(false);
}


/// <summary>
/// Loads the active profile's tour record. Only the default profile imports the shared
/// WDTHist.ini, so a new profile never inherits a different player's faction or progress.
/// </summary>
/// <param name="ini">Receives the record.</param>
/// <param name="handle">The player name the legacy file recorded the tour under.</param>
/// <returns>bool; Does a record exist?</returns>
bool WDT_Load_Tour_Record(INIClass & ini, char const * handle)
{
	if (Profiles.Load_WDT(ini)) {
		return(true);
	}
	if (stricmp(Profiles.Name().c_str(), ProfileClass::Default_Name()) != 0) return(false);
	std::string legacy;
	if (!WDT_Import_Legacy_Tour(ini, handle, legacy)) {
		return(false);
	}
	if (Profiles.Save_WDT(ini)) {
		rename(legacy.c_str(), (legacy + ".imported").c_str());
	}
	return(true);
}


bool WDT_Save_Tour_Record(INIClass const & ini)
{
	return(Profiles.Save_WDT(ini));
}


// The battle the last result was for, written to the tour's log ([Tour] Log=) by the next save;
// presentation data only (the holotable's lean and dispatch), never read by the game.
static bool WDTPendingLogValid = false;
static HoloTour::LogEntryType WDTPendingLog;
static int WDTPendingChallenge = -1;	// The slot whose challenge the recorded battle met ([Tour] Challenges=), or -1.


static void WDT_Save_Local_Progress(void)
{
	WDTState * state = *g_WDTNewState;
	Campaign * campaign = *g_WDTNewCampaign;
	if (state == NULL || campaign == NULL) {
		return;
	}

	campaign->CycleID = campaign->Properties.Get_Cycle_ID();
	campaign->PreviousTick = campaign->Properties.Get_Current_Tick();

	INIClass ini;
	WDT_Load_Tour_Record(ini, campaign->Name);

	// A new cycle id starts the whole tour over, so the other continent's old progress goes.
	unsigned char all[WDT_TOUR_SLOTS];
	memset(all, WDT_TOUR_UNVISITED, sizeof(all));
	bool const same_cycle = ini.Get_Int(WDT_Tour_Section, "CycleID", 0) == campaign->CycleID;
	if (same_cycle) {
		WDT_Read_Tour_Owners(ini, all);
	}
	char logtext[WDT_TOUR_LOG_SIZE] = "";
	if (same_cycle) {
		ini.Get_String(WDT_Tour_Section, "Log", "", logtext, sizeof(logtext));
	}
	std::vector<HoloTour::LogEntryType> log = HoloTour::Decode_Log(logtext);
	if (WDTPendingLogValid) {
		log = HoloTour::Push_Log(log, WDTPendingLog);
		WDTPendingLogValid = false;
	}
	std::vector<int> met;
	if (same_cycle) {
		met = WDT_Parse_Challenge_List(ini.Get_String(WDT_Tour_Section, "Challenges").c_str(), WDT_TOUR_SLOTS);
	}
	if (WDTPendingChallenge >= 0 && WDTPendingChallenge < WDT_TOUR_SLOTS) {
		met = WDT_Challenge_List_Add(met, WDTPendingChallenge);
	}
	WDTPendingChallenge = -1;

	unsigned char * owners = WDT_Current_Owners(state);
	if (owners != NULL) {
		int base = WDT_Continent_Index(state->MapID) * WDT_TOUR_SLICE;
		for (int i = 0; i < WDT_TOUR_SLICE; i++) {
			all[base + i] = (i < (int)state->NumTerritories) ? owners[i] : (unsigned char)WDT_TOUR_UNVISITED;
		}
	}

	ini.Put_Int(WDT_Tour_Section, "Version", 1, 0);
	ini.Put_Int(WDT_Tour_Section, "Side", campaign->PlayerFaction, 0);
	ini.Put_Int(WDT_Tour_Section, "CycleID", campaign->CycleID, 0);
	ini.Put_Int(WDT_Tour_Section, "Previous", campaign->PreviousTick, 0);
	ini.Put_Int(WDT_Tour_Section, "Continent", state->MapID, 0);
	WDT_Write_Tour_Owners(ini, all);
	if (log.empty()) {
		ini.Clear(WDT_Tour_Section, "Log");
	} else {
		ini.Put_String(WDT_Tour_Section, "Log", HoloTour::Encode_Log(log).c_str());
	}
	if (met.empty()) {
		ini.Clear(WDT_Tour_Section, "Challenges");
	} else {
		ini.Put_String(WDT_Tour_Section, "Challenges", WDT_Format_Challenge_List(met).c_str());
	}
	WDT_Save_Tour_Record(ini);
}


static int WDT_Parse_Owners(char const * text, unsigned char * owners, int max_count)
{
	return(WDT_Parse_Owner_List(text, owners, max_count));
}


// Builds one continent's cycle state and leaves that continent's rules loaded. The caller owns the state.
static WDTState * WDT_Make_State(int map_id, int cycle_id, int count, char const * desc, unsigned char const * owners)
{
	if (count <= 0) {
		count = 30;
	}
	if (desc == NULL || desc[0] == '\0') {
		desc = WDT_Local_Map_Name(map_id);
	}
	if (cycle_id <= 0) {
		cycle_id = 1;
	}

	WDT_Set_Player_Name();

	WDTState * state = new WDTState;
	state->MapID = (unsigned char)map_id;
	state->CycleID = cycle_id;
	state->CycleLength = 1;
	state->NumTerritories = count;
	state->NumTicks = 1;
	state->TickTime = 0;
	state->IsPreviousCycle = false;

	int desc_len = (int)strlen(desc) + 1;
	state->ShortDesc = new char[desc_len];
	state->LongDesc = new char[desc_len];
	strcpy(state->ShortDesc, desc);
	strcpy(state->LongDesc, desc);
	state->WebURL = new char[1];
	state->WebURL[0] = '\0';

	for (int i = 0; i < count; i++) {
		WDTTerritory * territory = new WDTTerritory;
		WDT_Apply_Territory_Rules(territory, map_id, i);
		state->Territories.Add(territory);
	}

	// The rule file, when it covers this continent, replaces the compiled rules and gives
	// the front its graph and start sides, so it is read before the front is seeded.
	WDT_Load_Rule_File(map_id, state);

	state->OwnerHistory = new unsigned char *[1];
	state->OwnerHistory[0] = new unsigned char[count];
	if (owners != NULL) {
		memcpy(state->OwnerHistory[0], owners, count);
	} else {
		WDT_Seed_Front_Line(state->OwnerHistory[0], count);
	}
	return(state);
}


static bool WDT_Start_Local_Cycle(int map_id, int cycle_id, int count, char const * desc, unsigned char const * owners)
{
	WDT_Start_New_Campaign(WDT_Make_State(map_id, cycle_id, count, desc, owners));
	return(*g_WDTNewCampaign != NULL);
}


// Set once the tour screen has generated the battlefield, and read once by WDT_Prepare_Skirmish.
static bool g_WDTMapReady = false;
static DiffType g_WDTDifficulty = DIFF_NORMAL;


static bool WDT_Slice_Complete(unsigned char const * slice)
{
	for (int i = 0; i < WDT_TOUR_SLICE; i++) {
		if (slice[i] == WDT_TOUR_UNVISITED) {
			return(false);
		}
	}
	return(true);
}


// The tour battle in play: its slot in the tour record (0 to WDT_TOUR_SLOTS - 1, or -1 when the continent in
// memory has no slot), and the cycle and side it was deployed under.
static int g_WDTBattleSlot = -1;
static int g_WDTBattleCycle = 0;
static int g_WDTBattleSide = 0;


void WDT_Mark_Battle(int index)
{
	WDTState const * state = *g_WDTNewState;
	if (state == NULL || index < 0 || index >= WDT_TOUR_SLICE || (int)state->NumTerritories != WDT_TOUR_SLICE) {
		g_WDTBattleSlot = -1;
		return;
	}
	g_WDTBattleSlot = WDT_Continent_Index(state->MapID) * WDT_TOUR_SLICE + index;
	g_WDTBattleCycle = (int)state->CycleID;
	g_WDTBattleSide = g_WDTChosenSide;
}


char const * WDT_Battle_Name(void)
{
	WDTState const * state = *g_WDTNewState;
	if (!Session.IsWDT || state == NULL || Session.WDTTerritory < 0 || Session.WDTTerritory >= (int)state->NumTerritories) {
		return(NULL);
	}
	return(WDT_Local_Territory_Name(state->MapID, Session.WDTTerritory));
}


WDTChallengeType WDT_Battle_Challenge(int * slot)
{
	WDTState const * state = *g_WDTNewState;
	int const index = Session.WDTTerritory;
	if (slot != NULL) {
		*slot = -1;
	}
	if (!Session.IsWDT || state == NULL || index < 0 || index >= (int)state->NumTerritories || index >= WDTRulesCount) {
		return(WDTChallengeType());
	}
	if (slot != NULL) {
		*slot = g_WDTBattleSlot >= 0 ? g_WDTBattleSlot : WDT_Continent_Index(state->MapID) * WDT_TOUR_SLICE + index;
	}
	WDTTerritory const * territory = index < state->Territories.Count() ? state->Territories[index] : NULL;
	return(WDT_Rule_Challenge(&WDTRules[index], territory));
}


// Puts the tour state of the battle's continent in memory and reports whether the battle still
// counts: the tour record must still be on the battle's cycle and side, and its territory contested.
static bool WDT_Ready_Battle_Front(void)
{
	if (g_WDTBattleSlot < 0) {
		return(WDT_Current_Owners(*g_WDTNewState) != NULL);
	}
	int part = g_WDTBattleSlot / WDT_TOUR_SLICE;
	int local = g_WDTBattleSlot % WDT_TOUR_SLICE;
	if (local != Session.WDTTerritory) {
		return(false);
	}

	WDT_Set_Player_Name();
	INIClass ini;
	if (!WDT_Load_Tour_Record(ini, g_NickName)) {
		return(false);
	}
	WDTTourSetupType const setup = WDT_Read_Tour_Setup(ini);
	if (setup.Side == 0 || setup.CycleID != g_WDTBattleCycle || setup.Side != WDT_Tour_Side(g_WDTBattleSide)) {
		return(false);
	}

	WDTState * state = *g_WDTNewState;
	unsigned char * owners = WDT_Current_Owners(state);
	bool in_memory = owners != NULL && WDT_Continent_Index(state->MapID) == part
		&& (int)state->CycleID == g_WDTBattleCycle && (int)state->NumTerritories == WDT_TOUR_SLICE;
	if (!in_memory) {
		unsigned char stored[WDT_TOUR_SLICE];
		if (WDT_Tour_Slice(ini, WDT_Part_Map(part), stored) != WDT_TOUR_SLICE) {
			return(false);
		}
		if (!WDT_Start_Local_Cycle(WDT_Part_Map(part), g_WDTBattleCycle, WDT_TOUR_SLICE, NULL, stored)) {
			return(false);
		}
		owners = WDT_Current_Owners(*g_WDTNewState);
	}
	g_WDTChosenSide = setup.Side;
	g_WDTDifficulty = (DiffType)setup.Difficulty;
	return(owners != NULL && owners[local] == WDTState::CONTESTED);
}


void WDT_Serialize_Battle(SaveStreamClass & stream)
{
	stream.Serialize(Session.IsWDT);
	stream.Serialize(Session.WDTTerritory);
	stream.Serialize(g_WDTBattleSlot);
	stream.Serialize(g_WDTBattleCycle);
	stream.Serialize(g_WDTBattleSide);
	if (stream.Is_Loading()) {
		if (!Session.IsWDT) {
			g_WDTBattleSlot = -1;
		} else if (!WDT_Ready_Battle_Front()) {
			DebugString("WDT: the loaded battle no longer counts for the tour\n");
		}
	}
}


void WDT_Forget_Battle(void)
{
	Session.IsWDT = false;
	g_WDTBattleSlot = -1;
}


void WDT_Active_Battle_Meta(int & territory, int & cycle, int & side)
{
	territory = Session.WDTTerritory;
	cycle = g_WDTBattleCycle;
	side = g_WDTBattleSide;
}


// Each side's commander roster as a battle seats it (aiprofilectl.cpp); empty with [AI] AICommanderNames=no, whose
// seats are generic.
static void WDT_Commander_Rosters(std::vector<std::string> (&rosters)[AIProfile::SIDES])
{
	AIProfile::Dossier dossier;
	AIProfileControl::Init_Roster_Only(dossier);
	for (int side = 0; side < AIProfile::SIDES; side++) {
		rosters[side].clear();
		if (Rule == NULL || !Rule->Profile.CommanderNames) {
			continue;
		}
		int const count = std::clamp(dossier.CommanderCount[side], 0, AIProfile::MAX_COMMANDERS_PER_SIDE);
		for (int i = 0; i < count; i++) {
			rosters[side].push_back(dossier.Commanders[side][i].Name);
		}
	}
}


// The computer seats of a battle on tour territory `slot` under `rule` (NULL: no rule file) for a player on
// `player_side` (AIProfile::SIDE_GDI_IDX or SIDE_NOD_IDX).
static WDTSeatPlanType WDT_Battle_Plan(WDTRuleRecord const * rule, int slot, int player_side, bool paired,
	std::vector<std::string> const (&rosters)[AIProfile::SIDES])
{
	int const enemy = player_side == AIProfile::SIDE_NOD_IDX ? AIProfile::SIDE_GDI_IDX : AIProfile::SIDE_NOD_IDX;
	int const own = enemy == AIProfile::SIDE_NOD_IDX ? AIProfile::SIDE_GDI_IDX : AIProfile::SIDE_NOD_IDX;
	char const * const names[AIProfile::SIDES] = {rule != NULL ? rule->CommanderGDI : "", rule != NULL ? rule->CommanderNod : ""};
	int const style = rule != NULL ? WDT_Style_Index(rule->Style) : WDT_STYLE_NONE;
	return(WDT_Plan_Seats(paired, rosters[enemy], names[enemy], rosters[own], names[own], slot, style));
}


// Describes one continent's territories for the tour screen. The rules the battle setup relies on are put back afterwards.
static void WDT_Describe_Continent(int part, unsigned char const * stored, WDTTourTerritoryType * out,
	std::vector<std::string> const (&rosters)[AIProfile::SIDES], std::vector<int> const & met)
{
	WDTRuleRecord * saved_rules = new WDTRuleRecord[MAX_WDT_TERRITORIES];
	memcpy(saved_rules, WDTRules, sizeof(WDTRules));
	int saved_map = WDTRulesMap;
	int saved_count = WDTRulesCount;
	int saved_front = WDTFrontSize;
	bool saved_lock = WDTLockMap;

	WDTState * state = WDT_Make_State(WDT_Part_Map(part), 1, WDT_TOUR_SLICE, NULL, stored);
	unsigned char * owners = WDT_Current_Owners(state);
	for (int i = 0; i < WDT_TOUR_SLICE; i++) {
		WDTTourTerritoryType & info = out[i];
		memset(&info, 0, sizeof(info));
		strncpy(info.Name, WDT_Local_Territory_Name(WDT_Part_Map(part), i), sizeof(info.Name) - 1);
		info.Owner = (owners != NULL) ? owners[i] : WDTState::CONTESTED;
		info.AllowMCV = true;
		info.Superweapons = true;
		WDTTerritory const * territory = (i < state->Territories.Count()) ? state->Territories[i] : NULL;
		if (territory != NULL) {
			info.Tech = territory->TechLevel;
			info.Credits = territory->StartingCredits;
			info.Players = territory->NumPlayers;
			info.Units = territory->UnitCount;
			info.Bases = territory->Bases;
		}
		if (WDTRulesCount == WDT_TOUR_SLICE && WDTRules[i].Valid) {
			WDTRuleRecord const & rule = WDTRules[i];
			info.FromRuleFile = true;
			strncpy(info.Profile, rule.ProfileName, sizeof(info.Profile) - 1);
			strncpy(info.Summary, rule.Summary, sizeof(info.Summary) - 1);
			info.AllowMCV = rule.AllowMCV;
			info.Superweapons = rule.Superweapons;
			info.IonStorms = rule.IonStorms;
			info.Capital = rule.Capital;
			info.AdjacentCount = std::clamp(rule.AdjacentCount, 0, WDT_RULES_VIEW_MAX_ADJACENT);
			memcpy(info.Adjacent, rule.Adjacent, sizeof(info.Adjacent));
		}
		WDTRuleRecord const * rule = (WDTRulesCount == WDT_TOUR_SLICE && WDTRules[i].Valid) ? &WDTRules[i] : NULL;
		for (int side = 0; side < AIProfile::SIDES; side++) {
			WDTSeatPlanType const plan = WDT_Battle_Plan(rule, part * WDT_TOUR_SLICE + i, side, info.Players >= 4, rosters);
			std::string const names = WDT_Opponent_Names(plan, rosters[side == AIProfile::SIDE_NOD_IDX ? AIProfile::SIDE_GDI_IDX : AIProfile::SIDE_NOD_IDX]);
			strncpy(info.Opponents[side], names.c_str(), sizeof(info.Opponents[side]) - 1);
			if (side == 0) {
				strncpy(info.Style, WDT_Style_Name(plan.Style[plan.Count - 1]), sizeof(info.Style) - 1);
			}
		}
		if (territory != NULL) {
			static char const * const biomes[] = {"Tundra", "Desert", "Taiga", "Temperate", "Mutated", "Pacific Northwest"};
			static char const * const times[] = {"Afternoon", "Dusk", "Morning", "Night"};
			strncpy(info.Biome, territory->Biome < ARRAY_SIZE(biomes) ? biomes[territory->Biome] : "", sizeof(info.Biome) - 1);
			strncpy(info.Time, territory->Time < 4 ? times[territory->Time] : "", sizeof(info.Time) - 1);
		}
		WDTChallengeType const challenge = WDT_Rule_Challenge(rule, territory);
		if (challenge.Valid()) {
			strncpy(info.Challenge, WDT_Challenge_Text(challenge).c_str(), sizeof(info.Challenge) - 1);
			info.ChallengeMet = WDT_Challenge_List_Has(met, part * WDT_TOUR_SLICE + i);
		}
	}
	delete state;

	memcpy(WDTRules, saved_rules, sizeof(WDTRules));
	delete [] saved_rules;
	WDTRulesMap = saved_map;
	WDTRulesCount = saved_count;
	WDTFrontSize = saved_front;
	WDTLockMap = saved_lock;
}


static bool WDT_Tour_Read_For(char const * handle, WDTTourType & tour)
{
	memset(&tour, 0, sizeof(tour));
	tour.CycleID = 1;
	tour.Difficulty = DIFF_NORMAL;

	INIClass ini;
	bool have = WDT_Load_Tour_Record(ini, handle);
	unsigned char all[WDT_TOUR_SLOTS];
	memset(all, WDT_TOUR_UNVISITED, sizeof(all));
	std::vector<int> met;
	if (have) {
		WDTTourSetupType const setup = WDT_Read_Tour_Setup(ini);
		if (setup.CycleID > 0) {
			tour.CycleID = setup.CycleID;
			WDT_Read_Tour_Owners(ini, all);
			ini.Get_String(WDT_Tour_Section, "Log", "", tour.Log, sizeof(tour.Log));
			met = WDT_Parse_Challenge_List(ini.Get_String(WDT_Tour_Section, "Challenges").c_str(), WDT_TOUR_SLOTS);
		}
		tour.Side = setup.Side;
		tour.SideConfirmed = setup.Side != 0;
		tour.Difficulty = setup.Difficulty;
	}

	WDTRuleFileBatch batch;
	std::vector<std::string> rosters[AIProfile::SIDES];
	WDT_Commander_Rosters(rosters);
	for (int part = 0; part < WDT_TOUR_CONTINENTS; part++) {
		unsigned char * slice = all + part * WDT_TOUR_SLICE;
		WDT_Describe_Continent(part, WDT_Slice_Complete(slice) ? slice : NULL, tour.Territory + part * WDT_TOUR_SLICE, rosters, met);
	}
	tour.ChallengesMet = (int)met.size();
	return(have);
}


/// <summary>
/// Reads the active profile's whole tour for the tour screen: the side, the cycle, and every
/// territory with its holder and rules. Continents not yet fought on start from their opening front.
/// </summary>
/// <returns>bool; Is there a saved tour record?</returns>
bool WDT_Tour_Read(WDTTourType & tour)
{
	WDT_Set_Player_Name();
	return(WDT_Tour_Read_For(g_NickName, tour));
}


/// <summary>
/// The same for the main menu, which knows the multiplayer handle but has not set the tour's name;
/// the handle is turned into the tour's record name as WDT_Read_Progress does.
/// </summary>
bool WDT_Tour_Read_Handle(char const * handle, WDTTourType & tour)
{
	if (handle == NULL || handle[0] == '\0' || strchr(handle, '[') != NULL || strchr(handle, ']') != NULL) {
		handle = "Player";
	}
	return(WDT_Tour_Read_For(handle, tour));
}


/// <summary>
/// Commit the setup only after the player accepts both choices. Save_WDT replaces the profile's
/// file atomically, so a failed restart leaves the previous cycle and its battles intact.
/// </summary>
bool WDT_Tour_Start(int side, int difficulty, bool restart)
{
	WDT_Set_Player_Name();
	INIClass ini;
	WDT_Load_Tour_Record(ini, g_NickName);
	WDTTourSetupType setup = WDT_Read_Tour_Setup(ini);
	bool const reset = restart || setup.CycleID == 0;
	if (!WDT_Choose_Tour_Setup(setup, side, difficulty, restart)) return(false);

	if (reset) {
		ini.Clear(WDT_Tour_Section);
		unsigned char all[WDT_TOUR_SLOTS];
		memset(all, WDT_TOUR_UNVISITED, sizeof(all));
		WDT_Write_Tour_Owners(ini, all);
		ini.Put_Int(WDT_Tour_Section, "Previous", 0);
		ini.Put_Int(WDT_Tour_Section, "Continent", 0);
	}
	ini.Put_Int(WDT_Tour_Section, "Version", 1);
	ini.Put_Int(WDT_Tour_Section, "CycleID", setup.CycleID);
	ini.Put_Int(WDT_Tour_Section, "Side", setup.Side);
	ini.Put_Int(WDT_Tour_Section, "SideConfirmed", 1);
	ini.Put_Int(WDT_Tour_Section, "Difficulty", setup.Difficulty);
	if (!WDT_Save_Tour_Record(ini)) return(false);

	g_WDTNewCampaign = NULL;
	g_WDTNewState = NULL;
	g_WDTMapReady = false;
	g_WDTChosenSide = setup.Side;
	g_WDTDifficulty = (DiffType)setup.Difficulty;
	WDTPendingLogValid = false;
	WDTPendingChallenge = -1;
	return(true);
}


/*
 * A territory's battlefield is built from its seed. Should the generator find no start for every
 * side on it (MapGeneratorClass::Generate_Random_Map), the seeds RMGStarts::Fallback_Seed derives from it
 * are tried in turn, so the territory stays playable and its preview, its battle and every machine
 * get the same map. 'build' generates RandomMapGen.SeedData and says whether it built; the seed
 * that built is left in the seed data (the original one when none did).
 */
template <class BUILD>
static bool WDT_Build_Territory_Map(BUILD build)
{
	MapSeedClass & seed = RandomMapGen.SeedData;
	int const first = seed.Seed;
	RMGProgressPress const press;
	for (int attempt = 0; attempt < RMGStarts::FALLBACK_TRIES; attempt++) {
		seed.Seed = RMGStarts::Fallback_Seed(first, attempt);
		if (build()) {
			if (attempt > 0) {
				DebugString("WDT: territory %d: seed %d places no start for every side; seed %d is used\n", Session.WDTTerritory, first, seed.Seed);
			}
			return(true);
		}
	}
	DebugString("WDT: territory %d: no battlefield from seed %d or the %d seeds after it\n", Session.WDTTerritory, first, RMGStarts::FALLBACK_TRIES - 1);
	seed.Seed = first;
	return(false);
}


/// <summary>
/// Sets up the battle for a contested territory of the tour and generates its battlefield.
/// Territories are numbered by theatre in the order of WDT_THEATRES, 30 each. The session
/// ends up ready for WDT_Prepare_Skirmish to seat the players.
/// </summary>
/// <param name="territory">The tour territory, 0 to WDT_TOUR_SLOTS - 1.</param>
/// <param name="progress">Called while the map generates, or NULL.</param>
/// <returns>bool; Is the battlefield ready?</returns>
bool WDT_Tour_Deploy(int territory, bool (*progress)(void))
{
	g_WDTMapReady = false;
	if (territory < 0 || territory >= WDT_TOUR_SLOTS) {
		return(false);
	}
	int part = territory / WDT_TOUR_SLICE;
	int local = territory % WDT_TOUR_SLICE;

	WDT_Set_Player_Name();
	INIClass ini;
	if (!WDT_Load_Tour_Record(ini, g_NickName)) {
		return(false);
	}
	WDTTourSetupType const setup = WDT_Read_Tour_Setup(ini);
	int const side = setup.Side;
	if (side == 0) return(false);
	int const cycle = setup.CycleID;
	g_WDTDifficulty = (DiffType)setup.Difficulty;

	unsigned char all[WDT_TOUR_SLOTS];
	memset(all, WDT_TOUR_UNVISITED, sizeof(all));
	WDT_Read_Tour_Owners(ini, all);
	unsigned char * slice = all + part * WDT_TOUR_SLICE;
	if (!WDT_Start_Local_Cycle(WDT_Part_Map(part), cycle, WDT_TOUR_SLICE, NULL, WDT_Slice_Complete(slice) ? slice : NULL)) {
		return(false);
	}
	unsigned char * owners = WDT_Current_Owners(*g_WDTNewState);
	if (owners == NULL || owners[local] != WDTState::CONTESTED) {
		return(false);
	}

	g_WDTChosenSide = side;
	(*g_WDTNewCampaign)->Set_Faction(side);
	Session.House = (side == 3) ? HOUSE_BAD : HOUSE_GOOD;
	WDT_Save_Local_Progress();

	if (!WDT_Commit_Territory(local)) {
		return(false);
	}
	MapSeedClass & seed = RandomMapGen.SeedData;
	seed.Fixup_WDT_Settings();
	seed.Fixup_Settings();

	RMGQuietProgress = true;
	RMGProgressPercent = 0;
	bool const built = WDT_Build_Territory_Map([progress]() {return(Do_Random_Map(NULL, progress != NULL ? progress : MapGen_Call_Back));});
	RMGQuietProgress = false;
	// A battlefield without a start for every side is not offered: the tour screen says so.
	g_WDTMapReady = built;
	return(built);
}


// Loads one continent's tour rules and points the session at it, so the generator's WDT fixups
// see a territory exactly as WDT_Tour_Deploy does. Everything is put back on destruction.
class WDTTerritoryScope
{
	public:
		explicit WDTTerritoryScope(int part);
		~WDTTerritoryScope(void);

		// Sets RandomMapGen.SeedData to the territory's battlefield; false when it has no fixed seed.
		bool Apply_Seed(int local);

	private:
		static size_t const SEED_BYTES = sizeof(MapSeedClass) - offsetof(MapSeedClass, Biome);

		WDTRuleRecord * Rules;
		int RulesMap;
		int RulesCount;
		int FrontSize;
		bool LockMap;
		WDTState * State;
		WDTState * OldState;
		bool OldIsWDT;
		int OldTerritory;
		unsigned char Seed[SEED_BYTES];
};


WDTTerritoryScope::WDTTerritoryScope(int part) :
	Rules(new WDTRuleRecord[MAX_WDT_TERRITORIES]),
	RulesMap(WDTRulesMap),
	RulesCount(WDTRulesCount),
	FrontSize(WDTFrontSize),
	LockMap(WDTLockMap),
	State(NULL),
	OldState(g_WDTNewState.Ptr),
	OldIsWDT(Session.IsWDT),
	OldTerritory(Session.WDTTerritory)
{
	memcpy(Rules, WDTRules, sizeof(WDTRules));
	memcpy(Seed, &RandomMapGen.SeedData.Biome, SEED_BYTES);
	State = WDT_Make_State(WDT_Part_Map(part), 1, WDT_TOUR_SLICE, NULL, NULL);
	// Swapped in without the assignment operator, which would delete the tour's own state.
	g_WDTNewState.Ptr = State;
	Session.IsWDT = true;
}


WDTTerritoryScope::~WDTTerritoryScope(void)
{
	memcpy(&RandomMapGen.SeedData.Biome, Seed, SEED_BYTES);
	Session.IsWDT = OldIsWDT;
	Session.WDTTerritory = OldTerritory;
	g_WDTNewState.Ptr = OldState;
	delete State;
	memcpy(WDTRules, Rules, sizeof(WDTRules));
	delete [] Rules;
	WDTRulesMap = RulesMap;
	WDTRulesCount = RulesCount;
	WDTFrontSize = FrontSize;
	WDTLockMap = LockMap;
}


bool WDTTerritoryScope::Apply_Seed(int local)
{
	Session.WDTTerritory = local;
	WDTTerritory const * territory = WDT_Get_Territory(local);
	// Seed 0 rolls a fresh battlefield at deploy time, so there is nothing to preview.
	if (territory == NULL || territory->Seed == 0) {
		return(false);
	}
	MapSeedClass & seed = RandomMapGen.SeedData;
	seed.Fixup_WDT_Settings();
	seed.Fixup_Settings();
	return(true);
}


static void WDT_Preview_Path(int territory, char * path, int size)
{
	char * digest = CalcRandomMapDigest();
	_snprintf(path, size, "Cache\\Previews\\WDT_%02d_%05d_%s_r%d_v%d.pvw", territory, RandomMapGen.SeedData.Seed, digest, RMG_OUTPUT_REVISION, MapPreviewClass::Cache_Version());
	path[size - 1] = '\0';
	delete [] digest;
}


void WDT_Tour_Preview_Paths(char (*paths)[WDT_PREVIEW_PATH_SIZE])
{
	WDTRuleFileBatch batch;
	for (int part = 0; part < WDT_TOUR_CONTINENTS; part++) {
		WDTTerritoryScope scope(part);
		for (int local = 0; local < WDT_TOUR_SLICE; local++) {
			int territory = part * WDT_TOUR_SLICE + local;
			paths[territory][0] = '\0';
			if (scope.Apply_Seed(local)) {
				WDT_Preview_Path(territory, paths[territory], WDT_PREVIEW_PATH_SIZE);
			}
		}
	}
}


bool WDT_Tour_Render_Preview(int territory, bool (*progress)(void))
{
	if (territory < 0 || territory >= WDT_TOUR_SLOTS) {
		return(false);
	}

	char path[WDT_PREVIEW_PATH_SIZE];
	bool written = false;
	{
		WDTTerritoryScope scope(territory / WDT_TOUR_SLICE);
		if (!scope.Apply_Seed(territory % WDT_TOUR_SLICE)) {
			return(false);
		}
		WDT_Preview_Path(territory, path, sizeof(path));
		CreateDirectoryA("Cache", NULL);
		CreateDirectoryA("Cache\\Previews", NULL);

		// A tour battle is always fought on the Definitive rules, whose tech structures the generator places.
		int const ruleset = Session.Options.Ruleset;
		Session.Options.Ruleset = RULESET_DEFINITIVE;
		// The preview takes the seed the battle will take (WDT_Build_Territory_Map); the file keeps the territory's name.
		written = WDT_Build_Territory_Map([&path, progress]() {return(Render_Random_Map_Preview(path, progress != NULL ? progress : MapGen_Call_Back));});
		Session.Options.Ruleset = ruleset;
		Rulesets::Activate();
	}
	if (!written) {
		return(false);
	}

	// Older previews of this territory, from other settings or revisions, are dropped.
	char pattern[64];
	_snprintf(pattern, sizeof(pattern), "Cache\\Previews\\WDT_%02d_*.pvw", territory);
	pattern[sizeof(pattern) - 1] = '\0';
	char const * keep = strrchr(path, '\\') + 1;
	WIN32_FIND_DATAA found;
	HANDLE handle = FindFirstFileA(pattern, &found);
	if (handle != INVALID_HANDLE_VALUE) {
		do {
			if (stricmp(found.cFileName, keep) != 0) {
				char stale[MAX_PATH];
				_snprintf(stale, sizeof(stale), "Cache\\Previews\\%s", found.cFileName);
				stale[sizeof(stale) - 1] = '\0';
				DeleteFileA(stale);
			}
		} while (FindNextFileA(handle, &found));
		FindClose(handle);
	}
	return(true);
}


bool WDT_Tour_Render_Missing_Previews(bool (*stop)(void))
{
	typedef char PathType[WDT_PREVIEW_PATH_SIZE];
	std::unique_ptr<PathType[]> const paths(new PathType[WDT_TOUR_SLOTS]);
	std::unique_ptr<WDTTourType> const tour(new WDTTourType());
	WDT_Tour_Preview_Paths(paths.get());
	WDT_Tour_Read(*tour);

	int made = 0;
	for (int pass = 0; pass < 2; pass++) {
		for (int territory = 0; territory < WDT_TOUR_SLOTS; territory++) {
			if (stop()) {
				DebugString("WDT: %d battlefield previews made, stopped\n", made);
				return(false);
			}
			bool const contested = tour->Territory[territory].Owner == WDTState::CONTESTED;
			if (contested != (pass == 0) || paths[territory][0] == '\0') continue;
			if (GetFileAttributesA(paths[territory]) != INVALID_FILE_ATTRIBUTES) continue;
			if (WDT_Tour_Render_Preview(territory, NULL)) made++;
		}
	}
	if (made > 0) DebugString("WDT: %d battlefield previews made\n", made);
	return(true);
}


WDTBenchResult WDT_Bench_Territory(int territory, bool fallback)
{
	WDTBenchResult result;
	if (territory < 0 || territory >= WDT_TOUR_SLOTS) {
		return(result);
	}

	WDTTerritoryScope scope(territory / WDT_TOUR_SLICE);
	if (!scope.Apply_Seed(territory % WDT_TOUR_SLICE)) {
		return(result);
	}
	MapSeedClass const & seed = RandomMapGen.SeedData;
	result.Seed = seed.Seed;

	int const ruleset = Session.Options.Ruleset;
	Session.Options.Ruleset = RULESET_DEFINITIVE;
	auto build = []() {return(Do_Random_Map(NULL, MapGen_Call_Back));};
	result.Built = fallback ? WDT_Build_Territory_Map(build) : build();
	result.Used = seed.Seed;
	result.Biome = seed.Biome;
	result.Width = seed.Width;
	result.Height = seed.Height;
	result.Players = seed.NumPlayers;
	result.Checksum = result.Built ? RMG_Map_Checksum() : 0;
	Session.Options.Ruleset = ruleset;
	Rulesets::Activate();
	return(result);
}


enum {
	WDT_PICK_WAIT = -1,
	WDT_PICK_CANCEL = -2,
	WDT_PICK_REGION = 0,
	WDT_PICK_TERRITORY = 1,
	WDT_PICK_DIFFICULTY = 2
};

struct WDTPickState {
	Campaign * Campaign;
	int Mode;
	int Result;
	int ItemCount;
	int FirstSelect;
	int ItemIds[MAX_WDT_TERRITORIES];
	char ItemLabels[MAX_WDT_TERRITORIES][96];
	char Title[64];
	char Info[256];
};


static INT_PTR CALLBACK WDT_Plain_Select_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
	WDTPickState * pick = (WDTPickState *)GetWindowLongPtr(window, DWLP_USER);

	switch (message) {
		case WM_INITDIALOG:
			pick = (WDTPickState *)lparam;
			SetWindowLongPtr(window, DWLP_USER, (LONG_PTR)pick);
			if (pick != NULL) {
				HWND caption = GetDlgItem(window, IDC_WDT_SELECT_TITLE);
				if (caption != NULL && pick->Title[0] != '\0') {
					SetWindowText(caption, pick->Title);
				}
				HWND info = GetDlgItem(window, IDC_WDT_SELECT_INFO);
				if (info != NULL) {
					SetWindowText(info, pick->Info);
				}
				HWND list = GetDlgItem(window, IDC_LIST);
				if (list != NULL) {
					for (int i = 0; i < pick->ItemCount; i++) {
						int row = (int)SendMessage(list, LB_ADDSTRING, 0, (LPARAM)pick->ItemLabels[i]);
						SendMessage(list, LB_SETITEMDATA, row, pick->ItemIds[i]);
					}
					if (pick->ItemCount > 0) {
						int sel = pick->FirstSelect;
						if (sel < 0 || sel >= pick->ItemCount) {
							sel = 0;
						}
						SendMessage(list, LB_SETCURSEL, sel, 0);
					}
				}
			}
			return(TRUE);

		case WM_COMMAND:
			if (pick == NULL) {
				break;
			}
			if (LOWORD(wparam) == IDOK || (LOWORD(wparam) == IDC_LIST && HIWORD(wparam) == LBN_DBLCLK)) {
				HWND list = GetDlgItem(window, IDC_LIST);
				int row = (int)SendMessage(list, LB_GETCURSEL, 0, 0);
				if (row < 0) {
					break;
				}
				int value = (int)SendMessage(list, LB_GETITEMDATA, row, 0);
				if (pick->Mode == WDT_PICK_TERRITORY && pick->Campaign != NULL) {
					WDTState * tour = pick->Campaign->Properties.TourState;
					unsigned char * owners = WDT_Current_Owners(tour);
					if (owners == NULL || value < 0 || value >= (int)tour->NumTerritories ||
						owners[value] != WDTState::CONTESTED) {
						HWND info = GetDlgItem(window, IDC_WDT_SELECT_INFO);
						if (info != NULL) {
							SetWindowText(info, "Fight only on contested ground.");
						}
						break;
					}
				}
				pick->Result = value;
				EndDialog(window, value);
				return(TRUE);
			}
			if (LOWORD(wparam) == IDCANCEL) {
				pick->Result = WDT_PICK_CANCEL;
				EndDialog(window, WDT_PICK_CANCEL);
				return(TRUE);
			}
			break;

		case WM_CLOSE:
			if (pick != NULL) {
				pick->Result = WDT_PICK_CANCEL;
			}
			EndDialog(window, WDT_PICK_CANCEL);
			return(TRUE);
	}

	return(FALSE);
}


static int WDT_Plain_Select(WDTPickState * pick)
{
	if (pick == NULL || pick->ItemCount <= 0) {
		return(WDT_PICK_CANCEL);
	}

	LPCDLGTEMPLATE templ = (LPCDLGTEMPLATE)Fetch_Resource((LPCSTR)MAKEINTRESOURCE(IDD_WDT_SELECT_PLAIN), (LPCSTR)RT_DIALOG);
	if (templ == NULL) {
		if (pick->Mode == WDT_PICK_DIFFICULTY) return(WDT_PICK_CANCEL);
		DebugString("WDT: select dialog missing, using first entry\n");
		int fallback = pick->FirstSelect;
		if (fallback < 0 || fallback >= pick->ItemCount) {
			fallback = 0;
		}
		return(pick->ItemIds[fallback]);
	}

	pick->Result = WDT_PICK_WAIT;
	OwnerDraw::Capture_Mouse();
	DialogBoxIndirectParam(ProgramInstance, templ, MainWindow, WDT_Plain_Select_Proc, (LPARAM)pick);
	OwnerDraw::Release_Mouse();
	Title_Screen_Restore(false);
	UpdateWindow(MainWindow);
	if (pick->Result == WDT_PICK_WAIT) {
		DebugString("WDT: select dialog returned without a choice\n");
		return(WDT_PICK_CANCEL);
	}
	return(pick->Result);
}


// The fallback has returned from play resolution to menu resolution. Use the shared difficulty
// picker if the menu surface can draw it, otherwise use the tour's native list dialog.
static int WDT_Pick_Difficulty(int initial)
{
	if (Shell_Menu_Available()) return(Shell_Choose_Difficulty(initial));

	WDTPickState pick = {};
	pick.Mode = WDT_PICK_DIFFICULTY;
	pick.ItemCount = DIFF_COUNT;
	pick.FirstSelect = initial;
	strcpy(pick.Title, "AI difficulty");
	strcpy(pick.Info, "Applies to the whole tour.");
	for (int i = 0; i < DIFF_COUNT; i++) {
		pick.ItemIds[i] = i;
		strcpy(pick.ItemLabels[i], Computer_Level_Name(i));
	}
	return(WDT_Plain_Select(&pick));
}


static int WDT_Pick_Region(int * count, char * desc, int desc_size, int prefer_id)
{
	int map_ids[3];
	char names[3][64];
	int maps = 0;
	int counts[3];

	CCFileClass file("WDTMAP.INI");
	if (file.Is_Available()) {
		INIClass ini;
		ini.Load(file);
		file.Close();
		maps = WDT_List_Maps(ini, map_ids, names, counts, 3);
	}

	if (maps == 0) {
		map_ids[0] = 0;
		strncpy(names[0], WDT_Local_Map_Name(0), sizeof(names[0]) - 1);
		names[0][sizeof(names[0]) - 1] = '\0';
		counts[0] = 30;
		map_ids[1] = 1;
		strncpy(names[1], WDT_Local_Map_Name(1), sizeof(names[1]) - 1);
		names[1][sizeof(names[1]) - 1] = '\0';
		counts[1] = 30;
		maps = 2;
	}

	int chosen = 0;
	WDTPickState pick;
	memset(&pick, 0, sizeof(pick));
	pick.Mode = WDT_PICK_REGION;
	pick.Result = WDT_PICK_WAIT;
	pick.ItemCount = maps;
	pick.FirstSelect = 0;
	strncpy(pick.Title, "Select Continent:", sizeof(pick.Title) - 1);
	strncpy(pick.Info, "GDI holds one side of the front. Nod holds the other. Fight only on contested ground.", sizeof(pick.Info) - 1);
	for (int i = 0; i < maps; i++) {
		pick.ItemIds[i] = map_ids[i];
		strncpy(pick.ItemLabels[i], names[i], sizeof(pick.ItemLabels[i]) - 1);
		if (prefer_id >= 0 && map_ids[i] == prefer_id) {
			pick.FirstSelect = i;
		}
	}

	int selected = WDT_Plain_Select(&pick);
	if (selected == WDT_PICK_CANCEL) {
		return(WDT_PICK_CANCEL);
	}
	for (int i = 0; i < maps; i++) {
		if (map_ids[i] == selected) {
			chosen = i;
			break;
		}
	}

	if (count != NULL) {
		*count = counts[chosen] > 0 ? counts[chosen] : 30;
	}
	if (desc != NULL && desc_size > 0) {
		strncpy(desc, names[chosen], desc_size - 1);
		desc[desc_size - 1] = '\0';
	}
	return(map_ids[chosen]);
}


static bool WDT_Try_Resume_Cycle(void)
{
	INIClass ini;
	if (!WDT_Load_Tour_Record(ini, g_NickName)) {
		return(false);
	}

	int cycle_id = ini.Get_Int(WDT_Tour_Section, "CycleID", -1);
	int map_id = ini.Get_Int(WDT_Tour_Section, "Continent", 0);
	unsigned char owners[MAX_WDT_TERRITORIES];
	int count = WDT_Tour_Slice(ini, map_id, owners);
	if (cycle_id <= 0 || count < 2) {
		return(false);
	}

	int ini_count = 0;
	char desc[64];
	desc[0] = '\0';
	CCFileClass mapfile("WDTMAP.INI");
	if (mapfile.Is_Available()) {
		INIClass mapini;
		mapini.Load(mapfile);
		mapfile.Close();
		char entry[8];
		sprintf(entry, "%d", map_id);
		if (mapini.Get_String("MAPS", entry, "", desc, sizeof(desc)) > 0) {
			ini_count = WDT_Count_Map_Territories(mapini, desc);
		}
	}
	if (ini_count > 0 && ini_count != count) {
		return(false);
	}
	if (desc[0] == '\0') {
		strncpy(desc, WDT_Local_Map_Name(map_id), sizeof(desc) - 1);
		desc[sizeof(desc) - 1] = '\0';
	}

	return(WDT_Start_Local_Cycle(map_id, cycle_id, count, desc, owners));
}


static bool WDT_Resume_Or_Start_Cycle(void)
{
	if (*g_WDTNewCampaign != NULL && *g_WDTNewState != NULL) {
		return(true);
	}

	MFCD * wdtmix = NULL;
	if (!CCFileClass("WDTMAP.INI").Is_Available() && CCFileClass("WDT.MIX").Is_Available()) {
		wdtmix = new MFCD("WDT.MIX", &FastKey);
	}

	WDT_Set_Player_Name();
	bool res = false;
	if (WDT_Try_Resume_Cycle()) {
		Campaign * campaign = *g_WDTNewCampaign;
		if (campaign != NULL && campaign->PlayerFaction >= 2) {
			g_WDTChosenSide = campaign->PlayerFaction;
		}
		res = true;
	} else {
		int count = 30;
		char desc[64];
		desc[0] = '\0';
		int map_id = WDT_Pick_Region(&count, desc, sizeof(desc), -1);
		if (map_id >= 0) {
			res = WDT_Start_Local_Cycle(map_id, 1, count, desc, NULL);
		}
	}

	delete wdtmix;
	return(res);
}


static void WDT_Announce_Continent(void)
{
	WDTState * state = *g_WDTNewState;
	if (state == NULL) {
		return;
	}

	State snap(state, state->NumTicks - 1);
	int gdi = snap.Count_Owned_Territories(2);
	int nod = snap.Count_Owned_Territories(3);
	char buffer[128];
	sprintf(buffer, "%s now holds the continent.", (gdi >= nod) ? "GDI" : "Nod");
	WWMessageBox().Process(buffer, TXT_OK);
}


/// <summary>
/// Starts a local tour campaign from the shipped world map or the compiled continents.
/// </summary>
/// <returns>bool; Was a campaign started from the cycle?</returns>
bool Request_WDT_Cycle(void)
{
	return(WDT_Resume_Or_Start_Cycle());
}


/// <summary>
/// Asks the player which disputed territory to fight over when the world map art is missing.
/// Owned territories are listed so the front is visible, but only a contested one can be chosen.
/// </summary>
/// <returns>Returns with the territory index, or a negative value if the player backed out.</returns>
int WDT_Pick_Local_Territory(Campaign * campaign)
{
	if (campaign == NULL || campaign->Properties.TourState == NULL) {
		return(WDT_PICK_CANCEL);
	}

	WDTState * tour = campaign->Properties.TourState;
	unsigned char * owners = WDT_Current_Owners(tour);
	if (owners == NULL) {
		return(WDT_PICK_CANCEL);
	}

	WDTPickState pick;
	memset(&pick, 0, sizeof(pick));
	pick.Campaign = campaign;
	pick.Mode = WDT_PICK_TERRITORY;
	pick.Result = WDT_PICK_WAIT;
	pick.FirstSelect = 0;
	strncpy(pick.Title, "Select Territory:", sizeof(pick.Title) - 1);
	strncpy(pick.Info, "Only a contested territory can be fought.", sizeof(pick.Info) - 1);

	int listed = (int)tour->NumTerritories;
	if (listed > MAX_WDT_TERRITORIES) {
		listed = MAX_WDT_TERRITORIES;
	}
	int first_contested = -1;
	for (int i = 0; i < listed; i++) {
		char const * holder = "Contested";
		if (owners[i] == WDTState::GDI) {
			holder = "GDI";
		} else if (owners[i] == WDTState::NOD) {
			holder = "Nod";
		} else if (first_contested < 0) {
			first_contested = i;
		}
		pick.ItemIds[i] = i;
		char const * rules = WDT_Territory_Profile_Name(i);
		if (rules[0] != '\0') {
			snprintf(pick.ItemLabels[i], sizeof(pick.ItemLabels[i]), "%s  [%s]  %s", WDT_Local_Territory_Name(tour->MapID, i), holder, rules);
		} else {
			sprintf(pick.ItemLabels[i], "%s  [%s]", WDT_Local_Territory_Name(tour->MapID, i), holder);
		}
		pick.ItemCount++;
	}
	if (first_contested >= 0) {
		pick.FirstSelect = first_contested;
	}

	DebugString("WDT: opening territory list (%d entries)\n", pick.ItemCount);
	int selected = WDT_Plain_Select(&pick);
	if (selected == WDT_PICK_CANCEL) {
		return(WDT_PICK_CANCEL);
	}
	return(selected);
}


/// <summary>
/// Sets up a World Domination Tour game for play.
/// This routine mounts the tour data files when they are present, asks which
/// side and continent to fight for, and opens that continent's map. Canceling
/// the map leaves the cycle recorded so the next visit can resume it.
/// </summary>
/// <param name="first_time">Unused; the first visit of a cycle still plays the map intro.</param>
/// <returns>bool; Is there a tour mission ready to play?</returns>
bool WDT_Setup_Game(bool first_time)
{
	// The map generator names the houses, which do not exist until the roster is read.
	Prepare_Side_Roster();

	// The v2 tour screen replaces the side, continent, territory and map dialogs below,
	// which remain for a display too small for it.
	int shown = Shell_WDT_Screen();
	if (shown >= 0) {
		return(shown == 1);
	}

	MFCD *wdtmix = NULL;
	MFCD *wdtvoxmix = NULL;
	MFCD *localmix = NULL;

	if (CCFileClass("WDT.MIX").Is_Available()) {
		wdtmix = new MFCD("WDT.MIX", &FastKey);
	}

	if (CCFileClass("WDTVOX.MIX").Is_Available()) {
		wdtvoxmix = new MFCD("WDTVOX.MIX", &FastKey);
	}

	if (CCFileClass("Local.MIX").Is_Available()) {
		localmix = new MFCD("Local.MIX", &FastKey);
	}

	bool valid = false;
	bool done = false;
	bool intro_pending = first_time;

	WDT_Set_Player_Name();

	while (!valid && !done) {
		if (*g_WDTNewCampaign == NULL || *g_WDTNewState == NULL) {
			WDT_Try_Resume_Cycle();
		}

		// The small-display fallback shares the profile's setup with the shell.
		INIClass record;
		WDT_Load_Tour_Record(record, g_NickName);
		WDTTourSetupType const setup = WDT_Read_Tour_Setup(record);
		int const side = setup.Side != 0 ? setup.Side : Do_WDT_Faction_Choice_Menu();
		if (side == 0) break;
		int const difficulty = setup.Side != 0 ? setup.Difficulty : WDT_Pick_Difficulty(setup.Difficulty);
		if (difficulty < 0) break;

		int count = 30;
		char desc[64];
		desc[0] = '\0';
		int current_map = -1;
		if (*g_WDTNewState != NULL) {
			current_map = (*g_WDTNewState)->MapID;
		}
		int map_id = WDT_Pick_Region(&count, desc, sizeof(desc), current_map);
		if (map_id < 0) {
			done = true;
			break;
		}
		if (setup.Side == 0 && !WDT_Tour_Start(side, difficulty)) break;
		g_WDTChosenSide = side;
		g_WDTDifficulty = (DiffType)difficulty;
		unsigned char stored[MAX_WDT_TERRITORIES];
		int const stored_count = setup.CycleID > 0 ? WDT_Tour_Slice(record, map_id, stored) : 0;
		// Even an unvisited theatre belongs to the current cycle.
		if (!WDT_Start_Local_Cycle(map_id, std::max(1, setup.CycleID), count, desc, stored_count == count ? stored : NULL)) break;

		Campaign * campaign = *g_WDTNewCampaign;
		if (campaign == NULL) {
			done = true;
			break;
		}

		campaign->Set_Faction(g_WDTChosenSide);
		Session.House = g_WDTChosenSide == 3 ? HOUSE_BAD : HOUSE_GOOD;

		if (WDT_Count_Contested(*g_WDTNewState) == 0) {
			// A closed theatre is not a request to erase the rest of the tour.
			WDT_Announce_Continent();
			continue;
		}

		bool play_intro = intro_pending;
		if (campaign->Is_Different_Cycle()) {
			Campaign * rcampaign = *g_WDTResumedCampaign;
			if (rcampaign != NULL && !rcampaign->Is_Different_Cycle()) {
				WDT_Review_Campaign(rcampaign);
			}
			play_intro = true;
		}

		valid = WDT_Select_Campaign(campaign, play_intro);
		intro_pending = false;
		WDT_Save_Local_Progress();
		if (valid) {
			RandomMapGen.SeedData.Fixup_WDT_Settings();
		} else {
			done = true;
		}
	}

	delete wdtmix;
	delete localmix;
	delete wdtvoxmix;

	return(valid);
}


// Seats the battle's computers with the territory's commanders and style, armed for AIProfileControl::Match_Start
// exactly as the skirmish setup arms its seats.
static void WDT_Seat_Bots(int players)
{
	Clear_Vector(&Session.Computers);

	HousesType enemy = (Session.House == HOUSE_BAD || (int)Session.House == 5) ? HOUSE_GOOD : HOUSE_BAD;
	int bots = (players >= 4) ? 3 : 1;
	bool paired = (bots == 3);

	int const player_side = enemy == HOUSE_GOOD ? AIProfile::SIDE_NOD_IDX : AIProfile::SIDE_GDI_IDX;
	WDTState const * state = *g_WDTNewState;
	int const local = Session.WDTTerritory;
	bool const ruled = state != NULL && WDTRulesMap == state->MapID && local >= 0 && local < WDTRulesCount && WDTRules[local].Valid;
	int const slot = state != NULL ? WDT_Continent_Index(state->MapID) * WDT_TOUR_SLICE + std::max(local, 0) : std::max(local, 0);
	std::vector<std::string> rosters[AIProfile::SIDES];
	WDT_Commander_Rosters(rosters);
	WDTSeatPlanType const plan = WDT_Battle_Plan(ruled ? &WDTRules[local] : NULL, slot, player_side, paired, rosters);
	std::vector<int> choices;

	if (paired && Session.Players.Count() > 0) {
		Session.Players[0]->Player.AlliesMask = (1u << 1);
	}

	for (int i = 0; i < bots; i++) {
		NodeNameType * bot = new NodeNameType;
		if (bot == NULL) {
			break;
		}

		bool ally = paired && i == 0;
		strncpy(bot->Name, Fetch_String(TXT_COMPUTER), sizeof(bot->Name) - 1);
		bot->Name[sizeof(bot->Name) - 1] = '\0';
		bot->Player.House = ally ? Session.House : enemy;
		bot->Player.Color = -1;
		bot->Player.ProcessTime = -1;
		if (paired) {
			bot->Player.AlliesMask = ally ? (1u << 0) : (1u << (i == 1 ? 3 : 2));
		}
		int const seat = std::min(i, WDT_SEATS_MAX - 1);
		bot->Player.Personality = plan.Style[seat];
		choices.push_back(plan.Choice[seat]);
		Session.Computers.Add(bot);
	}

	Session.Options.AIPlayers = Session.Computers.Count();
	AIProfileControl::Arm_Skirmish_Setup(player_side, choices);
	char const * const style = WDT_Style_Name(plan.Style[plan.Count - 1]);
	DebugString("WDT: territory %d seats %d computer(s): commanders %d,%d,%d (-2 generic), enemy style %s\n", slot, (int)choices.size(),
		plan.Choice[0], plan.Choice[1], plan.Choice[2], style[0] != '\0' ? style : "of the session");
}


/// <summary>
/// Turns a chosen tour territory into a local skirmish against computer players.
/// The player sits the chosen side. A two-player fight is one enemy bot. A four-player
/// fight is two against two: one allied bot and two enemy bots. Alliances stay fixed.
/// </summary>
/// <returns>bool; Is a scenario ready to start?</returns>
bool WDT_Prepare_Skirmish(void)
{
	Clear_Vector(&Session.Players);
	Clear_Vector(&Session.Computers);

	Session.Type = GAME_SKIRMISH;
	// Lobby colour 0 is gold and 1 is dark red, the campaign colours of GDI and Nod; the player's
	// skirmish colour is not used in the tour.
	Session.ColorIdx = (Session.House == HOUSE_BAD || (int)Session.House == 5) ? 1 : 0;

	NodeNameType * who = new NodeNameType;
	if (who == NULL) {
		return(false);
	}
	strncpy(who->Name, Session.Handle, sizeof(who->Name) - 1);
	who->Name[sizeof(who->Name) - 1] = '\0';
	who->Player.House = Session.House;
	who->Player.Color = Session.ColorIdx;
	who->Player.ProcessTime = -1;
	Session.Players.Add(who);

	WDTTerritory * territory = WDT_Get_Territory(Session.WDTTerritory);
	int players = (territory != NULL && territory->NumPlayers >= 4) ? 4 : 2;
	Session.Options.AlliesAllowed = false;
	Session.Options.AIDifficulty = g_WDTDifficulty;
	WDT_Seat_Bots(players);

	// The tour screen has already generated the battlefield; only its fallback uses the dialog.
	bool generated = g_WDTMapReady;
	g_WDTMapReady = false;
	if (!generated && Do_Random_Map_Dialog(MapGen_Call_Back) != 1) {
		Clear_Vector(&Session.Players);
		Clear_Vector(&Session.Computers);
		AIProfileControl::Disarm_Skirmish_Setup();
		return(false);
	}

	IsRandomMap = true;
	RandomMapGen.SeedData.Save(RANDOM_MAP_FILE_NAME);

	int index = -1;
	for (int i = 0; i < Session.Scenarios.Count(); i++) {
		if (stricmp(Session.Scenarios[i]->Get_Filename(), RANDOM_MAP_FILE_NAME) == 0) {
			index = i;
			break;
		}
	}

	char const * name = WDT_Battle_Name();
	if (name == NULL) {
		name = RandomMapGen.SeedData.MapDescription;
	}
	// The entry is named by the digest of the map just built, not of the first map it was made for.
	char * digest = CalcRandomMapDigest();
	if (index < 0) {
		MultiMission * scenario = new MultiMission(RANDOM_MAP_FILE_NAME, name, digest);
		Session.Scenarios.Add(scenario);
		index = Session.Scenarios.Count() - 1;
	} else {
		Session.Scenarios[index]->Set_Description(name);
		Session.Scenarios[index]->Set_Digest(digest);
	}
	delete [] digest;

	Session.Options.ScenarioIndex = index;
	if (!Set_Scenario_Info_From_Index(index)) {
		Clear_Vector(&Session.Players);
		Clear_Vector(&Session.Computers);
		AIProfileControl::Disarm_Skirmish_Setup();
		return(false);
	}

	return(true);
}


/// <summary>
/// Opens the tour map generator and, if it is canceled, returns to the continent map.
/// </summary>
/// <returns>bool; Is a scenario ready to start?</returns>
bool WDT_Accept_Battlefield(void)
{
	for (;;) {
		if (WDT_Prepare_Skirmish()) {
			return(true);
		}
		if (!WDT_Setup_Game(false)) {
			return(false);
		}
	}
}


/// <summary>
/// Runs the tour until a battlefield is accepted or the player leaves the mode.
/// Canceling the map generator returns to the continent map instead of the main menu.
/// </summary>
/// <returns>bool; Is a scenario ready to start?</returns>
bool WDT_Play_Next_Battle(bool first_time)
{
	if (!WDT_Setup_Game(first_time)) {
		return(false);
	}
	return(WDT_Accept_Battlefield());
}


/// <summary>
/// Records the result of a tour battle on the current continent.
/// A win gives the fought territory to the player's side. A loss gives it to the other
/// side. Either result also opens the next enemy-held neighbor as contested. Aborting
/// leaves the map unchanged.
/// </summary>
// The tour screen speaks it when the player comes back to the map after a battle.
static VoxType g_WDTPendingLine = VOX_NONE;


VoxType WDT_Take_Pending_Line(void)
{
	VoxType const line = g_WDTPendingLine;
	g_WDTPendingLine = VOX_NONE;
	return(line);
}


void WDT_Note_Outcome(int outcome)
{
	if (!Session.IsWDT || outcome == WDT_OUTCOME_NONE || outcome == WDT_OUTCOME_ABORT) {
		return;
	}
	if (!WDT_Ready_Battle_Front()) {
		DebugString("WDT: battle result not recorded; its territory is no longer contested in this tour\n");
		return;
	}

	WDTState * state = *g_WDTNewState;
	unsigned char * owners = WDT_Current_Owners(state);
	if (owners == NULL) {
		return;
	}

	bool is_nod = (g_WDTChosenSide == 3 || g_WDTChosenSide == 5);
	int winner = is_nod ? WDTState::NOD : WDTState::GDI;
	if (outcome == WDT_OUTCOME_LOSE) {
		winner = is_nod ? WDTState::GDI : WDTState::NOD;
	}

	// The battle log (holotour.h): the territories this result put on the front are the ones
	// contested after the advance and not before.
	int const count = std::clamp((int)state->NumTerritories, 0, WDT_TOUR_SLICE);
	unsigned char before[WDT_TOUR_SLICE];
	memcpy(before, owners, (size_t)count);

	WDT_Advance_Front(owners, state->NumTerritories, Session.WDTTerritory, winner);

	int const base = WDT_Continent_Index(state->MapID) * WDT_TOUR_SLICE;
	WDTPendingLog = HoloTour::LogEntryType();
	WDTPendingLog.Slot = base + Session.WDTTerritory;
	WDTPendingLog.Winner = winner;
	WDTPendingLog.Opened = HoloTour::Opened(before, owners, count, base);
	WDTPendingLogValid = Session.WDTTerritory >= 0 && Session.WDTTerritory < count && base + Session.WDTTerritory < WDT_TOUR_SLOTS;
	int const met = WDT_Challenge_Take_Met();
	WDTPendingChallenge = (outcome == WDT_OUTCOME_WIN && WDTPendingLogValid && met == base + Session.WDTTerritory) ? met : -1;

	g_WDTPendingLine = VOX_WDT_TERRITORY_LOST;
	if (outcome == WDT_OUTCOME_LOSE) {
		int const own = is_nod ? WDTState::NOD : WDTState::GDI;
		bool holds = false;
		for (int index = 0; index < (int)state->NumTerritories; index++) {
			holds = holds || owners[index] == own;
		}
		if (!holds) {
			g_WDTPendingLine = VOX_WDT_CONTINENT_LOST;
		}
	}
	if (outcome == WDT_OUTCOME_WIN) {
		g_WDTPendingLine = VOX_WDT_CONTINENT_WON;
		for (int index = 0; index < (int)state->NumTerritories; index++) {
			if (owners[index] == WDTState::CONTESTED) {
				g_WDTPendingLine = VOX_WDT_TERRITORY_WON;
				break;
			}
		}
	}
	WDT_Refresh_Campaign();
	if (*g_WDTNewCampaign != NULL && g_WDTChosenSide >= 2) {
		(*g_WDTNewCampaign)->Set_Faction(g_WDTChosenSide);
	}
	WDT_Save_Local_Progress();
}


WDTPointer<WDTState> g_WDTNewState;
WDTPointer<WDTState> g_WDTResumedState;
WDTPointer<void> g_WDTUnusedPointer1;
WDTPointer<void> g_WDTUnusedPointer2;
WDTPointer<Campaign> g_WDTNewCampaign;
WDTPointer<Campaign> g_WDTResumedCampaign;


/// <summary>
/// Fetches the tour state the new campaign was built from.
/// </summary>
/// <returns>
/// Returns with a pointer to the new state, or NULL if no campaign has been started.
/// </returns>
WDTState * WDT_Get_New_State(void)
{
	return(*g_WDTNewState);
}


/// <summary>
/// Starts a fresh World Domination Tour campaign.
/// This routine adopts the state block the tour server handed back and builds the campaign
/// object that the tour screens work through for the logged in player.
/// </summary>
/// <param name="state">The tour state to start the campaign from.</param>
void WDT_Start_New_Campaign(WDTState *state)
{
	g_WDTNewCampaign = NULL;
	g_WDTNewState = state;
	g_WDTNewCampaign = new Campaign(g_NickName, *g_WDTNewState);
}


/// <summary>
/// Fetches the tour state the resumed campaign was built from.
/// </summary>
/// <returns>
/// Returns with a pointer to the resumed state, or NULL if nothing was resumed.
/// </returns>
WDTState * WDT_Get_Resumed_State(void)
{
	return(*g_WDTResumedState);
}


/// <summary>
/// Resumes a World Domination Tour campaign already in progress.
/// This routine adopts the state block the tour server handed back and builds the campaign
/// object that the tour screens work through for the logged in player.
/// </summary>
/// <param name="state">The tour state to resume the campaign from.</param>
void WDT_Resume_Campaign(WDTState *state)
{
	g_WDTResumedState = state;
	g_WDTResumedCampaign = new Campaign(g_NickName, *g_WDTResumedState);
}


/// <summary>
/// Fetches the first of the tour's spare state pointers.
/// </summary>
/// <returns>Returns with the pointer held, or NULL if none was ever set.</returns>
void * WDT_Get_Unused_Pointer1(void)
{
	return(*g_WDTUnusedPointer1);
}


/// <summary>
/// Sets the first of the tour's spare state pointers.
/// </summary>
/// <param name="p">The pointer to take ownership of.</param>
void WDT_Set_Unused_Pointer1(void *p)
{
	g_WDTUnusedPointer1 = p;
}


/// <summary>
/// Fetches the second of the tour's spare state pointers.
/// </summary>
/// <returns>Returns with the pointer held, or NULL if none was ever set.</returns>
void * WDT_Get_Unused_Pointer2(void)
{
	return(*g_WDTUnusedPointer2);
}


/// <summary>
/// Sets the second of the tour's spare state pointers.
/// </summary>
/// <param name="p">The pointer to take ownership of.</param>
void WDT_Set_Unused_Pointer2(void *p)
{
	g_WDTUnusedPointer2 = p;
}


/// <summary>
/// Fetches the campaign the player has just begun.
/// </summary>
/// <returns>
/// Returns with a pointer to the new campaign, or NULL if none has been started.
/// </returns>
void * WDT_Get_New_Campaign(void)
{
	return(*g_WDTNewCampaign);
}


/// <summary>
/// Fetches the campaign the player is picking up again.
/// </summary>
/// <returns>
/// Returns with a pointer to the resumed campaign, or NULL if nothing was resumed.
/// </returns>
void * WDT_Get_Resumed_Campaign(void)
{
	return(*g_WDTResumedCampaign);
}


/// <summary>
/// Fetches a territory record from the current tour cycle.
/// </summary>
/// <param name="index">Index of the territory to look up.</param>
/// <returns>
/// Returns with a pointer to that territory. Otherwise, NULL is returned.
/// </returns>
WDTTerritory *WDT_Get_Territory(int index)
{
	WDTState * state = *g_WDTNewState;
	if (state != NULL) {
		for (int i = 0; i < state->Territories.Count(); i++) {
			WDTTerritory * territory = state->Territories[i];
			if (territory != NULL && territory->Index == index) {
				return(territory);
			}
		}
	}
	return(NULL);
}


/// <summary>
/// Determines if the World Domination Tour is available.
/// This routine guards every entry point into the tour. The mode ships with the Firestorm
/// addon, so a plain Tiberian Sun installation never sees it.
/// </summary>
/// <returns>bool; Is the tour available to the player?</returns>
bool WDT_Is_Allowed(void)
{
	return(Addon_Enabled(ADDON_FIRESTORM));
}


/// <summary>
/// Reads where the player's recorded tour stands, for the main menu.
/// This looks only at the history file, so it is safe before any tour data is mounted.
/// </summary>
/// <param name="side">Set to the side last fought for: 2 for GDI, 3 for Nod, 0 if none.</param>
/// <param name="map_id">Set to the continent of the recorded cycle.</param>
/// <param name="gdi">Set to the territories GDI holds.</param>
/// <param name="nod">Set to the territories Nod holds.</param>
/// <param name="contested">Set to the territories on the front.</param>
/// <returns>bool; Is there a recorded cycle for this player?</returns>
bool WDT_Read_Progress(char const * handle, int & side, int & map_id, int & gdi, int & nod, int & contested)
{
	side = 0;
	map_id = 0;
	gdi = 0;
	nod = 0;
	contested = 0;

	// The same name the tour records under: the multiplayer handle, or "Player" without one.
	if (handle == NULL || handle[0] == '\0' || strchr(handle, '[') != NULL || strchr(handle, ']') != NULL) {
		handle = "Player";
	}

	WDTTourType tour;
	if (!WDT_Tour_Read_For(handle, tour) || tour.Side == 0) {
		return(false);
	}
	for (int i = 0; i < WDT_TOUR_SLOTS; i++) {
		int owner = tour.Territory[i].Owner;
		if (owner == WDTState::GDI) {
			gdi++;
		} else if (owner == WDTState::NOD) {
			nod++;
		} else {
			contested++;
		}
	}
	side = tour.Side;
	INIClass ini;
	WDT_Load_Tour_Record(ini, handle);
	map_id = ini.Get_Int(WDT_Tour_Section, "Continent", 0);
	return(true);
}


/// <summary>
/// Determines if the painted tour map can be shown.
/// The control file alone is not enough. The selection screen loads the
/// faction logo before it draws any territory.
/// </summary>
/// <returns>bool; Are the world map control file and region artwork both present?</returns>
bool WDT_Has_World_Map(void)
{
	if (CCFileClass("WDTMAP.INI").Is_Available()) {
		return(CCFileClass("GDILogo.SHP").Is_Available() || CCFileClass("NODLogo.SHP").Is_Available());
	}
	if (CCFileClass("WDT.MIX").Is_Available()) {
		MFCD mix("WDT.MIX", &FastKey);
		if (CCFileClass("WDTMAP.INI").Is_Available()) {
			return(CCFileClass("GDILogo.SHP").Is_Available() || CCFileClass("NODLogo.SHP").Is_Available());
		}
	}
	return(false);
}
