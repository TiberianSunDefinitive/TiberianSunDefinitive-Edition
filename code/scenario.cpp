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

//Mono_Printf("%d %s\n",__LINE__,__FILE__);
/* $Header: /CounterStrike/SCENARIO.CPP 15    3/13/97 2:06p Steve_tall $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : SCENARIO.CPP                                                 *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : September 10, 1993                                           *
 *                                                                                             *
 *                  Last Update : October 21, 1996 [JLB]                                       *
 *                                                                                             *
 * This module handles the scenario reading and writing. Scenario related                      *
 * code that is executed between scenario play can also be here.                               *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   Assign_Houses -- Assigns multiplayer houses to various players                            *
 *   Clear_Flag_Spots -- Clears flag overlays off the map                                      *
 *   Clear_Scenario -- Clears all data in preparation for scenario load.                       *
 *   Clip_Move -- moves in given direction from given cell; clips to map                       *
 *   Clip_Scatter -- randomly scatters from given cell; won't fall off map                     *
 *   Create_Units -- Creates infantry & units, for non-base multiplayer                        *
 *   Do_Lose -- Display losing comments.                                                       *
 *   Do_Restart -- Handle the restart mission process.                                         *
 *   Do_Win -- Display winning congratulations.                                                *
 *   Fill_In_Data -- Recreate all data that is not loaded with scenario.                       *
 *   Post_Load_Game -- Fill in an inferred data from the game state.                           *
 *   Read_Scenario -- Reads a scenario from disk.                                              *
 *   Read_Scenario_INI -- Read specified scenario INI file.                                    *
 *   Remove_AI_Players -- Removes the computer AI houses & their units                         *
 *   Restate_Mission -- Handles restating the mission objective.                               *
 *   Scan_Place_Object -- places an object >near< the given cell                               *
 *   ScenarioClass::ScenarioClass -- Constructor for the scenario control object.              *
 *   ScenarioClass::Set_Global_To -- Set scenario global to value specified.                   *
 *   Set_Scenario_Name -- Creates the INI scenario name string.                                *
 *   Start_Scenario -- Starts the scenario.                                                    *
 *   Write_Scenario_INI -- Write the scenario INI file.                                        *
 *   ScenarioClass::Do_BW_Fade -- Cause the palette to temporarily shift to B/W.               *
 *   ScenarioClass::Do_Fade_AI -- Process the palette fading effect.                           *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"
#include "badlandsfloodruntime.h"
#include "habitatmap.h"
#include "startpospick.h"
#include "campaignloadside.h"
#include "loseprompt.h"
#include "shellsetup.h"

#include "aichatterctl.h"

#include "frameprof.h"
#include "bgpolicy.h"
#include "spawner.h"
#include "aidefend.h"
#include "ailog.h"
#include "aiprofilectl.h"
#include "aipersonality.h"
#include "aifix.h"
#include "aiseat.h"
#include "extrastarts.h"
#include "shrinkzone.h"
#include "aimemory.h"
#include "aiopportunity.h"
#include "aivision.h"
#include "startdelivery.h"
#include "cliffjump.h"
#include "cliffcollapse.h"
#include "infantryphysicsfx.h"
#include "plantfall.h"
#include "icefx.h"
#include "narrowhigh.h"
#include "archbridge.h"
#include "bridge3d.h"
#include "lowbridge3d.h"
#include "narrowbridge3d.h"
#include "suspension.h"
#include "upgradesell.h"
#include "taunt.h"
#include "explored.h"
#include "viewdiag.h"
#include "gamemode.h"
#include "horde.h"
#include "musicalchairs.h"
#include "tacitus.h"

#include "scenario.h"
#include "overlaypack.h"
#include "saveload.h"
#include "savestamps.h"
#include "scenvarstore.h"
#include "sidebarside.h"
#include "templatedtext.h"
#include "victoryglobalslog.h"

#include "_bench.h"
#include "_keyboar.h"
#include "_logic.h"
#include "_map.h"
#include "_palette.h"
#include "_rect.h"
#include "_rtti.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "_theater.h"
#include "_timer.h"
#include "_tooltip.h"
#include "_wsproto.h"
#include "addon.h"
#include "fsmapsel.h"
#include "aircraft.h"
#include "airctype.h"
#include "ambience.h"
#include "aitrig.h"
#include "anim.h"
#include "astar.h"
#include "savemgr.h"
#include "profile.h"
#include "psoahead.h"
#include "video.h"
#include "playercolors.h"
#include "playstats.h"
#include "achievements.h"
#include "beacon.h"
#include "flare.h"
#include "dropmode.h"
#include "buildplan.h"
#include "buildlevelplan.h"
#include "paveplan.h"
#include "wallrise.h"
#include "wallsight.h"
#include "creekway.h"
#include "roadtraffic.h"
#include "simcache.h"
#include "simcrowd.h"
#include "urbandirector.h"
#include "collapsefx.h"
#include "structfx.h"
#include "hitsparks.h"
#include "hdpictures.h"
#include "rollerfx.h"
#include "amphibfx.h"
#include "leapfx.h"
#include "gpubirds.h"
#include "gpucrowds.h"
#include "gpumesh.h"
#include "gpushell.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "groundrail.h"
#include "shaderfx.h"
#include "spritefx.h"
#include "ordermode.h"
#include "moveprev.h"
#include "scoutorder.h"
#include "bench.h"
#include "building.h"
#include "building3d.h"
#include "streamsched.h"
#include "builtype.h"
#include "campaign.h"
#include "campaignback.h"
#include "ccfile.h"
#include "ccrand.h"
#include "cctooltip.h"
#include "cmdstats.h"
#include "cell.h"
#include "cheats.h"
#include "cloak.h"
#include "commander.h"
#include "computerlevel.h"
#include "conquer.h"
#include "convert.h"
#include "crc.h"
#include "data.h"
#include "dbgprint.h"
#include "dsaudio.h"
#include "ebolt.h"
#include "egos.h"
#include "empulse.h"
#include "enviro.h"
#include "gamedirs.h"
#include "gasfx.h"
#include "gasvents.h"
#include "getcpu.h"
#include "globals.h"
#include "goptions.h"
#include "harvwarn.h"
#include "houstype.h"
#include "incdec.h"
#include "infantry.h"
#include "creature3d.h"
#include "sign3d.h"
#include "infantry3d.h"
#include "infatype.h"
#include "init.h"
#include "inline.h"
#include "intro.h"
#include "lastgame.h"
#include "ion.h"
#include "ipxmgr.h"
#include "isotype.h"
#include "language/language.h"
#include "light.h"
#include "liveplay.h"
#include "loadscreen.h"
#include "logic.h"
#include "mainopt.h"
#include "mapbounds.h"
#include "mapfix.h"
#include "mapgen.h"
#include "mapsel.h"
#include "mapiniheader.h"
#include "maptheater.h"
#include "misc.h"
#include "modemaps.h"
#include "mouse.h"
#include "movie.h"
#include "movieskip.h"
#include "mpu.h"
#include "msgbox.h"
#include "netdlg.h"
#include "newmenu.h"
#include "observerview.h"
#include "observerzoom.h"
#include "overlay.h"
#include "overtype.h"
#include "ownrdraw.h"
#include "partsys.h"
#include "pcx.h"
#include "preview.h"
#include "progress.h"
#include "loaddlg.h"
#include "shellload.h"
#include "shellscore.h"
#include "shellscreen.h"
#include "psystype.h"
#include "queue.h"
#include "railtraffic.h"
#include "random.h"
#include "objective.h"
#include "renderinterp.h"
#include "restate.h"
#include "revent.h"
#include "rulegate.h"
#include "rules.h"
#include "savestream.h"
#include "scheme.h"
#include "score.h"
#include "script.h"
#include "session.h"
#include "side.h"
#include "uicontrol.h"
#include "_uicontrol.h"
#include "wildlife.h"
#include "worlddom.h"
#include "wdtchallengectl.h"
#include "smudge.h"
#include "spawnhouse.h"
#include "spatialaudio.h"
#include "stats.h"
#include "stormlight.h"
#include "surface.h"
#include "swizzle.h"
#include "syncrechook.h"
#include "syncreport.h"
#include "tactical.h"
#include "tag.h"
#include "tagtype.h"
#include "taskforc.h"
#include "teamtype.h"
#include "terrain.h"
#include "theme.h"
#include "tiberium.h"
#include "tiberium3d.h"
#include "tibflora.h"
#include "tracker.h"
#include "treemesh.h"
#include "trigger.h"
#include "tunnel3d.h"
#include "cliff3d.h"
#include "trigsound.h"
#include "kamikazetracker.h"
#include "trigtype.h"
#include "trim.h"
#include "tube.h"
#include "unit.h"
#include "unitchatter.h"
#include "audiolog.h"
#include "unittype.h"
#include "vein.h"
#include "vehicle3d.h"
#include "veteranlogic.h"
#include "vox.h"
#include "wave.h"
#include "waypoint.h"
#include "win.h"
#include "wsproto.h"
#include "xstraw.h"

#include "bench.hh"

#include <algorithm>
#include <string>
#include <vector>

CDTimerClass<SystemTimerClass> ScenUnusedTimer;

static bool _StartWentBack = false;


/// <summary>
/// Did the last Start_Scenario return because the player left the mission briefing? The
/// scenario has been cleared then, and the caller takes the player back to where the mission
/// was chosen.
/// </summary>
bool Start_Scenario_Went_Back(void)
{
	return(_StartWentBack);
}


static void Assign_Start_Positions(bool official);
static void Read_Spawn_Houses(CCINIClass const & ini);
static void Create_Units(bool official);
static void Fold_Rank_Bonuses(void);
static void Offer_Sight_Discoveries(void);
static Cell const Clip_Scatter(Cell const & cell, int maxdist);
static Cell const Clip_Move(Cell const & cell, FacingType facing, int dist);
static void Multiplayer_Last_Minute_Fixups(bool official = true);
static void Apply_Map_Fixes(CCINIClass & ini, char const * fname);
static void Finish_Scenario_Read(bool with_progress);
static char const * Pick_Load_Background_Name(Point2D & text_pos, char const * scenario_fname);


/***********************************************************************************************
 * ScenarioClass::ScenarioClass -- Constructor for the scenario control object.                *
 *                                                                                             *
 *    This constructs the default scenario control object. Normally, all the default values    *
 *    are meaningless since the act of starting a scenario will fill in all of the values with *
 *    settings retrieved from the scenario control file.                                       *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/03/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
ScenarioClass::ScenarioClass(void)
{
	Reset();
	IsReadingScenario = false;
	IsRandom = false;
	Special.Init();

	Scenario = 1;
	Campaign = CAMPAIGN_NONE;
	NextScenarioName[0] = '\0';
	AltNextScenarioName[0] = '\0';

	int i;
	for (i = 0; i < ARRAY_SIZE(Waypoint); i++) {
		Waypoint[i] = CELL_NONE;
	}
	strcpy(ScenarioName, "");
	for (i = 0; i < ARRAY_SIZE(GlobalFlags); i++) {
		GlobalFlags[i].VariableName[0] = '\0';
		GlobalFlags[i].Number = 0;
		Set_Global_To(i, false);
	}
	for (i = 0; i < ARRAY_SIZE(LocalFlags); i++) {
		LocalFlags[i].VariableName[0] = '\0';
		LocalFlags[i].Number = 0;
		Set_Local_To(i, false);
	}
	memset(Views, '\0', sizeof(Views));
}


/// <summary>
/// Resets the scenario data back to its defaults.
/// This routine runs before a scenario is read, so that any setting the mission neglects
/// to mention falls back on a sensible value rather than a leftover from the last game.
/// </summary>
void ScenarioClass::Reset(void)
{
	Description[0] = '\0';
	BriefingText[0] = '\0';
	// A match starts from the flags of a fresh program; a mission keeps what the one before it set.
	if (Session.Type != GAME_NORMAL) {
		Special.Init();
	}
	Home = WAYPT_HOME;
	AltHome = WAYPT_HOME;
	UniqueID = 1000 * 1000;
	Difficulty = DIFF_NORMAL;
	CDifficulty = DIFF_NORMAL;
	ElapsedTimer = 0;
	ElapsedTimer.Stop();
	MissionTimer = 0;
	MissionTimer.Stop();
	ShroudTimer = 0;
	FogTimer = 0;
	IceGrowthTimer = 0;
	VeinGrowthTimer = 0;
	AmbientChangeTimer = 0;
	Theater = THEATER_NONE;
	IntroMovie = VQ_NONE;
	BriefMovie = VQ_NONE;
	WinMovie = VQ_NONE;
	LoseMovie = VQ_NONE;
	ActionMovie = VQ_NONE;
	PostScoreMovie = VQ_NONE;
	PreMapSelectMovie = VQ_NONE;
	TransitTheme = THEME_NONE;
	PlayerHouse = HOUSE_FIRST;
	CarryOverPercent = 0;
	CarryOverCap = 0;
	Percent = 0;
	BridgeCount = 0;
	IsFreeRadar = false;
	IsTrainCargo = false;
	IsTibGrowth = true;
	IsVeinGrowth = true;
	IsIceGrowth = true;
	IsIceDestruction = true;
	IsBridgeChanged = false;
	IsGlobalChanged = false;
	IsAmbientLightChanged = false;
	IsEndOfGame = false;
	IsInheritTimer = false;
	IsSkipScore = false;
	IsOneTimeOnly = false;
	IsNoMapSel = false;
	IsTruckCrate = false;
	IsMoneyTiberium = false;
	IsIgnoreGlobalAITriggers = false;
	IsGDI = true;
	IsMultiplayerOnly = false;
	IsMPAIBaseNodes = false;
	IsCrateBeenPickedUp = false;
	FadeTimer = 0;
	StartingDropships = 0;
	AmbientLight = 100;
	CurrentAmbientLight = 100;
	DesiredAmbientLight = 100;
	RedTint = 100;
	GreenTint = 100;
	BlueTint = 100;
	GroundLight = NORMAL_LIGHT / 10;
	LevelLight = NORMAL_LIGHT / 60;
	IonAmbientLight = 100;
	IonRedTint = 0;
	IonGreenTint = 0;
	IonBlueTint = 0;
	IonGroundLight = NORMAL_LIGHT / 10;
	IonLevelLight = NORMAL_LIGHT / 60;
	InitTime = 10000;
	Stage = 0;
	IsInputLocked = false;
	IsTiberiumDeathToVisceroid = true;

	AllowableUnits.Clear();
	AllowableUnitMaximums.Clear();
	AllowableUnitCounts.Clear();

	RequiredAddOn = ADDON_BASE_GAME;
	for (int i = 0; i < ARRAY_SIZE(LocalFlags); i++) {
		LocalFlags[i].VariableName[0] = '\0';
		LocalFlags[i].Number = 0;
		LocalFlags[i].Value = false;
	}
	SpeechSide = SIDE_NONE;
	SidebarSide = SIDE_NONE;
	RunId = RunIdentity::Id{};
	ScorePlayerColor.reset();
	ScoreEnemyColor.reset();
}


static int _LifeformsOverride = -1;
static bool _IsLeavingOutLifeforms = false;


void Scenario_Set_Lifeforms_Override(int mode)
{
	_LifeformsOverride = (mode < 0) ? -1 : (mode > 0 ? 1 : 0);
}


int Scenario_Get_Lifeforms_Override(void)
{
	return(_LifeformsOverride);
}


/// <summary>
/// Did the player switch the Tiberium creatures of the map being read off? Those the map places itself stay out as well then.
/// </summary>
bool Scenario_Leaves_Out_Lifeforms(void)
{
	return(_IsLeavingOutLifeforms);
}


bool ScenarioClass::Allows_Tiberium_Lifeforms(void) const
{
	if (Session.Type == GAME_NORMAL) {
		return(IsTiberiumDeathToVisceroid);
	}
	if (!IsTiberiumDeathToVisceroid || !Special.IsVisceroid) {
		return(false);
	}
	if (Session.IsWDT) {
		WDTTerritory const * const territory = WDT_Get_Territory(Session.WDTTerritory);
		if (territory != NULL && !territory->TiberiumCreatures) {
			return(false);
		}
	}
	return(true);
}


/***********************************************************************************************
 * Start_Scenario -- Starts the scenario.                                                      *
 *                                                                                             *
 *    This routine will start the scenario. In addition to loading the scenario data, it will  *
 *    play the briefing and action movies.                                                     *
 *                                                                                             *
 * INPUT:   root     -- Pointer to the filename root for this scenario (e.g., "SCG01EA").      *
 *                                                                                             *
 *          briefing -- Should the briefing be played? Normally this is true except when the   *
 *                      scenario is restarting.                                                *
 *                                                                                             *
 * OUTPUT:  Was the scenario started without error?                                            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/04/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool Start_Scenario(char const * name, bool briefing, CampaignType campaign)
{
	_StartWentBack = false;
	Commander::Auto_Backup_Stop();

	if ((name == NULL || strlen(name) == 0) && campaign != CAMPAIGN_NONE) {
		if (Debug_ForceScenario == true) {
			name = Debug_ScenarioName;
		} else {
			name = Campaigns[campaign]->ScenarioName;
		}
	}

	if (name == NULL || strlen(name) >= sizeof(Scen->ScenarioName)) {
		return(false);
	}

	if (LivePlay::Pending()) {
		briefing = false;
		campaign = CAMPAIGN_NONE;
	}

	Scen->Campaign = campaign;
	// The loading screen reads the mission before Read_Scenario_INI resets it.
	Scen->Description[0] = '\0';
	Scen->BriefingText[0] = '\0';

	if (Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH) {
		OutList.clear();
		DoList.clear();
	}

	if (!Spawner_Background()) {
		Shell_Prefetch_Display_Modes();
	}

	DebugString("\n----- Starting scnenario: %s -----\n", name);
	DebugString("Player Count: %d\n", Session.Players.Count());

	if (name != Scen->ScenarioName) {
		strcpy(Scen->ScenarioName, name);
	}
	strupr(Scen->ScenarioName);

	// A campaign mission takes the options row; the setting is saved with the game.
	if (Session.Type == GAME_NORMAL) {
		_LifeformsOverride = -1;
		if ((campaign != CAMPAIGN_NONE && Scen->Scenario <= 1) || LivePlay::Pending()) {
			Scen->Special.Init();
			Special.Init();
		}
		Session.Options.MultipleQueues = Options.CampaignBuildQueues;
		Session.Options.FriendlyFire = true;
		Session.Options.SharedCredits = false;
		Session.Options.AmbientTrains = false;
		Session.Options.UrbanCivilians = false;
	} else if (Session.Type != GAME_SKIRMISH) {
		_LifeformsOverride = -1;
	}

	Theme.Stop();

	bool const headless_bench = (Spawner_Benchmark_Frames() > 0 || Spawner_Background());
	if (headless_bench) {
		briefing = false;
	}
	if (!headless_bench && (briefing == true) && (campaign != CAMPAIGN_NONE) && (Scen->Scenario == 1)) {
		Play_Campaign_Intro(Campaigns[Scen->Campaign]);
	}

	DebugString("Reading scenario: %s\n", name);

	/*
	**	A campaign mission opens on its movies and then on the v2 briefing, which loads the
	**	mission behind the objectives and waits for the player. The movies are named in the
	**	map, so it is looked at for them first.
	*/
	// Only the explicit briefing screenshot run needs this page in a background benchmark.
	bool const capture_briefing = Spawner_Background() && Holo_Shot_Briefing() && Holo_Shot_Folder() != nullptr;
	bool const shell_briefing = (!headless_bench || capture_briefing) && Session.Type == GAME_NORMAL && !LivePlay::Pending()
		&& !Debug_Map && !Viewdiag_Active() && Shell_Dialogs_Available();
	bool movies_played = false;
	if (shell_briefing) {
		CCFileClass file(name);
		CCINIClass ini;
		VQType intro = VQ_NONE;
		VQType brief = VQ_NONE;
		bool gdi = true;
		if (file.Is_Available() && ini.Load(file, false)) {
			intro = ini.Get_VQType("Basic", "Intro", VQ_NONE);
			brief = ini.Get_VQType("Basic", "Brief", VQ_NONE);
			char side[16] = "";
			ini.Get_String("Basic", "Player", "GDI", side, sizeof(side));
			gdi = strcmpi(side, "Nod") != 0;
		}
		if (briefing) {
			Play_Movie(intro);
			Play_Movie(brief);
			movies_played = true;
		}
		std::string intro_name = intro != VQ_NONE ? std::string(Movies[intro]) + ".VQA" : std::string();

		// Tiberian Sun's first missions name no movies of their own; each campaign opens on its
		// side's intro instead, so that is what the briefing shows and replays.
		if (intro == VQ_NONE && brief == VQ_NONE && campaign != CAMPAIGN_NONE && Scen->Scenario == 1) {
			if (char const * camp_intro = Campaign_Intro_Movie(Campaigns[Scen->Campaign])) {
				intro_name = camp_intro;
			}
		}
		std::string brief_name = brief != VQ_NONE ? std::string(Movies[brief]) + ".VQA" : std::string();
		Shell_Load_Screen_Briefing(intro_name.c_str(), brief_name.c_str(), gdi);

		// What the player actually watched on the way here (the last mission's closing movies,
		// anything the map selection played, then this mission's own), which the map alone does
		// not tell. A mission started again from its debrief watched nothing, so the map's
		// movies stand.
		if (!briefing) Movie_Log_Clear();
		Shell_Load_Screen_Movies(Movie_Log());
	}

	if (!Read_Scenario(name)) {
		_LifeformsOverride = -1;
		AIProfileControl::Disarm_Skirmish_Setup();
		Shell_Load_Screen_End();
		return(false);
	}
	if (!Has_Active_Playthrough_Run()) {
		Begin_New_Playthrough_Run();
	}
	Scen->RunId = Active_Playthrough_Run_Id();
	AIProfileControl::Match_Start(name);
	AIChatterControl::Reset();
	AI_Log_Match_Start();

	// A mission started from the campaign page that the campaign map has no place for is a
	// one-off: winning it ends back at the menus instead of leading on, so the campaign's own
	// progress is left alone. Any other mission started there is the campaign itself and leads
	// on (shellmissions.cpp Start_Row). The flag is saved with the game, which keeps a one-off a
	// one-off across a save and a load.
	if (Session.Type == GAME_NORMAL && campaign != CAMPAIGN_NONE && Mission_Replay_Active()) {
		Scen->IsOneTimeOnly = true;
	}

	// In a single-player mission the song the map names plays only where the player's music
	// settings allow it; skirmish and multiplayer keep what the map says.
	ThemeType mission_song = Scen->TransitTheme;
	if (Session.Type == GAME_NORMAL && mission_song != THEME_NONE && !Theme.Can_Force_Mission_Song(mission_song)) {
		mission_song = THEME_NONE;
	}

	bool briefed = false;
	bool transit_playing = false;
	if (Shell_Load_Screen_Holds()) {
		if (mission_song != THEME_NONE) {
			Theme.Play_Song(mission_song);
			transit_playing = true;
		}
		bool const begin = Shell_Load_Screen_Ready();
		Shell_Load_Screen_End();
		if (!begin) {
			// The player left the briefing: nothing of the mission stays loaded, and the music
			// the briefing opened with fades out.
			Theme.Stop(true);
			Clear_Scenario();
			_StartWentBack = true;
			return(false);
		}
		briefed = true;
	}

	/*
	**	Skirmish and multiplayer maps get a full-fidelity picture filed away the first time they
	**	are played, so the map pickers can show it from then on.
	*/
	if (Session.Type != GAME_NORMAL && !Scen->IsRandom) {
		MapPreviewClass::Cache_Loaded_Map(name);
	}

	if (!transit_playing) {
		Theme.Stop();
	}

	if (briefing && !movies_played) {
		Play_Movie(Scen->IntroMovie);
		Play_Movie(Scen->BriefMovie);
	}
	Movie_Log_Clear();

	/*
	**	If there's no briefing movie, restate the mission at the beginning.
	*/
	char buffer[64];
	bool has_briefing_movie = Scen->BriefMovie != VQ_NONE;

	if (has_briefing_movie) {
		wsprintf(buffer, "%s.VQA", Movies[Scen->BriefMovie]);
		has_briefing_movie = CCFileClass(buffer).Is_Available();
	}

	if (briefing && Session.Type == GAME_NORMAL && !has_briefing_movie && !briefed) {

		// No dialog has been put up in a game a client launched, so the artwork it draws with
		// is not built yet.
		OwnerDraw::Prepare_Resources(MainWindow);

		if (mission_song != THEME_NONE) {
			Theme.Play_Song(mission_song);
			transit_playing = true;
		}

		Restate_Mission(Scen);
	}

	/*
	 * An action movie carries its own sound, so the music the page opened with makes way for
	 * it rather than playing underneath.
	 */
	if (transit_playing && briefing && Scen->ActionMovie != VQ_NONE) {
		Theme.Stop(true);
	}

	// The dropship screen is for a player alone against the computer.
	if (!headless_bench && !LivePlay::Pending() && Scen->StartingDropships > 0 && (Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH)) {
		Dropship_Screen();
	}

	if (briefing) {
		Play_Movie(Scen->ActionMovie, Session.Type == GAME_NORMAL ? mission_song : Scen->TransitTheme);
	}

	if (Session.Type == GAME_NORMAL) {
		Theme.Begin_Mission_Music(mission_song);
	} else if (Scen->ActionMovie == VQ_NONE && Scen->TransitTheme != THEME_NONE) {
		// The song the mission opened with is already the transit theme, and queuing it again
		// would start it over; the scheduler still needs something pending either way.
		Theme.Queue_Song(transit_playing ? THEME_PICK_ANOTHER : Scen->TransitTheme);
	} else {
		Theme.Queue_Song(THEME_PICK_ANOTHER);
	}

	/*
	**	Set the options values, since the palette has been initialized by Read_Scenario
	*/
	Options.Set();

	HiddenSurface->Fill(0);
	Update_Visible_Surface();

	if (!LivePlay::Pending()) {
		Scen->ElapsedTimer.Start();
		SaveManager.Autosave.Schedule(Frame);
		SaveManager.Quick_Save_Begin_Match();
	}

	if (Session.Type == GAME_NORMAL && !LivePlay::Pending()) {
		/*
		 * A mission is named by how hard it is rather than by the slot the computer plays at,
		 * and the two run opposite ways: the computer on its easiest table is the hardest game.
		 */
		static int const _difficulty_names[DIFF_COUNT] = { TXT_HARD, TXT_MEDIUM, TXT_EASY };

		char message[64];
		char const * named = Session.DifficultyName;

		if (named[0] == '\0') {
			named = Fetch_String(_difficulty_names[std::clamp((int)Scen->CDifficulty, 0, DIFF_COUNT - 1)]);
		}

		sprintf(message, Fetch_String(TXT_DIFFICULTY_LEVEL), named);
		Session.Messages.Add_Message(NULL, 0, message, PlayerPtr->Scheme,
			TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW),
			int(Rule->MessageDelay * TICKS_PER_MINUTE));
	}

	ScenarioActive = true;
	TacticalActive = true;

	return(true);
}


/// <summary>
/// Pauses the scenario in progress.
/// The mission clock is stopped for solo play, any in-game movie is suspended, and the
/// tactical map is redrawn with the plain cursor so that the game is left looking tidy
/// while the player is away from it.
/// </summary>
void Pause_Scenario(void)
{
	if ((Session.Type == GAME_NORMAL) || (Session.Type == GAME_SKIRMISH)) {
		DebugString("Paused ElapsedTimer = %d\n", (int)Scen->ElapsedTimer);
		Scen->ElapsedTimer.Stop();
	}

	Pause_Ingame_Movie(true);

	if (ToolTips != NULL) {
		ToolTips->Activate(false);
	}

	Map.Abort_Drag_Select();

	Map.Override_Mouse_Shape(MOUSE_NORMAL, false);

	if ((Session.Type == GAME_NORMAL) || (Session.Type == GAME_SKIRMISH)) {
		RenderInterp::Pause();
	}
	Hide_Mouse();
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
	Map.Render();
	Show_Mouse();
}


/// <summary>
/// Resumes a scenario that was paused.
/// The mission clock starts again, the mouse shape is put back the way the player left it,
/// and any in-game movie picks up where it stopped.
/// </summary>
void Resume_Scenario(void)
{
	Map.Revert_Mouse_Shape();

	Scen->ElapsedTimer.Start();
	DebugString("Resume ElapsedTimer = %d\n", (int)Scen->ElapsedTimer);

	if (ToolTips != NULL) {
		ToolTips->Activate(Options.ToolTips);
	}

	Pause_Ingame_Movie(false);
	if ((Session.Type == GAME_NORMAL) || (Session.Type == GAME_SKIRMISH)) {
		RenderInterp::Resume();
	}
}


/// <summary>
/// Takes control of the game away from the player.
/// This routine is used while a scripted sequence plays out, so that the player cannot
/// interfere with it. The mouse is hidden and all input is discarded until
/// Unlock_Scenario_Input is called.
/// </summary>
void Lock_Scenario_Input(void)
{
	bool const was_locked = Scen->IsInputLocked;
	Map.Abort_Drag_Select();

	if (!Scen->IsInputLocked && !LivePlay::Active()) {
		Hide_Mouse();
	}

	Scen->IsInputLocked = true;
	IgnoreInput = true;

	if (!was_locked && Session.Type == GAME_NORMAL && GameActive && ScenarioActive && MainWindow != NULL
		&& PlayerPtr != NULL && !PlayerPtr->IsToWin && !PlayerPtr->IsToLose && !PlayerWins && !PlayerLoses) {
		Session.Messages.Add_Message(NULL, 0,
			"Cutscene playing - controls locked (press Esc for menu)",
			PlayerPtr->Scheme,
			TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW),
			int(Rule->MessageDelay * TICKS_PER_MINUTE));
	}
}


/// <summary>
/// Returns control of the game to the player.
/// This routine undoes Lock_Scenario_Input. The mouse comes back and anything the player
/// typed while input was being ignored is thrown away.
/// </summary>
void Unlock_Scenario_Input(void)
{
	bool const was_locked = Scen->IsInputLocked;
	if (Scen->IsInputLocked == true && (!LivePlay::Active() || (MouseCursor != NULL && MouseCursor->Is_Hidden()))) {
		Show_Mouse();
	}

	Scen->IsInputLocked = false;
	IgnoreInput = false;
	Keyboard->Clear();

	if (was_locked && Session.Type == GAME_NORMAL && GameActive && ScenarioActive && MainWindow != NULL
		&& PlayerPtr != NULL && !PlayerPtr->IsToWin && !PlayerPtr->IsToLose && !PlayerWins && !PlayerLoses) {
		Session.Messages.Add_Message(NULL, 0,
			"Controls restored",
			PlayerPtr->Scheme,
			TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW),
			int(Rule->MessageDelay * TICKS_PER_MINUTE));
	}
}


/// <summary>
/// Waits for the other players to finish loading the scenario.
/// The network is kept alive and the progress display updated until every machine reports
/// that it is ready. A player whose machine reports nothing any more is marked as lost, so nobody
/// holds the game up forever; the running match takes the player out. Solo and skirmish games have
/// nobody to wait for.
/// </summary>
/// <returns>bool; Did everyone make it into the game?</returns>
bool Wait_For_Players_To_Load(void)
{
	if (Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH) {
		return(true);
	}

	CDTimerClass<SystemTimerClass> wait_timeout;
	CDTimerClass<SystemTimerClass> timer = TIMER_SECOND * 5;

	wait_timeout = Session.ConnTimeout;
	double last_progress = Progress.Get_Current_Progress();
	unsigned last_reports = Session.LoadReports;
	unsigned const wait_began = GetTickCount();

	for (;;) {
		Keyboard->Check();
		Call_Back();

		if (Spawner_Background_Quit() || Spawner_Background_Wait_Expired(wait_began)) {
			DebugString("Background mode: giving up the wait for the other players to load\n");
			return(false);
		}

		if (wait_timeout <= 0) {
			// Every seat stays; the running match removes these players at one frame everywhere.
			for (int i = 1; i < Session.Players.Count(); i++) {
				if (Progress.Get_Current_Progress(i) != 1.0) {
					DebugString("Player %s failed to make it into the game\n", Session.Players[i]->Name);
					Drop_Note_Absent(*Session.Players[i], SEAT_LOST);
				}
			}
			return(false);
		}

		double current_progress = Progress.Get_Current_Progress();
		if (current_progress >= 0.9995) {
			Session.Update_Progress(100 + (Scen->IsRandom ? 100 : 0));
			break;
		}

		if (current_progress != last_progress || Session.LoadReports != last_reports) {
			wait_timeout = Session.ConnTimeout;
			last_progress = current_progress;
			last_reports = Session.LoadReports;
		}

		if (timer <= 0) {
			timer = TIMER_SECOND;
			Session.Update_Progress(100 + (Scen->IsRandom ? 100 : 0));
		}
	}
	return(true);
}


/// <summary>
/// Puts the picture a launch file asked for in place of the game's own loading backdrop, and
/// its bar position in place of the game's. A picture that is missing leaves both alone. The
/// position is taken to be within the picture, so it is centered along with it.
/// </summary>
static void Apply_Custom_Load_Screen(char const * & background, Point2D & bar)
{
	if (Session.LoadScreen[0] == '\0') {
		return;
	}

	CCFileClass file(Session.LoadScreen);
	if (!file.Is_Available()) {
		DebugString("The load screen %s is missing.\n", Session.LoadScreen);
		return;
	}

	background = Session.LoadScreen;

	int width = 0;
	int height = 0;
	if (Session.LoadScreenX > 0 && Session.LoadScreenY > 0 && Read_PCX_Size(file, width, height)) {
		bar = Point2D(Session.LoadScreenX, Session.LoadScreenY)
			+ Point2D((VisibleRect.Width - width) / 2, (VisibleRect.Height - height) / 2);
	}
}


/// <summary>
/// Finds the theater a map file asks for without loading the map.
/// </summary>
/// <param name="filename">The map, or the settings of a random one.</param>
/// <returns>Returns with the theater. A file that is not there or names none counts as temperate.</returns>
TheaterType Map_File_Theater(char const * filename)
{
	std::string const owned_name = Saved_Game_Name(filename);
	CCFileClass shared(filename);
	RawFileClass owned(owned_name.c_str());
	char const * const extension = strrchr(filename, '.');
	bool const is_random = extension != NULL && stricmp(extension, ".SED") == 0;
	// The settings of a random map come from where MapSeedClass::Load_File reads them.
	bool const is_shared = is_random ? Is_Shared_Map_File(filename) : shared.Is_Available() != 0;
	FileClass & file = is_shared ? (FileClass &)shared : (FileClass &)owned;
	if (!file.Is_Available() || !file.Open()) {
		return(THEATER_TEMPERATE);
	}
	if (is_random) {
		std::string text((size_t)std::max(0, (int)file.Size()), '\0');
		text.resize((size_t)std::max(0, (int)file.Read(text.data(), (int)text.size())));
		file.Close();
		int const biome = MapTheater::Biome_Of(text);
		return(biome < 0 ? THEATER_TEMPERATE : Biome_Theater(biome));
	}
	std::string const text = MapIniHeader::Strip_Bulk_Sections([&](char * buf, std::size_t cap) -> std::size_t {
		int const got = file.Read(buf, static_cast<int>(cap));
		return(got > 0 ? static_cast<std::size_t>(got) : 0);
	}, false);
	file.Close();
	std::string const name(MapTheater::Value_Of(text, "Map", "Theater"));
	TheaterType const theater = Theater_From_Name(name.c_str());
	return(theater == THEATER_NONE ? THEATER_TEMPERATE : theater);
}


/// <summary>
/// Tells why a map cannot be played whose theater is not installed.
/// </summary>
std::string Theater_Missing_Text(char const * map, TheaterType theater)
{
	char const * const landscape = (theater == THEATER_BADLANDS) ? Fetch_String(TXT_BIOME_BADLANDS)
		: (theater == THEATER_PACIFICNW) ? Fetch_String(TXT_BIOME_PACIFICNW)
		: ((theater == THEATER_TOKYO) ? Fetch_String(TXT_BIOME_TOKYO) : Theaters[theater].Name);
	// An older language library answers with an empty string.
	char const * format = Fetch_String(TXT_THEATER_MISSING);
	if (format[0] == '\0') {
		format = "Unable to play %s: the files of its landscape, %s, are not in this game folder.";
	}
	char text[_MAX_PATH + 256];
	snprintf(text, sizeof(text), format, map, landscape[0] != '\0' ? landscape : Theaters[theater].Name);
	return(text);
}


/***********************************************************************************************
 * Read_Scenario -- Reads a scenario from disk.                                                *
 *                                                                                             *
 *    This will read a scenario from disk. Use this to begin a scenario.                       *
 *    It doesn't perform any rendering, it merely sets up the system                           *
 *    with the proper data. Setting of the right game state will start                         *
 *    the scenario running.                                                                    *
 *                                                                                             *
 * INPUT:   root     -- Scenario root filename                                                 *
 *                                                                                             *
 * OUTPUT:     none                                                                            *
 *                                                                                             *
 * WARNINGS:   You must clear out the system variables before calling                          *
 *             this function. Use the Clear_Scenario() function.                               *
 *               It is assumed that Scenario is set to the current scenario number.            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/22/1991     : Created.                                                                 *
 *   02/03/1992 JLB : Uses house identification.                                               *
 *=============================================================================================*/
bool Read_Scenario(char const * fname)
{
	char name[_MAX_PATH];

	if (fname == NULL || strlen(fname) >= sizeof(name)) {
		return(false);
	}
	strcpy(name, fname);

	Frame = 0;

	if (TournamentTime > 0) {
		TournamentTimer = TournamentTime * TICKS_PER_MINUTE;
	}

	BStart(BENCH_SCENARIO);
	FrameProf::Load_Begin();

	Scen->IsReadingScenario = true;
	ScenarioInit++;

	size_t const length = strlen(name);
	char const * ext = (length >= 4) ? name + length - 4 : "";

	if (stricmp((ext), ".SED") == 0) {
		Scen->IsRandom = true;
		DebugString("Scen->IsRandom = true\n");
	} else {
		Scen->IsRandom = false;
		DebugString("Scen->IsRandom = false\n");
	}

	if (LivePlay::Pending()) {
		LivePlay::Note_Scenario_Start(Scen->IsRandom ? nullptr : name);
	}

	if (!Debug_Map) {

		int players = 1;

		if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH) {
			players = Session.Players.Count();
		}

		Shell_Load_Screen_Begin(name);

		Point2D prog_bar_pos;
		char const * background = Pick_Load_Background_Name(prog_bar_pos, name);
		Apply_Custom_Load_Screen(background, prog_bar_pos);
		Progress.Initialize(100, players);

		char * prog_msg = NULL;
		char prog_msg_buffer[129];

		if (Session.Type == GAME_INTERNET && WestwoodOnline_Tournament) {
			sprintf(prog_msg_buffer, Fetch_String(TXT_GAME_ID), WestwoodOnline_GameID);
			prog_msg = prog_msg_buffer;
		}

		Progress.Set_Graphic_Data((players > 1) ? "PROGBARM.SHP" : "PROGBAR.SHP", background, prog_msg, prog_bar_pos);
		Progress.Display_Progress();

		if (PacketTransport != NULL && Ipx.Transport_Mode() == IPXManagerClass::TRANSPORT_DIRECT && Session.Players.Count() > 1) {
			DebugString("Setting addresses for UDP broadcast\n");
			PacketTransport->Clear_Broadcast_Addresses();

			for (int p = 1; p < Session.Players.Count(); p++) {
				DebugString("Adding broadcast address %s\n", Session.Players[p]->Address.As_String());
				PacketTransport->Set_Broadcast_Address (Session.Players[p]->Address);
			}
		}
	}

	FrameProf::Load_Mark("load_screen_setup");

	ScenarioState state = ScenarioState::Ok;

	ScenarioGround = 0;
	if (Scen->IsRandom) {
		// Its settings would make another map of it here than on the other machines.
		if (!Theater_Is_Installed(Map_File_Theater(name))) {
			state = ScenarioState::TheaterMissing;
		} else if (RandomMapGen.SeedData.Load(name)) {
			if (Session.Type == GAME_SKIRMISH && _LifeformsOverride >= 0) {
				RandomMapGen.SeedData.TiberiumWildlife = (_LifeformsOverride > 0)
					? std::max(RandomMapGen.SeedData.TiberiumWildlife, 30)
					: 0;
				_LifeformsOverride = -1;
			} else if (Session.Type != GAME_SKIRMISH) {
				_LifeformsOverride = -1;
			}
			FrameProf::Load_Mark("map_settings");
			// Every player builds the same map from the file, so a map without all its starts stops every player alike.
			if (RandomMapGen.Generate_Random_Map(false, NULL)) {
				ScenarioGround = RMG_Ground_Checksum();
				DebugString("[RMG] built ground %016llX, vein frames and light left out\n", ScenarioGround);
				Multiplayer_Last_Minute_Fixups();
			} else {
				state = ScenarioState::NotRead;
			}
		} else {
			state = ScenarioState::NotRead;
		}
		strcpy(Scen->ScenarioName, name);
	} else {
		state = Read_Scenario_INI(name);
	}
	FrameProf::Load_Mark("objects_and_scenario_tail");

	if (state != ScenarioState::Ok) {
		char message[_MAX_PATH + 256];
		char const * text = NULL;
		std::string missing;

		if (state == ScenarioState::TheaterMissing) {
			missing = Theater_Missing_Text(name, Map_File_Theater(name));
			text = missing.c_str();
		}

		if (state == ScenarioState::TerrainDamaged) {
			// An older language library answers with an empty string, which would show a
			// message box with nothing in it.
			char const * damaged = Fetch_String(TXT_SCENARIO_DATA_DAMAGED);
			if (damaged[0] != '\0') {
				snprintf(message, sizeof(message), damaged, name);
				text = message;
			}
		}

		if (text == NULL) {
			text = Fetch_String(TXT_UNABLE_READ_SCENARIO);
		}

		DebugString("Error - %s\n", text);
		bool const was_suspended = Session.Suspended;
		Session.Suspended = true;
		WWMessageBox().Process(text, TXT_OK);
		Session.Suspended = was_suspended;

		BEnd(BENCH_SCENARIO);
		_LifeformsOverride = -1;
		ScenarioInit--;
		Scen->IsReadingScenario = false;
		Shell_Load_Screen_End();
		return(false);
	}
	_LifeformsOverride = -1;

	Finish_Scenario_Read(true);
	DebugString("[LOAD] %s in %s\n", name, FrameProf::Load_End().c_str());

	return(true);
}


extern void BuildingType_Preload_Buildups(void);
extern void GpuTerrain_Start_Read_Ahead(void);
extern void HdPictures_Start_Sign_Preload(void);
extern void SpatialAudio_Prewarm_Scenario(void);
extern void SpatialAudio_Finish_Prewarm(void);
namespace TibModels { void Flush_Preload(void); }
namespace Building3D {
	void Preload_Scenario_Near(void);
	void Preload_Scenario_Far(void);
}

namespace {
struct MatchLoadModeScope
{
	bool Previous = false;
	MatchLoadModeScope(void) : Previous(BgQuota::In_Load_Mode())
	{
		BgQuota::Set_Load_Mode(true);
	}
	~MatchLoadModeScope(void)
	{
		BgQuota::Set_Load_Mode(Previous);
	}
};
}	// namespace


/// <summary>
/// Shared match-load visual and audio preload pipeline for both new scenarios and saved games.
/// Keeps buildup SHP preload deterministic across peers while overlapping terrain read-ahead,
/// 3D models, Tiberium/Veins, SignSheet BC7 encodes, PSO ahead, and spatial audio PCM decodes.
/// </summary>
void Preload_Match_Visuals(bool call_read_ahead)
{
	MatchLoadModeScope const load_mode;
	StreamSched::Global().Reset();
	BuildingType_Preload_Buildups();
	if (call_read_ahead) {
		HdPictures::Read_Ahead();
	}
	if (!GpuTerrain_World_View_Active()) {
		return;
	}
	GpuTerrain_Start_Read_Ahead();
	if (GpuMesh_Available()) {
		// MP-safe preload order: queue starting-view / near buildings, then vehicles, infantry, bridges,
		// trees, Tiberium, creatures, signs; far off-screen buildings go last so 2.5 s MP flush prioritizes visible assets.
		Building3D::Preload_Scenario_Near();
		Vehicle3D::Preload_Scenario();
		Infantry3D::Preload_Scenario();
		Bridge3D::Preload_Scenario();
		LowBridge3D::Preload_Scenario();
		NarrowBridge3D::Preload_Scenario();
		Tunnel3D::Preload_Scenario();
		TreeMesh::Preload_Scenario();
		Tiberium3D::Preload_Scenario();
		Creature3D::Preload_Scenario();
		Sign3D::Preload_Scenario();
		HdPictures_Start_Sign_Preload();
		Building3D::Preload_Scenario_Far();
		SpatialAudio_Prewarm_Scenario();
		// Alone the map opens when its models are in, so none stands as a voxel or a sprite at first; other players are not kept waiting.
		GpuMesh_Preload_Flush((Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH) ? 10000 : 2500);
		TibModels::Flush_Preload();
		PsoAhead::Finish(3000);
		HdPictures::Read_Structures();
		SpatialAudio_Finish_Prewarm();
		GpuSprite_Match_Begins();
		Tactical_Match_Begins();
		Video_Match_Begins();
	}
}


static void Finish_Scenario_Read(bool with_progress)
{
	MatchLoadModeScope const load_mode;

	/*
	**	For multiplayer games, initialize the inter-player message system.
	**	Do this after loading the scenario, so the map's upper-left corner is
	**	properly set.
	*/
	Session.Messages.Init(
		TacticalRect.X, TacticalRect.Y,	// x,y for messages
		6, 										// max # msgs
		MAX_MESSAGE_LENGTH - 14,			// max msg length
		7 * 2,									// font height in pixels
		-1, -1, 									// x,y for edit line (appears above msgs)
		0,//BG		1,							// enable edit overflow
		20,										// min,
		MAX_MESSAGE_LENGTH - 14,			// max for trimming overflow
		TacticalRect.Width);					// Width in pixels of buffer

	FrameProf::Load_Mark("message_init");
	Fill_In_Data();
	NarrowHigh::Read_Wrecks();
	ArchBridge::Read_Map();
	Bridge3D::Read_Map();
	LowBridge3D::Read_Map();
	NarrowBridge3D::Read_Map();
	Tunnel3D::Read_Map();
	Cliff3D::Read_Map();
	GroundRail::Read_Map();
	Suspension::Read_Map();
	UnitChatter::Has_Audio_Samples();	// Warm chatter/build-selection INI tables during load, not on first unit click.
	TerrainTypeClass::Load_Living_Art();
	HdPictures::Read_Ahead();
	FrameProf::Load_Mark("fill_in_data");

	Preload_Match_Visuals(false);
	FrameProf::Load_Mark("models");

	if (with_progress) {
		Session.Update_Progress(100 + (Scen->IsRandom ? 100 : 0));
	}

	Session.SawGameCompletion = false;
	Session.OutOfSync = false;
	Sync_Report_Reset();
	Sync_Recorder_Arm();

	bool all_loaded = true;
	if (with_progress) {
		all_loaded = Wait_For_Players_To_Load();
		FrameProf::Load_Mark("wait_for_players");

		if (Session.Type == GAME_INTERNET) {
			Session.Init_Fixed_Alliances();
		}
	}

	ScenarioInit--;
	Offer_Sight_Discoveries();

	if (with_progress && !Debug_Map) {
		if (all_loaded) {

			Call_Back();
			double progress = Progress.Get_Current_Progress();

			while (progress < 1.0) {
				for (int i = 0; i < Session.Players.Count(); i++) {
					Progress.Set_Progress_Percent(i, 100);
				}
				progress = Progress.Get_Current_Progress();
			}
		}
	}

	Scen->IsReadingScenario = false;

	if (with_progress) {
		Progress.End();

		// A campaign briefing stays up for the player to say when they are ready.
		if (!Shell_Load_Screen_Holds()) {
			Shell_Load_Screen_End();
		}

		FrameProf::Load_Mark("load_screen_end");
		BEnd(BENCH_SCENARIO);
	}
}


bool Parse_Scenario_Text(char const * bytes, int length, char const * filename, CCINIClass & ini)
{
	if (!LivePlay::Active() || bytes == NULL || length <= 0) {
		return(false);
	}

	BufferStraw straw(bytes, length);
	if (ini.Load(straw, true, false) == 0) {
		return(false);
	}

	if (filename != NULL && filename[0] != '\0') {
		Apply_Map_Fixes(ini, filename);
	}

	if (!ini.Section_Present("Basic") || !ini.Section_Present("Map") || !ini.Is_Present("Map", "Size")) {
		return(false);
	}

	Rect const size = ini.Get_Rect("Map", "Size", Rect(0, 0, 0, 0));
	if (!MapBounds::Size_Fits(size.Width, size.Height, MAP_SIZE_SUM_MAX)) {
		return(false);
	}

	Rect const local = ini.Get_Rect("Map", "LocalSize", size);
	if (!local.Is_Valid()) {
		return(false);
	}

	TheaterType const theater = ini.Get_TheaterType("Map", "Theater", THEATER_TEMPERATE);
	if (theater == THEATER_NONE || !Theater_Is_Installed(theater)) {
		return(false);
	}

	if (Session.Type == GAME_NORMAL) {
		AddonType const req = (AddonType)ini.Get_Int("Basic", "RequiredAddOn", ADDON_BASE_GAME);
		int const houses = ini.Entry_Count("Houses");
		if (!Addon_Installed(req) || !ini.Section_Present("Houses") || houses <= 0) {
			return(false);
		}
		char player[64] = "";
		if (ini.Get_String("Basic", "Player", "", player, sizeof(player)) > 0) {
			bool found = false;
			for (int i = 0; i < houses && !found; ++i) {
				char hname[64] = "";
				if (ini.Get_String("Houses", ini.Get_Entry("Houses", i), "", hname, sizeof(hname)) > 0
					&& stricmp(hname, player) == 0) {
					found = true;
				}
			}
			if (!found) {
				return(false);
			}
		}
	}

	return(true);
}


ScenarioState Reload_Scenario_INI(CCINIClass const & ini, char const * filename)
{
	if (!LivePlay::Active()) {
		return(ScenarioState::NotRead);
	}

	CampaignType const campaign = Scen->Campaign;
	int const scenario = Scen->Scenario;
	char name[_MAX_PATH] = "";
	if (filename != NULL) {
		strncpy(name, filename, sizeof(name) - 1);
		name[sizeof(name) - 1] = '\0';
	}

	Frame = 0;
	if (TournamentTime > 0) {
		TournamentTimer = TournamentTime * TICKS_PER_MINUTE;
	}

	ScenarioGround = 0;
	Scen->IsRandom = false;
	Scen->IsReadingScenario = true;
	ScenarioInit++;
	Scen->Set_Scenario_Name(name);
	Scen->BriefingText[0] = '\0';
	Scen->NextScenarioName[0] = '\0';
	Scen->AltNextScenarioName[0] = '\0';
	for (int i = 0; i < ARRAY_SIZE(Scen->GlobalFlags); ++i) {
		Scen->GlobalFlags[i].VariableName[0] = '\0';
		Scen->GlobalFlags[i].Number = 0;
		Scen->GlobalFlags[i].Value = false;
	}
	Scen->IsGlobalChanged = false;
	if (Session.Type == GAME_NORMAL) {
		Scen->Special.Init();
		Special.Init();
		new (&Environment) EnvironmentClass;
	}

	GameModes::Reset();

	ScenarioState const state = Read_Scenario_INI(ini, false);
	_LifeformsOverride = -1;

	Scen->Set_Scenario_Name(name);
	Scen->Campaign = campaign;
	Scen->Scenario = scenario;

	if (state != ScenarioState::Ok) {
		ScenarioInit--;
		Scen->IsReadingScenario = false;
		return(state);
	}

	Scen->IsGlobalChanged = false;
	Finish_Scenario_Read(false);

	if (!Has_Active_Playthrough_Run()) {
		Begin_New_Playthrough_Run();
	}
	Scen->RunId = Active_Playthrough_Run_Id();
	AIProfileControl::Disarm_Skirmish_Setup();
	AIProfileControl::Match_Start(Scen->ScenarioName);
	AIChatterControl::Reset();

	return(ScenarioState::Ok);
}


// Play leaves the map unshrouded, so discovery waits for a player look after setup.
static void Offer_Sight_Discoveries(void)
{
	if (Session.Type != GAME_NORMAL) {
		return;
	}

	int save_init = ScenarioInit;
	ScenarioInit = 0;

	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass * techno = Technos[index];
		if (techno == NULL || !techno->IsActive || techno->IsInLimbo) {
			continue;
		}
		techno->Discover_Seen_Objects(techno->Look_Range());
	}

	ScenarioInit = save_init;
}


/***********************************************************************************************
 * Fill_In_Data -- Recreate all data that is not loaded with scenario.                         *
 *                                                                                             *
 *    This routine is called after the INI file for the scenario has been processed. It will   *
 *    infer the game state from the scenario INI data.                                         *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/07/1992 JLB : Created.                                                                 *
 *=============================================================================================*/
void Fill_In_Data(void)
{
	/*
	**	The basic scenario data load does not contain the full set of
	**	game data. We now must fill in the missing pieces.
	*/
	ScenarioInit++;
	int index;
	for (index = 0; index < Buildings.Count(); index++) {
		Buildings[index]->Update_Buildables();
	}

	Map.Flag_To_Redraw(GS_REDRAW_ALL);

	/*
	**	Since the sidebar starts up activated, adjust the home start position so that
	**	the right edge of the map will still be visible.
	*/
	if (!Debug_Map) {
		Map.SidebarClass::Activate(1);

		if (Session.Type == GAME_NORMAL) {
			bool flag = Environment.Globals[0] != 0;
			Cell view = Scen->Get_Waypoint_Cell(flag ? Scen->AltHome : Scen->Home);

			Scen->Views[0] = Scen->Views[1] = Scen->Views[2] = Scen->Views[3] = view;
			Coord coord = Coord(view);
			coord.Z = Map.Get_Height_GL(coord);
			Map.Set_Tactical_Position(coord);
			if (TacticalMap != NULL) {
				Observer_Zoom_Set_Start_Focus(TacticalMap->Coord_To_Pixel_Absolute(coord));
			}
		}
	}

	/*
	**	Handle any data resetting that can be safely inferred from the actual
	**	data that has been loaded.
	*/
	/*
	**	Distribute the trigger pointers to the appropriate working lists.
	*/
	for (index = 0; index < TagTypes.Count(); index++) {
		TagTypeClass * tp = TagTypes[index];

		if (tp->Attaches_To() & ATTACH_MAP) {
			MapTags.Add(Find_Or_Make(tp));
		}

		if (tp->Attaches_To() & ATTACH_GENERAL) {
			LogicTags.Add(Find_Or_Make(tp));
		}

		if (tp->Attaches_To() & ATTACH_HOUSE) {
			TagClass * tt = Find_Or_Make(tp);
			HouseClass * owner = tt->Class->FirstTrigger->House;
			if (owner != NULL) {
				owner->HouseTags.Add(tt);
			}
		}
	}

	ScenarioInit--;

#ifdef DO_CARRYOVERS
	/*
	**	If inheriting from a previous scenario was indicated, then create the carry over
	**	objects at this time.
	*/
	if (Scen->IsToInherit) {
		CarryoverClass * cptr = Carryover;

		while (cptr != NULL) {
			cptr->Create();
			cptr = (CarryoverClass *)cptr->Get_Next();
		}
	}
#endif

	/*
	**	The "allow win" action is a special case that is handled here. The total number
	**	of triggers that have this action must be recorded.
	*/
	for (index = 0; index < TagTypes.Count(); index++) {
		TagTypeClass * tp = TagTypes[index];
		if (tp->Is_Allow_Win() && tp->FirstTrigger->House != NULL) {
			tp->FirstTrigger->House->Blockage++;
		}
	}

	/*
	**	Move available money to silos, if the scenario flag so indicates.
	*/
	if (Scen->IsMoneyTiberium) {
		for (int house = 0; house < Houses.Count(); house++) {
			HouseClass * hptr = Houses[house];

			if (hptr != NULL) {
				int money = hptr->Own_Money();
				TiberiumClass const * tib = Tiberiums[0];

				while (money > tib->CreditValue && hptr->Available_Storage() > 0) {
					hptr->Harvested(1, TiberiumType(0));
					money -= tib->CreditValue;
				}
			}
		}
	}

	Map.All_To_Look(true);
	WaveClass::Init_Statics();

	/*
	**	Reset the movement zones according to the terrain passability.
	*/
	Map.Reset_Iterator();
	CellClass * cellptr = Map.Iterate();

	while (cellptr) {
		cellptr->Recalc_Attributes();
		cellptr = Map.Iterate();
	}

	Map.Compute_Zone_Connections();
	Map.Zone_Reset();
	Map.Reset_All_Subzones();
	Map.Set_WasUnderBridge_Flags();
	Habitat::Build();
	UrbanDirector::Init();
	RailTraffic::Init();
	SimCrowd::Init();
	RoadTraffic::Init();

	if (GasSystem == NULL) {
		GasSystem = new ParticleSystemClass(ParticleSystemTypes[ParticleSystemTypeClass::From_Name("GasCloudSys")], Cell(10, 10));
	}

	LightSourceClass::Relight_Map();
}


/***********************************************************************************************
 * Post_Load_Game -- Fill in an inferred data from the game state.                             *
 *                                                                                             *
 *    This routine is typically called after a game has been loaded. Some working data lists   *
 *    can be rebuild from the game state. This working data is rebuilt rather than being       *
 *    stored with the game data file.                                                          *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Although it is safe to call this routine whenever, it is only needed after a    *
 *             game load.                                                                      *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   11/30/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void Post_Load_Game(void)
{
	_LifeformsOverride = -1;
	if (LivePlay::Active()) {
		Special = Scen->Special;
	}
	BuildingTypeClass::Post_Load_Game();
	TiberiumClass::Post_Load_Game();
	TiberiumFlora::Rules_Changed();
	TerrainTypeClass::Load_Living_Art();
	HdPictures::Read_Ahead();
	VeinholeMonsterClass::Init(Scen->Theater);

	Map.Post_Load_Radar_Fixup();
	Habitat::Post_Load();

	TechnoClass::ActionLineTimer.Stop();
	TechnoClass::ActionLineTimer.Start();

	Search.Update_Map_Dimensions(Map.PlayRect);
	WallSight::Reset();
	SimCache::Reset_All();
	Search.Invalidate_Walk_Memo();
	CreekWay::Look_At_Map();	// And which way the creeks run, which is not saved (creekway.h).

	/*
	 * The weather director saves only its [Weather] options: restore them (from the scenario
	 * file for a save without them) and recover the authored tint from the day-night delta in
	 * force at this frame.
	 */
	IonStormClass::Weather_Post_Load();
	IonStormClass::Apply_Secondary_Effect(false);

	AnimClass::Post_Load_Game();
	NarrowHigh::Read_Wrecks();
	ArchBridge::Read_Map();
	Bridge3D::Read_Map();
	LowBridge3D::Read_Map();
	NarrowBridge3D::Read_Map();
	Tunnel3D::Read_Map();
	Cliff3D::Read_Map();
	GroundRail::Read_Map();
	Suspension::Read_Map();
	TrigSound::Resume_After_Load();

	// A save made during a replayed mission carries on as one; any other does not.
	Mission_Replay_Restore(Session.Type == GAME_NORMAL && Scen->Campaign != CAMPAIGN_NONE && Scen->IsOneTimeOnly);

	for (int i = 0; i < Buildings.Count(); i++) {
		if (Buildings[i] != NULL) {
			Buildings[i]->Restore_Light_Source();
		}
	}
	BuildingClass::Post_Load_Multi_Docks();

	// Only a building made for the map lists itself, not one that was loaded. Without the list damaged vehicles of the
	// computer find no depot.
	UnitRepairFacilities.Clear();
	for (int i = 0; i < Buildings.Count(); i++) {
		if (Buildings[i] != NULL && Buildings[i]->Class != NULL && Buildings[i]->Class->IsCanUnitRepair) {
			UnitRepairFacilities.Add(Buildings[i]);
		}
	}
	LightSourceClass::Relight_Map();
	for (int i = 0; i < Buildings.Count(); i++) {
		if (Buildings[i] != NULL) {
			Buildings[i]->Reclaim_Anims();
		}
	}
	UrbanDirector::Post_Load();
	RailTraffic::Post_Load();
	SimCrowd::Post_Load();
	RoadTraffic::Post_Load();

	Scen->ScorePlayerColor.reset();
	Scen->ScoreEnemyColor.reset();
	if (Scen->ScenarioName[0] != '\0') {
		CCFileClass scen_file(Scen->ScenarioName);
		if (scen_file.Is_Available()) {
			CCINIClass scen_ini;
			if (scen_ini.Load(scen_file, false)) {
				Scen->Read_Score_Colors(scen_ini);
				if (LoadedSaveVersion < SaveStamps::Turns_Posts_Pads) {
					GasVents::Read_Map(scen_ini);
				}
			}
		}
	}

	Map.Flag_To_Redraw(GS_REDRAW_ALL);
	InvalidateRect(MainWindow, NULL, FALSE);
}


/***********************************************************************************************
 * Clear_Scenario -- Clears all data in preparation for scenario load.                         *
 *                                                                                             *
 *    This routine will clear out all data specific to a scenario in                           *
 *    preparation for a subsequent scenario data load. This will free                          *
 *    all units, animations, and icon maps.                                                    *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/22/1991     : Created.                                                                 *
 *   03/21/1992 JLB : Changed buffer allocations, so changes memset code.                      *
 *   07/13/1995 JLB : End count down moved here.                                               *
 *=============================================================================================*/
void Clear_Scenario(void)
{
	BadlandsFlood::Reset();
	// Preserve a pending skirmish Lifeforms override only across the preparatory clear inside Read_Scenario.
	if (Session.Type != GAME_SKIRMISH || Scen == NULL || !Scen->IsReadingScenario) {
		_LifeformsOverride = -1;
	}

	// The objects deleted below may draw random numbers; the scenario to come goes on with the numbers as they were.
	Random2Class const random = Scen->RandomNumber;

	Sync_Recorder_Disarm();
	MapGeneratorClass::Invalidate_Init_Cache();
	RenderInterp::Clear();
	GroundMarkSystem::Clear();
	Objective::Clear();
	TutorialText.Clear_Overrides();
	TrigSound::Clear();
	KamikazeTracker::Clear();
	Habitat::Reset();
	Wildlife::Reset();
	UrbanDirector::Reset();
	RailTraffic::Reset();
	SimCrowd::Reset();
	RoadTraffic::Reset();
	GasVents::Clear();
	GasFX::Clear();
	TemplatedText::Clear();
	HarvesterWarning::Reset();
	Beacon_Clear();		// Team beacons belong to the match being cleared (beacon.h).
	Flare::Clear();		// Tactical flares belong to the match being cleared (flare.h).
	StartDelivery::Reset();
	CliffJump::Clear();
	CliffFX::Clear();
	IceFX::Clear();
	NarrowHigh::Clear();
	UpgradeSell::Clear();
	Taunt_Clear();
	HouseClass::Reset_Match_Decided_Frame();
	Drop_LZ_Clear();	// So does Orbital Drop landing zone mode (dropmode.h).
	BuildPlan::Clear();	// And the queued wall plans and waiting placements (buildplan.h).
	PavePlan::Clear();	// And a pavement drag in progress (paveplan.h).
	BuildLevelPlan::Clear();	// And a carried building's levelling preview (buildlevelplan.h).
	WallRise::Clear();	// And the walls drawn rising (wallrise.h).
	CollapseFX::Clear();	// And the structures drawn collapsing (collapsefx.h).
	InfantryPhysicsFX::Clear();	// And flung/crushed infantry ragdolls.
	PlantFall::Clear();	// And the plants drawn falling (plantfall.h).
	StructFX::Clear();	// And the upgrades drawn settling (structfx.h).
	LeapFX::Clear();	// Cliff leaps drawn in progress (leapfx.h).
	AmphibFX::Clear();	// Amphibious shoreline transitions and splashes (amphibfx.h).
	HitSparks::Clear();	// And the impact sparks in flight (hitsparks.h).
	RollerFX::Clear();	// And the turning drums and their sparks (rollerfx.h).
	ShaderFX::Crate_Clear();	// And map crate appear/disappear/capture visual events.
	ShaderFX::Contrail_Clear();
	ShaderFX::Burrow_Clear();
	GpuBirds::Clear();
	GpuCrowds::Clear();
	Observer_View_Reset();
	SpriteFx_Crate_Clear();
	CommandStats::Clear();	// And every house's command counts (cmdstats.h).
	Order_Mode_Clear();	// And a latched command bar order mode (ordermode.h).
	MovePreview::Release();	// And a held group move preview, whose orders point at the units deleted below (moveprev.h).
	Scout_Order_Clear();	// And which units scout, which is not saved: a loaded unit finishes its leg and stops (scoutorder.h).
	Cheats::Reset();	// And the cheats, with whether the match was unrated (cheats.h).
	UnitChatter::Reset();	// And unit voice lines and what they remember, keyed by object ID (unitchatter.h).
	Audio_Log_All();	// A test run that asked for it records the sound files the game would ask for (audiolog.h).
	AIDefend::Reset();	// And the computers' base defence incidents (aidefend.h).
	AIVision::Reset();	// And the ground the computers have scouted: a load must not inherit another match's (aivision.h).
	AIOpportunity::Reset();	// And the computers' cliff and veinhole records, saved in AIMemory under OPPO (aiopportunity.h).
	Explored::Reset();	// And the ground the players have explored (explored.h).
	AIMemory::Reset();	// And every record of the computers' memory, the later records too; a load reads it back afterwards (aimemory.h).
	TiberiumFlora::Reset();	// And the flora table, built from the terrain types of one scenario (tibflora.h).
	WallSight::Reset();
	SimCache::Reset_All();
	Search.Invalidate_Walk_Memo();
	Observer_Zoom_Reset();	// And the camera zoom, which starts each match and each load afresh (observerzoom.h).
	Gpu_Alpha_Light_Clear();	// And the alpha images' lights, whose art the side mixes loaded next may replace (tactical.cpp).

	int index;

	Scen->UniqueID = 1000 * 1000;

	PlayerPtr = NULL;
	UIControls.Clear_Side_Overrides();
	EBoltDrawClass::All_Clear();

	Scen->Reset();

	IonStormClass::Ion_Storm_End();

	for (index = AbstractTypes.Count() - 1; index >= 0; index--) {
		AbstractTypeClass * abstype = AbstractTypes[index];
		if (abstype->What_Am_I() == RTTI_ISOTILETYPE) {
			AbstractTypes.Delete_Index(index);
		}
	}
	Delete_All_Objects();
	TerrainTypeClass::Free_Living_Art();
	Reset_Selection_Filters();
	for (index = 0; index < IsometricTileTypes.Count(); index++) {
		AbstractTypes.Add(IsometricTileTypes[index]);
	}

	Map.Free_Cells();

	Map.ZoneConnections.Clear();

	TagClass::Delete_All();

	for (index = 0; index < ARRAY_SIZE(Scen->GlobalFlags); index++) {
		Scen->Set_Global_To(index, false);
	}

	delete TacticalMap;
	TacticalMap = new Tactical;
	TacticalMap->Reset_Dirty_Rectangles();

	LightSourceClass::Recalc = false;
	while (Objects.Count()) {
		if (Objects[0]->RTTI == RTTI_BULLET) {
			Objects[0]->Release();
		} else {
			delete Objects[0];
		}
	}

	LightSourceClass::Recalc = true;

	while (TagTypes.Count()) {
		delete TagTypes[0];
	}

	MapTags.Clear();
	LogicTags.Clear();


	LightSourceClass::Reset();
	IonStormClass::Init();
	Ambience::End_Match(false);
	Theme.Clear_Low_Power_Hold();
	Theme.Reset_Playlist_State();
	StealthEngineClass::Init();
	EMPulseClass::Reset();
	VeinholeMonsterClass::Reset();

	TiberiumClass::Deinit_Tiberium_Spread_System();
	TiberiumClass::Deinit_Tiberium_Growth_System();

	/*
	**	Call everyone's Init routine, except the Map's; for the Map, only call
	**	MapClass::Init, which clears the Cell array.  The Display::Init requires
	**	a Theater argument, and the theater is not known at this point; also, it
	**	would reload MixFiles, which isn't desired.  Display::Read_INI calls its
	**	own Init, which will Init the entire Map hierarchy.
	*/
	Map.PlayRect = Rect(0, 0, 0, 0);
	DebugString("Map.Init_Clear()\n");
	Map.Init_Clear();
	DebugString("Logic.Init()\n");
	Logic.Init();

	DebugString("CurrentObjects.Clear()\n");
	CurrentObject.Clear();

	DebugString("Scen->Clear_All_Waypoints()\n");
	Scen->Clear_All_Waypoints();

	DebugString("Init_Campaigns()\n");
	Init_Campaigns();

	if (GasSystem) {
		GasSystem->Clear_System();
		delete GasSystem;
		GasSystem = NULL;
	}

	Scen->UniqueID = 1000 * 1000;
	Scen->RandomNumber = random;

	Set_Speech_State(true);
}


static void Lose_Scenario(bool leaving, bool fighting);


static void Capture_Skirmish_End_Snapshot(bool watching)
{
	// The still is taken before the battlefield stops rendering, for the front end to show.
	if (Session.Type == GAME_SKIRMISH && !Session.Play && !watching) {
		Last_Game_Request_Snapshot();
		Map.Render();
	}
}


/***********************************************************************************************
 * Do_Win -- Display winning congratulations.                                                  *
 *                                                                                             *
 *    Perform the win the mission process. This will display any winning movies and the score  *
 *    screen. Followed by the map selection screen and then the load of the new scenario.      *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/05/1992 JLB : Created.                                                                 *
 *   01/01/1995 JLB : Carries money forward into next scenario.                                *
 *=============================================================================================*/
void Do_Win(void)
{
	// The result goes to the player's service record first, so nothing below can end the
	// game another way and count it twice.
	Play_Stats_Record(STATS_WIN);

	// A spectator is neither the winner nor the loser: its game leaves no record or verdict.
	bool const watching = Session.Type != GAME_NORMAL && PlayerPtr->IsObserver;

	Capture_Skirmish_End_Snapshot(watching);

	if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH) {
		if (!Session.Play) {
			Wait_For_End_Of_Queue();
		}
	}

	ScenarioActive = false;
	TacticalActive = false;
	GpuShell_Clear_Hud_Super();
	GpuShell_Clear_Hud_Cameos();
	TrigSound::Clear();
	KamikazeTracker::Clear();
	TemplatedText::Clear();
	Ambience::End_Match();

	Scen->ElapsedTimer.Stop();
	Stop_Ingame_Movie();

	Map.Set_Default_Mouse(MOUSE_NORMAL);
	Hide_Mouse();
	Theme.Queue_Song(THEME_QUIET);

	// The result goes to the player's profile now, before any score screen or movie that
	// the player might leave early. A match that used cheats is unrated: a campaign win is
	// only marked completed, and nothing else is recorded (cheats.h).
	if (!LivePlay::Active() && !Session.Play && !Cheats::Match_Unrated()) {
		int const seconds = (int)(Scen->ElapsedTimer.Value() / TIMER_SECOND);

		if (Session.Type == GAME_NORMAL) {
			Profiles.Record_Mission_Won((int)Scen->Campaign, Scen->ScenarioName, seconds, (int)Scen->Difficulty, (int)Scen->CDifficulty);
		} else if (Session.Type == GAME_SKIRMISH && !PlayerPtr->IsObserver) {
			Profiles.Record_Skirmish(true, seconds);
		}
	} else if (!LivePlay::Active() && !Session.Play && Session.Type == GAME_NORMAL) {
		Profiles.Record_Mission_Completed_Unrated((int)Scen->Campaign, Scen->ScenarioName);
	}
	Achievements_Match_End(STATS_WIN);
	WDT_Challenge_Judge(true);

	/*
	**	If this is a multiplayer game, clear the game's name so we won't respond
	**	to game queries any more (in Call_Back)
	*/
	if (Session.Type != GAME_NORMAL) {
		Session.GameName[0] = 0;
	}

	/*
	**	Stop here if this is a multiplayer game.
	*/
	if (Session.Type != GAME_NORMAL) {
		if (!Session.Play) {
			Session.GamesPlayed++;

			if (Session.Type == GAME_SKIRMISH && !watching) {
				Last_Game_Record(true);
			}

			if (Session.SkipScoreScreen || Scen->IsSkipScore) {
				DebugString("Passing over the score screen.\n");
			} else {
				if (!Shell_Score_Screen(true)) {
					Multi_Score_Presentation();
				}
			}

			Session.CurGame++;
			if (Session.CurGame >= MAX_MULTI_GAMES) {
				Session.CurGame = MAX_MULTI_GAMES - 1;
			}

			// Nothing keeps the machines in step past the score screen, so ESC ends this movie alone.
			MovieSkip::LocalScope local;
			if (!watching) {
				Play_Movie(Scen->WinMovie);
			}
		}

		// An unrated battle leaves its territory contested.
		if (Session.IsWDT && !Session.Play && !watching && !Cheats::Match_Unrated()) {
			WDT_Note_Outcome(WDT_OUTCOME_WIN);
			Achievements_Tour_Recorded();
		}

		GameActive = false;
		Show_Mouse();
		return;
	}

#ifdef _DEBUG
	constexpr bool is_debug_build = true;
#else
	constexpr bool is_debug_build = false;
#endif
	if (Scen != NULL && VictoryGlobalsLog::Should_Log(Session.Type == GAME_NORMAL && !Session.Play, is_debug_build, Debug_Console, Debug_Flag)) {
		VictoryGlobalsLog::GlobalEntry entries[ARRAY_SIZE(Scen->GlobalFlags)];
		for (size_t i = 0; i < ARRAY_SIZE(Scen->GlobalFlags); i++) {
			entries[i] = {Scen->GlobalFlags[i].VariableName, Scen->GlobalFlags[i].Value, Scen->GlobalFlags[i].Number};
		}
		VictoryGlobalsLog::Log_Scenario_Globals(Scen->ScenarioName, entries, ARRAY_SIZE(entries));
	}

	Play_Movie(Scen->WinMovie);

	// What the map selection reads of the mission just won and of the movies watched on the way,
	// kept for a player who backs out of the next mission's briefing to choose again. The choice
	// stays -1 when no v2 selection screen was shown, and the briefing then offers the main menu.
	CampaignHopType hop;
	int choice = -1;

	/*
	**	Do the ending screens only if not playing back a recorded game.
	*/
	if (!Session.Play) {
		/*
		**	If the score presentation should be performed, then do
		**	so now.
		*/
		Keyboard->Clear();

		// The v2 debrief where the shell can draw it, the old score screen where it cannot.
		if (!Scen->IsSkipScore && Shell_Debrief_Screen(true) == SHELL_DEBRIEF_NONE) {
			Enter_Menu_Display_Mode();
			ScoreClass().Presentation();
			Enter_Play_Display_Mode();
		}

		// The movies from here to the next mission lead into it, so its briefing is to show them.
		Movie_Log_Clear();
		if (Scen->PostScoreMovie != VQ_NONE) {
			Play_Movie(Scen->PostScoreMovie);
		}
		if (Scen->PreMapSelectMovie != VQ_NONE) {
			Play_Movie(Scen->PreMapSelectMovie);
		}

		if (Scen->IsOneTimeOnly) {
			GameActive = false;
			Show_Mouse();
			return;
		}

		/*
		**	If this scenario is flagged as ending the game then print the credits and exit.
		*/
		if (Scen->IsEndOfGame) {
			if (Scen->Campaign != CAMPAIGN_NONE) {
				if (!LivePlay::Active() && !Cheats::Match_Unrated()) {
					Profiles.Record_Campaign_Complete((int)Scen->Campaign);
				}
				Play_Movie(Campaigns[Scen->Campaign]->FinalMovie);
			}
			Show_Who_Was_Responsible();
#ifdef _DEMO
			Load_Title_Page("tsdemoss.pcx", true);
			Keyboard->Clear();
			Keyboard->Get();
#endif
			GameActive = false;
			Show_Mouse();
			return;
		}

		/*
		** Hack section.  If it's allied scenario 10, variation A, then skip the
		** score and map selection, don't increment scenario, and set it to
		** variation B.
		*/
		if (!Firestorm_Map_Shown(Options.FirestormMissionMap, Get_Required_Addon() == ADDON_FIRESTORM, Scen->IsNoMapSel)) {
#ifdef _DEMO
			if (Scen->GlobalFlags[1].Value) {
				strcpy(Scen->ScenarioName, Scen->AltNextScenarioName);
			} else {
				strcpy(Scen->ScenarioName, Scen->NextScenarioName);
			}
#else
			if (Scen->GlobalFlags[1].Value) {
				Map_Select_Advance(Scen, Scen->AltNextScenarioName);
			} else {
				Map_Select_Advance(Scen, Scen->NextScenarioName);
			}
#endif
		} else {
			Show_Mouse();
			hop.Name = Scen->ScenarioName;
			hop.Stage = Scen->Stage;
			HouseTypeClass * won_house = HouseTypes[Scen->PlayerHouse];
			if (won_house != NULL) {
				hop.House = (char const *)won_house->IniName;
			}
			hop.Scenario = Scen->Scenario;
			hop.Addon = (int)Get_Required_Addon();
			hop.Movies = Movie_Log();
			/*
			 * The v2 map selection draws at the play resolution. The old screen is authored at
			 * 640 by 400, so Map_Selection drops to the menu render size itself when it falls
			 * back to it.
			 */
			bool to_menu = false;
			Map_Selection(Scen, &choice, false, &to_menu);
			Enter_Play_Display_Mode();
			if (to_menu) {
				// The mission just won is on record; the one on show is where the campaign resumes.
				if (Session.Type == GAME_NORMAL && !Session.Play && Scen->ScenarioName[0] != '\0') {
					Profiles.Record_Resume((int)Scen->Campaign, Scen->Scenario + 1, Scen->ScenarioName);
				}
				GameActive = false;
				Show_Mouse();
				return;
			}
			Hide_Mouse();
		}

		Keyboard->Clear();
	}

	Show_Mouse();

	if (!LivePlay::Active()) {
		Environment.Store();
	}

	for (;;) {
		// Map selection has settled which mission comes next, so the campaign can be resumed there.
		if (!LivePlay::Active() && Session.Type == GAME_NORMAL && !Session.Play) {
			Profiles.Record_Resume((int)Scen->Campaign, Scen->Scenario + 1, Scen->ScenarioName);
		}

		Scen->Scenario++;

		/*
		**	Generate a new scenario filename
		*/
		if (!Session.Play) {
			if (Campaign_Hop_Button(choice) == HOP_BUTTON_BACK) {
				Shell_Load_Screen_Back("BACK");
			} else {
				Shell_Load_Screen_Back("MAIN MENU");
			}
		}
		bool const started = Start_Scenario(Scen->ScenarioName, true, Scen->Campaign);
		Shell_Load_Screen_Back(nullptr);
		CampaignHopStepType const step = Campaign_Hop_Step(started, Start_Scenario_Went_Back(), choice);
		if (started) {
			break;
		}
		if (step != HOP_STEP_REOPEN_MAP) {
			// No directive map was shown on the way here, or the mission could not be read, so the
			// way back is the main menu. The mission to come is already on record for the campaign
			// to resume at.
			GameActive = false;
			Show_Mouse();
			return;
		}

		// The briefing was left: the campaign stands as it did at the map selection, which opens
		// again on the mission just chosen. The carried-over state in Environment was taken
		// from the mission won and keeps, with the stage following the new choice. The name is
		// emptied first so that a selection that cannot open is told from one that was made, and
		// it never leaves the mission just won to be played again.
		int house = Campaign_Hop_Find_House(hop.House, HouseTypes.Count(), [](int at) {return((char const *)HouseTypes[at]->IniName);});
		if (house < 0 && !hop.House.empty()) {
			// Leaving the briefing deleted every house type with the mission (Delete_All_Objects),
			// so the side is made again by name; the next mission's load deletes it with the rest.
			HouseTypeClass * remade = HouseTypeClass::Find_Or_Make(hop.House.c_str());
			if (remade != NULL) {
				house = HouseTypes.ID(remade);
			}
		}
		DebugString("Back to map selection: stage %d, house %s (index %d now), choice %d\n", (int)hop.Stage, hop.House.c_str(), house, choice);
		Scen->Set_Scenario_Name("");
		bool shown = false;
		if (house >= 0) {
			if ((int)Get_Required_Addon() != hop.Addon) {
				Disable_Addon(ADDON_ANY);
				Set_Required_Addon((AddonType)hop.Addon);
				if (Addon_Installed((AddonType)hop.Addon)) {
					Enable_Addon((AddonType)hop.Addon);
				}
			}
			Scen->Stage = hop.Stage;
			Scen->PlayerHouse = (HousesType)house;
			Scen->Scenario = hop.Scenario;
			Movie_Log_Set(hop.Movies);
			bool to_menu = false;
			shown = Map_Selection(Scen, &choice, true, &to_menu) != NULL;
			if (shown && to_menu) {
				if (Session.Type == GAME_NORMAL && !Session.Play && Scen->ScenarioName[0] != '\0') {
					Profiles.Record_Resume((int)Scen->Campaign, Scen->Scenario + 1, Scen->ScenarioName);
				}
				Enter_Play_Display_Mode();
				GameActive = false;
				Show_Mouse();
				return;
			}
		}
		if (!shown) {
			DebugString("Back to map selection failed; leaving for the main menu\n");
			GameActive = false;
			Show_Mouse();
			return;
		}
		Enter_Play_Display_Mode();
		Hide_Mouse();
		Keyboard->Clear();
		Environment.Stage = Scen->Stage;
		Show_Mouse();
	}
	Environment.Restore();

	Map.Render();
}


/***********************************************************************************************
 * Do_Lose -- Display losing comments.                                                         *
 *                                                                                             *
 *    Performs the lose mission processing. This will generally display a "would you like      *
 *    to replay" dialog and then either reload the scenario or set flags such that the main    *
 *    menu will appear.                                                                        *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/05/1992 JLB : Created.                                                                 *
 *=============================================================================================*/
void Do_Lose(void)
{
	Lose_Scenario(false, false);
}


/// <summary>
/// Ends the scenario as lost.
/// </summary>
/// <param name="leaving">The local player was beaten earlier and quits the match it watches. The network closes before
/// the score screen, so the other machines see it go as they see any player go; a tour battle stays open.</param>
/// <param name="fighting">Others fight on, so the score screen names no winner.</param>
static void Lose_Scenario(bool leaving, bool fighting)
{
	// The result goes to the player's service record first, so nothing below can end the
	// game another way and count it twice.
	Play_Stats_Record(STATS_LOSS);

	bool const watching = Session.Type != GAME_NORMAL && PlayerPtr->IsObserver;

	Capture_Skirmish_End_Snapshot(watching);

	if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH) {
		if (!Session.Play) {
			if (leaving) {
				Shutdown_Network();
			} else {
				Wait_For_End_Of_Queue();
			}
		}
	}

	ScenarioActive = false;
	TacticalActive = false;
	GpuShell_Clear_Hud_Super();
	GpuShell_Clear_Hud_Cameos();
	TrigSound::Clear();
	KamikazeTracker::Clear();
	TemplatedText::Clear();
	Ambience::End_Match(false);

	Scen->ElapsedTimer.Stop();
	Stop_Ingame_Movie();

	Map.Set_Default_Mouse(MOUSE_NORMAL);
	Hide_Mouse();

	Theme.Queue_Song(THEME_QUIET);

	if (!LivePlay::Active() && !Session.Play && !Cheats::Match_Unrated()) {
		int const seconds = (int)(Scen->ElapsedTimer.Value() / TIMER_SECOND);

		if (Session.Type == GAME_NORMAL) {
			Profiles.Record_Mission_Lost((int)Scen->Campaign, Scen->ScenarioName, seconds);
		} else if (Session.Type == GAME_SKIRMISH && !PlayerPtr->IsObserver) {
			// A watched match is neither won nor lost by the one watching.
			Profiles.Record_Skirmish(false, seconds);
		}
	}
	Achievements_Match_End(STATS_LOSS);
	if (!leaving) {
		WDT_Challenge_Judge(false);
	}

	/*
	**	If this is a multiplayer game, clear the game's name so we won't respond
	**	to game queries any more (in Call_Back)
	*/
	if (Session.Type != GAME_NORMAL) {
		Session.GameName[0] = 0;
	}

	/*
	**	Announce win to player.
	*/
	int const wait_seconds = Session.Type == GAME_NORMAL ? 15 : 5;
	int timeout = TickCount + (TIMER_SECOND * wait_seconds);

	while (!leaving && Is_Speaking() && (timeout > TickCount)) {
		Call_Back();
	}

	Stop_Speaking();
	Audio.Stop_Effects();
	if (leaving) {
		Speak(VOX_CONTROL_EXIT, true);
	}

	/*
	**	Stop here if this is a multiplayer game.
	*/
	if (Session.Type != GAME_NORMAL) {
		if (!Session.Play) {
			Session.GamesPlayed++;

			if (Session.Type == GAME_SKIRMISH && !watching) {
				Last_Game_Record(false);
			}

			if (Session.SkipScoreScreen || Scen->IsSkipScore) {
				DebugString("Passing over the score screen.\n");
			} else {
				if (!Shell_Score_Screen(false, fighting)) {
					Multi_Score_Presentation();
				}
			}

			Session.CurGame++;

			if (Session.CurGame >= MAX_MULTI_GAMES) {
				Session.CurGame = MAX_MULTI_GAMES - 1;
			}

			MovieSkip::LocalScope local;
			if (!watching && !leaving) {
				Play_Movie(Scen->LoseMovie);
			}
		}

		if (Session.IsWDT && !Session.Play && !watching && !Cheats::Match_Unrated()) {
			WDT_Note_Outcome(leaving ? WDT_OUTCOME_ABORT : WDT_OUTCOME_LOSE);
		}

		GameActive = false;
		Show_Mouse();
		return;
	}

	Play_Movie(Scen->LoseMovie);

	/*
	**	Start same scenario again, if the player wants to. The v2 debrief asks; where it
	**	cannot draw, the old question does.
	*/
	bool replay = false;
	int debrief = Session.Play ? SHELL_DEBRIEF_NONE : Shell_Debrief_Screen(false);
	while (debrief == SHELL_DEBRIEF_LOAD) {
		// A saved game picked here takes the place of the lost mission; backing out of the
		// list returns to the same choice.
		Show_Mouse();
		if (!LoadOptionsClass().Files_Present()) {
			WWMessageBox().Process(TXT_NO_SAVED_GAMES, TXT_OK);
		} else if (LoadOptionsClass().Load()) {
			Keyboard->Clear();
			IgnoreInput = Scen->IsInputLocked;
			if (Scen->IsInputLocked) {
				Hide_Mouse();
			}
			Map.Flag_To_Redraw(GS_REDRAW_ALL);
			return;
		}
		Hide_Mouse();
		debrief = Shell_Debrief_Screen(false);
	}
	if (debrief != SHELL_DEBRIEF_NONE) {
		Show_Mouse();
		replay = debrief == SHELL_DEBRIEF_RETRY;
	} else {
		LosePrompt::Outcome const outcome = LosePrompt::Run_Retry_Or_Load(
			Session.Play,
			[]() {
				Draw_Menu_Background();
				Show_Mouse();
				return(LosePrompt::Choice_From_MsgBox_Result(
					WWMessageBox().Process(TXT_TO_REPLAY, TXT_YES, TXT_NO, TXT_LOAD_GAME)));
			},
			[]() {
				return(LoadOptionsClass().Files_Present());
			},
			[]() {
				WWMessageBox().Process(TXT_NO_SAVED_GAMES, TXT_OK);
			},
			[]() {
				if (LoadOptionsClass().Load()) {
					Keyboard->Clear();
					IgnoreInput = Scen->IsInputLocked;
					if (Scen->IsInputLocked) {
						Hide_Mouse();
					}
					Map.Flag_To_Redraw(GS_REDRAW_ALL);
					return(true);
				}
				return(false);
			});
		if (outcome == LosePrompt::Outcome::Loaded) {
			return;
		}
		replay = (outcome == LosePrompt::Outcome::Replay);
	}

	if (replay) {
		Keyboard->Clear();
		if (!Start_Scenario(Scen->ScenarioName, false, Scen->Campaign)) {
			GameActive = false;
			Show_Mouse();
			return;
		}
		Environment.Restore();

		Map.Render();
	} else {
		GameActive = false;
	}
}


/***********************************************************************************************
 * Do_Restart -- Handle the restart mission process.                                           *
 *                                                                                             *
 *    This routine is called in the main game loop when the mission must be restarted. This    *
 *    routine will throw away the current game and reload the appropriate mission. The         *
 *    game will "resume" at the start of the mission.                                          *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   08/24/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void Do_Restart(void)
{
	ScenarioActive = false;
	TacticalActive = false;
	GpuShell_Clear_Hud_Super();
	GpuShell_Clear_Hud_Cameos();

	Scen->ElapsedTimer.Stop();
	Stop_Ingame_Movie();

	/*
	**	Start a timer going, before we restart the scenario
	*/
	CDTimerClass<SystemTimerClass> timer;
	timer = TICKS_PER_SECOND * 4;
	Theme.Queue_Song(THEME_QUIET);

	Map.Set_Default_Mouse(MOUSE_NORMAL);
	Keyboard->Clear();

	if (!Start_Scenario(Scen->ScenarioName, false, Scen->Campaign)) {
		GameActive = false;
		Show_Mouse();
		return;
	}
	Environment.Restore();

	/*
	**	Make sure the message stays displayed for at least 1 second
	*/
	while (timer > 0) {
		Call_Back();
	}
	Keyboard->Clear();

	Map.Render();
}


/// <summary>
/// Handles the player abandoning the mission in progress.
/// The scenario is shut down and the exit acknowledgement is started; the game falls back
/// out to the menus at once while it plays.
/// </summary>
void Do_Abort(void)
{
	/*
	**	A beaten player who stops watching has lost the match, unless an ally has just won
	**	it for both.
	*/
	if (Session.Type != GAME_NORMAL && !Session.Play && PlayerPtr->IsHuman && PlayerPtr->IsDefeated && !PlayerPtr->IsObserver) {
		bool won = false;
		bool lost = false;
		for (int index = 0; index < Houses.Count(); index++) {
			if (Houses[index] == NULL) {
				continue;
			}
			won = won || Houses[index]->IsToWin;
			lost = lost || Houses[index]->IsToLose;
		}
		if (!won) {
			Lose_Scenario(true, !lost);
			return;
		}
	}

	Play_Stats_Record(STATS_ABORT);
	Achievements_Match_End(STATS_ABORT);

	ScenarioActive = false;
	TacticalActive = false;
	GpuShell_Clear_Hud_Super();
	GpuShell_Clear_Hud_Cameos();
	TrigSound::Clear();
	KamikazeTracker::Clear();
	TemplatedText::Clear();
	Ambience::End_Match(false);

	Scen->ElapsedTimer.Stop();
	Scen->Scenario = 1;

	Stop_Ingame_Movie();
	Keyboard->Clear();

	Map.Set_Default_Mouse(MOUSE_NORMAL);
	Theme.Queue_Song(THEME_QUIET);

	/*
	**	The acknowledgement plays on over the menus in the player's own side's voice; nothing
	**	waits for it, so quitting takes the player straight out.
	*/
	Stop_Speaking();
	Speak(VOX_CONTROL_EXIT, true);

	if (Session.IsWDT && !Session.Play) {
		WDT_Note_Outcome(WDT_OUTCOME_ABORT);
	}

	GameActive = false;
}


/// <summary>
/// Sets the name of the scenario being played.
/// The name is what the save game system records and what the mission description and
/// briefing text are looked up by.
/// </summary>
/// <remarks>A NULL name is quietly ignored, leaving the previous name in place.</remarks>
void ScenarioClass::Set_Scenario_Name(char const * name)
{
	if (name != NULL) {
		strncpy(ScenarioName, name, sizeof(ScenarioName));
		ScenarioName[ARRAY_SIZE(ScenarioName) - 1] = '\0';
	}
}


/// <summary>
/// Corrects the known authoring errors of the stock campaign maps (mapfix.h) in the map just read.
/// </summary>
static void Apply_Map_Fixes(CCINIClass & ini, char const * fname)
{
	for (MapFix::EntryType const & entry : MapFix::Entries) {
		char value[256] = "";
		ini.Get_String(entry.Section, entry.Key, "", value, sizeof(value));
		if (MapFix::Applies(entry, fname, entry.Section, entry.Key, value)) {
			ini.Put_String(entry.Section, entry.Key, entry.Fixed);
			DebugString("MapFix: %s [%s] %s corrected\n", entry.Map, entry.Section, entry.Key);
		}
	}
}


/***********************************************************************************************
 * Read_Scenario_INI -- Read specified scenario INI file.                                      *
 *                                                                                             *
 *    Read in the scenario INI file. This routine only sets the game                           *
 *    globals with that data that is explicitly defined in the INI file.                       *
 *    The remaining necessary interpolated data is generated elsewhere.                        *
 *                                                                                             *
 * INPUT:                                                                                      *
 *          root      root filename for scenario file to read                                  *
 *                                                                                             *
 *          fresh      true = should the current scenario be cleared?                          *
 *                                                                                             *
 * OUTPUT:  bool; Was the scenario read successful?                                            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/07/1992 JLB : Created.                                                                 *
 *=============================================================================================*/
ScenarioState Read_Scenario_INI(char const * fname, bool)
{
	if (fname == NULL || strlen(fname) >= sizeof(Scen->ScenarioName)) {
		return(ScenarioState::NotRead);
	}
	Frame = 0;

	if (TournamentTime > 0) {
		TournamentTimer = TournamentTime * TICKS_PER_MINUTE;
	}

	/*
	**	Create scenario filename and read the file.
	*/
	CCINIClass ini;
	CCFileClass file(fname);

	DebugString("Read_Scenario_INI - Filename is %s\n", fname);

	int result = ini.Load(file, true);
	FrameProf::Load_Mark("scenario_file_parse");

	if (result == 0) {
		DebugString("Scenario ini load failed!\n");
		return(ScenarioState::NotRead);
	}

	strcpy(Scen->ScenarioName, fname);

	Apply_Map_Fixes(ini, fname);

	return(Read_Scenario_INI(ini));
}


/// <summary>
/// Fetches the artwork to display while a scenario loads.
/// The picture is chosen to suit the player's side and the current screen resolution, and
/// one of the pair available is taken at random so that the loading screen is not always
/// the same one.
/// </summary>
/// <param name="pos">Filled in with the position the loading text belongs at.</param>
/// <returns>Returns with the filename of the backdrop picture to display.</returns>
char const * Pick_Load_Background_Name(Point2D & pos, char const * scenario_fname)
{
	static char _selected_background[_MAX_PATH] = {};

	std::vector<LoadScreen::Entry> map_entries;
	char map_player[64] = {};
	if (Session.Type == GAME_NORMAL && !Scen->IsRandom && scenario_fname != NULL && scenario_fname[0] != '\0') {
		CCFileClass map_file(scenario_fname);
		CCINIClass map_ini;
		if (map_file.Is_Available() && map_ini.Load(map_file, false)) {
			if (map_ini.Section_Present("LoadingScreens")) {
				int const count = map_ini.Entry_Count("LoadingScreens");
				char entry_buf[512];
				for (int i = 0; i < count; ++i) {
					char const * key = map_ini.Get_Entry("LoadingScreens", i);
					if (key == nullptr) {
						continue;
					}
					entry_buf[0] = '\0';
					map_ini.Get_String("LoadingScreens", key, "", entry_buf, sizeof(entry_buf));
					LoadScreen::Entry parsed;
					if (LoadScreen::Parse_Entry(entry_buf, parsed)) {
						map_entries.push_back(std::move(parsed));
					}
				}
			}
			map_ini.Get_String("Basic", "Player", "", map_player, sizeof(map_player));
		}
	}

	int house_index = 0;
	char const * house_name = "GDI";
	std::string resolved_house_name;

	if (Session.Type == GAME_NORMAL) {
		CampaignClass const * campaign = (Scen->Campaign != CAMPAIGN_NONE) ? Campaigns[Scen->Campaign] : NULL;
		CampaignLoadSide::Resolution const res = CampaignLoadSide::Resolve(
			campaign != NULL ? campaign->Side : "",
			map_player,
			campaign != NULL ? campaign->CDNumber : 0,
			campaign != NULL ? campaign->ScenarioName : "",
			[](char const * name) {
				return static_cast<int>(HouseTypeClass::From_Name(name));
			},
			[](int idx) -> std::string {
				if (idx >= 0 && idx < HouseTypes.Count() && HouseTypes[idx] != NULL) {
					return std::string(static_cast<char const *>(HouseTypes[idx]->IniName));
				}
				return {};
			},
			[](char const * name) {
				return static_cast<int>(SideClass::From_Name(name));
			});
		house_index = res.HouseIndex;
		resolved_house_name = res.HouseName;
		house_name = resolved_house_name.c_str();
	} else {
		house_index = (Session.Players.Count() > 0) ? static_cast<int>(Session.Players[0]->Player.House) : 0;
		if (house_index >= 0 && house_index < HouseTypes.Count() && HouseTypes[house_index] != NULL) {
			house_name = HouseTypes[house_index]->IniName;
		} else {
			house_name = (house_index == 1) ? "Nod" : "GDI";
		}
	}

	bool const is_campaign = (Session.Type == GAME_NORMAL);
	bool const is_multiplayer = (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH);

	LoadScreen::Selection const sel = LoadScreen::Select(
		UIControls.LoadingScreens,
		map_entries,
		is_campaign,
		house_index,
		house_name,
		VisibleRect.Width,
		VisibleRect.Height,
		is_multiplayer,
		[](char const * file) {
			return file != nullptr && file[0] != '\0' && CCFileClass(file).Is_Available();
		},
		[](std::size_t count) -> std::size_t {
			if (count <= 1u) {
				return 0u;
			}
			return static_cast<std::size_t>(NonCriticalRandomNumber(0, static_cast<int>(count) - 1));
		});

	std::snprintf(_selected_background, sizeof(_selected_background), "%s", sel.ImageFile.c_str());
	pos = Point2D(sel.TextPos.X, sel.TextPos.Y);
	return(_selected_background);
}


/// <summary>
/// Performs the multiplayer adjustments that must wait for the map.
/// Each side's starting units and any random crates are placed, and everyone is allied
/// with the special house. None of this can be done until every object in the scenario
/// has been read, so it is left until the very end.
/// </summary>
/// <param name="official">Is this one of the maps that shipped with the game?</param>
void Multiplayer_Last_Minute_Fixups(bool official)
{
	Call_Back();

	/*
	**	Units must be created for each house.  If bases are ON, this routine
	**	will create an MCV along with the units; otherwise, it will just create
	**	a whole bunch of units.  Session.Options.UnitCount is the total # of units
	**	to create.
	*/
	if (!Debug_Map) {
		int save_init = ScenarioInit;			// turn ScenarioInit off
		ScenarioInit = 0;
		Create_Units(official);
		ScenarioInit = save_init;				// turn ScenarioInit back on
	}
	Session.Update_Progress(93);
	Call_Back();

	/*
	**	Place crates if random crates are enabled for
	**	this scenario.
	*/
	if (Session.Options.Goodies) {
		int count = std::max(Rule->CrateMinimum, Session.NumPlayers);
		count = std::min(count, Rule->CrateMaximum);
		for (int index = 0; index < count; index++) {
			Map.Place_Random_Crate();
		}
	}
	Call_Back();

	/*
	**	Compute my starting location as the average Coord of all my stuff.
	*/
	Map.Compute_Start_Pos();

	HouseClass * special_hptr = House_From_HousesType(HouseTypeClass::From_Name("Special"));

	for (int i = 0; i < Houses.Count(); i++) {
		Houses[i]->Base.House = Houses[i];

		if (!Houses[i]->IsHuman && !Houses[i]->Class->IsMultiplayPassive) {

			Houses[i]->PickEnemyTimer = AIPersonality::Hate_Delay(Houses[i], Rule->AIHateDelays[Houses[i]->Difficulty]);

			int available_money = Houses[i]->Own_Money();
			Houses[i]->Refund_Money((int)((Rule->MultiplayerAICreditMultipliers[Houses[i]->Difficulty] / 100.0) * available_money));
		}

		if (Houses[i]->Class->IsMultiplayPassive) {
			Houses[i]->Class->IsWallOwner = false;
		} else {
			Houses[i]->Class->IsWallOwner = true;
		}

		if (special_hptr != NULL && Houses[i] != special_hptr) {
			Houses[i]->Make_Ally(special_hptr);
			special_hptr->Make_Ally(Houses[i]);
		}
	}
}


/// <summary>
/// Reads a scenario from the database supplied.
/// This is the workhorse of scenario startup. Whatever scenario was in place is cleared,
/// the theater, side, and rules are prepared, and then every object type in the game is
/// given the chance to read itself in. The loading screen is kept moving throughout, since
/// this can take a while.
/// </summary>
/// <param name="is_mapgen">Is the scenario built by the random map generator?</param>
/// <returns>bool; Was the scenario read successfully?</returns>
ScenarioState Read_Scenario_INI(CCINIClass const & ini, bool is_mapgen)
{
	char buffer[_MAX_PATH];

	ScenarioInit++;

	ScenarioMapDigest = static_cast<unsigned int>(ini.Get_Fresh_Unique_ID());

	DebugString("Clearing old scenario\n");
	Clear_Scenario();

	if (Session.Type == GAME_NORMAL) {
		Scen->Difficulty = Session.CampaignDifficulty;
		Scen->CDifficulty = Session.CampaignCDifficulty;
		Scen->Special.IsFogOfWar = false;
		Special.IsFogOfWar = false;
		bool const shroud = !LivePlay::Pending() && !LivePlay::Active();
		Scen->Special.IsShroud = shroud;
		Special.IsShroud = shroud;
		Scen->Special.IsVisceroid = false;
		Special.IsVisceroid = false;
	} else {
		GameModes::Apply_Forced(Session.Options);

		// A squad match fixes its alliances itself, before the scenario is read.
		if (Session.Type != GAME_INTERNET) {
			bool fixed = GameModes::Active().Teams == MODETEAMS_FIXED;
			Scen->Special.IsAllianceFixed = fixed;
			Special.IsAllianceFixed = fixed;
		}
		Scen->Difficulty = (DiffType)Session.Options.AIDifficulty;
		Scen->CDifficulty = Computer_Handicap(Scen->Difficulty);
		Scen->Special.IsFogOfWar = Session.Options.FogOfWar;
		Special.IsFogOfWar = Session.Options.FogOfWar;
		Scen->Special.IsShroud = Session.Options.Shroud;
		Special.IsShroud = Session.Options.Shroud;
	}

	char const * const BASIC = "Basic";
	Scen->InitTime = ini.Get_Int(BASIC, "InitTime", 10000);
	bool official = ini.Get_Bool(BASIC, "Official", false);

	if (Session.Type == GAME_NORMAL) {
		Disable_Addon(ADDON_ANY);
		Scen->RequiredAddOn = (AddonType)ini.Get_Int(BASIC, "RequiredAddOn", ADDON_BASE_GAME);
		Set_Required_Addon(Scen->RequiredAddOn);
		if (!Addon_Installed(Scen->RequiredAddOn)) {
		ScenarioInit--;
			return(ScenarioState::NotRead);
		}
		Enable_Addon(Scen->RequiredAddOn);
	} else {
		Scen->RequiredAddOn = Get_Required_Addon();
	}

	/*
	**
	*/
	Session.Update_Progress(3);
	Swizzler.Discard();

	/*
	**
	*/
	DebugString("Creating new tactical map\n");
	if (TacticalMap != NULL) {
		delete TacticalMap;
	}

	TacticalMap = new Tactical;
	Map.Set_View_Dimensions(TacticalRect);

	/*
	**
	*/
	DebugString("Initializing Theater\n");
	Scen->Theater = ini.Get_TheaterType("Map", "Theater", THEATER_TEMPERATE);
	if (Scen->Theater == THEATER_NONE) {
		DebugString("The map's theater is not one of the game's theaters\n");
		ScenarioInit--;
		return(ScenarioState::TerrainDamaged);
	}
	if (!Theater_Is_Installed(Scen->Theater)) {
		DebugString("The files of the map's theater, %s, are not all there\n", Theaters[Scen->Theater].Name);
		Scen->Theater = THEATER_NONE;
		ScenarioInit--;
		return(ScenarioState::TheaterMissing);
	}
	Init_Theater(Scen->Theater);
	FrameProf::Load_Mark("init_theater");
	IonStormClass::Weather_Read_Scenario_INI(ini);

	Session.Update_Progress(30);

	/*
	**
	*/
	if (Session.Type == GAME_NORMAL) {
		ini.Get_String(BASIC, "Player", "GDI", buffer, sizeof(buffer));
		Scen->IsGDI = strcmpi(buffer, "GDI") == 0;
		Scen->SpeechSide = Scen->IsGDI == true ? SIDE_GDI : SIDE_NOD;
	} else {
		Scen->IsGDI = Session.PlayerIsGDI;
		Scen->SpeechSide = Session.PlayerIsGDI == false ? SIDE_NOD : SIDE_GDI;
	}

	DebugString("Calling Prep_For_Side()\n");
	if (!Prep_For_Side(Scen->IsGDI == true ? SIDE_GDI : SIDE_NOD)) {
		ScenarioInit--;
		return(ScenarioState::NotRead);
	}

	/*
	**
	*/
	DebugString("Initializeing Rules\n");
	Rulesets::Activate();
	Rule->Initialize(*RuleINI);
	Session.Update_Progress(35);
	Call_Back();

	/*
	**
	*/
	if (Session.Type == GAME_NORMAL) {
		Scen->SpeechSide = ini.Get_Side("Basic", "SpeechSide", Scen->SpeechSide);
		Scen->SidebarSide = SIDE_NONE;
		char sidebar_buf[64] = "";
		if (ini.Get_String("Basic", "SidebarSide", "", sidebar_buf, sizeof(sidebar_buf)) > 0) {
			int const side_count = std::max<int>(Sides.Count(), (int)SIDE_COUNT);
			int const parsed_sidebar = SidebarSideLogic::Parse_Token(sidebar_buf, side_count, [](char const * s) {
				return(static_cast<int>(SideClass::From_Name(s)));
			});
			if (parsed_sidebar >= 0) {
				Scen->SidebarSide = static_cast<SideType>(parsed_sidebar);
			}
		}
		SideType const country_side = Scen->IsGDI ? SIDE_GDI : SIDE_NOD;
		int const side_count = std::max<int>(Sides.Count(), (int)SIDE_COUNT);
		SideType const effective_ui_side = static_cast<SideType>(SidebarSideLogic::Resolve_Effective_Side(static_cast<int>(Scen->SidebarSide), static_cast<int>(country_side), side_count));
		if (effective_ui_side != country_side) {
			if (!Prep_For_Side(effective_ui_side)) {
				Scen->SidebarSide = SIDE_NONE;
			}
		}
	} else {
		Scen->SidebarSide = SIDE_NONE;
	}

	/*
	**
	*/
	DebugString("Calling Prep_Speech_For_Side()\n");
	if (!Prep_Speech_For_Side(Scen->SpeechSide)) {
		ScenarioInit--;
		return(ScenarioState::NotRead);
	}

	/*
	**
	*/
	DebugString("Calling Scen->Read_Global_INI(*RuleINI);\n");
	Scen->Read_Global_INI(*RuleINI);
	Call_Back();

	/*
	**
	*/
	if (Session.Type == GAME_NORMAL) {
		BuildingTypeClass::Reset_Mission_Capture();
	}

	DebugString("Calling Rule->Addition() with scenario overrides\n");
	MapGeneratorClass::Invalidate_Init_Cache();
	AnimTypeClass const * const marker = Rule->MoveFlash;
	Rule->Addition(ini);
	// The marker of a move order appears on the machine that gives the order and on no other, so a match against other
	// machines keeps the one the rules files name.
	if (Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH) {
		Rule->MoveFlash = marker;
	}
	Rule->Mirror_Split_Bans(ini);
	Fold_Rank_Bonuses();
	FrameProf::Load_Mark("rules_and_overrides");
	DebugString("Finished Rule->Addition() with scenario overrides\n");
	Session.Update_Progress(45);

	/*
	**	Init the Scenario CRC value
	*/
	ScenarioCRC = 0;
#ifdef TOFIX
	len = strlen(buffer);
	for (int i = 0; i < len; i++) {
		val = (unsigned char)buffer[i];
		Add_CRC(&ScenarioCRC, (unsigned int)val);
	}
#endif

	/*
	**	Read in the specific information for each of the house types.  This creates
	**	the houses of different types.
	*/
	if (Session.Type == GAME_NORMAL) {
		DebugString("Reading in scenario house types\n");
		HouseClass::Read_All(ini);
	}
	Session.Update_Progress(50);

	/*
	**
	*/
	if (Scen->Read_INI(ini) == false) {
		ScenarioInit--;
		return(ScenarioState::NotRead);
	}
	TutorialText.Read_Overrides(ini);

	Session.Update_Progress(58);

	/*
	**
	*/
	_IsLeavingOutLifeforms = Session.Type == GAME_SKIRMISH && _LifeformsOverride == 0;
	if (Session.Type == GAME_NORMAL) {
		_LifeformsOverride = -1;
		Special.IsMCVDeploy = Scen->Special.IsMCVDeploy;
		Special.IsVisceroid = Scen->Special.IsVisceroid;
	} else {
		int const life_override = (Session.Type == GAME_SKIRMISH) ? _LifeformsOverride : -1;
		_LifeformsOverride = -1;
		Special.IsDestroyBridges = Session.Options.BridgeDestruction;
		if (is_mapgen || Scen->IsRandom) {
			if (life_override >= 0) {
				RandomMapGen.SeedData.TiberiumWildlife = (life_override > 0)
					? std::max(RandomMapGen.SeedData.TiberiumWildlife, 30)
					: 0;
			}
			bool const life_on = (RandomMapGen.SeedData.TiberiumWildlife > 0);
			Scen->Special.IsVisceroid = life_on;
			Special.IsVisceroid = life_on;
			Scen->IsTiberiumDeathToVisceroid = life_on;
		} else if (Session.IsWDT) {
			WDTTerritory const * const territory = WDT_Get_Territory(Session.WDTTerritory);
			bool const life_on = (territory == NULL || territory->TiberiumCreatures);
			Scen->Special.IsVisceroid = life_on;
			Special.IsVisceroid = life_on;
			Scen->IsTiberiumDeathToVisceroid = life_on;
		} else if (life_override >= 0) {
			bool const life_on = (life_override > 0);
			Scen->Special.IsVisceroid = life_on;
			Special.IsVisceroid = life_on;
			Scen->IsTiberiumDeathToVisceroid = life_on;
		} else {
			Special.IsVisceroid = Scen->Special.IsVisceroid;
		}
	}

	// A skirmish never goes through the network setup that copies the truce across, so the
	// choice made on the skirmish screen is applied here.
	if (Session.Type == GAME_SKIRMISH) {
		Special.IsHarvesterImmune = Session.Options.HarvTruce;
		Scen->Special.IsHarvesterImmune = Session.Options.HarvTruce;
	}
	Special.Apply_To_Game();

	Call_Back();

	/*
	**	Read the Waypoint entries.
	*/
	Scen->Read_Waypoints(ini);

	// Owners are resolved as objects are read, so start positions are settled ahead of them.
	if (Session.Type != GAME_NORMAL && !is_mapgen && !Debug_Map) {
		Assign_Start_Positions(official);
		Read_Spawn_Houses(ini);
	}

	/*
	**	Read in the team-type data. The team types must be created before any
	**	triggers can be created.
	*/
	TeamTypeClass::Read_All(Rulesets::AI_Rules(), SCOPE_GLOBAL);
	if (Addon_Enabled(ADDON_FIRESTORM) == true) {
		TeamTypeClass::Read_All(Rulesets::Firestorm_AI_Rules(), SCOPE_GLOBAL);
	}
	TeamTypeClass::Read_All(ini, SCOPE_LOCAL);
	TeamTypeClass::Read_After_Map(Rulesets::AI_Rules(), SCOPE_GLOBAL);
	if (Addon_Enabled(ADDON_FIRESTORM) == true) {
		TeamTypeClass::Read_After_Map(Rulesets::Firestorm_AI_Rules(), SCOPE_GLOBAL);
	}

	/*
	**
	*/
	ScriptTypeClass::Read_All(Rulesets::AI_Rules(), SCOPE_GLOBAL);
	if (Addon_Enabled(ADDON_FIRESTORM) == true) {
		ScriptTypeClass::Read_All(Rulesets::Firestorm_AI_Rules(), SCOPE_GLOBAL);
	}
	ScriptTypeClass::Read_All(ini, SCOPE_LOCAL);

	/*
	**
	*/
	TaskForceClass::Read_All(Rulesets::AI_Rules(), SCOPE_GLOBAL);
	if (Addon_Enabled(ADDON_FIRESTORM) == true) {
		TaskForceClass::Read_All(Rulesets::Firestorm_AI_Rules(), SCOPE_GLOBAL);
	}
	TaskForceClass::Read_All(ini, SCOPE_LOCAL);

	/*
	**	Read in the trigger data. The triggers must be created before any other
	**	objects can be initialized.
	*/
	TriggerTypeClass::Read_All(ini);
	TagTypeClass::Read_All(ini);

	AITriggerTypeClass::Read_All(Rulesets::AI_Rules(), SCOPE_GLOBAL);
	if (Addon_Enabled(ADDON_FIRESTORM) == true) {
		AITriggerTypeClass::Read_All(Rulesets::Firestorm_AI_Rules(), SCOPE_GLOBAL);
	}
	AITriggerTypeClass::Read_All(ini, SCOPE_LOCAL);

	// The trigger types outlive a match; a skirmish or network match starts with no track record. The old match's
	// teams were deleted by Clear_Scenario above, so their credit is already given.
	if (Session.Type != GAME_NORMAL || LivePlay::Pending() || LivePlay::Active()) {
		AI_Log(NULL, "TRIGRESET triggers=%d", AITriggerTypeClass::Reset_Counts());
	}
	FrameProf::Load_Mark("houses_teams_scripts_triggers");

	Session.Update_Progress(60);

	/*
	**	Read in the map control values. This includes dimensions
	**	as well as theater information.
	*/
	if (!Map.Read_INI(ini)) {
		ScenarioInit--;
		return(ScenarioState::TerrainDamaged);
	}
	GasVents::Read_Map(ini);	// Over the theatre's values, which came with its control file just now.
	UrbanDirector::Read_Map(ini);
	RailTraffic::Read_Map(ini);
	FrameProf::Load_Mark("map_read");
	Call_Back();

	/*
	**
	*/
	TubeClass::Read_INI(ini);

	BuildingTypeClass::Post_Read_Tile_Fixup();

	Map.Flag_To_Redraw(GS_REDRAW_ALL);

	Session.Update_Progress(70);

	Call_Back();

	/*
	**	Read in any normal overlay objects.
	*/
	OverlayClass::Read_INI(ini);
	Call_Back();

	/*
	**
	*/
	Map.Reset_Iterator();
	CellClass * cptr = Map.Iterate();
	while (cptr) {
		cptr->Recalc_Attributes();
		cptr = Map.Iterate();
	}

	/*
	**
	*/
	OverlayClass::Post_Read_Vein_Fixups();

	/*
	**	Read in and place the 3D terrain objects.
	*/
	TerrainClass::Read_INI(ini);
	Call_Back();

	/*
	**
	*/
	VeinholeMonsterClass::Init_Vein_Growth_System(true);
	TiberiumClass::Init_Tiberium_Growth_System();
	TiberiumClass::Init_Tiberium_Spread_System();
	Session.Update_Progress(72);

	/*
	**
	*/
	Map.Compute_Radar_Image();

	/*
	**	Read in and place the units (all sides).
	*/
	UnitClass::Read_INI(ini);
	Call_Back();
	Session.Update_Progress(74);

	AircraftClass::Read_INI(ini);
	Call_Back();

	/*
	**	Read in and place the infantry units (all sides).
	*/
	InfantryClass::Read_INI(ini);
	Call_Back();
	Session.Update_Progress(76);

	LightSourceClass::Recalc = false;

	/*
	**	Read in and place all the buildings on the map.
	*/
	BuildingClass::Read_INI(ini);
	Call_Back();
	Session.Update_Progress(78);

	LightSourceClass::Recalc = true;

	Call_Back();

	/*
	**	Read in any smudge overlays.
	*/
	SmudgeClass::Read_INI(ini);
	Call_Back();

	/*
	**
	*/
	CCINIClass mini;
	CCFileClass cfile;
	int const vein_cells = Rule->MaxVeinholeGrowth;

	if (Session.Type == GAME_NORMAL) {
		char base[_MAX_FNAME];
		_splitpath(Scen->ScenarioName, NULL, NULL, base, NULL);
		snprintf(buffer, sizeof(buffer), "%s.INI", base);
		cfile.Set_Name(buffer);

		if (cfile.Is_Available() == true) {
			mini.Load(cfile, false);
			Rule->Addition(mini);
		}

		cfile.Close();
		if (Scen->RequiredAddOn > ADDON_FIRST) {
			char fname[32];
			sprintf(fname, "MISSION%1d.INI", Scen->RequiredAddOn);
			cfile.Set_Name(fname);
		} else {
			cfile.Set_Name("MISSION.INI");
		}

		if (cfile.Is_Available() == true) {
			mini.Load(cfile, false);

			if (mini.Is_Present(Scen->ScenarioName, "Name")) {
				mini.Get_String(Scen->ScenarioName, "Name", "", Scen->Description, sizeof(Scen->Description));
			}

			if (mini.Is_Present(Scen->ScenarioName, "Briefing")) {
				mini.Get_String(Scen->ScenarioName, "Briefing", "", buffer, sizeof(buffer));

				if (strlen(buffer) > 0) {
					mini.Get_TextBlock(buffer, Scen->BriefingText, sizeof(Scen->BriefingText));
				}
			}
		}
	}

	if (Session.Type == GAME_SKIRMISH) {
		if (Just4Fun) {
			cfile.Close();
			cfile.Set_Name("TMCJ4F.INI");

			if (cfile.Is_Available() == true) {
				mini.Load(cfile, false);
				Rule->Addition(mini);
			}
		}
	}

	// The vein tables are made by now, so rules added here do not lengthen them.
	Rule->MaxVeinholeGrowth = std::min(Rule->MaxVeinholeGrowth, vein_cells);

	// A campaign mission's own INI or Just4Fun's may have named ability lists again.
	Fold_Rank_Bonuses();

	Session.Update_Progress(82);
	Call_Back();

	/*
	**	Perform a final overpass of the map. This handles smoothing of certain
	**	types of terrain (tiberium).
	*/
	Map.Overpass();

	Session.Update_Progress(86);
	Call_Back();

	Session.Update_Progress(90);
	Call_Back();

	/*
	**	Multi-player last-minute fixups:
	**	- If bases are disabled, create the scenario dynamically
	**	- Remove any flag spot overlays lying around
	**	- If capture-the-flag is enabled, assign flags to cells.
	*/
	if (Session.Type != GAME_NORMAL && !is_mapgen) {
		Multiplayer_Last_Minute_Fixups(ini.Get_Bool(BASIC, "Official", false));
	}

	Call_Back();

	if (!Swizzler.Resolve()) {
		ScenarioInit--;
		return(ScenarioState::NotRead);
	}

	Session.Update_Progress(96);
	Call_Back();

	Process_Deferred_Deletion();

	if (Session.Type != GAME_NORMAL) {
		Scen->Special = Special;
		IonStormClass::Weather_Lobby_Ion_Storms(Scen->Special, ini);
	}

	/*
	**	Return with flag saying that the scenario file was read.
	*/
	BadlandsFlood::Rebuild_Channel_Map();
	ScenarioInit--;

	int save_init = ScenarioInit;
	ScenarioInit = 0;
	BuildingClass::Init_All_Laser_Fences();
	ScenarioInit = save_init;

	Session.Update_Progress(98);
	Call_Back();

	Map.Clear_Background_Stack();

	/*
	**	The shroud starts closed. Only fog of war needs its own set-up here; the fog follows the
	**	skirmish/multiplayer option (and is always off for the campaign) as set above.
	*/
	if (Scen->Special.IsFogOfWar) {
		Map.Init_Fog_System();
	}
	if (!Scen->Special.IsShroud) {
		Map.Reveal_The_Map(false);
	}

	if (Session.Type != GAME_NORMAL && PlayerPtr->IsObserver) {
		PlayerPtr->Become_ObiWan();
	}

	RadarEventClass::Clear();

	SideType const player_side = (PlayerPtr != NULL && PlayerPtr->Class != NULL)
		? PlayerPtr->Class->Side
		: (Scen->IsGDI ? SIDE_GDI : SIDE_NOD);
	char const * side_name = (player_side >= 0 && player_side < Sides.Count() && Sides[player_side] != NULL)
		? static_cast<char const *>(Sides[player_side]->IniName)
		: (Scen->IsGDI ? "GDI" : "Nod");
	UIControls.Apply_Side_Colors(side_name);

	Map.Complete_Radar_Refresh();

	return(ScenarioState::Ok);
}


/***********************************************************************************************
 * Write_Scenario_INI -- Write the scenario INI file.                                          *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      root      root filename for the scenario                                               *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      none.                                                                                  *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/07/1992 JLB : Created.                                                                 *
 *   05/11/1995 JLB : Updates movie data.                                                      *
 *=============================================================================================*/
void Write_Scenario_INI(char const * fname, bool mplayer)
{
	CCINIClass ini;

	/*
	**	Preload the old scenario if it is present because there may
	**	be some fields in the INI that are processed but not written
	**	out. Preloading the scenario will preserve these manually
	**	maintained entries.
	*/
	if (Debug_Map) {
		if (CCFileClass(fname).Is_Available()) {
			CCFileClass cfile(fname);
			ini.Load(cfile, true);
		}
	}

	Scen->Write_INI(ini, mplayer);

	if (mplayer) {
		if (RandomMapGen.MapPreview != NULL && RandomMapGen.MapPreview->Get_Preview_Surface() != NULL) {
			RandomMapGen.MapPreview->Write_INI(ini);
		} else {
			MapPreviewClass map_preview;
			map_preview.Create_Preview(1, false);
			map_preview.Write_INI(ini);
		}
	} else {
		HouseClass::Write_All(ini);
	}
	Map.Write_INI(ini);
	TerrainClass::Write_INI(ini);
	UnitClass::Write_INI(ini);
	InfantryClass::Write_INI(ini);
	AircraftClass::Write_INI(ini);
	BuildingClass::Write_All(ini);
	OverlayClass::Write_INI(ini);
	SmudgeClass::Write_INI(ini);
	TubeClass::Write_INI(ini);

	if (!mplayer || Debug_Map) {
		ScriptTypeClass::Write_All(ini, SCOPE_LOCAL);
		TaskForceClass::Write_All(ini, SCOPE_LOCAL);
		TeamTypeClass::Write_All(ini, SCOPE_LOCAL);
		AITriggerTypeClass::Write_All(ini, SCOPE_LOCAL);
	}

	TriggerTypeClass::Write_All(ini);
	TagTypeClass::Write_All(ini);

	RawFileClass rawfile(fname);
	ini.Save(rawfile, true);
}


/// <summary>
/// Fetches the node describing one seat of the match. The player list is in each machine's
/// own order, so a seat is found by the house it was assigned, not by position.
/// </summary>
/// <returns>The node describing that seat, or NULL if the match does not hold it.</returns>
static NodeNameType * Seated_Node(int seat)
{
	for (int i = 0; i < Session.Players.Count(); i++) {
		if (Session.Players[i]->Player.ID == seat) {
			return(Session.Players[i]);
		}
	}

	for (int i = 0; i < Session.Computers.Count(); i++) {
		if (Session.Computers[i]->Player.ID == seat) {
			return(Session.Computers[i]);
		}
	}

	return(NULL);
}


/// <summary>
/// The color of the Neutral or Special house in a match: its country's own Color=, which a map may set.
/// </summary>
/// <param name="scheme">The country's color scheme.</param>
/// <returns>The scheme to use. Grey comes back as LightGrey, since official maps use either name for the same look.</returns>
static int Passive_House_Scheme(int scheme)
{
	if (scheme < 0 || scheme >= ColorSchemes.Count() || ColorSchemes[scheme]->IntensityLevels != NUM_INTENSITY_LEVELS || stricmp(ColorSchemes[scheme]->Name, "Grey") == 0) {
		return(Fetch_Scheme_Index_By_Name("LightGrey", NUM_INTENSITY_LEVELS));
	}
	return(scheme);
}


/***********************************************************************************************
 * Assign_Houses -- Assigns multiplayer houses to various players                              *
 *                                                                                             *
 * This routine assigns all players to a multiplayer house slot; it forms network connections  *
 * to each player.  The Connection ID used is the value for that player's HousesType.          *
 *                                                                                             *
 * PlayerPtr is also set here.                                                                 *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      none.                                                                                  *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      none.                                                                                  *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      This routine assumes the 'Players' vector has been properly filled in with players'    *
 *      names, addresses, color, etc.                                                          *
 *      Also, it's assumed that the HouseClass's have all been created & initialized.          *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/09/1995 BRR : Created.                                                                 *
 *   07/14/1995 JLB : Records name of player in house structure.                               *
 *=============================================================================================*/
void Assign_Houses(void)
{
	int i;
	HousesType pref_house;

	//------------------------------------------------------------------------
	// Initialize
	//------------------------------------------------------------------------
	bool color_used[64];
	static_assert(ARRAY_SIZE(color_used) >= PlayerColors::COUNT);
	for (i = 0; i < ARRAY_SIZE(color_used); i++) {
		color_used[i] = false;
	}

	bool assigned[MAX_PLAYERS];
	for (i = 0; i < MAX_PLAYERS; i++) {
		assigned[i] = false;
	}

	// Every match starts at its starting zoom, with no house watched (observerzoom.h, observerview.h).
	Observer_Zoom_Reset();
	Observer_View_Reset();

	/*
	**	A network lobby seat that chose to watch names the observer side. It becomes an
	**	observer seat here, on a playable side's house type, which it never plays.
	*/
	// A mode that fixes the side (Orbital Drop: GDI) seats every player and computer on it.
	int const forced_house = GameModes::Forced_House_Type();

	for (i = 0; i < Session.Players.Count(); i++) {
		NodeNameType * seat = Session.Players[i];
		if (seat->Player.House == LOBBY_OBSERVER_HOUSE || seat->Player.House < 0 || seat->Player.House >= HouseTypes.Count()) {
			if (seat->Player.House == LOBBY_OBSERVER_HOUSE) {
				seat->Player.IsObserver = true;
			}
			seat->Player.House = 0;
			for (int h = 0; h < HouseTypes.Count(); h++) {
				if (HouseTypes[h]->IsMultiplay) {
					seat->Player.House = h;
					break;
				}
			}
		}
	}

	/*
	**	Every seat must wear one of the sixteen colours: the colour indexes color_used and the
	**	scheme table. A seat whose colour is none (a lobby that sent -1) takes the first colour no
	**	other seat holds. Every machine holds the same seat list, so each repairs it alike; a list
	**	of valid colours is left exactly as it was.
	*/
	{
		bool held[PlayerColors::COUNT] = {};
		for (i = 0; i < Session.Players.Count(); i++) {
			int const color = Session.Players[i]->Player.Color;
			if (PlayerColors::Is_Valid(color)) {
				held[color] = true;
			}
		}
		for (i = 0; i < Session.Players.Count(); i++) {
			NodeNameType * seat = Session.Players[i];
			if (!PlayerColors::Is_Valid(seat->Player.Color)) {
				int const color = PlayerColors::First_Free(held);
				seat->Player.Color = color >= 0 ? color : 0;
				held[seat->Player.Color] = true;
			}
		}
	}

//	DebugString( "Assign_Houses()\n" );
	//------------------------------------------------------------------------
	// Assign each player in 'Players' to a multiplayer house.  Players will
	// be sorted by their chosen color value (this value must be unique among
	// all the players).
	//------------------------------------------------------------------------
	for (i = 0; i < Session.Players.Count(); i++) {

		//.....................................................................
		// Find the player with the lowest color index
		//.....................................................................
		int index = -1;
		int lowest_color = -1;
		for (int j = 0; j < Session.Players.Count(); j++) {
			//..................................................................
			// If we've already assigned this house, skip it.
			//..................................................................
			if (!assigned[j] && (lowest_color == -1 || Session.Players[j]->Player.Color < lowest_color)) {
				lowest_color = Session.Players[j]->Player.Color;
				index = j;
			}
		}
		assigned[index] = true;

		NodeNameType * player = Session.Players[index];

		//.....................................................................
		// Mark this player as having been assigned.
		//.....................................................................
		// An observer shows its colour on nothing, so it leaves the colour free for a player.
		if (!player->Player.IsObserver && player->Player.House != LOBBY_OBSERVER_HOUSE) {
			color_used[player->Player.Color] = true;
		}

		/*
		**	Assign the lowest-color'd player to the next available slot in the
		**	HouseClass array.
		*/
		int const seat_house = (forced_house >= 0 && !player->Player.IsObserver) ? forced_house : player->Player.House;
		HouseClass * housep = new HouseClass(HouseTypes[seat_house]);

		housep->IniName = player->Name;
		housep->IsHuman = true;
		housep->Init_Data(player->Player.Color, (HousesType)seat_house, Session.Options.Credits);

		housep->Scheme = Session.Color_Index_To_Scheme(player->Player.Color);
		housep->Initialize_Radar_Color();

		if (index == 0) {
			PlayerPtr = housep;
			PlayerPtr->IsPlayerControl = true;
		}

		/*
		**	Convert the build level into an actual tech level to assign to the house.
		**	There isn't a one-to-one correspondence.
		*/
		housep->Control.TechLevel = BuildLevel;

		housep->Assign_Handicap(DIFF_NORMAL);

		housep->SpawnWaypoint = player->Player.SpawnChoice;

		if (player->Player.IsObserver) {
			housep->IsObserver = true;
			housep->IsDefeated = true;
			int const grey = Fetch_Scheme_Index_By_Name("LightGrey", NUM_INTENSITY_LEVELS);
			if (grey >= 0) {
				housep->Scheme = grey;
			}
			housep->RemapColorRGB = RGBClass(167, 172, 179);
			housep->Initialize_Radar_Color();
		}

		//.....................................................................
		// Record where we placed this player
		//.....................................................................
		player->Player.ID = housep->HeapID;

//		DebugString( "Assigned ID of %i to %s\n", house, player->Name );
	}

	// With nobody playing, only the computer's last enemy falling can end the match.
	Session.AIOnly = true;
	for (i = 0; i < Session.Players.Count(); i++) {
		if (!Session.Players[i]->Player.IsObserver) {
			Session.AIOnly = false;
		}
	}

	//------------------------------------------------------------------------
	// Now assign computer players to the remaining houses.
	//------------------------------------------------------------------------
	for (i = Session.Players.Count(); i < Session.Players.Count() + Session.Options.AIPlayers; i++) {

		/*
		 * A launch file may have seated this computer player. Anything it left unnamed the game
		 * picks, as it does for a game set up from the menu.
		 */
		int seatnum = i - Session.Players.Count();
		NodeNameType * seat = seatnum < Session.Computers.Count() ? Session.Computers[seatnum] : NULL;

		DynamicVectorClass<HousesType> multiplay_houses;
		for (int h = 0; h < HouseTypes.Count(); h++) {
			if (HouseTypes[h]->IsMultiplay) {
				multiplay_houses.Add(HouseTypes[h]->House);
			}
		}
		if (multiplay_houses.Count() > 0) {
			pref_house = multiplay_houses[Random_Pick(0, multiplay_houses.Count() - 1)];
		} else {
			pref_house = (HousesType)Random_Pick(0, 1);
		}
		if (seat != NULL && seat->Player.House != -1) {
			pref_house = (HousesType)seat->Player.House;
		}
		if (forced_house >= 0) {
			pref_house = (HousesType)forced_house;
		}

		// Pick a color for this house; keep looping until we find one. When all eight drawn
		// colours are taken, the first free one of the rest is used without a draw, and the
		// seat's colour still decides.
		int color = 0;
		bool any_free = false;
		for (int c = 0; c < PlayerColors::DRAWN; c++) {
			any_free = any_free || !color_used[c];
		}
		while (any_free) {
			color = Random_Pick(0, PlayerColors::DRAWN - 1);
			if (color_used[color] == false) {
				break;
			}
		}
		if (!any_free) {
			color = std::max(PlayerColors::First_Free_Undrawn(color_used), 0);
		}

		/*
		 * A seated color is taken as written, repeats included: a cooperative team shares one.
		 */
		if (seat != NULL && seat->Player.Color != -1) {
			color = seat->Player.Color;
		}
		color_used[color] = true;

		/*
		**	Set up the house
		*/
		HouseClass * housep = new HouseClass(HouseTypes[pref_house]);

		housep->Control.TechLevel = BuildLevel;
		housep->IsHuman = false;

		housep->Init_Data(color, pref_house, Session.Options.Credits);
		housep->Scheme = Session.Color_Index_To_Scheme(color);
		housep->Initialize_Radar_Color();
		housep->IniName = (seat != NULL && seat->Name[0] != '\0') ? seat->Name : Fetch_String(TXT_COMPUTER);

		if (Session.Type != GAME_NORMAL) {
			housep->IQ = Rule->MaxIQ;
		}

		housep->Personality = AIPersonality::Resolve(seat != NULL ? seat->Player.Personality : (int)AIP_DEFAULT, Session.Options.AIStyle);
		housep->AISeat = AIFix::Initial_Seat(seat != NULL ? Spawner_AI_Seat(seat) : AISeat::FORCE_NONE);

		DiffType difficulty = Scen->CDifficulty;
		if (Session.Players.Count() > 1 && Rule->IsCompEasyBonus && difficulty > DIFF_EASY) {
			difficulty = (DiffType)(difficulty - 1);
		}
		bool const seated_level = seat != NULL && seat->Player.Handicap >= 0;
		if (seated_level) {
			difficulty = (DiffType)seat->Player.Handicap;
		}
		housep->Assign_Handicap(difficulty);
		DiffType const level = seated_level ? Computer_Level(seat->Player.Handicap) : Scen->Difficulty;
		DebugString("[AI] Computer house %d \"%s\": level %s (%s), handicap %d, rules table [%s]\n",
			(int)housep->HeapID, (char const *)housep->IniName, Computer_Level_Name(level),
			seated_level ? "seat" : "session", (int)difficulty, Handicap_Table_Name(difficulty));

		if (seat != NULL) {
			housep->SpawnWaypoint = seat->Player.SpawnChoice;
			seat->Player.ID = housep->HeapID;
		}
	}

	// Horde Defence adds the horde's house; in co-op it allies every seat, whatever the lobby's teams.
	bool const horde = Horde::Setup_Houses();

	// A seat's mask names other seats, not the houses they became. An observer takes no side.
	int seated = Session.Players.Count() + Session.Computers.Count();
	int const mode_teams = Session.Type != GAME_NORMAL && Horde::Setup_Versus(Session.Options.GameMode, Session.Options.HordeSetup) ? MODETEAMS_FREE : GameModes::Active().Teams;
	for (int seatnum = 0; seatnum < seated && mode_teams != MODETEAMS_NONE && !horde; seatnum++) {
		NodeNameType * node = Seated_Node(seatnum);
		if (node == NULL || node->Player.AlliesMask == 0 || node->Player.IsObserver) {
			continue;
		}

		for (int target = 0; target < seated; target++) {
			if (target == seatnum || (node->Player.AlliesMask & (1u << target)) == 0) {
				continue;
			}

			NodeNameType * other = Seated_Node(target);
			if (other != NULL && !other->Player.IsObserver) {
				Houses[node->Player.ID]->Make_Ally(Houses[other->Player.ID]);
			}
		}
	}

	// A tour battle uses the campaign colours: GDI gold and Nod red. A second house on a side
	// takes the lighter shade of its side's colour so allied units can be told apart.
	if (Session.IsWDT) {
		int on_side[2] = {0, 0};
		for (int n = 0; n < Session.Players.Count() + Session.Computers.Count(); n++) {
			NodeNameType * node = (n < Session.Players.Count()) ? Session.Players[n] : Session.Computers[n - Session.Players.Count()];
			if (node->Player.IsObserver || node->Player.ID < 0 || node->Player.ID >= Houses.Count()) {
				continue;
			}

			int const side = (node->Player.House == HOUSE_BAD || (int)node->Player.House == 5) ? 1 : 0;
			char const * name = (side == 1) ? (on_side[side] == 0 ? "DarkRed" : "Red") : (on_side[side] == 0 ? "Gold" : "LightGold");
			on_side[side]++;

			int const scheme = Fetch_Scheme_Index_By_Name(name, NUM_INTENSITY_LEVELS);
			if (scheme >= 0) {
				Houses[node->Player.ID]->Scheme = scheme;
				Houses[node->Player.ID]->Initialize_Radar_Color();
			}
		}
	}

	// A ruleset may declare no Neutral or Special country; the house is then left out.
	HousesType const neutral_type = HouseTypeClass::From_Name("Neutral");
	if (neutral_type != HOUSE_NONE) {
		HouseClass * neutral_house = new HouseClass(HouseTypes[neutral_type]);
		neutral_house->Scheme = Passive_House_Scheme(neutral_house->Class->Scheme);
		neutral_house->Initialize_Radar_Color();
	}

	HousesType const special_type = HouseTypeClass::From_Name("Special");
	if (special_type != HOUSE_NONE) {
		HouseClass * special_house = new HouseClass(HouseTypes[special_type]);
		special_house->Scheme = Passive_House_Scheme(special_house->Class->Scheme);
		special_house->Initialize_Radar_Color();
	}
}


/// <summary>
/// Makes up a shortfall of starting locations with open ground, since a map need not declare
/// a start position for everybody playing.
/// </summary>
/// <param name="waypts">The list of starting locations to append to.</param>
/// <param name="usable">How many of the locations may actually be started from; raised as
/// spots are appended.</param>
/// <param name="wanted">How many are needed.</param>
/// <param name="taken">Starting locations already held, which new ones keep away from.</param>
static void Append_Open_Start_Positions(DynamicVectorClass<Cell> & waypts, int & usable, int wanted, DynamicVectorClass<Cell> const & taken)
{
	if (usable >= wanted) {
		return;
	}

	DebugString("Multiplayer start waypoint deficiency - looking for more start positions\n");

	if (Rule != NULL && Rule->IsRankedRandomStartPositions) {
		std::vector<StartPosPick::Point> pool;
		pool.reserve(static_cast<size_t>(waypts.Count()));
		for (int i = 0; i < waypts.Count(); ++i) {
			pool.push_back(StartPosPick::Point{waypts[i].X, waypts[i].Y});
		}
		std::vector<StartPosPick::Point> held;
		held.reserve(static_cast<size_t>(taken.Count()));
		for (int i = 0; i < taken.Count(); ++i) {
			held.push_back(StartPosPick::Point{taken[i].X, taken[i].Y});
		}

		size_t const initial_count = pool.size();
		StartPosPick::AxisRange const rx = StartPosPick::Safe_Axis_Range(Map.MapRect.X, Map.MapRect.Width, 10);
		StartPosPick::AxisRange const ry = StartPosPick::Safe_Axis_Range(Map.MapRect.Y, Map.MapRect.Height, 10);

		StartPosPick::Select_Extra_Starts(
			pool,
			usable,
			wanted,
			held,
			[&](void) -> std::optional<StartPosPick::Point> {
				Cell trycell = Cell(Random_Pick(rx.Min, rx.Max), Random_Pick(ry.Min, ry.Max));
				trycell = Map.Nearby_Location(trycell, SPEED_TRACK, -1, MZONE_NORMAL, false, Point2D(8, 8));
				if (trycell == CELL_NONE) {
					return(std::nullopt);
				}
				return(StartPosPick::Point{trycell.X, trycell.Y});
			},
			[](StartPosPick::Point const & a, StartPosPick::Point const & b) -> int {
				return(Distance(Cell(a.X, a.Y), Cell(b.X, b.Y)));
			});

		for (size_t i = initial_count; i < pool.size(); ++i) {
			Cell const added(pool[i].X, pool[i].Y);
			waypts.Add(added);
			DebugString("Random multiplayer start waypoint added at cell %d,%d\n", added.X, added.Y);
		}
		if (usable < wanted) {
			DebugString("Multiplayer start waypoint search gave up with %d of %d positions\n", usable, wanted);
		}
		return;
	}

	// Each missing start takes the best of a few random candidates, the one farthest from every
	// start already chosen, and the search gives up on a map that has no open ground.
	constexpr int CANDIDATES = 8;
	constexpr int MAX_ATTEMPTS = 400;
	int attempts = 0;
	while (usable < wanted && attempts < MAX_ATTEMPTS) {
		Cell best = CELL_NONE;
		int best_gap = -1;
		for (int pick = 0; pick < CANDIDATES && attempts < MAX_ATTEMPTS; pick++, attempts++) {
			Cell trycell = Cell(Map.MapRect.X + Random_Pick(10, Map.MapRect.Width - 10), Map.MapRect.Y + 10 + Random_Pick(0, Map.MapRect.Height - 10));

			trycell = Map.Nearby_Location(trycell, SPEED_TRACK, -1, MZONE_NORMAL, false, Point2D(8, 8));
			if (trycell == CELL_NONE) {
				continue;
			}

			int gap = 0x7FFFFFFF;
			for (int index = 0; index < taken.Count(); index++) {
				gap = std::min(gap, Distance(trycell, taken[index]));
			}
			for (int index = 0; index < waypts.Count(); index++) {
				gap = std::min(gap, Distance(trycell, waypts[index]));
			}
			if (gap > best_gap) {
				best = trycell;
				best_gap = gap;
			}
		}

		if (best != CELL_NONE) {
			waypts.Add(best);
			usable++;
			DebugString("Random multiplayer start waypoint added at cell %d,%d\n", best.X, best.Y);
		}
	}
	if (usable < wanted) {
		DebugString("Multiplayer start waypoint search gave up with %d of %d positions\n", usable, wanted);
	}
}


/// <summary>
/// Sole Survivor's way of making up a shortfall of starting locations: open ground the numbered
/// starts can walk to, each new start as far as it can be from every one already taken (see
/// extrastarts.h). It draws no random number, so every machine places them alike.
/// </summary>
static void Append_Spread_Start_Positions(DynamicVectorClass<Cell> & waypts, int & usable, int wanted, DynamicVectorClass<Cell> const & taken)
{
	if (usable >= wanted) {
		return;
	}

	// A start keeps this many cells inside the playable area and stands on a clear 3 by 3 patch.
	constexpr int EDGE = 4;
	int const size = std::min(Map.PlayRect.Width + Map.PlayRect.Height + 1, (int)MAP_CELL_W);

	// In_Playable_Radar reads the cell, so a cell off the cell array is answered first.
	auto playable = [](int x, int y) {
		return(x >= 0 && y >= 0 && x < MAP_CELL_W && y < MAP_CELL_H && Map.In_Radar(Cell(x, y)) && Map.In_Playable_Radar(Cell(x, y)));
	};

	// The movement zones are not built yet, so the pieces of walkable ground are found here.
	// Keep every candidate site inside the initial shrinking zone as well as inset from the map edge.
	ShrinkZone::Circle initial_zone = ShrinkZone::Whole_Map(Map.PlayRect.Width, Map.LocalRect.X, Map.LocalRect.Y, Map.LocalRect.Width, Map.LocalRect.Height);
	for (int y = 0; y < size; y++) {
		for (int x = 0; x < size; x++) {
			if (playable(x, y)) {
				ShrinkZone::Include_Point(initial_zone, x * CELL_LEPTON_W + CELL_LEPTON_W / 2, y * CELL_LEPTON_H + CELL_LEPTON_H / 2);
			}
		}
	}
	ExtraStarts::GridType grid;
	grid.Resize(size, size);
	std::vector<int> heights((size_t)size * size, 0);
	for (int y = 0; y < size; y++) {
		for (int x = 0; x < size; x++) {
			Cell const cell(x, y);
			if (!playable(x, y) || !Map.Is_Clear_To_Move(cell, 1, 1, SPEED_FOOT, -1, MZONE_NORMAL, -1, false, false)) {
				continue;
			}
			size_t const at = (size_t)y * size + x;
			grid.Zone[at] = 0;
			heights[at] = Map[cell].Height;
			bool const inside = playable(x - EDGE, y) && playable(x + EDGE, y) && playable(x, y - EDGE) && playable(x, y + EDGE);
			bool const in_zone = ShrinkZone::Contains(initial_zone, x * CELL_LEPTON_W + CELL_LEPTON_W / 2, y * CELL_LEPTON_H + CELL_LEPTON_H / 2);
			grid.Site[at] = inside && in_zone && Map.Is_Clear_To_Move(Cell(x - 1, y - 1), 3, 3, SPEED_FOOT, -1, MZONE_NORMAL, -1, false, false) ? 1 : 0;
		}
	}
	ExtraStarts::Join_Ground(grid, heights);

	std::vector<ExtraStarts::PointType> held;
	for (int index = 0; index < taken.Count(); index++) {
		held.push_back({taken[index].X, taken[index].Y});
	}
	for (int index = 0; index < waypts.Count(); index++) {
		held.push_back({waypts[index].X, waypts[index].Y});
	}

	int const zone = ExtraStarts::Main_Zone(grid, held);
	unsigned const seed = static_cast<unsigned>(Scen->RandomNumber(0, 0x7FFFFFFF));
	std::vector<ExtraStarts::PointType> picked = ExtraStarts::Pick(grid, held, wanted - usable, zone, seed);
	if ((int)picked.size() < wanted - usable && zone >= 0) {
		for (ExtraStarts::PointType const & point : picked) {
			held.push_back(point);
		}
		std::vector<ExtraStarts::PointType> const extra = ExtraStarts::Pick(grid, held, (wanted - usable) - (int)picked.size(), -1, seed);
		picked.insert(picked.end(), extra.begin(), extra.end());
	}
	int const first_added = waypts.Count();
	for (ExtraStarts::PointType const & point : picked) {
		waypts.Add(Cell(point.X, point.Y));
		usable++;
		DebugString("Spread start position added at cell %d,%d (zone %d)\n", point.X, point.Y, zone);
	}
	// Shuffle the newly picked spread positions using the synced RNG so seat 0 isn't always the anchor.
	int const added_count = waypts.Count() - first_added;
	for (int i = added_count - 1; i > 0; i--) {
		int const j = Scen->RandomNumber(0, i);
		if (j != i) {
			std::swap(waypts[first_added + i], waypts[first_added + j]);
		}
	}
	if (usable < wanted) {
		DebugString("Spread start positions ran out of open ground with %d of %d positions\n", usable, wanted);
	}
}


/// <summary>
/// Allies the house with whoever the section names: a spawn house, or every playing house
/// of a country. One way, as a campaign house record is.
/// </summary>
static void Read_Spawn_House_Allies(CCINIClass const & ini, char const * hname, HouseClass * housep)
{
	char buffer[128];
	if (ini.Get_String(hname, "Allies", "", buffer, sizeof(buffer)) == 0) {
		return;
	}

	for (char * name = strtok(buffer, ","); name != nullptr; name = strtok(nullptr, ",")) {
		name = strtrim(name);

		int spawn_waypoint = Spawn_House_Waypoint(name);
		if (spawn_waypoint != -1) {
			HouseClass * ally = House_At(spawn_waypoint);
			if (ally != nullptr && ally != housep) {
				housep->Make_Ally(ally);
			}
			continue;
		}

		HousesType country = HouseTypeClass::From_Name(name);
		if (country == HOUSE_NONE) {
			DebugString("[%s] Allies names %s, which is neither a country nor a spawn house\n", hname, name);
			continue;
		}
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * ally = Houses[index];
			if (ally != housep && !ally->IsObserver && ally->Class->House == country) {
				housep->Make_Ally(ally);
			}
		}
	}
}


/// <summary>
/// Reads what a scenario wrote for each held start position: the base plan the computer
/// follows when the scenario asks for it, and the alliances the house starts with.
/// </summary>
static void Read_Spawn_Houses(CCINIClass const & ini)
{
	for (int spawn_waypoint = 0; spawn_waypoint < SPAWN_HOUSE_COUNT; spawn_waypoint++) {
		char const * section = Spawn_House_Name(spawn_waypoint);
		HouseClass * housep = House_At(spawn_waypoint);
		if (housep == nullptr || !ini.Section_Present(section)) {
			continue;
		}

		if (Scen->IsMPAIBaseNodes) {
			housep->Base.Read_INI(ini, section);
			housep->Base.House = housep;
			DebugString("House %s at waypoint %d follows the [%s] base plan (%d nodes)\n", (char const *)housep->IniName, spawn_waypoint, section, housep->Base.Nodes.Count());
		}

		Read_Spawn_House_Allies(ini, section, housep);
	}
}


/// <summary>
/// Settles which numbered start position each playing house holds, from the waypoints the map
/// declares. A house that named a position keeps it while it is free; the rest draw, the first
/// at random and each after it the position furthest from those already held. A house left
/// over when the positions run out holds none until the loaded map can offer open ground.
/// </summary>
/// <param name="official">Is this one of the maps that shipped with the game?</param>
/// <remarks>Calling this again leaves every house that already holds a position alone.</remarks>
static void Assign_Start_Positions(bool official)
{
	static_assert(SPAWN_HOUSE_COUNT == MAX_START_POSITIONS, "a spawn house names a multiplayer start position");

	/*
	 * Sole Survivor ignores fixed start waypoints on all maps so all 2..16 combatants are placed
	 * via seeded free-spread across playable ground (including on waypoint-free arenas).
	 */
	if (Session.Type != GAME_NORMAL && GameModes::Active().SoleSurvivor) {
		for (int index = 0; index < Houses.Count(); index++) {
			Houses[index]->SpawnWaypoint = -1;
		}
		return;
	}

	/*
	 * Only a playing house holds a position, whatever a launch file wrote for a spectator's seat.
	 */
	int playing = 0;
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * housep = Houses[index];
		if (housep->IsObserver || housep->Class->IsMultiplayPassive || Horde::Is_Horde(housep)) {
			housep->SpawnWaypoint = -1;
		} else {
			playing++;
		}
	}

	/*
	 * A seat that named a position by number makes every declared waypoint eligible. Otherwise
	 * an official map is trusted to have placed waypoint 0 onward for as many as play, and
	 * nothing past that run is drawn from; any other map offers every waypoint it placed.
	 */
	bool choices = false;
	for (int i = 0; i < Session.Players.Count(); i++) {
		if (!Session.Players[i]->Player.IsObserver && Session.Players[i]->Player.SpawnChoice >= 0) {
			choices = true;
		}
	}
	for (int i = 0; i < Session.Computers.Count(); i++) {
		if (!Session.Computers[i]->Player.IsObserver && Session.Computers[i]->Player.SpawnChoice >= 0) {
			choices = true;
		}
	}

	int look_for = MAX_START_POSITIONS;
	if (official && !choices) {
		int placed = 0;
		while (placed < MAX_START_POSITIONS && Scen->Is_Valid_Waypoint(placed)) {
			placed++;
		}
		look_for = std::max(placed, playing);
	}

	bool open[MAX_START_POSITIONS];
	bool held[MAX_START_POSITIONS];
	HouseClass * holder[MAX_START_POSITIONS];
	for (int spot = 0; spot < MAX_START_POSITIONS; spot++) {
		open[spot] = spot < look_for && Scen->Is_Valid_Waypoint(spot);
		held[spot] = false;
		holder[spot] = NULL;
	}

	/*
	 * A house that named a position holds it before anybody draws. When two name the same one,
	 * the first keeps it and the other draws as though it had named none.
	 */
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * housep = Houses[index];
		int spot = housep->SpawnWaypoint;
		if (spot < 0) {
			continue;
		}
		if (spot < MAX_START_POSITIONS && open[spot]) {
			open[spot] = false;
			held[spot] = true;
			holder[spot] = housep;
		} else {
			housep->SpawnWaypoint = -1;
		}
	}

	// With fixed teams a house draws the open position closest to its allies and furthest
	// from its enemies, so that teammates start side by side.
	bool const by_team = Session.Type != GAME_NORMAL && GameModes::Active().Teams == MODETEAMS_FIXED;

	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * housep = Houses[index];
		if (housep->IsObserver || housep->Class->IsMultiplayPassive || housep->SpawnWaypoint >= 0 || Horde::Is_Horde(housep)) {
			continue;
		}

		bool anyone = false;
		for (int spot = 0; spot < MAX_START_POSITIONS; spot++) {
			anyone = anyone || held[spot];
		}

		int best = -1;
		if (!anyone) {
			int candidates[MAX_START_POSITIONS];
			int count = 0;
			for (int spot = 0; spot < MAX_START_POSITIONS; spot++) {
				if (open[spot]) {
					candidates[count++] = spot;
				}
			}
			if (count > 0) {
				best = candidates[Random_Pick(0, count - 1)];
			}
		} else {
			int bestvalue = 0;
			for (int spot = 0; spot < MAX_START_POSITIONS; spot++) {
				if (!open[spot]) {
					continue;
				}
				int score = 0;
				for (int other = 0; other < MAX_START_POSITIONS; other++) {
					if (held[other]) {
						int distance = Distance(Scen->Get_Waypoint_Cell(spot), Scen->Get_Waypoint_Cell(other));
						if (by_team && holder[other] != NULL && housep->Is_Ally(holder[other])) {
							score -= distance * 2;
						} else {
							score += distance;
						}
					}
				}
				if (best == -1 || score > bestvalue) {
					bestvalue = score;
					best = spot;
				}
			}
		}

		if (best == -1) {
			break;
		}

		housep->SpawnWaypoint = best;
		open[best] = false;
		held[best] = true;
		holder[best] = housep;
		DebugString("House %s starts at waypoint %d\n", (char const *)housep->IniName, best);
	}
}


/***********************************************************************************************
 * Create_Units -- Creates infantry & units, for non-base multiplayer                          *
 *                                                                                             *
 * This routine uses data tables to determine which units to create for either                 *
 * a GDI or NOD house, and how many of each.                                                   *
 *                                                                                             *
 * It also sets each house's FlagHome & FlagLocation to the Waypoint selected                  *
 * as that house's "home" cell.                                                                *
 *                                                                                             *
 * INPUT:   official -- Directs the placement logic to use the full set of waypoints rather    *
 *                      than biasing toward the first four.                                    *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      none.                                                                                  *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/09/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
// Orders a unit to drive to the site it is to claim.
static void Send_To_Site(TechnoClass * unit, Cell const & site)
{
	unit->Assign_Destination(&Map[site]);
	unit->Assign_Mission(MISSION_MOVE);
}


// Puts a neutral structure on legal ground near a cell, at least keep_clear cells from every start position.
static bool Place_Neutral_Structure(BuildingTypeClass * type, Cell const & around, DynamicVectorClass<Cell> const & homes, int keep_clear)
{
	HouseClass * neutral = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
	if (type == NULL || neutral == NULL) {
		return(false);
	}

	for (int radius = 0; radius <= 12; radius++) {
		for (int dy = -radius; dy <= radius; dy++) {
			for (int dx = -radius; dx <= radius; dx++) {
				if (std::max(abs(dx), abs(dy)) != radius) continue;
				Cell cell(around.X + dx, around.Y + dy);
				if (!Map.In_Local_Radar(cell)) continue;

				bool crowded = false;
				for (int home = 0; home < homes.Count() && !crowded; home++) {
					crowded = Distance(cell, homes[home]) < keep_clear;
				}
				if (crowded || !type->Legal_Placement(cell, NULL)) continue;

				BuildingClass * building = new BuildingClass(type, neutral);
				if (building->Unlimbo(Coord(cell, Map.Get_Height_GL(Coord(cell))))) {
					return(true);
				}
				delete building;
			}
		}
	}
	return(false);
}


/*
 * Megawealth: Tiberium Spikes (TSPIKE, defined by MEGAWLTH.INI) around each start position, on
 * the side facing the middle so they are within reach but have to be gone out for, and a
 * contested few in the middle.
 */
static void Place_Derricks(DynamicVectorClass<Cell> const & homes, int per_player)
{
	StructType id = BuildingTypeClass::From_Name("TSPIKE");
	if (id == STRUCT_NONE || homes.Count() == 0) {
		DebugString("Megawealth: no Tiberium Spike type (TSPIKE) in the rules\n");
		return;
	}
	BuildingTypeClass * type = BuildingTypes[id];

	int sum_x = 0;
	int sum_y = 0;
	for (int home = 0; home < homes.Count(); home++) {
		sum_x += homes[home].X;
		sum_y += homes[home].Y;
	}
	Cell middle(sum_x / homes.Count(), sum_y / homes.Count());
	if (homes.Count() < 2) {
		middle = Cell(Map.MapRect.X + Map.MapRect.Width / 2, Map.MapRect.Y + Map.MapRect.Height / 2);
	}

	int const sideways[] = {-5, 5, 0, -10, 10, 0};
	int const outward[] = {10, 10, 14, 14, 14, 18};
	for (int home = 0; home < homes.Count(); home++) {
		int dx = middle.X - homes[home].X;
		int dy = middle.Y - homes[home].Y;
		int length = std::max(1, Distance(middle, homes[home]));
		if (dx == 0 && dy == 0) {
			dx = 1;
			length = 1;
		}
		for (int k = 0; k < per_player && k < ARRAY_SIZE(sideways); k++) {
			int x = homes[home].X + (dx * outward[k] - dy * sideways[k]) / length;
			int y = homes[home].Y + (dy * outward[k] + dx * sideways[k]) / length;
			Place_Neutral_Structure(type, Cell(x, y), homes, 7);
		}
	}

	int contested = std::max(1, homes.Count() / 2);
	for (int k = 0; k < contested; k++) {
		Cell spot(middle.X + (k % 2 == 0 ? k * 3 : -k * 3), middle.Y + (k % 2 == 0 ? -k * 3 : k * 3));
		Place_Neutral_Structure(type, spot, homes, 12);
	}
}


/*
 * Megawealth: keeps at most cap of the neutral Tiberium Spikes. The players take turns, in start
 * order, keeping the spike nearest their start that nobody has kept yet, so each player's share
 * is as close as the map allows; the rest are removed. Reads only the map's buildings in list
 * order and the start cells, so every machine keeps the same spikes.
 */
static void Limit_Spikes(DynamicVectorClass<Cell> const & homes, int cap)
{
	StructType const id = BuildingTypeClass::From_Name("TSPIKE");
	HouseClass * neutral = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
	if (id == STRUCT_NONE || neutral == NULL || homes.Count() == 0) {
		return;
	}

	std::vector<BuildingClass *> spikes;
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass * building = Buildings[index];
		if (building != NULL && building->Class == BuildingTypes[id] && building->House == neutral && !building->IsInLimbo) {
			spikes.push_back(building);
		}
	}
	int const found = (int)spikes.size();
	if (found <= cap) {
		return;
	}

	std::vector<char> keep(spikes.size(), 0);
	int kept = 0;
	while (kept < cap) {
		for (int home = 0; home < homes.Count() && kept < cap; home++) {
			int best = -1;
			long long best_distance = 0;
			for (int index = 0; index < found; index++) {
				if (keep[index]) continue;
				Cell const at = spikes[index]->Get_Cell();
				long long const dx = at.X - homes[home].X;
				long long const dy = at.Y - homes[home].Y;
				long long const distance = dx * dx + dy * dy;
				if (best < 0 || distance < best_distance) {
					best = index;
					best_distance = distance;
				}
			}
			keep[best] = 1;
			kept++;
		}
	}
	for (int index = 0; index < found; index++) {
		if (!keep[index]) {
			delete spikes[index];
		}
	}
	DebugString("Megawealth: %d of %d Tiberium Spikes kept for %d players\n", cap, found, homes.Count());
}


/*
 * Megawealth plays without Tiberium. Every Tiberium tree becomes one Tiberium Spike at or beside
 * its cell, and so does every Tiberium field of at least MIN_FIELD_CELLS cells that no tree
 * feeds; then all Tiberium overlay and the trees are cleared. A living plant that seeds a field is
 * cleared too, but counts as a cell of that field and not as a tree. Only the loaded map is read, in
 * cell and terrain list order, so every machine converts it the same way. Returns the spikes
 * placed.
 */
int Convert_Tiberium_To_Spikes(void)
{
	constexpr int MIN_FIELD_CELLS = 8;
	constexpr int FIELD_LINK = 2;		// Cells of one type this close belong to the same field.
	constexpr int TREE_REACH = 3;		// A tree this close to a field's bounds feeds it.
	constexpr int START_CLEAR = 6;		// Cells a spike keeps from every start position.

	std::vector<TerrainClass *> trees;
	std::vector<Cell> sites;
	std::vector<Cell> plants;
	for (int index = 0; index < Terrains.Count(); index++) {
		TerrainClass * terrain = Terrains[index];
		if (terrain != NULL && terrain->Class != NULL && !terrain->IsInLimbo && terrain->Class->IsTiberiumSpawn) {
			trees.push_back(terrain);
			(terrain->Class->Is_Living() ? plants : sites).push_back(terrain->Get_Cell());
		}
	}
	size_t const tree_sites = sites.size();

	std::vector<CellClass *> tiberium;
	Map.Reset_Iterator();
	for (CellClass * cellptr = Map.Iterate(); cellptr != NULL; cellptr = Map.Iterate()) {
		if (Which_Tiberium_Type(cellptr->Overlay) != TIBERIUM_NONE) {
			tiberium.push_back(cellptr);
		}
	}

	std::vector<char> seen(Map_Cell_Count(), 0);
	std::vector<Cell> field;
	for (CellClass * first : tiberium) {
		if (seen[Map_Cell_Index(first->CellID)]) continue;
		seen[Map_Cell_Index(first->CellID)] = 1;

		TiberiumType const kind = Which_Tiberium_Type(first->Overlay);
		field.clear();
		field.push_back(first->CellID);
		for (size_t next = 0; next < field.size(); next++) {
			Cell const at = field[next];
			for (int dy = -FIELD_LINK; dy <= FIELD_LINK; dy++) {
				for (int dx = -FIELD_LINK; dx <= FIELD_LINK; dx++) {
					Cell const near_cell(at.X + dx, at.Y + dy);
					if (!Map.In_Radar(near_cell) || seen[Map_Cell_Index(near_cell)]) continue;
					if (Which_Tiberium_Type(Map[near_cell].Overlay) != kind) continue;
					seen[Map_Cell_Index(near_cell)] = 1;
					field.push_back(near_cell);
				}
			}
		}
		int const grown = (int)std::count_if(plants.begin(), plants.end(), [&](Cell const & plant) {
			return(std::any_of(field.begin(), field.end(), [&](Cell const & cell) {
				return(std::abs(cell.X - plant.X) <= 1 && std::abs(cell.Y - plant.Y) <= 1);
			}));
		});
		if ((int)field.size() + grown < MIN_FIELD_CELLS) continue;

		long long sum_x = 0;
		long long sum_y = 0;
		int min_x = field[0].X, max_x = field[0].X, min_y = field[0].Y, max_y = field[0].Y;
		for (Cell const & cell : field) {
			sum_x += cell.X;
			sum_y += cell.Y;
			min_x = std::min<int>(min_x, cell.X);
			max_x = std::max<int>(max_x, cell.X);
			min_y = std::min<int>(min_y, cell.Y);
			max_y = std::max<int>(max_y, cell.Y);
		}

		bool fed = false;
		for (size_t tree = 0; tree < tree_sites && !fed; tree++) {
			fed = sites[tree].X >= min_x - TREE_REACH && sites[tree].X <= max_x + TREE_REACH
				&& sites[tree].Y >= min_y - TREE_REACH && sites[tree].Y <= max_y + TREE_REACH;
		}
		if (fed) continue;

		// The field cell nearest its middle, compared in units of 1/size to stay in integers.
		long long const size = (long long)field.size();
		Cell best = field[0];
		long long best_score = -1;
		for (Cell const & cell : field) {
			long long const dx = cell.X * size - sum_x;
			long long const dy = cell.Y * size - sum_y;
			long long const score = dx * dx + dy * dy;
			if (best_score < 0 || score < best_score) {
				best_score = score;
				best = cell;
			}
		}
		sites.push_back(best);
	}

	for (CellClass * cellptr : tiberium) {
		cellptr->Reduce_Tiberium(cellptr->OverlayData + 1);
	}
	for (TerrainClass * tree : trees) {
		delete tree;
	}

	StructType const id = BuildingTypeClass::From_Name("TSPIKE");
	if (id == STRUCT_NONE) {
		DebugString("Megawealth: no Tiberium Spike type (TSPIKE) in the rules\n");
		return(0);
	}

	DynamicVectorClass<Cell> starts;
	for (int spot = 0; spot < MAX_START_POSITIONS; spot++) {
		if (Scen->Is_Valid_Waypoint(spot)) {
			starts.Add(Scen->Get_Waypoint_Cell(spot));
		}
	}

	int placed = 0;
	for (Cell const & site : sites) {
		if (Place_Neutral_Structure(BuildingTypes[id], site, starts, START_CLEAR)) {
			placed++;
		}
	}
	DebugString("Megawealth: %d Tiberium cells and %d trees cleared, %d of %d spikes placed\n",
		(int)tiberium.size(), (int)trees.size(), placed, (int)sites.size());
	return(placed);
}


// Under the Definitive rules every player of a side starts with the same army; the original draws one for each player.
static inline bool Shared_Side_Roster(void) { return(Rulesets::Is_Definitive()); }


/// <summary>
/// Adds the rules' rank bonuses to the ability lists of every type that can earn a rank, by its
/// class (infantry, vehicle, aircraft, building) or by its own VeteranBonuses= and EliteBonuses=.
/// Runs once all rules, the mode's overlay and the map's overrides are read, before any object is
/// made, and again after a campaign mission's late INI; a second run changes nothing. With the
/// rules' RankBonuses=no or the mode's (Horde Defence) it does nothing, so the types keep their
/// own lists. The Armory ladder follows the same switch (VeteranLogic::Granted_Cap): on, the
/// rules' RankBonusesGrantedVeterancyCap; off, GrantedVeterancyCap as read. Never run on loading a
/// save, which carries the lists and the cap it was played with.
/// </summary>
static void Fold_Rank_Bonuses(void)
{
	bool const enabled = VeteranLogic::Bonuses_On(Rule->RankBonuses, GameModes::Active().RankBonuses);
	Rule->GrantedVeterancyCap = VeteranLogic::Granted_Cap(enabled, Rule->GrantedVeterancyCap, Rule->RankBonusesGrantedVeterancyCap);
	auto fold = [enabled](TechnoTypeClass & type, RankBonusClassType rank_class) {
		VeteranLogic::Fold_Bonuses(enabled, type.IsTrainable, type.VeteranAbilities, type.EliteAbilities,
			VeteranLogic::Bonus_List(type.IsVeteranBonusesSet, type.VeteranBonuses, Rule->VeteranBonuses[rank_class]),
			VeteranLogic::Bonus_List(type.IsEliteBonusesSet, type.EliteBonuses, Rule->EliteBonuses[rank_class]));
	};
	if (!enabled) {
		return;
	}
	for (int index = 0; index < InfantryTypes.Count(); index++) {
		fold(*InfantryTypes[index], RANK_BONUS_INFANTRY);
	}
	for (int index = 0; index < UnitTypes.Count(); index++) {
		fold(*UnitTypes[index], RANK_BONUS_VEHICLE);
	}
	for (int index = 0; index < AircraftTypes.Count(); index++) {
		fold(*AircraftTypes[index], RANK_BONUS_AIRCRAFT);
	}
	for (int index = 0; index < BuildingTypes.Count(); index++) {
		fold(*BuildingTypes[index], RANK_BONUS_BUILDING);
	}
}


/// <summary>
/// Gives a starting army unit its rank (veteranlogic.h Start_Rank): elite where the map asks for
/// [SpecialFlags] InitialVeteran=yes, veteran in a mode with a veteran start (Meat Grinder), else
/// rookie. The flag is the map's own as read by Scen->Read_INI; a random map writes no such key, so
/// there it is the session's Special flag, which is off.
/// </summary>
static void Start_Army_Rank(TechnoClass * tobj)
{
	switch (VeteranLogic::Start_Rank(GameModes::Active().VeteranStart, Scen->Special.IsInitialVeteran)) {
		case VeteranLogic::RANK_ELITE:
			tobj->Veterancy.Set_Elite(true);
			break;
		case VeteranLogic::RANK_VETERAN:
			tobj->Veterancy.Set_Veteran(true);
			break;
		default:
			break;
	}
}


// The most draws for one starting army. A start with no room left, or types that cost nothing, never use up the value.
static constexpr int MAX_ARMY_DRAWS = 1000;


/// <summary>
/// Places a starting army drawn for this house alone, as the original game does: random unit
/// types (with replacement) up to two thirds of the value, then random infantry, counting only
/// what could be placed.
/// </summary>
static void Place_Drawn_Army(HouseClass * hptr, DynamicVectorClass<UnitTypeClass *> const & units, DynamicVectorClass<InfantryTypeClass *> const & infantry, int max_value, Cell const & spawn, int min_dist, int max_dist)
{
	int deployed_value = 0;

	for (int draw = 0; draw < MAX_ARMY_DRAWS && deployed_value < max_value; draw++) {

		TechnoTypeClass const * tech = NULL;

		if (deployed_value < (max_value * 2) / 3 && units.Count() > 0) {
			tech = units[Random_Pick(0, units.Count() - 1)];
		} else if (infantry.Count() > 0) {
			tech = infantry[Random_Pick(0, infantry.Count() - 1)];
		}

		if (tech == NULL) {
			DebugString("House %s has nothing left to draw\n", (char const *)hptr->Class->IniName);
			break;
		}

		/*
		 * Create units (Note: Unlimbo calls Enter_Idle_Mode(), which
		 * assigns the unit to HUNT; we must use Set_Mission() to override
		 * this state.)
		 */
		ObjectClass * obj = tech->Create_One_Of(hptr);
		TechnoClass * tobj = Dynamic_Cast<TechnoClass *>(obj);

		if (!Scan_Place_Object(obj, spawn, min_dist, max_dist)) {
			delete obj;
		} else {
			DebugString("House %s deployed object %s\n", (char const *)hptr->Class->IniName, (char const *)tech->IniName);

			deployed_value += tech->Raw_Cost();

			Start_Army_Rank(tobj);

			if (!hptr->Is_Human_Player()) {
				tobj->Set_Mission(MISSION_GUARD_AREA);
			} else {
				tobj->Set_Mission(MISSION_GUARD);
			}
		}
	}
}


static void Create_Units(bool official)
{
	// Drop bay placement resolves building types from this match's rules.
	GameModes::Reset();
	// Keep the cells within two of the start clear so the base unit can deploy in place.
	constexpr int MIN_PLACEMENT_DISTANCE = 3;
	constexpr int MAX_PLACEMENT_DISTANCE = 32;

	Cell centroid;			// centroid of this house's stuff
	int unit_count = Session.Options.UnitCount;

	if (Session.Options.Bases) {
		unit_count--;
	}

	DebugString ("Creating %d units\n", unit_count);
	int const units_before = Units.Count();
	int const infantry_before = Infantry.Count();
	DebugString ("UniqueID is %08x\n", Scen->UniqueID);

	int total_cost = 0;
	int total_objs = 0;
	for (int u = 0; u < UnitTypes.Count(); u++) {
		UnitTypeClass * utype = UnitTypes[u];
		if (utype->IsAllowedToStartInMultiplayer) {
			if (!Rule->Is_Base_Unit(utype)) {
				total_cost += utype->Raw_Cost();
				total_objs++;
			}
		}
	}

	for (int inf = 0; inf < InfantryTypes.Count(); inf++) {
		InfantryTypeClass * itype = InfantryTypes[inf];
		if (itype->IsAllowedToStartInMultiplayer) {
			total_cost += itype->Raw_Cost();
			total_objs++;
		}
	}

	int average_cost = total_objs > 0 ? total_cost / total_objs : 0;
	int max_value = unit_count * average_cost;

	Assign_Start_Positions(official);

	/*
	 * Land Rush: everybody starts together in the middle of the start positions, and each start
	 * position becomes the site its house heads for.
	 */
	GameModeType const & mode = GameModes::Active();
	bool const cluster = Session.Type != GAME_NORMAL && mode.Start == MODESTART_CLUSTER;
	Cell rally(Map.MapRect.X + Map.MapRect.Width / 2, Map.MapRect.Y + Map.MapRect.Height / 2);
	if (cluster) {
		int sum_x = 0;
		int sum_y = 0;
		int sites = 0;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * housep = Houses[index];
			if (housep->SpawnWaypoint >= 0 && !housep->IsObserver) {
				Cell site = Scen->Get_Waypoint_Cell(housep->SpawnWaypoint);
				sum_x += site.X;
				sum_y += site.Y;
				sites++;
			}
		}
		if (sites > 0) {
			rally = Cell(sum_x / sites, sum_y / sites);
		}
	}

	// A mode that changes the map does so before anyone is placed on it (Megawealth: its
	// Tiberium becomes Tiberium Spikes).
	int const map_spikes = ModeMaps::Convert_Loaded_Map();

	/*
	 * A house the numbered positions could not hold starts on open ground, which needs the loaded
	 * map and so could not be found any earlier. Such a house holds no numbered position.
	 */
	DynamicVectorClass<Cell> open_ground;
	int usable = 0;
	int wanted = 0;
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * housep = Houses[index];
		if (!housep->IsObserver && !housep->Class->IsMultiplayPassive && housep->SpawnWaypoint < 0 && !Horde::Is_Horde(housep)) {
			wanted++;
		}
	}
	DynamicVectorClass<Cell> numbered_starts;
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * housep = Houses[index];
		if (!housep->IsObserver && !housep->Class->IsMultiplayPassive && housep->SpawnWaypoint >= 0 && !Horde::Is_Horde(housep)) {
			numbered_starts.Add(Scen->Get_Waypoint_Cell(housep->SpawnWaypoint));
		}
	}
	if (Session.Type != GAME_NORMAL && mode.SoleSurvivor) {
		Append_Spread_Start_Positions(open_ground, usable, wanted, numbered_starts);
	} else {
		Append_Open_Start_Positions(open_ground, usable, wanted, numbered_starts);
	}
	int next_open = 0;

	DynamicVectorClass<Cell> homes;

	constexpr int MAX_ROSTERS = 32;
	DynamicVectorClass<TechnoTypeClass const *> rosters[MAX_ROSTERS];
	bool roster_built[MAX_ROSTERS] = {};

	/*
	**	Loop through all houses.  Computer-controlled houses, with Session.Options.Bases
	**	ON, are treated as though bases are OFF (since we have no base-building
	**	AI logic.)
	*/
	for (HousesType house = HOUSE_FIRST; house < Houses.Count(); house++) {

		/*
		**	Get a pointer to this house; if there is none, go to the next house
		*/
		HouseClass * hptr = Houses[house];

		// The horde has no start position, base or army; it walks in later (horde.h).
		if (hptr->Class->IsMultiplayPassive || hptr->IsObserver || Horde::Is_Horde(hptr)) continue;

		DebugString("Generating units for house %d (%s)\n", (int)house, (char const *)hptr->Class->IniName);

		DynamicVectorClass<UnitTypeClass*> units;
		DynamicVectorClass<InfantryTypeClass*> infantry;
		unsigned int mask = 1 << hptr->Class->HeapID;

		for (int unit = 0; unit < UnitTypes.Count(); unit++) {
			UnitTypeClass * utype = UnitTypes[unit];
			if (utype->IsAllowedToStartInMultiplayer && !Horde::Is_Barred(utype) && utype->Is_Allowed_For_House(hptr->ActLike)) {
				if (utype->Level <= hptr->Control.TechLevel && (utype->Ownable & mask)) {
					if (!Rule->Is_Base_Unit(utype)) {
						units.Add(utype);
					}
				}
			}
		}

		for (int inf = 0; inf < InfantryTypes.Count(); inf++) {
			InfantryTypeClass * itype = InfantryTypes[inf];
			if (itype->IsAllowedToStartInMultiplayer && itype->Is_Allowed_For_House(hptr->ActLike)) {
				if (itype->Level <= hptr->Control.TechLevel && (itype->Ownable & mask)) {
					infantry.Add(itype);
				}
			}
		}


		if (hptr->SpawnWaypoint >= 0) {
			centroid = Scen->Get_Waypoint_Cell(hptr->SpawnWaypoint);
		} else if (next_open < open_ground.Count()) {
			centroid = open_ground[next_open++];
		} else {
			centroid = Cell(Map.MapRect.X + Map.MapRect.Width / 2, Map.MapRect.Y + Map.MapRect.Height / 2);
		}
		homes.Add(centroid);

		/*
		**	Assign the center of this house to the waypoint location.
		*/
		hptr->Center = Coord(Cell(centroid));

		// Where this house's starting forces appear: its start position, or the rally in Land Rush.
		Cell const spawn = cluster ? rally : centroid;

		/*
		**	If Bases are ON, human & computer houses are treated differently
		*/
		if (Session.Options.Bases) {

			/*
			**	- For a human-controlled house:
			**	- Set 'scaleval' to 1
			**	- Create an MCV
			**	- Attach a flag to it for capture-the-flag mode
			*/
//			scaleval = 1;
			// Each side starts with its own base unit (GDI: MCV, Nod: NMCV; see BaseUnit=).
			UnitTypeClass const * base_type = Rule->Base_Unit_For(hptr->Class->HeapID);
			TechnoClass * obj = base_type != NULL ? new UnitClass(base_type, hptr) : NULL;
			if (obj != NULL && !obj->Unlimbo(Coord(spawn))) {
				if (!Scan_Place_Object(obj, spawn)) {
					delete obj;
					obj = NULL;
				}
			}
			if (obj != NULL) {
				hptr->FlagHome = CELL_NONE;
				hptr->FlagLocation = NULL;
				if (Scen->Special.IsCaptureTheFlag) {
					hptr->Flag_Attach((UnitClass *)obj, true);
				}
				if (cluster && !hptr->Is_Human_Player()) {
					Send_To_Site(obj, centroid);
				}
			}

			/*
			 * Unholy Alliance: the other side's base unit as well. It deploys into a construction
			 * yard that builds from the other side's tech tree.
			 */
			if (mode.DualFaction) {
				HousesType other = hptr->ActLike == HOUSE_BAD ? HOUSE_GOOD : HOUSE_BAD;
				UnitTypeClass const * second_type = Rule->Base_Unit_For(other);
				if (second_type != NULL) {
					UnitClass * second = new UnitClass(second_type, hptr);
					second->ActLike = other;
					if (Scan_Place_Object(second, spawn, 2, MAX_PLACEMENT_DISTANCE)) {
						if (cluster && !hptr->Is_Human_Player()) {
							Send_To_Site(second, centroid);
						}
					} else {
						delete second;
					}
				}
			}
		} else {

			/*
			**	If bases are OFF, set 'scaleval' to 1 & create a Mobile HQ for
			**	capture-the-flag mode.
			*/
//			scaleval = 1;
#ifdef TOFIX
			if (Special.IsCaptureTheFlag) {
				obj = new UnitClass(UNIT_TRUCK, house);
				obj->Unlimbo(Coord(centroid).As_Coord());
				hptr->FlagHome = 0;					// turn house's flag off
				hptr->FlagLocation = 0;
			}
#endif
		}

		// Sole Survivor: one unit from the mode's roster instead of a starting army.
		if (Session.Type != GAME_NORMAL && mode.SoleSurvivor) {
			GameModes::Spawn_Survivor(hptr, spawn);
			continue;
		}

		// Disc Arena: no starting army; the first dropship brings the house's disc throwers.
		if (Session.Type != GAME_NORMAL && mode.DiscArena) {
			continue;
		}

		// Orbital Drop: a dropship bay instead of a starting army; the first wave brings the army.
		// A house that gets no bay takes the starting army, or it would be defeated on the first frame.
		if (Session.Type != GAME_NORMAL && mode.DropshipMode) {
			if (GameModes::Place_Drop_Bay(hptr, spawn)) {
				continue;
			}
			DebugString("Orbital Drop: %s starts with the standard army instead of a bay\n", (char const *)hptr->IniName);
		}

		if (!Shared_Side_Roster() && !(Session.Type != GAME_NORMAL && mode.DropshipMode)) {
			Place_Drawn_Army(hptr, units, infantry, max_value, spawn, MIN_PLACEMENT_DISTANCE, MAX_PLACEMENT_DISTANCE);
		} else {
			/*
			**	Starting armies are not a lottery: the roster is drawn once per side, from a shuffled bag
			**	so no type repeats until every type has appeared, and each player of that side then
			**	starts with exactly that roster.
			*/
			int side = hptr->Class->HeapID;
			DynamicVectorClass<TechnoTypeClass const *> local_roster;
			DynamicVectorClass<TechnoTypeClass const *> & roster = (side >= 0 && side < MAX_ROSTERS) ? rosters[side] : local_roster;
			if (side < 0 || side >= MAX_ROSTERS || !roster_built[side]) {
				DynamicVectorClass<TechnoTypeClass const *> unit_bag;
				DynamicVectorClass<TechnoTypeClass const *> inf_bag;
				int drawn_value = 0;

				// Only a bayless house reaches here in Orbital Drop, and it needs an army even when the lobby asked for no starting units.
				constexpr int BAYLESS_UNITS = 5;
				bool const bayless = Session.Type != GAME_NORMAL && mode.DropshipMode;
				int const roster_value = bayless ? std::max(max_value, BAYLESS_UNITS * average_cost) : max_value;
				for (int draw = 0; draw < MAX_ARMY_DRAWS && drawn_value < roster_value; draw++) {
					TechnoTypeClass const * pick = NULL;
					if (drawn_value < (roster_value * 2) / 3 && units.Count() > 0) {
						if (unit_bag.Count() == 0) {
							for (int k = 0; k < units.Count(); k++) unit_bag.Add(units[k]);
						}
						int at = Random_Pick(0, unit_bag.Count() - 1);
						pick = unit_bag[at];
						unit_bag.Delete_Index(at);
					} else if (infantry.Count() > 0) {
						if (inf_bag.Count() == 0) {
							for (int k = 0; k < infantry.Count(); k++) inf_bag.Add(infantry[k]);
						}
						int at = Random_Pick(0, inf_bag.Count() - 1);
						pick = inf_bag[at];
						inf_bag.Delete_Index(at);
					}
					if (pick == NULL) {
						DebugString("House %s has nothing left to draw\n", (char const *)hptr->Class->IniName);
						break;
					}
					roster.Add(pick);
					drawn_value += pick->Raw_Cost();
				}
				if (side >= 0 && side < MAX_ROSTERS) roster_built[side] = true;
			}

			/*
			**	Place the roster; Unlimbo calls Enter_Idle_Mode(), which assigns HUNT, so the mission is
			**	overridden with Set_Mission().
			*/
			for (int r = 0; r < roster.Count(); r++) {
				TechnoTypeClass const * tech = roster[r];
				{
					ObjectClass * obj = tech->Create_One_Of(hptr);
					TechnoClass * tobj = Dynamic_Cast<TechnoClass *>(obj);

					if (!Scan_Place_Object(obj, spawn, MIN_PLACEMENT_DISTANCE, MAX_PLACEMENT_DISTANCE)) {
						delete obj;
					} else {
						DebugString("House %s deployed object %s\n", (char const *)hptr->Class->IniName, (char const *)tech->IniName);

						Start_Army_Rank(tobj);

						if (!hptr->Is_Human_Player()) {
							tobj->Set_Mission(MISSION_GUARD_AREA);
						} else {
							tobj->Set_Mission(MISSION_GUARD);
						}
					}
				}
			}
		}

		// Unholy Alliance: a squad of the Forgotten joins every player.
		if (mode.Forgotten) {
			static char const * const _forgotten[] = {"MUTANT", "MUTANT", "MWMN", "MUTANT3"};
			for (char const * name : _forgotten) {
				InfantryType id = InfantryTypeClass::From_Name(RuleGate::Mutant_Soldier_Variants() ? "MUTANT" : name);
				if (id == INFANTRY_NONE) continue;
				ObjectClass * obj = InfantryTypes[id]->Create_One_Of(hptr);
				if (obj == NULL) continue;
				((InfantryClass *)obj)->Take_Soldier_Variant();
				if (!Scan_Place_Object(obj, spawn, MIN_PLACEMENT_DISTANCE, MAX_PLACEMENT_DISTANCE)) {
					delete obj;
					continue;
				}
				((TechnoClass *)obj)->Set_Mission(hptr->Is_Human_Player() ? MISSION_GUARD : MISSION_GUARD_AREA);
			}
		}
	}

	// Megawealth adds its own spikes only when the map's Tiberium gave too few to go round.
	// Orbital Drop puts them where each bay's soldiers can walk to them.
	if (Session.Type != GAME_NORMAL && mode.DropshipMode) {
		GameModes::Place_Drop_Spikes(mode.DerricksPerPlayer);
	} else if (Session.Type != GAME_NORMAL && mode.DerrickEconomy) {
		if (map_spikes < homes.Count()) {
			Place_Derricks(homes, mode.DerricksPerPlayer);
		}
		if (mode.SpikesPerPlayer > 0) {
			Limit_Spikes(homes, mode.SpikesPerPlayer * homes.Count());
		}
	}

	GameModes::Start_Drop_Match();
	GameModes::Start_Arena_Match();
	GameModes::Start_Timed_Match();
	Horde::Start_Match();
	MusicalChairs::Start_Match();
	Tacitus::Start_Match();

	/*
	 * An observer starts looking at somebody's start position, or at the middle of the map when
	 * nobody plays, and never holds a position of its own.
	 */
	for (HousesType house = HOUSE_FIRST; house < Houses.Count(); house++) {
		HouseClass * hptr = Houses[house];
		if (hptr == NULL || !hptr->IsObserver) continue;

		centroid = Cell(Map.MapRect.X + Map.MapRect.Width / 2, Map.MapRect.Y + Map.MapRect.Height / 2);
		if (homes.Count() > 0) {
			centroid = homes[Random_Pick(0, homes.Count() - 1)];
		}

		hptr->Center = Coord(centroid);
	}
	// Last, so the armies and their places are those of a start without a delivery.
	StartDelivery::Begin(units_before, infantry_before);
	DebugString("Finished unit generation. Random number is %d\n", Random_Pick(0, 65535));

}


/***********************************************************************************************
 * Scan_Place_Object -- places an object >near< the given cell                                 *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      obj      ptr to object to Unlimbo                                                      *
 *      cell      center of search area                                                        *
 *      min_dist  nearest ring of cells around the center to try                               *
 *      max_dist  farthest ring of cells around the center to try                              *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      true = object was placed; false = it wasn't                                            *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/09/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
int Scan_Place_Object(ObjectClass * obj, Cell const & cell, int min_dist, int max_dist)
{
	int dist;               // for object placement
	FacingType rot;         // for object placement
	FacingType fcounter;    // for object placement
	int tryval;
	Cell newcell;
	TechnoClass * techno;
	int skipit;

	/*
	**	First try to unlimbo the object in the given cell.
	*/
	if (Map.In_Radar(cell)) {
		techno = Map[cell].Cell_Techno();
		if (!techno || (techno->RTTI == RTTI_INFANTRY &&
			obj->RTTI == RTTI_INFANTRY)) {
			if (obj->Unlimbo(Coord(cell, Map.Get_Height_GL(Coord(cell))))) {
				return(true);
			}
		}
	}

	/*
	**	Loop through distances from the given center cell; skip the center cell.
	**	For each distance, try placing the object along each rotational direction;
	**	if none are available, try each direction with a random scatter value.
	**	If that fails, go to the next distance.
	**	This ensures that the closest coordinates are filled first.
	*/
	for (dist = min_dist; dist <= max_dist; dist++) {

		/*
		**	Pick a random starting direction
		*/
		rot = Random_Pick(FACING_N, FACING_NW);

		/*
		**	Try all directions twice
		*/
		for (tryval = 0; tryval < 2; tryval++) {

			/*
			**	Loop through all directions, at this distance.
			*/
			for (fcounter = FACING_N; fcounter <= FACING_NW; fcounter++) {

				skipit = false;

				/*
				**	Pick a coordinate along this directional axis
				*/
				newcell = Clip_Move(cell, rot, dist);

				/*
				**	If this is our second try at this distance, add a random scatter
				**	to the desired cell, so our units aren't all aligned along spokes.
				*/
				if (tryval > 0) {
					newcell = Clip_Scatter(newcell, 1);
				}

				/*
				**	If, by randomly scattering, we've chosen the exact center, skip
				**	it & try another direction.
				*/
				if (newcell == cell) {
					skipit = true;
				}

				if (Map.In_Radar(newcell) && !skipit) {
					/*
					**	Only attempt to Unlimbo the object if:
					**	- there is no techno in the cell
					**	- the techno in the cell & the object are both infantry
					*/
					techno = Map[newcell].Cell_Techno();
					if (techno == NULL || (techno->RTTI == RTTI_INFANTRY &&
						obj->RTTI == RTTI_INFANTRY)) {
						if (obj->Unlimbo(Coord(newcell, Map.Get_Height_GL(Coord(newcell))))) {
							return(true);
						}
					}
				}

				rot++;
				if (rot > FACING_NW) {
					rot = FACING_N;
				}
			}
		}
	}

	return(false);
}


/***********************************************************************************************
 * Clip_Scatter -- randomly scatters from given cell; won't fall off map                       *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      cell      cell to scatter from                                                         *
 *      maxdist   max distance to scatter                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      new cell number                                                                        *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/30/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
static Cell const Clip_Scatter(Cell const & cell, int maxdist)
{
	int x, y;
	int xdist;
	int ydist;
	int xmin, xmax;
	int ymin, ymax;

	/*
	**	Get X & Y coords of given starting cell
	*/
	x = cell.X;
	y = cell.Y;

	/*
	**	Compute our x & y limits
	*/
	xmin = Map.MapRect.X;
	xmax = xmin + Map.MapRect.Width - 1;
	ymin = Map.MapRect.Y;
	ymax = ymin + Map.MapRect.Height - 1;

	/*
	**	Adjust the x-coordinate
	*/
	xdist = Random_Pick(0, maxdist);
	if (Percent_Chance(50)) {
		x += xdist;
		if (x > xmax) {
			x = xmax;
		}
	} else {
		x -= xdist;
		if (x < xmin) {
			x = xmin;
		}
	}

	/*
	**	Adjust the y-coordinate
	*/
	ydist = Random_Pick(0, maxdist);
	if (Percent_Chance(50)) {
		y += ydist;
		if (y > ymax) {
			y = ymax;
		}
	} else {
		y -= ydist;
		if (y < ymin) {
			y = ymin;
		}
	}

	return(Cell(x, y));
}


/***********************************************************************************************
 * Clip_Move -- moves in given direction from given cell; clips to map                         *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      cell      cell to start from                                                           *
 *      facing   direction to move                                                             *
 *      dist      distance to move                                                             *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      new cell number                                                                        *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/30/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
static Cell const Clip_Move(Cell const & cell, FacingType facing, int dist)
{
	int x, y;
	int xmin, xmax;
	int ymin, ymax;

	/*
	**	Get X & Y coords of given starting cell
	*/
	x = cell.X;
	y = cell.Y;

	/*
	**	Compute our x & y limits
	*/
	xmin = Map.MapRect.X;
	xmax = xmin + Map.MapRect.Width - 1;
	ymin = Map.MapRect.Y;
	ymax = ymin + Map.MapRect.Height - 1;

	/*
	**	Adjust the x-coordinate
	*/
	switch (facing) {
		case FACING_N:
			y -= dist;
			break;

		case FACING_NE:
			x += dist;
			y -= dist;
			break;

		case FACING_E:
			x += dist;
			break;

		case FACING_SE:
			x += dist;
			y += dist;
			break;

		case FACING_S:
			y += dist;
			break;

		case FACING_SW:
			x -= dist;
			y += dist;
			break;

		case FACING_W:
			x -= dist;
			break;

		case FACING_NW:
			x -= dist;
			y -= dist;
			break;
	}

	/*
	**	Clip to the map
	*/
	if (x > xmax) {
		x = xmax;
	}
	if (x < xmin) {
		x = xmin;
	}

	if (y > ymax) {
		y = ymax;
	}
	if (y < ymin) {
		y = ymin;
	}

	return(Cell(x, y));
}


/// <summary>
/// Writes the scenario object to the save game stream.
/// The elapsed mission clock is halted across the write so that the time recorded is the
/// one the player will be given back when the game is resumed.
/// </summary>
void ScenarioClass::Save(IStream * stream) const
{
	DebugString("Scenario Save: ElapsedTimer = %d\n", (int)ElapsedTimer);
	ElapsedTimer.Stop();

	SaveStreamClass savestream(stream, SaveStreamClass::MODE_SAVE);

	/*
	 * One member list serves both directions, so it cannot be declared const even though
	 * writing changes nothing.
	 */
	const_cast<ScenarioClass *>(this)->Serialize(savestream);

	ElapsedTimer.Start();
}


/// <summary>
/// Reads the scenario object back from the save game stream.
/// The elapsed mission clock is halted across the read for the same reason it is halted
/// across the write, so that it does not advance over the value coming back in.
/// </summary>
bool ScenarioClass::Load(IStream * stream)
{
	_LifeformsOverride = -1;
	ElapsedTimer.Stop();

	SaveStreamClass savestream(stream, SaveStreamClass::MODE_LOAD);
	savestream.Set_Context("ScenarioClass");
	Serialize(savestream);

	ElapsedTimer.Start();
	DebugString("Scenario Load: ElapsedTimer = %d\n", (int)ElapsedTimer);
	return(!savestream.Was_Error());
}


/// <summary>
/// Lists the members the scenario holds.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void ScenarioClass::Serialize(SaveStreamClass & stream)
{
	stream.Serialize(Special);
	stream.Serialize(NextScenarioName);
	stream.Serialize(AltNextScenarioName);
	stream.Serialize(Home);
	stream.Serialize(AltHome);
	stream.Serialize(UniqueID);
	stream.Serialize(RandomNumber);
	stream.Serialize(Difficulty);
	stream.Serialize(CDifficulty);
	stream.Serialize(ElapsedTimer);
	// The first waypoints keep their old place in the save; the rest follow at the end, only those placed.
	for (int index = 0; index < WaypointName::LEGACY_COUNT; index++) {
		stream.Serialize(Waypoint[index]);
	}
	stream.Serialize(MissionTimer);
	stream.Serialize(ShroudTimer);
	stream.Serialize(FogTimer);
	stream.Serialize(IceGrowthTimer);
	stream.Serialize(VeinGrowthTimer);
	stream.Serialize(AmbientChangeTimer);
	stream.Serialize(Scenario);
	stream.Serialize(Theater);
	stream.Serialize(ScenarioName);
	stream.Serialize(Description);
	stream.Serialize(IntroMovie);
	stream.Serialize(BriefMovie);
	stream.Serialize(WinMovie);
	stream.Serialize(LoseMovie);
	stream.Serialize(ActionMovie);
	stream.Serialize(PostScoreMovie);
	stream.Serialize(PreMapSelectMovie);
	stream.Serialize(BriefingText);
	stream.Serialize(TransitTheme);
	stream.Serialize(PlayerHouse);
	stream.Serialize(CarryOverPercent);
	stream.Serialize(CarryOverCap);
	stream.Serialize(Percent);
	for (int i = 0; i < ScenVarStore::LEGACY_FLAG_COUNT; i++) {
		stream.Serialize(GlobalFlags[i]);
	}
	for (int i = 0; i < ScenVarStore::LEGACY_FLAG_COUNT; i++) {
		stream.Serialize(LocalFlags[i]);
	}
	stream.Serialize(Views);
	stream.Serialize(BridgeCount);
	stream.Serialize(IsFreeRadar);
	stream.Serialize(IsTrainCargo);
	stream.Serialize(IsTibGrowth);
	stream.Serialize(IsVeinGrowth);
	stream.Serialize(IsIceGrowth);
	stream.Serialize(IsBridgeChanged);
	stream.Serialize(IsGlobalChanged);
	stream.Serialize(IsAmbientLightChanged);
	stream.Serialize(IsEndOfGame);
	stream.Serialize(IsInheritTimer);
	stream.Serialize(IsSkipScore);
	stream.Serialize(IsOneTimeOnly);
	stream.Serialize(IsNoMapSel);
	stream.Serialize(IsTruckCrate);
	stream.Serialize(IsMoneyTiberium);
	stream.Serialize(IsTiberiumDeathToVisceroid);
	stream.Serialize(IsIgnoreGlobalAITriggers);
	stream.Serialize(IsGDI);
	stream.Serialize(IsMultiplayerOnly);
	stream.Serialize(IsRandom);
	stream.Serialize(IsCrateBeenPickedUp);
	stream.Serialize(FadeTimer);
	stream.Serialize(Campaign);
	stream.Serialize(StartingDropships);
	stream.Serialize(AllowableUnits);
	stream.Serialize(AllowableUnitMaximums);
	stream.Serialize(AllowableUnitCounts);
	stream.Serialize(AmbientLight);
	stream.Serialize(CurrentAmbientLight);
	stream.Serialize(DesiredAmbientLight);
	stream.Serialize(RedTint);
	stream.Serialize(GreenTint);
	stream.Serialize(BlueTint);
	stream.Serialize(GroundLight);
	stream.Serialize(LevelLight);
	stream.Serialize(IonAmbientLight);
	stream.Serialize(IonRedTint);
	stream.Serialize(IonGreenTint);
	stream.Serialize(IonBlueTint);
	stream.Serialize(IonGroundLight);
	stream.Serialize(IonLevelLight);
	stream.Serialize(IsReadingScenario);
	stream.Serialize(InitTime);
	stream.Serialize(RequiredAddOn);
	stream.Serialize(SpeechSide);
	stream.Serialize(Stage);
	stream.Serialize(IsInputLocked);
	if (stream.Version() >= 0x000200) {
		stream.Serialize(IsMPAIBaseNodes);
	}

	if (stream.Is_Loading()) {
		std::fill(std::begin(Waypoint) + WaypointName::LEGACY_COUNT, std::end(Waypoint), CELL_NONE);
	}
	if (stream.Version() >= SaveStamps::Issue_Keys) {
		std::vector<int> numbers;
		for (int index = WaypointName::LEGACY_COUNT; index < WAYPT_COUNT; index++) {
			if (Waypoint[index] != CELL_NONE) {
				numbers.push_back(index);
			}
		}
		stream.Serialize(numbers);
		for (int number : numbers) {
			Cell cell = (number >= 0 && number < WAYPT_COUNT) ? Waypoint[number] : CELL_NONE;
			stream.Serialize(cell);
			if (number >= 0 && number < WAYPT_COUNT) {
				Waypoint[number] = cell;
			}
		}
	}
	if (stream.Version() >= SaveStamps::Combat_Options) {
		stream.Serialize(IsIceDestruction);
	} else if (stream.Is_Loading()) {
		IsIceDestruction = true;
	}
	if (stream.Version() >= SaveStamps::Extended_Vars_Prereqs_And_Bridges) {
		for (int i = ScenVarStore::LEGACY_FLAG_COUNT; i < ARRAY_SIZE(GlobalFlags); i++) {
			stream.Serialize(GlobalFlags[i]);
		}
		for (int i = ScenVarStore::LEGACY_FLAG_COUNT; i < ARRAY_SIZE(LocalFlags); i++) {
			stream.Serialize(LocalFlags[i]);
		}
	} else if (stream.Is_Loading()) {
		for (int i = ScenVarStore::LEGACY_FLAG_COUNT; i < ARRAY_SIZE(GlobalFlags); i++) {
			GlobalFlags[i].VariableName[0] = '\0';
			GlobalFlags[i].Value = false;
			GlobalFlags[i].Number = 0;
		}
		for (int i = ScenVarStore::LEGACY_FLAG_COUNT; i < ARRAY_SIZE(LocalFlags); i++) {
			LocalFlags[i].VariableName[0] = '\0';
			LocalFlags[i].Value = false;
			LocalFlags[i].Number = 0;
		}
	}
	if (stream.Version() >= SaveStamps::IronCurtain_Side_Ambient_And_RunId) {
		stream.Serialize(SidebarSide);
		stream.Serialize(RunId.High);
		stream.Serialize(RunId.Low);
	} else if (stream.Is_Loading()) {
		SidebarSide = SIDE_NONE;
		RunId = RunIdentity::Id{};
	}
}


/// <summary>
/// Does the computer build as it does in a campaign: from the scenario's base plan, at the
/// plan's cells, with no skirmish power or money interventions?
/// </summary>
bool ScenarioClass::Is_Campaign_Base_AI(void) const
{
	return(Session.Type == GAME_NORMAL || IsMPAIBaseNodes);
}


/***********************************************************************************************
 * ScenarioClass::Set_Global_To -- Set scenario global to value specified.                     *
 *                                                                                             *
 *    This routine will set the global flag to the falue (true/false) specified. It will       *
 *    also scan for and spring any triggers that are dependant upon that global.               *
 *                                                                                             *
 * INPUT:   global   -- The global flag to change.                                             *
 *                                                                                             *
 *          value    -- The value to change the global flag to.                                *
 *                                                                                             *
 * OUTPUT:  Returns with the previous value of the flag.                                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/26/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
bool ScenarioClass::Set_Global_To(int global, bool value)
{
	if ((unsigned)global < ARRAY_SIZE(GlobalFlags)) {
		bool const previous = GlobalFlags[global].Value;
		Set_Global_Number(global, value ? 1 : 0);
		return(previous);
	}
	return(false);
}


/// <summary>
/// Sets a global scenario variable by name.
/// This routine is used by trigger and script code that refers to a global by the
/// designer's name rather than by its number.
/// </summary>
/// <returns>bool; What was the previous state of the global? Returns true if there is
/// no global by that name.</returns>
bool ScenarioClass::Set_Global_To(char const * variable_name, bool value)
{
	int index = Global_From_Name(variable_name);
	if (index != -1) {
		return(Set_Global_To(index, value));
	}
	return(true);
}


/// <summary>
/// Fetches the current state of a global scenario variable.
/// </summary>
/// <param name="value">Reference to be filled in with the state of the global.</param>
/// <returns>bool; Was the global index a legal one?</returns>
bool ScenarioClass::Fetch_Global_Value(int global, bool & value)
{
	if (global >= 0 && global < ARRAY_SIZE(GlobalFlags)) {
		value = GlobalFlags[global].Value;
		return(true);
	}
	return(false);
}


/// <summary>
/// Fetches the number held by a global scenario variable.
/// </summary>
/// <returns>bool; Was the global index a legal one?</returns>
bool ScenarioClass::Fetch_Global_Number(int global, int & number)
{
	if (global >= 0 && global < ARRAY_SIZE(GlobalFlags)) {
		number = GlobalFlags[global].Number;
		return(true);
	}
	return(false);
}


/// <summary>
/// Stores a number in a global scenario variable. The variable counts as set when the number is
/// not zero. A change of the number restarts every elapsed time event keyed to the variable.
/// </summary>
void ScenarioClass::Set_Global_Number(int global, int number)
{
	if ((unsigned)global < ARRAY_SIZE(GlobalFlags) && GlobalFlags[global].Number != number) {
		GlobalFlags[global].Number = number;
		GlobalFlags[global].Value = (number != 0);
		IsGlobalChanged = true;
		TemplatedText::Mark_Variables_Dirty();

		/*
		**	Special case to scan through all triggers and if any are found that depend on this
		**	variable being set/cleared, then if there is an elapsed time event associated, it
		**	will be reset at this time.
		*/
		TagClass::All_Timer_Global_Reset(global);
	}
}


/// <summary>
/// Fetches the current state of a global scenario variable by name.
/// </summary>
/// <param name="value">Reference to be filled in with the state of the global.</param>
/// <returns>bool; Was a global of that name found?</returns>
bool ScenarioClass::Fetch_Global_Value(char const * variable_name, bool & value)
{
	int index = Global_From_Name(variable_name);
	if (index != -1) {
		return(Fetch_Global_Value(index, value));
	}
	return(false);
}


/// <summary>
/// Finds the index of the global variable that carries the specified name.
/// The names are supplied by the rules database, so this is how designer-authored logic
/// reaches a global without knowing its number.
/// </summary>
/// <returns>Returns with the index of the global, or -1 if no global carries that
/// name.</returns>
int ScenarioClass::Global_From_Name(char const * variable_name)
{
	for (int i = 0; i < ARRAY_SIZE(GlobalFlags); i++) {
		if (!strcmp(variable_name, GlobalFlags[i].VariableName)) {
			return(i);
		}
	}
	return(-1);
}


/// <summary>
/// Reads the global variable names from an INI database.
/// This routine picks up the name assigned to each global flag so that triggers and
/// scripts can refer to the globals by name.
/// </summary>
bool ScenarioClass::Read_Global_INI(CCINIClass const & ini)
{
	char const * const SECTION = "VariableNames";
	char buffer[128];
	int const count = ini.Entry_Count(SECTION);
	for (int i = 0; i < count; i++) {
		char const * entry = ini.Get_Entry(SECTION, i);
		buffer[0] = '\0';
		ini.Get_String(SECTION, entry, "", buffer, sizeof(buffer));
		ScenVarStore::ParsedVarEntry const parsed = ScenVarStore::Parse_Named_Entry(entry, buffer, ARRAY_SIZE(GlobalFlags), false);
		if (!parsed.Valid) {
			continue;
		}
		std::strncpy(GlobalFlags[parsed.Index].VariableName, parsed.Name.c_str(), sizeof(GlobalFlags[parsed.Index].VariableName) - 1);
		GlobalFlags[parsed.Index].VariableName[sizeof(GlobalFlags[parsed.Index].VariableName) - 1] = '\0';
	}
	return(true);
}


/// <summary>
/// Sets one of the scenario's local variables.
/// This routine notifies the trigger system whenever the flag actually changes, so that
/// any elapsed time event keyed to this local is restarted.
/// </summary>
/// <returns>bool; What was the previous state of the local? Returns false if the index
/// is out of range.</returns>
bool ScenarioClass::Set_Local_To(int index, bool value)
{
	if ((unsigned)index < ARRAY_SIZE(LocalFlags)) {
		bool const previous = LocalFlags[index].Value;
		Set_Local_Number(index, value ? 1 : 0);
		return(previous);
	}
	return(false);
}


/// <summary>
/// Sets one of the scenario's local variables by name.
/// </summary>
/// <returns>bool; What was the previous state of the local? Returns true if there is no
/// local by that name.</returns>
bool ScenarioClass::Set_Local_To(char const * variable_name, bool value)
{
	int index = Local_From_Name(variable_name);
	if (index != -1) {
		return(Set_Local_To(index, value));
	}
	return(true);
}


/// <summary>
/// Fetches the current state of a scenario local variable.
/// </summary>
/// <param name="value">Reference to be filled in with the state of the local.</param>
/// <returns>bool; Was the local index a legal one?</returns>
bool ScenarioClass::Fetch_Local_Value(int index, bool & value)
{
	if (index >= 0 && index < ARRAY_SIZE(LocalFlags)) {
		value = LocalFlags[index].Value;
		return(true);
	}
	return(false);
}


/// <summary>
/// Fetches the number held by a local scenario variable.
/// </summary>
/// <returns>bool; Was the local index a legal one?</returns>
bool ScenarioClass::Fetch_Local_Number(int index, int & number)
{
	if (index >= 0 && index < ARRAY_SIZE(LocalFlags)) {
		number = LocalFlags[index].Number;
		return(true);
	}
	return(false);
}


/// <summary>
/// Stores a number in a local scenario variable. The variable counts as set when the number is
/// not zero. A change of the number restarts every elapsed time event keyed to the variable.
/// </summary>
void ScenarioClass::Set_Local_Number(int index, int number)
{
	if ((unsigned)index < ARRAY_SIZE(LocalFlags) && LocalFlags[index].Number != number) {
		LocalFlags[index].Number = number;
		LocalFlags[index].Value = (number != 0);
		IsGlobalChanged = true;
		TemplatedText::Mark_Variables_Dirty();

		/*
		**	Special case to scan through all triggers and if any are found that depend on this
		**	variable being set/cleared, then if there is an elapsed time event associated, it
		**	will be reset at this time.
		*/
		TagClass::All_Timer_Local_Reset(index);
	}
}


/// <summary>
/// Fetches the current state of a scenario local variable by name.
/// </summary>
/// <param name="value">Reference to be filled in with the state of the local.</param>
/// <returns>bool; Was a local of that name found?</returns>
bool ScenarioClass::Fetch_Local_Value(char const * variable_name, bool & value)
{
	int index = Local_From_Name(variable_name);
	if (index != -1) {
		return(Fetch_Local_Value(index, value));
	}
	return(false);
}


/// <summary>
/// Finds the index of the local variable that carries the specified name.
/// </summary>
/// <returns>Returns with the index of the local, or -1 if no local carries that
/// name.</returns>
int ScenarioClass::Local_From_Name(char const * variable_name)
{
	for (int i = 0; i < ARRAY_SIZE(LocalFlags); i++) {
		if (strcmp(variable_name, LocalFlags[i].VariableName) == 0) {
			return(i);
		}
	}
	return(-1);
}


/// <summary>
/// Reads the scenario's local variables from an INI database.
/// Every local is cleared first, then those the designer named are given their name and
/// their starting state.
/// </summary>
bool ScenarioClass::Read_Local_INI(CCINIClass const & ini)
{
	char buffer[128];
	for (int index = 0; index < ARRAY_SIZE(LocalFlags); index++) {
		LocalFlags[index].VariableName[0] = '\0';
		LocalFlags[index].Value = false;
		LocalFlags[index].Number = 0;
	}

	char const * const SECTION = "VariableNames";
	int const count = ini.Entry_Count(SECTION);
	for (int i = 0; i < count; i++) {
		char const * entry = ini.Get_Entry(SECTION, i);
		buffer[0] = '\0';
		ini.Get_String(SECTION, entry, "", buffer, sizeof(buffer));
		ScenVarStore::ParsedVarEntry const parsed = ScenVarStore::Parse_Named_Entry(entry, buffer, ARRAY_SIZE(LocalFlags), true);
		if (!parsed.Valid) {
			continue;
		}
		std::strncpy(LocalFlags[parsed.Index].VariableName, parsed.Name.c_str(), sizeof(LocalFlags[parsed.Index].VariableName) - 1);
		LocalFlags[parsed.Index].VariableName[sizeof(LocalFlags[parsed.Index].VariableName) - 1] = '\0';
		if (parsed.HasInitialValue) {
			LocalFlags[parsed.Index].Number = parsed.InitialValue;
			LocalFlags[parsed.Index].Value = (parsed.InitialValue != 0);
		}
	}

	return(true);
}


/// <summary>
/// Writes the scenario's named local variables to an INI database.
/// Locals that the designer never named are not recorded.
/// </summary>
bool ScenarioClass::Write_Local_INI(CCINIClass & ini) const
{
	static char const * const SECTION = "VariableNames";
	char index_buffer[10];
	char buffer[128];

	ini.Clear(SECTION);
	int length = ARRAY_SIZE(LocalFlags);
	for (int index = 0; index < length; index++) {
		if (LocalFlags[index].VariableName[0] != '\0') {
			wsprintf(index_buffer, "%d", index);
			wsprintf(buffer, "%s,%d", LocalFlags[index].VariableName, LocalFlags[index].Number);
			ini.Put_String(SECTION, index_buffer, buffer);
		}
	}
	return(true);
}


/// <summary>
/// Counts the local variables that the designer has named.
/// </summary>
/// <returns>Returns with the number of locals this scenario puts to use.</returns>
int ScenarioClass::Used_Local_Count(void)
{
	int count = 0;
	for (int i = 0; i < ARRAY_SIZE(LocalFlags); i++) {
		if (LocalFlags[i].VariableName[0] != '\0') {
			count++;
		}
	}
	return(count);
}


/// <summary>
/// Finds a local variable slot that has not been claimed.
/// This routine is used by the editor when the designer asks for another local.
/// </summary>
/// <returns>Returns with the index of the first free local, or -1 if all of them are
/// in use.</returns>
int ScenarioClass::First_Unused_Local(void) const
{
	for (int index = 0; index < ARRAY_SIZE(LocalFlags); index++) {
		if (LocalFlags[index].VariableName[0] == '\0') {
			return(index);
		}
	}
	return(-1);
}


/// <summary>
/// Reads the scenario's parameters from an INI database.
/// This routine picks up everything that describes the scenario itself -- the movies, the
/// theme, the carry over money rules, the growth switches and the ambient lighting. The
/// player's house is established here as well, since the objects created afterward attach
/// themselves to it.
/// </summary>
bool ScenarioClass::Read_INI(CCINIClass const & ini)
{
	char const * const BASIC = "Basic";

	int i;

	Special.Read_INI(ini);
	ini.Get_String(BASIC, "Name", "<none>", Description, sizeof(Description));
	ini.Get_TextBlock("Briefing", BriefingText, sizeof(BriefingText));
	ini.Get_String(BASIC, "NextScenario", NextScenarioName, NextScenarioName, sizeof(NextScenarioName));
	ini.Get_String(BASIC, "AltNextScenario", AltNextScenarioName, AltNextScenarioName, sizeof(AltNextScenarioName));
	IntroMovie = ini.Get_VQType(BASIC, "Intro", IntroMovie);
	BriefMovie = ini.Get_VQType(BASIC, "Brief", BriefMovie);
	WinMovie = ini.Get_VQType(BASIC, "Win", WinMovie);
	LoseMovie = ini.Get_VQType(BASIC, "Lose", LoseMovie);
	ActionMovie = ini.Get_VQType(BASIC, "Action", ActionMovie);
	PostScoreMovie = ini.Get_VQType(BASIC, "PostScore", PostScoreMovie);
	PreMapSelectMovie = ini.Get_VQType(BASIC, "PreMapSelect", PreMapSelectMovie);

	IsMultiplayerOnly = ini.Get_Bool(BASIC, "MultiplayerOnly", IsMultiplayerOnly);
	IsInheritTimer = ini.Get_Bool(BASIC, "TimerInherit", IsInheritTimer);
	IsEndOfGame = ini.Get_Bool(BASIC, "EndOfGame", IsEndOfGame);
	TransitTheme = ini.Get_ThemeType(BASIC, "Theme", TransitTheme);
	NewINIFormat = ini.Get_Int(BASIC, "NewINIFormat", 0);
	CarryOverPercent = ini.Get_Float(BASIC, "CarryOverMoney", CarryOverPercent);
	CarryOverPercent = std::min(CarryOverPercent, 1.0);
	CarryOverCap = ini.Get_Int(BASIC, "CarryOverCap", CarryOverCap);
	IsSkipScore = ini.Get_Bool(BASIC, "SkipScore", IsSkipScore);
	IsOneTimeOnly = ini.Get_Bool(BASIC, "OneTimeOnly", IsOneTimeOnly);
	IsNoMapSel = ini.Get_Bool(BASIC, "SkipMapSelect", IsNoMapSel);
	IsTruckCrate = ini.Get_Bool(BASIC, "TruckCrate", IsTruckCrate);
	IsTrainCargo = ini.Get_Bool(BASIC, "TrainCrate", IsTrainCargo);
	IsMoneyTiberium = ini.Get_Bool(BASIC, "FillSilos", IsMoneyTiberium);
	IsIgnoreGlobalAITriggers = ini.Get_Bool(BASIC, "IgnoreGlobalAITriggers", IsIgnoreGlobalAITriggers);
	Percent = ini.Get_Int(BASIC, "Percent", Percent);
	StartingDropships = std::clamp(ini.Get_Int(BASIC, "StartingDropships", StartingDropships), 0, 3);
	AllowableUnits = ini.Get_TechnoType_List(BASIC, "AllowableUnits", AllowableUnits);
	AllowableUnitMaximums = ini.Get_IntList(BASIC, "AllowableUnitMaximums", AllowableUnitMaximums);
	IsTibGrowth = ini.Get_Bool(BASIC, "TiberiumGrowthEnabled", IsTibGrowth);
	IsVeinGrowth = ini.Get_Bool(BASIC, "VeinGrowthEnabled", IsVeinGrowth);
	IsIceGrowth = ini.Get_Bool(BASIC, "IceGrowthEnabled", IsIceGrowth);
	IsIceDestruction = ini.Get_Bool(BASIC, "IceDestructionEnabled", IsIceDestruction);
	IsMPAIBaseNodes = ini.Get_Bool(BASIC, "UseMPAIBaseNodes", IsMPAIBaseNodes);
	IsTiberiumDeathToVisceroid = ini.Get_Bool(BASIC, "TiberiumDeathToVisceroid", IsTiberiumDeathToVisceroid);
	IsFreeRadar = ini.Get_Bool(BASIC, "FreeRadar", IsFreeRadar);
	Home = ini.Get_Int(BASIC, "HomeCell", Home);
	AltHome = ini.Get_Int(BASIC, "AltHomeCell", AltHome);
	RequiredAddOn = (AddonType)ini.Get_Int(BASIC, "RequiredAddOn", RequiredAddOn);
	Read_Score_Colors(ini);

	ini.Get_Bool(BASIC, "CivEvac", false);

	while (AllowableUnitMaximums.Count() < AllowableUnits.Count()) {
		AllowableUnitMaximums.Add(-1);
	}

	for (i = 0; i < AllowableUnitMaximums.Count(); i++) {
		AllowableUnitCounts.Add(0);
	}

	Read_Local_INI(ini);
	Call_Back();

	char const * const LIGHTING = "Lighting";

	AmbientLight        = (int)(100.0 * ini.Get_Float(LIGHTING, "Ambient", AmbientLight / 100.0));
	CurrentAmbientLight = AmbientLight;
	DesiredAmbientLight = AmbientLight;
	RedTint         = (int)(100.0 * ini.Get_Float(LIGHTING, "Red", RedTint / 100.0));
	GreenTint       = (int)(100.0 * ini.Get_Float(LIGHTING, "Green", GreenTint / 100.0));
	BlueTint        = (int)(100.0 * ini.Get_Float(LIGHTING, "Blue", BlueTint / 100.0));
	GroundLight     = (int)(NORMAL_LIGHT * ini.Get_Float(LIGHTING, "Ground", GroundLight / NORMAL_LIGHT));
	LevelLight      = (int)(NORMAL_LIGHT * ini.Get_Float(LIGHTING, "Level", LevelLight / NORMAL_LIGHT));
	IonAmbientLight = (int)(100.0 * ini.Get_Float(LIGHTING, "IonAmbient", AmbientLight / 100.0));
	IonRedTint      = (int)(100.0 * ini.Get_Float(LIGHTING, "IonRed", RedTint / 100.0));
	IonGreenTint    = (int)(100.0 * ini.Get_Float(LIGHTING, "IonGreen", GreenTint / 100.0));
	IonBlueTint     = (int)(100.0 * ini.Get_Float(LIGHTING, "IonBlue", BlueTint / 100.0));
	IonGroundLight  = (int)(NORMAL_LIGHT * ini.Get_Float(LIGHTING, "IonGround", GroundLight / NORMAL_LIGHT));
	IonLevelLight   = (int)(NORMAL_LIGHT * ini.Get_Float(LIGHTING, "IonLevel", LevelLight / NORMAL_LIGHT));
	StormLight::Tint const * const storm = StormLight::For_Theater(Theater);
	if (storm != NULL && !ini.Is_Present(LIGHTING, "IonAmbient") && !ini.Is_Present(LIGHTING, "IonRed") && !ini.Is_Present(LIGHTING, "IonGreen") && !ini.Is_Present(LIGHTING, "IonBlue")) {
		IonAmbientLight = StormLight::Ambient(AmbientLight);
		IonRedTint = storm->Red;
		IonGreenTint = storm->Green;
		IonBlueTint = storm->Blue;
	}

	Session.Update_Progress(55);
	Call_Back();

	/*
	**	Assign PlayerPtr by reading the player's house from the INI;
	**	Must be done before any TechnoClass objects are created.
	*/
	if (Session.Type == GAME_NORMAL) {
		HousesType house = ini.Get_HousesType(BASIC, "Player", HOUSE_NONE);
		if (house == HOUSE_NONE) {
			house = HOUSE_FIRST;
		}
		PlayerHouse = house;
		PlayerPtr = House_From_HousesType(house);
		if (PlayerPtr == NULL) {
			DebugString("[Basic] Player names a house the map does not have\n");
			return(false);
		}

	} else {
		Assign_Houses();
	}

	PlayerPtr->IsHuman = true;
	PlayerPtr->IsPlayerControl = true;
	PlayerPtr->CurrentDropship = 0;

	Session.Update_Progress(58);
	Call_Back();

	if (Debug_Map) {
		IsometricTileTypeClass::Init_Drawers();
	}

	Session.Update_Progress(60);
	Call_Back();

	return(true);
}


static std::optional<RGBClass> Read_Optional_Score_RGB(CCINIClass const & ini, char const * section, char const * entry)
{
	if (!ini.Is_Present(section, entry)) {
		return(std::nullopt);
	}
	RGBClass const sentinel_a(0, 0, 0);
	RGBClass const sentinel_b(1, 1, 1);
	RGBClass const parsed_a = ini.Get_RGBClass(section, entry, sentinel_a);
	RGBClass const parsed_b = ini.Get_RGBClass(section, entry, sentinel_b);
	if (parsed_a == parsed_b) {
		return(parsed_a);
	}
	return(std::nullopt);
}


void ScenarioClass::Read_Score_Colors(CCINIClass const & ini)
{
	ScorePlayerColor = Read_Optional_Score_RGB(ini, "Basic", "ScorePlayerColor");
	ScoreEnemyColor = Read_Optional_Score_RGB(ini, "Basic", "ScoreEnemyColor");
}


/// <summary>
/// Writes the scenario's parameters to an INI database.
/// This routine is used by the map editor when it saves a scenario back out.
/// </summary>
/// <param name="mplayer">Is the scenario being saved as a multiplayer map?</param>
bool ScenarioClass::Write_INI(CCINIClass & ini, bool mplayer) const
{
	static char const * const BASIC = "Basic";
	ini.Clear(BASIC);

	ini.Clear(BASIC, "CivEvac");

	if (strlen(Scen->BriefingText)) {
		ini.Put_TextBlock("Briefing", Scen->BriefingText);
	}

	Special.Write_INI(ini);

	ini.Put_Int(BASIC, "RequiredAddOn", RequiredAddOn, ADDON_BASE_GAME);
	ini.Put_Side(BASIC, "SpeechSide", Scen->SpeechSide);
	if (Scen->SidebarSide != SIDE_NONE && (int)Scen->SidebarSide >= 0 && (int)Scen->SidebarSide < Sides.Count()) {
		ini.Put_Side(BASIC, "SidebarSide", Scen->SidebarSide);
	}
	ini.Put_String(BASIC, "NextScenario", NextScenarioName);
	ini.Put_String(BASIC, "AltNextScenario", AltNextScenarioName);
	ini.Put_String(BASIC, "Name", Description);
	int max_overlay_id = -1;
	for (int y = 0; y < Map.Cell_Extent(); y++) {
		for (int x = 0; x < Map.Cell_Extent(); x++) {
			int const ov = static_cast<int>(Map[Cell(x, y)].Overlay);
			if (ov > max_overlay_id) {
				max_overlay_id = ov;
			}
		}
	}
	ini.Put_Int(BASIC, "NewINIFormat", OverlayPack::Choose_Write_Format(NewINIFormat, max_overlay_id));
	ini.Put_Int(BASIC, "CarryOverCap", CarryOverCap / 100);
	ini.Put_Bool(BASIC, "EndOfGame", IsEndOfGame);
	ini.Put_Bool(BASIC, "SkipScore", IsSkipScore);
	ini.Put_Bool(BASIC, "OneTimeOnly", IsOneTimeOnly);
	ini.Put_Bool(BASIC, "SkipMapSelect", IsNoMapSel);
	ini.Put_Bool(BASIC, "Official", true);
	ini.Put_Bool(BASIC, "IgnoreGlobalAITriggers", IsIgnoreGlobalAITriggers);
	ini.Put_Bool(BASIC, "TruckCrate", IsTruckCrate);
	ini.Put_Bool(BASIC, "TrainCrate", IsTrainCargo);
	ini.Put_Int(BASIC, "Percent", Percent);
	ini.Put_TechnoType_List(BASIC, "AllowableUnits", AllowableUnits);
	ini.Put_IntList(BASIC, "AllowableUnitMaximums", AllowableUnitMaximums);

	if (!mplayer) {
		ini.Put_HousesType(BASIC, "Player", PlayerPtr->Class->House);
		ini.Put_VQType(BASIC, "Intro", IntroMovie);
		ini.Put_VQType(BASIC, "Brief", BriefMovie);
		ini.Put_VQType(BASIC, "Win", WinMovie);
		ini.Put_VQType(BASIC, "Lose", LoseMovie);
		ini.Put_VQType(BASIC, "Action", ActionMovie);
		ini.Put_VQType(BASIC, "PostScore", PostScoreMovie);
		ini.Put_VQType(BASIC, "PreMapSelect", PreMapSelectMovie);
		ini.Put_ThemeType(BASIC, "Theme", TransitTheme);
		ini.Put_Float(BASIC, "CarryOverMoney", CarryOverPercent);
		ini.Put_Bool(BASIC, "TimerInherit", IsInheritTimer);
		ini.Put_Bool(BASIC, "FillSilos", IsMoneyTiberium);
		ini.Put_Int(BASIC, "StartingDropships", StartingDropships);
		ini.Put_Int(BASIC, "HomeCell", Home);
		ini.Put_Int(BASIC, "AltHomeCell", AltHome);
	}

	ini.Put_Int(BASIC, "MultiplayerOnly", IsMultiplayerOnly);
	ini.Put_Bool(BASIC, "TiberiumGrowthEnabled", IsTibGrowth);
	ini.Put_Bool(BASIC, "VeinGrowthEnabled", IsVeinGrowth);
	ini.Put_Bool(BASIC, "IceGrowthEnabled", IsIceGrowth);
	ini.Put_Bool(BASIC, "IceDestructionEnabled", IsIceDestruction);
	ini.Put_Bool(BASIC, "UseMPAIBaseNodes", IsMPAIBaseNodes);
	ini.Put_Bool(BASIC, "TiberiumDeathToVisceroid", IsTiberiumDeathToVisceroid);
	ini.Put_Bool(BASIC, "FreeRadar", IsFreeRadar);

	ini.Put_Int(BASIC, "InitTime", InitTime);

	Write_Local_INI(ini);

	char const * const LIGHTING = "Lighting";
	ini.Clear(LIGHTING);
	ini.Put_Float(LIGHTING, "Ambient", ((double)AmbientLight) / 100.0);
	ini.Put_Float(LIGHTING, "Red",     ((double)RedTint)      / 100.0);
	ini.Put_Float(LIGHTING, "Green",   ((double)GreenTint)    / 100.0);
	ini.Put_Float(LIGHTING, "Blue",    ((double)BlueTint)     / 100.0);
	ini.Put_Float(LIGHTING, "Ground",  ((double)GroundLight)  / NORMAL_LIGHT);
	ini.Put_Float(LIGHTING, "Level",   ((double)LevelLight)   / NORMAL_LIGHT);
	ini.Put_Float(LIGHTING, "IonAmbient", ((double)IonAmbientLight) / 100.0);
	ini.Put_Float(LIGHTING, "IonRed",     ((double)IonRedTint)      / 100.0);
	ini.Put_Float(LIGHTING, "IonGreen",   ((double)IonGreenTint)    / 100.0);
	ini.Put_Float(LIGHTING, "IonBlue",    ((double)IonBlueTint)     / 100.0);
	ini.Put_Float(LIGHTING, "IonGround",  ((double)IonGroundLight)  / NORMAL_LIGHT);
	ini.Put_Float(LIGHTING, "IonLevel",   ((double)IonLevelLight)   / NORMAL_LIGHT);
	return(true);
}


/// <summary>
/// Adjusts a time value to suit the speed of this machine.
/// Use this routine where a delay should feel the same regardless of the processor it
/// runs on. The value is scaled against a normalized machine speed.
/// </summary>
/// <returns>Returns with the time value scaled for this machine.</returns>
int Adjust_To_CPU_Timing(int time)
{
	static const double P_SIX_TWEAK = .8;
	static const double TIME_SCALE = 200;

	int cpu_type;

	int speed = 0;

	Get_CPU_Type(cpu_type, NULL, 0);

	if (cpu_type > PROC_PENTIUM_PRO) {
		time = (int)(time * P_SIX_TWEAK);
	}

	double hiscale = ((__int64)2 << 31);

	unsigned int lo;
	unsigned int hi;
	lo = Get_CPU_Rate(hi);

	if (lo != 0 || hi != 0) {
		speed = (int)(((double)lo + ((double)hi * hiscale)) / (double)1000000);
	}

	time = (int)(time * TIME_SCALE / speed);
	return(time);
}


/// <summary>
/// Submits the scenario state to a CRC calculation.
/// This routine is used by the multiplayer sync check, which compares the CRC taken on
/// each machine in order to spot a game that has drifted out of step.
/// </summary>
void ScenarioClass::Compute_CRC(CRCEngine & crc) const
{
	BadlandsFlood::Compute_CRC(crc);
	crc(Description);
	crc(IntroMovie);
	crc(BriefMovie);
	crc(BriefingText);
	crc(WinMovie);
	crc(LoseMovie);
	crc(ActionMovie);
	crc(PostScoreMovie);
	crc(PreMapSelectMovie);
	crc(PlayerHouse);
	crc(Percent);
	crc(TransitTheme);
	crc(CarryOverPercent);
	crc(IsMultiplayerOnly);
	crc(IsMPAIBaseNodes);
	crc(IsInheritTimer);
	crc(CarryOverCap / 100);
	crc(BridgeCount);
	crc(IsEndOfGame);
	crc(Campaign);
	crc(IsSkipScore);
	crc(IsOneTimeOnly);
	crc(IsNoMapSel);
	crc(IsMoneyTiberium);
	crc(IsIgnoreGlobalAITriggers);
	crc(IsTruckCrate);
	crc(Percent);
	crc(StartingDropships);
	crc((int)MissionTimer);
	crc((int)ShroudTimer);
	crc((int)FogTimer);
	crc((int)IceGrowthTimer);
	crc((int)VeinGrowthTimer);
	crc((int)ElapsedTimer);
	crc(Difficulty);
	crc(CDifficulty);
	crc(Theater);
	crc(GroundLight);
	crc(LevelLight);
	crc(IsFreeRadar);
	crc(IonAmbientLight);
	crc(IonRedTint);
	crc(IonGreenTint);
	crc(IonBlueTint);
	crc(IonGroundLight);
	crc(IonLevelLight);
	crc(AmbientLight);
	crc(CurrentAmbientLight);
	crc(DesiredAmbientLight);

	// Only a number the older set and clear actions cannot store is submitted.
	for (int i = 0; i < ARRAY_SIZE(GlobalFlags); i++) {
		if (GlobalFlags[i].Number != 0 && GlobalFlags[i].Number != 1) {
			crc(i);
			crc(GlobalFlags[i].Number);
		}
	}
	for (int i = 0; i < ARRAY_SIZE(LocalFlags); i++) {
		if (LocalFlags[i].Number != 0 && LocalFlags[i].Number != 1) {
			crc(i);
			crc(LocalFlags[i].Number);
		}
	}
	if (!IsIceDestruction) {
		crc(IsIceDestruction);
	}
	if (Rule != NULL) {
		if (Rule->BuildingFlameSpawnBlockFrames > 0) {
			crc(Rule->BuildingFlameSpawnBlockFrames);
		}
		if (Rule->ExplosionEdgeInclusive) {
			crc(Rule->ExplosionEdgeInclusive);
		}
		if (Rule->AircraftExplosionHalfDistanceAirborneOnly) {
			crc(Rule->AircraftExplosionHalfDistanceAirborneOnly);
		}
		if (Rule->IceStrength > 0) {
			crc(Rule->IceStrength);
		}
	}
}


/// <summary>
/// Fetches a unique identification number.
/// This routine hands out a number that nothing else in the scenario shares.
/// </summary>
/// <returns>Returns with the newly allocated identifier.</returns>
int ScenarioClass::Get_Unique_ID(void)
{
	UniqueID++;

	return(UniqueID);
}


/// <summary>
/// Fetches the cell that a waypoint is anchored to.
/// </summary>
/// <returns>Returns with the cell the waypoint occupies.</returns>
/// <remarks>Only call this routine for a waypoint that has been placed on the map.</remarks>
Cell ScenarioClass::Get_Waypoint_Cell(WAYPOINT waypoint) const
{
	assert(Is_Valid_Waypoint(waypoint));

	// A number outside the table reads as a waypoint nobody placed.
	return(waypoint >= 0 && waypoint < WAYPT_COUNT ? Waypoint[waypoint] : CELL_NONE);
}


/// <summary>
/// Fetches the waypoint's cell as a target.
/// This routine is used where mission and trigger logic needs something it can be sent to
/// rather than a bare cell number.
/// </summary>
/// <returns>Returns with a pointer to the cell object the waypoint occupies.</returns>
/// <remarks>Only call this routine for a waypoint that has been placed on the map.</remarks>
AbstractClass * ScenarioClass::Get_Waypoint_Target(WAYPOINT waypoint) const
{
	assert(Is_Valid_Waypoint(waypoint));

	return(&Map[Get_Waypoint_Cell(waypoint)]);
}


/// <summary>
/// Fetches the coordinate at the center of a waypoint's cell.
/// A waypoint that sits under a bridge is lifted to the bridge deck, so that whatever is
/// sent there travels over the span rather than beneath it.
/// </summary>
/// <returns>Returns with the coordinate of the waypoint.</returns>
/// <remarks>Only call this routine for a waypoint that has been placed on the map.</remarks>
Coord ScenarioClass::Get_Waypoint_Coord(WAYPOINT waypoint) const
{
	assert(Is_Valid_Waypoint(waypoint));

	CellClass const * cell = &Map[Get_Waypoint_Cell(waypoint)];
	Coord coord = cell->Center_Coord();

	if (cell->IsUnderBridge || cell->WasUnderBridge) {
		coord.Z += BRIDGE_LEPTON_HEIGHT;
	}
	return(coord);
}


/// <summary>
/// Removes every waypoint from the scenario.
/// This routine is used when the scenario is being torn down to make room for another.
/// </summary>
void ScenarioClass::Clear_All_Waypoints(void)
{
	for (int index = 0; index < ARRAY_SIZE(Waypoint); index++) {
		Waypoint[index] = CELL_NONE;
	}
}


/// <summary>
/// Has this waypoint been placed on the map?
/// </summary>
/// <returns>bool; Does the waypoint refer to a real cell?</returns>
bool ScenarioClass::Is_Valid_Waypoint(WAYPOINT waypoint) const
{
	if (waypoint < ARRAY_SIZE(Waypoint) &&
		waypoint >= 0 &&
		Waypoint[waypoint] != CELL_NONE) {

		return(true);
	}
	return(false);
}


/// <summary>
/// Reads the waypoint list from an INI database.
/// No cell is touched, so this may run before the map itself has been read.
/// </summary>
void ScenarioClass::Read_Waypoints(CCINIClass const & ini)
{
	char buf[20];

	Clear_All_Waypoints();
	for (int i = 0; i < WaypointName::LEGACY_COUNT; i++) {
		wsprintf(buf, "%d", i);
		int val = ini.Get_Int("Waypoints", buf, 0);
		if (val == 0) {
			Waypoint[i] = CELL_NONE;
		} else {
			Waypoint[i] = Cell(val % 1000, val / 1000);
		}
	}

	// Numbers past the original table are found by walking the section instead of asking for each.
	int const entries = ini.Entry_Count("Waypoints");
	for (int i = 0; i < entries; i++) {
		char const * const entry = ini.Get_Entry("Waypoints", i);
		int const number = WaypointName::Entry_Number(entry);
		int const val = number >= WaypointName::LEGACY_COUNT ? ini.Get_Int("Waypoints", entry, 0) : 0;
		if (val != 0) {
			Waypoint[number] = Cell(val % 1000, val / 1000);
		}
	}
}


/// <summary>
/// Flags the cell under every placed waypoint so that the editor can display them.
/// </summary>
/// <remarks>Call this once the map's cells exist, since initializing them clears the flags.</remarks>
void ScenarioClass::Flag_Waypoint_Cells(void)
{
	for (int i = 0; i < WAYPT_COUNT; i++) {
		if (Is_Valid_Waypoint(i)) {
			Get_Waypoint_CellClass(i)->IsWaypoint = 1;
		}
	}
}


/// <summary>
/// Writes the placed waypoints to an INI database.
/// Waypoints the designer never placed are not recorded.
/// </summary>
void ScenarioClass::Write_Waypoints(CCINIClass & ini) const
{
	static char const * const WAYNAME = "Waypoints";
	char entry[32];

	ini.Clear(WAYNAME);
	for (int i = 0; i < WAYPT_COUNT; i++) {
		if (Waypoint[i] != CELL_NONE) {
			wsprintf(entry, "%d", i);
			ini.Put_Int(WAYNAME, entry, Waypoint[i].Y * 1000 + Waypoint[i].X);
		}
	}
}


/// <summary>
/// Removes a single waypoint from the scenario.
/// </summary>
void ScenarioClass::Clear_Waypoint(WAYPOINT waypoint)
{
	assert(waypoint < ARRAY_SIZE(Waypoint));
	assert(waypoint >= 0);
	assert(Waypoint[waypoint] != CELL_NONE);

	Waypoint[waypoint] = CELL_NONE;
}


/// <summary>
/// Anchors a waypoint to the specified cell.
/// </summary>
void ScenarioClass::Set_Waypoint(WAYPOINT waypoint, Cell cell)
{
	// A map may name any number as its home waypoint; one outside the table has no place to keep a cell.
	if (waypoint >= 0 && waypoint < WAYPT_COUNT) {
		Waypoint[waypoint] = cell;
	}
}


/// <summary>
/// Fetches the cell object that a waypoint is anchored to.
/// </summary>
/// <returns>Returns with a pointer to the cell the waypoint occupies.</returns>
/// <remarks>Only call this routine for a waypoint that has been placed on the map.</remarks>
CellClass * ScenarioClass::Get_Waypoint_CellClass(WAYPOINT waypoint) const
{
	assert(waypoint < ARRAY_SIZE(Waypoint));
	assert(waypoint >= 0);
	assert(Waypoint[waypoint] != CELL_NONE);

	return(&Map[Get_Waypoint_Cell(waypoint)]);
}


/// <summary>
/// Finds the name of the first waypoint that has not been placed.
/// This routine is used by the editor when it must offer the designer a fresh waypoint.
/// </summary>
/// <returns>Returns with the name of the first unused waypoint, or an empty string if
/// every waypoint has been placed.</returns>
char const * ScenarioClass::First_Unused_Waypoint_Name(void) const
{
	for (int index = 0; index < ARRAY_SIZE(Waypoint); index++) {
		if (!Is_Valid_Waypoint(index)) {
			return(Waypoint_To_Name(index));
		}
	}
	return("");
}
