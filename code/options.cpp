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

/* $Header: /CounterStrike/OPTIONS.CPP 1     3/03/97 10:25a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : OPTIONS.CPP                                                  *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : June 8, 1994                                                 *
 *                                                                                             *
 *                  Last Update : July 30, 1996 [JLB]                                          *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   OptionsClass::Adjust_Palette -- Adjusts the palette according to the settings specified.  *
 *   OptionsClass::Fixup_Palette -- Adjusts the real palette to match the palette sliders.     *
 *   OptionsClass::Get_Brightness -- Fetches the current brightness setting.                   *
 *   OptionsClass::Get_Contrast -- Gets the current contrast setting.                          *
 *   OptionsClass::Get_Game_Speed -- Fetches the current game speed setting.                   *
 *   OptionsClass::Get_Saturation -- Fetches the current color setting.                        *
 *   OptionsClass::Get_Scroll_Rate -- Fetches the current scroll rate setting.                 *
 *   OptionsClass::Get_Tint -- Fetches the current tint setting.                               *
 *   OptionsClass::Load_Settings -- reads options settings from the INI file                   *
 *   OptionsClass::Normalize_Delay -- Normalizes delay factor to keep rate constant.           *
 *   OptionsClass::Normalize_Volume -- Convert to a real volume value.                         *
 *   OptionsClass::One_Time -- This performs any one time initialization for the options class.*
 *   OptionsClass::OptionsClass -- The default constructor for the options class.              *
 *   OptionsClass::Process -- Handles all the options graphic interface.                       *
 *   OptionsClass::Save_Settings -- writes options settings to the INI file                    *
 *   OptionsClass::Set -- Sets options based on current settings                               *
 *   OptionsClass::Set_Brightness -- Sets the brightness level to that specified.              *
 *   OptionsClass::Set_Contrast -- Sets the contrast to the value specified.                   *
 *   OptionsClass::Set_Game_Speed -- Sets the game speed as specified.                         *
 *   OptionsClass::Set_Repeat -- Controls the score repeat option.                             *
 *   OptionsClass::Set_Saturation -- Sets the color to the value specified.                    *
 *   OptionsClass::Set_Score_Volume -- Sets the global score volume to that specified.         *
 *   OptionsClass::Set_Scroll_Rate -- Sets the scroll rate as specified.                       *
 *   OptionsClass::Set_Shuffle -- Controls the play shuffle setting.                           *
 *   OptionsClass::Set_Sound_Volume -- Sets the sound effects volume level.                    *
 *   OptionsClass::Set_Tint -- Sets the tint setting.                                          *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"

#include "options.h"
#include "aa3d.h"
#include "audiodsp.h"
#include "audioengine.h"
#include "clipencoder.h"
#include "clippacing.h"
#include "clipring.h"
#include "bgfxbackend.h"
#include "gpumesh.h"
#include "meshpose.h"
#include "profile.h"

#include "accessoptions.h"
#include "quickreply.h"
#include "devoptions.h"
#include "updater/update_config.h"
#include "cutscenepath.h"

#include "_command.h"
#include "_map.h"
#include "_rules.h"
#include "ccfile.h"
#include "ccrand.h"
#include "cheats.h"
#include "command.h"
#include "crowdmath.h"
#include "trackmath.h"
#include "dbgprint.h"
#include "dsurface.h"
#include "globals.h"
#include "goptions.h"
#include "hdrencode.h"
#include "init.h"
#include "modemaps.h"
#include "ipxmgr.h"
#include "keyboard.h"
#include "language/language.h"
#include "modkeys.h"
#include "mouse.h"
#include "movieview.h"
#include "msgbox.h"
#include "ownrdraw.h"
#include "perfmon.h"
#include "perfmonmath.h"
#include "rules.h"
#include "savemgr.h"
#include "session.h"
#include "shellsetup.h"
#include "shroudfx.h"
#include "spatialaudio.h"
#include "spawner.h"
#include "techno.h"
#include "theme.h"
#include "vector.h"
#include "video.h"
#include "vox.h"

#include "diff.hh"

#include <algorithm>
#include <cstdio>



char const * const OptionsClass::HotkeyName = "WinHotkeys";
AA3D::Settings AA3DOptions;
int ClassicMusicEnhance = AudioDsp::CLASSIC_MUSIC_SUBTLE;
CaptureOptionsType CaptureOptions;
PerfMonOptionsType PerfMonOptions;


namespace {

// The [Cheats] keys of SUN.INI, one for each CheatFlags bit.
struct CheatKeyType {
	char const * Key;
	int Flag;
};

CheatKeyType const CheatKeys[] = {
	{"GodMode", CHEAT_GOD_MODE},
	{"Moneybags", CHEAT_MONEYBAGS},
	{"SocialEngineering", CHEAT_SOCIAL_ENGINEERING},
	{"ManifestDestiny", CHEAT_MANIFEST_DESTINY},
	{"ICanSeeEverything", CHEAT_SEE_EVERYTHING},
};

int const CHEAT_KEY_COUNT = (int)(sizeof(CheatKeys) / sizeof(CheatKeys[0]));

}


/***********************************************************************************************
 * OptionsClass::OptionsClass -- The default constructor for the options class.                *
 *                                                                                             *
 *    This is the constructor for the options class. It handles setting up all the globals     *
 *    necessary for the options. This includes setting them to their default state.            *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/21/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
static int _OwnGameSpeed = 3;

int Options_Own_Game_Speed(void)
{
	return(_OwnGameSpeed);
}

void Options_Set_Own_Game_Speed(int speed)
{
	_OwnGameSpeed = std::clamp(speed, 0, OptionsClass::MAX_SPEED_SETTING - 1);
}

OptionsClass::OptionsClass(void) :
	Difficulty(DIFF_NORMAL),
	GameSpeed(3),
	ScrollRate(3),
	SoundVolume(.6f),
	VoiceVolume(.6f),
	ScoreVolume(.5f),
	AutoScroll(true),
	DisableEdgeScrolling(false),
	CameraZoom(true),
	CameraZoomStart(0),
	ClickScheme(CLICK_SCHEME_CLASSIC),
	DamagedHealthBars(true),
	HdUnitIndicators(true),
	UnitIndicatorStyle(0),
	CampaignBuildQueues(true),
	FirestormMissionMap(true),
	ShowKeyHints(false),
	AutoAssignUpgrades(true),
	RememberHabits(true),
	AIChatter(true),
	CheatFlags(0),
	IsScoreRepeat(false),
	ScoreRepeatMode(THEME_REPEAT_ALL),
	IsScoreShuffle(true),
	IsScoreFade(true),
	IsAmbient(true),
	IsExtendedAnnouncer(true),
	IsAnnouncerDuck(false),
	AnnouncerDuckAmount(1.0f),
	IsExtendedUnitVoices(true),
	IsIdleChatter(true),
	ChatterVolume(1.0f),
	IsBuildingSelectSounds(true),
	IsIonStormRadio(true),
	AmbientVolume(.7f),
	AmbientVehicles(.65f),
	AmbientInfantry(.7f),
	AmbientAircraft(.7f),
	AmbientWeather(.7f),
	AmbientBase(.7f),
	AmbientEnvironment(.75f),
	EffectsWeapons(.65f),
	EffectsExplosions(.6f),
	EffectsOther(.6f),
	EffectsIncome(.4f),
	AudioMixPreset(0),
	IsDynamicMusic(false),
	IsAcousticReverb(true),
	IsSuperweaponConcussion(true),
	IsHeadphoneCrossfeed(false),
	IsFoleyDestruction(true),
	IsRadioVoiceFilter(true),
	IsSpatialCommandVoices(true),
	IsDiegeticUiAudio(true),
	IsSidebarOnRight(true),
	SidebarCameoText(true),
	ActionLines(true),
	TargetLasers(false),
	BoxSelectSkipsHarvesters(true),
	FilterBandBoxSelection(true),
	ShowSuperTimers(true),
	MovePreview(true),
	HoldKeyboard(true),
	ToolTips(true),
	SubtitleMode(EvaRegistry::SubtitleMode::None),
	TextBackgroundColor(0),
	AutoSaveInterval(5 * 900),
	AutoSave(true),
	MenuScanlines(true),
	HoloShell(true),
	ShellTheme(0),
	MenuNoise(true),
	SkipIntro(true),
	AutoSaveMinutes(5),
	AutoSaveCount(5),
	AutoSaveInSkirmish(true),
	ScreenWidth(-1),
	ScreenHeight(-1),
	ScrollMethod(0),
	DetailLevel(2),
	StretchMovies(true),
	MovieFilter(MovieView::FILTER_RESTORE),
	MovieShape(MovieView::SHAPE_ORIGINAL),
	Fullscreen(true),
	WindowWidth(-1),
	WindowHeight(-1),
	ScaleMode(VIDEO_SCALE_PIXELART),
	IntegerScaling(false),
	VSync(false),
	IsoSort(true),
	ShowHiddenObjects(true),
	BurrowTrail(true),
	BuildingNightLights(true),
	EmergencyFlares(true),
	HeadlightBeams(true),
	SmoothStructureAnims(true),
	BlendGround(true),
	SoftTerrain(true),
	Reflections(true),
	WaterDepth(false),
	WaterDepthStrength(0.8f),
	WaterDisplacement(true),
	EdgeScenery(true),
	GroundVariation(true),
	GrassBlades(true),
	CrowdDensity(CrowdMath::DENSITY_STANDARD),
	TrackQuality(TrackMath::QUALITY_DEFAULT),
	HdArtwork(true),
	Cliffs3D(false),
	GarrisonArt(true),
	ZoomDetail(true),
	DamageDetail(true),
	BuildingCollapse(true),
	CollapseStyle(1),
	VehicleDestruction(true),
	InfantryRagdolls(true),
	ImpactSparks(1),
	Vehicle3D(true),
	Building3D(true),
	Vehicle3DGait(GpuMeshPose::GAIT_CLASSIC),
	SmoothTurning(true),
	VehicleIdleAnimations(2),
	GodRays(false),
	LowPowerInterference(true),
	Renderer(0),
	CursorScale(0),
	VectorCursor(true),
	RenderFPS(0),
	HdrOutput(0),
	HdrPaperWhite(0),
	HdrPeakBrightness(HdrEncode::DEFAULT_PEAK_SETTING),
	ShroudFeatherWidth(0.5f),
	ShroudBorderWidth(0.25f),
	ShroudHaze(1.0f),
	ShroudDebugOverlay(false),
	SoundLatency(9),
	KeyForceMove1(KN_LALT),
	KeyForceMove2(KN_LALT),
	KeyForceAttack1(KN_LCTRL),
	KeyForceAttack2(KN_LCTRL),
	KeySelect1(KN_LSHIFT),
	KeySelect2(KN_LSHIFT),
	KeyQueueMove1(KN_Q),
	KeyQueueMove2(KN_Q)
{
}


/***********************************************************************************************
 * OptionsClass::One_Time -- This performs any one time initialization for the options class.  *
 *                                                                                             *
 *    This routine should be called only once and it will perform any initializations for the  *
 *    options class that is needed. This may include things like file loading and memory       *
 *    allocation.                                                                              *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   Only call this routine once.                                                    *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/21/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void OptionsClass::One_Time(void)
{
}


/***********************************************************************************************
 * OptionsClass::Set_Shuffle -- Controls the play shuffle setting.                             *
 *                                                                                             *
 *    This routine will control the score shuffle flag. The setting to use is provided as      *
 *    a parameter. When shuffling is on, the score play order is scrambled.                    *
 *                                                                                             *
 * INPUT:   on -- Should the shuffle option be activated?                                      *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void OptionsClass::Set_Shuffle(bool on)
{
	IsScoreShuffle = on;
	Theme.Set_Shuffle(on);
	DebugString("ScoreShuffle is %s\n", IsScoreShuffle == true ? "ON" : "OFF");
}


/***********************************************************************************************
 * OptionsClass::Set_Repeat -- Controls the score repeat option.                               *
 *                                                                                             *
 *    This routine is used to control whether scores repeat or not. The setting to use for     *
 *    the repeat flag is provided as a parameter.                                              *
 *                                                                                             *
 * INPUT:   on -- Should the scores repeat?                                                    *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void OptionsClass::Set_Repeat(bool on)
{
	Set_Repeat_Mode(on ? THEME_REPEAT_ONE : THEME_REPEAT_ALL);
}


/// <summary>
/// Sets what follows the end of a score (a ThemeRepeatType); IsScoreRepeat follows repeat one.
/// </summary>
void OptionsClass::Set_Repeat_Mode(int mode)
{
	ScoreRepeatMode = std::clamp(mode, (int)THEME_REPEAT_OFF, (int)THEME_REPEAT_COUNT - 1);
	IsScoreRepeat = ScoreRepeatMode == THEME_REPEAT_ONE;
	Theme.Set_Repeat_Mode((ThemeRepeatType)ScoreRepeatMode);
	DebugString("ScoreRepeatMode is %d\n", ScoreRepeatMode);
}


/// <summary>
/// Controls whether scores fade into each other.
/// On (the default) the next score is faded in as the current one is faded out, so the two
/// overlap as a crossfade; off, scores start and stop with a hard cut.
/// </summary>
/// <param name="on">Should scores fade between each other?</param>
void OptionsClass::Set_Score_Fade(bool on)
{
	IsScoreFade = on;
	Theme.Set_Fade(on);
	DebugString("ScoreFade is %s\n", IsScoreFade == true ? "ON" : "OFF");
}


static std::string Normalize_Theme_Key(char const * name)
{
	std::string key = name ? name : "";
	for (char & c : key) {
		c = (char)toupper((unsigned char)c);
	}
	return(key);
}


bool OptionsClass::Is_Theme_Enabled(char const * name) const
{
	if (name == NULL || name[0] == '\0') return(true);
	return(DisabledThemes.find(Normalize_Theme_Key(name)) == DisabledThemes.end());
}


void OptionsClass::Set_Theme_Enabled(char const * name, bool on)
{
	if (name == NULL || name[0] == '\0') return;
	std::string key = Normalize_Theme_Key(name);
	if (on) {
		DisabledThemes.erase(key);
	} else {
		DisabledThemes.insert(key);
	}
}


/***********************************************************************************************
 * OptionsClass::Set_Score_Volume -- Sets the global score volume to that specified.           *
 *                                                                                             *
 *    This routine will set the global score volume to the value specified. The value ranges   *
 *    from zero to 255.                                                                        *
 *                                                                                             *
 * INPUT:   volume   -- The new volume setting to use for scores.                              *
 *                                                                                             *
 *          feedback -- Should a feedback sound effect be generated?                           *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void OptionsClass::Set_Score_Volume(float volume, bool feedback)
{
	ScoreVolume = std::min(volume, 1.0f);
	Theme.Set_Volume(ScoreVolume * 255.0);
	if (feedback && !Theme.Still_Playing()) {
		Sound_Effect(Rule->GenericBeep, ScoreVolume);
	}
	DebugString("ScoreVolume = %f\n", ScoreVolume);
}


/***********************************************************************************************
 * OptionsClass::Set_Sound_Volume -- Sets the sound effects volume level.                      *
 *                                                                                             *
 *    This routine will set the sound effect volume level as indicated. It can generate a      *
 *    sound effect for feedback purposes if desired. The volume setting can range from zero    *
 *    to 255. The value of 255 is the loudest.                                                 *
 *                                                                                             *
 * INPUT:   volume   -- The volume setting to use for the new value. 0 to 255.                 *
 *                                                                                             *
 *          feedback -- Should a feedback sound effect be generated?                           *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
void OptionsClass::Set_Sound_Volume(float volume, bool feedback)
{
	SoundVolume = std::min(volume, 1.0f);
	if (feedback) {
		Sound_Effect(Rule->GenericBeep);
	}
	DebugString("SoundVolume = %f\n", SoundVolume);
}


/// <summary>
/// Sets the speech volume level.
/// This routine will set the volume that the EVA and taunt speech plays back at. It can
/// generate a feedback sound if desired -- a taunt while a game is in progress, and a plain
/// beep otherwise.
/// </summary>
/// <param name="volume">The volume setting to use for the new value. Zero to one.</param>
/// <param name="feedback">Should a feedback sound be generated?</param>
void OptionsClass::Set_Voice_Volume(float volume, bool feedback)
{
	VoiceVolume = std::min(volume, 1.0f);
	Set_Speech_Volume(VoiceVolume * 255.0);
	if (feedback) {
		if (GameActive == true) {
			if (!Is_Speaking()) {
				Speak(Sim_Random_Pick(VOX_GDI_TAUNT_01, VOX_NOD_TAUNT_10), true);
			}
		} else {
			Voice_Sound_Effect(Rule->GenericBeep, VoiceVolume);
		}
	}
	DebugString("VoiceVolume = %f\n", VoiceVolume);
}


/// <summary>
/// Turns the name of a frame filter into the filter itself.
/// </summary>
/// <param name="name">The name as it appears in the settings file.</param>
/// <param name="fallback">What to return when the name is not one of them.</param>
/// <returns>int; One of the VideoScaleMode values.</returns>
static int Scale_Mode_From_Name(char const * name, int fallback)
{
	if (stricmp(name, "Nearest") == 0) return(VIDEO_SCALE_NEAREST);
	if (stricmp(name, "Linear") == 0) return(VIDEO_SCALE_LINEAR);
	if (stricmp(name, "PixelArt") == 0) return(VIDEO_SCALE_PIXELART);

	return(fallback);
}


/// <summary>
/// Names the frame filter setting for writing back.
/// </summary>
/// <param name="mode">One of the VideoScaleMode values.</param>
/// <returns>The name the settings file uses for that filter.</returns>
static char const * Scale_Mode_Name(int mode)
{
	switch (mode) {
		case VIDEO_SCALE_NEAREST:
			return("Nearest");

		case VIDEO_SCALE_LINEAR:
			return("Linear");

		default:
			return("PixelArt");
	}
}


/***********************************************************************************************
 * OptionsClass::Load_Settings -- reads options settings from the INI file                     *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      none.                                                                                  *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      none.                                                                                  *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   02/14/1995 BR : Created.                                                                  *
 *   07/03/1996 JLB : Reworked to use new INI handler.                                         *
 *   07/30/1996 JLB : Handles hotkeys.                                                         *
 *=============================================================================================*/
void OptionsClass::Load_Settings(void)
{
	DebugString("--------- Loading SUN.INI settings ---------------\n");

	// The gameplay options belong to the player's profile. Video and audio stay shared.
	Profiles.Overlay_Options(ConfigINI);

	/*
	**	Read in the Options values
	*/
	_OwnGameSpeed = std::clamp(ConfigINI.Get_Int("Options", "GameSpeed", _OwnGameSpeed), 0, MAX_SPEED_SETTING - 1);
	GameSpeed = _OwnGameSpeed;
	DebugString("GameSpeed = %d\n", GameSpeed);

	Difficulty = ConfigINI.Get_Int("Options", "Difficulty", Difficulty);
	Difficulty = std::min(Difficulty, (int)DIFF_COUNT - 1);
	Difficulty = std::max(Difficulty, 0);
	DebugString("Difficulty = %d\n", Difficulty);

	ScrollMethod = ConfigINI.Get_Int("Options", "ScrollMethod", ScrollMethod);
	DebugString("ScrollMethod = %d\n", ScrollMethod);

	ScrollRate = ConfigINI.Get_Int("Options", "ScrollRate", ScrollRate);
	DebugString("ScrollRate = %d\n", ScrollRate);

	AutoScroll = ConfigINI.Get_Bool("Options", "AutoScroll", AutoScroll);
	DebugString("AutoScroll is %s\n", AutoScroll == true ? "ON" : "OFF");

	DisableEdgeScrolling = ConfigINI.Get_Bool("Options", "DisableEdgeScrolling", DisableEdgeScrolling);
	DebugString("Edge scrolling is %s\n", DisableEdgeScrolling == true ? "OFF" : "ON");

	CameraZoom = ConfigINI.Get_Bool("Options", "CameraZoom", CameraZoom);
	CameraZoomStart = std::clamp(ConfigINI.Get_Int("Options", "CameraZoomStart", CameraZoomStart), 0, 4);

	ClickScheme = ConfigINI.Get_Int("Options", "ClickScheme", ClickScheme);
	if (ClickScheme != CLICK_SCHEME_MODERN) {
		ClickScheme = CLICK_SCHEME_CLASSIC;
	}
	DamagedHealthBars = ConfigINI.Get_Bool("Options", "DamagedHealthBars", DamagedHealthBars);
	HdUnitIndicators = ConfigINI.Get_Bool("Options", "HdUnitIndicators", HdUnitIndicators);
	UnitIndicatorStyle = std::clamp(ConfigINI.Get_Int("Options", "UnitIndicatorStyle", UnitIndicatorStyle), 0, 3);
	CampaignBuildQueues = ConfigINI.Get_Bool("Options", "CampaignBuildQueues", CampaignBuildQueues);
	FirestormMissionMap = ConfigINI.Get_Bool("Options", "FirestormMissionMap", FirestormMissionMap);
	ShowKeyHints = ConfigINI.Get_Bool("Options", "ShowKeyHints", ShowKeyHints);
	AutoAssignUpgrades = ConfigINI.Get_Bool("Options", "AutoAssignUpgrades", AutoAssignUpgrades);
	RememberHabits = ConfigINI.Get_Bool("Options", "RememberHabits", RememberHabits);
	AIChatter = ConfigINI.Get_Bool("Options", "AIChatter", AIChatter);
	CheatFlags = 0;
	for (int index = 0; index < CHEAT_KEY_COUNT; index++) {
		if (ConfigINI.Get_Bool("Cheats", CheatKeys[index].Key, false)) {
			CheatFlags |= CheatKeys[index].Flag;
		}
	}

	DetailLevel = ConfigINI.Get_Int("Options", "DetailLevel", DetailLevel);
	DetailLevel = std::min(DetailLevel, 2);
	DetailLevel = std::max(DetailLevel, 0);
	DebugString("DetailLevel = %d\n", DetailLevel);

	IsSidebarOnRight = true;
	DebugString("SideBar on %s\n", IsSidebarOnRight == true ? "RIGHT" : "LEFT");

	SidebarCameoText = ConfigINI.Get_Bool("Options", "SidebarCameoText", SidebarCameoText);
	DebugString("Sidebar Text is %s\n", SidebarCameoText == true ? "ON" : "OFF");

	ActionLines = ConfigINI.Get_Bool("Options", "UnitActionLines", ActionLines);
	DebugString("ActionLines are %s\n", ActionLines == true ? "ON" : "OFF");
	TargetLasers = ConfigINI.Get_Bool("Options", "TargetLasers", TargetLasers);

	BoxSelectSkipsHarvesters = ConfigINI.Get_Bool("Options", "BoxSelectSkipsHarvesters", BoxSelectSkipsHarvesters);
	FilterBandBoxSelection = ConfigINI.Get_Bool("Options", "FilterBandBoxSelection", FilterBandBoxSelection);
	ShowSuperTimers = ConfigINI.Get_Bool("Options", "ShowSuperTimers", ShowSuperTimers);
	MovePreview = ConfigINI.Get_Bool("Options", "MovePreview", MovePreview);
	HoldKeyboard = ConfigINI.Get_Bool("Options", "HoldKeyboard", HoldKeyboard);

	ToolTips = ConfigINI.Get_Bool("Options", "ToolTips", ToolTips);
	SubtitleMode = EvaRegistry::Parse_Subtitle_Mode(ConfigINI.Get_String("Options", "SubtitleMode", EvaRegistry::Format_Subtitle_Mode(SubtitleMode)).c_str());
	DebugString("ToolTips are %s\n", ToolTips == true ? "ON" : "OFF");

	TextBackgroundColor = ConfigINI.Get_Int("Options", "TextBackgroundColor", TextBackgroundColor);
	DebugString("TextBackgroundColor = %d\n", TextBackgroundColor);

	// A file from before the setting existed has only the interval in frames: it is kept as
	// minutes, and an interval of nothing means the player had switched saving off.
	AutoSave = ConfigINI.Get_Bool("Options", "AutoSave", AutoSave);
	MenuScanlines = ConfigINI.Get_Bool("Options", "MenuScanlines", MenuScanlines);
	HoloShell = ConfigINI.Get_Bool("Options", "HoloShell", HoloShell);
	ShellTheme = std::clamp(ConfigINI.Get_Int("Options", "ShellTheme", ShellTheme), 0, 3);
	MenuNoise = ConfigINI.Get_Bool("Options", "MenuNoise", MenuNoise);
	SkipIntro = ConfigINI.Get_Bool("Options", "SkipIntro", SkipIntro);
	AutoSaveMinutes = ConfigINI.Get_Int("Options", "AutoSaveMinutes", AutoSaveMinutes);
	if (!ConfigINI.Is_Present("Options", "AutoSaveMinutes") && ConfigINI.Is_Present("Options", "AutoSaveInterval")) {
		int legacy = ConfigINI.Get_Int("Options", "AutoSaveInterval", 0);
		if (legacy > 0) {
			AutoSaveMinutes = (legacy + AUTOSAVE_FRAMES_PER_MINUTE / 2) / AUTOSAVE_FRAMES_PER_MINUTE;
		} else if (!ConfigINI.Is_Present("Options", "AutoSave")) {
			AutoSave = false;
		}
	}
	AutoSaveMinutes = std::clamp(AutoSaveMinutes, 1, 60);
	AutoSaveCount = std::clamp(ConfigINI.Get_Int("Options", "AutoSaveCount", AutoSaveCount), 0, 9);
	AutoSaveInSkirmish = ConfigINI.Get_Bool("Options", "AutoSaveInSkirmish", AutoSaveInSkirmish);
	SaveManager.Autosave.Set_Slot_Count(AutoSaveCount);
	AutoSaveInterval = AutoSave ? AutoSaveMinutes * AUTOSAVE_FRAMES_PER_MINUTE : 0;
	DebugString("AutoSave = %d, every %d minutes, count %d, skirmish %d\n", AutoSave ? 1 : 0, AutoSaveMinutes, AutoSaveCount, AutoSaveInSkirmish ? 1 : 0);

	ScreenWidth = ConfigINI.Get_Int("Video", "ScreenWidth", ScreenWidth);
	ScreenHeight = ConfigINI.Get_Int("Video", "ScreenHeight", ScreenHeight);
	DebugString("Resolution = %d X %d\n", ScreenWidth, ScreenHeight);

	StretchMovies = ConfigINI.Get_Bool("Video", "StretchMovies", StretchMovies);
	DebugString("StretchMovies is %s\n", StretchMovies == true ? "ON" : "OFF");

	{
		char name[32];
		ConfigINI.Get_String("Video", "MovieFilter", (char *)MovieView::Filter_Name(MovieFilter), name, sizeof(name));
		MovieFilter = MovieView::Filter_From_Name(name, MovieFilter);
		ConfigINI.Get_String("Video", "MovieShape", (char *)MovieView::Shape_Name(MovieShape), name, sizeof(name));
		MovieShape = MovieView::Shape_From_Name(name, MovieShape);
		if (ConfigINI.Is_Present("Video", "MovieShape")) {
			StretchMovies = true;
		}
		DebugString("MovieFilter is %s, MovieShape is %s\n", MovieView::Filter_Name(MovieFilter), MovieView::Shape_Name(MovieShape));
	}

	IntegerScaling = ConfigINI.Get_Bool("Video", "IntegerScaling", IntegerScaling);

	char scalename[32];
	ConfigINI.Get_String("Video", "ScaleMode", (char *)Scale_Mode_Name(ScaleMode), scalename, sizeof(scalename));
	ScaleMode = Scale_Mode_From_Name(scalename, ScaleMode);
	DebugString("ScaleMode is %d, IntegerScaling is %s\n", ScaleMode, IntegerScaling == true ? "ON" : "OFF");

	IsoSort = ConfigINI.Get_Bool("Video", "IsoSort", IsoSort);
	ShowHiddenObjects = ConfigINI.Get_Bool("Video", "ShowHiddenObjects", ShowHiddenObjects);
	BurrowTrail = ConfigINI.Get_Bool("Video", "BurrowTrail", BurrowTrail);
	BuildingNightLights = ConfigINI.Get_Bool("Video", "BuildingNightLights", BuildingNightLights);
	EmergencyFlares = ConfigINI.Get_Bool("Video", "EmergencyFlares", EmergencyFlares);
	HeadlightBeams = ConfigINI.Get_Bool("Video", "HeadlightBeams", HeadlightBeams);
	SmoothStructureAnims = ConfigINI.Get_Bool("Video", "SmoothStructureAnims", SmoothStructureAnims);
	SoftTerrain = ConfigINI.Get_Bool("Video", "SoftTerrain", SoftTerrain);
	GroundVariation = ConfigINI.Get_Bool("Video", "GroundVariation", GroundVariation);
	GrassBlades = ConfigINI.Get_Bool("Video", "GrassBlades", GrassBlades);
	{
		char crowd_buf[16];
		ConfigINI.Get_String("Video", "CrowdDensity", CrowdMath::Density_Name(CrowdDensity), crowd_buf, sizeof(crowd_buf));
		CrowdDensity = static_cast<int>(CrowdMath::Density_From_Name(crowd_buf));
	}
	{
		char track_buf[16];
		ConfigINI.Get_String("Video", "TrackQuality", TrackMath::Quality_Name(TrackQuality), track_buf, sizeof(track_buf));
		TrackQuality = TrackMath::Quality_From_Name(track_buf);
	}
	HdArtwork = ConfigINI.Get_Bool("Video", "HdArtwork", HdArtwork);
	Cliffs3D = ConfigINI.Get_Bool("Video", "Cliffs3D", Cliffs3D);
	HdArtwork = true;
	GarrisonArt = ConfigINI.Get_Bool("Video", "GarrisonArt", GarrisonArt);
	ZoomDetail = ConfigINI.Get_Bool("Video", "ZoomDetail", ZoomDetail);
	Reflections = ConfigINI.Get_Bool("Video", "Reflections", Reflections);
	WaterDepthStrength = std::clamp(static_cast<float>(ConfigINI.Get_Float("Video", "WaterDepthStrength", WaterDepthStrength)), 0.0f, 1.0f);
	WaterDisplacement = ConfigINI.Get_Bool("Video", "WaterDisplacement", WaterDisplacement);
	EdgeScenery = ConfigINI.Get_Bool("Video", "EdgeScenery", EdgeScenery);
	DamageDetail = ConfigINI.Get_Bool("Video", "DamageDetail", DamageDetail);
	BuildingCollapse = ConfigINI.Get_Bool("Video", "BuildingCollapse", BuildingCollapse);
	{
		char style[16];
		ConfigINI.Get_String("Video", "CollapseStyle", "Crush", style, sizeof(style));
		CollapseStyle = _stricmp(style, "Classic") == 0 ? 0 : (_stricmp(style, "Fall") == 0 ? 2 : 1);
	}
	VehicleDestruction = ConfigINI.Get_Bool("Video", "VehicleDestruction", VehicleDestruction);
	InfantryRagdolls = ConfigINI.Get_Bool("Video", "InfantryRagdolls", InfantryRagdolls);
	{
		char sparks[16];
		ConfigINI.Get_String("Video", "ImpactSparks", "Normal", sparks, sizeof(sparks));
		ImpactSparks = _stricmp(sparks, "Off") == 0 ? 0 : (_stricmp(sparks, "Strong") == 0 ? 2 : 1);
	}
	Vehicle3D = ConfigINI.Get_Bool("Video", "Vehicle3D", Vehicle3D);
	Building3D = ConfigINI.Get_Bool("Video", "Building3D", Building3D);
	Vehicle3D = true;
	Building3D = true;
	{
		// Only a name is a choice: the number in older files is the default of its day, saved with everything else.
		char gait[16];
		ConfigINI.Get_String("Video", "Vehicle3DGait", "Classic", gait, sizeof(gait));
		Vehicle3DGait = GpuMeshPose::GAIT_CLASSIC;
		for (int style = 0; style < GpuMeshPose::GAIT_TITAN_COUNT; ++style) {
			if (_stricmp(gait, GpuMeshPose::GAITS[style].Name) == 0) {
				Vehicle3DGait = style;
			}
		}
	}
	SmoothTurning = ConfigINI.Get_Bool("Video", "SmoothTurning", SmoothTurning);
	{
		char idle[16];
		ConfigINI.Get_String("Video", "VehicleIdleAnimations", "All", idle, sizeof(idle));
		VehicleIdleAnimations = _stricmp(idle, "Off") == 0 ? 0 : (_stricmp(idle, "Subtle") == 0 ? 1 : 2);
	}
	GodRays = false;
	LowPowerInterference = ConfigINI.Get_Bool("Video", "LowPowerInterference", LowPowerInterference);
	{
		char aa_buf[32];
		ConfigINI.Get_String("Video", "AntiAliasMode", AA3D::Format_AntiAlias(AA3D::Clamp_AntiAlias(AA3DOptions.AntiAliasMode)), aa_buf, sizeof(aa_buf));
		AA3DOptions.AntiAliasMode = static_cast<int>(AA3D::Parse_AntiAlias(aa_buf, AA3D::DEFAULT_AA_MODE));

		char aniso_buf[32];
		ConfigINI.Get_String("Video", "AnisoMode", AA3D::Format_Aniso(AA3D::Clamp_Aniso(AA3DOptions.AnisoMode)), aniso_buf, sizeof(aniso_buf));
		AA3DOptions.AnisoMode = static_cast<int>(AA3D::Parse_Aniso(aniso_buf, AA3D::DEFAULT_ANISO_MODE));

		char ssaa_buf[32];
		ConfigINI.Get_String("Video", "WorldSsaaMode", AA3D::Format_WorldSsaa(AA3D::Clamp_WorldSsaa(AA3DOptions.WorldSsaaMode)), ssaa_buf, sizeof(ssaa_buf));
		AA3DOptions.WorldSsaaMode = static_cast<int>(AA3D::Parse_WorldSsaa(ssaa_buf, AA3D::DEFAULT_WORLD_SSAA_MODE));

		char density_buf[32];
		ConfigINI.Get_String("Video", "SceneDensity", AA3D::Format_SceneDensity(AA3D::Clamp_SceneDensity(AA3DOptions.SceneDensity)), density_buf, sizeof(density_buf));
		AA3DOptions.SceneDensity = static_cast<int>(AA3D::Parse_SceneDensity(density_buf, AA3D::DEFAULT_SCENE_DENSITY));

		char sharp_def[16];
		std::snprintf(sharp_def, sizeof(sharp_def), "%d", AA3D::Clamp_Sharpen(AA3DOptions.Sharpen3D));
		char sharp_buf[32];
		ConfigINI.Get_String("Video", "Sharpen3D", sharp_def, sharp_buf, sizeof(sharp_buf));
		AA3DOptions.Sharpen3D = AA3D::Parse_Sharpen3D(sharp_buf, AA3D::DEFAULT_SHARPEN_3D);
	}

	Reset_Modifier_Keys();
	auto read_mod = [](char const * key, KeyNumType & k1, KeyNumType & k2) {
		int const raw = ConfigINI.Get_Int("Modifiers", key, (int)k1);
		ModKeys::Apply_Entry(raw, k1, k2);
	};
	read_mod("ForceMove", KeyForceMove1, KeyForceMove2);
	read_mod("ForceAttack", KeyForceAttack1, KeyForceAttack2);
	read_mod("Select", KeySelect1, KeySelect2);
	read_mod("QueueMove", KeyQueueMove1, KeyQueueMove2);

	// A negative size was the old row's Classic, which also hid the vector pointers; read it as Auto.
	CursorScale = std::clamp(ConfigINI.Get_Int("Video", "CursorScale", CursorScale), 0, 8);
	VectorCursor = ConfigINI.Get_Bool("Video", "VectorCursor", VectorCursor);

	RenderFPS = ConfigINI.Get_Int("Video", "RenderFPS", RenderFPS);
	DebugString("RenderFPS = %d%s\n", RenderFPS, RenderFPS <= 0 ? " (display refresh rate)" : "");

	HdrOutput = std::clamp(ConfigINI.Get_Int("Video", "HdrOutput", HdrOutput), 0, 2);
	HdrPaperWhite = std::clamp(ConfigINI.Get_Int("Video", "HdrPaperWhite", HdrPaperWhite), 0, 1000);
	HdrPeakBrightness = std::clamp(ConfigINI.Get_Int("Video", "HdrPeakBrightness", HdrPeakBrightness), -1, 10000);

	ShroudFeatherWidth = std::clamp(static_cast<float>(ConfigINI.Get_Float("Video", "ShroudFeatherWidth", ShroudFeatherWidth)), MapBounds::SHROUD_FEATHER_MIN, MapBounds::SHROUD_FEATHER_MAX);
	ShroudBorderWidth = ConfigINI.Get_Float("Video", "ShroudBorderWidth", ShroudBorderWidth);
	ShroudHaze = ConfigINI.Get_Float("Video", "ShroudHaze", ShroudHaze);
	ShroudDebugOverlay = ConfigINI.Get_Bool("Video", "ShroudDebugOverlay", ShroudDebugOverlay);
	DevOptions.Load(ConfigINI);		// Before the shroud is configured: its softness scale applies there.
	ShroudFX_Configure(ShroudFeatherWidth, ShroudBorderWidth, ShroudHaze);
	ShroudFX_Set_Debug_Overlay(ShroudDebugOverlay);

	Set_Sound_Volume(ConfigINI.Get_Float("Audio", "SoundVolume", SoundVolume), false);
	Set_Voice_Volume(ConfigINI.Get_Float("Audio", "VoiceVolume", VoiceVolume), false);
	Set_Score_Volume(ConfigINI.Get_Float("Audio", "ScoreVolume", ScoreVolume), false);

	Set_Repeat(ConfigINI.Get_Bool("Audio", "IsScoreRepeat", IsScoreRepeat));
	Set_Repeat_Mode(ConfigINI.Get_Int("Audio", "ScoreRepeatMode", ScoreRepeatMode));
	Set_Shuffle(ConfigINI.Get_Bool("Audio", "IsScoreShuffle", IsScoreShuffle));
	Set_Score_Fade(ConfigINI.Get_Bool("Audio", "IsScoreFade", IsScoreFade));
	IsAmbient = ConfigINI.Get_Bool("Audio", "IsAmbient", IsAmbient);
	IsExtendedAnnouncer = ConfigINI.Get_Bool("Audio", "ExtendedAnnouncer", IsExtendedAnnouncer);
	IsAnnouncerDuck = ConfigINI.Get_Bool("Audio", "AnnouncerDuck", IsAnnouncerDuck);
	AnnouncerDuckAmount = std::clamp((float)ConfigINI.Get_Float("Audio", "AnnouncerDuckAmount", AnnouncerDuckAmount), 0.0f, 1.0f);
	IsExtendedUnitVoices = ConfigINI.Get_Bool("Audio", "ExtendedUnitVoices", IsExtendedUnitVoices);
	IsIdleChatter = ConfigINI.Get_Bool("Audio", "IdleChatter", IsIdleChatter);
	ChatterVolume = std::clamp((float)ConfigINI.Get_Float("Audio", "ChatterVolume", ChatterVolume), 0.0f, 1.0f);
	IsBuildingSelectSounds = ConfigINI.Get_Bool("Audio", "BuildingSelectSounds", IsBuildingSelectSounds);
	IsIonStormRadio = ConfigINI.Get_Bool("Audio", "IonStormInterference", IsIonStormRadio);
	AmbientVolume =std::clamp((float)ConfigINI.Get_Float("Audio", "AmbientVolume", AmbientVolume), 0.0f, 1.0f);
	AmbientVehicles = std::clamp((float)ConfigINI.Get_Float("Audio", "AmbientVehicles", AmbientVehicles), 0.0f, 1.0f);
	AmbientInfantry = std::clamp((float)ConfigINI.Get_Float("Audio", "AmbientInfantry", AmbientInfantry), 0.0f, 1.0f);
	AmbientAircraft = std::clamp((float)ConfigINI.Get_Float("Audio", "AmbientAircraft", AmbientAircraft), 0.0f, 1.0f);
	AmbientWeather = std::clamp((float)ConfigINI.Get_Float("Audio", "AmbientWeather", AmbientWeather), 0.0f, 1.0f);
	AmbientBase = std::clamp((float)ConfigINI.Get_Float("Audio", "AmbientBase", AmbientBase), 0.0f, 1.0f);
	AmbientEnvironment = std::clamp((float)ConfigINI.Get_Float("Audio", "AmbientEnvironment", AmbientEnvironment), 0.0f, 1.0f);
	EffectsWeapons = std::clamp((float)ConfigINI.Get_Float("Audio", "EffectsWeapons", EffectsWeapons), 0.0f, 1.0f);
	EffectsExplosions = std::clamp((float)ConfigINI.Get_Float("Audio", "EffectsExplosions", EffectsExplosions), 0.0f, 1.0f);
	EffectsOther = std::clamp((float)ConfigINI.Get_Float("Audio", "EffectsOther", EffectsOther), 0.0f, 1.0f);
	EffectsIncome = std::clamp((float)ConfigINI.Get_Float("Audio", "EffectsIncome", EffectsIncome), 0.0f, 1.0f);
	AudioMixPreset = std::clamp(ConfigINI.Get_Int("Audio", "AudioMixPreset", AudioMixPreset), 0, 3);
	ClassicMusicEnhance = std::clamp(ConfigINI.Get_Int("Audio", "ClassicMusicEnhance", ClassicMusicEnhance), 0, static_cast<int>(AudioDsp::CLASSIC_MUSIC_COUNT) - 1);
	IsDynamicMusic = ConfigINI.Get_Bool("Audio", "DynamicMusic", IsDynamicMusic);
	IsAcousticReverb = ConfigINI.Get_Bool("Audio", "AcousticReverb", IsAcousticReverb);
	IsSuperweaponConcussion = ConfigINI.Get_Bool("Audio", "SuperweaponConcussion", IsSuperweaponConcussion);
	IsHeadphoneCrossfeed = ConfigINI.Get_Bool("Audio", "HeadphoneCrossfeed", IsHeadphoneCrossfeed);
	IsFoleyDestruction = ConfigINI.Get_Bool("Audio", "FoleyDestruction", IsFoleyDestruction);
	IsRadioVoiceFilter = ConfigINI.Get_Bool("Audio", "RadioVoiceFilter", IsRadioVoiceFilter);
	IsSpatialCommandVoices = ConfigINI.Get_Bool("Audio", "SpatialCommandVoices", IsSpatialCommandVoices);
	IsDiegeticUiAudio = ConfigINI.Get_Bool("Audio", "DiegeticUiAudio", IsDiegeticUiAudio);

	DisabledThemes.clear();
	int playlist_count = ConfigINI.Entry_Count("MusicPlaylist");
	for (int i = 0; i < playlist_count; i++) {
		char const * entry = ConfigINI.Get_Entry("MusicPlaylist", i);
		if (entry != NULL && !ConfigINI.Get_Bool("MusicPlaylist", entry, true)) {
			DisabledThemes.insert(Normalize_Theme_Key(entry));
		}
	}

	SoundLatency = ConfigINI.Get_Int("Audio", "SoundLatency", SoundLatency);
	DebugString("Emulated sound card latency default = %d\n", SoundLatency);

	CaptureOptions.CopyToClipboard = ConfigINI.Get_Bool("Capture", "CopyToClipboard", CaptureOptions.CopyToClipboard);
	int const default_clip_quality = ClipPacing::Default_Quality(ClipEncoder_Probe_Hardware_H264());
	int const loaded_clip_quality = ConfigINI.Get_Int("Capture", "ClipQuality", default_clip_quality);
	CaptureOptions.ClipQuality = std::clamp(loaded_clip_quality, 0, static_cast<int>(ClipPacing::CLIP_QUALITY_COUNT) - 1);
	CaptureOptions.IncludeGameAudio = ConfigINI.Get_Bool("Capture", "IncludeGameAudio", CaptureOptions.IncludeGameAudio);
	CaptureOptions.ReplayBufferSeconds = ClipRing::Sanitize_Buffer_Seconds(ConfigINI.Get_Int("Capture", "ReplayBufferSeconds", 0));

	PerfMonOptions.Mode = PerfMonMath::Clamp_Mode(ConfigINI.Get_Int("Monitor", "Mode", PerfMonOptions.Mode));
	PerfMonOptions.Corner = PerfMonMath::Clamp_Corner(ConfigINI.Get_Int("Monitor", "Corner", PerfMonOptions.Corner));
	PerfMonOptions.Opacity = PerfMonMath::Clamp_Opacity(ConfigINI.Get_Int("Monitor", "Opacity", PerfMonOptions.Opacity));
	PerfMonOptions.Scale = PerfMonMath::Clamp_Scale(ConfigINI.Get_Int("Monitor", "Scale", PerfMonOptions.Scale));
	PerfMonOptions.AutoLog = ConfigINI.Get_Bool("Monitor", "AutoLog", PerfMonOptions.AutoLog);
	PerfMonOptions.SpikeThresholdMs = PerfMonMath::Clamp_Spike_Threshold(ConfigINI.Get_Int("Monitor", "SpikeThresholdMs", PerfMonOptions.SpikeThresholdMs));

	DebugString("--------- Complete -------------------------------\n");

	AccessOptions.Load(ConfigINI);
	QuickReplies.Load(ConfigINI);
	UpdateConfig::Load_User_Ini(ConfigINI);
	CutscenePath::Load_User_Ini(ConfigINI);
	CutscenePath::Reload_External_Movies();
	Map.Toggle_Cameo_Text(SidebarCameoText);
	TechnoClass::Set_Action_Lines(ActionLines);
	Backend_Set_AA3D(AA3DOptions.AntiAliasMode, AA3DOptions.AnisoMode, AA3DOptions.Sharpen3D);
	Backend_Set_Scene_Density(AA3DOptions.SceneDensity);
	GpuMesh_Set_Aniso_Mode(AA3DOptions.AnisoMode);
	AudioEngine::Set_Classic_Music_Enhance(static_cast<AudioDsp::ClassicMusicMode>(ClassicMusicEnhance));
	PerfMon::Apply_Options();
}


/***********************************************************************************************
 * OptionsClass::Save_Settings -- writes options settings to the INI file                      *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      none.                                                                                  *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      none.                                                                                  *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   02/14/1995 BR : Created.                                                                  *
 *   07/03/1996 JLB : Revamped and tightened up.                                               *
 *   07/30/1996 JLB : Handles hotkeys.                                                         *
 *=============================================================================================*/
void OptionsClass::Save_Settings (void)
{
	if (ModeMaps::Is_Worker()) return;
	CCFileClass file(CONFIG_FILE_NAME);

	DebugString("Saving game settings\n");

	/*
	**	Save Options settings
	*/
	ConfigINI.Put_Int("Options", "GameSpeed", _OwnGameSpeed);
	ConfigINI.Put_Int("Options", "Difficulty", Difficulty);
	ConfigINI.Put_Int("Options", "ScrollMethod", ScrollMethod);
	ConfigINI.Put_Int("Options", "ScrollRate", ScrollRate);
	ConfigINI.Put_Bool("Options", "AutoScroll", AutoScroll);
	ConfigINI.Put_Bool("Options", "DisableEdgeScrolling", DisableEdgeScrolling);
	ConfigINI.Put_Bool("Options", "CameraZoom", CameraZoom);
	ConfigINI.Put_Int("Options", "CameraZoomStart", CameraZoomStart);
	ConfigINI.Put_Int("Options", "ClickScheme", ClickScheme);
	ConfigINI.Put_Bool("Options", "DamagedHealthBars", DamagedHealthBars);
	ConfigINI.Put_Bool("Options", "HdUnitIndicators", HdUnitIndicators);
	ConfigINI.Put_Int("Options", "UnitIndicatorStyle", UnitIndicatorStyle);
	ConfigINI.Put_Bool("Options", "CampaignBuildQueues", CampaignBuildQueues);
	ConfigINI.Put_Bool("Options", "FirestormMissionMap", FirestormMissionMap);
	ConfigINI.Put_Bool("Options", "ShowKeyHints", ShowKeyHints);
	ConfigINI.Put_Bool("Options", "AutoAssignUpgrades", AutoAssignUpgrades);
	ConfigINI.Put_Bool("Options", "RememberHabits", RememberHabits);
	ConfigINI.Put_Bool("Options", "AIChatter", AIChatter);
	for (int index = 0; index < CHEAT_KEY_COUNT; index++) {
		ConfigINI.Put_Bool("Cheats", CheatKeys[index].Key, (CheatFlags & CheatKeys[index].Flag) != 0);
	}
	ConfigINI.Put_Int("Options", "DetailLevel", DetailLevel);
	ConfigINI.Put_Bool("Options", "SidebarCameoText", SidebarCameoText);
	ConfigINI.Put_Bool("Options", "UnitActionLines", ActionLines);
	ConfigINI.Put_Bool("Options", "TargetLasers", TargetLasers);
	ConfigINI.Put_Bool("Options", "BoxSelectSkipsHarvesters", BoxSelectSkipsHarvesters);
	ConfigINI.Put_Bool("Options", "FilterBandBoxSelection", FilterBandBoxSelection);
	ConfigINI.Put_Bool("Options", "ShowSuperTimers", ShowSuperTimers);
	ConfigINI.Put_Bool("Options", "MovePreview", MovePreview);
	ConfigINI.Put_Bool("Options", "HoldKeyboard", HoldKeyboard);
	ConfigINI.Put_Bool("Options", "ToolTips", ToolTips);
	ConfigINI.Put_String("Options", "SubtitleMode", EvaRegistry::Format_Subtitle_Mode(SubtitleMode));
	ConfigINI.Put_Int("Options", "TextBackgroundColor", TextBackgroundColor);
	ConfigINI.Put_Bool("Options", "AutoSave", AutoSave);
	ConfigINI.Put_Bool("Options", "MenuScanlines", MenuScanlines);
	ConfigINI.Put_Bool("Options", "HoloShell", HoloShell);
	ConfigINI.Put_Int("Options", "ShellTheme", ShellTheme);
	ConfigINI.Put_Bool("Options", "MenuNoise", MenuNoise);
	ConfigINI.Put_Bool("Options", "SkipIntro", SkipIntro);
	ConfigINI.Put_Int("Options", "AutoSaveMinutes", AutoSaveMinutes);
	ConfigINI.Put_Int("Options", "AutoSaveCount", AutoSaveCount);
	ConfigINI.Put_Bool("Options", "AutoSaveInSkirmish", AutoSaveInSkirmish);
	ConfigINI.Put_Int("Video", "ScreenWidth", ScreenWidth);
	ConfigINI.Put_Int("Video", "ScreenHeight", ScreenHeight);
	ConfigINI.Put_Bool("Video", "StretchMovies", StretchMovies);
	ConfigINI.Put_String("Video", "MovieFilter", (char *)MovieView::Filter_Name(MovieFilter));
	ConfigINI.Put_String("Video", "MovieShape", (char *)MovieView::Shape_Name(MovieShape));
	ConfigINI.Put_Bool("Video", "Fullscreen", Fullscreen);
	ConfigINI.Put_Int("Video", "WindowWidth", WindowWidth);
	ConfigINI.Put_Int("Video", "WindowHeight", WindowHeight);
	ConfigINI.Put_String("Video", "ScaleMode", (char *)Scale_Mode_Name(ScaleMode));
	ConfigINI.Put_Bool("Video", "IntegerScaling", IntegerScaling);
	ConfigINI.Put_Bool("Video", "VSync", VSync);
	ConfigINI.Put_Bool("Video", "IsoSort", IsoSort);
	ConfigINI.Put_Bool("Video", "ShowHiddenObjects", ShowHiddenObjects);
	ConfigINI.Put_Bool("Video", "BurrowTrail", BurrowTrail);
	ConfigINI.Put_Bool("Video", "BuildingNightLights", BuildingNightLights);
	ConfigINI.Put_Bool("Video", "EmergencyFlares", EmergencyFlares);
	ConfigINI.Put_Bool("Video", "HeadlightBeams", HeadlightBeams);
	ConfigINI.Put_Bool("Video", "SmoothStructureAnims", SmoothStructureAnims);
	ConfigINI.Put_Bool("Video", "SoftTerrain", SoftTerrain);
	ConfigINI.Put_Bool("Video", "GroundVariation", GroundVariation);
	ConfigINI.Put_Bool("Video", "GrassBlades", GrassBlades);
	ConfigINI.Put_String("Video", "CrowdDensity", CrowdMath::Density_Name(CrowdDensity));
	ConfigINI.Put_String("Video", "TrackQuality", TrackMath::Quality_Name(TrackQuality));
	ConfigINI.Put_Bool("Video", "GarrisonArt", GarrisonArt);
	ConfigINI.Put_Bool("Video", "ZoomDetail", ZoomDetail);
	ConfigINI.Put_Bool("Video", "Reflections", Reflections);
	ConfigINI.Put_Bool("Video", "WaterDisplacement", WaterDisplacement);
	ConfigINI.Put_Bool("Video", "EdgeScenery", EdgeScenery);
	ConfigINI.Put_Bool("Video", "DamageDetail", DamageDetail);
	ConfigINI.Put_Bool("Video", "BuildingCollapse", BuildingCollapse);
	ConfigINI.Put_String("Video", "CollapseStyle", CollapseStyle <= 0 ? "Classic" : (CollapseStyle == 2 ? "Fall" : "Crush"));
	ConfigINI.Put_Bool("Video", "VehicleDestruction", VehicleDestruction);
	ConfigINI.Put_Bool("Video", "InfantryRagdolls", InfantryRagdolls);
	ConfigINI.Put_String("Video", "ImpactSparks", ImpactSparks <= 0 ? "Off" : (ImpactSparks == 1 ? "Normal" : "Strong"));
	ConfigINI.Put_String("Video", "Vehicle3DGait", GpuMeshPose::Gait_Style(Vehicle3DGait).Name);
	ConfigINI.Put_Bool("Video", "SmoothTurning", SmoothTurning);
	ConfigINI.Put_String("Video", "VehicleIdleAnimations", VehicleIdleAnimations <= 0 ? "Off" : (VehicleIdleAnimations == 1 ? "Subtle" : "All"));
	ConfigINI.Put_Bool("Video", "LowPowerInterference", LowPowerInterference);
	ConfigINI.Put_String("Video", "AntiAliasMode", AA3D::Format_AntiAlias(AA3D::Clamp_AntiAlias(AA3DOptions.AntiAliasMode)));
	ConfigINI.Put_String("Video", "AnisoMode", AA3D::Format_Aniso(AA3D::Clamp_Aniso(AA3DOptions.AnisoMode)));
	ConfigINI.Put_String("Video", "WorldSsaaMode", AA3D::Format_WorldSsaa(AA3D::Clamp_WorldSsaa(AA3DOptions.WorldSsaaMode)));
	ConfigINI.Put_String("Video", "SceneDensity", AA3D::Format_SceneDensity(AA3D::Clamp_SceneDensity(AA3DOptions.SceneDensity)));
	ConfigINI.Put_Int("Video", "Sharpen3D", AA3D::Clamp_Sharpen(AA3DOptions.Sharpen3D));
	ConfigINI.Put_Int("Modifiers", "ForceMove", (int)KeyForceMove1);
	ConfigINI.Put_Int("Modifiers", "ForceAttack", (int)KeyForceAttack1);
	ConfigINI.Put_Int("Modifiers", "Select", (int)KeySelect1);
	ConfigINI.Put_Int("Modifiers", "QueueMove", (int)KeyQueueMove1);
	ConfigINI.Put_Int("Video", "Renderer", Renderer);
	ConfigINI.Put_Int("Video", "CursorScale", CursorScale);
	ConfigINI.Put_Bool("Video", "VectorCursor", VectorCursor);
	ConfigINI.Put_Int("Video", "RenderFPS", RenderFPS);
	ConfigINI.Put_Int("Video", "HdrOutput", HdrOutput);
	ConfigINI.Put_Int("Video", "HdrPaperWhite", HdrPaperWhite);
	ConfigINI.Put_Int("Video", "HdrPeakBrightness", HdrPeakBrightness);
	ShroudDebugOverlay = ShroudFX_Debug_Overlay_Enabled();
	ConfigINI.Put_Float("Video", "ShroudFeatherWidth", ShroudFeatherWidth);
	ConfigINI.Put_Float("Video", "ShroudBorderWidth", ShroudBorderWidth);
	ConfigINI.Put_Float("Video", "ShroudHaze", ShroudHaze);
	ConfigINI.Put_Bool("Video", "ShroudDebugOverlay", ShroudDebugOverlay);
	ConfigINI.Put_Float("Audio", "SoundVolume", SoundVolume);
	ConfigINI.Put_Float("Audio", "VoiceVolume", VoiceVolume);
	ConfigINI.Put_Float("Audio", "ScoreVolume", ScoreVolume);
	ConfigINI.Put_Bool("Audio", "IsScoreRepeat", IsScoreRepeat);
	ConfigINI.Put_Int("Audio", "ScoreRepeatMode", ScoreRepeatMode);
	ConfigINI.Put_Bool("Audio", "IsScoreShuffle", IsScoreShuffle);
	ConfigINI.Put_Bool("Audio", "IsScoreFade", IsScoreFade);
	ConfigINI.Put_Bool("Audio", "IsAmbient", IsAmbient);
	ConfigINI.Put_Bool("Audio", "ExtendedAnnouncer", IsExtendedAnnouncer);
	ConfigINI.Put_Bool("Audio", "AnnouncerDuck", IsAnnouncerDuck);
	ConfigINI.Put_Float("Audio", "AnnouncerDuckAmount", AnnouncerDuckAmount);
	ConfigINI.Put_Bool("Audio", "ExtendedUnitVoices", IsExtendedUnitVoices);
	ConfigINI.Put_Bool("Audio", "IdleChatter", IsIdleChatter);
	ConfigINI.Put_Float("Audio", "ChatterVolume", ChatterVolume);
	ConfigINI.Put_Bool("Audio", "BuildingSelectSounds", IsBuildingSelectSounds);
	ConfigINI.Put_Bool("Audio", "IonStormInterference", IsIonStormRadio);
	ConfigINI.Put_Float("Audio", "AmbientVolume", AmbientVolume);
	ConfigINI.Put_Float("Audio", "AmbientVehicles", AmbientVehicles);
	ConfigINI.Put_Float("Audio", "AmbientInfantry", AmbientInfantry);
	ConfigINI.Put_Float("Audio", "AmbientAircraft", AmbientAircraft);
	ConfigINI.Put_Float("Audio", "AmbientWeather", AmbientWeather);
	ConfigINI.Put_Float("Audio", "AmbientBase", AmbientBase);
	ConfigINI.Put_Float("Audio", "AmbientEnvironment", AmbientEnvironment);
	ConfigINI.Put_Float("Audio", "EffectsWeapons", EffectsWeapons);
	ConfigINI.Put_Float("Audio", "EffectsExplosions", EffectsExplosions);
	ConfigINI.Put_Float("Audio", "EffectsOther", EffectsOther);
	ConfigINI.Put_Float("Audio", "EffectsIncome", EffectsIncome);
	ConfigINI.Put_Int("Audio", "AudioMixPreset", AudioMixPreset);
	ConfigINI.Put_Int("Audio", "ClassicMusicEnhance", ClassicMusicEnhance);
	ConfigINI.Put_Bool("Audio", "DynamicMusic", IsDynamicMusic);
	ConfigINI.Put_Bool("Audio", "AcousticReverb", IsAcousticReverb);
	ConfigINI.Put_Bool("Audio", "SuperweaponConcussion", IsSuperweaponConcussion);
	ConfigINI.Put_Bool("Audio", "HeadphoneCrossfeed", IsHeadphoneCrossfeed);
	ConfigINI.Put_Bool("Audio", "FoleyDestruction", IsFoleyDestruction);
	ConfigINI.Put_Bool("Audio", "RadioVoiceFilter", IsRadioVoiceFilter);
	ConfigINI.Put_Bool("Audio", "SpatialCommandVoices", IsSpatialCommandVoices);
	ConfigINI.Put_Bool("Audio", "DiegeticUiAudio", IsDiegeticUiAudio);
	ConfigINI.Put_Int("Audio", "SoundLatency", SoundLatency);
	ConfigINI.Put_Bool("Capture", "CopyToClipboard", CaptureOptions.CopyToClipboard);
	int const save_clip_quality = (CaptureOptions.ClipQuality >= 0 && CaptureOptions.ClipQuality < ClipPacing::CLIP_QUALITY_COUNT)
		? CaptureOptions.ClipQuality
		: ClipPacing::Default_Quality(ClipEncoder_Probe_Hardware_H264());
	ConfigINI.Put_Int("Capture", "ClipQuality", save_clip_quality);
	ConfigINI.Put_Bool("Capture", "IncludeGameAudio", CaptureOptions.IncludeGameAudio);
	ConfigINI.Put_Int("Capture", "ReplayBufferSeconds", ClipRing::Sanitize_Buffer_Seconds(CaptureOptions.ReplayBufferSeconds));
	ConfigINI.Put_Int("Monitor", "Mode", PerfMonMath::Clamp_Mode(PerfMonOptions.Mode));
	ConfigINI.Put_Int("Monitor", "Corner", PerfMonMath::Clamp_Corner(PerfMonOptions.Corner));
	ConfigINI.Put_Int("Monitor", "Opacity", PerfMonMath::Clamp_Opacity(PerfMonOptions.Opacity));
	ConfigINI.Put_Int("Monitor", "Scale", PerfMonMath::Clamp_Scale(PerfMonOptions.Scale));
	ConfigINI.Put_Bool("Monitor", "AutoLog", PerfMonOptions.AutoLog);
	ConfigINI.Put_Int("Monitor", "SpikeThresholdMs", PerfMonMath::Clamp_Spike_Threshold(PerfMonOptions.SpikeThresholdMs));

	ConfigINI.Clear("MusicPlaylist");
	for (std::string const & name : DisabledThemes) {
		ConfigINI.Put_Bool("MusicPlaylist", name.c_str(), false);
	}

	AccessOptions.Save(ConfigINI);
	QuickReplies.Save(ConfigINI);
	DevOptions.Save(ConfigINI);
	UpdateConfig::Save_User_Ini(ConfigINI);
	CutscenePath::Save_User_Ini(ConfigINI);

	/*
	**	Keep the gameplay options with the profile as well. What the shared file holds for
	**	them is then only the starting point a new profile begins from.
	*/
	Profiles.Store_Options(ConfigINI);

	/*
	**	Write the INI data out to a file.
	*/
	ConfigINI.Save_Host_Preserving_Directives(file, false);
}


/***********************************************************************************************
 * OptionsClass::Set -- Sets options based on current settings                                 *
 *                                                                                             *
 * Use this routine to adjust the palette or sound settings after a fresh scenario load.       *
 * It assumes the values needed are already loaded into OptionsClass.                          *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/24/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
void OptionsClass::Set(void)
{
	Set_Sound_Volume(SoundVolume, false);
	Set_Voice_Volume(VoiceVolume, false);
	Set_Score_Volume(ScoreVolume, false);
	Set_Repeat_Mode(ScoreRepeatMode);
	Set_Shuffle(IsScoreShuffle);
	Set_Score_Fade(IsScoreFade);
	Spatial.Apply_Mix_Preset();
	Map.Toggle_Cameo_Text(SidebarCameoText);
	TechnoClass::Set_Action_Lines(ActionLines);
	Backend_Set_AA3D(AA3DOptions.AntiAliasMode, AA3DOptions.AnisoMode, AA3DOptions.Sharpen3D);
	Backend_Set_Scene_Density(AA3DOptions.SceneDensity);
	GpuMesh_Set_Aniso_Mode(AA3DOptions.AnisoMode);
	AudioEngine::Set_Classic_Music_Enhance(static_cast<AudioDsp::ClassicMusicMode>(ClassicMusicEnhance));
}


/***********************************************************************************************
 * OptionsClass::Normalize_Delay -- Normalizes delay factor to keep rate constant.             *
 *                                                                                             *
 *    This routine is used to adjust delay factors that MUST be synchronized on all machines   *
 *    but should maintain a speed as close to constant as possible. Building animations are    *
 *    a good example of this.                                                                  *
 *                                                                                             *
 * INPUT:   delay -- The normal delay factor.                                                  *
 *                                                                                             *
 * OUTPUT:  Returns with the delay to use that has been modified so that a reasonably constant *
 *          rate will result.                                                                  *
 *                                                                                             *
 * WARNINGS:   This calculation is crude due to the coarse resolution that a 1/15 second timer *
 *             allows.                                                                         *
 *                                                                                             *
 *             Use of this routine ASSUMES that the GameSpeed is synchronized on all machines. *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/18/1995 JLB : Created.                                                                 *
 *   06/30/1995 JLB : Handles low values in a more consistent manner.                          *
 *=============================================================================================*/
int OptionsClass::Normalize_Delay(int delay) const
{
	static int _adjust[][MAX_SPEED_SETTING + 1] = {
		{2,2,1,1,1,1,1,1},
		{3,3,3,2,2,2,1,1},
		{5,4,4,3,3,2,2,1},
		{7,6,5,4,4,4,3,2}
	};
	if (delay > 0) {
		if (delay < 5) {
			delay = _adjust[delay-1][GameSpeed];
		} else {
			delay = ((delay * (MAX_SPEED_SETTING + 1)) / (GameSpeed+1));
		}
	}
	return(delay);
}


/***********************************************************************************************
 * OptionsClass::Normalize_Volume -- Convert to a real volume value.                           *
 *                                                                                             *
 *    This routine will take a relative volume value and convert it to the real volume value   *
 *    to use. This allows all the game volumes to be corrected to the correct global volume.   *
 *                                                                                             *
 * INPUT:   volume   -- Requested volume level.                                                *
 *                                                                                             *
 * OUTPUT:  Returns with the actual volume level to use.                                       *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   09/22/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
int OptionsClass::Normalize_Volume(int volume) const
{
	return(volume * SoundVolume);
}


/*
 * Internal state-machine messages the hotkey-configuration dialog posts to
 * itself. wParam/lParam are unused; each just triggers the matching refresh.
 */
#define HKD_FILL_COMMANDS	(WM_USER + 100)		/// rebuild the command listbox for the selected category
#define HKD_SHOW_COMMAND	(WM_USER + 101)		/// refresh the description / assigned-key panel for the selected command
#define HKD_APPLY_HOTKEY	(WM_USER + 102)		/// assign the hotkey edit's key to the selected command
#define HKD_REINIT			(WM_USER + 103)		/// full refresh: repopulate the category combo and reset


/// <summary>
/// Handles the messages for the keyboard configuration dialog.
/// This routine drives the category, command and hotkey controls, and hands the reassigned
/// keys back to the hotkey command list. Accepting the dialog writes the assignments out to
/// KEYBOARD.INI; canceling puts the previous assignments back.
/// </summary>
/// <returns>Returns with TRUE if the message was consumed by this dialog.</returns>
INT_PTR CALLBACK Hotkey_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
	char buffer[64];
	int * retval;
	static int current_selection = -1;

	INT_PTR result = OwnerDraw::Default_Dialog_Proc(window, message, wparam, lparam);
	if (result) {
		return(result);
	}

	retval = (int *)GetWindowLongPtr(window, DWLP_USER);

	switch (message) {
		case WM_COMMAND:
			switch (LOWORD(wparam)) {
				case IDOK:
					if (HIWORD(wparam) == BN_CLICKED) {
						CCINIClass ini;
						ini.Clear();

						for (int i = 0; i < HotkeyCommands.Count(); i++) {
							CommandClass const * cmd = HotkeyCommands.Fetch_By_Position(i);
							int key = HotkeyCommands.Fetch_ID_By_Position(i);
							ini.Put_Int("Hotkey", cmd->Get_Unique_Name(), key);
						}
						ini.Put_Int("Hotkey", ModKeys::KEY_FORCE_MOVE, static_cast<int>(Options.KeyForceMove1));
						ini.Put_Int("Hotkey", ModKeys::KEY_FORCE_ATTACK, static_cast<int>(Options.KeyForceAttack1));
						ini.Put_Int("Hotkey", ModKeys::KEY_SELECT, static_cast<int>(Options.KeySelect1));
						ini.Put_Int("Hotkey", ModKeys::KEY_QUEUE_MOVE, static_cast<int>(Options.KeyQueueMove1));

						CCINIClass::Save_Host_Edits_To_File("KEYBOARD.INI", ini);
						*retval = IDOK;
						return(TRUE);
					}
					break;

				case IDCANCEL:
					if (HIWORD(wparam) == BN_CLICKED) {
						Init_Hotkeys();
						*retval = 2;
						return(TRUE);
					}
					break;

				case IDC_KEY_COMMANDS:
					if (HIWORD(wparam) == LBN_SELCHANGE) {
						SendMessage(window, HKD_SHOW_COMMAND, 0, 0);
						HWND hotkey = GetDlgItem(window, IDC_KEY_HOTKEY);
						if (hotkey != NULL) {
							SetFocus(hotkey);
							return(TRUE);
						}
					}
					break;

				case IDC_KEY_ASSIGN:
					SendMessage(window, HKD_APPLY_HOTKEY, 0, 0);
					SendMessage(window, HKD_SHOW_COMMAND, 0, 0);
					return(TRUE);

				case IDC_KEY_HOTKEY:
					if (HIWORD(wparam) == EN_CHANGE) {
						int key = SendMessage((HWND)lparam, HKM_GETHOTKEY, 0, 0);
						char const * key_name;
						if (HotkeyCommands.Is_Present(key)) {
							key_name = HotkeyCommands[key]->Get_Display_Name();
							if (key_name == NULL) {
								key_name = "";
							}
						} else {
							key_name = "";
						}
						HWND hotkey_name = GetDlgItem(window, IDC_KEY_ASSIGNED_TO);
						SetWindowText(hotkey_name, key_name);
						return(TRUE);
					}
					break;

				case IDC_KEY_RESET_ALL:
					if (HIWORD(wparam) == BN_CLICKED) {
						if (WWMessageBox()._Process(TXT_RESET_HOTKEYS, IDOK, TXT_YES, TXT_NO, TXT_NONE, false) == 0) {
							DebugString("Deleting users KEYBOARD.INI\n");
							// Only the player's own file is discarded; the defaults a
							// deployment ships are what the reset falls back on.
							CCFileClass file("KEYBOARD.INI");
							file.Delete();
							Options.Reset_Modifier_Keys();
							Init_Hotkeys();
							SendMessage(window, HKD_REINIT, 0, 0);
							return(TRUE);
						}
					}
					break;

				case IDC_KEY_CATEGORY:
					if (HIWORD(wparam) == CBN_SELCHANGE) {
						SendMessage(window, HKD_FILL_COMMANDS, 0, 0);
						return(TRUE);
					}
					break;
			}
			return(TRUE);

		case HKD_APPLY_HOTKEY: {
			HWND list_commands = GetDlgItem(window, IDC_KEY_COMMANDS);
			int selection = ListBox_GetCurSel(list_commands);
			if (selection != LB_ERR) {
				CommandClass const * cmd = (CommandClass const *)ListBox_GetItemData(list_commands, selection);
				for (int i = 0; i < HotkeyCommands.Count(); i++) {
					if (HotkeyCommands.Fetch_By_Position(i) == cmd) {
						HotkeyCommands.Remove_Index(HotkeyCommands.Fetch_ID_By_Position(i));
						break;
					}
				}
				HWND hotkey = GetDlgItem(window, IDC_KEY_HOTKEY);
				int key = SendMessage(hotkey, HKM_GETHOTKEY, 0, 0);
				if (key != 0) {
					HotkeyCommands.Remove_Index(key);
					HotkeyCommands.Add_Index(key, cmd);
					return(TRUE);
				}
			}
			return(TRUE);
		}

		case HKD_SHOW_COMMAND: {
			HWND list_commands = GetDlgItem(window, IDC_KEY_COMMANDS);
			int selection = ListBox_GetCurSel(list_commands);
			if (selection != LB_ERR) {
				CommandClass const * cmd = (CommandClass const *)ListBox_GetItemData(list_commands, selection);
				HWND description = GetDlgItem(window, IDC_KEY_DESCRIPTION);
				SetWindowText(description, cmd->Get_Description());

				int key = 0;
				for (int i = 0; i < HotkeyCommands.Count(); i++) {
					if (HotkeyCommands.Fetch_By_Position(i) == cmd) {
						key = HotkeyCommands.Fetch_ID_By_Position(i);
						break;
					}
				}

				HWND key_label = GetDlgItem(window, IDC_KEY_CURRENT_SHORTCUT);
				Build_Hotkey_String((KeyNumType)key, buffer);
				SetWindowText(key_label, buffer);

				HWND hotkey = GetDlgItem(window, IDC_KEY_HOTKEY);
				SendMessage(hotkey, HKM_SETHOTKEY, 0, 0);

				HWND hotkey_name = GetDlgItem(window, IDC_KEY_ASSIGNED_TO);
				SetWindowText(hotkey_name, "");
				return(TRUE);
			}
			return(TRUE);
		}

		case HKD_FILL_COMMANDS: {
			HWND cmb_category = GetDlgItem(window, IDC_KEY_CATEGORY);
			if (ComboBox_GetCurSel(cmb_category) != current_selection) {
				current_selection = ComboBox_GetCurSel(cmb_category);
				GetWindowText(cmb_category, buffer, sizeof(buffer));
				HWND list_commands = GetDlgItem(window, IDC_KEY_COMMANDS);
				ListBox_ResetContent(list_commands);
				for (int i = 0; i < AllCommands.Count(); i++) {
					CommandClass const * cmd = AllCommands[i];
					if (stricmp(cmd->Get_Category(), buffer) == 0) {
						int index = ListBox_AddString(list_commands, cmd->Get_Display_Name());
						if (index != LB_ERR) {
							ListBox_SetItemData(list_commands, index, (LPARAM)cmd);
						}
					}
				}
				HWND description = GetDlgItem(window, IDC_KEY_DESCRIPTION);
				SetWindowText(description, "");
				ListBox_SetCurSel(description, 0);
				SendMessage(window, HKD_SHOW_COMMAND, 0, 0);
				return(TRUE);
			}
			return(TRUE);
		}

		case HKD_REINIT: {
			HWND cmb_category = GetDlgItem(window, IDC_KEY_CATEGORY);
			ComboBox_ResetContent(cmb_category);
			for (int i = 0; i < AllCommands.Count(); i++) {
				CommandClass const * cmd = AllCommands[i];
				const char * s = cmd->Get_Category();
				if (ComboBox_FindString(cmb_category, 0, s) == CB_ERR) {
					s = cmd->Get_Category();
					ComboBox_AddString(cmb_category, s);
				}
			}
			ComboBox_SetCurSel(cmb_category, 0);
			SendMessage(window, HKD_FILL_COMMANDS, 0, 0);
			current_selection = -1;
			return(TRUE);
		}

		case WM_INITDIALOG:
			SendMessage(window, HKD_REINIT, 0, 0);
			return(FALSE);
	}

	return(FALSE);
}


/// <summary>
/// Displays the keyboard configuration dialog.
/// This routine brings up the hotkey assignment dialog and does not return until the player
/// dismisses it. The title screen is kept refreshed while the dialog is up outside of a
/// game.
/// </summary>
bool OptionsClass::Hotkey_Dialog(void)
{
	HWND handle;
	int res = -1;

	if (Shell_Hotkey_Editor()) {
		return(true);
	}

	handle = OwnerDraw::Begin_Dialog(IDD_OPT_KEYBOARD, Hotkey_Dialog_Proc);

	if (handle != NULL) {
		SetWindowLongPtr(handle, DWLP_USER, (LONG_PTR)&res);
		OwnerDraw::Display_Dialog(handle);

		while (res < 0) {
			if (OwnerDraw::Dialog_Message_Handler() == true) {
				res = 2;
			}
			if (!GameActive) {
				Title_Screen_Restore();
			}
		}
		OwnerDraw::End_Dialog(handle);
	}

	return(true);
}


/// <summary>
/// Fetches the tactical map scrolling method the player prefers.
/// </summary>
int OptionsClass::Get_Scroll_Method(void) const
{
	return(ScrollMethod);
}


/// <summary>
/// Puts the automatic saving settings in force at once: the interval the game reads is worked
/// out again, and the timer for the next save starts over from now. A network match keeps the
/// interval of its launch file, which its machines share.
/// </summary>
void OptionsClass::Apply_AutoSave(void)
{
	AutoSaveMinutes = std::clamp(AutoSaveMinutes, 1, 60);
	AutoSaveCount = std::clamp(AutoSaveCount, 0, 9);
	AutoSaveInterval = AutoSave ? AutoSaveMinutes * AUTOSAVE_FRAMES_PER_MINUTE : 0;
	SaveManager.Autosave.Set_Slot_Count(AutoSaveCount);
	if (Spawner_Is_Active() && Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH) {
		return;
	}
	SaveManager.Autosave.Set_Interval(AutoSaveInterval);
	SaveManager.Autosave.Schedule(Frame);
}


void OptionsClass::Reset_Modifier_Keys(void)
{
	KeyForceMove1 = KN_LALT;
	KeyForceMove2 = KN_LALT;
	KeyForceAttack1 = KN_LCTRL;
	KeyForceAttack2 = KN_LCTRL;
	KeySelect1 = KN_LSHIFT;
	KeySelect2 = KN_LSHIFT;
	KeyQueueMove1 = KN_Q;
	KeyQueueMove2 = KN_Q;
}
