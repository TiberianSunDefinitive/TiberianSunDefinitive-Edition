/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/* $Header: /CounterStrike/INIT.CPP 8     3/14/97 5:15p Joe_b $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : INIT.CPP                                                     *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : January 20, 1992                                             *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   Anim_Init -- Initialize the VQ animation control structure.                               *
 *   Bootstrap -- Perform the initial bootstrap procedure.                                     *
 *   Calculate_CRC -- Calculates a one-way hash from a data block.                             *
 *   Init_Authorization -- Verifies that the player is authorized to play the game.            *
 *   Init_Bootstrap_Mixfiles -- Registers and caches any mixfiles needed for bootstrapping.    *
 *   Init_Bulk_Data -- Initialize the time-consuming mixfile caching.                          *
 *   Init_CDROM_Access -- Initialize the CD-ROM access handler.                                *
 *   Init_Color_Remaps -- Initialize the text remap tables.                                    *
 *   Init_Expansion_Files -- Fetch any override expansion mixfiles.                            *
 *   Init_Fonts -- Initialize all the game font pointers.                                      *
 *   Init_Game -- Main game initialization routine.                                            *
 *   Init_Heaps -- Initialize the game heaps and buffers.                                      *
 *   Init_Keys -- Initialize the cryptographic keys.                                           *
 *   Init_Mouse -- Initialize the mouse system.                                                *
 *   Init_One_Time_Systems -- Initialize internal pointers to the bulk data.                   *
 *   Init_Random -- Initializes the random-number generator                                    *
 *   Init_Secondary_Mixfiles -- Register and cache secondary mixfiles.                         *
 *   Load_Recording_Values -- Loads recording values from recording file                       *
 *   Load_Title_Page -- Load the background art for the title page.                            *
 *   Obfuscate -- Sufficiently transform parameter to thwart casual hackers.                   *
 *   Parse_Command_Line -- Parses the command line parameters.                                 *
 *   Parse_INI_File -- Parses CONQUER.INI for special options                                  *
 *   Play_Intro -- plays the introduction & logo movies                                        *
 *   Save_Recording_Values -- Saves recording values to a recording file                       *
 *   Select_Game -- The game's main menu                                                       *
 *   Load_Prolog_Page -- Loads the special pre-prolog "please wait" page.                      *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"

#include "aiprofilectl.h"
#include "archivestartup.h"
#include "menutheme.h"
#include "msgbox.h"
#include "replaymeta.h"
#include "updater/update_config.h"
#include "cutscenepath.h"
#include "updater/update_service.h"
#include "winstub.h"

#include "init.h"

static ThemeType Fetch_Menu_Theme(bool returning_to_multiplayer);

#include "_bench.h"
#include "_command.h"
#include "_convert.h"
#include "_font.h"
#include "_keyboar.h"
#include "_logic.h"
#include "_map.h"
#include "_mixfile.h"
#include "_mono.h"
#include "_palette.h"
#include "_pk.h"
#include "_rand.h"
#include "_rect.h"
#include "_rules.h"
#include "_script.h"
#include "_surface.h"
#include "_tactica.h"
#include "_theater.h"
#include "_timer.h"
#include "_tooltip.h"
#include "_uicontrol.h"
#include "_voxel.h"
#include "abstract.h"
#include "addon.h"
#include "aircraft.h"
#include "airctype.h"
#include "alphashp.h"
#include "anim.h"
#include "animtype.h"
#include "autosave.h"
#include "beacon.h"
#include "flare.h"
#include "fpscamera.h"
#include "devsuite.h"
#include "dropmode.h"
#include "horde.h"
#include "modkeys.h"
#include "ordermode.h"
#include "scoutorder.h"
#include "proneorder.h"
#include "bench.h"
#include "blight.h"
#include "building.h"
#include "builtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "campaign.h"
#include "ccfile.h"
#include "cctooltip.h"
#include "cell.h"
#include "chat.h"
#include "cliprecorder.h"
#include "perfmon.h"
#include "command.h"
#include "computerlevel.h"
#include "conquer.h"
#include "data.h"
#include "dbgprint.h"
#include "dialog.h"
#include "display.h"
#include "dsaudio.h"
#include "spatialaudio.h"
#include "dsurface.h"
#include "egos.h"
#include "ebolt.h"
#include "empulse.h"
#include "enviro.h"
#include "except.h"
#include "expand.h"
#include "factory.h"
#include "fileerrorlog.h"
#include "fog.h"
#include "gamedirs.h"
#include "gamedlg.h"
#include "getcpu.h"
#include "globals.h"
#include "liveplay.h"
#include "liveplayview.h"
#include "gpusprite.h"
#include "houstype.h"
#include "hud.h"
#include "incdec.h"
#include "infatype.h"
#include "inline.h"
#include "intro.h"
#include "ionblast.h"
#include "ipxmgr.h"
#include "keyboard.h"
#include "language/language.h"
#include "langrulesload.h"
#include "laser.h"
#include "light.h"
#include "lightcon.h"
#include "loaddlg.h"
#include "logic.h"
#include "mainloop.h"
#include "mainopt.h"
#include "mapgen.h"
#include "mixfile.h"
#include "mixmountorder.h"
#include "misc.h"
#include "modemaps.h"
#include "mono.h"
#include "mouse.h"
#include "movie.h"
#include "speechmounts.h"
#include "mplayer.h"
#include "msgbox.h"
#include "netdlg.h"
#include "netdlg2.h"
#include "newmenu.h"
#include "obscure.h"
#include "observerzoom.h"
#include "opents_build.h"
#include "overlay.h"
#include "overtype.h"
#include "ovrlight.h"
#include "ownrdraw.h"
#include "partsys.h"
#include "pcx.h"
#include "ptype.h"
#include "queue.h"
#include "ramfile.h"
#include "revent.h"
#include "rndstraw.h"
#include "rules.h"
#include "saveload.h"
#include "savemgr.h"
#include "savever.h"
#include "scenario.h"
#include "scheme.h"
#include "script.h"
#include "session.h"
#include "shapeset.h"
#include "shelldialogs.h"
#include "shellload.h"
#include "shellholo.h"
#include "shellmenu.h"
#include "shellsetup.h"
#include "shellscreen.h"
#include "gamemode.h"
#include "spawner.h"
#include "viewdiag.h"
#include "side.h"
#include "sidebar.h"
#include "sidebartabcmd.h"
#include "skirmish.h"
#include "smudtype.h"
#include "stimer.h"
#include "suprtype.h"
#include "tactical.h"
#include "taunt.h"
#include "tag.h"
#include "team.h"
#include "techno.h"
#include "terrain.h"
#include "terrtype.h"
#include "theatertraits.h"
#include "theme.h"
#include "timer.h"
#include "tracker.h"
#include "trigger.h"
#include "tube.h"
#include "uicontrol.h"
#include "unit.h"
#include "unitchatter.h"
#include "unittype.h"
#include "vein.h"
#include "voc.h"
#include "vox.h"
#include "vqoption.h"
#include "wave.h"
#include "waypoint.h"
#include "voxmeta.h"
#include "winstub.h"
#include "worlddom.h"
#include "wsproto.h"
#include "wspudp.h"
#include "wwfont.h"

#include "bench.hh"
#include "scrnsel.hh"

#include <algorithm>
#include <conio.h>
#include <ctime>
#include <dos.h>
#include <unordered_set>
#include <vector>


struct ChooseCampaignStruct {
	CampaignType ChosenCampaign;
	bool ChoiceMade;
};

/**********************************************************************
**	Optional parameter control for special options.
*/

/*
**	Enable the set of limited cheat key options.
*/
#ifdef _DEBUG
#define	PARM_PLAYTEST		static_cast<int>(0xF7DDC227u)		// "PLAYTEST"
#endif

/*
**	Enable the full set of cheat key options.
*/
#ifdef _DEBUG
#ifndef PARM_PLAYTEST
#define	PARM_PLAYTEST		static_cast<int>(0xF7DDC227u)		// "PLAYTEST"
#endif
#endif

#define	PARM_INSTALL		static_cast<int>(0xD95C68A2u)		//	"FROMINSTALL"


/****************************************
**	Function prototypes for this module **
*****************************************/
static void Play_Intro(bool sequenced=false);
static void Init_Color_Remaps(void);
static void Init_Heaps(void);
static bool _NewMenuSettingsPrepared = false;
static bool _MenuIntroPending = false;
static bool Init_Expansion_Files(void);
static bool Init_One_Time_Systems(void);
static bool Init_Fonts(void);
static bool Init_Bootstrap_Mixfiles(void);
static bool Init_Secondary_Mixfiles(void);
static void Init_Mouse(void);
static bool Bootstrap(void);
static bool Init_Bulk_Data(void);
static void Init_Keys(void);
static void Init_VoxMeta(void);
static bool Init_Rules(void);
static void Init_Commands(void);
static CampaignType Choose_Campaign(void);
static void Init_Threads(void);
void Draw_Version_Text(Surface * surface);
void Version_Dialog(void);

INT_PTR CALLBACK Rules_Choice_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);
INT_PTR CALLBACK Main_Menu_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);

void Init_Random(void);

#define ATTRACT_MODE_TIMEOUT	TIMER_MINUTE		// timeout for attract mode

bool Load_Recording_Values(CCFileClass & file);
bool Save_Recording_Values(CCFileClass & file);

struct CheatEntryStruct {
	bool * State;
	char const * CheatString;
	char const * VersionSuffix;	/// Suffix appended to version string
	bool IsAllowedInMP;
};

static CheatEntryStruct CheatEntries[] = {
	{ &VisceroidsAsSnoBees,    "PENGO",    " PG", false },
	{ &Just4Fun,               "THETEAM",  NULL,  false },
};

static void Cheat_Disable(void);
static bool Cheat_Key_Process(char chr);
static void Cheat_Version_Suffix(char * string);



/// <summary>
/// Reads a base game file and the expansion's counterpart into one database.
/// The expansion's file is read over the base one, and either file on its own is enough, so a
/// deployment may ship the content in whichever of the two it belongs in.
/// </summary>
/// <param name="ini">The database both files are read into.</param>
/// <param name="basename">The name of the base game's file.</param>
/// <param name="expansion">The name of the expansion's file.</param>
/// <returns>bool; Was either file read?</returns>
static bool Read_INI_And_Expansion(CCINIClass & ini, char const * basename, char const * expansion)
{
	char const * const names[] = {basename, expansion};
	bool read = false;

	for (char const * name : names) {
		CCFileClass file(name);

		if (file.Is_Available() == false) {
			continue;
		}

		if (ini.Load(file, false)) {
			read = true;
		} else {
			DebugString("Failed to load %s!\n", name);
		}
	}

	return(read);
}


/***********************************************************************************************
 * Init_Game -- Main game initialization routine.                                              *
 *                                                                                             *
 *    Perform all one-time game initializations here. This includes all                        *
 *    allocations and table setups. The intro and other one-time startup                       *
 *    tasks are also performed here.                                                           *
 *                                                                                             *
 * INPUT:   argc,argv   -- Command line arguments.                                             *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Only call this ONCE!                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/07/1992 JLB : Created.                                                                 *
 *=============================================================================================*/
int Init_Game(int , char * [])
{
	DebugString("Init Game\n");
	Scen = new ScenarioClass;

	if (Scen == NULL) {
		DebugString("Failed to instantiate Scenario!\n");
		return(-1);
	}

	Rule = new RulesClass;

	if (Rule == NULL) {
		DebugString("Failed to instantiate Rules!\n");
		return(-1);
	}

	DebugString("Creating benchmarks\n");
	Benches = new Benchmark [BENCH_COUNT];

	/*
	**	Initialize the encryption keys.
	*/
	DebugString("Init Encryption Keys.\n");

	Init_Keys();

	/*
	**	Bootstrap as much as possible before error-prone initializations are
	**	performed. This bootstrap process will enable the error message
	**	handler to function.
	*/
	DebugString("Bootstrap.....");

	if (!Bootstrap()) {
		DebugStringNoPrefix(" ..Failed to bootstrap!\n");
		return(-1);
	}

	DebugStringNoPrefix(" ...OK\n");

	/*
	**	The audio engine starts before any archive is mounted, so a SPATIAL.INI that lives in a
	**	project archive was not there to read then. Read the profiles again now that it is.
	*/
	if (Spatial.Available()) {
		int const profiles = Spatial.Load_Profiles();
		DebugString("SPATIAL: %d profiles after the archives were mounted\n", profiles);
	}

	/*
	**	Check for an initialize a working mouse pointer. Display error and bail if
	**	no mouse driver is installed.
	*/
	DebugString("Init Mouse\n");

	Init_Mouse();

	/*
	**	Register and cache any secondary mixfiles.
	*/
	DebugString("Init Secondary Mixfiles.....");

	if (!Init_Secondary_Mixfiles()) {
		DebugStringNoPrefix(" ...Failed!!!\n");
		return(-1);
	}

	DebugStringNoPrefix(" ...OK\n");

	DebugString("Init Campaigns\n");
	Init_Campaigns();

	/*
	**	Initialize the game object heaps as well as other rules-dependant buffer allocations.
	*/
	DebugString("Init Heaps\n");
	Init_Heaps();

	DebugString("Init Threads\n");
	Init_Threads();

	/*
	**	Read game options, so the GameSpeed is initialized when multiplayer
	**	dialogs are invoked. (GameSpeed must be synchronized between systems.)
	*/
	DebugString("Reading Game Settings\n");
	Options.Load_Settings();
	SaveManager.Autosave.Set_Interval(Options.AutoSaveInterval);
	UpdateService::Instance().Start_Background_Startup_Check();
	// Start building the holotable globe immediately in parallel with bulk data loading.
	if (!Spawner_Is_Requested() && Shell_Menu_Wanted() && Shell_Holo_Available()) {
		HoloShellClass::Get().Start_Globe();
	}

	/*
	**	Initialize the animation system.
	*/
	DebugString("Init Anim System\n");
	Anim_Init();

	/*
	**	Play the startup animation.
	*/
	// Hidden diagnostic: [Debug] MovieParityPlay=A.VQA,B.VQA plays the named movies in place of the
	// startup movies and ends the process once their [Debug] MovieParity summaries are logged.
	{
		char parity_list[512];
		ConfigINI.Get_String("Debug", "MovieParityPlay", "", parity_list, sizeof(parity_list));
		if (parity_list[0] != '\0' && !Spawner_Is_Requested()) {
			char * context = NULL;
			Movie_Parity_List_Run(true);
			for (char * token = strtok_s(parity_list, ", ", &context); token != NULL; token = strtok_s(NULL, ", ", &context)) {
				DebugString("Playing %s for the movie parity check.\n", token);
				Play_Movie(token, THEME_NONE, false);
				Movie_Parity_Drain();
			}
			Movie_Parity_Drain();
			Movie_Parity_Exit();
		}
	}

	if (!Spawner_Is_Requested() && !ModeMaps::Is_Worker()) {
		// The startup movies play only for a player who switched Skip intro off.
		if (!Options.SkipIntro) {
			if (Special.IsFromInstall == true) {
				DebugString("Playing first time intro sequence.\n");
				Play_Movie("EVA.VQA", THEME_NONE, false);
			}

			DebugString("Playing startup movies.\n");
			Play_Movie("WWLOGO.VQA", THEME_NONE);
			if (Get_New_Menu()->MixFile) {
				_MenuIntroPending = Shell_Menu_Wanted() && Shell_Holo_Available() && !Viewdiag_Skip_Movies();
			} else {
				if (CCFileClass("FS_TITLE.VQA").Is_Available() == true) {
					Play_Movie("FS_TITLE.VQA", THEME_NONE, false);
				} else {
					Play_Movie("STARTUP.VQA", THEME_NONE, false);
				}
			}
		}
	}

	if (!Spawner_Is_Requested() && !(Shell_Menu_Wanted() && Shell_Holo_Available())) {
		Draw_Menu_Background();
	}
	Call_Back();

	/*
	**	Initialize the text remap tables.
	*/
	DebugString("Init Color Remap Tables\n");
	Init_Color_Remaps();

	/*
	**
	*/
	DebugString("Creating TacticalMap\n");

	delete TacticalMap;
	TacticalMap = new Tactical;

	if (TacticalMap == NULL) {
		DebugString("Failed to create TacticalMap!\n");
		return(-1);
	}

	/*
	**	Set the logic page to the seenpage.
	*/
	LogicalSurface = HiddenSurface;

	/*
	**	Initialize the bulk data. This takes the longest time and must be performed once
	**	before the regular game starts.
	*/
	DebugString("Init Bulk Data\n");

	if (!Init_Bulk_Data()) {
		return(-1);
	}

	DebugString("Reading UI.INI\n");
	if (!UIControls.Read_INI_File("UI.INI", true)) {
		DebugString("UI.INI not found, using the defaults.\n");
	}
	MouseClass::Read_Mouse_INI_File("MOUSE.INI", true);
	MouseClass::Read_Action_INI_File("ACTION.INI", true);

	/*
	**
	*/
	DebugString("Reading SOUND.INI\n");

	CCINIClass voc_ini;
	if (!Read_INI_And_Expansion(voc_ini, "SOUND.INI", "SOUND01.INI")) {
		DebugString("Failed to read SOUND.INI or SOUND01.INI!\n");
		return(-1);
	}

	Free_Vocs();
	Init_Vocs(voc_ini);
	Init_Eva_Registry();

	/*
	**
	*/
	DebugString("Reading THEME.INI\n");

	CCINIClass theme_ini;
	if (!Read_INI_And_Expansion(theme_ini, "THEME.INI", "THEME01.INI")) {
		DebugString("Failed to read THEME.INI or THEME01.INI!\n");
		return(-1);
	}

	Theme.Free_Themes();
	Theme.Init_Themes(theme_ini);
	Theme.Scan();

	/*
	**	Find and process any rules for this game.
	*/
	DebugString("Init Rules\n");

	Init_VoxMeta();

	if (!Init_Rules()) {
		DebugString("Failed to initialize Rules!\n");
		return(-1);
	}

	Session.MaxPlayers = Rule->MaxPlayers;

	GadgetClass::Set_Color_Scheme(DEFAULT_GADGET_SCHEME);


	/*
	**	Initialize the multiplayer score values
	*/
	Session.GamesPlayed = 0;
	Session.NumScores = 0;
	Session.CurGame = 0;
	for (int i = 0; i < MAX_MULTI_NAMES; i++) {
		Session.Score[i].Name[0] = '\0';
		Session.Score[i].Wins = 0;
		// -1 = this player didn't play this round
		for (int j = 0; j < MAX_MULTI_GAMES; j++) {
			Session.Score[i].Kills[j] = -1;
			Session.Score[i].Lost[j] = -1;
			Session.Score[i].Built[j] = -1;
			Session.Score[i].Score[j] = -1;
		}
	}

	/*
	**	Copy the title screen's palette into the GamePalette & OriginalPalette,
	**	because the options Load routine uses these palettes to set the brightness, etc.
	*/
//	GamePalette = CCPalette;
//	InGamePalette = CCPalette;
//	OriginalPalette = CCPalette;

	Init_Random();

	DebugString("Init Commands\n");
	Init_Commands();

	DebugString("Game Init Completed.\n");

	return(0);
}


/// <summary>
/// Handles the messages for the rules file choice dialog.
/// This routine lists the name of every rules file that was found, and ends the dialog
/// with the index of the one that the player settled upon.
/// </summary>
/// <remarks>The dialog must be created with the vector of rules files as its parameter.</remarks>
static INT_PTR CALLBACK Rules_Choice_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
	char buffer[128];

	switch (message) {
		case WM_INITDIALOG: {
			Center_Window_Within_Window(window);

			DynamicVectorClass<CCINIClass*> * rules;
			rules = (DynamicVectorClass<CCINIClass*> *)lparam;

			HWND list = GetDlgItem(window, IDC_RULES_LIST);

			for (int index = 0; index < rules->Count(); index++) {
				(*rules)[index]->Get_String("General", "Name", "", buffer, sizeof(buffer));
				ListBox_AddString(list, buffer);
			}
			ListBox_SetCurSel(list, 0);
		}
		break;

		case WM_HELP:
			On_WM_HELP(lparam);
			break;

		case WM_CONTEXTMENU:
			On_WM_CONTEXTMENU(wparam);
			break;

		case WM_MOVING:
			return(On_WM_MOVING(window, wparam, lparam));

		case WM_COMMAND:
			switch (LOWORD(wparam)) {
				case IDCANCEL:
				case IDC_RULES_OK:
					if (HIWORD(wparam) == BN_CLICKED) {
						HWND list = GetDlgItem(window, IDC_RULES_LIST);
						EndDialog(window, ListBox_GetCurSel(list));
						DestroyWindow(window);
					}
					break;
			}
			break;
	}

	return(0);
}


/// <summary>
/// Reads the campaign definitions out of the battle control files.
/// This routine gathers every battle file it can find, along with the expansion's own,
/// so that added campaigns show up in the list beside the ones that shipped.
/// </summary>
void Init_Campaigns(void)
{
	bool found = false;

	for (std::string const & name : Search_Files("BATTLE*.INI")) {
		CCFileClass file(name.c_str());
		CCINIClass * ini = new CCINIClass;
		ini->Load(file, false);

		if (stricmp(name.c_str(), "BATTLE.INI") == 0) {
			found = true;
		}

		Read_Battle_INI(*ini);
		delete ini;
	}

	if (!found) {
		CCFileClass file("BATTLE.INI");
		CCINIClass * ini = new CCINIClass;

		if (ini != NULL) {
			ini->Load(file, false);
			Read_Battle_INI(*ini);
			delete ini;
		}
	}

	CCFileClass file("BATTLEFS.INI");
	if (file.Is_Available() == true) {
		CCINIClass * ini = new CCINIClass;

		if (ini != NULL) {
			ini->Load(file, false);
			Read_Battle_INI(*ini);
			delete ini;
		}
	}
}


/// <summary>
/// Reads the countries and the sides they belong to from the rules, so a house's side is
/// known before anything asks for it.
/// </summary>
void Prepare_Side_Roster(void)
{
	Rule->Do_HouseTypes(*RuleINI);
	Rule->Do_Sides(*RuleINI);

	for (int index = 0; index < HouseTypes.Count(); index++) {
		HouseTypes[index]->Read_INI(*RuleINI);
	}
}


/// <summary>
/// Can this campaign be played with the addons that are enabled?
/// A base game campaign is offered only when no addon is running, and an addon's own
/// campaign only when that particular addon is running.
/// </summary>
/// <param name="campaign">The campaign to be tested.</param>
/// <returns>bool; Is the campaign available for the player to select?</returns>
static bool Campaign_Available(CampaignClass * campaign)
{
	if (Addon_Enabled(ADDON_ANY) == true) {
		if (campaign->RequiredAddon == ADDON_BASE_GAME) {
			return(false);
		}
		if (Addon_Enabled((AddonType)campaign->RequiredAddon)) {
			return(true);
		}
		return(false);
	}

	if (campaign->RequiredAddon == ADDON_BASE_GAME) {
		return(true);
	}

	return(false);
}


/// <summary>
/// Handles the messages for the campaign choice dialog.
/// This routine lists the campaigns that the player is entitled to play, drives the
/// difficulty slider, and leaves the choice where Choose_Campaign will collect it.
/// </summary>
static INT_PTR CALLBACK Campaign_Choice_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
	HWND item;
	struct ChooseCampaignStruct * state;

	INT_PTR rc;
	rc = OwnerDraw::Default_Dialog_Proc(window, message, wparam, lparam);

	if (rc) {
		return(rc);
	}

	switch (message) {

		case WM_INITDIALOG:
			item = GetDlgItem(window, IDC_LIST);

			if (item != NULL) {
				DebugString("Initializing Choose_Campaign() Dialog.\n");
				for (int index = 0; index < Campaigns.Count(); index++) {
					CampaignClass * campaign = Campaigns[index];

					if (!Campaign_Available(campaign)) {
						DebugString("\tSkipping Campaign [%d] - %s\n", index, campaign->Description);
						continue;
					}

					DebugString("\tAdding Campaign [%d] - %s\n", index, campaign->Description);
					int pos = ListBox_AddString(item, campaign->Description);
					ListBox_SetItemData(item, pos, index);
				}

				ListBox_SetCurSel(item, 0);
			}

			item = GetDlgItem(window, IDC_DIFFICULTY_SLIDER);

			if (item != NULL) {
				SendMessage(item, OD_TRACKNUMBERS, 0, 0);
				Slider_SetRange(item, 0,2);
				Slider_SetPos(item, Options.Difficulty);
			}
			break;

		case WM_COMMAND:
			switch (LOWORD(wparam)) {
				case IDOK:
					if (HIWORD(wparam) == BN_CLICKED) {
						state = (ChooseCampaignStruct *)GetWindowLongPtr(window, DWLP_USER);

						if (state != NULL) {
							item = GetDlgItem(window, IDC_LIST);

							if (item != NULL) {
								int pos = ListBox_GetCurSel(item);
								state->ChosenCampaign = (CampaignType)ListBox_GetItemData(item, pos);
								state->ChoiceMade = true;
							}
						}

						item = GetDlgItem(window, IDC_DIFFICULTY_SLIDER);

						if (item != NULL) {
							Options.Difficulty = Slider_GetPos(item);
						}
					}
					break;

				case IDCANCEL:
					if (HIWORD(wparam) == BN_CLICKED) {
						state = (ChooseCampaignStruct *)GetWindowLongPtr(window, DWLP_USER);

						if (state != NULL) {
							state->ChosenCampaign = CAMPAIGN_NONE;
							state->ChoiceMade = true;
						}
					}

					break;
			}
			break;

		case WM_HSCROLL: {
			int diff = HIWORD(wparam);
			int stringID = 0;

			if ((HWND)lparam == GetDlgItem(window, IDC_DIFFICULTY_SLIDER)) {
				stringID = GameDifficultyNames[diff];
				item = GetDlgItem(window, IDC_DIFFICULTY_LABEL);
				Static_SetText(item, Fetch_String(stringID));
			}
			break;
		}

		default:
			break;
	}

	return(FALSE);
}


/// <summary>
/// Asks the player which campaign to play.
/// This routine reads the campaign list first if that has not already happened, and then
/// runs the campaign dialog until the player either commits or backs out.
/// </summary>
/// <returns>Returns with the campaign chosen, or CAMPAIGN_NONE if the player backed out.</returns>
// A campaign the front-end shell has already chosen, consumed by the next Choose_Campaign.
static CampaignType _PreselectedCampaign = CAMPAIGN_NONE;


/// <summary>
/// Makes the next campaign start use this campaign without asking the player.
/// </summary>
void Preselect_Campaign(int campaign)
{
	_PreselectedCampaign = (CampaignType)campaign;
}


// A mission the campaign page asked to be played again: waiting to start, being played, and
// just ended. Only one of the three holds at a time.
static bool _ReplayPending = false;
static bool _ReplayActive = false;
static int _ReplayReturned = -1;
static int _ReplayCampaign = -1;
static int _ReplayNumber = 1;
static int _ReplayDifficulty = 1;

// The map selection stage to carry on from when the mission is the campaign's own next one
// rather than a replay; -1 for a replay.
static int _ReplayStage = -1;

// The movies that lead into the mission, played ahead of it; empty where there are none.
static char _ReplayLeadIn[2][_MAX_FNAME + _MAX_EXT] = {"", ""};
static char _ReplayScenario[_MAX_FNAME + _MAX_EXT] = "";


/// <summary>
/// Makes the next campaign start a replay of one completed mission instead of the campaign's
/// opening mission. The campaign itself is preselected as well, so nothing is asked.
/// </summary>
/// <param name="number">The mission's number within its campaign, from 1.</param>
/// <param name="difficulty">How hard to play it: 0 easy, 1 normal, 2 hard.</param>
void Preselect_Mission_Replay(int campaign, char const * scenario_name, int number, int difficulty)
{
	if (scenario_name == NULL || scenario_name[0] == '\0' || campaign < 0) {
		return;
	}

	Preselect_Campaign(campaign);
	_ReplayPending = true;
	_ReplayStage = -1;
	_ReplayLeadIn[0][0] = '\0';
	_ReplayLeadIn[1][0] = '\0';
	_ReplayCampaign = campaign;
	_ReplayNumber = number > 0 ? number : 1;
	_ReplayDifficulty = difficulty < 0 ? 0 : (difficulty >= DIFF_COUNT ? DIFF_COUNT - 1 : difficulty);
	strncpy(_ReplayScenario, scenario_name, sizeof(_ReplayScenario) - 1);
	_ReplayScenario[sizeof(_ReplayScenario) - 1] = '\0';
}


/// <summary>
/// Makes the next campaign start pick the campaign up at the mission named, won before or not.
/// It starts like a one-off replay does, but it is the campaign proper: it leads on to the next
/// mission when won, from the map selection stage given.
/// </summary>
void Preselect_Mission_Continue(int campaign, char const * scenario_name, int number, int difficulty, int stage)
{
	Preselect_Mission_Replay(campaign, scenario_name, number, difficulty);
	if (_ReplayPending) {
		_ReplayStage = stage < 0 ? 0 : stage;
	}
}


/// <summary>
/// Names the movies that lead into the mission preselected, for the start to play ahead of it.
/// </summary>
void Preselect_Mission_Lead_In(char const * first, char const * second)
{
	char const * const names[2] = {first, second};
	for (int index = 0; index < 2; index++) {
		strncpy(_ReplayLeadIn[index], names[index] != NULL ? names[index] : "", sizeof(_ReplayLeadIn[index]) - 1);
		_ReplayLeadIn[index][sizeof(_ReplayLeadIn[index]) - 1] = '\0';
	}
}


/// <summary>
/// Is the mission being played a one-off from the campaign page (one the campaign map has no
/// place for)? Such a mission ends back at the menu whether it is won or lost, and never moves
/// the campaign on.
/// </summary>
bool Mission_Replay_Active(void)
{
	return(_ReplayActive && _ReplayStage < 0);
}


/// <summary>
/// Sets whether the game in play is a replay, for a game brought back from a save: a save made
/// during a replay is still one, and any other save is not.
/// </summary>
void Mission_Replay_Restore(bool active)
{
	_ReplayActive = active;
	_ReplayPending = false;
	_ReplayStage = -1;
	if (active && Scen != NULL) {
		_ReplayCampaign = (int)Scen->Campaign;
	}
}


/// <summary>
/// Did the game just return to the menus from a replayed mission? Answers once, with the
/// campaign the mission belongs to, so the menu can open on that campaign's mission list.
/// </summary>
bool Mission_Replay_Returned(int & campaign)
{
	if (_ReplayReturned < 0) {
		return(false);
	}

	campaign = _ReplayReturned;
	_ReplayReturned = -1;
	return(true);
}


/// <summary>
/// Test only (viewdiag.cpp ReplayAdvanceProbe): applies the pending mission-record preselection to
/// the active scenario the way Select_Game and Start_Scenario do, so a bench run can win the mission
/// and exercise Do_Win's advance to the next mission.
/// </summary>
void Mission_Replay_Bench_Apply(void)
{
	if (Scen == NULL) {
		return;
	}
	_ReplayActive = _ReplayPending && (int)Scen->Campaign == _ReplayCampaign;
	_ReplayPending = false;
	if (_ReplayActive) {
		Scen->Scenario = _ReplayNumber;
	}
	Scen->IsOneTimeOnly = Session.Type == GAME_NORMAL && Scen->Campaign != CAMPAIGN_NONE && Mission_Replay_Active();
	if (_ReplayActive && _ReplayStage >= 0) {
		Scen->Stage = (unsigned short)_ReplayStage;
		Environment.Stage = (unsigned short)_ReplayStage;
		_ReplayActive = false;
		_ReplayStage = -1;
	}
}


static CampaignType Choose_Campaign(void)
{
	if (_PreselectedCampaign != CAMPAIGN_NONE) {
		CampaignType chosen = _PreselectedCampaign;
		_PreselectedCampaign = CAMPAIGN_NONE;
		return(chosen);
	}

	HWND dialog;
	struct ChooseCampaignStruct state;

	state.ChoiceMade = false;
	state.ChosenCampaign = CAMPAIGN_NONE;

	if (Campaigns.Count() == 0) {
		Init_Campaigns();

		if (Campaigns.Count() == 0) {
			return(CAMPAIGN_NONE);
		}
	}

	dialog = OwnerDraw::Begin_Dialog(IDD_CAMPAIGN, (DLGPROC) Campaign_Choice_Dialog_Proc);

	if (dialog != NULL) {
		SetWindowLongPtr(dialog, DWLP_USER, (LONG_PTR)&state);

		OwnerDraw::Move_Dialog(dialog, -1, (HiddenSurface->Get_Height() - 400) / 2 + 147);
		OwnerDraw::Display_Dialog(dialog);

		while (state.ChoiceMade == false) {
			if (OwnerDraw::Dialog_Message_Handler() == true) {
				break;
			}
			Title_Screen_Restore();
		}

		OwnerDraw::End_Dialog(dialog);
	}

	return(state.ChosenCampaign);
}


/// <summary>
/// Loads the rules and the art control files.
/// This routine gathers every rules file it can find and, should there be more than one,
/// asks the player which of them to play with. It then loads the art, expansion, AI and
/// language override files, and seeds the multiplayer defaults from the rules just read.
/// </summary>
/// <returns>bool; Were the rules loaded successfully?</returns>
static void Init_VoxMeta(void)
{
	VoxMeta::Global().Clear();
	CCFileClass file("VOXMETA.INI");
	if (!file.Is_Available()) {
		DebugString("VOXMETA.INI not found; voxel-free fallback metadata disabled.\n");
		return;
	}
	CCINIClass ini;
	if (!ini.Load(file, false)) {
		DebugString("Failed to load VOXMETA.INI; voxel-free fallback metadata disabled.\n");
		return;
	}
	for (auto const & sec : ini.SectionList) {
		if (!sec || sec->Section.empty()) {
			continue;
		}
		VoxMeta::Entry entry;
		for (auto const & ent : sec->EntryList) {
			if (!ent || ent->Entry.empty()) {
				continue;
			}
			VoxMeta::Apply_Key_Value(entry, ent->Entry, ent->Value);
		}
		VoxMeta::Global().Set(sec->Section, entry);
	}
	DebugString("Loaded VOXMETA.INI (%zu entries).\n", VoxMeta::Global().Size());
}


static bool Init_Rules(void)
{
	DynamicVectorClass<CCINIClass*> Rules;

	bool found = false;

	for (std::string const & name : Search_Files("RULE*.INI")) {
		CCFileClass file(name.c_str());
		CCINIClass * rule = new CCINIClass;

		rule->Load(file, false);

		if (stricmp(name.c_str(), "RULES.INI") == 0) {
			found = true;
			Rules.Add_Head(rule);
		} else {
			Rules.Add(rule);
		}
	}

	if (!found) {
		CCFileClass file("RULES.INI");
		CCINIClass * rule = new CCINIClass;
		rule->Load(file, false);
		Rules.Add_Head(rule);
	}

	assert(Rules.Count() > 0);

	if (Rules.Count() <= 0) {
		return(false);
	}

	CCFileClass art_file("ART.INI");

	if (!ArtINI.Load(art_file, false)) {
		DebugString("Failed to load ART.INI!\n");
		return(false);
	}

	CCINIClass art_ini;
	CCFileClass art_fs_file("ARTFS.INI");

	if (art_fs_file.Is_Available() == true) {
		art_ini.Load(art_fs_file, false);
	}

	if (Addon_Installed(ADDON_FIRESTORM)) {
		CCFileClass rules_fs_file("FIRESTRM.INI");
		if (rules_fs_file.Is_Available() == true) {
			CCINIClass rule_fs;
			if (!FSRuleINI.Load(rules_fs_file, false)) {
				DebugString("Failed to load FIRESTRM.INI!\n");
				return(false);
			}
		}
	}

	if (Rules.Count() == 1) {
		RuleINI = Rules[0];
	} else {
		MouseCursor->Release_Mouse();
		int rules_choice = DialogBoxParam(ProgramInstance, MAKEINTRESOURCE(IDD_RULES_CHOICE), MainWindow, (DLGPROC)Rules_Choice_Dialog_Proc, (LPARAM)&Rules);
		MouseCursor->Capture_Mouse();

		if (rules_choice == -1) {
			rules_choice = 0;
		}

		RuleINI = Rules[rules_choice];
	}

	CCFileClass yr_file("YRPARITY.INI");
	if (!yr_file.Is_Available()) {
		yr_file.Set_Name("YRPARITY_COMPLETE.INI");
	}
	if (yr_file.Is_Available()) {
		RuleINI->Load(yr_file, false);
		ArtINI.Load(yr_file, false);
	}
	Rulesets::Capture_Base();
	GameModes::Load();

	Rule->Color_Schemes(*RuleINI);
	Rule->Do_Movies(ArtINI);
	Rule->Do_Movies(art_ini);
	Rule->Audio_Visual_Rules(*RuleINI);
	Rule->MPlayer(*RuleINI);

	Session.Options.UnitCount = Rule->MPUnitCount;
	BuildLevel = Rule->MPBuildLevel;
	Session.Options.Credits = Rule->MPMoney;
	Session.Options.FogOfWar = false;
	Session.Options.Shroud = true;
	Session.Options.Weather = true;
	Session.Options.SupportPowers = true;
	Session.Options.MultipleQueues = true;
	Session.Options.ShrinkingZone = true;
	Session.Options.FriendlyFire = true;
	Session.Options.SharedCredits = false;
	Session.Options.AmbientTrains = true;
	Session.Options.UrbanCivilians = true;
	Session.Options.BridgeDestruction = Rule->IsMPBridgeDestruction;
	Session.Options.Goodies = Rule->IsMPCrates;
	Session.Options.Bases = Rule->IsMPBasesOn;
	Session.Options.CTF = Rule->IsMPCaptureTheFlag;
	Session.Options.AIPlayers = 0;
	Session.Options.AIDifficulty = DIFF_NORMAL;

	CCFileClass lang_file("LANGRULE.INI");
	bool const lang_available = lang_file.Is_Available() == true;
	if (lang_available) {
		CCINIClass lang_ini;
		int const load_result = lang_ini.Load(lang_file, LangRulesLoad::USE_DIGEST_CHECK);
		LangRulesLoad::Outcome const outcome = LangRulesLoad::Evaluate_Load(lang_available, load_result);
		if (LangRulesLoad::Should_Apply(outcome)) {
			Rule->Addition(lang_ini);
		} else {
			DebugString("Init_Rules: ignoring malformed LANGRULE.INI (Load=%d)\n", load_result);
		}
	}

	for (int index = 0; index < Rules.Count(); index++) {
		if (Rules[index] != RuleINI) {
			delete Rules[index];
		}
	}

	CCFileClass ai_file("AI.INI");
	AIINI.Load(ai_file, true);

	if (Addon_Installed(ADDON_FIRESTORM)) {
		CCFileClass ai_fs_file("AIFS.INI");
		if (ai_fs_file.Is_Available() == true) {
			CCINIClass ai_fs_ini;
			if (!FSAIINI.Load(ai_fs_file, false)) {
				DebugString("Failed to load AIFS.INI!\n");
				return(false);
			}
		}
	}

	return(true);
}


/***********************************************************************************************
 * Select_Game -- The game's main menu                                                         *
 *                                                                                             *
 * INPUT:                                                                                      *
 *    fade     if true, will fade the palette in gradually                                     *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *    none.                                                                                    *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *    none.                                                                                    *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/05/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
bool Select_Game(bool )
{
	bool gameloaded;				// Has the game been loaded from the menu?
	int selection;					// the default selection
	bool process;					// false = break out of while loop

	static int protocol = -1;

	/// RA2 calls this here, bugfix?
	//Theme.Play_Song(Fetch_Main_Menu_Theme());

	Show_Mouse();

restart:
	LivePlay::End();
	gameloaded = false;
	process = true;

	// A replayed mission has ended by the time the menus are back; the menu is told once.
	if (Mission_Replay_Active()) {
		_ReplayReturned = _ReplayCampaign;
	}
	_ReplayActive = false;

	/*
	**	[Re]set any globals that need it, in preparation for a new scenario
	*/
	GameActive = true;
	Options.GameSpeed = Options_Own_Game_Speed();
	Clear_Active_Playthrough_Run();
	PlayerPtr = NULL;
	UIControls.Clear_Side_Overrides();
	DoList.clear();
	OutList.clear();
	Frame = 0;
	Scen->MissionTimer = 0;
	Scen->MissionTimer.Stop();
	Scen->CDifficulty = DIFF_NORMAL;
	Scen->Difficulty = DIFF_NORMAL;
	PlayerWins = false;
	PlayerLoses = false;
	PlayerRestarts = false;
	PlayerAborts = false;
	Session.ObiWan = false;
	Session.AIOnly = false;
#ifdef _DEBUG
	Debug_Unshroud = false;
#endif
	Map.Set_Cursor_Shape(NULL);
	Map.PendingObjectPtr = 0;
	Map.PendingObject = 0;
	Map.PendingHouse = HOUSE_NONE;

	Session.ProcessTicks = 0;
	Session.ProcessFrames = 0;
	Session.DesiredFrameRate = 30;
	NewMaxAheadFrame1 = 0;
	NewMaxAheadFrame2 = 0;

	/*
	**	Init multiplayer game scores.  Let Wins accumulate; just init the current
	**	Kills for this game.  Kills of -1 means this player didn't play this round.
	*/
	for (int i = 0; i < MAX_MULTI_NAMES; i++) {
		Session.Score[i].Kills[Session.CurGame] = -1;
	}

	/*
	**	Set default mouse shape
	*/
	Map.Set_Default_Mouse(MOUSE_NORMAL, false);

	if (ToolTips != NULL) {
		ToolTips->Activate(false);
	}

	/*
	**	If the last game we played was a multiplayer game, jump right to that
	**	menu by pre-setting 'selection'.
	*/
	if (Shell_Live_Play_Page()) {
		Session.Type = GAME_SKIRMISH;
		selection = SEL_MULTIPLAYER_GAME;
	} else if (Session.Type == GAME_NORMAL) {
		selection = SEL_NONE;
	} else if (Session.IsWDT) {
		if (!WDT_Is_Allowed() || !WDT_Play_Next_Battle(false)) {
			Session.Type = GAME_NORMAL;
			Session.IsWDT = false;
			Session.Options.AllowMCV = true;
			Session.Options.AllowSuperweapons = true;
			selection = SEL_NONE;
		} else {
			selection = SEL_MULTIPLAYER_GAME;
		}
	} else {
		selection = SEL_MULTIPLAYER_GAME;
	}

	/*
	**	Main menu processing; only do this if we're not in editor mode.
	*/
	if (!Debug_Map) {

		/*
		**	Menu selection processing loop
		*/
		if (!_MenuIntroPending || selection != SEL_NONE) {
			Theme.Play_Song(Fetch_Menu_Theme(selection == SEL_MULTIPLAYER_GAME));
		}

		/*
		**	If we're playing back a recording, load all pertinent values & skip
		**	the menu loop.  Hide the now-useless mouse pointer.
		*/
		if (Session.Play && Session.RecordFile.Is_Available()) {
			if (Session.RecordFile.Open(FileClass::READ)) {
				if (Load_Recording_Values(Session.RecordFile)) {
					process = false;
					Theme.Stop(true);
				} else {
					Session.RecordFile.Close();
					Session.Play = false;
					Session.Attract = false;
				}
			} else {
				Session.Play = false;
			}
		}

		/*
		 * A launch replaces the menu once. An ended match or a refusal answers false, so the
		 * process exits and the client sees it go.
		 */
		if (Spawner_Is_Requested()) {
			if (!Spawner_Prepare(gameloaded)) {
				return(false);
			}
			process = false;
			Theme.Stop(true);
		}

		while (process) {

			/*
			**	Display menu and fetch selection from player.
			*/
			Enter_Menu_Display_Mode();

			if (PacketTransport) {
				Ipx.Shutdown();
			}

			if ((selection == SEL_NONE) && !Debug_ForceScenario) {
				if (Get_New_Menu()->MixFile) {
					selection = New_Main_Menu();
				} else {
					selection = Main_Menu(ATTRACT_MODE_TIMEOUT);
				}
			}

			if (Debug_ForceScenario) {
				selection = SEL_CAMPAIGN_GAME;
			}

			Call_Back();

			switch (selection) {

				case SEL_NEW_SCENARIO:
					new (&Environment) EnvironmentClass;
					Expansion_Dialog();
					Theme.Stop(true);
					Session.Type = GAME_NORMAL;
					process = false;
					break;

				/*
				 * SEL_CAMPAIGN_GAME: Play the game
				 */
				case SEL_CAMPAIGN_GAME: {
					new (&Environment) EnvironmentClass;

					Scen->Campaign = Choose_Campaign();
					if (Scen->Campaign == CAMPAIGN_NONE) {
						_ReplayPending = false;
						process = true;
						selection = SEL_NONE;
						break;
					}

					// A replay starts at the mission asked for; a campaign at its first, whatever
					// mission the last game left off on.
					_ReplayActive = _ReplayPending && (int)Scen->Campaign == _ReplayCampaign;
					_ReplayPending = false;
					Scen->Scenario = _ReplayActive ? _ReplayNumber : 1;

					Theme.Stop(true);

					int timeout = (TickCount + 5 * TIMER_SECOND);

					while (Theme.Still_Playing() && (timeout > TickCount)) {
						Call_Back();
					}

					Theme.Stop();
					Session.Type = GAME_NORMAL;
					process = false;
					break;
				}

				/*
				**	Load a saved game.
				*/
				case SEL_LOAD_GAME:
					if (LoadOptionsClass().Load()) {
						Shell_Menu_Return_To_Campaign(false);
						Theme.Stop();
						process = false;
						gameloaded = true;
					} else {
						UIControls.Clear_Side_Overrides();
						selection = SEL_NONE;
					}

					break;

				/*
				**	SEL_MULTIPLAYER_GAME: set 'Session.Type' to network play.
				*/
				case SEL_MULTIPLAYER_GAME: {
						if (!_NewMenuSettingsPrepared) {
							Session.Read_MultiPlayer_Settings();

							for (int house = 0; house < HouseTypes.Count(); house++) {
								HouseTypes[house]->Read_INI(*RuleINI);
							}
						}
						_NewMenuSettingsPrepared = false;

						Session.Suspended = 0;

						switch (Session.Type) {
							/*
							**	If 'Session.Type' isn't already set up for a multiplayer game,
							**	we must prompt the user for which type of multiplayer game
							**	they want.
							*/
						case GAME_NORMAL:
							if (Get_New_Menu()->MixFile == NULL) {
								Session.Type = Select_MPlayer_Game();
								Session.IsWDT = false;
								Session.Options.AllowMCV = true;
								Session.Options.AllowSuperweapons = true;
								if (Session.Type == GAME_NORMAL) {
									selection = SEL_NONE;
								}
								if (Session.Type == GAME_SKIRMISH) {
									continue;
								}
							} else {
								selection = SEL_NONE;
								continue;
							}
							break;

						case GAME_SKIRMISH:
							if (!Session.IsWDT && !Skirmish_Mode_Dialog()) {
								Session.Type = GAME_NORMAL;
								selection = SEL_NONE;
							} else {
								int mission_diff = -1;
								if (Shell_Live_Play_Page() && Shell_Live_Play_Mission(mission_diff)) {
									Session.Type = GAME_NORMAL;
								}
							}
							break;

						}
					}
					switch (Session.Type) {
						case GAME_NORMAL:
							if (LivePlay::Pending()) {
								Theme.Stop(true);
								process = false;
							}
							break;

						/*
						**	Internet
						*/
						case GAME_INTERNET:
						case GAME_SKIRMISH:
							Theme.Stop(true);
							process = false;
							break;

						/*
						**	Network: start a new local network game.
						*/
						case GAME_IPX: {
							Cheat_Disable();
							Session.Type = GAME_IPX;
							Session.CommProtocol = COMM_PROTOCOL_MULTI_E_COMP;

							Ipx.Configure_LAN();

							/*
							**	Init network system & remote-connect
							*/
							Draw_Menu_Background();

							if (Net2Init_Network() && Net2Remote_Connect()) {
								process = false;
								Theme.Stop(true);
							} else {
								// user hit cancel, or init failed
								Session.Type = GAME_NORMAL;
								selection = SEL_NONE;

								Ipx.Shutdown();
							}
						}
						break;
					}
					break;

				/*
				**	Play a VQ
				*/
				case SEL_INTRO:
					Theme.Stop();
					if (Debug_Flag) {
						Play_Intro(Debug_Flag);
					} else {
						Play_Menu_Intros();
						Clear_Option(OPTION_PLAY_FROM_MIXFILE);
						Play_Movie("SIZZLE1.VQA");
						Set_Option(OPTION_PLAY_FROM_MIXFILE);
					}
					Theme.Queue_Song(Fetch_Main_Menu_Theme());
					selection = SEL_NONE;
					break;

				case SEL_OPTIONS:
					selection = SEL_NONE;
					Main_Options_Dialog();
					break;

				case SEL_VERSION: {
					selection = SEL_NONE;
					Version_Dialog();
					break;
				}

				case SEL_VIEW_CREDITS: {
						selection = SEL_NONE;
						Show_Who_Was_Responsible();
						Theme.Queue_Song(Fetch_Main_Menu_Theme());
					}
					break;

				/*
				**	Exit to DOS.
				*/
				case SEL_EXIT: {
						if (UpdateService::Instance().Is_Exit_Requested()) {
							Theme.Stop();
							return(false);
						}

						Theme.Stop(true);

						int timeout = (TickCount + 50 * TIMER_SECOND);

						while (Theme.Still_Playing() && Is_Speaking() && (timeout > TickCount)) {
							Call_Back();
						}

						Theme.Stop();

						return(false);
					}

				/*
				**	Display the hall of fame.
				*/
				case SEL_FAME:
					break;

				case SEL_TIMEOUT: {
						if (Session.Attract && Session.RecordFile.Is_Available()) {
							Session.Play = true;

							if (Session.RecordFile.Open(FileClass::READ)) {
								if (Load_Recording_Values(Session.RecordFile)) {
									process = false;
									Theme.Stop(true);
								} else {
									Session.RecordFile.Close();
									Session.Play = false;
									Session.Attract = false;
									selection = SEL_NONE;
								}
							} else {
								Session.Play = false;
								selection = SEL_NONE;
							}
						} else {
							selection = SEL_NONE;
						}
					}
					break;

				default:
					break;
			}
		}
	} else {

		/*
		** For Debug_Map (editor) mode to load scenario
		*/
		//Scen.Set_Scenario_Name("SCG01EA.INI");
	}

	/*
	**	Don't carry stray keystrokes into game.
	*/
	Keyboard->Clear();
	SaveManager.Reset_Multiplayer_Save_State();

	/*
	 * Menus rendered at 640 by 400; restore the configured play size before the mission
	 * loads so the tactical view and surfaces match ScreenWidth by ScreenHeight.
	 */
	Enter_Play_Display_Mode();

	/*
	**	Initialize the random number generator(s)
	*/
	Init_Random();

	/*
	**	Load the scenario.
	*/
	if (!gameloaded && !Session.LoadGame) {
		DebugString("About to load a %d player game.\n",Session.Players.Count());

		// A loaded World Domination battle leaves its MCV and superweapon rules in the session
		// options; a new match that is not one starts with both allowed.
		if (!Session.IsWDT) {
			Session.Options.AllowMCV = true;
			Session.Options.AllowSuperweapons = true;
		}

		// The menu's lobbies send neither of these two, so every machine starts a match set up there with the same values.
		if (!Spawner_Is_Active() && !Session.Play) {
			Session.Options.BuildOffAlly = false;
			Session.Options.AITakeover = true;
			if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
				Session.Options.AmbientTrains = true;
				Session.Options.UrbanCivilians = true;
			}
		}

		/*
		**	Start_Scenario() changes the palette; so, fade out & clear the screen
		**	before calling it.
		*/
		Hide_Mouse();

		if (selection != SEL_CAMPAIGN_GAME) {
			HiddenSurface->Fill(0);
			Update_Visible_Surface(HiddenSurface);
		}

		Show_Mouse();

		if (Session.Type != GAME_NORMAL && Session.Players.Count() > 0) {
			int const forced = GameModes::Forced_House_Type();
			int side = forced >= 0 ? forced : Session.Players[0]->Player.House;
			// A seat that watches has no side until Assign_Houses gives it one.
			if (side < 0 || side >= HouseTypes.Count()) {
				side = Session.House;
			}
			Session.PlayerIsGDI = side >= 0 && side < HouseTypes.Count() && stricmp(HouseTypes[side]->Name(), "GDI") == 0;
		}

		// The menu sets the difficulty pair on every path but a client launch, which chose it.
		if (!Spawner_Is_Active()) {
			Session.CampaignDifficulty = (DiffType)Options.Difficulty;
			Session.CampaignCDifficulty = Computer_Handicap(Options.Difficulty);
		}

		int live_mission_diff = -1;
		if (LivePlay::Pending() && Session.Type == GAME_NORMAL && Shell_Live_Play_Mission(live_mission_diff)) {
			Session.CampaignDifficulty = (DiffType)std::clamp(live_mission_diff, 0, DIFF_COUNT - 1);
			Session.CampaignCDifficulty = Computer_Handicap(Session.CampaignDifficulty);
			Scen->Campaign = CAMPAIGN_NONE;
			Scen->Scenario = 1;
			new (&Environment) EnvironmentClass;
			_ReplayActive = false;
			_ReplayPending = false;
		}

		// A replayed mission is played on the difficulty picked for it, which leaves the
		// player's own difficulty setting as it was.
		bool const replaying = _ReplayActive && selection == SEL_CAMPAIGN_GAME && Session.Type == GAME_NORMAL && !Session.Play && !Spawner_Is_Active() && !Debug_ForceScenario;
		if (replaying) {
			Session.CampaignDifficulty = (DiffType)_ReplayDifficulty;
			Session.CampaignCDifficulty = Computer_Handicap(_ReplayDifficulty);
		} else {
			_ReplayActive = false;
		}

		if (Session.Type != GAME_NORMAL || LivePlay::Pending() || Debug_ForceScenario || Session.Play || Spawner_Is_Active()) {
			if (!Start_Scenario(Scen->ScenarioName, !Viewdiag_Active() && !LivePlay::Pending(), Spawner_Is_Active() ? Scen->Campaign : CAMPAIGN_NONE)) {
				if (Debug_Map) {
					return(false);
				} else {
					goto restart;
				}
			}
		} else {
			/*
			 * A mission started from the mission record opens the way it does when the campaign
			 * reaches it: on the movies that lead into it, which the mission before it plays on
			 * the way out. They are logged as they play, so the briefing that follows shows them
			 * and plays them again, along with the mission's own.
			 */
			if (replaying) {
				Movie_Log_Clear();
				for (int index = 0; index < 2; index++) {
					if (_ReplayLeadIn[index][0] != '\0') {
						Play_Movie(_ReplayLeadIn[index]);
					}
				}
			}

			if (replaying) {
				Shell_Load_Screen_Back("MISSIONS");
			} else {
				Shell_Load_Screen_Back("MAIN MENU");
			}
			bool const started = Start_Scenario(replaying ? _ReplayScenario : Campaigns[Scen->Campaign]->ScenarioName, true, Scen->Campaign);
			Shell_Load_Screen_Back(nullptr);
			if (!started) {
				// A player who left the briefing lands where the mission was started from: the
				// mission list when it was picked there, else the main menu.
				if (Start_Scenario_Went_Back() && replaying) {
					_ReplayReturned = _ReplayCampaign;
					_ReplayStage = -1;
				}
				_ReplayActive = false;
				if (Debug_Map) {
					return(false);
				} else {
					goto restart;
				}
			}

			// A campaign picked up at the mission it had reached carries on from that
			// mission's place on the campaign map. The stage is kept where a restarted
			// mission gets it back from, too. From here on it is the campaign as usual.
			if (replaying && _ReplayStage >= 0) {
				Scen->Stage = (unsigned short)_ReplayStage;
				Environment.Stage = (unsigned short)_ReplayStage;
				_ReplayActive = false;
				_ReplayStage = -1;
			}
		}

		// The mission read clears these, so a launch file's carried-over flags are set after it.
		if (Spawner_Is_Active() && Session.Type == GAME_NORMAL) {
			for (int index = 0; index < ARRAY_SIZE(Environment.Globals); index++) {
				Scen->Set_Global_Number(index, Environment.Globals[index]);
			}
		}

		/*
		**	Save initialization values if we're recording this game.
		*/
		if (Session.Record) {
			if (Session.RecordFile.Open(FileClass::WRITE)) {
				Save_Recording_Values(Session.RecordFile);
			} else {
				Session.Record = false;
			}
		}

		if (Special.IsFromInstall == true) {
			Show_Mouse();
		}

		Special.IsFromInstall = false;
	}

	DebugString("IsTGrowth = %d\n", Special.IsTGrowth);
	DebugString("IsTSpread = %d\n", Special.IsTSpread);

	if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH && !Session.Play) {
		Session.Create_Connections();
		Spawner_Announce_Master();
		SaveManager.Multiplayer_Saves_Begin_Match(gameloaded || Session.LoadGame);

		if (Session.Type == GAME_IPX) {
			Ipx.Set_Timing(std::max<unsigned>(TIMER_SECOND / 4, Ipx.Global_Response_Time() + 2), (unsigned int) -1, 10 * TIMER_SECOND);

			Ipx.Set_External_Timing(std::max<unsigned>(TIMER_SECOND, Ipx.Global_Response_Time() + 2), (unsigned int) -1, 10 * TIMER_SECOND);
		} else {
			if (Session.Type == GAME_INTERNET) {

				Ipx.Set_Timing(std::max<unsigned>(TIMER_SECOND, Ipx.Global_Response_Time() + 2), (unsigned int) -1, 10 * TIMER_SECOND);
			}
		}
	}

	/*
	**	Hide the SeenPage; force the map to render one frame.  The caller can
	**	then fade the palette in.
	**	(If we loaded a game, this step will fade out the title screen.  If we
	**	started a scenario, Start_Scenario() will have played a couple of VQ
	**	movies, which will have cleared the screen to black already.)
	*/
	Call_Back();
	Hide_Mouse();

	HiddenSurface->Fill(0);
	Update_Visible_Surface(HiddenSurface);
	Show_Mouse();
	LogicalSurface = HiddenSurface;
	Map.Override_Mouse_Shape(MOUSE_NO_MOVE);
	Map.Revert_Mouse_Shape();

	/*
	**	Sidebar is always active in hi-res.
	*/
	if (!Debug_Map) {
		Map.Activate(1);
	}

	Map.Flag_To_Redraw();
	Call_Back();

	Hide_Mouse();

	return(true);
}


/***********************************************************************************************
 * Play_Intro -- plays the introduction & logo movies                                          *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *    none.                                                                                    *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *    none.                                                                                    *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/06/1995 BRR : Created.                                                                 *
 *   05/08/1996 JLB : Modified for Red Alert and direction control.                            *
 *=============================================================================================*/
static void Play_Intro(bool sequenced)
{
	// Skip intro sequence immediately if disabled
	if (!ConfigINI.Get_Bool("Intro", "PlayIntro", false)) {
		return;
	}

	static VQType _counter = VQ_FIRST;

	//Keyboard->Clear();
	if (sequenced) {
		if (_counter <= VQ_FIRST) _counter = (VQType)Movies.Count();
		if (_counter == Movies.Count()) _counter--;
		//Hide_Mouse();
		//VisiblePage.Clear();
		//Show_Mouse();
		Play_Movie(VQType(_counter--), THEME_NONE);

//		Show_Mouse();
	} else {
		//Hide_Mouse();
		//VisiblePage.Clear();
		//Show_Mouse();
		//Play_Movie(VQ_TITLE, THEME_NONE, false);
	}
}


/***********************************************************************************************
 * Anim_Init -- Initialize the VQ animation control structure.                                 *
 *                                                                                             *
 *    VQ animations are controlled by a structure passed to the VQ player. This routine        *
 *    initializes the structure to values required by C&C.                                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Only need to call this routine once at the beginning of the game.               *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/20/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void Anim_Init(void)
{
	Initialize_Options();
	Set_Option(OPTION_PLAY_FROM_MIXFILE);
}


/***********************************************************************************************
 * Parse_Command_Line -- Parses the command line parameters.                                   *
 *                                                                                             *
 *    This routine should be called before the graphic mode is initialized. It examines the    *
 *    command line parameters and sets the appropriate globals. If there is an error, then     *
 *    it outputs a command summary and then returns false.                                     *
 *                                                                                             *
 * INPUT:   argc  -- The number of command line arguments.                                     *
 *                                                                                             *
 *          argv  -- Pointer to character string array that holds the individual arguments.    *
 *                                                                                             *
 * OUTPUT:  bool; Was the command line parsed successfully?                                    *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/18/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool Parse_Command_Line(int argc, char * argv[])
{
	/*
	**	Parse the command line and set globals to reflect the parameters
	**	passed in.
	*/
	//Whom = HOUSE_GOOD;
	Special.Init();

	Debug_Map = false;
#ifdef _DEBUG
	Debug_Unshroud = false;
#endif

	UpdateConfig::Global().Capture_Relaunch_Args(argc, argv);

	for (int index = 1; index < argc; index++) {
		if (UpdateConfig::Global().Try_Parse_Cli_Arg(index, argc, argv)) {
			continue;
		}
		if (CutscenePath::Try_Parse_Cli_Arg(CutscenePath::Global(), index, argc, argv)) {
			continue;
		}

		char arg_string[512];
		char * string = arg_string;		// Pointer to argument.

		// Quotes are dropped on the way in so a quoted argument matches like an unquoted one.
		char * dest = arg_string;
		for (char * src = argv[index]; *src != '\0' && dest < &arg_string[sizeof(arg_string) - 1]; src++) {
			if (*src != '"') {
				*dest++ = *src;
			}
		}
		*dest = '\0';

		// Matching is done on an upper case copy, so that an option carrying a directory
		// can still take it in the case it was written.
		char original[512];
		strcpy(original, arg_string);
		strupr(string);

		/*
		**	Print usage text only if requested.
		*/
		if (stricmp("/?", string) == 0 || stricmp("-?", string) == 0 || stricmp("-h", string) == 0 || stricmp("/h", string) == 0) {
			/*
			**	Unrecognized command line parameter... Display usage
			**	and then exit.
			*/
			puts(Fetch_String(TXT_OPTION_HELP_01));
			puts(Fetch_String(TXT_OPTION_HELP_02));
			puts(Fetch_String(TXT_OPTION_HELP_03));
			puts(Fetch_String(TXT_OPTION_HELP_04));
			puts(Fetch_String(TXT_OPTION_HELP_05));
			puts(Fetch_String(TXT_OPTION_HELP_06));
			return(false);
		}


		bool processed = true;
		int ob = Obfuscate(string);

#ifdef _DEBUG
		Debug_Playtest = true;
		Debug_Flag = true;
		FileErrorLog::Set_Diagnostic_Flags(Debug_Console, Debug_Flag);
#endif

		switch (ob) {

#ifdef _DEBUG
			case PARM_PLAYTEST:
				Debug_Playtest = true;
				break;
#endif

			/*
			**	Special flag - is C&C being run from the install program?
			*/
			case PARM_INSTALL:
				Special.IsFromInstall = true;
// If uncommented, will disable the <ESC> key during the first movie run.
//				BreakoutAllowed = false;
				break;

			default:
				processed = false;
				break;
		}
		if (processed) continue;


#ifdef _DEBUG
		/*
		**	Scenario Editor Mode
		*/
		if (stricmp(string, "-CHECKMAP") == 0) {
			Debug_Check_Map = true;
			continue;
		}

#endif

		if (strnicmp(string, "-DATADIR=", strlen("-DATADIR=")) == 0) {
			Set_Data_Directory(&original[strlen("-DATADIR=")]);
			continue;
		}

		if (strnicmp(string, "-USERDIR=", strlen("-USERDIR=")) == 0) {
			Set_User_Directory(&original[strlen("-USERDIR=")]);
			continue;
		}

		if (strnicmp(string, "-PROFILE=", strlen("-PROFILE=")) == 0) {
			Set_Profile_Request(&original[strlen("-PROFILE=")]);
			continue;
		}

		if (strnicmp(string, "-SHELLSHOT=", strlen("-SHELLSHOT=")) == 0) {
			Shell_Shot_Request(&original[strlen("-SHELLSHOT=")]);
			continue;
		}

		if (stricmp(string, "-DEVBENCH") == 0) {
			DevSuite::Set_Cli_Request(0, false);
			continue;
		}

		if (stricmp(string, "-DEVBENCHCTEST") == 0) {
			DevSuite::Set_Cli_Request(0, true);
			continue;
		}

		if (strnicmp(string, "-DEVBENCH=", strlen("-DEVBENCH=")) == 0) {
			int profile_filter = 0;
			bool run_ctest = false;
			if (!DevSuite::Parse_Profile_Token(&original[strlen("-DEVBENCH=")], profile_filter, run_ctest)) {
				DevSuite::Set_Cli_Request(-1, false);
			} else {
				DevSuite::Set_Cli_Request(profile_filter, run_ctest);
			}
			continue;
		}

		// A client asking the game to launch what SPAWN.INI describes.
		if (stricmp(string, "-SPAWN") == 0) {
			Spawner_Request();
			continue;
		}

		if (memcmp(string, "-TIME=", 6) == 0) {
			sscanf(&string[6], "%d", &TournamentTime);
		}

		if (strstr(string, "-MPDEBUG")) {
			Session.ShowInternetDebug = true;
		}

		/*
		**	Set the Net Stealth option
		*/
		if (strstr(string, "-STEALTH")) {
			Session.NetStealth = true;
			continue;
		}

		/*
		**	Allow "attract" mode
		*/
		if (strstr(string, "-ATTRACT")) {
			Session.Attract = true;
			continue;
		}

		if (isdigit(string[1])) {
			sscanf(string, "-%dX%d", &Options.ScreenWidth, &Options.ScreenHeight);
			continue;
		}

		/*
		**	Set screen to 640x480 instead of 640x400
		*/
		if (strcmp(string, "-480") == 0) {
			Options.ScreenHeight = 480;
			continue;
		}

		if (stricmp(string, "-WIN") == 0) {
			WindowedMode = true;
			continue;
		}

		/*
		 * Arms a deliberate fault; the mode decides where it is raised later.
		 */
		if (strnicmp(string, "-EXCEPTIONTEST=", strlen("-EXCEPTIONTEST=")) == 0) {
			Exception_Set_Test_Mode(string + strlen("-EXCEPTIONTEST="));
			continue;
		}

		/*
		 * Arms one deliberate checksum mismatch, so that the out-of-sync path can be
		 * exercised without waiting for a real desynchronization.
		 */
		if (strnicmp(string, "-DESYNCTEST=", strlen("-DESYNCTEST=")) == 0) {
			Session.ForceDesyncFrame = atoi(string + strlen("-DESYNCTEST="));
			continue;
		}
#ifdef _DEBUG
		/*
		**	Specify the random number seed (for debugging)
		*/
		if (strstr(string, "-SEED")) {
			CustomSeed = (unsigned short)(atoi(string + strlen("SEED")));
			continue;
		}
#endif

		/*
		**	Special command line control parsing.
		*/
		if (strnicmp(string, "-X", strlen("-O")) == 0) {
			string += strlen("-X");
			while (*string) {
				char code = *string++;
				switch (toupper(code)) {

#ifdef _DEBUG

					/*
					**	Monochrome debug screen enable.
					*/
					case 'M':
						MonoClass::Enable();
						break;

					/*
					**	Inert weapons -- no units take damage.
					*/
					case 'I':
						Special.IsInert = true;
						Debug_Inert = true;
						break;

					/*
					**	Hussled recharge timer.
					*/
					case 'H':
						Special.IsSpeedBuild = true;
						Debug_SpeedBuild = true;
						break;

					/*
					**	"Record" a multi-player game
					*/
					case 'X':
						Session.Record = 1;
						break;

					/*
					**	"Play Back" a multi-player game
					*/
					case 'Y':
						Session.Play = 1;
						break;

					/*
					**	Print lots of debug stuff about events & packets
					*/
					case 'P':
						Debug_Print_Events = true;
						break;
#endif

					/*
					 * Enable debug output to a console.
					 */
					case 'C':
						Debug_Console = true;
						FileErrorLog::Set_Diagnostic_Flags(Debug_Console, Debug_Flag);
						Debug_Init_Console();
						break;

					/*
					**	Quiet mode override control.
					*/
					case 'Q':
						Debug_Quiet = true;
						break;

					default:
						puts(Fetch_String(TXT_INVALID));
						return(false);
				}

			}

			continue;
		}
	}
	return(true);
}


/***************************************************************************
 * Init_Random -- Initializes the random-number generator                  *
 *                                                                         *
 * INPUT:                                                                  *
 *      none.                                                              *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none.                                                              *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   12/04/1995 BRR : Created.                                             *
 *=========================================================================*/
void Init_Random(void)
{
	DebugString("Init random number\n");
	/*
	**	Do nothing if we've loaded a multiplayer game, or we're playing back
	**	a recording; the random number generator is initialized by loading
	**	the game.
	*/
	if (Session.LoadGame) {
		return;
	}

	if (Session.Play) {
		Scen->RandomNumber = Seed;
		NonCriticalRandomNumber = Seed;
		DebugString("Seed is %08x\n", Seed);
		return;
	}

	/*
	**	Initialize the random number Seed.  For multiplayer, this will have been done
	**	in the connection dialogs.  For single-player games, AND if we're not playing
	**	back a recording, init the Seed to a random value.
	*/
	if (Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH) {

	#ifdef WIN32
		/*
		**	Gather some "random" bits from the system timer. Actually, only the
		**	low order millisecond bits are secure. The other bits could be
		**	easily guessed from the system clock (most clocks are fairly accurate
		**	and thus predictable).
		*/
		SYSTEMTIME t;
		GetSystemTime(&t);
		CryptRandom.Seed_Byte(t.wMilliseconds);
		CryptRandom.Seed_Bit(t.wSecond);
		CryptRandom.Seed_Bit(t.wSecond>>1);
		CryptRandom.Seed_Bit(t.wSecond>>2);
		CryptRandom.Seed_Bit(t.wSecond>>3);
		CryptRandom.Seed_Bit(t.wSecond>>4);
		CryptRandom.Seed_Bit(t.wMinute);
		CryptRandom.Seed_Bit(t.wMinute>>1);
		CryptRandom.Seed_Bit(t.wMinute>>2);
		CryptRandom.Seed_Bit(t.wMinute>>3);
		CryptRandom.Seed_Bit(t.wMinute>>4);
		CryptRandom.Seed_Bit(t.wHour);
		CryptRandom.Seed_Bit(t.wDay);
		CryptRandom.Seed_Bit(t.wDayOfWeek);
		CryptRandom.Seed_Bit(t.wMonth);
		CryptRandom.Seed_Bit(t.wYear);
	#else

		/*
		**	Gather some "random" bits from the DOS mode timer.
		*/
		struct timeb t;
		ftime(&t);
		CryptRandom.Seed_Byte(t.millitm);
		CryptRandom.Seed_Byte(t.time);
	#endif

		/*
		**	Set the optional user-specified seed
		*/
		if (CustomSeed != 0) {
			Seed = CustomSeed;
		} else {
			CryptRandom.Get(&Seed, sizeof(Seed));
			Seed = GetTickCount();
			//srand(time(NULL));
			//Seed = rand();
		}
	}

	/*
	**	Initialize the random-number generators
	*/
	DebugString("Seed is %08x\n", Seed);
	Scen->RandomNumber = Seed;
	NonCriticalRandomNumber = Seed;
}


/***********************************************************************************************
 * Load_Title_Page -- Load the background art for the title page.                              *
 *                                                                                             *
 *    This routine will load the background art in a machine independent format. There is      *
 *    different art required for the hi-res and lo-res versions of the game.                   *
 *                                                                                             *
 * INPUT:   visible  -- Should the title page art be copied to the visible page by this        *
 *                      routine?                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Be sure the mouse is hidden if the image is to be copied to the visible page.   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void Load_Title_Page(const char * name, bool visible)
{
	HiddenSurface->Fill(0);
	Load_Title_Screen(name, HiddenSurface, &CCPalette);
	if (visible)
		Update_Visible_Surface(HiddenSurface);
}


/***********************************************************************************************
 * Init_Color_Remaps -- Initialize the text remap tables.                                      *
 *                                                                                             *
 *    There are various color scheme remap tables that are dependant upon the color remap      *
 *    information embedded within the palette control file. This routine will fetch that       *
 *    data and build the text remap tables as indicated.                                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static void Init_Color_Remaps(void)
{
	GadgetClass::Set_Color_Scheme(DEFAULT_GADGET_SCHEME);
}


/***********************************************************************************************
 * Init_Heaps -- Initialize the game heaps and buffers.                                        *
 *                                                                                             *
 *    This routine will allocate the game heaps and buffers. The rules file has already been   *
 *    processed by the time that this routine is called.                                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static void Init_Heaps(void)
{
	/*
	**	Speech holding tank buffer. Since speech does not mix, it can be placed
	**	into a custom holding tank only as large as the largest speech file to
	**	be played.
	*/
	for (int index = 0; index < ARRAY_SIZE(SpeechBuffer); index++) {
		SpeechBuffer[index] = new char [SPEECH_BUFFER_SIZE];
		SpeechRecord[index] = VOX_NONE;
		assert(SpeechBuffer[index] != NULL);
	}

	/*
	**	Allocate the theater buffer block.
	*/
//	TheaterBuffer = new Buffer(THEATER_BUFFER_SIZE);
//	assert(TheaterBuffer != NULL);
}


/***********************************************************************************************
 * Init_Expansion_Files -- Fetch any override expansion mixfiles.                              *
 *                                                                                             *
 *    This routine will search for and register/cache any override mixfiles found.             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static bool Init_Expansion_Files(void)
{
#ifdef _DEMO
	HANDLE handle;
	WIN32_FIND_DATA ff;
	MFCD * ptr;

	/*
	**	Before all else, cache any additional mixfiles.
	*/
	handle = FindFirstFile("ECACHE*.MIX", &ff);

	while (handle != INVALID_HANDLE_VALUE) {
		if ((ff.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_TEMPORARY)) == 0) {

			ptr = new MFCD(ff.cFileName, &FastKey);

			ExpandMix.Add(ptr);
			ptr->Cache();
		}

		if (FindNextFile(handle, &ff) == false) {
			break;
		}
	}

	if (handle != INVALID_HANDLE_VALUE) {
		FindClose(handle);
	}

	handle = FindFirstFile("ELOCAL*.MIX", &ff);

	while (handle != INVALID_HANDLE_VALUE) {
		if ((ff.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_TEMPORARY)) == 0) {

			ptr = new MFCD(ff.cFileName, &FastKey);

			ExpandMix.Add(ptr);
		}

		if (FindNextFile(handle, &ff) == false) {
			break;
		}
	}

	if (handle != INVALID_HANDLE_VALUE) {
		FindClose(handle);
	}
#endif
	return(true);
}


/***********************************************************************************************
 * Init_One_Time_Systems -- Initialize internal pointers to the bulk data.                     *
 *                                                                                             *
 *    This performs the one-time processing required after the bulk data has been cached but   *
 *    before the game actually starts. Typically, this routine extracts pointers to all the    *
 *    embedded data sub-files within the main game data mixfile. This routine must be called   *
 *    AFTER the bulk data has been cached.                                                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Call this routine AFTER the bulk data has been cached.                          *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static bool Init_One_Time_Systems(void)
{
	Call_Back();

	Map.One_Time();
	Logic.One_Time();
	Options.One_Time();
	Session.One_Time();
	ObjectTypeClass::One_Time();
	BuildingTypeClass::One_Time();
	BulletTypeClass::One_Time();
//	HouseTypeClass::One_Time();
	OverlayTypeClass::One_Time();
	SmudgeTypeClass::One_Time();
//	TerrainTypeClass::One_Time();
	UnitTypeClass::One_Time();
	InfantryTypeClass::One_Time();
	AnimTypeClass::One_Time();
	AircraftTypeClass::One_Time();
	HouseClass::One_Time();
	SpotLightClass::One_Time();
	IonBlastClass::One_Time();

	return(true);
}


/***********************************************************************************************
 * Init_Fonts -- Initialize all the game font pointers.                                        *
 *                                                                                             *
 *    This routine is used to fetch pointers to the game fonts. The mixfile containing these   *
 *    fonts must have been previously cached. This routine is a necessary prerequisite to      *
 *    displaying any dialogs or printing any text.                                             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static bool Init_Fonts(void)
{
	const void * ptr;

	ptr = MFCD::Retrieve("12METFNT.FNT");
	if (ptr == NULL) {
		return(false);
	}
	Metal12FontPtr = new WWFontClass(ptr);
	Metal12FontPtr->Set_XSpacing(1);

	ptr = MFCD::Retrieve("KIA6PT.FNT");
	if (ptr == NULL) {
		return(false);
	}
	MapFontPtr = new WWFontClass(ptr);
	MapFontPtr->Set_XSpacing(1);

	ptr = MFCD::Retrieve("6POINT.FNT");
	if (ptr == NULL) {
		return(false);
	}
	Font6Ptr = new WWFontClass(ptr, true);
	Font6Ptr->Set_XSpacing(1);

	ptr = MFCD::Retrieve("EDITFNT.FNT");
	if (ptr == NULL) {
		return(false);
	}
	EditorFont = new WWFontClass(ptr, true);
	EditorFont->Set_XSpacing(1);

	ptr = MFCD::Retrieve("8POINT.FNT");
	if (ptr == NULL) {
		return(false);
	}
	Font8Ptr = new WWFontClass(ptr, true);
	Font8Ptr->Set_XSpacing(1);

	ptr = MFCD::Retrieve("GRAD6FNT.FNT");
	if (ptr == NULL) {
		return(false);
	}
	GradFont6Ptr = new WWFontClass(ptr, true);
	GradFont6Ptr->Set_XSpacing(2);

	return(true);
}


/// <summary>
/// Mounts a named expansion mixfile straight off the disk.
/// The archive must be a loose file. Unlike its cached counterpart, this routine will not
/// find one that is buried inside another mixfile.
/// </summary>
/// <param name="name">The filename of the mixfile to mount.</param>
/// <returns>bool; Was the mixfile found and mounted?</returns>
static bool Add_Raw_Expansion_Mix(const char *name)
{
	if (RawFileClass(name).Is_Available()) {
		MFCD * expand = new MFCD(name, &FastKey);

		ExpandMix.Add(expand);
		DebugStringNoPrefix(" %s", name);
		return(true);
	}
	return(false);
}


/// <summary>
/// Mounts a named expansion mixfile and caches its contents.
/// The archive is looked for through the game's own file system, so it may itself be
/// buried inside another mixfile.
/// </summary>
/// <param name="name">The filename of the mixfile to mount.</param>
/// <returns>bool; Was the mixfile found and mounted?</returns>
static bool Add_CC_Expansion_Mix(const char *name)
{
	if (CCFileClass(name).Is_Available()) {
		MFCD * expand = new MFCD(name, &FastKey);

		ExpandMix.Add(expand);
		DebugStringNoPrefix(" %s", name);
		expand->Cache();
		return(true);
	}
	return(false);
}


/// <summary>
/// Mounts the numbered expansion mixfiles.
/// This routine brings in the loose expansion archives and the cached ones, which is how
/// added content gets to override what the game ships with.
/// </summary>
static bool Is_Expand_Mix_Mounted(char const * name)
{
	if (name == NULL || name[0] == '\0') {
		return(false);
	}
	for (int i = 0; i < ExpandMix.Count(); i++) {
		if (ExpandMix[i] != NULL && ExpandMix[i]->Filename != NULL && _stricmp(ExpandMix[i]->Filename, name) == 0) {
			return(true);
		}
	}
	return(false);
}


static void Init_Expand_Mixfiles(void)
{
	auto available = [](char const * name, bool loose_only) {
		return loose_only ? CDFileClass(name).Is_Available() : CCFileClass(name).Is_Available();
	};
	auto mount_specs = [](std::vector<MixMountOrder::ArchiveSpec> const & specs) {
		for (MixMountOrder::ArchiveSpec const & spec : specs) {
			if (Is_Expand_Mix_Mounted(spec.Name.c_str())) {
				continue;
			}
			MFCD * expand = new MFCD(spec.Name.c_str(), &FastKey);
			if (expand != NULL && expand->Is_Valid()) {
				ExpandMix.Add(expand);
				DebugStringNoPrefix(" %s", spec.Name.c_str());
				if (spec.Cache) {
					expand->Cache();
				}
			} else {
				delete expand;
			}
		}
	};
	// Mount EXPAND%02d.MIX before probing ECACHE%02d.MIX / ELOCAL%02d.MIX so nested sub-archives
	// inside EXPAND01.MIX (such as ECACHE01.MIX holding Juggernaut/Reaper/Mobile Factory art) are found.
	mount_specs(MixMountOrder::Expand_Family_Order("EXPAND%02d.MIX", true, false, available));
	mount_specs(MixMountOrder::Expand_Family_Order("ECACHE%02d.MIX", false, true, available));
	mount_specs(MixMountOrder::Expand_Family_Order("ELOCAL%02d.MIX", false, false, available));
}


/// <summary>
/// Mounts the patch mixfiles.
/// This routine brings in the patch archives, which is how a released fix replaces files
/// that the game already shipped with.
/// </summary>
static void Init_Patch_Mixfiles(void)
{
	MFCD * expand;

	// The project's own archive of files that share a name with a file in PATCH.MIX or
	// EXPAND01.MIX is mounted first, so a plain lookup finds the project copy. It is cached
	// like PCACHE.MIX. Without the file nothing changes, and a loose file still wins over it.
	if (CDFileClass("SUNFIRST.MIX").Is_Available()) {
		expand = new MFCD("SUNFIRST.MIX", &FastKey);

		ExpandMix.Add(expand);
		DebugStringNoPrefix(" %s(ahead of PATCH.MIX)", "SUNFIRST.MIX");
		expand->Cache();
	}

	// As with the expansion archives, found loose in any of the game's folders but never
	// inside another archive.
	if (CDFileClass("PATCH.MIX").Is_Available()) {
		expand = new MFCD("PATCH.MIX", &FastKey);

		ExpandMix.Add(expand);
		DebugStringNoPrefix(" %s", "PATCH.MIX");
	}


	if (CCFileClass("PCACHE.MIX").Is_Available()) {
		expand = new MFCD("PCACHE.MIX", &FastKey);

		ExpandMix.Add(expand);
		DebugStringNoPrefix(" %s", "PCACHE.MIX");
		expand->Cache();
	}

}


/***********************************************************************************************
 * Init_Bootstrap_Mixfiles -- Registers and caches any mixfiles needed for bootstrapping.      *
 *                                                                                             *
 *    This routine will register the initial mixfiles that are required to display error       *
 *    messages and get input from the player.                                                  *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Be sure to call this routine before any dialogs would be displayed to the       *
 *             player.                                                                         *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static bool Init_Bootstrap_Mixfiles(void)
{
	//int index;
	//char name[64];
	//MFCD * expand;

	Init_Patch_Mixfiles();
	Init_Expand_Mixfiles();


#ifndef _DEMO
	Detect_Addons();

	GameMix = new MFCD("TIBSUN.MIX", &FastKey);
#endif

	/*
	**	Bootstrap enough of the system so that the error dialog box can successfully
	**	be displayed.
	*/
	DebugStringNoPrefix(" CACHE.MIX");

	if (CCFileClass("CACHE.MIX").Is_Available()) {
		CacheMix = new MFCD("CACHE.MIX", &FastKey);
		if (CacheMix == NULL || !CacheMix->Is_Valid() || MFCD::Cache("CACHE.MIX") == false) {
			DebugString("Startup failed: corrupt or uncacheable archive CACHE.MIX\n");
			return(false);
		}
	} else {
		bool const cache_replacements = CCFileClass("UNITSNO.PAL").Is_Available() &&
			CCFileClass("TEMPERAT.PAL").Is_Available() &&
			CCFileClass("WAYPOINT.PAL").Is_Available();
		if (ArchiveStartup::Evaluate(ArchiveStartup::ArchiveRole::BootstrapCache, ArchiveStartup::ArchivePresence::Missing, cache_replacements) != ArchiveStartup::Decision::Allow) {
			DebugString("Startup failed: missing CACHE.MIX and required palette resources\n");
			return(false);
		}
		DebugString("Optional bootstrap fallback active: CACHE.MIX absent with required palettes present\n");
	}

	DebugStringNoPrefix(" CACHE.MIX");

	LocalMix = new MFCD("LOCAL.MIX", &FastKey);

	DebugStringNoPrefix(" LOCAL.MIX");

	return(true);
}


/***********************************************************************************************
 * Init_Secondary_Mixfiles -- Register and cache secondary mixfiles.                           *
 *                                                                                             *
 *    This routine is used to register the mixfiles that are needed for main menu processing.  *
 *    Call this routine before the main menu is display and processed.                         *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static bool Init_Secondary_Mixfiles(void)
{
	for (std::string const & opt_name : MixMountOrder::Optional_Secondary_Archives()) {
		if (!Is_Expand_Mix_Mounted(opt_name.c_str()) && CCFileClass(opt_name.c_str()).Is_Available()) {
			MFCD * opt_mix = new MFCD(opt_name.c_str(), &FastKey);
			if (opt_mix != NULL && opt_mix->Is_Valid()) {
				ExpandMix.Add(opt_mix);
				DebugStringNoPrefix(" %s", opt_name.c_str());
				opt_mix->Cache();
			} else {
				delete opt_mix;
			}
		}
	}

	/*
	**	Inform the file system of the various MIX files.
	*/
	if (CCFileClass("CONQUER.MIX").Is_Available()) {
		ConquerMix = new MFCD("CONQUER.MIX", &FastKey);
		if (ConquerMix == NULL || !ConquerMix->Is_Valid()) {
			DebugString("Startup failed: corrupt archive CONQUER.MIX\n");
			return(false);
		}
	} else {
		bool const conquer_replacements = CCFileClass("RULES.INI").Is_Available() && CCFileClass("MOUSE.SHA").Is_Available();
		if (ArchiveStartup::Evaluate(ArchiveStartup::ArchiveRole::ConquerCore, ArchiveStartup::ArchivePresence::Missing, conquer_replacements) != ArchiveStartup::Decision::Allow) {
			DebugString("Startup failed: missing CONQUER.MIX and required core resources\n");
			return(false);
		}
		DebugString("Optional archive fallback active: CONQUER.MIX absent with core resources present\n");
	}

	DebugStringNoPrefix(" CONQUER.MIX");

	MFCD * mix;

	{
		// The map and multiplayer archives are not required. A deployment may keep the maps
		// and the multiplayer content loose or in archives of its own.
		std::vector<std::string> const maps = Search_Files("MAPS*.MIX");

		for (unsigned int index = 0; index < maps.size(); index++) {
			char const * found = maps[index].c_str();
			DebugStringNoPrefix(" %s", found);

			// The first archive found is the game's own; the rest are whatever else is
			// installed alongside it.
			if (index == 0) {
				MapsMix = new MFCD(found, &FastKey);
				continue;
			}

			mix = new MFCD(found, &FastKey);

			MapsMixLocal.Add(mix);
		}
	}

#ifndef _DEMO

	if (CCFileClass("MULTI.MIX").Is_Available()) {
		MultiMix = new MFCD("MULTI.MIX", &FastKey);

		DebugStringNoPrefix(" MULTI.MIX");
	}

#endif

	bool const audio_active = (Audio_Available() && !Debug_Quiet);
	if (Addon_Installed(ADDON_FIRESTORM) == true) {
		if (CCFileClass("SOUNDS01.MIX").Is_Available()) {
			Sounds01Mix = new MFCD("SOUNDS01.MIX", &FastKey);
			if (Sounds01Mix == NULL || !Sounds01Mix->Is_Valid()) {
				DebugString("Startup failed: corrupt archive SOUNDS01.MIX\n");
				return(false);
			}
		} else {
			bool const sound01_replacements = CCFileClass("SOUND01.INI").Is_Available();
			if (ArchiveStartup::Evaluate(ArchiveStartup::ArchiveRole::SoundsExpansion, ArchiveStartup::ArchivePresence::Missing, sound01_replacements, audio_active) != ArchiveStartup::Decision::Allow) {
				DebugString("Startup failed: missing SOUNDS01.MIX and required expansion sound resources\n");
				return(false);
			}
		}

		DebugStringNoPrefix(" SOUNDS01.MIX");
	}

	if (CCFileClass("SOUNDS.MIX").Is_Available()) {
		SoundsMix = new MFCD("SOUNDS.MIX", &FastKey);
		if (SoundsMix == NULL || !SoundsMix->Is_Valid()) {
			DebugString("Startup failed: corrupt archive SOUNDS.MIX\n");
			return(false);
		}
	} else {
		bool const sound_replacements = CCFileClass("SOUND.INI").Is_Available();
		if (ArchiveStartup::Evaluate(ArchiveStartup::ArchiveRole::SoundsBase, ArchiveStartup::ArchivePresence::Missing, sound_replacements, audio_active) != ArchiveStartup::Decision::Allow) {
			DebugString("Startup failed: missing SOUNDS.MIX and required sound resources\n");
			return(false);
		}
	}

	DebugStringNoPrefix(" SOUNDS.MIX");

	/*
	**	Register the score mixfile.
	*/
	if (CCFileClass("SCORES.MIX").Is_Available()) {
		ScoresMix = new MFCD("SCORES.MIX", &FastKey);
		if (ScoresMix == NULL || !ScoresMix->Is_Valid()) {
			DebugString("Startup failed: corrupt archive SCORES.MIX\n");
			return(false);
		}
	} else {
		(void)ArchiveStartup::Evaluate(ArchiveStartup::ArchiveRole::ScoresBase, ArchiveStartup::ArchivePresence::Missing, false, audio_active);
	}

	DebugStringNoPrefix(" SCORES.MIX");

	if (CCFileClass("SCORES01.MIX").Is_Available()) {
		Scores01Mix = new MFCD("SCORES01.MIX", &FastKey);
	}

	DebugStringNoPrefix(" SCORES01.MIX");

	ScoresPresent = true;
	if (Theme.Max_Themes() > 0) {
		Theme.Scan();
	}

	{
		std::vector<std::string> const movies = Search_Files("MOVIES*.MIX");

		for (unsigned int index = 0; index < movies.size(); index++) {
			char const * found = movies[index].c_str();
			DebugStringNoPrefix(" %s", found);

			if (index == 0) {
				MoviesMix = new MFCD(found, &FastKey);
				if (MoviesMix == NULL || !MoviesMix->Is_Valid()) {
					DebugString("Startup failed: corrupt archive %s\n", found);
					return(false);
				}
				CutscenePath::Record_Local_Movie_Mix(found);
				continue;
			}

			mix = new MFCD(found, &FastKey);
			if (mix == NULL || !mix->Is_Valid()) {
				DebugString("Startup failed: corrupt archive %s\n", found);
				delete mix;
				return(false);
			}

			MoviesMixLocal.Add(mix);
			CutscenePath::Record_Local_Movie_Mix(found);
		}
	}

	CutscenePath::Mount_External_Movies();
	CutscenePath::Refresh_Intro_Aliases();

	if (MoviesMix == NULL && CutscenePath::Active_External_Dir().empty()) {
		(void)ArchiveStartup::Evaluate(ArchiveStartup::ArchiveRole::MoviesBase, ArchiveStartup::ArchivePresence::Missing, false, audio_active);
	}

	return(true);
}


/***********************************************************************************************
 * Bootstrap -- Perform the initial bootstrap procedure.                                       *
 *                                                                                             *
 *    This routine will load and initialize the game engine such that a dialog box could be    *
 *    displayed. Because this is very critical, call this routine before any other game        *
 *    initialization code.                                                                     *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static bool Bootstrap(void)
{
	int index;

	/*
	**	Process the message loop until we are in focus. We need to be in focus to read pixels from
	**	the screen.
	*/
	do {
		Keyboard->Check();
	} while (!GameInFocus);

	/*
	**	Perform any special debug-only processing. This includes preparing the
	**	monochrome screen.
	*/
	Mono_Clear_Screen();

	/*
	**	Register and make resident all local mixfiles with particular emphasis
	**	on the mixfiles that are necessary to display and error messages and
	**	process further initialization.
	*/

	if (!Init_Bootstrap_Mixfiles()) {
		DebugString("Failed to initialize bootstrap mixfiles!\n");
		return(false);
	}

	/*
	**	Initialize the resident font pointers.
	*/
	if (!Init_Fonts()) {
		DebugString("Failed to initialize fonts!\n");
		return(false);
	}

	/*
	**	Setup the keyboard processor in preparation for the game.
	*/
	Keyboard->Clear();

	/*
	**	Fetch the language text from the hard drive first. If it cannot be
	**	found on the hard drive, then look for it in the mixfile.
	*/
//	SystemStrings = (char const *)MFCD::Retrieve("CONQUER.ENG");
//	DebugStrings = (char const *)MFCD::Retrieve("DEBUG.ENG");

	/*
	 * House specific scheme palette initialization.
	 */
	memmove((unsigned char *)&SchemePalette[0], (void *)MFCD::Retrieve("UNITSNO.PAL"), sizeof(SchemePalette));

	for (index = 0; index < 256; index++) {
		SchemePalette[index] = RGBClass(
				(unsigned char)(SchemePalette[index].Get_Red()<<2),
				(unsigned char)(SchemePalette[index].Get_Green()<<2),
				(unsigned char)(SchemePalette[index].Get_Blue()<<2));
	}

	/*
	**	Default palette initialization.
	*/
	memmove((unsigned char *)&GamePalette[0], (void *)MFCD::Retrieve("TEMPERAT.PAL"), sizeof(GamePalette));

	for (index = 0; index < 256; index++) {
		GamePalette[index] = RGBClass(
				(unsigned char)(GamePalette[index].Get_Red()<<2),
				(unsigned char)(GamePalette[index].Get_Green()<<2),
				(unsigned char)(GamePalette[index].Get_Blue()<<2));
	}

	OriginalPalette = GamePalette;
	CCPalette = GamePalette;
	WhitePalette[0] = BlackPalette[0];

	memmove((unsigned char *)&WaypointPalette[0], (void *)MFCD::Retrieve("WAYPOINT.PAL"), sizeof(WaypointPalette));

	for (index = 0; index < 256; index++) {
		WaypointPalette[index] = RGBClass(
				(unsigned char)(WaypointPalette[index].Get_Red()<<2),
				(unsigned char)(WaypointPalette[index].Get_Green()<<2),
				(unsigned char)(WaypointPalette[index].Get_Blue()<<2));
	}

	/*
	 * Voxel system initialization.
	 */
	CCFileClass vplfile("voxels.vpl");
	int vplres = VoxelDrawSystem::Load_VPL_File(vplfile);
	if (vplres != 0) {
		extern int VPLRemapStart;
		extern int VPLRemapEnd;
		extern int VPLLUTCount;
		DebugString("Warning: VOXELS.VPL failed to load (err=%d); using neutral fallback table.\n", vplres);
		for (unsigned i = 0; i < VOXEL_PALETTE_SIZE; ++i) {
			VoxelRGBColors[i].Red = static_cast<unsigned char>(i);
			VoxelRGBColors[i].Green = static_cast<unsigned char>(i);
			VoxelRGBColors[i].Blue = static_cast<unsigned char>(i);
		}
		for (unsigned row = 0; row < MAX_PALETTE_LOOKUP_ENTRIES; ++row) {
			for (unsigned i = 0; i < VOXEL_PALETTE_SIZE; ++i) {
				VoxelPaletteTranslateTable[row][i] = static_cast<unsigned char>(i);
			}
		}
		VPLRemapStart = 16;
		VPLRemapEnd = 31;
		VPLLUTCount = MAX_PALETTE_LOOKUP_ENTRIES;
	}

	for (int i = 0; i < ARRAY_SIZE(VoxelRGBColors); i++) {
		VoxelPalette[i] = RGBClass(VoxelRGBColors[i].Red, VoxelRGBColors[i].Green, VoxelRGBColors[i].Blue);
	}

	UseVoxelCache = true;
	Set_Voxel_Camera_Angle(DefaultCameraAngle);
	Set_Voxel_Light_Angle(DefaultLightAngle);
	VoxelDrawSystem::Enable_Lighting();
	VoxelDrawSystem::Disable_ZBuffer();

	Init_Voxel_Matrices();

	/*
	 * Drawer system initialization.
	 */
	TerrainDrawer = new ConvertClass(GamePalette, GamePalette, *VisibleSurface, NUM_INTENSITY_LEVELS);

	PaletteClass pal;

	memmove((unsigned char *)&pal[0], (void *)MFCD::Retrieve("ANIM.PAL"), sizeof(pal));
	for (index = 0; index < 256; index++) {
		pal[index] = RGBClass(
				(unsigned char)(pal[index].Get_Red()<<2),
				(unsigned char)(pal[index].Get_Green()<<2),
				(unsigned char)(pal[index].Get_Blue()<<2));
	}

	AnimDrawer = new ConvertClass(pal, GamePalette, *VisibleSurface, NUM_INTENSITY_LEVELS);

	memmove((unsigned char *)&pal[0], (void *)MFCD::Retrieve("PALETTE.PAL"), sizeof(pal));
	for (index = 0; index < 256; index++) {
		pal[index] = RGBClass(
				(unsigned char)(pal[index].Get_Red()<<2),
				(unsigned char)(pal[index].Get_Green()<<2),
				(unsigned char)(pal[index].Get_Blue()<<2));
	}

	NormalDrawer = new ConvertClass(pal, GamePalette, *VisibleSurface, NUM_INTENSITY_LEVELS);

	memmove((unsigned char *)&pal[0], (void *)MFCD::Retrieve("UNITSNO.PAL"), sizeof(pal));
	for (index = 0; index < 256; index++) {
		pal[index] = RGBClass(
				(unsigned char)(pal[index].Get_Red()<<2),
				(unsigned char)(pal[index].Get_Green()<<2),
				(unsigned char)(pal[index].Get_Blue()<<2));
	}

	VoxelDrawer = new ConvertClass(pal, GamePalette, *VisibleSurface, NUM_INTENSITY_LEVELS);

	memmove((unsigned char *)&pal[0], (void *)MFCD::Retrieve("CAMEO.PAL"), sizeof(pal));
	for (index = 0; index < 256; index++) {
		pal[index] = RGBClass(
				(unsigned char)(pal[index].Get_Red()<<2),
				(unsigned char)(pal[index].Get_Green()<<2),
				(unsigned char)(pal[index].Get_Blue()<<2));
	}
	CameoDrawer = new ConvertClass(pal, GamePalette, *VisibleSurface, NUM_INTENSITY_LEVELS);

	memmove((unsigned char *)&pal[0], (void *)MFCD::Retrieve("MOUSEPAL.PAL"), sizeof(pal));
	for (index = 0; index < 256; index++) {
		pal[index] = RGBClass(
				(unsigned char)(pal[index].Get_Red()<<2),
				(unsigned char)(pal[index].Get_Green()<<2),
				(unsigned char)(pal[index].Get_Blue()<<2));
	}
	MouseDrawer = new ConvertClass(pal, GamePalette, *VisibleSurface);

	TiberiumDrawer = VoxelDrawer;

	/*
	**	Initialize expansion files (if present). Expansion files must be located
	**	in the current directory.
	*/
	Init_Expansion_Files();

	return(true);
}


/***********************************************************************************************
 * Init_Mouse -- Initialize the mouse system.                                                  *
 *                                                                                             *
 *    This routine will ensure that a valid mouse driver is present and a working mouse        *
 *    pointer can be displayed. The mouse is hidden when this routine exits.                   *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void Init_Mouse(void)
{
	/*
	**	Since there is no mouse shape currently available we need
	**	to set one of our own.
	*/
	//ShowCursor(false);

	/// The menus run on the Windows cursor. The real game cursor is not loaded and assigned
	/// until play begins -- see MouseClass::One_Time, where these shapes are loaded again.
	ShapeSet const * temp_mouse_shapes = (ShapeSet const *)MFCD::Retrieve("MOUSE.SHP");

	if (temp_mouse_shapes) {
		Hide_Mouse();
		Point2D pt = Point2D(0, 0);
		Set_Mouse_Cursor(pt, temp_mouse_shapes, 0);

		while (MouseCursor->Is_Hidden()) Show_Mouse();

		Hide_Mouse();
		Show_Mouse();
	}

	Map.Set_Default_Mouse(MOUSE_NORMAL, false);
	//Show_Mouse();
	while (MouseCursor->Is_Hidden()) Show_Mouse();
	Call_Back();
	Hide_Mouse();
}


/***********************************************************************************************
 * Init_Bulk_Data -- Initialize the time-consuming mixfile caching.                            *
 *                                                                                             *
 *    This routine is called to handle the time consuming process of game initialization.      *
 *    The title page will be displayed when this routine is called.                            *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   This routine will take a very long time.                                        *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static bool Init_Bulk_Data(void)
{
	/*
	**	Cache the main game data. This operation can take a very long time.
	*/
	if (ConquerMix != NULL) {
		if (!ConquerMix->Cache()) {
			DebugString("Startup failed: corrupt or uncacheable archive CONQUER.MIX\n");
			return(false);
		}
	} else {
		bool const conquer_replacements = CCFileClass("RULES.INI").Is_Available() && CCFileClass("MOUSE.SHA").Is_Available();
		if (ArchiveStartup::Evaluate(ArchiveStartup::ArchiveRole::ConquerCore, ArchiveStartup::ArchivePresence::Missing, conquer_replacements) != ArchiveStartup::Decision::Allow) {
			DebugString("Startup failed: missing CONQUER.MIX and required core resources\n");
			return(false);
		}
	}

	if (Audio_Available() && !Debug_Quiet) {
		if (SoundsMix != NULL && !SoundsMix->Cache()) {
			return(false);
		}
		if (Sounds01Mix != NULL && !Sounds01Mix->Cache()) {
			return(false);
		}
	}

	Call_Back();

	/*
	**	Fetch the tutorial message data.
	*/
	INIClass ini;
	CCFileClass file("TUTORIAL.INI");
	ini.Load(file);
	TutorialText.Read_Base(ini);

	/*
	**	Perform one-time game system initializations.
	*/
	return(Init_One_Time_Systems());
}


/***********************************************************************************************
 * Init_Keys -- Initialize the cryptographic keys.                                             *
 *                                                                                             *
 *    This routine will initialize the fast cryptographic key. It will also initialize the     *
 *    slow one if this is a scenario editor version of the game.                               *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/08/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static void Init_Keys(void)
{
	DebugString("Init_Keys - declarations\n");
	RAMFileClass file((void *)Keys, strlen((char *)Keys));
	INIClass ini;
	DebugString("Init_Keys - Load\n");
	ini.Load(file);

	DebugString("Init_Keys - Init fast key\n");
	FastKey = ini.Get_PKey(true);
#ifdef _DEBUG
	DebugString("Init_Keys - Init slow key\n");
	SlowKey = ini.Get_PKey(false);
#endif
}


/***************************************************************************
 * Save_Recording_Values -- Saves multiplayer-specific values              *
 *                                                                         *
 * This routine saves multiplayer values that need to be restored for a    *
 * save game.  In addition to saving the random # seed for this scenario,  *
 * it saves the contents of the actual random number generator; this       *
 * ensures that the random # sequencer will pick up where it left off when *
 * the game was saved.                                                     *
 * This routine also saves the header for a Recording file, so it must     *
 * save some data not needed specifically by a save-game file (ie Seed).   *
 *                                                                         *
 * INPUT:                                                                  *
 *      file      file to save to                                          *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      true = success, false = failure                                    *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   09/28/1995 BRR : Created.                                             *
 *=========================================================================*/
static uint32_t Pack_Game_Options_Flags(GameOptionsType const & opt)
{
	uint32_t f = 0;
	if (opt.Bases) f |= (1u << 0);
	if (opt.BridgeDestruction) f |= (1u << 1);
	if (opt.Goodies) f |= (1u << 2);
	if (opt.ShortGame) f |= (1u << 3);
	if (opt.CrapEngineers) f |= (1u << 4);
	if (opt.Ghosts) f |= (1u << 5);
	if (opt.AlliesAllowed) f |= (1u << 6);
	if (opt.HarvTruce) f |= (1u << 7);
	if (opt.CTF) f |= (1u << 8);
	if (opt.FogOfWar) f |= (1u << 9);
	if (opt.Shroud) f |= (1u << 10);
	if (opt.Weather) f |= (1u << 11);
	if (opt.SupportPowers) f |= (1u << 12);
	if (opt.MultipleQueues) f |= (1u << 13);
	if (opt.FriendlyFire) f |= (1u << 14);
	if (opt.ShrinkingZone) f |= (1u << 15);
	if (opt.MCVRedeploy) f |= (1u << 16);
	if (opt.CoachMode) f |= (1u << 17);
	if (opt.AITakeover) f |= (1u << 18);
	if (opt.AllowMCV) f |= (1u << 19);
	if (opt.AllowSuperweapons) f |= (1u << 20);
	if (opt.SharedCredits) f |= (1u << 21);
	if (opt.BuildOffAlly) f |= (1u << 22);
	if (opt.AmbientTrains) f |= (1u << 23);
	if (opt.UrbanCivilians) f |= (1u << 24);
	return(f);
}

static void Unpack_Game_Options_Flags(uint32_t f, GameOptionsType & opt)
{
	opt.Bases = (f & (1u << 0)) != 0;
	opt.BridgeDestruction = (f & (1u << 1)) != 0;
	opt.Goodies = (f & (1u << 2)) != 0;
	opt.ShortGame = (f & (1u << 3)) != 0;
	opt.CrapEngineers = (f & (1u << 4)) != 0;
	opt.Ghosts = (f & (1u << 5)) != 0;
	opt.AlliesAllowed = (f & (1u << 6)) != 0;
	opt.HarvTruce = (f & (1u << 7)) != 0;
	opt.CTF = (f & (1u << 8)) != 0;
	opt.FogOfWar = (f & (1u << 9)) != 0;
	opt.Shroud = (f & (1u << 10)) != 0;
	opt.Weather = (f & (1u << 11)) != 0;
	opt.SupportPowers = (f & (1u << 12)) != 0;
	opt.MultipleQueues = (f & (1u << 13)) != 0;
	opt.FriendlyFire = (f & (1u << 14)) != 0;
	opt.ShrinkingZone = (f & (1u << 15)) != 0;
	opt.MCVRedeploy = (f & (1u << 16)) != 0;
	opt.CoachMode = (f & (1u << 17)) != 0;
	opt.AITakeover = (f & (1u << 18)) != 0;
	opt.AllowMCV = (f & (1u << 19)) != 0;
	opt.AllowSuperweapons = (f & (1u << 20)) != 0;
	opt.SharedCredits = (f & (1u << 21)) != 0;
	opt.BuildOffAlly = (f & (1u << 22)) != 0;
	opt.AmbientTrains = (f & (1u << 23)) != 0;
	opt.UrbanCivilians = (f & (1u << 24)) != 0;
}

static ReplayMeta::SeatData Seat_From_Node(NodeNameType const * node)
{
	ReplayMeta::SeatData s;
	if (node != NULL) {
		s.Name = node->Name;
		s.House = node->Player.House;
		s.Color = node->Player.Color;
		s.ID = node->Player.ID;
		s.SpawnChoice = node->Player.SpawnChoice;
		s.Handicap = node->Player.Handicap;
		s.Personality = node->Player.Personality;
		s.SquadID = node->Player.SquadID;
		s.AlliesMask = node->Player.AlliesMask;
		s.IsObserver = node->Player.IsObserver ? 1 : 0;
	}
	return(s);
}

static NodeNameType * Node_From_Seat(ReplayMeta::SeatData const & s)
{
	NodeNameType * node = new NodeNameType();
	std::snprintf(node->Name, sizeof(node->Name), "%s", s.Name.c_str());
	node->Player.House = s.House;
	node->Player.Color = s.Color;
	node->Player.ID = s.ID;
	node->Player.SpawnChoice = s.SpawnChoice;
	node->Player.Handicap = s.Handicap;
	node->Player.Personality = s.Personality;
	node->Player.SquadID = s.SquadID;
	node->Player.AlliesMask = s.AlliesMask;
	node->Player.IsObserver = s.IsObserver != 0;
	return(node);
}

bool Save_Recording_Values(CCFileClass & file)
{
	//Session.Save(file);
	DebugString("Saving recording values for scenario : %s\n", Scen->ScenarioName);
	file.Write(&BuildLevel, sizeof(BuildLevel));
#if defined(_DEBUG)
	file.Write(&Debug_Unshroud, sizeof(Debug_Unshroud));
#endif
	file.Write(&Seed, sizeof(Seed));
	file.Write(&Scen->Scenario, sizeof(Scen->Scenario));
	file.Write(Scen->ScenarioName, sizeof(Scen->ScenarioName));
	file.Write(&Whom, sizeof(Whom));
	file.Write(&Special, sizeof(SpecialClass));
	file.Write(&Options, sizeof(OptionsClass));

	ReplayMeta::Block meta;
	meta.BuildId = Network_Build_Id();
	meta.SessionType = (int32_t)Session.Type;
	meta.NumPlayers = (int32_t)Session.NumPlayers;
	meta.IsWDT = Session.IsWDT ? 1 : 0;
	meta.WDTTerritory = (int32_t)Session.WDTTerritory;
	meta.AIOnly = Session.AIOnly ? 1 : 0;
	meta.Observe = Session.Observe ? 1 : 0;
	meta.PlayerIsGDI = Session.PlayerIsGDI ? 1 : 0;

	meta.Options.ScenarioIndex = Session.Options.ScenarioIndex;
	meta.Options.Credits = Session.Options.Credits;
	meta.Options.GameSpeed = Session.Options.GameSpeed;
	meta.Options.UnitCount = Session.Options.UnitCount;
	meta.Options.AIPlayers = Session.Options.AIPlayers;
	meta.Options.AIDifficulty = (int32_t)Session.Options.AIDifficulty;
	meta.Options.AIStyle = Session.Options.AIStyle;
	meta.Options.Ruleset = Session.Options.Ruleset;
	meta.Options.GameMode = Session.Options.GameMode;
	meta.Options.TimeLimit = Session.Options.TimeLimit;
	meta.Options.HordeSetup = Session.Options.HordeSetup;
	meta.Options.IonStorms = Session.Options.IonStorms;
	meta.Options.Flags = Pack_Game_Options_Flags(Session.Options);
	meta.Options.ScenarioDescription = Session.Options.ScenarioDescription;

	for (int i = 0; i < Session.Players.Count(); i++) {
		meta.Players.push_back(Seat_From_Node(Session.Players[i]));
	}
	for (int i = 0; i < Session.Computers.Count(); i++) {
		meta.Computers.push_back(Seat_From_Node(Session.Computers[i]));
	}
	AIProfileControl::Export_Recording_Expectations(meta.ProfileSeats);

	std::vector<uint8_t> const encoded = ReplayMeta::Encode(meta);
	file.Write(encoded.data(), (int)encoded.size());
	return(true);
}


/***************************************************************************
 * Load_Recording_Values -- Loads multiplayer-specific values              *
 *                                                                         *
 * INPUT:                                                                  *
 *      file         file to load from                                     *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      true = success, false = failure                                    *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   09/28/1995 BRR : Created.                                             *
 *=========================================================================*/
bool Load_Recording_Values(CCFileClass & file)
{
	//Session.Load(file);
	file.Read(&BuildLevel, sizeof(BuildLevel));
#if defined(_DEBUG)
	file.Read(&Debug_Unshroud, sizeof(Debug_Unshroud));
#endif
	file.Read(&Seed, sizeof(Seed));
	file.Read(&Scen->Scenario, sizeof(Scen->Scenario));
	file.Read(Scen->ScenarioName, sizeof(Scen->ScenarioName));
	file.Read(&Whom, sizeof(Whom));
	file.Read(&Special, sizeof(SpecialClass));
	file.Read(&Options, sizeof(OptionsClass));

	uint8_t hdr[ReplayMeta::HEADER_BYTES] = {};
	int const got = file.Read(hdr, (int)sizeof(hdr));
	if (got < 4 || !ReplayMeta::Has_Magic(hdr, (size_t)got)) {
		if (got > 0) {
			file.Seek(-got, SEEK_CUR);
		}
		AIProfileControl::Disarm_Playback_Expectations();
		DebugString("Loaded legacy recording values for scenario : %s\n", Scen->ScenarioName);
		return(true);
	}

	uint32_t version = 0;
	uint32_t file_build_id = 0;
	uint32_t payload_len = 0;
	ReplayMeta::DecodeStatus const status = ReplayMeta::Decode_Header(
		hdr, (size_t)got, Network_Build_Id(), version, file_build_id, payload_len);
	if (status != ReplayMeta::DecodeStatus::OK) {
		char errbuf[256];
		if (status == ReplayMeta::DecodeStatus::BUILD_MISMATCH) {
			std::snprintf(errbuf, sizeof(errbuf),
				"Cannot play recording: build mismatch (recording 0x%08X, current 0x%08X).",
				file_build_id, Network_Build_Id());
		} else if (status == ReplayMeta::DecodeStatus::UNSUPPORTED_VERSION) {
			std::snprintf(errbuf, sizeof(errbuf),
				"Cannot play recording: unsupported metadata version (%u).", version);
		} else {
			std::snprintf(errbuf, sizeof(errbuf),
				"Cannot play recording: recording metadata is corrupt.");
		}
		DebugString("%s\n", errbuf);
		if (!Session.Attract) {
			WWMessageBox().Process(errbuf, TXT_OK);
		}
		return(false);
	}

	std::vector<uint8_t> payload(payload_len);
	if (payload_len > 0 && file.Read(payload.data(), (int)payload_len) != (int)payload_len) {
		char const * msg = "Cannot play recording: unexpected end of file in recording metadata.";
		DebugString("%s\n", msg);
		if (!Session.Attract) {
			WWMessageBox().Process(msg, TXT_OK);
		}
		return(false);
	}

	ReplayMeta::Block meta;
	if (!ReplayMeta::Decode_Payload(payload.data(), payload.size(), file_build_id, meta)) {
		char const * msg = "Cannot play recording: failed to decode recording metadata.";
		DebugString("%s\n", msg);
		if (!Session.Attract) {
			WWMessageBox().Process(msg, TXT_OK);
		}
		return(false);
	}

	Session.Type = (GameType)meta.SessionType;
	Session.NumPlayers = meta.NumPlayers;
	Session.IsWDT = meta.IsWDT != 0;
	Session.WDTTerritory = meta.WDTTerritory;
	Session.AIOnly = meta.AIOnly != 0;
	Session.Observe = meta.Observe != 0;
	Session.PlayerIsGDI = meta.PlayerIsGDI != 0;

	Session.Options.ScenarioIndex = meta.Options.ScenarioIndex;
	Session.Options.Credits = meta.Options.Credits;
	Session.Options.GameSpeed = meta.Options.GameSpeed;
	Session.Options.UnitCount = meta.Options.UnitCount;
	Session.Options.AIPlayers = meta.Options.AIPlayers;
	Session.Options.AIDifficulty = (DiffType)meta.Options.AIDifficulty;
	Session.Options.AIStyle = meta.Options.AIStyle;
	Session.Options.Ruleset = meta.Options.Ruleset;
	Session.Options.GameMode = meta.Options.GameMode;
	Session.Options.TimeLimit = meta.Options.TimeLimit;
	Session.Options.HordeSetup = meta.Options.HordeSetup;
	Session.Options.IonStorms = meta.Options.IonStorms;
	Unpack_Game_Options_Flags(meta.Options.Flags, Session.Options);
	std::snprintf(Session.Options.ScenarioDescription, sizeof(Session.Options.ScenarioDescription),
		"%s", meta.Options.ScenarioDescription.c_str());

	for (int i = 0; i < Session.Players.Count(); i++) {
		delete Session.Players[i];
	}
	Session.Players.Clear();
	for (ReplayMeta::SeatData const & s : meta.Players) {
		Session.Players.Add(Node_From_Seat(s));
	}

	for (int i = 0; i < Session.Computers.Count(); i++) {
		delete Session.Computers[i];
	}
	Session.Computers.Clear();
	for (ReplayMeta::SeatData const & s : meta.Computers) {
		Session.Computers.Add(Node_From_Seat(s));
	}

	AIProfileControl::Arm_Playback_Expectations(meta.ProfileSeats);
	DebugString("Loaded REC2 recording values for scenario : %s (players=%d computers=%d profiles=%d)\n",
		Scen->ScenarioName, Session.Players.Count(), Session.Computers.Count(), (int)meta.ProfileSeats.size());
	return(true);
}


/// <summary>
/// Appends the code letters of the active cheats to the version string.
/// This routine is used by the version text so that the corner of the screen betrays
/// which cheats are switched on.
/// </summary>
/// <param name="string">The version string to append the cheat letters to.</param>
/// <remarks>Be sure that the string has room enough for the extra characters.</remarks>
void Cheat_Version_Suffix(char * string)
{
	for (int c = 0; c < ARRAY_SIZE(CheatEntries); c++) {
		if (*CheatEntries[c].State == true && CheatEntries[c].VersionSuffix != NULL) {
			strcat(string, CheatEntries[c].VersionSuffix);
		}
	}
}


/// <summary>
/// Turns off every cheat that is not allowed in multiplay.
/// This routine is used before a network game begins, so that nobody can carry a single
/// player indulgence into a game where it would be noticed.
/// </summary>
static void Cheat_Disable(void)
{
	for (int c = 0; c < ARRAY_SIZE(CheatEntries); c++) {
		if (!CheatEntries[c].IsAllowedInMP) {
			*CheatEntries[c].State = false;
		}
	}
}


/// <summary>
/// Feeds a typed character to the cheat code recognizer.
/// This routine gathers up alphanumeric keystrokes and toggles a cheat the moment its code
/// appears in what has been typed so far. Anything else the player types wipes the slate.
/// </summary>
/// <param name="chr">The character that the player just typed.</param>
/// <returns>bool; Was a cheat toggled by this character?</returns>
bool Cheat_Key_Process(char chr)
{
	static char _buffer[32] = "";

	if (!isalnum(chr) || chr == '~') {
		memset(_buffer, 0, sizeof(_buffer));
		return(false);
	}

	char tmp[2];
	tmp[0] = chr;
	tmp[1] = 0;
	DebugStringNoPrefix("%s", tmp);

	int len = strlen(_buffer);

	if (len >= ARRAY_SIZE(_buffer)-1) {
		len = 0;
		_buffer[0] = 0;
	}

	_buffer[len] = toupper(chr);

	for (int c = 0; c < ARRAY_SIZE(CheatEntries); c++) {
		if (strstr(_buffer, CheatEntries[c].CheatString) != NULL) {
			*CheatEntries[c].State = !(*CheatEntries[c].State);
			memset(_buffer, 0, sizeof(_buffer));
			return(true);
		}
	}

	return(false);
}


/// <summary>
/// Handles the messages for the version information dialog.
/// This routine fills the list box with the game's title, its version numbers, the build
/// stamp, and a description of the processor it finds itself running upon. It is the
/// first thing to ask for when a player reports a problem.
/// </summary>
INT_PTR CALLBACK Version_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
	HWND handle;
	int *res;
	char buffer[256];

	INT_PTR rc = OwnerDraw::Default_Dialog_Proc(window, message, wparam, lparam);

	if (rc) {
		return(rc);
	}

	res = (int *)GetWindowLongPtr(window, DWLP_USER);

	switch (message) {
		case WM_INITDIALOG:
			handle = GetDlgItem(window, IDC_VERSION_INFO);

			if (Addon_Installed(ADDON_FIRESTORM) == true) {
				strcpy(buffer, Fetch_String(TXT_SHORT_TITLE));
				strcat(buffer, ": ");
				strcat(buffer, Get_Addon_Title(ADDON_FIRESTORM));
				ListBox_AddString(handle, buffer);
			} else {
				ListBox_AddString(handle, Fetch_String(TXT_SHORT_TITLE));
			}

			sprintf(buffer, "Version %s", Version_Name());
			ListBox_AddString(handle, buffer);

			sprintf(buffer, "Internal Version %s", VerNum.Version_Name());
			ListBox_AddString(handle, buffer);

#ifdef _DEBUG
			sprintf(buffer, "Debug Build: %s - %s", OPENTS_BUILD_DESCRIPTION, OPENTS_COMMIT_DATE);
#else
			sprintf(buffer, "Release Build: %s - %s", OPENTS_BUILD_DESCRIPTION, OPENTS_COMMIT_DATE);
#endif
			ListBox_AddString(handle, buffer);

			// The braces keep the 'case' label from jumping over these initializations.
			{
				int cpu_type = 5;
				char vendor[32];
				vendor[0] = '\0';
				Get_CPU_Type(cpu_type, vendor, sizeof(vendor) - 1);

				sprintf(buffer, "CPU vendor: %s", vendor);
			ListBox_AddString(handle, buffer);
			}

			Get_Language_Version(buffer);
			ListBox_AddString(handle, buffer);
			break;

		case WM_COMMAND:
			switch (LOWORD(wparam)) {
				case IDCANCEL:
				case IDOK:
					*res = LOWORD(wparam);
					break;
			}
			break;
	}

	return(FALSE);
}


/// <summary>
/// Displays the version information dialog.
/// This routine does not return until the player dismisses the dialog, and keeps the
/// title screen alive behind it while it waits.
/// </summary>
void Version_Dialog(void)
{
	if (Shell_Menu_Available()) {
		Shell_Version_Dialog();
		return;
	}

	HWND dialog;
	int res = 0;

	dialog = OwnerDraw::Begin_Dialog(IDD_VERSION, (DLGPROC)Version_Dialog_Proc);

	if (dialog != NULL) {
		SetWindowLongPtr(dialog, DWLP_USER, (LONG_PTR)&res);
		OwnerDraw::Display_Dialog(dialog);

		while (res == 0) {
			if (OwnerDraw::Dialog_Message_Handler() == true) {
				break;
			}
			Title_Screen_Restore();
		}
		OwnerDraw::End_Dialog(dialog);
	}
}


/***************************************************************************
 * Main_Menu -- Menu processing                                            *
 *                                                                         *
 * INPUT:                                                                  *
 *      none.                                                              *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      index of item selected, -1 if time out                             *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   05/17/1995 BRR : Created.                                             *
 *=========================================================================*/
int Main_Menu(unsigned int timeout)
{
	HWND dialog;
	int retval = SEL_NONE;

	timeout = 0;

	dialog = OwnerDraw::Begin_Dialog(IDD_MAIN_MENU, (DLGPROC) Main_Menu_Dialog_Proc);
	assert(dialog != NULL);

	if (dialog != NULL) {
		SetWindowLongPtr(dialog, DWLP_USER, (LONG_PTR)&retval);
		char *menu = Get_New_Menu()->Background;
		Load_Title_Screen(menu, HiddenSurface, &CCPalette);
		Draw_Version_Text(HiddenSurface);
		Update_Visible_Surface();
		OwnerDraw::Move_Dialog(dialog, -1, (HiddenSurface->Get_Height() - 400) / 2 + 147);
		OwnerDraw::Display_Dialog(dialog);
		SetFocus(MainWindow);

		do {
			if (OwnerDraw::Dialog_Message_Handler() == true || UpdateService::Instance().Is_Exit_Requested()) {
				retval = SEL_EXIT;
			}

			Title_Screen_Restore();

			if (Keyboard->Check()) {
				KeyNumType input = Keyboard->Get();

				switch ((unsigned int)input) {
					case (KN_V | KN_CTRL_BIT):
						ShowWindow(dialog, SW_HIDE);
						UpdateWindow(MainWindow);
						Version_Dialog();
						ShowWindow(dialog, SW_SHOW);
						UpdateWindow(dialog);
						SetFocus(MainWindow);
						break;

					case VK_C | KN_CTRL_BIT | KN_ALT_BIT:
						retval = SEL_VIEW_CREDITS;
						break;

					default:
						if ((input & KN_RLSE_BIT) == 0) {
							if (Cheat_Key_Process((char)input) == true) {
								Sound_Effect(Rule->OptionsChanged);
								Title_Screen_Restore(true);
							}
						}
						break;
				}
			}
		}
		while (retval == SEL_NONE);

		OwnerDraw::End_Dialog(dialog);

		/*
		 * Seed cryptographic random number generator.
		 */
		SYSTEMTIME t;
		GetSystemTime(&t);
		CryptRandom.Seed_Byte(t.wMilliseconds);
	} else {
		retval = SEL_EXIT;
	}

	SetFocus(MainWindow);
	return(retval);
}


/// <summary>
/// Handles the messages for the main menu dialog.
/// This routine records the button the player pressed into the result that Main_Menu is
/// waiting upon, and greys out the load button when there is nothing to load.
/// </summary>
INT_PTR CALLBACK Main_Menu_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
	int * res;

	INT_PTR rc = OwnerDraw::Default_Dialog_Proc(window, message, wparam, lparam);
	if (rc) {
		return(rc);
	}

	res = (int *) GetWindowLongPtr(window, DWLP_USER);

	switch (message) {
		case WM_INITDIALOG: {
			HWND control = GetDlgItem(window, IDC_LOAD_MISSION);
			if (control) {
				if (LoadOptionsClass().Files_Present() == true) {
					EnableWindow(control, TRUE);
					return(FALSE);
				}
				EnableWindow(control, FALSE);
			}
		}
		break;

		case WM_COMMAND: {
			switch (LOWORD(wparam)) {
				case IDC_OPTIONS:
					*res = SEL_OPTIONS;
					break;

				case IDC_EXIT_GAME:
					*res = SEL_EXIT;
					break;

				case IDC_INTRO:
					*res = SEL_INTRO;
					break;

				case IDC_NEWCAMPAIGN:
					*res = SEL_CAMPAIGN_GAME;
					break;

				case IDC_MULTIPLAYER_GAME:
					*res = SEL_MULTIPLAYER_GAME;
					break;

				case IDC_LOAD_MISSION:
					*res = SEL_LOAD_GAME;
					break;
			}
		}
		break;
	}

	return(false);
}


/// <summary>
/// Redraws the title screen if the display surfaces have been lost.
/// The menu dialogs call this routine from their message loops, so that the background
/// comes back after the display has been taken away and handed back to the game.
/// </summary>
/// <param name="force">Should the title screen be redrawn even if nothing was lost?</param>
void Title_Screen_Restore(bool force)
{
	if (force == true) {
		HiddenSurface->Fill(0);
		char *menu = Get_New_Menu()->Background;
		Load_Title_Screen(menu, HiddenSurface, &CCPalette);
		Draw_Version_Text(HiddenSurface);
		Update_Visible_Surface(HiddenSurface);
	}
}


/// <summary>
/// Draws the version and copyright text onto the surface.
/// This routine is used to stamp the bottom right corner of the title screen. It does
/// nothing at all until the color schemes have been loaded.
/// </summary>
/// <param name="surface">The surface to print the version text upon.</param>
void Draw_Version_Text(Surface * surface)
{
	char version[128];
	Rect rect;

	if (Fetch_Scheme_By_Name("Green") == NULL) {
		return;
	}

	version[0] = '\0';
	strcpy(version, Version_Name());

	Cheat_Version_Suffix(version);

	rect = surface->Get_Rect();

	int text_x = rect.X + rect.Width - 2;
	int text_y_ver = rect.Y + rect.Height - 20;
	int text_y_cpr = rect.Y + rect.Height - 10;

	// Anchor cleanly relative to centered 4:3 menu box at high resolutions (1080p, 1440p, 4K)
	if (rect.Width > 640 || rect.Height > 400) {
		int menu_x = (rect.Width - 640) / 2;
		int menu_y = (rect.Height - 400) / 2;
		text_x = menu_x + 640 - 4;
		text_y_ver = menu_y + 400 - 22;
		text_y_cpr = menu_y + 400 - 10;
	}

	Fancy_Text_Print(
		"V%s",
		*surface,
		rect,
		Point2D(text_x, text_y_ver),
		Fetch_Scheme_By_Name("Green"),
		TBLACK,
		(TextPrintType)(TPF_6POINT|TPF_DROPSHADOW|TPF_RIGHT),
		version
	);

	Fancy_Text_Print(
		Fetch_String(TXT_COPYRIGHT),
		*surface,
		rect,
		Point2D(text_x, text_y_cpr),
		Fetch_Scheme_By_Name("Green"),
		TBLACK,
		(TextPrintType)(TPF_6POINT|TPF_DROPSHADOW|TPF_RIGHT)
	);
}


class CreateTeamCommandClass : public CommandClass
{
	public:
		CreateTeamCommandClass(int team) : Team(team) {}

		virtual char const * Get_Unique_Name(void) const {
			char buf[64];
			snprintf(buf, sizeof(buf), "TeamCreate_%d", Team);
			UniqueBuf = buf;
			return(UniqueBuf.c_str());
		}
		virtual char const * Get_Display_Name(void) const {
			char buf[128];
			snprintf(buf, sizeof(buf), Fetch_String(TXT_CREATE_TEAM), Team);
			DisplayBuf = buf;
			return(DisplayBuf.c_str());
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_TEAM)));
		}
		virtual char const * Get_Description(void) const {
			char buf[256];
			snprintf(buf, sizeof(buf), Fetch_String(TXT_CREATE_TEAM_DESC), Team);
			DescBuf = buf;
			return(DescBuf.c_str());
		}

		virtual void Execute(void) const {
			for (int i = 0; i < Technos.Count(); i++) {
				TechnoClass * obj = Technos[i];
				if (obj && !obj->IsInLimbo && obj->House->Is_Player_Control()) {
					if (obj->Group == Team - 1) {
						obj->Group = -1;
					}
					if (obj->IsSelected) {
						obj->Group = Team - 1;
					}
				}
			}
		}

	private:
		int Team;
		mutable std::string UniqueBuf;
		mutable std::string DisplayBuf;
		mutable std::string DescBuf;
};


class SelectTeamCommandClass : public CommandClass
{
	public:
		SelectTeamCommandClass(int team) : Team(team) {}

		virtual char const * Get_Unique_Name(void) const {
			char buf[64];
			snprintf(buf, sizeof(buf), "TeamSelect_%d", Team);
			UniqueBuf = buf;
			return(UniqueBuf.c_str());
		}
		virtual char const * Get_Display_Name(void) const {
			char buf[128];
			snprintf(buf, sizeof(buf), Fetch_String(TXT_SELECT_TEAM), Team);
			DisplayBuf = buf;
			return(DisplayBuf.c_str());
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_TEAM)));
		}
		virtual char const * Get_Description(void) const {
			char buf[256];
			snprintf(buf, sizeof(buf), Fetch_String(TXT_SELECT_TEAM_DESC), Team);
			DescBuf = buf;
			return(DescBuf.c_str());
		}

		virtual void Execute(void) const {
			Map.Power_Mode_Control(0);
			Map.Waypoint_Mode_Control(0);
			Map.Repair_Mode_Control(0);
			Map.Sell_Mode_Control(0);

			bool already = CurrentObject.Count() > 0 && CurrentObject[0]->Is_Foot() && ((FootClass *)CurrentObject[0])->Group == (Team - 1);
			if (CurrentObject.Count() > 0 && !already) {
				Unselect_All();
			}
			for (int i = 0; i < Technos.Count(); i++) {
				TechnoClass * obj = Technos[i];
				if (obj && !obj->IsInLimbo && obj->Group == (Team - 1) && obj->House->Is_Player_Control()) {
					if (!obj->IsSelected) {
						obj->Select();
						AllowVoice = false;
					}
				}
			}
			AllowVoice = false;
			TechnoClass::Reset_Action_Line_Timer();

			// A second press within half a second brings a team that was already selected into view.
			int now = TickCount;
			bool repeat = already && LastTeam == Team && LastTick >= 0 && now - LastTick < TIMER_SECOND / 2;
			LastTeam = Team;
			LastTick = now;
			if (repeat && CurrentObject.Count() > 0) {
				Point2D pixel;
				if (!TacticalMap->Coord_To_Pixel(CurrentObject[0]->Center_Coord(), pixel)) {
					Map.Center_Map();
					Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
				}
			}
		}

	private:
		int Team;
		mutable std::string UniqueBuf;
		mutable std::string DisplayBuf;
		mutable std::string DescBuf;

		inline static int LastTeam = -1;
		inline static int LastTick = -1;
};


class AddTeamCommandClass : public CommandClass
{
	public:
		AddTeamCommandClass(int team) : Team(team) {}

		virtual char const * Get_Unique_Name(void) const {
			char buf[64];
			snprintf(buf, sizeof(buf), "TeamAddSelect_%d", Team);
			UniqueBuf = buf;
			return(UniqueBuf.c_str());
		}
		virtual char const * Get_Display_Name(void) const {
			char buf[128];
			snprintf(buf, sizeof(buf), Fetch_String(TXT_ADD_SELECT_TEAM), Team);
			DisplayBuf = buf;
			return(DisplayBuf.c_str());
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_TEAM)));
		}
		virtual char const * Get_Description(void) const {
			char buf[256];
			snprintf(buf, sizeof(buf), Fetch_String(TXT_ADD_SELECT_TEAM_DESC), Team);
			DescBuf = buf;
			return(DescBuf.c_str());
		}

		virtual void Execute(void) const {
			Map.Power_Mode_Control(0);
			Map.Waypoint_Mode_Control(0);
			Map.Repair_Mode_Control(0);
			Map.Sell_Mode_Control(0);

			for (int i = 0; i < Technos.Count(); i++) {
				TechnoClass * obj = Technos[i];

				if (obj && !obj->IsInLimbo && obj->Group == Team-1 && obj->House->Is_Player_Control()) {

					if (!obj->IsSelected) {
						obj->Select();
						AllowVoice = false;
					}
				}
			}
		}

	private:
		int Team;
		mutable std::string UniqueBuf;
		mutable std::string DisplayBuf;
		mutable std::string DescBuf;
};


class CenterTeamCommandClass : public CommandClass
{
	public:
		CenterTeamCommandClass(int team) : Team(team) {}

		virtual char const * Get_Unique_Name(void) const {
			char buf[64];
			snprintf(buf, sizeof(buf), "TeamCenter_%d", Team);
			UniqueBuf = buf;
			return(UniqueBuf.c_str());
		}
		virtual char const * Get_Display_Name(void) const {
			char buf[128];
			snprintf(buf, sizeof(buf), Fetch_String(TXT_CENTER_TEAM), Team);
			DisplayBuf = buf;
			return(DisplayBuf.c_str());
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_TEAM)));
		}
		virtual char const * Get_Description(void) const {
			char buf[256];
			snprintf(buf, sizeof(buf), Fetch_String(TXT_CENTER_TEAM_DESC), Team);
			DescBuf = buf;
			return(DescBuf.c_str());
		}

		virtual void Execute(void) const {
			Map.Power_Mode_Control(0);
			Map.Waypoint_Mode_Control(0);
			Map.Repair_Mode_Control(0);
			Map.Sell_Mode_Control(0);

			if (CurrentObject.Count() && (!CurrentObject[0]->Is_Foot() || ((TechnoClass *)CurrentObject[0])->Group != Team - 1)) {
				Unselect_All();
			}

			for (int i = 0; i < Technos.Count(); i++) {
				TechnoClass * obj = Technos[i];
				if (obj && !obj->IsInLimbo && obj->Group == Team - 1 && obj->House->Is_Player_Control()) {
					if (!obj->IsSelected) {
						obj->Select();
						AllowVoice = false;
					}
				}
			}

			Map.Center_Map();
			Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
			AllowVoice = true;
		}

	private:
		int Team;
		mutable std::string UniqueBuf;
		mutable std::string DisplayBuf;
		mutable std::string DescBuf;
};


class PrevObjectCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("PreviousObject");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_PREV_OBJECT));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_SELECTION)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_PREV_OBJECT_DESC));
		}

		virtual void Execute(void) const {
			Map.Power_Mode_Control(0);
			Map.Waypoint_Mode_Control(0);
			Map.Repair_Mode_Control(0);
			Map.Sell_Mode_Control(0);

			ObjectClass * obj = Map.Prev_Object(CurrentObject.Count() ? CurrentObject[0] : NULL);

			if (obj != NULL) {
				Unselect_All();
				obj->Select();
				Map.Center_Map();
				Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
			}
		}
};


class StopCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("StopObject");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_STOP_OBJECT));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_CONTROL)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_STOP_OBJECT_DESC));
		}

		virtual void Execute(void) const {
			if (CurrentObject.Count() > 0) {
				for (int index = 0; index < CurrentObject.Count(); index++) {
					ObjectClass const * tech = CurrentObject[index];

					if (tech != NULL && (tech->Can_Player_Move() || tech->Can_Player_Fire())) {
						OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::IDLE, TargetClass(tech)));
					}
				}
				Sound_Effect(Rule->StopSound);
			}
		}
};


class DeployCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("DeployObject");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_DEPLOY_OBJECT));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_CONTROL)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_DEPLOY_OBJECT_DESC));
		}

		virtual void Execute(void) const {
			if (CurrentObject.Count() > 0) {
				bool done = false;
				AllowVoice = true;
				for (int index = 0; index < CurrentObject.Count(); index++) {
					ObjectClass * obj = CurrentObject[index];
					if (BuildingLight_Mode_Order(obj)) {
						done = true;	// The player's Light Tower steps its mode (spotlight.h).
						continue;
					}
					if (obj != NULL && (obj->Can_Player_Move() || obj->Can_Player_Fire())) {
						TechnoClass * tech = dynamic_cast<TechnoClass *>(obj);
						if (tech == NULL || (tech->Can_Attack_Now() && tech->Can_Deploy_Now())) {
							OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::DEPLOY, TargetClass(obj)));
							if (tech != NULL) {
								UnitChatter::Note_Order(tech, MISSION_UNLOAD, NULL, NULL);
								if (AllowVoice) {
									tech->Response_Move();
								}
							}
							if (tech == NULL || !tech->Cargo.Is_Something_Attached()) {
								done = true;
							}
							AllowVoice = false;
						}
					}
				}
				AllowVoice = true;
				if (done == true) {
					Sound_Effect(Rule->DeploySound);
				}
			}
		}
};


class GuardCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("GuardObject");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_GUARD));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_CONTROL)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_GUARD_DESC));
		}

		virtual void Execute(void) const {
			if (CurrentObject.Count() > 0) {
				AllowVoice = true;
				for (int index = 0; index < CurrentObject.Count(); index++) {
					TechnoClass * tech = dynamic_cast<TechnoClass *>(CurrentObject[index]);/// should be CurrentObject[index]->As_TechnoClass() but causes regswaps
					if (tech == NULL || !tech->Can_Player_Move()) {
						continue;
					}

					// An unarmed harvester cannot guard, so the key sends it back to work unless it is unloading.
					UnitClass * unit = (tech->RTTI == RTTI_UNIT) ? static_cast<UnitClass *>(tech) : NULL;
					if (unit != NULL && (unit->Class->IsToHarvest || unit->Class->IsToVeinHarvest)) {
						if (unit->Get_Mission() != MISSION_UNLOAD && !unit->IsDumping) {
							unit->Player_Assign_Mission(MISSION_HARVEST);
							AllowVoice = false;
						}
						continue;
					}

					if (tech->Can_Player_Fire()) {
						// Without an anchor cell the object guards where it stands instead of walking to its destination.
						tech->Player_Assign_Mission(MISSION_GUARD_AREA);
						AllowVoice = false;

						// The Guard order is also the guard stance, the default.
						if (Order_Modes_Available() && Order_Can_Hold_Ground(tech)) {
							Order_Send_Stance(static_cast<FootClass *>(tech), STANCE_GUARD);
						}
					}
				}
				Sound_Effect(Rule->GuardSound);
				AllowVoice = true;
			}
		}
};


class ScatterCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ScatterObject");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SCATTER));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_CONTROL)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SCATTER_DESC));
		}

		virtual void Execute(void) const {
			if (CurrentObject.Count() > 0) {
				for (int index = 0; index < CurrentObject.Count(); index++) {
					ObjectClass const * tech = CurrentObject[index];

					if (tech != NULL && tech->Can_Player_Move()) {
						OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::SCATTER, TargetClass(tech)));
					}
				}
				Sound_Effect(Rule->ScatterSound);
			}
		}
};


class CenterViewCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("CenterView");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_CENTER_VIEW));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_SELECTION)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_CENTER_VIEW_DESC));
		}

		virtual void Execute(void) const {
			if (CurrentObject.Count() > 0) {
				Map.Center_Map();
				Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
			}
		}
};


class CenterBaseCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("CenterBase");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_CENTER_BASE));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_SELECTION)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_CENTER_BASE_DESC));
		}

		virtual void Execute(void) const {

			Coord conyard_coord = COORD_NONE;
			Coord any_building_coord = COORD_NONE;
			int index = 0;
			bool none = true;

			if (PlayerPtr->CurBuildings) {
				for (index = 0; index < Buildings.Count(); index++) {
					none = false;
					BuildingClass * building = Buildings[index];

					if (building != NULL && !building->IsInLimbo && building->House->Is_Player_Control()) {
						if (Rule->BuildConst.Is_In_List(building->Class)) {
							conyard_coord = building->Center_Coord();
							if (building->IsLeader) {
								break;
							}
						} else if (any_building_coord == COORD_NONE) {
							any_building_coord = building->Center_Coord();
						}
					}
				}
			}

			if (!none) {
				if (any_building_coord == COORD_NONE && conyard_coord == COORD_NONE) {
					none = true;
				}
			}

			if (none) {
				if (PlayerPtr->CurUnits) {
					for (index = 0; index < Units.Count(); index++) {
						UnitClass * unit = Units[index];
						if (unit != NULL && !unit->IsInLimbo && unit->House->Is_Player_Control() && Rule->Is_Base_Unit(unit->Class)) {
							conyard_coord = unit->Center_Coord();
							break;
						}
					}
				}
			}

			if (conyard_coord != COORD_NONE) {
				TacticalMap->Set_Tactical_Position(conyard_coord);
			} else if (any_building_coord != COORD_NONE) {
				TacticalMap->Set_Tactical_Position(any_building_coord);
			}

			if (Map.PendingObject) {
				Map.Set_Cursor_Pos();
			}

			Map.Break_Follow_Mode();
			Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
		}
};


class AllianceCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ToggleAlliance");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_ALLIANCE));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_CONTROL)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_ALLIANCE_DESC));
		}

		virtual void Execute(void) const {
			if (Session.Type != GAME_NORMAL && !Scen->Special.IsAllianceFixed && Session.Options.AlliesAllowed) {
				if (CurrentObject.Count() && !PlayerPtr->IsDefeated) {
					if (CurrentObject[0]->Owner_HouseClass() != PlayerPtr && CurrentObject[0]->Owner_HouseClass()->IsHuman) {
						OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::ALLY, CurrentObject[0]->Owner()));
					}
				}
			}
		}
};


class SelectViewCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("SelectView");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SELECT_VIEW));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_SELECTION)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SELECT_VIEW_DESC));
		}

		virtual void Execute(void) const {
			TacticalMap->Select_These(TacticalRect);
//			TacticalMap->Select_These(TacticalMap->Pixel_To_Coord(TacticalRect.Top_Left()), TacticalMap->Pixel_To_Coord(TacticalRect.Bottom_Right()));
		}
};


class ToggleRepairCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ToggleRepair");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_REPAIR_MODE));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_REPAIR_MODE_DESC));
		}

		virtual void Execute(void) const {
			Map.Repair_Mode_Control(-1);
		}
};


class ToggleSellCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ToggleSell");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SELL_MODE));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SELL_MODE_DESC));
		}

		virtual void Execute(void) const {
			Map.Sell_Mode_Control(-1);
		}
};


class TogglePowerCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("TogglePower");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_POWER_MODE));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_POWER_MODE_DESC));
		}

		virtual void Execute(void) const {
			Map.Power_Mode_Control(-1);
		}
};


class CenterREventCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("CenterOnRadarEvent");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_RADAR_EVENT));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_RADAR_EVENT_DESC));
		}

		virtual void Execute(void) const {
			Cell cell = LastRadarEventCell;

			if (cell != Cell(0,0)) {
				Coord coord = cell;
				int h = (Map[coord].Height * CELL_LEPTON);
				coord -= Coord(h / 2, h / 2);
				TacticalMap->Set_Tactical_Position(coord);

				if (Map.PendingObject != NULL) {
					Map.Set_Cursor_Pos();
				}
			}
		}
};


class ToggleRadarCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ToggleRadar");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_RADAR_TOGGLE));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_RADAR_TOGGLE_DESC));
		}

		virtual void Execute(void) const {
			Map.Zoom_Mode_Control();
		}
};


class SidebarUpCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("SidebarUp");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SIDEBAR_UP));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SIDEBAR_UP_DESC));
		}

		virtual void Execute(void) const {
			Map.SidebarClass::Scroll(true, -1);
		}
};


class LSidebarUpCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("LeftSidebarUp");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_LSIDEBAR_UP));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_LSIDEBAR_UP_DESC));
		}

		virtual void Execute(void) const {
			Map.SidebarClass::Scroll(true, 0);
		}
};


class RSidebarUpCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("RightSidebarUp");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_RSIDEBAR_UP));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_RSIDEBAR_UP_DESC));
		}

		virtual void Execute(void) const {
			Map.SidebarClass::Scroll(true, 1);
		}
};


class SidebarPageUpCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("SidebarPageUp");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SIDEBAR_PGUP));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SIDEBAR_PGUP_DESC));
		}

		virtual void Execute(void) const {
			Map.SidebarClass::Page(true, -1);
		}
};


class LSidebarPageUpCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("LeftSidebarPageUp");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_LSIDEBAR_PGUP));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_LSIDEBAR_PGUP_DESC));
		}

		virtual void Execute(void) const {
			Map.SidebarClass::Page(true, 0);
		}
};


class RSidebarPageUpCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("RightSidebarPageUp");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_RSIDEBAR_PGUP));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_RSIDEBAR_PGUP_DESC));
		}

		virtual void Execute(void) const {
			Map.SidebarClass::Page(true, 1);
		}
};


/*
**	Camera zoom (observerzoom.h): one step closer or further, about the view's centre. The unique
**	names are kept so saved key bindings still load. Where the zoom is not allowed the keys do nothing.
*/
class ObserverZoomInCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ObserverZoomIn");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Camera zoom in");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Zooms the view in.");
		}

		virtual void Execute(void) const {
			Camera_Zoom_Step(1.0f, false);
		}
};


class ObserverZoomOutCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ObserverZoomOut");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Camera zoom out");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Zooms the view out.");
		}

		virtual void Execute(void) const {
			Camera_Zoom_Step(-1.0f, false);
		}
};


class CameraZoomResetCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("CameraZoomReset");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Camera zoom reset");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Returns the view to 1x.");
		}

		virtual void Execute(void) const {
			Camera_Zoom_Reset_View();
		}
};


class SidebarDownCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("SidebarDown");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SIDEBAR_DOWN));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SIDEBAR_DOWN_DESC));
		}

		virtual void Execute(void) const {
			Map.SidebarClass::Scroll(false, -1);
		}
};


class LSidebarDownCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("LeftSidebarDown");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_LSIDEBAR_DOWN));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_LSIDEBAR_DOWN_DESC));
		}

		virtual void Execute(void) const {
			Map.SidebarClass::Scroll(false, 0);
		}
};


class RSidebarDownCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("RightSidebarDown");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_RSIDEBAR_DOWN));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_RSIDEBAR_DOWN_DESC));
		}

		virtual void Execute(void) const {
			Map.SidebarClass::Scroll(false, 1);
		}
};


class SidebarPageDownCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("SidebarPageDown");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SIDEBAR_PGDN));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SIDEBAR_PGDN_DESC));
		}

		virtual void Execute(void) const {
			Map.SidebarClass::Page(false, -1);
		}
};


class LSidebarPageDownCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("LeftSidebarPageDown");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_LSIDEBAR_PGDN));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_LSIDEBAR_PGDN_DESC));
		}

		virtual void Execute(void) const {
			Map.SidebarClass::Page(false, 0);
		}
};


class RSidebarPageDownCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("RightSidebarPageDown");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_RSIDEBAR_PGDN));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_RSIDEBAR_PGDN_DESC));
		}

		virtual void Execute(void) const {
			Map.SidebarClass::Page(false, 1);
		}
};


class OptionsCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("Options");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_OPTIONS));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_OPTIONS_DESC));
		}

		virtual void Execute(void) const {
			Queue_Options();
		}
};


class ScrollNCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ScrollNorth");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SCROLL_N));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SCROLL_N_DESC));
		}

		virtual void Execute(void) const {
			int distance = 34;
			Map.Scroll_Map(FACING_N, distance, true);
		}
};


class ScrollSCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ScrollSouth");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SCROLL_S));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SCROLL_S_DESC));
		}

		virtual void Execute(void) const {
			int distance = 34;
			Map.Scroll_Map(FACING_S, distance, true);
		}
};


class ScrollECommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ScrollEast");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SCROLL_E));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SCROLL_E_DESC));
		}

		virtual void Execute(void) const {
			int distance = 34;
			Map.Scroll_Map(FACING_E, distance, true);
		}
};


class ScrollWCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ScrollWest");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SCROLL_W));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SCROLL_W_DESC));
		}

		virtual void Execute(void) const {
			int distance = 34;
			Map.Scroll_Map(FACING_W, distance, true);
		}
};


class ScrollNECommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ScrollNorthEast");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SCROLL_NE));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SCROLL_NE_DESC));
		}

		virtual void Execute(void) const {
			int distance = 34;
			Map.Scroll_Map(FACING_NE, distance, true);
		}
};


class ScrollSECommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ScrollSouthEast");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SCROLL_SE));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SCROLL_SE_DESC));
		}

		virtual void Execute(void) const {
			int distance = 34;
			Map.Scroll_Map(FACING_SE, distance, true);
		}
};


class ScrollSWCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ScrollSouthWest");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SCROLL_SW));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SCROLL_SW_DESC));
		}

		virtual void Execute(void) const {
			int distance = 34;
			Map.Scroll_Map(FACING_SW, distance, true);
		}
};


class ScrollNWCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ScrollNorthWest");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SCROLL_NW));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SCROLL_NW_DESC));
		}

		virtual void Execute(void) const {
			int distance = 34;
			Map.Scroll_Map(FACING_NW, distance, true);
		}
};


/// <summary>
/// Scrolls the view as far as it goes in one direction.
/// </summary>
static void Jump_Camera(FacingType facing)
{
	// The tactical position is clamped to the map, so any distance of at least the map size lands on its edge.
	int distance = Cell_To_Lepton(std::max(Map.PlayRect.Width, Map.PlayRect.Height));
	Map.Scroll_Map(facing, distance, true);
}


class JumpCameraWCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("JumpCameraWest");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_JUMP_CAMERA_W));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_JUMP_CAMERA_W_DESC));
		}

		virtual void Execute(void) const {
			Jump_Camera(FACING_W);
		}
};


class JumpCameraECommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("JumpCameraEast");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_JUMP_CAMERA_E));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_JUMP_CAMERA_E_DESC));
		}

		virtual void Execute(void) const {
			Jump_Camera(FACING_E);
		}
};


class JumpCameraNCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("JumpCameraNorth");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_JUMP_CAMERA_N));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_JUMP_CAMERA_N_DESC));
		}

		virtual void Execute(void) const {
			Jump_Camera(FACING_N);
		}
};


class JumpCameraSCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("JumpCameraSouth");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_JUMP_CAMERA_S));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_JUMP_CAMERA_S_DESC));
		}

		virtual void Execute(void) const {
			Jump_Camera(FACING_S);
		}
};


class View1CommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("View1");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_VIEW_BOOKMARK1));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_VIEW_BOOKMARK1_DESC));
		}

		virtual void Execute(void) const {
			Coord coord(Scen->Views[0]);
			coord.Z = Map.Get_Height_GL(coord);
			TacticalMap->Set_Tactical_Position(coord);
			if (Map.PendingObject) {
				Map.Set_Cursor_Pos();
			}
		}
};


class View2CommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("View2");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_VIEW_BOOKMARK2));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_VIEW_BOOKMARK2_DESC));
		}

		virtual void Execute(void) const {
			Coord coord(Scen->Views[1]);
			coord.Z = Map.Get_Height_GL(coord);
			TacticalMap->Set_Tactical_Position(coord);
			if (Map.PendingObject) {
				Map.Set_Cursor_Pos();
			}
		}
};


class View3CommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("View3");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_VIEW_BOOKMARK3));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_VIEW_BOOKMARK3_DESC));
		}

		virtual void Execute(void) const {
			Coord coord(Scen->Views[2]);
			coord.Z = Map.Get_Height_GL(coord);
			TacticalMap->Set_Tactical_Position(coord);
			if (Map.PendingObject) {
				Map.Set_Cursor_Pos();
			}
		}
};


class View4CommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("View4");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_VIEW_BOOKMARK4));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_VIEW_BOOKMARK4_DESC));
		}

		virtual void Execute(void) const {
			Coord coord(Scen->Views[3]);
			coord.Z = Map.Get_Height_GL(coord);
			TacticalMap->Set_Tactical_Position(coord);
			if (Map.PendingObject) {
				Map.Set_Cursor_Pos();
			}
		}
};


class SetView1CommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("SetView1");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SET_BOOKMARK1));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SET_BOOKMARK1_DESC));
		}

		virtual void Execute(void) const {
			Point2D pixel = TacticalMap->Get_Relative_Tactical_Position();
			Scen->Views[0] = TacticalMap->Pixel_To_Cell(pixel);
		}
};


class SetView2CommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("SetView2");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SET_BOOKMARK2));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SET_BOOKMARK2_DESC));
		}

		virtual void Execute(void) const {
			Point2D pixel = TacticalMap->Get_Relative_Tactical_Position();
			Scen->Views[1] = TacticalMap->Pixel_To_Cell(pixel);
		}
};


class SetView3CommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("SetView3");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SET_BOOKMARK3));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SET_BOOKMARK3_DESC));
		}

		virtual void Execute(void) const {
			Point2D pixel = TacticalMap->Get_Relative_Tactical_Position();
			Scen->Views[2] = TacticalMap->Pixel_To_Cell(pixel);
		}
};


class SetView4CommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("SetView4");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SET_BOOKMARK4));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SET_BOOKMARK4_DESC));
		}

		virtual void Execute(void) const {
			Point2D pixel = TacticalMap->Get_Relative_Tactical_Position();
			Scen->Views[3] = TacticalMap->Pixel_To_Cell(pixel);
		}
};


class FollowCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("Follow");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_FOLLOW));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_FOLLOW_DESC));
		}

		virtual void Execute(void) const {
			if (CurrentObject.Count() != 0 && Map.Object_To_Follow() == NULL) {
				Map.Set_To_Follow(CurrentObject[0]);
			} else {
				Map.Break_Follow_Mode();
			}
		}
};


class NextObjectCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("NextObject");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_NEXT_OBJECT));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_SELECTION)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_NEXT_OBJECT_DESC));
		}

		virtual void Execute(void) const {
			Map.Power_Mode_Control(0);
			Map.Waypoint_Mode_Control(0);
			Map.Repair_Mode_Control(0);
			Map.Sell_Mode_Control(0);

			ObjectClass * obj = Map.Next_Object(CurrentObject.Count() ? CurrentObject[0] : NULL);

			if (obj != NULL) {
				Unselect_All();
				obj->Select();
				Map.Center_Map();
				Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
			}
		}
};

/*
 * Toggles waypoint mode
 */
class WaypointCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("WaypointMode");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_WAYPOINTMODE));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_WAYPOINTMODE_DESC));
		}
		virtual void Execute(void) const {
			Map.Waypoint_Mode_Control(-1);
		}
};

class ChatLogCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ChatLog");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Chat panel");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String(TXT_CHAT));
		}
		virtual char const * Get_Description(void) const {
			return("Opens or closes the chat panel: everything said and announced this game, with a line to type in. Escape also closes it.");
		}

		virtual void Execute(void) const {
			Hud_Log_Toggle();
		}
};


class TauntMenuCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("TauntMenu");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Taunt menu");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String(TXT_CHAT));
		}
		virtual char const * Get_Description(void) const {
			return("Opens the taunts on the command bar: hold the key, point at a taunt and let go to send it, or tap the key and click one. The keys 1 to 9 and 0 send the first ten. Skirmish and network games only.");
		}

		virtual void Execute(void) const {
			Hud_Taunt_Toggle();
		}
};


class GiveCreditsCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("GiveCredits");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Give credits");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String(TXT_CONTROL));
		}
		virtual char const * Get_Description(void) const {
			return("Opens the gifts of credits on the command bar: hold the key, point at a sum and let go to give it to an ally, or tap the key and click one. With something of an ally's selected, the gift is for that ally. Skirmish and network games only.");
		}

		virtual void Execute(void) const {
			Hud_Give_Toggle();
		}
};


class SuperweaponCommandClass : public CommandClass
{
	public:
		SuperweaponCommandClass(int number) : Number(number) {}

		virtual char const * Get_Unique_Name(void) const {
			char buf[64];
			snprintf(buf, sizeof(buf), "Superweapon%d", Number);
			UniqueBuf = buf;
			return(UniqueBuf.c_str());
		}
		virtual char const * Get_Display_Name(void) const {
			char buf[64];
			snprintf(buf, sizeof(buf), "Superweapon %d", Number);
			DisplayBuf = buf;
			return(DisplayBuf.c_str());
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			char buf[256];
			snprintf(buf, sizeof(buf), "Aims superweapon %d, counted among the cards shown at the left of the battlefield, as the number on its card: the same as clicking it. Pressing it again cancels.", Number);
			DescBuf = buf;
			return(DescBuf.c_str());
		}

		virtual void Execute(void) const {
			Hud_Super_Activate(Number);
		}

	private:
		int Number;
		mutable std::string UniqueBuf;
		mutable std::string DisplayBuf;
		mutable std::string DescBuf;
};


/*
 * Capture the screen to Screenshots\YYYY-MM-DD_HH-MM-SS.png.
 */
class ScreenCaptureCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ScreenCapture");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SCRNCAP));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SCRNCAP_DESC));
		}
		virtual void Execute(void) const {
			ScreenCapture_Trigger();
		}
};


class ScreenCaptureCleanCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ScreenCaptureClean");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Clean Screenshot");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Take a screenshot of the battlefield without the interface. Saved as a PNG file in the Screenshots folder.");
		}
		virtual void Execute(void) const {
			ScreenCapture_Trigger_Clean();
		}
};


class ScreenCaptureAreaCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ScreenCaptureArea");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Area Screenshot");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Drag a rectangle on screen to save a cropped PNG file in the Screenshots folder.");
		}
		virtual void Execute(void) const {
			ScreenCapture_Start_Area_Select();
		}
};


class ClipRecordToggleCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ClipRecordToggle");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Record Video Clip");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Start or stop recording an MP4 gameplay clip saved in the Clips folder.");
		}
		virtual void Execute(void) const {
			ClipCapture_Toggle_Record();
		}
};


class ClipSaveBufferCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ClipSaveBuffer");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Save Instant Replay Clip");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Save the last 15, 30, or 60 seconds from the rolling replay buffer into the Clips folder (when enabled in Options).");
		}
		virtual void Execute(void) const {
			ClipCapture_Save_Buffer();
		}
};


class PerfMonitorCycleCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("PerfMonitorCycle");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Cycle Performance Monitor");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Cycle the performance overlay through Off, Compact, Graphs, and Full.");
		}
		virtual void Execute(void) const {
			PerfMon::Cycle_Mode();
		}
};


class PerfMonitorLogToggleCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("PerfMonitorLogToggle");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Toggle Performance Logging");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Start or stop writing a CSV and summary JSON telemetry log in Debug\\PerfLogs.");
		}
		virtual void Execute(void) const {
			PerfMon::Toggle_Logging();
		}
};


/// <summary>
/// Plays the nearest allowed track in the given direction and names it on screen.
/// </summary>
static void Step_Theme(int step)
{
	int count = Theme.Max_Themes();
	if (count <= 0) {
		return;
	}

	ThemeType theme = Theme.What_Is_Playing();
	if (theme < THEME_FIRST || theme >= count) {
		theme = (step > 0) ? ThemeType(count - 1) : THEME_FIRST;
	}

	for (int tries = 0; tries < count; tries++) {
		theme = ThemeType((theme + step + count) % count);
		if (!Theme.Is_Allowed(theme)) {
			continue;
		}
		// Stopping first keeps the queue from fading the current track out or refusing the request while one is pending.
		Theme.Stop();
		Theme.Queue_Song(theme);
		char buffer[128];
		snprintf(buffer, sizeof(buffer), Fetch_String(TXT_NOW_PLAYING), Theme.Full_Name(theme));
		Session.Messages.Add_Message(NULL, 0, buffer, PlayerPtr->Scheme, TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW), TICKS_PER_SECOND * 4);
		return;
	}
}


class PrevThemeCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("PrevTheme");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_PREV_THEME));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_PREV_THEME_DESC));
		}

		virtual void Execute(void) const {
			Step_Theme(-1);
		}
};


class NextThemeCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("NextTheme");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_NEXT_THEME));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_NEXT_THEME_DESC));
		}

		virtual void Execute(void) const {
			Step_Theme(1);
		}
};


class SelectSameTypeCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("SelectType");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SELECT_TYPE));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_SELECTION)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SELECT_TYPE_DESC));
		}

		virtual void Execute(void) const {
			// A second press within half a second widens the sweep from the view to the whole map.
			int now = TickCount;
			bool widen = (LastTick >= 0) && (now - LastTick < TIMER_SECOND / 2);
			LastTick = now;

			SoughtTypes.clear();
			for (int i = 0; i < CurrentObject.Count(); i++) {
				ObjectClass * obj = CurrentObject[i];
				if (!obj->Is_Techno() || !((TechnoClass *)obj)->House->Is_Player_Control()) {
					continue;
				}
				SoughtTypes.insert(obj->TClass);
			}

			if (SoughtTypes.empty()) {
				return;
			}

			if (widen) {
				for (int i = 0; i < Technos.Count(); i++) {
					TechnoClass * techno = Technos[i];
					if (techno != NULL && techno->IsActive && techno->IsDown && Map.In_Radar(techno->Center_Coord())) {
						Select_Callback(techno);
					}
				}
			} else {
				TacticalMap->Select_These(TacticalRect, Select_Callback);
				}
			}

	private:
		/// <summary>
		/// Selects the object if it is one of the types being hunted for.
		/// This routine is handed to Select_These, and is called directly for the whole-map
		/// sweep, so that every object of a sought type under the player's control joins the
		/// selection.
		/// </summary>
		/// <param name="obj">The object being considered for selection.</param>
		/// <remarks>SoughtTypes must hold the desired types before calling this routine.</remarks>
		static void Select_Callback(ObjectClass * obj)
		{
			if (obj != NULL && obj->Is_Techno() && obj->IsDown && !obj->IsSelected && SoughtTypes.contains(obj->TClass) && ((TechnoClass *)obj)->House->Is_Player_Control()) {
				obj->Select();
			}
		}

		inline static std::unordered_set<TechnoTypeClass const *> SoughtTypes;
		inline static int LastTick = -1;
};


/// <summary>
/// Narrows a mixed selection to one tier at a time. The selection the filter started from is
/// remembered, so repeated presses cycle through its tiers and the add-lower form grows it back.
/// </summary>
class SelectionFilterClass
{
	public:
		typedef int (*TierFunction)(TechnoClass const * techno);

		SelectionFilterClass(TierFunction tier) : Tier(tier) {}

		void Execute(bool add_lower);
		void Reset(void) { LastFull.clear(); }

	private:
		typedef std::vector<TechnoClass *> TechnoList;

		static bool Same_Set(TechnoList a, TechnoList b);
		static bool Is_Union(TechnoList const & current, TechnoList const & a, TechnoList const & b);
		TechnoList Resolve_Last_Full(void) const;

		TierFunction Tier;
		std::vector<TargetClass> LastFull;
};


void SelectionFilterClass::Execute(bool add_lower)
{
	// Nothing can be selected while a building is being placed.
	if (Map.PendingObject != NULL) {
		return;
	}

	TechnoList current;
	TechnoList current_tiers[3];
	int best = 3;
	int worst = -1;
	for (int index = 0; index < CurrentObject.Count(); index++) {
		ObjectClass * obj = CurrentObject[index];
		if (obj == NULL || !obj->Is_Techno()) {
			continue;
		}
		TechnoClass * techno = (TechnoClass *)obj;
		if (!techno->House->Is_Player_Control()) {
			continue;
		}
		int tier = Tier(techno);
		current.push_back(techno);
		current_tiers[tier].push_back(techno);
		best = std::min(best, tier);
		worst = std::max(worst, tier);
	}
	if (current.empty()) {
		return;
	}

	TechnoList last_full = Resolve_Last_Full();
	TechnoList last_tiers[3];
	for (TechnoClass * techno : last_full) {
		last_tiers[Tier(techno)].push_back(techno);
	}

	bool continuing = !last_full.empty() && (Same_Set(current, last_full)
		|| Same_Set(current, last_tiers[0]) || Same_Set(current, last_tiers[1]) || Same_Set(current, last_tiers[2])
		|| Is_Union(current, last_tiers[0], last_tiers[1]) || Is_Union(current, last_tiers[0], last_tiers[2]) || Is_Union(current, last_tiers[1], last_tiers[2]));

	if (!continuing) {
		// A fresh selection starts a filter at its best tier; there is nothing to add back to yet.
		if (add_lower || best == worst) {
			return;
		}
		LastFull.clear();
		for (TechnoClass * techno : current) {
			LastFull.push_back(TargetClass(techno));
		}
		for (int tier = best + 1; tier < 3; tier++) {
			for (TechnoClass * techno : current_tiers[tier]) {
				techno->Unselect();
			}
		}
		for (TechnoClass * techno : current_tiers[best]) {
			techno->Response_Select();
		}
		return;
	}

	int next = worst;
	if (best != worst) {
		next = Same_Set(current, last_full) ? best : ((best + worst) * 2) % 3;
	} else {
		for (int tries = 0; tries < 3; tries++) {
			next = (next + 1) % 3;
			if (!last_tiers[next].empty()) {
				break;
			}
		}
	}
	if (last_tiers[next].empty()) {
		return;
	}

	if (!add_lower) {
		for (TechnoClass * techno : current) {
			techno->Unselect();
		}
	}
	for (TechnoClass * techno : last_tiers[next]) {
		techno->Select();
	}
}


bool SelectionFilterClass::Same_Set(TechnoList a, TechnoList b)
{
	std::sort(a.begin(), a.end());
	std::sort(b.begin(), b.end());
	return(a == b);
}


bool SelectionFilterClass::Is_Union(TechnoList const & current, TechnoList const & a, TechnoList const & b)
{
	if (a.empty() || b.empty() || current.size() != a.size() + b.size()) {
		return(false);
	}
	TechnoList joined(a);
	joined.insert(joined.end(), b.begin(), b.end());
	return(Same_Set(current, joined));
}


SelectionFilterClass::TechnoList SelectionFilterClass::Resolve_Last_Full(void) const
{
	TechnoList list;
	for (TargetClass const & target : LastFull) {
		TechnoClass * techno = target.As_Techno();
		if (techno != NULL && techno->IsActive && !techno->IsInLimbo && techno->House->Is_Player_Control()) {
			list.push_back(techno);
		}
	}
	return(list);
}


static int Veterancy_Tier(TechnoClass const * techno)
{
	if (techno->Veterancy.Is_Elite()) {
		return(0);
	}
	if (techno->Veterancy.Is_Veteran()) {
		return(1);
	}
	return(2);
}


static int Health_Tier(TechnoClass const * techno)
{
	double ratio = techno->Get_Health_Ratio();
	if (ratio <= Rule->ConditionRed) {
		return(0);
	}
	if (ratio <= Rule->ConditionYellow) {
		return(1);
	}
	return(2);
}


class VeterancyFilterCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("VeterancyFilter");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_VETERANCY_FILTER));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_SELECTION)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_VETERANCY_FILTER_DESC));
		}

		virtual void Execute(void) const {
			Filter.Execute(false);
		}

		inline static SelectionFilterClass Filter{&Veterancy_Tier};
};


class VeterancyFilterAddLowerCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("VeterancyFilterAddLower");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_VETERANCY_FILTER_ADD));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_SELECTION)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_VETERANCY_FILTER_ADD_DESC));
		}

		virtual void Execute(void) const {
			VeterancyFilterCommandClass::Filter.Execute(true);
		}
};


class HealthFilterCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("HealthFilter");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_HEALTH_FILTER));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_SELECTION)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_HEALTH_FILTER_DESC));
		}

		virtual void Execute(void) const {
			Filter.Execute(false);
		}

		inline static SelectionFilterClass Filter{&Health_Tier};
};


class HealthFilterAddLowerCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("HealthFilterAddLower");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_HEALTH_FILTER_ADD));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_SELECTION)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_HEALTH_FILTER_ADD_DESC));
		}

		virtual void Execute(void) const {
			HealthFilterCommandClass::Filter.Execute(true);
		}
};


class SelectOneLessCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("SelectOneLess");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_SELECT_ONE_LESS));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_SELECTION)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_SELECT_ONE_LESS_DESC));
		}

		virtual void Execute(void) const {
			if (CurrentObject.Count() > 0) {
				CurrentObject[CurrentObject.Count() - 1]->Unselect();
			}
		}
};


/// <summary>
/// Forgets the selections the veterancy and health filters were started from.
/// </summary>
void Reset_Selection_Filters(void)
{
	VeterancyFilterCommandClass::Filter.Reset();
	HealthFilterCommandClass::Filter.Reset();
}


static bool Pick_Completed_Placement(HouseClass * house, BuildingClass * & out_pending, BuildingClass * & out_builder, bool & out_is_defense)
{
	out_pending = NULL;
	out_builder = NULL;
	out_is_defense = false;
	if (house == NULL) {
		return(false);
	}
	struct Candidate {
		FactoryClass * Factory;
		bool IsDefense;
	} const candidates[2] = {
		{house->BuildingFactory, false},
		{house->DefenseFactory, true},
	};
	for (int pass = 0; pass < 2; ++pass) {
		for (Candidate const & cand : candidates) {
			if (cand.Factory == NULL || !cand.Factory->Has_Completed()) {
				continue;
			}
			TechnoClass * obj = cand.Factory->Get_Object();
			if (obj == NULL || obj->RTTI != RTTI_BUILDING) {
				continue;
			}
			// Prefer a finished item not already on the cursor so the hotkey swaps between structure and defense.
			if (pass == 0 && Map.PendingObjectPtr == obj) {
				continue;
			}
			BuildingClass * builder = obj->Who_Can_Build_Me(false, false);
			if (builder == NULL) {
				continue;
			}
			out_pending = (BuildingClass *)obj;
			out_builder = builder;
			out_is_defense = cand.IsDefense;
			return(true);
		}
	}
	return(false);
}

class ManualPlaceCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ManualPlace");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_MANUAL_PLACE));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_MANUAL_PLACE_DESC));
		}

		virtual void Execute(void) const {
			BuildingClass * pending = NULL;
			BuildingClass * builder = NULL;
			bool is_defense = false;
			if (!Pick_Completed_Placement(PlayerPtr, pending, builder, is_defense) || Map.PendingObjectPtr == pending) {
				return;
			}

			if (Map.PendingObjectPtr != NULL) {
				Map.PendingObjectPtr = NULL;
				Map.PendingObject = NULL;
				Map.PendingHouse = HOUSE_NONE;
				Map.Set_Cursor_Shape(NULL);
			}
			// Drop any superweapon cursor, so that placing the building does not return to it.
			Map.IsTargettingMode = SUPER_NONE;

			PlayerPtr->Manual_Place(builder, pending);
		}
};


/// <summary>
/// Queues another of the last completed item of one kind while the sidebar still offers it.
/// A structure is refused once its factory's queue is full, or while one of its type waits
/// to be placed: that order would do nothing.
/// </summary>
static void Repeat_Last_Production(RTTIType type, int id)
{
	if (id < 0 || !Map.Is_On_Sidebar(type, id)) {
		return;
	}

	if (type == RTTI_BUILDINGTYPE) {
		FactoryClass * factory = PlayerPtr->Fetch_Factory(type, id);
		if (factory != NULL && (factory->Is_Building_Queue_Full() || (factory->Has_Completed() && factory->Is_Currently_Producing(Fetch_Techno_Type(type, id))))) {
			Speak(VOX_NO_FACTORY);
			return;
		}
	}

	Speak(type == RTTI_INFANTRYTYPE ? VOX_TRAINING : VOX_BUILDING);
	if (!Hud_Mirror_Send(BuildQueue::COMMAND_PRODUCE, type, id, 1, false)) {
		OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::PRODUCE, type, id));
	}
}


class RepeatLastBuildingCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("RepeatLastBuilding");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_REPEAT_LAST_BUILDING));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_REPEAT_LAST_BUILDING_DESC));
		}

		virtual void Execute(void) const {
			Repeat_Last_Production(RTTI_BUILDINGTYPE, PlayerPtr->JustBuiltStructure);
		}
};


class RepeatLastInfantryCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("RepeatLastInfantry");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_REPEAT_LAST_INFANTRY));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_REPEAT_LAST_INFANTRY_DESC));
		}

		virtual void Execute(void) const {
			Repeat_Last_Production(RTTI_INFANTRYTYPE, PlayerPtr->JustBuiltInfantry);
		}
};


class RepeatLastUnitCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("RepeatLastUnit");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_REPEAT_LAST_UNIT));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_REPEAT_LAST_UNIT_DESC));
		}

		virtual void Execute(void) const {
			Repeat_Last_Production(RTTI_UNITTYPE, PlayerPtr->JustBuiltUnit);
		}
};


class RepeatLastAircraftCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("RepeatLastAircraft");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_REPEAT_LAST_AIRCRAFT));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_REPEAT_LAST_AIRCRAFT_DESC));
		}

		virtual void Execute(void) const {
			Repeat_Last_Production(RTTI_AIRCRAFTTYPE, PlayerPtr->JustBuiltAircraft);
		}
};


/// <summary>
/// Whether a quick save or load may run: a campaign or skirmish game in play that is not
/// being won or lost, with the player's input unlocked.
/// </summary>
static bool Quick_Save_Allowed(void)
{
	if (LivePlay::Active() || !ScenarioActive || Session.Play || Scen->IsInputLocked) {
		return(false);
	}
	if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH) {
		return(false);
	}
	return(!PlayerPtr->IsToWin && !PlayerPtr->IsToLose && !PlayerPtr->IsToDie);
}


class QuickSaveCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("QuickSave");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_QUICK_SAVE));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_QUICK_SAVE_DESC));
		}

		virtual void Execute(void) const {
			if (Quick_Save_Allowed()) {
				SaveManager.Request_Quick_Save();
			}
		}
};


class QuickLoadCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("QuickLoad");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_QUICK_LOAD));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_QUICK_LOAD_DESC));
		}

		virtual void Execute(void) const {
			if (!Quick_Save_Allowed()) {
				return;
			}

			// Only the quick save written in this match loads, never one another match or launch left.
			if (!SaveManager.Quick_Load_Ready()) {
				DebugString("Quick load refused: no quick save written in this match\n");
				SaveManager.Post_Save_Notice(TXT_NO_QUICKSAVE);
				return;
			}

			// The load has to wait until the frame is over, where the menu dialogs run.
			SpecialDialog = SDLG_QUICKLOAD;
		}
};


class ChatToAllCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ChatToAll");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_CHAT_TO_ALL));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String(TXT_CHAT));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_CHAT_TO_ALL_DESC));
		}

		virtual void Execute(void) const {
			if (!Chat_Begin(ChatScopeType::Everyone) && Session.Type != GAME_IPX && Session.Type != GAME_INTERNET) {
				Hud_Chat_Open();
			}
		}
};


class ChatToAlliesCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ChatToAllies");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_CHAT_TO_ALLIES));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String(TXT_CHAT));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_CHAT_TO_ALLIES_DESC));
		}

		virtual void Execute(void) const {
			// An observer holds no allies; its team is the other observers.
			if (!Chat_Begin(PlayerPtr->IsObserver ? ChatScopeType::Observers : ChatScopeType::Allies) && Session.Type != GAME_IPX && Session.Type != GAME_INTERNET) {
				Hud_Chat_Open();
			}
		}
};


class DeleteWaypointCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("DeleteWaypoint");
		}
		virtual char const * Get_Display_Name(void) const {
			return(Fetch_String(TXT_DEL_WAYPOINT));
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return(Fetch_String(TXT_DEL_WAYPOINT_DESC));
		}

		virtual void Execute(void) const {
			if (Beacon_Delete_Selected()) {
				return;
			}
			WaypointClass * waypoint = Map.DraggedWaypoint;
			bool held = (waypoint != NULL);

			// With nothing picked up, the selected path loses its last waypoint.
			if (!held) {
				if (PlayerPtr->SelectedPath == PATH_NONE) {
					return;
				}
				WaypointPathClass * path = PlayerPtr->Ensure_Path(PlayerPtr->SelectedPath);
				waypoint = path->Get_Waypoint(path->Waypoint_Count() - 1);
				if (waypoint == NULL) {
					return;
				}
			}

			char waypoint_id;
			PathType path_type = PATH_NONE;
			PlayerPtr->Fetch_Waypoint_Data(waypoint, path_type, waypoint_id);
			PlayerPtr->Ensure_Path(path_type);
			PlayerPtr->Paths[path_type]->Delete_Waypoint((int)waypoint_id);

			for (int i = Feet.Count() - 1; i >= 0; i--) {
				FootClass *foot = Feet[i];
				if (foot->House == PlayerPtr && foot->CurrentPath == path_type && foot->NextWaypoint > waypoint_id) {
					foot->NextWaypoint--;
				}
			}

			if (held) {
				Map.DraggedWaypoint = NULL;
				Show_Mouse();
			}
		}
};


extern void Hud_Run_Selection_Action(int action);
extern void Hud_Scoreboard_Toggle(void);


// The keys of the sidebar's tabs go to whoever has the sidebar: the build lists, or the map editor while time is held.
static void Open_Sidebar_Tab(int tab)
{
	if (LivePlay::Palette_Shown()) {
		LivePlay::Want({LivePlay::Action::TAB, tab});
	} else {
		Map.Set_Active_Tab(tab);
	}
}


class SidebarTab1CommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("SidebarTab1");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Structures tab");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Switches the sidebar to the Structures build tab.");
		}
		virtual void Execute(void) const {
			Open_Sidebar_Tab(0);
		}
};


class SidebarTab2CommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("SidebarTab2");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Defences tab");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Switches the sidebar to the Defences build tab.");
		}
		virtual void Execute(void) const {
			Open_Sidebar_Tab(1);
		}
};


class SidebarTab3CommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("SidebarTab3");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Infantry tab");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Switches the sidebar to the Infantry build tab.");
		}
		virtual void Execute(void) const {
			Open_Sidebar_Tab(2);
		}
};


class SidebarTab4CommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("SidebarTab4");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Vehicles tab");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Switches the sidebar to the Vehicles and aircraft build tab.");
		}
		virtual void Execute(void) const {
			Open_Sidebar_Tab(3);
		}
};


class StructureTabCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("StructureTab");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Structure tab");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Selects the Structures category tab and enters placement for a completed building when ready.");
		}
		virtual void Execute(void) const {
			bool const palette = LivePlay::Palette_Shown();
			BuildingClass * pending = NULL;
			BuildingClass * builder = NULL;
			bool is_defense = false;
			bool const found = !palette && (PlayerPtr != NULL) && Pick_Completed_Placement(PlayerPtr, pending, builder, is_defense);
			Open_Sidebar_Tab((found && is_defense) ? 1 : SidebarTabCmd::Tab_Index_For(SidebarTabCmd::Category::Structure));
			if (PlayerPtr == NULL || palette) {
				return;
			}
			if (SidebarTabCmd::Should_Start_Structure_Placement(found, Map.PendingObjectPtr == pending, builder != NULL, false)) {
				if (Map.PendingObjectPtr != NULL) {
					Map.PendingObjectPtr = NULL;
					Map.PendingObject = NULL;
					Map.PendingHouse = HOUSE_NONE;
					Map.Set_Cursor_Shape(NULL);
				}
				Map.IsTargettingMode = SUPER_NONE;
				PlayerPtr->Manual_Place(builder, pending);
			}
		}
};


class InfantryTabCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("InfantryTab");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Infantry tab");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Selects the Infantry category tab.");
		}
		virtual void Execute(void) const {
			Open_Sidebar_Tab(SidebarTabCmd::Tab_Index_For(SidebarTabCmd::Category::Infantry));
		}
};


class UnitTabCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("UnitTab");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Unit tab");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Selects the Unit category tab.");
		}
		virtual void Execute(void) const {
			Open_Sidebar_Tab(SidebarTabCmd::Tab_Index_For(SidebarTabCmd::Category::Unit));
		}
};


class SpecialTabCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("SpecialTab");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Special tab");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Selects the Special category tab without firing a super weapon.");
		}
		virtual void Execute(void) const {
			Open_Sidebar_Tab(SidebarTabCmd::Tab_Index_For(SidebarTabCmd::Category::Special));
		}
};


class ScoreboardCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ToggleScoreboard");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Scoreboard / Radar list");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Shows or hides the scoreboard in skirmish and multiplayer matches, or cycles radar zoom in classic view.");
		}

		virtual void Execute(void) const {
			Hud_Scoreboard_Toggle();
		}
};


class HarvestObjectCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("HarvestObject");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Harvest (Selected)");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Orders selected harvesters to gather Tiberium.");
		}
		virtual void Execute(void) const {
			Hud_Run_Selection_Action(4);
		}
};


class RepairObjectCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("RepairObject");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Repair (Selected)");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Starts or stops repairing the selected structures.");
		}
		virtual void Execute(void) const {
			Hud_Run_Selection_Action(5);
		}
};


class SellObjectCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("SellObject");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Sell (Selected)");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Sells the selected structures for a refund.");
		}
		virtual void Execute(void) const {
			Hud_Run_Selection_Action(6);
		}
};


class PrimaryObjectCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("PrimaryObject");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Primary Factory");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Sets the selected production building as the primary factory.");
		}
		virtual void Execute(void) const {
			Hud_Run_Selection_Action(7);
		}
};


class PowerObjectCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("PowerObject");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Toggle Power (Selected)");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Switches power off or on for the selected structures.");
		}
		virtual void Execute(void) const {
			Hud_Run_Selection_Action(8);
		}
};


class HotkeyHelpCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("HotkeyHelp");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Hotkey Help");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Displays a read-only reference of commands and their current key bindings.");
		}
		virtual void Execute(void) const {
			if (ScenarioActive) {
				SpecialDialog = SDLG_HOTKEY_HELP;
			} else {
				Shell_Hotkey_Help();
			}
		}
};


class ToggleSuperTimersCommandClass : public CommandClass
{
	public:
		virtual char const * Get_Unique_Name(void) const {
			return("ToggleSuperTimers");
		}
		virtual char const * Get_Display_Name(void) const {
			return("Toggle Super Timers");
		}
		virtual char const * Get_Category(void) const {
			return(Fetch_String((TXT_INTERFACE)));
		}
		virtual char const * Get_Description(void) const {
			return("Show or hide tactical super weapon timers outside campaign missions.");
		}
		virtual void Execute(void) const {
			Hud_Toggle_Super_Timers();
		}
};


/// <summary>
/// Gives a command a key when the keyboard file bound neither the command nor the key.
/// </summary>
static void Claim_Free_Key(KeyNumType key, CommandClass const * command)
{
	if (HotkeyCommands.Is_Present(key)) {
		return;
	}
	for (int index = 0; index < HotkeyCommands.Count(); index++) {
		if (HotkeyCommands.Fetch_By_Position(index) == command) {
			return;
		}
	}
	HotkeyCommands.Add_Index(key, command);
}


static void Apply_Default_Hotkeys(std::unordered_set<std::string> const * unbound)
{
	auto find_cmd = [](char const * name) -> CommandClass const * {
		for (int index = 0; index < AllCommands.Count(); index++) {
			if (strcmp(AllCommands[index]->Get_Unique_Name(), name) == 0) {
				return(AllCommands[index]);
			}
		}
		return(NULL);
	};
	auto claim = [&](KeyNumType key, char const * name) {
		CommandClass const * command = find_cmd(name);
		if (command == NULL || key == KN_NONE) return;
		if (unbound != NULL && unbound->count(name) != 0) return;
		Claim_Free_Key(key, command);
	};

	if (CommandClass const * delwpcmd = find_cmd("DeleteWaypoint")) {
		if (HotkeyCommands.Is_Present(KN_DELETE)) {
			HotkeyCommands.Remove_Index(KN_DELETE);
		}
		HotkeyCommands.Add_Index(KN_DELETE, delwpcmd);
	}

	if (CommandClass const * optcmd = find_cmd("Options")) {
		if (HotkeyCommands.Is_Present(KN_ESC)) {
			HotkeyCommands.Remove_Index(KN_ESC);
		}
		HotkeyCommands.Add_Index(KN_ESC, optcmd);
	}

	claim(KN_RETURN, "ChatToAll");
	claim(KN_BACKSPACE, "ChatToAllies");
	claim(KN_KEYPAD_PLUS, "ObserverZoomIn");
	claim(KN_KEYPAD_MINUS, "ObserverZoomOut");
	claim(KN_KEYPAD_ASTERISK, "CameraZoomReset");
	claim(KN_BACKSLASH, "ToggleFpsView");
	claim(KN_B, "PlaceBeacon");
	claim(KN_L, "SetDropZone");
	claim(KN_K, "DropshipBay");
	claim((KeyNumType)(KN_A | KN_ALT_BIT), "AttackMove");
	claim((KeyNumType)(KN_H | KN_ALT_BIT), "HoldGround");
	claim((KeyNumType)(KN_G | KN_ALT_BIT), "AggressiveStance");
	claim((KeyNumType)(KN_F | KN_ALT_BIT), "HoldFire");
	claim((KeyNumType)(KN_D | KN_ALT_BIT), "ReverseMove");
	claim((KeyNumType)(KN_S | KN_ALT_BIT), "ScoutOrder");
	claim((KeyNumType)(KN_P | KN_ALT_BIT), "ProneOrder");
	claim((KeyNumType)(KN_N | KN_ALT_BIT), "HordeSendNow");
	claim((KeyNumType)(KN_L | KN_CTRL_BIT), "ChatLog");
	claim((KeyNumType)(KN_T | KN_CTRL_BIT), "TauntMenu");
	claim((KeyNumType)(KN_G | KN_CTRL_BIT), "GiveCredits");
	// Plain F2 and F4: free in the stock keyboard file and in these defaults (F5 is Taunt 1, F9 the stock Bookmark 1).
	claim(KN_F2, "QuickSave");
	claim(KN_F4, "QuickLoad");
	// Backup keys when KEYBOARD.INI left capture commands unbound and the defaults are free.
	claim(KN_F11, "ScreenCapture");
	claim((KeyNumType)(KN_F11 | KN_SHIFT_BIT), "ScreenCaptureClean");
	claim((KeyNumType)(KN_F11 | KN_CTRL_BIT | KN_SHIFT_BIT), "ScreenCaptureArea");
	claim((KeyNumType)(KN_F9 | KN_SHIFT_BIT), "ClipRecordToggle");
	claim((KeyNumType)(KN_F10 | KN_SHIFT_BIT), "ClipSaveBuffer");
	claim((KeyNumType)(KN_F12 | KN_SHIFT_BIT), "PerfMonitorCycle");
	claim((KeyNumType)(KN_F12 | KN_CTRL_BIT | KN_SHIFT_BIT), "PerfMonitorLogToggle");

	claim(KN_Q, "SidebarTab1");
	claim(KN_W, "SidebarTab2");
	claim(KN_E, "SidebarTab3");
	claim(KN_R, "SidebarTab4");
	claim(KN_Z, "WaypointMode");
	claim(KN_TAB, "ToggleScoreboard");
	claim(KN_I, "HarvestObject");
	claim(KN_Y, "RepairObject");
	claim(KN_U, "SellObject");
	claim(KN_P, "PrimaryObject");
	claim(KN_O, "PowerObject");

	/*
	**	The superweapon commands take Shift+F1 to Shift+F4 where the keyboard file left them free.
	**	Plain F1 and up chat to a player in a network game, so the shifted keys are the free ones.
	*/
	for (int number = 0; number < 4; number++) {
		char name[32];
		sprintf(name, "Superweapon%d", number + 1);
		claim((KeyNumType)((KN_F1 + number) | KN_SHIFT_BIT), name);
	}

	/*
	**	The taunts take F5 to F10 and F12 where the keyboard file left them free;
	**	the seventh taunt starts unbound.
	*/
	static KeyNumType const tauntkeys[TAUNT_COUNT] = {KN_F5, KN_F6, KN_F7, KN_F8, KN_F9, KN_F10, KN_NONE, KN_F12};
	for (int taunt = 0; taunt < TAUNT_COUNT; taunt++) {
		if (tauntkeys[taunt] != KN_NONE) {
			char name[32];
			sprintf(name, "Taunt%d", taunt + 1);
			claim(tauntkeys[taunt], name);
		}
	}
}


/// <summary>
/// Builds the list of every command the player may invoke.
/// This routine is called once during startup to populate the command list, and then binds
/// the hotkeys to it. The delete and escape keys are claimed afterwards, so that no
/// keyboard file can take them away from the player; the chat keys are claimed only when
/// the file left them free.
/// </summary>
static void Init_Commands(void)
{
	AllCommands.Add(new FollowCommandClass);

	AllCommands.Add(new View1CommandClass);
	AllCommands.Add(new View2CommandClass);
	AllCommands.Add(new View3CommandClass);
	AllCommands.Add(new View4CommandClass);

	AllCommands.Add(new SetView1CommandClass);
	AllCommands.Add(new SetView2CommandClass);
	AllCommands.Add(new SetView3CommandClass);
	AllCommands.Add(new SetView4CommandClass);

	const CommandClass * optcmd = new OptionsCommandClass;
	AllCommands.Add(optcmd);

	AllCommands.Add(new ScrollNCommandClass);
	AllCommands.Add(new ScrollSCommandClass);
	AllCommands.Add(new ScrollECommandClass);
	AllCommands.Add(new ScrollWCommandClass);

	AllCommands.Add(new ScrollNECommandClass);
	AllCommands.Add(new ScrollSECommandClass);
	AllCommands.Add(new ScrollSWCommandClass);
	AllCommands.Add(new ScrollNWCommandClass);

	AllCommands.Add(new JumpCameraWCommandClass);
	AllCommands.Add(new JumpCameraECommandClass);
	AllCommands.Add(new JumpCameraNCommandClass);
	AllCommands.Add(new JumpCameraSCommandClass);

	AllCommands.Add(new SidebarUpCommandClass);
	AllCommands.Add(new LSidebarUpCommandClass);
	AllCommands.Add(new RSidebarUpCommandClass);

	AllCommands.Add(new SidebarDownCommandClass);
	AllCommands.Add(new LSidebarDownCommandClass);
	AllCommands.Add(new RSidebarDownCommandClass);

	AllCommands.Add(new SidebarPageUpCommandClass);
	AllCommands.Add(new LSidebarPageUpCommandClass);
	AllCommands.Add(new RSidebarPageUpCommandClass);

	AllCommands.Add(new SidebarPageDownCommandClass);
	AllCommands.Add(new LSidebarPageDownCommandClass);
	AllCommands.Add(new RSidebarPageDownCommandClass);

	AllCommands.Add(new CenterREventCommandClass);

	AllCommands.Add(new ToggleRadarCommandClass);
	AllCommands.Add(new TogglePowerCommandClass);
	AllCommands.Add(new ToggleSellCommandClass);
	AllCommands.Add(new ToggleRepairCommandClass);

	AllCommands.Add(new SelectViewCommandClass);

	AllCommands.Add(new AllianceCommandClass);

	AllCommands.Add(new CenterBaseCommandClass);
	AllCommands.Add(new CenterViewCommandClass);

	AllCommands.Add(new ScatterCommandClass);
	AllCommands.Add(new GuardCommandClass);
	AllCommands.Add(new StopCommandClass);
	AllCommands.Add(new DeployCommandClass);

	AllCommands.Add(new PrevObjectCommandClass);
	AllCommands.Add(new NextObjectCommandClass);

	AllCommands.Add(new CreateTeamCommandClass(1));
	AllCommands.Add(new CreateTeamCommandClass(2));
	AllCommands.Add(new CreateTeamCommandClass(3));
	AllCommands.Add(new CreateTeamCommandClass(4));
	AllCommands.Add(new CreateTeamCommandClass(5));
	AllCommands.Add(new CreateTeamCommandClass(6));
	AllCommands.Add(new CreateTeamCommandClass(7));
	AllCommands.Add(new CreateTeamCommandClass(8));
	AllCommands.Add(new CreateTeamCommandClass(9));
	AllCommands.Add(new CreateTeamCommandClass(10));

	AllCommands.Add(new SelectTeamCommandClass(1));
	AllCommands.Add(new SelectTeamCommandClass(2));
	AllCommands.Add(new SelectTeamCommandClass(3));
	AllCommands.Add(new SelectTeamCommandClass(4));
	AllCommands.Add(new SelectTeamCommandClass(5));
	AllCommands.Add(new SelectTeamCommandClass(6));
	AllCommands.Add(new SelectTeamCommandClass(7));
	AllCommands.Add(new SelectTeamCommandClass(8));
	AllCommands.Add(new SelectTeamCommandClass(9));
	AllCommands.Add(new SelectTeamCommandClass(10));

	AllCommands.Add(new AddTeamCommandClass(1));
	AllCommands.Add(new AddTeamCommandClass(2));
	AllCommands.Add(new AddTeamCommandClass(3));
	AllCommands.Add(new AddTeamCommandClass(4));
	AllCommands.Add(new AddTeamCommandClass(5));
	AllCommands.Add(new AddTeamCommandClass(6));
	AllCommands.Add(new AddTeamCommandClass(7));
	AllCommands.Add(new AddTeamCommandClass(8));
	AllCommands.Add(new AddTeamCommandClass(9));
	AllCommands.Add(new AddTeamCommandClass(10));

	AllCommands.Add(new CenterTeamCommandClass(1));
	AllCommands.Add(new CenterTeamCommandClass(2));
	AllCommands.Add(new CenterTeamCommandClass(3));
	AllCommands.Add(new CenterTeamCommandClass(4));
	AllCommands.Add(new CenterTeamCommandClass(5));
	AllCommands.Add(new CenterTeamCommandClass(6));
	AllCommands.Add(new CenterTeamCommandClass(7));
	AllCommands.Add(new CenterTeamCommandClass(8));
	AllCommands.Add(new CenterTeamCommandClass(9));
	AllCommands.Add(new CenterTeamCommandClass(10));

	AllCommands.Add(new WaypointCommandClass);

	const CommandClass * tauntmenucmd = new TauntMenuCommandClass;		// "TauntMenu" (hud.h).
	AllCommands.Add(tauntmenucmd);
	AllCommands.Add(new GiveCreditsCommandClass);		// "GiveCredits" (hud.h).
	const CommandClass * chatlogcmd = new ChatLogCommandClass;		// "ChatLog" (hud.h).
	AllCommands.Add(chatlogcmd);

	const CommandClass * superweaponcmds[4];		// "Superweapon1" to "Superweapon4" (hud.h).
	for (int number = 0; number < 4; number++) {
		superweaponcmds[number] = new SuperweaponCommandClass(number + 1);
		AllCommands.Add(superweaponcmds[number]);
	}

	AllCommands.Add(new ScreenCaptureCommandClass);
	AllCommands.Add(new ScreenCaptureCleanCommandClass);
	AllCommands.Add(new ScreenCaptureAreaCommandClass);
	AllCommands.Add(new ClipRecordToggleCommandClass);
	AllCommands.Add(new ClipSaveBufferCommandClass);
	AllCommands.Add(new PerfMonitorCycleCommandClass);
	AllCommands.Add(new PerfMonitorLogToggleCommandClass);

	AllCommands.Add(new PrevThemeCommandClass);
	AllCommands.Add(new NextThemeCommandClass);

	AllCommands.Add(new SelectSameTypeCommandClass);

	AllCommands.Add(new VeterancyFilterCommandClass);
	AllCommands.Add(new VeterancyFilterAddLowerCommandClass);
	AllCommands.Add(new HealthFilterCommandClass);
	AllCommands.Add(new HealthFilterAddLowerCommandClass);
	AllCommands.Add(new SelectOneLessCommandClass);

	AllCommands.Add(new ManualPlaceCommandClass);

	AllCommands.Add(new RepeatLastBuildingCommandClass);
	AllCommands.Add(new RepeatLastInfantryCommandClass);
	AllCommands.Add(new RepeatLastUnitCommandClass);
	AllCommands.Add(new RepeatLastAircraftCommandClass);

	AllCommands.Add(new QuickSaveCommandClass);
	AllCommands.Add(new QuickLoadCommandClass);

	const CommandClass * chatallcmd = new ChatToAllCommandClass;
	AllCommands.Add(chatallcmd);

	const CommandClass * chatteamcmd = new ChatToAlliesCommandClass;
	AllCommands.Add(chatteamcmd);

	const CommandClass * delwpcmd = new DeleteWaypointCommandClass;
	AllCommands.Add(delwpcmd);

	const CommandClass * zoomincmd = new ObserverZoomInCommandClass;
	AllCommands.Add(zoomincmd);
	const CommandClass * zoomoutcmd = new ObserverZoomOutCommandClass;
	AllCommands.Add(zoomoutcmd);
	const CommandClass * zoomresetcmd = new CameraZoomResetCommandClass;
	AllCommands.Add(zoomresetcmd);
	AllCommands.Add(FpsCamera::Create_Toggle_Command());

	const CommandClass * beaconcmd = Beacon_Create_Command();	// "PlaceBeacon" (beacon.h).
	AllCommands.Add(beaconcmd);

	const CommandClass * illumflarecmd = Flare::Create_Illum_Command();	// "DropIllumFlare" (flare.h).
	AllCommands.Add(illumflarecmd);

	const CommandClass * emergflarecmd = Flare::Create_Emergency_Command();	// "DropEmergencyFlare" (flare.h).
	AllCommands.Add(emergflarecmd);

	const CommandClass * dropzonecmd = Drop_LZ_Create_Command();	// "SetDropZone" (dropmode.h).
	AllCommands.Add(dropzonecmd);

	const CommandClass * dropbaycmd = Drop_Bay_Create_Command();	// "DropshipBay" (dropmode.h).
	AllCommands.Add(dropbaycmd);

	const CommandClass * attackmovecmd = Order_Create_Attack_Move_Command();	// "AttackMove" (ordermode.h).
	AllCommands.Add(attackmovecmd);

	const CommandClass * holdgroundcmd = Order_Create_Hold_Ground_Command();	// "HoldGround" (ordermode.h).
	AllCommands.Add(holdgroundcmd);

	const CommandClass * aggressivecmd = Order_Create_Aggressive_Command();	// "AggressiveStance" (ordermode.h).
	AllCommands.Add(aggressivecmd);

	const CommandClass * holdfirecmd = Order_Create_Hold_Fire_Command();	// "HoldFire" (ordermode.h).
	AllCommands.Add(holdfirecmd);

	const CommandClass * reversemovecmd = Order_Create_Reverse_Move_Command();	// "ReverseMove" (ordermode.h).
	AllCommands.Add(reversemovecmd);

	const CommandClass * scoutcmd = Scout_Create_Command();	// "ScoutOrder" (scoutorder.h).
	AllCommands.Add(scoutcmd);

	const CommandClass * pronecmd = Prone_Create_Command();	// "ProneOrder" (proneorder.h).
	AllCommands.Add(pronecmd);

	const CommandClass * hordesendcmd = Horde_Create_Send_Now_Command();	// "HordeSendNow" (horde.h).
	AllCommands.Add(hordesendcmd);

	const CommandClass * hordevotecmd = Horde_Create_Vote_Command();	// "HordeVoteHarder" (horde.h).
	AllCommands.Add(hordevotecmd);

	const CommandClass * tauntcmds[TAUNT_COUNT];		// "Taunt1" to "Taunt8" (taunt.h).
	for (int taunt = 0; taunt < TAUNT_COUNT; taunt++) {
		tauntcmds[taunt] = Taunt_Create_Command(taunt);
		AllCommands.Add(tauntcmds[taunt]);
	}

	AllCommands.Add(new SidebarTab1CommandClass);
	AllCommands.Add(new SidebarTab2CommandClass);
	AllCommands.Add(new SidebarTab3CommandClass);
	AllCommands.Add(new SidebarTab4CommandClass);
	AllCommands.Add(new ScoreboardCommandClass);
	AllCommands.Add(new HarvestObjectCommandClass);
	AllCommands.Add(new RepairObjectCommandClass);
	AllCommands.Add(new SellObjectCommandClass);
	AllCommands.Add(new PrimaryObjectCommandClass);
	AllCommands.Add(new PowerObjectCommandClass);
	AllCommands.Add(new HotkeyHelpCommandClass);
	AllCommands.Add(new ToggleSuperTimersCommandClass);
	AllCommands.Add(new StructureTabCommandClass);
	AllCommands.Add(new InfantryTabCommandClass);
	AllCommands.Add(new UnitTabCommandClass);
	AllCommands.Add(new SpecialTabCommandClass);

	Init_Hotkeys();
}


/// <summary>
/// Binds the game commands to the keys named in KEYBOARD.INI.
/// This routine throws the current key assignments away and rebuilds them from the
/// player's keyboard file, matching each entry against a command's unique name.
/// </summary>
/// <returns>bool; Was the keyboard file loaded?</returns>
/// <remarks>The command list must already be built before calling this routine.</remarks>
bool Init_Hotkeys(void)
{
	CCINIClass ini;
	CCFileClass file("KEYBOARD.INI");

	if (ini.Load(file, false)) {

		HotkeyCommands.Clear();
		std::unordered_set<std::string> unbound;

		for (int index = 0; index < ini.Entry_Count("Hotkey"); index++) {
			const char *entry = ini.Get_Entry("Hotkey", index);
			int id = ini.Get_Int("Hotkey", entry, 0);
			const CommandClass *command = NULL;

			for (int cindex = 0; cindex < AllCommands.Count(); cindex++) {
				if (strcmp(AllCommands[cindex]->Get_Unique_Name(), entry) == 0) {
					command = AllCommands[cindex];
					break;
				}
			}

			if (command != NULL) {
				if (id != 0) {
					if (HotkeyCommands.Is_Present(id)) {
						DebugString("KEYBOARD.INI key %d already bound, skipping %s.\n", id, entry);
						continue;
					}
					HotkeyCommands.Add_Index(id, command);
				} else if (entry != NULL) {
					unbound.insert(entry);
				}
			} else if (entry != NULL) {
				ModKeys::Apply_Named_Entry(
					entry, id,
					Options.KeyForceMove1, Options.KeyForceMove2,
					Options.KeyForceAttack1, Options.KeyForceAttack2,
					Options.KeySelect1, Options.KeySelect2,
					Options.KeyQueueMove1, Options.KeyQueueMove2);
			}
		}

		if (AllCommands.Count() > 0) {
			Apply_Default_Hotkeys(&unbound);
		}
		return(true);
	}

	if (AllCommands.Count() > 0) {
		HotkeyCommands.Clear();
		Apply_Default_Hotkeys(NULL);
	}
	DebugString("Unable to load KEYBOARD.INI\n");
	return(false);
}


/// <summary>
/// Executes the command that goes by the specified unique name.
/// Use this routine where a command must be triggered by name rather than by the key it
/// happens to be bound to. A name that matches no command is quietly ignored.
/// </summary>
/// <param name="name">The unique name of the command to execute.</param>
void Execute_Command(char const * name)
{
	for (int command = 0; command < AllCommands.Count(); command++) {
		if (strcmp(AllCommands[command]->Get_Unique_Name(), name) == 0) {
			AllCommands[command]->Execute();
			break;
		}
	}
}


/// <summary>
/// Allocates the game's drawing surfaces.
/// This routine releases whatever surfaces are already in hand and builds a fresh set to
/// the dimensions given. A rectangle that is not valid means that surface is not wanted.
/// The composite and tile surfaces must share the same kind of memory as each other, so
/// both are pushed into system memory if the video card cannot hold the pair.
/// </summary>
/// <param name="hidden_rect">The dimensions for the hidden and alternate surfaces.</param>
/// <param name="composite_rect">The dimensions for the composite surface.</param>
/// <param name="tile_rect">The dimensions for the tile surface.</param>
/// <param name="sidebar_rect">The dimensions for the sidebar surface.</param>
/// <param name="hidden_first">Should the hidden surface get first claim on video memory?</param>
/// <returns>bool; Were the surfaces allocated?</returns>
bool Allocate_Surfaces(const Rect & hidden_rect, const Rect & composite_rect, const Rect & tile_rect, const Rect & sidebar_rect, bool hidden_first)
{
	bool success = true;

	DebugString("Allocating new surfaces\n");

	if (AlternateSurface != NULL) {
		DebugString("Deleting AlternateSurface\n");
		delete AlternateSurface;
		AlternateSurface = NULL;
	}

	if (HiddenSurface != NULL) {
		DebugString("Deleting HiddenSurface\n");
		delete HiddenSurface;
		HiddenSurface = NULL;
	}

	if (CompositeSurface != NULL) {
		DebugString("Deleting CompositeSurface\n");
		delete CompositeSurface;
		CompositeSurface = NULL;
	}

	if (TileSurface != NULL) {
		DebugString("Deleting TileSurface\n");
		delete TileSurface;
		TileSurface = NULL;
	}

	if (SidebarSurface != NULL) {
		DebugString("Deleting SidebarSurface\n");
		delete SidebarSurface;
		SidebarSurface = NULL;
	}

	if (hidden_first && hidden_rect.Is_Valid()) {
		HiddenSurface = new DSurface(hidden_rect.Width, hidden_rect.Height);
		assert(HiddenSurface != NULL);
		HiddenSurface->Fill(0);

		DebugString("HiddenSurface (%dx%d)\n", hidden_rect.Width, hidden_rect.Height);
	}

	if (composite_rect.Is_Valid()) {
		CompositeSurface = new DSurface(composite_rect.Width, composite_rect.Height);
		CompositeSurface->Fill(0);

		DebugString("CompositeSurface (%dx%d)\n", composite_rect.Width, composite_rect.Height);
	}

	if (tile_rect.Is_Valid()) {
		TileSurface = new DSurface(tile_rect.Width, tile_rect.Height);
		TileSurface->Fill(0);

		DebugString("TileSurface (%dx%d)\n", tile_rect.Width, tile_rect.Height);
	}

	if (sidebar_rect.Is_Valid()) {
		SidebarSurface = new DSurface(sidebar_rect.Width, sidebar_rect.Height);
		SidebarSurface->Fill(0);

		DebugString("SidebarSurface (%dx%d)\n", sidebar_rect.Width, sidebar_rect.Height);
	}

	if (!hidden_first && hidden_rect.Is_Valid()) {
		HiddenSurface = new DSurface(hidden_rect.Width, hidden_rect.Height);
		HiddenSurface->Fill(0);

		DebugString("HiddenSurface (%dx%d)\n", hidden_rect.Width, hidden_rect.Height);
	}

	if (hidden_rect.Is_Valid()) {
		AlternateSurface = new DSurface(hidden_rect.Width, hidden_rect.Height);
		assert(AlternateSurface != NULL);
		AlternateSurface->Fill(0);

		DebugString("AlternateSurface (%dx%d)\n", hidden_rect.Width, hidden_rect.Height);
	}


	return(success);
}


/// <summary>
/// Initializes the game's threading support.
/// There are no worker threads to start -- the game runs entirely off the main thread.
/// </summary>
static void Init_Threads(void)
{
	//nothing
}


/// <summary>
/// Deletes every game object and object type in existence.
/// This routine is used when tearing a scenario down so that the next one may start from a
/// clean slate. Everything from bullets through houses to the tactical map itself is
/// released, and the cell array goes with them.
/// </summary>
/// <remarks>The game logic must not be running -- there is nothing left for it to run
/// upon.</remarks>
void Delete_All_Objects(void)
{
	ScenarioInit++;
	MapGeneratorClass::Invalidate_Init_Cache();

	ObjectsToDelete.Clear();

	if (!GameActive) {
		// While the program ends, objects are deleted without leaving the lists of their cells (ObjectClass::Limbo), and a
		// structure's cells look through theirs again when it goes.
		for (int i = 0; i < Map.Array.Length(); i++) {
			if (Map.Array[i] != NULL) Map.Array[i]->Forget_Occupiers();
		}
	}

	while (TargetTracker.Count()) {
		AbstractClass * ptr = TargetTracker.Fetch_By_Position(0);
		delete ptr;
	}
	Process_Deferred_Deletion();
	while (Bullets.Count()) {
		Bullets[0]->Release();
	}
	Process_Deferred_Deletion();
	while (Objects.Count()) {
		delete Objects[0];
	}
	Process_Deferred_Deletion();
	while (Tags.Count()) {
		delete Tags[0];
	}
	Process_Deferred_Deletion();
	while (Triggers.Count()) {
		delete Triggers[0];
	}
	Process_Deferred_Deletion();
	while (Tubes.Count()) {
		delete Tubes[0];
	}
	Process_Deferred_Deletion();
	while (BuildingLights.Count()) {
		delete BuildingLights[0];
	}
	Process_Deferred_Deletion();
	while (Overlays.Count()) {
		delete Overlays[0];
	}
	Process_Deferred_Deletion();
	while (ParticleSystems.Count()) {
		delete ParticleSystems[0];
	}
	Process_Deferred_Deletion();
	while (Waves.Count()) {
		delete Waves[0];
	}
	Process_Deferred_Deletion();
	while (Factories.Count()) {
		delete Factories[0];
	}
	Process_Deferred_Deletion();
	while (Sides.Count()) {
		delete Sides[0];
	}
	Process_Deferred_Deletion();
	while (Teams.Count()) {
		delete Teams[0];
	}
	Process_Deferred_Deletion();
	PlayerPtr = NULL;
	while (Houses.Count()) {
		delete Houses[0];
	}
	Process_Deferred_Deletion();
	while (Anims.Count()) {
		delete Anims[0];
	}
	Process_Deferred_Deletion();
	while (Scripts.Count()) {
		delete Scripts[0];
	}
	Process_Deferred_Deletion();
	while (LightSources.Count()) {
		delete LightSources[0];
	}
	Process_Deferred_Deletion();
	while (EMPulseClass::EMPulses.Count()) {
		delete EMPulseClass::EMPulses[0];
	}
	Process_Deferred_Deletion();
	while (IonBlastClass::IonBlasts.Count()) {
		delete IonBlastClass::IonBlasts[0];
	}
	while (SpotLights.Count()) {
		delete SpotLights[0];
	}
	Process_Deferred_Deletion();
	while (FoggedObjectClass::FoggyObjects.Count()) {
		delete FoggedObjectClass::FoggyObjects[0];
	}
	Process_Deferred_Deletion();
	while (AlphaShapes.Count()) {
		delete AlphaShapes[0];
	}
	Process_Deferred_Deletion();

	while (Terrains.Count()) {
		delete Terrains[0];
	}
	Process_Deferred_Deletion();

	LaserDrawClass::All_Clear();
	EBoltDrawClass::All_Clear();

	while (AbstractTypes.Count()) {
		delete AbstractTypes[0];
	}
	Process_Deferred_Deletion();

	delete TacticalMap;
	TacticalMap = NULL;
	Map.Free_Cells();
	Process_Deferred_Deletion();

	VeinholeMonsterClass::Reset();
	VeinholeMonsterClass::Clear_Global_Data();

	ScenarioInit--;

	/*
	 * Check if all deletions succeeded before leaving.
	 */
	assert(AbstractTypes.Count() == 0);
	assert(SpotLights.Count() == 0);
	assert(EMPulseClass::EMPulses.Count() == 0);
	assert(FoggedObjectClass::FoggyObjects.Count() == 0);
	assert(LightSources.Count() == 0);
	assert(Scripts.Count() == 0);
	assert(TargetTracker.Count() == 0);
	assert(Bullets.Count() == 0);
	assert(Objects.Count() == 0);
	assert(Tags.Count() == 0);
	assert(Triggers.Count() == 0);
	assert(Tubes.Count() == 0);
	assert(BuildingLights.Count() == 0);
	assert(Overlays.Count() == 0);
	assert(Particles.Count() == 0);
	assert(ParticleSystems.Count() == 0);
	assert(Waves.Count() == 0);
	assert(Factories.Count() == 0);
	assert(Sides.Count() == 0);
	assert(Teams.Count() == 0);
	assert(Houses.Count() == 0);
	assert(Anims.Count() == 0);
}


/***********************************************************************************************
 * DisplayClass::Init_Theater -- Performs theater-specific initialization (mixfiles, etc)      *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      theater         new theater                                                            *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      none.                                                                                  *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/17/1995 BRR : Created.                                                                 *
 *   05/07/1996 JLB : Added translucent tables.                                                *
 *=============================================================================================*/
void Init_Theater(TheaterType theater)
{
	char			fullname[16];
	char			shortname[16];
	char			isofullname[16];

	TheaterType const base = Theater_Traits(theater).Base;

	/*
	**	Unload old mixfiles, and cache the new ones
	*/
	wsprintf(fullname, "%s.MIX", Theaters[theater].Root);
	wsprintf(isofullname, "%s.MIX", Theaters[theater].IsoRoot);
	wsprintf(shortname, "%s.MIX", Theaters[theater].Suffix);

	DebugString("Init theater %s\n", Theaters[theater].Name);

	/*
	**	Save the new theater value
	*/
	Scen->Theater = theater;
	Session.Update_Progress(8);

	if (Scen->Theater != LastTheater) {
		if (TheaterData != NULL) {
			delete TheaterData;
		}
		TheaterData = new MFCD(fullname, &FastKey);

		if (TheaterDat != NULL) {
			delete TheaterDat;
		}
		TheaterDat = new MFCD(shortname, &FastKey);
		TheaterDat->Cache();

		TheaterData->Cache();
		Session.Update_Progress(6);

		if (IsometricTheaterData != NULL) {
			delete IsometricTheaterData;
		}
		IsometricTheaterData = new MFCD(isofullname, &FastKey);

		/*
		**	A theater that builds on another takes from it what it has no files for, all the buildings among it. Its
		**	archives come second, so a file both theaters have is the current theater's.
		*/
		for (MFCD * & mix : BaseTheaterMix) {
			delete mix;
			mix = NULL;
		}
		if (base != THEATER_NONE) {
			char const * const names[ARRAY_SIZE(BaseTheaterMix)] = {Theaters[base].Root, Theaters[base].Suffix, Theaters[base].IsoRoot};
			for (int index = 0; index < ARRAY_SIZE(BaseTheaterMix); index++) {
				wsprintf(fullname, "%s.MIX", names[index]);
				BaseTheaterMix[index] = new MFCD(fullname, &FastKey);
			}
			BaseTheaterMix[0]->Cache();
			BaseTheaterMix[1]->Cache();
		}

		Session.Update_Progress(12);

		/*
		**	Load the custom palette associated with this theater.
		**	The fading palettes will have to be generated as well.
		*/
		wsprintf(fullname, "%s.PAL", Theaters[theater].Root);

		unsigned char * ptr = (unsigned char *)MFCD::Retrieve(fullname);
		if (ptr == NULL && base != THEATER_NONE) {
			wsprintf(fullname, "%s.PAL", Theaters[base].Root);
			ptr = (unsigned char *)MFCD::Retrieve(fullname);
		}

		assert(ptr != NULL);
		if (ptr != NULL) {
			for (int color = 0; color < PaletteClass::COLOR_COUNT; color++) {
				unsigned char r = (unsigned char)((*ptr++)<<2);
				unsigned char g = (unsigned char)((*ptr++)<<2);
				unsigned char b = (unsigned char)((*ptr++)<<2);
				GamePalette[color] = RGBClass(r, g, b);
			}
		} else {
			for (int color = 0; color < PaletteClass::COLOR_COUNT; color++) {
				GamePalette[color] = RGBClass(color, 255 - color, ((color << 2) & 0xff));
			}
		}

		OriginalPalette = GamePalette;

		PaletteClass const * unitpal = (PaletteClass const *)MFCD::Retrieve(Theater_Traits(theater).UnitPalette);
		if (unitpal == NULL && base != THEATER_NONE) {
			unitpal = (PaletteClass const *)MFCD::Retrieve(Theater_Traits(base).UnitPalette);
		}

		Call_Back();

		/*
		**	Without a new palette the old one stays. It is in full range already.
		*/
		if (unitpal != NULL) {
			SchemePalette = *unitpal;

			for (int index = 0; index < 256; index++) {
				SchemePalette[index] = RGBClass(
						(unsigned char)(SchemePalette[index].Get_Red()<<2),
						(unsigned char)(SchemePalette[index].Get_Green()<<2),
						(unsigned char)(SchemePalette[index].Get_Blue()<<2));
			}
		}

		/*
		**	Rebuild TiberiumDrawer for the active theater's unit palette so theater-specific
		**	blossom trees (e.g. PNW/TKY TIBTRE01..03) do not inherit the startup UNITSNO.PAL.
		*/
		if (VisibleSurface != NULL) {
			GpuSprite_Invalidate();
			if (TiberiumDrawer != NULL && TiberiumDrawer != VoxelDrawer) {
				delete TiberiumDrawer;
			}
			TiberiumDrawer = new ConvertClass(SchemePalette, GamePalette, *VisibleSurface, NUM_INTENSITY_LEVELS);
		}

		int last_percent = 12;
		int prog_step = ColorSchemes.Count() / (25 - 12);
		for (int s = 0; s < ColorSchemes.Count(); s++) {
			ColorSchemes[s]->Build_Light_Converters(SchemePalette, GamePalette);
			int percent = (std::min(12 + (s / prog_step),25));
			if (percent != last_percent) {
				Session.Update_Progress(percent);
				last_percent = percent;
			}
			Call_Back();
		}

		Session.Update_Progress(25);

		Map.Reload_Sidebar();

		Session.Update_Progress(28);
	}
}


namespace {

bool Mix_List_Contains_Pointer(DynamicVectorClass<MFCD *> const & mixes, void const * ptr)
{
	if (ptr == NULL) {
		return(false);
	}
	for (int i = 0; i < mixes.Count(); ++i) {
		if (mixes[i] != NULL && mixes[i]->Contains_Cached_Pointer(ptr)) {
			return(true);
		}
	}
	return(false);
}


ShapeSet const * Retrieve_Side_Cameo_Replacement(char const * filename)
{
	ShapeSet const * shape = (ShapeSet const *)MFCD::Retrieve_Or_Loose(filename);
	if (shape == NULL || (shape->Get_Width() == 64 && shape->Get_Height() == 48)) {
		return(shape);
	}
	static char const * const _sides[] = {"SIDEC01.MIX", "SIDEC02.MIX"};
	for (char const * mix : _sides) {
		ShapeSet const * other = (ShapeSet const *)MFCD::Retrieve_From(mix, filename, &FastKey);
		if (other != NULL && other->Get_Width() == 64 && other->Get_Height() == 48) {
			return(other);
		}
	}
	return(shape);
}


void Refresh_Retiring_Techno_Cameo(TechnoTypeClass * type)
{
	if (type == NULL) {
		return;
	}
	char buffer[256];
	char fname[_MAX_PATH];
	ArtINI.Get_String(type->Graphic_Name(), "Cameo", "XXICON", buffer, sizeof(buffer));
	if (stricmp(buffer, "XXICON") == 0) {
		ArtINI.Get_String(type->Name(), "Cameo", "XXICON", buffer, sizeof(buffer));
	}
	_makepath(fname, NULL, NULL, buffer, ".SHP");
	type->CameoData = Retrieve_Side_Cameo_Replacement(fname);
	if (type->CameoData == NULL) {
		type->CameoData = MFCD::Retrieve("XXICON.SHP");
	}
}


struct RetiringSidePointers {
	bool mouse_shapes = false;
	bool clock_shapes = false;
	bool recharge_clock_shapes = false;
	bool darken_shapes = false;
	bool lrotor = false;
	bool rrotor = false;
	bool power_off = false;
	bool wrench = false;
	std::vector<SuperWeaponTypeClass *> superweapon_cameos;
	std::vector<TechnoTypeClass *> techno_cameos;
	std::vector<ObjectTypeClass *> alpha_images;
	std::vector<ObjectTypeClass *> object_images;
	std::vector<BuildingTypeClass *> building_images;
	std::vector<UnitTypeClass *> unit_alt_images;
};


void Record_Object_Image_Pointers(
	ObjectTypeClass * obj,
	DynamicVectorClass<MFCD *> const & retiring,
	RetiringSidePointers & out
)
{
	if (obj == NULL) {
		return;
	}
	if (Mix_List_Contains_Pointer(retiring, obj->AlphaImageData)) {
		obj->AlphaImageData = NULL;
		out.alpha_images.push_back(obj);
	}
	if (Mix_List_Contains_Pointer(retiring, obj->ImageData)) {
		obj->ImageData = NULL;
		out.object_images.push_back(obj);
	}
}


void Collect_Retiring_Side_Pointers(
	DynamicVectorClass<MFCD *> const & retiring,
	RetiringSidePointers & out
)
{
	if (retiring.Count() == 0) {
		return;
	}

	if (Mix_List_Contains_Pointer(retiring, MouseClass::MouseShapes)) {
		out.mouse_shapes = true;
		MouseClass::MouseShapes = NULL;
	}
	if (Mix_List_Contains_Pointer(retiring, SidebarClass::StripClass::ClockShapes)) {
		out.clock_shapes = true;
		SidebarClass::StripClass::ClockShapes = NULL;
	}
	if (Mix_List_Contains_Pointer(retiring, SidebarClass::StripClass::RechargeClockShapes)) {
		out.recharge_clock_shapes = true;
		SidebarClass::StripClass::RechargeClockShapes = NULL;
	}
	if (Mix_List_Contains_Pointer(retiring, SidebarClass::StripClass::DarkenShapes)) {
		out.darken_shapes = true;
		SidebarClass::StripClass::DarkenShapes = NULL;
	}
	if (Mix_List_Contains_Pointer(retiring, AircraftTypeClass::LRotorData)) {
		out.lrotor = true;
		AircraftTypeClass::LRotorData = NULL;
	}
	if (Mix_List_Contains_Pointer(retiring, AircraftTypeClass::RRotorData)) {
		out.rrotor = true;
		AircraftTypeClass::RRotorData = NULL;
	}
	if (Mix_List_Contains_Pointer(retiring, BuildingTypeClass::PowerOffShapes)) {
		out.power_off = true;
		BuildingTypeClass::PowerOffShapes = NULL;
	}
	if (Mix_List_Contains_Pointer(retiring, BuildingTypeClass::WrenchShapes)) {
		out.wrench = true;
		BuildingTypeClass::WrenchShapes = NULL;
	}

	for (int i = 0; i < SuperWeaponTypes.Count(); ++i) {
		SuperWeaponTypeClass * sw = SuperWeaponTypes[i];
		if (sw == NULL) {
			continue;
		}
		bool refresh = false;
		if (Mix_List_Contains_Pointer(retiring, sw->CameoData)) {
			sw->CameoData = NULL;
			refresh = true;
		}
		if (Mix_List_Contains_Pointer(retiring, sw->NodCameoData)) {
			sw->NodCameoData = NULL;
			refresh = true;
		}
		if (refresh) {
			out.superweapon_cameos.push_back(sw);
		}
	}

	for (int i = 0; i < TechnoTypes.Count(); ++i) {
		TechnoTypeClass * tech = TechnoTypes[i];
		if (tech == NULL) {
			continue;
		}
		if (Mix_List_Contains_Pointer(retiring, tech->CameoData)) {
			tech->CameoData = NULL;
			out.techno_cameos.push_back(tech);
		}
		Record_Object_Image_Pointers(tech, retiring, out);
	}

	for (int i = 0; i < BuildingTypes.Count(); ++i) {
		BuildingTypeClass * b = BuildingTypes[i];
		if (b == NULL) {
			continue;
		}
		bool hit = false;
		if (Mix_List_Contains_Pointer(retiring, b->BuildupData)) {
			b->BuildupData = NULL;
			hit = true;
		}
		if (Mix_List_Contains_Pointer(retiring, b->DeployingAnim)) {
			b->DeployingAnim = NULL;
			hit = true;
		}
		if (Mix_List_Contains_Pointer(retiring, b->UnderDoorAnim)) {
			b->UnderDoorAnim = NULL;
			hit = true;
		}
		if (Mix_List_Contains_Pointer(retiring, b->DoorAnim)) {
			b->DoorAnim = NULL;
			hit = true;
		}
		if (Mix_List_Contains_Pointer(retiring, b->SpecialZOverlay)) {
			b->SpecialZOverlay = NULL;
			hit = true;
		}
		if (Mix_List_Contains_Pointer(retiring, b->BibShape)) {
			b->BibShape = NULL;
			hit = true;
		}
		if (hit) {
			out.building_images.push_back(b);
		}
	}

	for (int i = 0; i < UnitTypes.Count(); ++i) {
		UnitTypeClass * u = UnitTypes[i];
		if (u != NULL && Mix_List_Contains_Pointer(retiring, u->AltImageData)) {
			u->AltImageData = NULL;
			out.unit_alt_images.push_back(u);
		}
	}

	for (int i = 0; i < AnimTypes.Count(); ++i) {
		Record_Object_Image_Pointers(AnimTypes[i], retiring, out);
	}
	for (int i = 0; i < OverlayTypes.Count(); ++i) {
		Record_Object_Image_Pointers(OverlayTypes[i], retiring, out);
	}
	for (int i = 0; i < SmudgeTypes.Count(); ++i) {
		Record_Object_Image_Pointers(SmudgeTypes[i], retiring, out);
	}
	for (int i = 0; i < TerrainTypes.Count(); ++i) {
		Record_Object_Image_Pointers(TerrainTypes[i], retiring, out);
	}
	for (int i = 0; i < BulletTypes.Count(); ++i) {
		Record_Object_Image_Pointers(BulletTypes[i], retiring, out);
	}
	for (int i = 0; i < ParticleTypes.Count(); ++i) {
		Record_Object_Image_Pointers(ParticleTypes[i], retiring, out);
	}
}


void Refresh_Retiring_Side_Pointers(RetiringSidePointers const & in)
{
	if (in.mouse_shapes) {
		MouseClass::MouseShapes = (ShapeSet const *)MFCD::Retrieve("MOUSE.SHP");
	}
	if (in.clock_shapes) {
		SidebarClass::StripClass::ClockShapes = (ShapeSet const *)MFCD::Retrieve("GCLOCK2.SHP");
	}
	if (in.recharge_clock_shapes) {
		SidebarClass::StripClass::RechargeClockShapes = (ShapeSet const *)MFCD::Retrieve("RCLOCK2.SHP");
	}
	if (in.darken_shapes) {
		SidebarClass::StripClass::DarkenShapes = (ShapeSet const *)MFCD::Retrieve("DARKEN.SHP");
	}
	if (in.lrotor) {
		AircraftTypeClass::LRotorData = MFCD::Retrieve("LROTOR.SHP");
	}
	if (in.rrotor) {
		AircraftTypeClass::RRotorData = MFCD::Retrieve("RROTOR.SHP");
	}
	if (in.power_off) {
		BuildingTypeClass::PowerOffShapes = MFCD::Retrieve("POWEROFF.SHP");
	}
	if (in.wrench) {
		BuildingTypeClass::WrenchShapes = MFCD::Retrieve("WRENCH.SHP");
	}

	for (SuperWeaponTypeClass * sw : in.superweapon_cameos) {
		if (sw != NULL) {
			sw->Post_Load();
		}
	}
	for (TechnoTypeClass * tech : in.techno_cameos) {
		Refresh_Retiring_Techno_Cameo(tech);
	}
	for (ObjectTypeClass * obj : in.alpha_images) {
		if (obj != NULL && obj->Alpha_Graphic_Name() != NULL && obj->Alpha_Graphic_Name()[0] != '\0') {
			char filename[_MAX_FNAME + _MAX_EXT];
			_makepath(filename, NULL, NULL, obj->Alpha_Graphic_Name(), ".SHP");
			obj->AlphaImageData = MFCD::Retrieve(filename);
		}
	}

	TheaterType const theater = (Scen != NULL) ? Scen->Theater : THEATER_NONE;
	for (ObjectTypeClass * obj : in.object_images) {
		if (obj == NULL) {
			continue;
		}
		if (obj->IsTheater && theater == THEATER_NONE) {
			continue;
		}
		if (obj->What_Am_I() == RTTI_BUILDINGTYPE) {
			BuildingTypeClass * b = static_cast<BuildingTypeClass *>(obj);
			if (!b->IsDemandLoad) {
				b->Fetch_Normal_Image();
			}
			if (theater != THEATER_NONE) {
				b->Fetch_Building_Normal_Image(theater);
			}
			continue;
		}
		if (obj->What_Am_I() == RTTI_ANIMTYPE) {
			AnimTypeClass * a = static_cast<AnimTypeClass *>(obj);
			if (!a->IsDemandLoad) {
				a->Fetch_Normal_Image();
				if (a->IsTheater) {
					char fullname[_MAX_FNAME + _MAX_EXT];
					_makepath(fullname, NULL, NULL, a->Name(), Theater_Art_Suffix(a->Name(), theater));
					a->ImageData = MFCD::Retrieve(fullname);
				} else if (a->IsNewTheater && theater != THEATER_NONE) {
					a->Load_Image(theater);
				}
			}
			continue;
		}
		if (obj->What_Am_I() == RTTI_OVERLAYTYPE) {
			OverlayTypeClass * o = static_cast<OverlayTypeClass *>(obj);
			if (!o->DemandLoad) {
				o->Fetch_Normal_Image();
				char fullname[_MAX_FNAME + _MAX_EXT];
				if (o->IsTheater) {
					_makepath(fullname, NULL, NULL, o->Graphic_Name(), Theater_Art_Suffix(o->Graphic_Name(), theater));
				} else {
					_makepath(fullname, NULL, NULL, o->Graphic_Name(), ".SHP");
					if (theater != THEATER_NONE) {
						o->Theater_Naming_Convention(fullname, theater);
					}
				}
				o->ImageData = MFCD::Retrieve(fullname);
			}
			continue;
		}
		if (obj->What_Am_I() == RTTI_TERRAINTYPE) {
			if (theater != THEATER_NONE) {
				obj->Post_Load();
			} else if (!obj->IsTheater) {
				obj->Fetch_Normal_Image();
			}
			continue;
		}
		obj->Fetch_Normal_Image();
	}

	if (theater != THEATER_NONE) {
		for (BuildingTypeClass * b : in.building_images) {
			if (b != NULL) {
				b->Fetch_Building_Normal_Image(theater);
			}
		}
	}

	for (UnitTypeClass * u : in.unit_alt_images) {
		if (u != NULL && !u->AltImageFile.empty()) {
			char filename[_MAX_PATH];
			_makepath(filename, NULL, NULL, u->AltImageFile, ".SHP");
			u->AltImageData = (ShapeSet const *)MFCD::Retrieve(filename);
		}
	}
}


void Delete_Side_Mix_Stage(
	MFCD * & sidec,
	MFCD * & sidenc,
	MFCD * & sidecd,
	DynamicVectorClass<MFCD *> & expand
)
{
	if (sidec != NULL) {
		delete sidec;
		sidec = NULL;
	}
	if (sidenc != NULL) {
		delete sidenc;
		sidenc = NULL;
	}
	if (sidecd != NULL) {
		delete sidecd;
		sidecd = NULL;
	}
	while (expand.Count() > 0) {
		delete expand[0];
		expand.Delete_Index(0);
	}
}

} // namespace


/// <summary>
/// Prepares the art and data mixfiles for the specified side.
/// Archives for the new side are staged and verified before the currently active side
/// archives are retired, so a missing archive stays permitted while a corrupt archive
/// preserves the active side intact.
/// </summary>
/// <param name="side">The side whose archives should be made available.</param>
/// <returns>bool; False if the side is invalid or a present side archive fails staging.</returns>
bool Prep_For_Side(SideType side)
{
	char name[64];
	int const side_count = std::max<int>(Sides.Count(), (int)SIDE_COUNT);
	if (!SpeechMounts::Is_Valid_Side((int)side, side_count)) {
		return(false);
	}

	int const id = (int)side + 1;
	DebugString("Preparing Mixfiles for Side %02d.\n", side);

	MFCD * staged_sidec = NULL;
	MFCD * staged_sidenc = NULL;
	MFCD * staged_sidecd = NULL;
	DynamicVectorClass<MFCD *> staged_expand;

	auto stage_failed = [&](char const * reason_name, char const * what) -> bool {
		DebugString("     %s failed to %s; keeping the current side\n", reason_name, what);
		Delete_Side_Mix_Stage(staged_sidec, staged_sidenc, staged_sidecd, staged_expand);
		return(false);
	};

	if (Addon_Enabled(ADDON_ANY) == true) {
		for (int index = 99; index >= 0; index--) {
			sprintf(name, "E%02dSC%02d.MIX", index, id);
			if (CCFileClass(name).Is_Available()) {
				DebugString("     Staging %s\n", name);
				MFCD * mix = new MFCD(name, &FastKey);
				if (mix == NULL || !mix->Is_Valid()) {
					delete mix;
					return(stage_failed(name, "open"));
				}
				staged_expand.Add(mix);
				if (!mix->Cache()) {
					return(stage_failed(name, "cache"));
				}
			}
		}
	}

	sprintf(name, "SIDEC%02d.MIX", id);
	if (CCFileClass(name).Is_Available()) {
		DebugString("     Staging %s\n", name);
		staged_sidec = new MFCD(name, &FastKey);
		if (staged_sidec == NULL || !staged_sidec->Is_Valid()) {
			return(stage_failed(name, "open"));
		}
		if (!staged_sidec->Cache()) {
			return(stage_failed(name, "cache"));
		}
	} else {
		DebugString("     %s is absent; continuing without it\n", name);
	}

	if (Addon_Enabled(ADDON_ANY) == true) {
		for (int index = 99; index >= 0; index--) {
			sprintf(name, "E%02dSNC%02d.MIX", index, id);
			if (CCFileClass(name).Is_Available()) {
				DebugString("     Staging %s\n", name);
				MFCD * mix = new MFCD(name, &FastKey);
				if (mix == NULL || !mix->Is_Valid()) {
					delete mix;
					return(stage_failed(name, "open"));
				}
				staged_expand.Add(mix);
			}
		}
	}

	sprintf(name, "SIDENC%02d.MIX", id);
	if (CCFileClass(name).Is_Available()) {
		DebugString("     Staging %s\n", name);
		staged_sidenc = new MFCD(name, &FastKey);
		if (staged_sidenc == NULL || !staged_sidenc->Is_Valid()) {
			return(stage_failed(name, "open"));
		}
	} else {
		DebugString("     %s is absent; continuing without it\n", name);
	}

	if (Session.Type == GAME_NORMAL) {
		if (Addon_Enabled(ADDON_ANY) == false) {
			sprintf(name, "SIDECD%02d.MIX", id);
		} else {
			sprintf(name, "E%02dSCD%02d.MIX", Get_Required_Addon(), id);
		}
		if (CCFileClass(name).Is_Available()) {
			DebugString("     Staging %s\n", name);
			staged_sidecd = new MFCD(name, &FastKey);
			if (staged_sidecd == NULL || !staged_sidecd->Is_Valid()) {
				return(stage_failed(name, "open"));
			}
		} else {
			DebugString("     %s is absent; continuing without it\n", name);
		}
	}

	Stop_Speaking();
	Theme.Stop(false);
	if (Audio_Available()) {
		Audio.Stop_Effects();
	}
	if (Spatial.Available()) {
		Spatial.Stop_All();
	}

	DynamicVectorClass<MFCD *> retiring;
	if (SideCMix != NULL) {
		DebugString("     Releasing %s\n", SideCMix->Filename);
		retiring.Add(SideCMix);
		SideCMix = NULL;
	}
	if (SideNCMix != NULL) {
		DebugString("     Releasing %s\n", SideNCMix->Filename);
		retiring.Add(SideNCMix);
		SideNCMix = NULL;
	}
	if (SideCDMix != NULL) {
		DebugString("     Releasing %s\n", SideCDMix->Filename);
		retiring.Add(SideCDMix);
		SideCDMix = NULL;
	}
	while (ExpandSideMix.Count() > 0) {
		retiring.Add(ExpandSideMix[0]);
		ExpandSideMix.Delete_Index(0);
	}

	RetiringSidePointers retiring_pointers;
	Collect_Retiring_Side_Pointers(retiring, retiring_pointers);

	while (retiring.Count() > 0) {
		delete retiring[0];
		retiring.Delete_Index(0);
	}

	SideCMix = staged_sidec;
	SideNCMix = staged_sidenc;
	SideCDMix = staged_sidecd;
	for (int i = 0; i < staged_expand.Count(); ++i) {
		ExpandSideMix.Add(staged_expand[i]);
	}
	staged_expand.Clear();

	Refresh_Retiring_Side_Pointers(retiring_pointers);

	// A side archive may carry its own copy of the file.
	UIControls.Read_INI_File("UI.INI", true);
	char const * active_side = (side >= 0 && side < Sides.Count() && Sides[side] != NULL)
		? static_cast<char const *>(Sides[side]->IniName)
		: ((side == SIDE_GDI) ? "GDI" : ((side == SIDE_NOD) ? "Nod" : ""));
	UIControls.Apply_Side_Colors(active_side);
	MouseClass::Read_Mouse_INI_File("MOUSE.INI", true);
	MouseClass::Read_Action_INI_File("ACTION.INI", true);
	Theme.Scan();

	Map.Init_For_House();

	GpuSprite_Invalidate();

	return(true);
}


/// <summary>
/// Prepares the speech mixfiles for the specified side.
/// This routine stops active speech, clears the cached speech record, releases whatever
/// voices are currently mounted and brings in the archives belonging to the new side
/// (along with generic SPEECH.MIX and any expansion voices that apply to it).
/// </summary>
/// <param name="side">The side whose speech should be made available.</param>
/// <returns>bool; True for any valid side (even when zero speech archives exist).</returns>
bool Prep_Speech_For_Side(SideType side)
{
	int id;
	char name[64];

	int const side_count = std::max<int>(Sides.Count(), (int)SIDE_COUNT);
	if (!SpeechMounts::Is_Valid_Side((int)side, side_count)) {
		return(false);
	}

	Stop_Speaking();
	for (int index = 0; index < ARRAY_SIZE(SpeechRecord); ++index) {
		SpeechRecord[index] = VOX_NONE;
	}

	if (SpeechMix != NULL) {
		DebugString("     Releasing %s\n", SpeechMix->Filename);
		delete SpeechMix;
		SpeechMix = NULL;
	}

	while (ExpandSpeechMix.Count() > 0) {
		delete ExpandSpeechMix[0];
		ExpandSpeechMix.Delete_Index(0);
	}

	id = (int)side + 1;
	Set_Speech_Voice(side == SIDE_NOD);

	for (AddonType addon = ADDON_COUNT; addon > 0; --addon) {
		if (Addon_Enabled(addon) == true) {
			sprintf(name, "E%02dVOX%02d.MIX", addon, id);

			if (CCFileClass(name).Is_Available()) {
				MFCD *mix = new MFCD(name, &FastKey);
				if (mix != NULL && mix->Is_Valid()) {
					ExpandSpeechMix.Add(mix);
					DebugStringNoPrefix(" %s", name);
				} else {
					delete mix;
				}
			}
		}
	}

	char own_name[64];
	char fallback_name[64];
	sprintf(own_name, "SPEECH%02d.MIX", id);
	int const fallback_id = (side == SIDE_NOD) ? 2 : 1;
	sprintf(fallback_name, "SPEECH%02d.MIX", fallback_id);
	DebugString("     Initilizing %s\n", own_name);
	SpeechMounts::Plan const plan = SpeechMounts::Build_Mount_Plan(
		(int)side,
		side == SIDE_NOD,
		CCFileClass(own_name).Is_Available(),
		CCFileClass("SPEECH.MIX").Is_Available(),
		CCFileClass(fallback_name).Is_Available());
	if (plan.MountNumbered) {
		sprintf(name, "SPEECH%02d.MIX", plan.NumberedId);
		MFCD * mix = new MFCD(name, &FastKey);
		if (mix != NULL && mix->Is_Valid()) {
			SpeechMix = mix;
		} else {
			delete mix;
		}
	}
	if (plan.MountGeneric) {
		MFCD * mix = new MFCD("SPEECH.MIX", &FastKey);
		if (mix != NULL && mix->Is_Valid()) {
			ExpandSpeechMix.Add(mix);
			DebugStringNoPrefix(" SPEECH.MIX");
		} else {
			delete mix;
		}
	}

	return(true);
}


/// <summary>
/// Fetches the theme to play behind the main menu.
/// </summary>
/// <returns>Returns with the theme to play, favoring the expansion's own music whenever the
/// expansion is installed. A theme the player took out of the playlist is passed over;
/// THEME_NONE says that every menu theme is out of it.</returns>
static ThemeType Fetch_Menu_Theme(bool returning_to_multiplayer)
{
	ThemeType const renegade = Theme.Playlist_Theme("RENMENU");
	ThemeType const firestorm = Theme.Playlist_Theme("FSMENU");
	ThemeType const tiberian_sun = Theme.Playlist_Theme("INTRO");
	switch (MenuTheme::Pick(
			{renegade != THEME_NONE, firestorm != THEME_NONE, tiberian_sun != THEME_NONE},
			Addon_Installed(ADDON_FIRESTORM),
			Addon_Enabled(ADDON_FIRESTORM),
			returning_to_multiplayer)) {
		case MenuTheme::Choice::Renegade:		return(renegade);
		case MenuTheme::Choice::Firestorm:		return(firestorm);
		case MenuTheme::Choice::TiberianSun:	return(tiberian_sun);
		default:								return(THEME_NONE);
	}
}

ThemeType Fetch_Main_Menu_Theme(void)
{
	return(Fetch_Menu_Theme(false));
}


/// <summary>
/// Fetches the theme to play over the map selection screen.
/// </summary>
/// <returns>Returns with the theme to play, favoring the expansion's own music whenever the
/// expansion is installed.</returns>
ThemeType Fetch_Map_Select_Theme(void)
{
	if (Addon_Installed(ADDON_FIRESTORM)) {
		ThemeType theme = Theme.From_Name("MAPS");
		if (theme != THEME_NONE) {
			return(theme);
		}
	}
	return(Theme.From_Name("INTRO"));
}


/// <summary>
/// Fetches the most interesting object out of the current selection.
/// This routine is used wherever a single object must stand in for the whole selection.
/// An armed and mobile combatant outranks a defensive building, and anything that cannot
/// move under its own power ranks lowest of all.
/// </summary>
/// <returns>Returns with a pointer to the best object selected. Otherwise, NULL is
/// returned.</returns>
ObjectClass * Best_Selected_Object(void)
{
	ObjectClass *best_obj = NULL;
	int best_value = -1;

	if (CurrentObject.Count() > 0) {
		for (int index = 0; index < CurrentObject.Count(); index++) {
			ObjectClass * obj = CurrentObject[index];

			int value = 0;

			if (obj->Is_Techno()) {
				value = 2;
				TechnoClass * tech = (TechnoClass *)obj;
				if (tech->Is_Immobilized()) {
					value = 1;
				} else if (tech->Is_Weapon_Equipped()) {
					value = 3;
					if (tech->RTTI != RTTI_BUILDING) {
						value = 4;
						if (tech->Combat_Damage() > 0) {
							value = 5;
						}
					}
				}
			}

			if (value > best_value) {
				best_value = value;
				best_obj = obj;
			}
		}
	}
	return(best_obj);
}


/// <summary>
/// Handles one pass through the new front end menu.
/// This routine lets NewMenuClass gather the player's choice, sets up the session for
/// whichever flavor of multiplay was picked, and hands control back to the old menu if
/// the player asked for it.
/// </summary>
/// <returns>Returns with the SEL_ selection that the game loop should act upon.</returns>
int New_Main_Menu(void)
{
	NewMenuClass * newmenu = Get_New_Menu();

	_NewMenuSettingsPrepared = false;
	Session.Type = GAME_NORMAL;
	Session.IsWDT = false;
	Shell_Live_Play_Page(false);
	// Only a World Domination territory forbids MCVs or superweapons; any other game starts with both.
	Session.Options.AllowMCV = true;
	Session.Options.AllowSuperweapons = true;

	bool const play_intro = _MenuIntroPending;
	_MenuIntroPending = false;
	int selection = newmenu->Process_Game_Select(play_intro);

	if (selection == NSEL_OLD_MENU) {
		// The song was held back for an intro that never came, because the new menu could not start.
		if (play_intro) {
			Theme.Play_Song(Fetch_Menu_Theme(false));
		}
		return(Main_Menu(TIMER_MINUTE));
	}

	switch (selection) {
		case NSEL_START_NEW_GAME:
			return(SEL_CAMPAIGN_GAME);

		case NSEL_LOAD_MISSION:
			return(SEL_LOAD_GAME);

		case NSEL_LAN:
			Session.Type = GAME_IPX;
			break;

		case NSEL_SKIRMISH:
			Session.Type = GAME_SKIRMISH;
			break;

		case NSEL_LIVE_PLAY:
			Session.Type = GAME_SKIRMISH;
			Shell_Live_Play_Page(true);
			break;

		case NSEL_WDT:
			Session.IsWDT = true;
			if (!WDT_Is_Allowed() || !WDT_Setup_Game(true)) {
				Session.IsWDT = false;
				return(SEL_NONE);
			}
			Session.Type = GAME_SKIRMISH;
			break;

		case NSEL_OPTIONS:
			return(SEL_OPTIONS);

		case NSEL_INTRO:
			return(SEL_INTRO);

		case NSEL_VERSION:
			return(SEL_VERSION);

		case NSEL_VIEW_CREDITS:
			return(SEL_VIEW_CREDITS);

		case NSEL_EXIT:
			return(SEL_EXIT);

		default:
			break;
	}

	if (Session.Type != GAME_NORMAL) {
		Session.Read_MultiPlayer_Settings();
		for (int i = 0; i < HouseTypes.Count(); i++) {
			HouseTypes[i]->Read_INI(*RuleINI);
		}
		Session.Suspended = false;
		if (Session.Scenarios.Count() == 0) {
			Session.Read_Scenario_Descriptions();
		}
		_NewMenuSettingsPrepared = true;
		if (Session.IsWDT && !WDT_Accept_Battlefield()) {
			Session.Type = GAME_NORMAL;
			Session.IsWDT = false;
			return(SEL_NONE);
		}
		return(SEL_MULTIPLAYER_GAME);
	}

	return(SEL_NONE);
}
