/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "aipersonality.h"
#include "aiprofile.h"
#include "aiprofilectl.h"
#include "gamemode.h"
#include "horde.h"

#include "shellsetup.h"
#include "shellupdate.h"
#include "cutscenepath.h"
#include "updater/cutscene_pack.h"
#include "updater/update_service.h"

#include "accessoptions.h"
#include "hudicon.h"
#include "quickreply.h"
#include "announceduck.h"
#include "addon.h"
#include "audiodsp.h"
#include "audiosample.h"
#include "audioengine.h"

#include "_keyboar.h"
#include "_map.h"
#include "_rules.h"
#include "_surface.h"
#include "_theater.h"
#include "_xmouse.h"
#include "ccfile.h"
#include "ccmapini.h"
#include "ccrand.h"
#include "chatspeech.h"
#include "cheats.h"
#include "clipencoder.h"
#include "clippacing.h"
#include "cliprecorder.h"
#include "perfmon.h"
#include "perfmonmath.h"
#include "clipring.h"
#include "computerlevel.h"
#include "commander.h"
#include "epicfriendsopents.h"
#include "conquer.h"
#include "crowdmath.h"
#include "trackmath.h"
#include "data.h"
#include "devoptions.h"
#include "zoomdemo.h"
#include "devsuite.h"
#include "discordrpc.h"
#include "discordsocial.h"
#include "dsaudio.h"
#include "edgescenery.h"
#include "gamedirs.h"
#include "ini.h"
#include "mixfile.h"
#include "rawfile.h"
#include "rmgsavename.h"
#include "rmgspeed.h"
#include "rmgsymmetry.h"
#include "gamedlg.h"
#include "gamewindow.h"
#include "globals.h"
#include "liveplay.h"
#include "goptions.h"
#include "ini.h"
#include "profile.h"
#include "house.h"
#include "houstype.h"
#include "hud.h"
#include "init.h"
#include "keyboard.h"
#include "language/language.h"
#include "mainopt.h"
#include "mapfile.h"
#include "mapgen.h"
#include "maptabs.h"
#include "modemaps.h"
#include "mplayer.h"
#include "mpload.h"
#include "msgloop.h"
#include "netshare.h"
#include "ownrdraw.h"
#include "optionchoice.h"
#include "optionpreview.h"
#include "overlayhost.h"
#include "playercolors.h"
#include "preview.h"
#include "queue.h"
#include "rules.h"
#include "scenario.h"
#include "scaledmodes.h"
#include "seatlimit.h"
#include "sendfile.h"
#include "session.h"
#include "shellcloud.h"
#include "shellcncnet.h"
#include "shelllogic.h"
#include "shellmapsel.h"
#include "shellnewmap.h"
#include "shellxwis.h"
#include "shelldraw.h"
#include "shellmenu.h"
#include "shellscreen.h"
#include "shellruletips.h"
#include "shellscroll.h"
#include "spatialaudio.h"
#include "shroudfx.h"
#include "spawner.h"
#include "stockmissions.h"
#include "dbgprint.h"
#include "surface.h"
#include "taunt.h"
#include "techno.h"
#include "theme.h"
#include "timelimit.h"
#include "unit.h"
#include "zonemode.h"
#include "hdrencode.h"
#include "aa3d.h"
#include "movieview.h"
#include "video.h"
#include "worldfilter.h"
#include "win.h"
#include "_tooltip.h"
#include "cctooltip.h"
#include "bgfxbackend.h"
#include "wincursor.h"
#include "xsurface.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <future>
#include <memory>
#include <mutex>
#include <shellapi.h>
#include <string>
#include <thread>
#include <tuple>
#include <vector>


#define DOT "\xC2\xB7"
#define EN_DASH "\xE2\x80\x93"
#define ELLIPSIS "\xE2\x80\xA6"
#define LCHEVRON "\xE2\x80\xB9"
#define RCHEVRON "\xE2\x80\xBA"


namespace {

//---------------------------------------------------------------------------------------
// Skirmish setup
//---------------------------------------------------------------------------------------

// Set by the holotable menu for the next Shell_Skirmish_Setup only.
bool _QuickStart = false;

// Shell_Skirmish_Setup is the map editor's page (liveplay.h). The main menu sets it, and it stays through the battle and the way back.
bool _LivePlayPage = false;
bool _LivePlayMission = false;
int _LivePlayMissionDifficulty = DIFF_NORMAL;
std::string LastLiveMission;
int LastLiveTab = MapTabs::TAB_MAPS;
int LastLiveMissionDifficulty = DIFF_NORMAL;

int const TAB_MISSIONS = MapTabs::TAB_COUNT;

enum MissionSideType {
	MSIDE_ALL,
	MSIDE_GDI,
	MSIDE_NOD,
	MSIDE_OWN,

	MSIDE_COUNT
};

struct MissionEntryType {
	std::string File;
	std::string Name;
	std::string Code;
	std::string Briefing;
	int Kind = 0;
	int Side = MSIDE_GDI;
	bool BriefingLoaded = false;
};

static bool Holo_Shot_Is_Mission(void)
{
	char set[64] = "";
	ConfigINI.Get_String("Benchmark", "HoloShotSet", "", set, sizeof(set));
	return(Holo_Shot_Folder() != nullptr && _stricmp(set, "mission") == 0);
}

// The local seat and a computer seat for every other seat the largest mode holds, and one more
// that exists only while the local seat observes (row 09, or 17 under a sixteen-seat mode).
int const SLOT_COUNT = MAX_PLAYERS + 1;
static_assert(SeatLimit::MAX_SEATS == MAX_PLAYERS && SeatLimit::START_POSITIONS == MAX_START_POSITIONS && SeatLimit::DEFAULT_SEATS == DEFAULT_MAX_PLAYERS);
static_assert(PlayerColors::COUNT == MAX_MPLAYER_COLORS && PlayerColors::COUNT >= MAX_PLAYERS);
int const SLOT_HUMAN = -2;
int const SLOT_CLOSED = -1;
int const MIN_MONEY = 2500;
int const MONEY_STEP = 250;
int const MAP_ROW_H = 64;
float const MAP_PANEL_H = 944.0f;

char const * const TeamName[5] = {EN_DASH, "A", "B", "C", "D"};

enum SkirmishHitType {
	SK_BACK,
	SK_PLAY,
	SK_FILTER,
	SK_MAP,
	SK_MAP_LIST,
	SK_SCROLL,
	SK_SLIDER,
	SK_RULE,
	SK_SLOT_TYPE,
	SK_SLOT_NAME,
	SK_SLOT_SIDE,
	SK_SLOT_TEAM,
	SK_SLOT_START,
	SK_SLOT_COLOR,
	SK_PREVIEW_START,
	SK_SLOT_STYLE,
	SK_GENERATOR,
	SK_TAB,			// The tabs over the map list; arg is MapTabs::TabType.
	SK_RANDOM_MAP,
	SK_GEN_CYCLE,
	SK_GEN_SEED,
	SK_GEN_REROLL,
	SK_GEN_SLIDER,
	SK_GEN_CHECK,
	SK_GEN_SURPRISE,
	SK_GEN_GENERATE,
	SK_GEN_SAVE,
	SK_GEN_DONE,
	SK_GEN_BLOCK,
	SK_KIND,
	SK_SAVED,
	SK_NAME_SAVE,
	SK_NAME_CANCEL,
	SK_GEN_DELETE,
	SK_SAVED_DELETE,
	SK_DEL_CONFIRM,
	SK_DEL_CANCEL,
	SK_MODE,
	SK_RULESET,
	SK_GAME,
	SK_TIMELIMIT,
	SK_HORDE,		// Horde Defence's rows; arg is Horde::SetupFieldType.
	SK_ZONE,		// Sole Survivor: the shrinking zone.
	SK_IONSTORMS,
	SK_LIFEFORMS,
	SK_MISSION,
	SK_MISSION_GAME,
	SK_MISSION_SIDE,
	SK_MISSION_DIFF,
	SK_NEW_MAP,
};

// Where a map comes from, shown as a tag in the list and used to filter it.
enum MapKindType {
	MAPKIND_ANY,
	MAPKIND_TS,
	MAPKIND_FS,
	MAPKIND_GENERATED,
	MAPKIND_CUSTOM,

	MAPKIND_COUNT
};

char const * const MapKindTag[MAPKIND_COUNT] = {"ALL", "TS", "FS", "GEN", "LOCAL"};

/*
**	The maps the game itself lists as Firestorm's, by file name in capitals. The game knows a
**	multiplayer map by the packet that lists it: MISSIONS.PKT holds Tiberian Sun's, and the
**	expansion's own packet (MULTI01.PKT) holds Firestorm's; each entry also names the disc it
**	shipped on, 2 being Firestorm's. The map files themselves say nothing: the patched
**	MULTI.MIX carries both games' maps side by side, so the archive cannot tell them apart.
*/
std::vector<std::string> FirestormMaps;
std::vector<std::string> TiberianSunMaps;

void Note_Firestorm_Maps(char const * packet, bool all)
{
	CCFileClass file(packet);
	if (!file.Is_Available()) return;

	INIClass ini;
	ini.Load(file);
	int count = ini.Entry_Count("MultiMaps");
	for (int index = 0; index < count; index++) {
		char name[64];
		if (!ini.Get_String("MultiMaps", ini.Get_Entry("MultiMaps", index), "", name, sizeof(name))) continue;
		std::string map = std::string(name) + ".MAP";
		_strupr(&map[0]);
		if (all || ini.Get_Int(name, "CD", 0) >= 2) FirestormMaps.push_back(map);
		else TiberianSunMaps.push_back(map);
	}
}

void Read_Firestorm_Maps(void)
{
	FirestormMaps.clear();
	TiberianSunMaps.clear();
	Note_Firestorm_Maps("MISSIONS.PKT", false);
	char packet[32];
	snprintf(packet, sizeof(packet), "MULTI%02d.PKT", (int)ADDON_FIRESTORM);
	Note_Firestorm_Maps(packet, true);
}

// The shared lobby list already includes loose MPR files. Skirmish can also use maps installed in Maps\Custom.
void Add_Custom_Maps(void)
{
	auto listed = [](std::string const & name) {
		for (int i = 0; i < Session.Scenarios.Count(); ++i) {
			if (stricmp(Session.Scenarios[i]->Get_Filename(), name.c_str()) == 0) return true;
		}
		return false;
	};
	auto add = [&](std::string const & path, bool in_custom) {
		if (path.size() <= 4 || path.size() >= _MAX_PATH || listed(path)) return;
		if (stricmp(path.c_str() + path.size() - 4, ".MAP") == 0 && listed(path.substr(0, path.size() - 4) + ".MPR")) return;
		CCFileClass file(path.c_str());
		INIClass ini;
		if (!Load_Map_INI_Header(file, ini) || !ini.Is_Present("Map")) return;
		if (!in_custom && !ini.Get_Bool("Basic", "MultiplayerOnly", false) && !ini.Is_Present("Multiplay")) return;
		if (!Theater_Is_Installed(Map_File_Theater(path.c_str()))) return;
		char name[64] = {};
		ini.Get_String("Basic", "Name", "Custom map", name, sizeof(name));
		char digest[32] = {};
		if (!Scenario_File_Digest(path.c_str(), digest, sizeof(digest))) return;
		Session.Scenarios.Add(new MultiMission(path.c_str(), name, digest, false));
	};
	for (auto const & name : Search_Files("*.MAP")) add(name, false);
	for (auto const * mask : {"Maps\\Custom\\*.MPR", "Maps\\Custom\\*.MAP"}) {
		for (auto const & name : Search_Files(mask)) add("Maps\\Custom\\" + name, true);
	}
}


int const BiomeText[BIOME_COUNT] = {TXT_BIOME_TUNDRA, TXT_BIOME_TAIGA, TXT_BIOME_TEMPERATE, TXT_BIOME_DESERT, TXT_BIOME_MUTATED, TXT_BIOME_PACIFICNW, TXT_BIOME_TOKYO, TXT_BIOME_BADLANDS};
int const TimeText[TIME_OF_DAY_COUNT] = {TXT_TIME_MORNING, TXT_TIME_AFTERNOON, TXT_TIME_DUSK, TXT_TIME_NIGHT};
int const SizeText[MAPSIZE_COUNT] = {TXT_MAPSIZE_SMALL, TXT_MAPSIZE_MEDIUM, TXT_MAPSIZE_LARGE, TXT_MAPSIZE_VERY_LARGE,
	TXT_MAPSIZE_HUGE, TXT_MAPSIZE_GIGANTIC, TXT_MAPSIZE_COLOSSAL};
char const * const SymmetryName[SYMMETRY_COUNT] = {"OFF", "180\xC2\xB0", "4-WAY"};

// The generator's sliders, with the span the generator dialog gives each.
struct GenSliderType
{
	char const * Label;
	int MapSeedClass::* Field;
	int Min;
	int Max;
	bool Firestorm;
	char const * Tip;
	bool TechOnly;		// Only meaningful while the tech structures option is on.
};

GenSliderType const GenSliders[] = {
	{"Players", &MapSeedClass::NumPlayers, 2, MAX_START_POSITIONS, false, "Sets map capacity. Add opponents at the player table."},
	{"Tiberium", &MapSeedClass::Tiberium, 1, 100, false, "Controls how much Tiberium is available to harvest."},
	{"Fields", &MapSeedClass::TiberiumLayout, 0, 100, false, "Sets how many extra Tiberium fields appear away from starting positions."},
	{"Hills", &MapSeedClass::Hills, 0, 100, false, "Controls how rough and hilly the terrain is."},
	{"Water", &MapSeedClass::WaterAmount, 0, 100, false, "Controls how much of the map is covered by water."},
	{"Cliffs", &MapSeedClass::Cliffs, 0, 100, false, "Changes how much cliff terrain divides the map."},
	{"Vegetation", &MapSeedClass::Vegetation, 0, 100, false, "Controls how densely trees and other plants grow."},
	{"Cities", &MapSeedClass::Cities, 0, 100, false, "Controls the amount of urban development."},
	{"Access", &MapSeedClass::Accessibility, 0, 100, false, "Controls how many routes connect areas at different heights."},
	{"Tech structures", &MapSeedClass::TechStructures, 1, 8, false, "Sets the target number of capturable tech structures. Enable Tech structures to use this slider.", true},
	{"Veinholes", &MapSeedClass::VeinholeMonsters, 0, 5, true, "Sets the target number of veinhole monsters. They cannot spawn on frozen terrain."},
};

char const * const GenCheckName[4] = {"Tiberium life", "Ion storms", "Day and night", "Tech structures"};

// What a build is doing, in the same words under the progress ring and in the generator's status line.
static char const * Gen_Progress_Text(void)
{
	return(RMGProgressPercent >= RMGSpeed::RING_PREVIEW ? "DRAWING PREVIEW" : "GENERATING MAP");
}

enum SkirmishSliderType {
	SKS_SPEED,
	SKS_CREDITS,
	SKS_UNITS,
	SKS_TECH,

	SKS_COUNT
};

enum SkirmishRuleType {
	SKR_BASES,
	SKR_CRATES,
	SKR_FOG,
	SKR_SHROUD,
	SKR_BRIDGES,
	SKR_REDEPLOY,
	SKR_SHORT,
	SKR_ENGINEER,
	SKR_TRUCE,
	SKR_ALLIES,
	SKR_WEATHER,
	SKR_SUPPORTPOWERS,
	SKR_BUILDQUEUES,
	SKR_FRIENDLYFIRE,
	SKR_SHAREDCREDITS,
	SKR_AMBIENTTRAINS,
	SKR_URBANCIVILIANS,

	SKR_COUNT
};

char const * const RuleName[SKR_COUNT] = {
	"Bases", "Crates", "Fog of war", "Shroud", "Destroyable bridges", "MCV redeploy", "Short game", "Multi-engineer",
	"Harvester truce", "Alliances", "Active weather", "Support powers", "Multiple build queues", "Friendly fire", "Shared credits",
	"Ambient trains", "Urban civilians"
};

// A mode names the rules it fixes in the same order the screen lists them.
static_assert((int)SKR_COUNT == (int)MODERULE_COUNT && (int)SKR_BASES == (int)MODERULE_BASES && (int)SKR_SHROUD == (int)MODERULE_SHROUD
	&& (int)SKR_SHORT == (int)MODERULE_SHORT && (int)SKR_TRUCE == (int)MODERULE_TRUCE && (int)SKR_ALLIES == (int)MODERULE_ALLIES && (int)SKR_WEATHER == (int)MODERULE_WEATHER && (int)SKR_SUPPORTPOWERS == (int)MODERULE_SUPPORTPOWERS
	&& (int)SKR_BUILDQUEUES == (int)MODERULE_BUILDQUEUES && (int)SKR_FRIENDLYFIRE == (int)MODERULE_FRIENDLYFIRE && (int)SKR_SHAREDCREDITS == (int)MODERULE_SHAREDCREDITS && (int)SKR_AMBIENTTRAINS == (int)MODERULE_AMBIENTTRAINS
	&& (int)SKR_URBANCIVILIANS == (int)MODERULE_URBANCIVILIANS,
	"the skirmish rule list and the mode rule list must stay in step");

struct SlotType
{
	int Status;		// SLOT_HUMAN, SLOT_CLOSED, or the computer's DiffType.
	int Side;		// House, or -1 for random.
	int Color;		// 0 - 7, or -1 for random.
	int Start;		// Waypoint, or -1 for any.
	int Team;		// 0 for none, otherwise 1 - 4.
	int Style;		// The computer's AIPersonalityIndex; AIP_RANDOM for a random one.
};


// The playlist, the generator and the prompts stand on the popup fill on the holotable (Shell_Modal_Backing).
static void Modal_Backing(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Shell_Modal_Backing(canvas, x, y, w, h);
}


// Test only (HoloShot, HoloShotSet=p1): logs one input check of a page on the holotable.
static void Holo_Input_Check(char const * page, char const * scheme, char const * what, bool ok)
{
	DebugString("HoloInput: %s %s %s: %s\n", page, scheme, what, ok ? "ok" : "FAILED");
}


// While one of these stands, the generator's settings are those the game now chosen can use: Tiberian Sun alone has no
// veinholes, Tiberium life, ion storms, blue Tiberium or changing light. What the player set comes back after it.
class PlayedSettingsClass {
	public:
		PlayedSettingsClass(void)
		{
			MapSeedClass & seed = RandomMapGen.SeedData;
			Kept.Copy_Settings(seed);
			if (!Addon_Enabled(ADDON_FIRESTORM)) {
				seed.TiberiumWildlife = 0;
				seed.VeinholeMonsters = 0;
				seed.UseIonStorms = false;
				seed.UseTransitions = false;
				seed.UseBlueTiberium = false;
			}
		}
		~PlayedSettingsClass(void)
		{
			MapSeedClass & seed = RandomMapGen.SeedData;
			seed.TiberiumWildlife = Kept.TiberiumWildlife;
			seed.VeinholeMonsters = Kept.VeinholeMonsters;
			seed.UseIonStorms = Kept.UseIonStorms;
			seed.UseTransitions = Kept.UseTransitions;
			seed.UseBlueTiberium = Kept.UseBlueTiberium;
		}
		PlayedSettingsClass(PlayedSettingsClass const &) = delete;
		PlayedSettingsClass & operator = (PlayedSettingsClass const &) = delete;

	private:
		MapSeedClass Kept;
};


class SkirmishScreenClass : public ShellScreenClass
{
	public:
		explicit SkirmishScreenClass(bool live = false);

		void Generation_Frame(void);
		void Shoot_Seats(char const * folder);
		void Holo_Shoot(char const * folder, char const * scheme);
		void Holo_Shoot_Round6(char const * folder, char const * scheme);
		// Test only (HoloShotSet=p2cmatch): the page as opened, a still of it, then START clicked through Step; returns
		// what Run would have (1 when the match starts).
		int Holo_Match_Shoot(char const * folder);
		void Holo_Shoot_Open(char const * folder, char const * scheme);
		void Holo_Shoot_Tabs(char const * folder, char const * scheme);
		// The holotable menu's "play last setup": the saved setup started without showing the screen.
		bool Quick_Start(void) {return(Start_Game());}

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual bool Text_Active(void) const override {return(Editing || Naming || SeedEditing);}
		int Navigation_Page(void) const override {return(GenMode ? 1 : 0);}
		HoloRectType Navigation_Region(void) const override
		{
			return {SHELL_MARGIN, SHELL_BODY_Y + 100.0f, 820.0f, MAP_PANEL_H - 100.0f};
		}
		virtual void Drag(int id, int arg, float fraction) override;
		virtual void Wheel(int id, int arg, int steps) override;
		virtual bool Tick(DWORD now) override;
		virtual void Holo_Frame(double dt) override
		{
			if (!Holo_Page()) return;
			HoloShellClass & holo = HoloShellClass::Get();
			holo.Set_Pointer(MouseX, MouseY);
			holo.Fill_Studio_Backdrop(dt, HOLO_VIEW_EARTH, Holo_Page_Theme(), 0.56f);
			holo.Add_Page();
			auto & layout = holo.Navigation_Layout();
			if (GenMode) {
				layout.Popup = {420.0f, 400.0f, 3000.0f, 1440.0f};
			} else if (On_Missions_Tab()) {
				layout.Sidebar = {SHELL_MARGIN, SHELL_BODY_Y, 820.0f, MAP_PANEL_H};
				if (!PreviewPixels.empty()) {
					layout.Groups[0][0] = {SHELL_MARGIN + 844.0f, SHELL_BODY_Y, 1180.0f, MAP_PANEL_H};
					layout.Groups[1][0] = {SHELL_MARGIN + 2048.0f, SHELL_BODY_Y, SHELL_CONTENT_W - 2048.0f, MAP_PANEL_H};
				} else {
					layout.Groups[0][0] = {SHELL_MARGIN + 844.0f, SHELL_BODY_Y, SHELL_CONTENT_W - 844.0f, MAP_PANEL_H};
				}
			} else {
				layout.Sidebar = {SHELL_MARGIN, SHELL_BODY_Y, 820.0f, MAP_PANEL_H};
				layout.Groups[0][0] = {SHELL_MARGIN + 844.0f, SHELL_BODY_Y, 1180.0f, MAP_PANEL_H};
				layout.Groups[1][0] = {SHELL_MARGIN + 2048.0f, SHELL_BODY_Y, SHELL_CONTENT_W - 2048.0f, MAP_PANEL_H};
				layout.Groups[0][1] = {SHELL_MARGIN, SHELL_BODY_Y + MAP_PANEL_H + 28.0f,
					SHELL_CONTENT_W, SHELL_FOOT_Y - SHELL_BODY_Y - MAP_PANEL_H - 52.0f};
			}
			PageMarquees.Pass();
		}

	private:
		void Render_Maps(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Preview(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Rules(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Players(ShellCanvasClass & canvas, float x, float y, float w);
		void Render_Seat_Columns(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Generator(ShellCanvasClass & canvas, float x, float y, float w, float h);

		void Render_Map_Filters(ShellCanvasClass & canvas, float x, float y, float w);
		void Render_Mission_Filters(ShellCanvasClass & canvas, float x, float y, float w);
		void Render_Mission_Details(ShellCanvasClass & canvas, float x, float y, float w, float h);
		bool On_Missions_Tab(void) const {return(Live && Tab == TAB_MISSIONS);}
		int Tab_Count(void) const {return(Live ? TAB_MISSIONS + 1 : (int)MapTabs::TAB_COUNT);}
		void Load_Missions(void);
		bool Matches_Mission_Filter(int index) const;
		int Pick_Mission(char const * wanted, bool filtered = true) const;
		void Load_Mission_Briefing(MissionEntryType & entry);
		void Select_Mission(int index);
		void Open_Tab(int tab);
		void Clear_Map(void);
		void Restore_Random_Map(void);
		void New_Map(void);
		bool Open_New_Map(void);
		void Reroll_Seed(void);
		int Chosen_Saved(void) const;
		int Listed_Pick(char const * wanted, bool filtered = true);
		bool Mode_Takes(int index);
		std::string Mode_Refusal(bool offered, int players) const;
		std::string Random_Refusal(void) const;
		bool Mode_Has_Random(void) const;
		int Built_Random(void);
		void Remember_Listed(void);

		int Random_Index(void) const;
		void Enter_Generator(void);
		void Leave_Generator(void);
		bool Gen_Slider_Enabled(int slider) const;
		void Apply_Typed_Seed(void);
		void Gen_Apply_Rules(void);
		void Gen_Cycle(int which, int direction);
		void Gen_Step(int slider, int steps);
		bool Generate(char const * why);
		bool Finish_Generation(bool built, int placed);
		std::string Gen_Settings_Key(void) const;
		void Save_Generated(char const * name);
		void Load_Saved_File(int saved);
		int Saved_Files(std::vector<std::string> & names) const;
		void Refresh_Saved(void);
		std::string Saved_File_Name(void) const;
		std::string Default_Save_Name(void) const;
		int Map_Kind(int index);
		void Set_Game(bool firestorm);
		void Render_Kind_Tag(ShellCanvasClass & canvas, float right, float y, int kind, ShellFocusInkType const * mark);
		void Render_Name_Prompt(ShellCanvasClass & canvas);
		void Render_Delete_Prompt(ShellCanvasClass & canvas);
		bool Live_Preview_Allowed(void) const;
		int Saved_Index_For_Current(void) const;
		void Request_Delete(int saved);
		void Confirm_Delete(void);

		void Build_Visible(void);
		bool Matches_Filter(int index) const;
		bool Is_Sole_Survivor_Active(void) const;
		int Gen_Slider_Max(int slider) const;
		int Map_Count(int index);
		int Map_Max(void);
		int Table_Seats(void) const;
		int Table_Rows(void) const;
		void Enforce_Slot_Limit(void);
		void Fit_Starts_To_Map(void);
		void Mode_Changed(void);
		bool Rule_Value(int rule, bool * forced = nullptr) const;
		bool Ion_Storms_Value(bool & enabled) const;
		bool Lifeforms_Value(void) const;
		void Select_Map(int index);
		void Show_Preview(MapPreviewClass & preview);
		ModeMaps::PreviewSource PreviewSource = ModeMaps::PreviewSource::Embedded;
		DWORD PreviewPoll = 0;
		void Scroll_To_Selection(void);
		void Cycle(int id, int slot, int direction);
		virtual void Select_Dropdown(int id, int arg, int value) override;
		int Open_Slots(void) const;
		bool Color_Taken(int color, int except) const;
		bool Start_Taken(int start, int except) const;
		unsigned Side_Color(int house) const;
		char const * Side_Name(int house) const;
		int Forced_Side(void) const;
		bool Start_Game(void);
		void Remember_Profile(void);
		void Load_Setup(void);
		void Save_Setup(void) const;

		// The page of the main menu's Map Editor row: the same choices, kept in a setup of their own.
		bool const Live;
		std::vector<MissionEntryType> Missions;
		int MissionIndex = -1;
		int MissionGameFilter = MAPKIND_ANY;
		int MissionSideFilter = MSIDE_ALL;
		int MissionDifficulty = DIFF_NORMAL;
		std::vector<int> Houses;
		bool SuppressProfileArm = false;
		SlotType Slots[SLOT_COUNT];
		// What a smaller map or mode took from the table, given back once there is room for it again.
		int HeldStatus[SLOT_COUNT];		// the computer's level; SLOT_CLOSED for none
		int HeldStart[SLOT_COUNT];		// the start position; -1 for none
		int HeldOpen = 0;				// the computers left open then
		int Computers(void) const;
		void Settle_Seat(int slot);
		bool Observing;		// The local seat watches the computers play; it takes no seat on the map.
		std::vector<int> MapCounts;
		int CountCursor;
		std::vector<int> Visible;
		int Filter;
		int Scroll;
		int ListRows;
		int MapIndex;
		std::vector<uint32_t> PreviewPixels;
		int PreviewWidth;
		int PreviewHeight;
		struct {
			bool Valid;
			float X;
			float Y;
		} Waypoints[MapPreviewClass::MAX_PREVIEW_WAYPOINTS];

		int Speed;
		int Credits;
		int Units;
		int Tech;
		bool Rules[SKR_COUNT];
		int Lifeforms = -1;
		mutable int LifeformsCacheMap = -2;
		mutable bool LifeformsCacheVal = false;

		std::string Name;
		bool Editing;
		std::string Status;
		bool StatusError;

		bool GenMode;
		bool GenStale;
		bool Generating;
		bool GenSymmetryCustom;
		DWORD GenLastFrame;
		bool GenFailed;						// The last build could not place every start.
		int GenShownSeed;					// The seed of the generated map this screen built, or -1.
		DWORD GenShownAt = 0;				// When it came on show, for the log.
		RMGPlaced::Counts GenPlaced;		// What that map has of the things that may come out fewer or more than asked.

		bool GenChanged;					// A setting was changed since the map on show was built.

		// A seed being typed into the seed field, and where that field's right arrow begins.
		bool SeedEditing;
		std::string SeedText;
		float SeedArrowX;

		// The generated maps the player saved, listed with the other maps.
		struct SavedMapType {
			std::string File;
			std::string Name;
			int Players;
		};
		std::vector<SavedMapType> SavedMaps;
		std::string LoadedSaved;			// The saved map the generator last built, until its settings change.
		std::vector<int> MapKinds;
		int KindFilter;
		int Tab;							// MapTabs::TabType; Select_Map keeps it in step with the map.
		int LastCustom = -1;
		int TabFocus;						// What the keyboard is on in the Custom tab (MapTabs::FocusType).
		bool RandomBuilt;					// The generated map in the list is one this page may show.
		bool GameFirestorm;					// The match is played as Firestorm rather than Tiberian Sun alone.

		// The name being typed for a map about to be saved.
		bool Naming;
		std::string SaveName;

		// The saved map the player is being asked to confirm deleting.
		bool Deleting;
		std::string DeleteFileName;
		std::string DeleteName;

		// Live preview: the map is built again shortly after the settings stop changing. The
		// longest build seen at each width and height says whether that is quick enough.
		bool GenPending;
		DWORD GenChangeTick;
		RMGSpeed::Gate GenSpeed;
		std::string GenShownKey;			// The settings of the generated map on show ("" when none).
};
static_assert(RMGSpeed::SIZES == MAPSIZE_COUNT, "the live preview gate keeps one time per map size");

// The map picked last time, so returning to the screen lands on it again.
std::string LastSkirmishMap;

// The same for the ready-made maps alone: what the maps tab goes back to.
std::string LastListedMap;


// The map editor leaves out the modes that deliver, respawn or spawn armies by a clock of their own, the opening truce, and
// any that insists on a covered map.
static bool Live_Takes_Mode(GameModeType const & mode)
{
	return(!mode.Horde && !mode.DiscArena && !mode.DropshipMode && !mode.SoleSurvivor && mode.TruceMinutes <= 0
		&& mode.Forced[MODERULE_SHROUD] != 1 && mode.Forced[MODERULE_FOG] != 1);
}


SkirmishScreenClass::SkirmishScreenClass(bool live) :
	Live(live),
	Houses(),
	Observing(false),
	MapCounts(),
	CountCursor(0),
	Visible(),
	Filter(0),
	Scroll(0),
	ListRows(10),
	MapIndex(-1),
	PreviewPixels(),
	PreviewWidth(0),
	PreviewHeight(0),
	Speed(0),
	Credits(0),
	Units(0),
	Tech(0),
	Name(),
	Editing(false),
	Status(),
	StatusError(false),
	GenMode(false),
	GenStale(true),
	Generating(false),
	GenSymmetryCustom(false),
	GenLastFrame(0),
	GenFailed(false),
	GenShownSeed(-1),
	GenChanged(false),
	SeedEditing(false),
	SeedText(),
	SeedArrowX(0.0f),
	SavedMaps(),
	LoadedSaved(),
	MapKinds(),
	KindFilter(MAPKIND_ANY),
	Tab(MapTabs::TAB_MAPS),
	TabFocus(MapTabs::FOCUS_NONE),
	RandomBuilt(false),
	GameFirestorm(Addon_Enabled(ADDON_FIRESTORM)),
	Naming(false),
	SaveName(),
	Deleting(false),
	DeleteFileName(),
	DeleteName(),
	GenPending(false),
	GenChangeTick(0),
	GenSpeed(),
	GenShownKey()
{
	for (int index = 0; index < HouseTypes.Count(); index++) {
		if (HouseTypes[index]->IsMultiplay) {
			Houses.push_back(HouseTypes[index]->House);
		}
	}

	Name = Session.Handle;

	int human_side = Houses.empty() ? 0 : Houses[0];
	for (int house : Houses) {
		if (house == Session.House) {
			human_side = house;
		}
	}
	int human_color = PlayerColors::Is_Valid(Session.PrefColor) ? Session.PrefColor : 0;
	Slots[0] = {SLOT_HUMAN, human_side, human_color, -1, 0};
	std::fill(std::begin(HeldStatus), std::end(HeldStatus), SLOT_CLOSED);
	std::fill(std::begin(HeldStart), std::end(HeldStart), -1);

	// Three medium computers on the other sides, as the dialog sets up.
	// The first seats take the game's eight colours after the player's, the rest the added ones.
	int const default_bots = 3;
	bool given[PlayerColors::COUNT] = {};
	given[human_color] = true;
	for (int slot = 1; slot < SLOT_COUNT; slot++) {
		int i = slot - 1;
		SlotType & entry = Slots[slot];
		entry.Status = i < default_bots ? DIFF_NORMAL : SLOT_CLOSED;
		entry.Side = Houses.empty() ? -1 : Houses[i % Houses.size()];
		int color = human_color < PlayerColors::DRAWN ? (human_color + 1 + i) % PlayerColors::DRAWN : -1;
		if (color < 0 || given[color]) {
			color = PlayerColors::First_Free(given);
		}
		if (color >= 0) {
			given[color] = true;
		}
		entry.Color = color;
		entry.Start = -1;
		entry.Team = 0;
		entry.Style = AIP_BALANCED;
	}

	Speed = Session.Options.GameSpeed;
	Credits = Session.Options.Credits;
	Units = Session.Options.UnitCount;
	Tech = BuildLevel;
	Rules[SKR_BASES] = Session.Options.Bases;
	Rules[SKR_CRATES] = Session.Options.Goodies;
	Rules[SKR_FOG] = Session.Options.FogOfWar;
	Rules[SKR_SHROUD] = Session.Options.Shroud;
	Rules[SKR_WEATHER] = Session.Options.Weather;
	Rules[SKR_SUPPORTPOWERS] = Session.Options.SupportPowers;
	Rules[SKR_BUILDQUEUES] = Session.Options.MultipleQueues;
	Rules[SKR_FRIENDLYFIRE] = Session.Options.FriendlyFire;
	Rules[SKR_SHAREDCREDITS] = Session.Options.SharedCredits;
	Rules[SKR_AMBIENTTRAINS] = Session.Options.AmbientTrains;
	Rules[SKR_URBANCIVILIANS] = Session.Options.UrbanCivilians;
	Rules[SKR_BRIDGES] = Session.Options.BridgeDestruction;
	Rules[SKR_REDEPLOY] = Session.Options.MCVRedeploy;
	Rules[SKR_SHORT] = Session.Options.ShortGame;
	Rules[SKR_ENGINEER] = Session.Options.CrapEngineers;

	// The session options are not remembered between games, so the new rules start from their own
	// defaults: no truce, and alliances open.
	Rules[SKR_TRUCE] = false;
	Rules[SKR_ALLIES] = true;
	Session.Options.Ruleset = RULESET_DEFINITIVE;
	Session.Options.TimeLimit = -1;
	Session.Options.HordeSetup = -1;
	Session.Options.IonStorms = -1;

	// What this player left behind last time, if anything.
	if (Live) MissionDifficulty = std::clamp(LastLiveMissionDifficulty, 0, DIFF_COUNT - 1);
	Load_Setup();
	if (Live && !Live_Takes_Mode(GameModes::At(Session.Options.GameMode))) Session.Options.GameMode = 0;

	// The game picked here last time is put in force before the maps are listed, since each
	// game lists its own.
	Shell_Set_Expansion(GameFirestorm);
	GameFirestorm = Addon_Enabled(ADDON_FIRESTORM);

	memset(Waypoints, 0, sizeof(Waypoints));
	Add_Custom_Maps();
	Restore_Random_Map();
	MapCounts.assign(Session.Scenarios.Count(), -1);
	MapKinds.assign(Session.Scenarios.Count(), -1);
	Read_Firestorm_Maps();
	Refresh_Saved();
	if (Live) Load_Missions();

	Clear_Vector(&Session.Players);
	Clear_Vector(&Session.Computers);

	// The map or mission picked last time if still available, else the first one.
	if (Live && LastLiveTab == TAB_MISSIONS && !Missions.empty()) {
		Tab = TAB_MISSIONS;
		Build_Visible();
		int const first_mission = Pick_Mission(LastLiveMission.c_str(), false);
		if (first_mission >= 0) Select_Mission(first_mission);
		Scroll_To_Selection();
	} else {
		int const random = stricmp(LastSkirmishMap.c_str(), RANDOM_MAP_FILE_NAME) == 0 ? Built_Random() : -1;
		Build_Visible();
		int const first = random >= 0 ? random : Listed_Pick(LastSkirmishMap.c_str(), false);
		Select_Map(first);
		Scroll_To_Selection();
	}

	// Drawn on the holotable when it is up (queue/w2/holopages-2520.md); the same page flat otherwise.
	Use_Holotable();
}


bool SkirmishScreenClass::Is_Sole_Survivor_Active(void) const
{
	return(GameModes::At(Session.Options.GameMode).SoleSurvivor);
}


// The Players slider stops where MapSeedClass::Fixup_Settings clamps the count: eight starts, or
// up to sixteen players in Sole Survivor, which starts them on open ground (Player_Limit).
int SkirmishScreenClass::Gen_Slider_Max(int slider) const
{
	if (GenSliders[slider].Field == &MapSeedClass::NumPlayers) {
		return(MapSeedClass::Player_Limit());
	}
	return(GenSliders[slider].Max);
}


int SkirmishScreenClass::Map_Count(int index)
{
	if (index < 0 || index >= (int)MapCounts.size()) {
		return(0);
	}
	if (MapCounts[index] < 0) {
		MapCounts[index] = RandomMapWaypointCount(index);
	}
	return(MapCounts[index]);
}


/*
**	How many seats the selected map has. A map that does not say gets the full table.
*/
int SkirmishScreenClass::Map_Max(void)
{
	// Playing seats only: an observing local seat is not one of them.
	GameModeType const & mode = GameModes::At(Session.Options.GameMode);
	return(SeatLimit::Seats(Map_Count(MapIndex), mode.MaxPlayers, mode.SoleSurvivor));
}


// Seat rows the table lists: eight, or every seat of a mode that holds more.
int SkirmishScreenClass::Table_Seats(void) const
{
	return(SeatLimit::Table_Seats(GameModes::At(Session.Options.GameMode).MaxPlayers));
}


// Rows shown: the seats, and one more for a computer while the local seat observes.
int SkirmishScreenClass::Table_Rows(void) const
{
	return(std::min(Table_Seats() + (Observing ? 1 : 0), SLOT_COUNT));
}


// The rule as the match will play it: the mode's value where the mode fixes it, otherwise
// the player's own setting.
bool SkirmishScreenClass::Rule_Value(int rule, bool * forced) const
{
	bool value = false;
	bool fixed = GameModes::Is_Forced(Session.Options.GameMode, rule, value);
	if (Live && (rule == SKR_SHROUD || rule == SKR_FOG)) {
		fixed = true;
		value = false;
	}
	if (forced != nullptr) {
		*forced = fixed;
	}
	return(fixed ? value : Rules[rule]);
}


// The "Ion storms" rule as the match will play it. Only the Definitive rules with Active weather on
// take the host's choice; otherwise the box shows what the map itself does and cannot be changed.
bool SkirmishScreenClass::Ion_Storms_Value(bool & enabled) const
{
	bool const weather = Rule_Value(SKR_WEATHER);
	bool const map = MapIndex >= 0 && MapIndex < Session.Scenarios.Count()
		&& Map_Has_Ion_Storms(Session.Scenarios[MapIndex]->Get_Filename(), Session.Scenarios[MapIndex]->Get_Digest(), Session.Options.Ruleset == RULESET_DEFINITIVE);
	enabled = weather && Session.Options.Ruleset == RULESET_DEFINITIVE;
	if (!enabled) {
		return(weather && map);
	}
	return(Session.Options.IonStorms < 0 ? map : Session.Options.IonStorms > 0);
}


// Has the map Tiberium creatures of its own standing on it?
static bool Places_Lifeforms(CCINIClass const & ini)
{
	static char const * const _names[] = {"JFISH", "VISC_SML", "VISC_LRG", "DOGGIE",
		"POLYP", "SIPHON", "DREDGE", "SILTVIS", "STCYST", "IONKITE", "MOLEHND"};

	for (char const * section : {"Units", "Infantry"}) {
		int const count = ini.Entry_Count(section);
		for (int index = 0; index < count; index++) {
			char text[128];
			ini.Get_String(section, ini.Get_Entry(section, index), "", text, sizeof(text));
			strtok(text, ",");
			char const * const type = strtok(NULL, ",");
			for (char const * name : _names) {
				if (type != NULL && _stricmp(type, name) == 0) {
					return(true);
				}
			}
		}
	}
	return(false);
}


bool SkirmishScreenClass::Lifeforms_Value(void) const
{
	if (Lifeforms >= 0) {
		return(Lifeforms > 0);
	}
	if (MapIndex >= 0 && MapIndex == Random_Index()) {
		return(RandomMapGen.SeedData.TiberiumWildlife > 0);
	}
	if (MapIndex < 0 || MapIndex >= Session.Scenarios.Count()) {
		return(false);
	}
	if (LifeformsCacheMap != MapIndex) {
		LifeformsCacheMap = MapIndex;
		LifeformsCacheVal = false;
		char const * const fname = Session.Scenarios[MapIndex]->Get_Filename();
		if (fname != NULL && fname[0] != '\0') {
			CCFileClass file(fname);
			CCINIClass ini;
			if (file.Is_Available() && ini.Load(file, false)) {
				bool const visc = ini.Get_Bool("SpecialFlags", "Visceroids", false);
				bool const death_visc = ini.Get_Bool("Basic", "TiberiumDeathToVisceroid", true);
				LifeformsCacheVal = (visc && death_visc) || Places_Lifeforms(ini);
			}
		}
	}
	return(LifeformsCacheVal);
}


// Brings the seats and the map list in line with a newly picked mode.
void SkirmishScreenClass::Mode_Changed(void)
{
	GameModeType const & mode = GameModes::At(Session.Options.GameMode);
	Session.Options.TimeLimit = -1;
	Session.Options.HordeSetup = -1;
	if (mode.Teams == MODETEAMS_NONE) {
		for (SlotType & slot : Slots) {
			slot.Team = 0;
		}
	}
	if (Is_Sole_Survivor_Active()) {
		if (Filter > 2) Filter = 0;
	} else {
		if (RandomMapGen.SeedData.NumPlayers > MAX_START_POSITIONS) {
			RandomMapGen.SeedData.NumPlayers = MAX_START_POSITIONS;
			// The generated map was built for more players than the settings now say.
			GenStale = true;
			GenChanged = true;
			GenShownKey.clear();
			LoadedSaved.clear();
		}
	}

	Build_Visible();
	if (MapIndex >= 0 && !Mode_Takes(MapIndex)) {
		Clear_Map();
		Select_Map(Listed_Pick(""));
	} else if (MapIndex < 0) {
		// Nothing was selected; the new mode may take what the one before refused.
		Select_Map(Tab == MapTabs::TAB_CUSTOM ? Built_Random() : Listed_Pick(""));
	} else if (MapIndex != Random_Index()) {
		// The preview follows the mode: a mode that changes the map shows its own version.
		Select_Map(MapIndex);
	}
	Enforce_Slot_Limit();
	Scroll_To_Selection();
	Status.clear();
	StatusError = false;
}


/*
**	Closes computer seats, last first, until the open ones fit the map. The local seat is never
**	closed, so it always has a place. A seat closed here comes back, with its computer, once a map
**	has room for it, unless the player has closed seats since.
*/
void SkirmishScreenClass::Enforce_Slot_Limit(void)
{
	if (Computers() < HeldOpen) {
		std::fill(std::begin(HeldStatus), std::end(HeldStatus), SLOT_CLOSED);
	}
	auto close = [this](int slot) {
		if (Slots[slot].Status == SLOT_CLOSED || Slots[slot].Status == SLOT_HUMAN) return;
		HeldStatus[slot] = Slots[slot].Status;
		Slots[slot].Status = SLOT_CLOSED;
	};

	// A row the table no longer lists is closed first.
	int const rows = Table_Rows();
	for (int slot = rows; slot < SLOT_COUNT; slot++) {
		close(slot);
	}

	int limit = Map_Max();
	for (int slot = SLOT_COUNT - 1; slot > 0 && Open_Slots() > limit; slot--) {
		close(slot);
	}
	for (int slot = 1; slot < rows && Open_Slots() < limit; slot++) {
		if (HeldStatus[slot] == SLOT_CLOSED) continue;
		if (Slots[slot].Status == SLOT_CLOSED) {
			Slots[slot].Status = HeldStatus[slot];
			Settle_Seat(slot);
		}
		HeldStatus[slot] = SLOT_CLOSED;
	}
	HeldOpen = Computers();
}


int SkirmishScreenClass::Computers(void) const
{
	return((int)std::count_if(std::begin(Slots), std::end(Slots), [](SlotType const & slot) {
		return(slot.Status != SLOT_CLOSED && slot.Status != SLOT_HUMAN);
	}));
}


// A reopened seat drops any color or start another seat took meanwhile.
void SkirmishScreenClass::Settle_Seat(int slot)
{
	SlotType & entry = Slots[slot];
	if (entry.Color >= 0 && Color_Taken(entry.Color, slot)) entry.Color = -1;
	if (entry.Start >= 0 && Start_Taken(entry.Start, slot)) entry.Start = -1;
}


bool SkirmishScreenClass::Matches_Filter(int index) const
{
	// Saved generated maps sit in the list as negative entries: -2 is the first of them.
	int kind = index <= -2 ? MAPKIND_GENERATED : (index < (int)MapKinds.size() ? MapKinds[index] : -1);
	bool const custom = kind == MAPKIND_CUSTOM || kind == MAPKIND_GENERATED;
	if (!custom && KindFilter != MAPKIND_ANY && kind != KindFilter) {
		return(false);
	}
	int count = index <= -2 ? SavedMaps[-2 - index].Players : MapCounts[index];

	// A map whose seats have not been counted yet is let through; picking it counts them.
	int largest = GameModes::At(Session.Options.GameMode).MapMaxPlayers;
	if (largest > 0 && count > largest) {
		return(false);
	}
	// Mode map filter: handles Horde map lists and dedicated / waypoint-free Sole Survivor maps.
	if (!GameModes::Offers_Map(Session.Options.GameMode, index >= 0 ? Session.Scenarios[index] : nullptr)) {
		return(false);
	}
	// The game and player filters belong to the official maps.
	if (custom) {
		return(true);
	}
	if (Is_Sole_Survivor_Active()) {
		if (Filter == 0) {
			return(true);
		}
		bool const dedicated_ss = index >= 0
			&& (Session.Scenarios[index]->Is_Sole_Survivor_Only() || Session.Scenarios[index]->Is_Waypoint_Free() || count == 0);
		if (Filter == 1) {
			return(dedicated_ss);
		}
		return(!dedicated_ss);
	}
	if (Filter == 0) {
		return(true);
	}
	if (count <= 0) {
		return(false);
	}
	int high = Filter * 2;
	return(count <= high && count > high - 2);
}


float const MAP_LIST_TOP = 168.0f;
int const MAP_LIST_ROWS = (int)((MAP_PANEL_H - 8.0f - MAP_LIST_TOP) / MAP_ROW_H);


void SkirmishScreenClass::Load_Missions(void)
{
	Missions.clear();
	if (!Live) return;

	struct {
		char const * Opening;
		int Kind;
		int Side;
		bool NeedFirestorm;
	} const campaigns[] = {
		{"GDI1A", MAPKIND_TS, MSIDE_GDI, false},
		{"NOD1A", MAPKIND_TS, MSIDE_NOD, false},
		{"FSGDI01", MAPKIND_FS, MSIDE_GDI, true},
		{"FSNOD01", MAPKIND_FS, MSIDE_NOD, true},
	};
	for (auto const & camp : campaigns) {
		if (camp.NeedFirestorm && !Addon_Installed(ADDON_FIRESTORM)) continue;
		for (ShellMissionInfoType const & info : Shell_Campaign_Missions(camp.Opening)) {
			std::string const file = info.Map + ".MAP";
			if (!CCFileClass(file.c_str()).Is_Available()) continue;
			MissionEntryType entry;
			entry.File = file;
			entry.Name = info.Name.empty() ? info.Map : info.Name;
			entry.Code = info.Code;
			entry.Kind = camp.Kind;
			entry.Side = camp.Side;
			Missions.push_back(std::move(entry));
		}
	}

	std::vector<MissionEntryType> own;
	for (std::string const & path : MapFile::Own_Missions()) {
		CCFileClass file(path.c_str());
		INIClass ini;
		if (!Load_Map_INI_Header(file, ini, false)) continue;
		AddonType const req = (AddonType)ini.Get_Int("Basic", "RequiredAddOn", ADDON_BASE_GAME);
		if (!Addon_Installed(req)) continue;
		char title[128] = "";
		ini.Get_String("Basic", "Name", "", title, sizeof(title));
		MissionEntryType entry;
		entry.File = path;
		if (title[0] != '\0') {
			entry.Name = Shell_From_Ansi(title);
		} else {
			size_t const slash = path.find_last_of("\\/");
			std::string stem = slash == std::string::npos ? path : path.substr(slash + 1);
			size_t const dot = stem.find_last_of('.');
			if (dot != std::string::npos) stem.resize(dot);
			entry.Name = Shell_From_Ansi(stem.c_str());
		}
		entry.Kind = req >= ADDON_FIRESTORM ? MAPKIND_FS : MAPKIND_TS;
		entry.Side = MSIDE_OWN;
		own.push_back(std::move(entry));
	}
	std::stable_sort(own.begin(), own.end(), [](MissionEntryType const & a, MissionEntryType const & b) {
		return(_stricmp(a.Name.c_str(), b.Name.c_str()) < 0);
	});
	for (MissionEntryType & entry : own) Missions.push_back(std::move(entry));
}


bool SkirmishScreenClass::Matches_Mission_Filter(int index) const
{
	if (index < 0 || index >= (int)Missions.size()) return(false);
	MissionEntryType const & entry = Missions[index];
	if (MissionGameFilter != MAPKIND_ANY && entry.Kind != MissionGameFilter) return(false);
	if (MissionSideFilter != MSIDE_ALL && entry.Side != MissionSideFilter) return(false);
	return(true);
}


int SkirmishScreenClass::Pick_Mission(char const * wanted, bool filtered) const
{
	int first = -1;
	int any = -1;
	for (int i = 0; i < (int)Missions.size(); ++i) {
		bool const match = Matches_Mission_Filter(i);
		if (wanted != nullptr && wanted[0] != '\0' && (match || !filtered) && _stricmp(Missions[i].File.c_str(), wanted) == 0) {
			return(i);
		}
		if (match && first < 0) first = i;
		if (any < 0) any = i;
	}
	return(first >= 0 ? first : (filtered ? -1 : any));
}


void SkirmishScreenClass::Load_Mission_Briefing(MissionEntryType & entry)
{
	if (entry.BriefingLoaded) return;
	entry.BriefingLoaded = true;
	std::string raw;

	if (entry.Side != MSIDE_OWN) {
		char const * const books[] = {entry.Kind == MAPKIND_FS ? "MISSION1.INI" : "MISSION.INI", "MISSION.INI", "MISSION1.INI", "MISSION2.INI"};
		for (char const * book : books) {
			CCFileClass file(book);
			if (!file.Is_Available()) continue;
			CCINIClass ini;
			ini.Load(file, false);
			char key[64] = "";
			ini.Get_String(entry.File.c_str(), "Briefing", "", key, sizeof(key));
			if (key[0] == '\0') continue;
			static char block[4096];
			block[0] = '\0';
			ini.Get_TextBlock(key, block, sizeof(block));
			if (block[0] != '\0') {
				raw = block;
				break;
			}
		}
	}
	if (raw.empty()) {
		CCFileClass file(entry.File.c_str());
		INIClass ini;
		if (Load_Map_INI_Header(file, ini, false)) {
			static char block[4096];
			block[0] = '\0';
			ini.Get_TextBlock("Briefing", block, sizeof(block));
			raw = block;
		}
	}
	for (char & ch : raw) {
		if (ch == '@') ch = '\n';
	}
	entry.Briefing = Shell_From_Ansi(raw.c_str());
}


void SkirmishScreenClass::Select_Mission(int index)
{
	if (!Live || index < 0 || index >= (int)Missions.size()) return;
	MissionEntryType & mission = Missions[index];
	if (!CCFileClass(mission.File.c_str()).Is_Available()) {
		Status = "MISSION FILE MISSING";
		StatusError = true;
		return;
	}
	MissionIndex = index;
	LastLiveMission = mission.File;
	LastLiveTab = TAB_MISSIONS;
	if (Tab != TAB_MISSIONS) {
		Tab = TAB_MISSIONS;
		TabFocus = MapTabs::FOCUS_NONE;
		Build_Visible();
	}
	Status.clear();
	StatusError = false;
	Load_Mission_Briefing(mission);

	PreviewPixels.clear();
	PreviewWidth = PreviewHeight = 0;
	memset(Waypoints, 0, sizeof(Waypoints));
	MapPreviewClass preview;
	if (preview.Read_INI_Preview(mission.File.c_str())) {
		Show_Preview(preview);
		memset(Waypoints, 0, sizeof(Waypoints));
	}
}


void SkirmishScreenClass::Build_Visible(void)
{
	Visible.clear();
	if (On_Missions_Tab()) {
		for (int index = 0; index < (int)Missions.size(); ++index) {
			if (Matches_Mission_Filter(index)) Visible.push_back(index);
		}
		ListRows = MAP_LIST_ROWS;
		Scroll = std::clamp(Scroll, 0, std::max(0, (int)Visible.size() - ListRows));
		return;
	}

	// The generator adds its map to the list after the screen opened; keep step with it.
	if ((int)MapKinds.size() < Session.Scenarios.Count()) {
		MapKinds.resize(Session.Scenarios.Count(), -1);
	}
	if (Tab == MapTabs::TAB_CUSTOM) {
		int const random = Built_Random();
		if (random >= 0 && LoadedSaved.empty()) Visible.push_back(random);
		for (int saved = 0; saved < (int)SavedMaps.size(); saved++) {
			if (Matches_Filter(-2 - saved)) Visible.push_back(-2 - saved);
		}
	}
	for (int index = 0; index < Session.Scenarios.Count(); index++) {
		int const kind = Map_Kind(index);
		if (kind == MAPKIND_GENERATED || (kind == MAPKIND_CUSTOM) != (Tab == MapTabs::TAB_CUSTOM)) continue;
		if (Matches_Filter(index)) Visible.push_back(index);
	}
	ListRows = MAP_LIST_ROWS;
	Scroll = std::clamp(Scroll, 0, std::max(0, (int)Visible.size() - ListRows));
}


void SkirmishScreenClass::Scroll_To_Selection(void)
{
	int const wanted = On_Missions_Tab() ? MissionIndex : (Chosen_Saved() <= -2 ? Chosen_Saved() : MapIndex);
	auto found = std::find(Visible.begin(), Visible.end(), wanted);
	if (found == Visible.end()) {
		return;
	}
	int row = (int)(found - Visible.begin());
	if (row < Scroll) {
		Scroll = row;
	} else if (row >= Scroll + ListRows) {
		Scroll = row - ListRows + 1;
	}
	Scroll = std::clamp(Scroll, 0, std::max(0, (int)Visible.size() - ListRows));
}


// The ready-made map of that file name if the mode takes it and the list holds it, else the first one listed, else the first
// one the mode takes, or -1. Without filtered the player's own filters are passed over for the named one: they narrow the
// list, not what is selected.
int SkirmishScreenClass::Listed_Pick(char const * wanted, bool filtered)
{
	int listed = -1;
	int taken = -1;
	for (int index = 0; index < Session.Scenarios.Count(); index++) {
		char const * const filename = Session.Scenarios[index]->Get_Filename();
		if (stricmp(filename, RANDOM_MAP_FILE_NAME) == 0) continue;
		bool const match = Map_Kind(index) != MAPKIND_CUSTOM && Matches_Filter(index);
		bool const named = (match || !filtered) && stricmp(filename, wanted) == 0;
		// Asking the mode may read the map's file, so only a map that would be used is asked about.
		if (!named && (listed >= 0 || (taken >= 0 && !match))) continue;
		if (!Mode_Takes(index)) continue;
		if (named) return(index);
		if (match) listed = index;
		if (taken < 0) taken = index;
	}
	return(MapTabs::Fallback(listed, taken));
}


// Does the mode in force take this map?
bool SkirmishScreenClass::Mode_Takes(int index)
{
	int const mode = Session.Options.GameMode;
	if (index < 0 || index >= Session.Scenarios.Count() || !GameModes::Offers_Map(mode, Session.Scenarios[index])) return(false);
	// Counting the seats reads the file, which also tells a map made for Sole Survivor; so the mode is asked again.
	int const players = Map_Count(index);
	return(MapTabs::Takes(GameModes::Offers_Map(mode, Session.Scenarios[index]), GameModes::At(mode).MapMaxPlayers, players));
}


// What PLAY would say of such a map in this mode; empty when the mode takes it.
std::string SkirmishScreenClass::Mode_Refusal(bool offered, int players) const
{
	GameModeType const & mode = GameModes::At(Session.Options.GameMode);
	if (MapTabs::Takes(offered, mode.MapMaxPlayers, players)) return(std::string());
	std::string const name = Shell_Upper(mode.Name);
	SkirmishStartRules::TeamCheckInput check = {};
	check.TotalPlayers = check.MaxPlayers = 1;
	check.MapMaxPlayers = mode.MapMaxPlayers;
	check.MapPlayerCount = players;
	check.MapOfferedByMode = offered;
	check.ModeNameUpper = name.c_str();
	return(SkirmishStartRules::Validate(check));
}


// Why the mode would refuse a random map of the present settings; empty when it would not.
std::string SkirmishScreenClass::Random_Refusal(void) const
{
	return(Mode_Refusal(Mode_Has_Random(), RandomMapGen.SeedData.NumPlayers));
}


// Are random maps played in this mode at all? Horde Defence has its own maps only.
bool SkirmishScreenClass::Mode_Has_Random(void) const
{
	return(GameModes::Offers_Map(Session.Options.GameMode, RANDOM_MAP_FILE_NAME));
}


// The generated map's number if one is built that the mode takes, else -1.
int SkirmishScreenClass::Built_Random(void)
{
	int const random = RandomBuilt ? Random_Index() : -1;
	return(Mode_Takes(random) ? random : -1);
}


// The Custom tab was left with nothing selected: the setup remembers the map the maps tab goes back to.
void SkirmishScreenClass::Remember_Listed(void)
{
	int const pick = Listed_Pick(LastListedMap.c_str(), false);
	if (pick >= 0) LastSkirmishMap = Session.Scenarios[pick]->Get_Filename();
}


// No map picked: the seats get the full table and PLAY waits.
void SkirmishScreenClass::Clear_Map(void)
{
	MapIndex = -1;
	PreviewPixels.clear();
	PreviewWidth = PreviewHeight = 0;
	memset(Waypoints, 0, sizeof(Waypoints));
}


// Opens a tab over the map list and selects what stands on it (maptabs.h). Nothing is built by that.
void SkirmishScreenClass::Open_Tab(int tab)
{
	if (tab == Tab || tab < 0 || tab >= Tab_Count()) return;
	if (Live) LastLiveTab = tab;
	if (Live && tab == TAB_MISSIONS) {
		Transition_Tab(Tab, tab);
		Tab = TAB_MISSIONS;
		TabFocus = MapTabs::FOCUS_NONE;
		GenMode = false;
		Scroll = 0;
		Status.clear();
		StatusError = false;
		PreviewPixels.clear();
		PreviewWidth = PreviewHeight = 0;
		memset(Waypoints, 0, sizeof(Waypoints));
		Build_Visible();
		int const pick = Pick_Mission(LastLiveMission.c_str(), false);
		if (pick >= 0) Select_Mission(pick);
		else MissionIndex = -1;
		Scroll_To_Selection();
		return;
	}
	int const last = Mode_Takes(LastCustom) ? LastCustom : -1;
	int const pick = MapTabs::Pick(tab, last, Built_Random(), Listed_Pick(LastListedMap.c_str(), false), Listed_Pick(""));
	Transition_Tab(Tab, tab);
	Tab = tab;
	TabFocus = MapTabs::FOCUS_NONE;
	Scroll = 0;
	Status.clear();
	StatusError = false;
	Clear_Map();
	Build_Visible();
	if (pick >= 0 && (Tab == MapTabs::TAB_CUSTOM || Map_Kind(pick) != MAPKIND_CUSTOM)) Select_Map(pick);
	Scroll_To_Selection();
}


// The session lists the generated map only while the game runs. Its working file is still there after a restart, so a
// setup that was left with it gets it back; GenChanged says whether the remembered settings have moved on since.
void SkirmishScreenClass::Restore_Random_Map(void)
{
	if (!CCFileClass(RANDOM_MAP_FILE_NAME).Is_Available()) return;
	MapSeedClass & seed = RandomMapGen.SeedData;
	MapSeedClass set;
	set.Copy_Settings(seed);
	char * digest = nullptr;
	std::string wanted;
	{
		PlayedSettingsClass const played;
		digest = CalcRandomMapDigest();
		wanted = digest;
		delete [] digest;
	}
	bool const read = seed.Load_File(RANDOM_MAP_FILE_NAME);
	digest = CalcRandomMapDigest();
	std::string const held = digest;
	delete [] digest;
	std::string const name = seed.MapDescription;
	int const heldseed = seed.Seed;
	seed.Copy_Settings(set);

	RandomBuilt = MapTabs::Built(read, stricmp(LastSkirmishMap.c_str(), RANDOM_MAP_FILE_NAME) == 0, wanted == held);
	GenChanged = wanted != held;
	if (RandomBuilt) GenShownSeed = heldseed;
	if (RandomBuilt && Random_Index() < 0) {
		Session.Scenarios.Add(new MultiMission(RANDOM_MAP_FILE_NAME, name.c_str(), held.c_str()));
	}
}


void SkirmishScreenClass::Reroll_Seed(void)
{
	RandomMapGen.SeedData.Seed = MapTabs::Fresh_Seed(GetTickCount(), RandomMapGen.SeedData.Seed);
}


void SkirmishScreenClass::New_Map(void)
{
	if (Generating || !Mode_Has_Random()) return;
	GameModeType const & mode = GameModes::At(Session.Options.GameMode);
	int const max_players = std::min(mode.MaxPlayers, MapSeedClass::Player_Limit());
	auto const players = MapTabs::Random_Players(Open_Slots(), mode.MinPlayers, max_players, mode.MapMaxPlayers);
	if (players.Low > players.High) {
		Status = "TOO MANY PLAYERS FOR THIS MODE";
		StatusError = true;
		return;
	}

	MapSeedClass & seed = RandomMapGen.SeedData;
	int const previous = seed.Seed;
	LoadedSaved.clear();
	GenSymmetryCustom = true;
	// Mountains and water can leave too little ground for all the starts.
	RMGProgressPress const press;
	for (int attempt = 0; attempt < 3; ++attempt) {
		seed.NumPlayers = Sim_Random_Pick(players.Low, players.High);
		// Randomize picks both dimensions from the sizes scaled to the player count.
		seed.Randomize();
		seed.Symmetry = Sim_Random_Pick(0, SYMMETRY_COUNT - 1);
		if (GameFirestorm && Session.Options.IonStorms < 0 && (seed.Biome == BIOME_MUTATED || seed.Biome == BIOME_PACIFICNW)) {
			seed.UseIonStorms = Sim_Percent_Chance(50);
		}
		if (seed.Seed == previous) Reroll_Seed();
		if (Generate("new")) break;
	}
	Build_Visible();
	Scroll_To_Selection();
}


bool SkirmishScreenClass::Open_New_Map(void)
{
	if (!Live || Generating) return(false);
	MapSettings::MapKind const initial_kind = On_Missions_Tab()
		? MapSettings::MapKind::MISSION
		: MapSettings::MapKind::BATTLE;
	ShellNewMapResult created;
	if (!Shell_New_Map_Dialog(initial_kind, GameFirestorm, created)) {
		Dirty = true;
		return(false);
	}

	if (created.Kind == MapSettings::MapKind::MISSION) {
		Load_Missions();
		int const pick = Pick_Mission(created.ScenarioName.c_str(), false);
		if (pick < 0) {
			Status = "NEW MISSION COULD NOT BE LISTED";
			StatusError = true;
			Dirty = true;
			return(false);
		}
		if (!Matches_Mission_Filter(pick)) {
			MissionGameFilter = MAPKIND_ANY;
			MissionSideFilter = MSIDE_ALL;
		}
		Tab = TAB_MISSIONS;
		LastLiveTab = TAB_MISSIONS;
		TabFocus = MapTabs::FOCUS_NONE;
		GenMode = false;
		Build_Visible();
		Select_Mission(pick);
		Scroll_To_Selection();
		Dirty = true;
		return(Start_Game());
	}

	Tab = MapTabs::TAB_CUSTOM;
	LastLiveTab = MapTabs::TAB_CUSTOM;
	TabFocus = MapTabs::FOCUS_NONE;
	GenMode = false;
	LoadedSaved.clear();
	if (created.Firestorm != GameFirestorm && Addon_Installed(ADDON_FIRESTORM)) {
		Set_Game(created.Firestorm);
	}

	int found = -1;
	for (int i = 0; i < Session.Scenarios.Count(); ++i) {
		if (stricmp(Session.Scenarios[i]->Get_Filename(), created.ScenarioName.c_str()) == 0) {
			found = i;
			break;
		}
	}
	if (found >= 0) {
		CCFileClass file(created.ScenarioName.c_str());
		INIClass ini;
		if (Load_Map_INI_Header(file, ini)) {
			char name[64] = {};
			ini.Get_String("Basic", "Name", "Custom map", name, sizeof(name));
			Session.Scenarios[found]->Set_Description(name);
		}
		char digest[32] = {};
		if (Scenario_File_Digest(created.ScenarioName.c_str(), digest, sizeof(digest))) {
			Session.Scenarios[found]->Set_Digest(digest);
		}
		if (found < (int)MapCounts.size()) MapCounts[found] = -1;
		if (found < (int)MapKinds.size()) MapKinds[found] = -1;
	} else {
		Add_Custom_Maps();
		if ((int)MapCounts.size() < Session.Scenarios.Count()) {
			MapCounts.resize(Session.Scenarios.Count(), -1);
		}
		if ((int)MapKinds.size() < Session.Scenarios.Count()) {
			MapKinds.resize(Session.Scenarios.Count(), -1);
		}
		for (int i = 0; i < Session.Scenarios.Count(); ++i) {
			if (stricmp(Session.Scenarios[i]->Get_Filename(), created.ScenarioName.c_str()) == 0) {
				found = i;
				break;
			}
		}
	}
	if (found < 0) {
		Status = "NEW MAP COULD NOT BE LISTED";
		StatusError = true;
		Dirty = true;
		return(false);
	}

	if (!Mode_Takes(found)) {
		Session.Options.GameMode = 0;
		Mode_Changed();
	}
	Tab = MapTabs::TAB_CUSTOM;
	LastLiveTab = MapTabs::TAB_CUSTOM;
	Build_Visible();
	Select_Map(found);
	Scroll_To_Selection();
	Dirty = true;
	return(Start_Game());
}


void SkirmishScreenClass::Select_Map(int index)
{
	if (index < 0 || index >= Session.Scenarios.Count()) {
		return;
	}

	char const * filename = Session.Scenarios[index]->Get_Filename();
	if (!CCFileClass(filename).Is_Available()) {
		Status = "MAP FILE MISSING";
		StatusError = true;
		return;
	}
	if (!Set_Scenario_Info_From_Index(index)) {
		return;
	}

	MapIndex = index;
	LifeformsCacheMap = -2;
	Session.Options.ScenarioIndex = index;
	LastSkirmishMap = filename;
	int const tab = MapTabs::Tab_Of(index, Random_Index(), Map_Kind(index) == MAPKIND_CUSTOM);
	if (tab == MapTabs::TAB_MAPS) LastListedMap = filename;
	else LastCustom = index;
	if (Live) LastLiveTab = tab;
	if (tab != Tab) {
		Tab = tab;
		TabFocus = MapTabs::FOCUS_NONE;
		Build_Visible();
	}
	Status.clear();
	StatusError = false;

	PreviewPixels.clear();
	PreviewWidth = PreviewHeight = 0;
	memset(Waypoints, 0, sizeof(Waypoints));

	MapPreviewClass preview;
	PreviewSource = ModeMaps::PreviewSource::Embedded;
	if (stricmp(filename, RANDOM_MAP_FILE_NAME) == 0) {
		preview.Read_PCX_Preview("RandMap.img");
	} else if (!ModeMaps::Upgrade_Preview(preview, filename, Session.Options.GameMode, PreviewSource)) {
		preview.Read_INI_Preview(filename);
	}
	Show_Preview(preview);

	// The seats are fitted to the map, except to a map the generator builds while it is open: its
	// previews pass through player counts on the way to the one wanted, and the seats are fitted
	// when the generator closes (Leave_Generator) or refused at PLAY (Start_Game).
	if (!GenMode) {
		Fit_Starts_To_Map();
		// A smaller map may seat fewer than are open now.
		Enforce_Slot_Limit();
	}
}


void SkirmishScreenClass::Show_Preview(MapPreviewClass & preview)
{
	XSurface * surface = preview.Get_Preview_Surface();
	if (surface != nullptr && surface->Bytes_Per_Pixel() == 2 && surface->Get_Width() > 0 && surface->Get_Height() > 0) {
		// A surface that could not be created does not lock, whatever size it reports.
		uint8_t const * base = (uint8_t const *)surface->Lock();
		if (base != nullptr) {
			PreviewWidth = surface->Get_Width();
			PreviewHeight = surface->Get_Height();
			PreviewPixels.assign((size_t)PreviewWidth * PreviewHeight, 0xFF000000u);
			bool is565 = Shell_Surface_Is_565();
			int stride = surface->Stride();
			for (int y = 0; y < PreviewHeight; y++) {
				uint16_t const * row = (uint16_t const *)(base + y * stride);
				uint32_t * out = &PreviewPixels[(size_t)y * PreviewWidth];
				for (int x = 0; x < PreviewWidth; x++) {
					unsigned p = row[x];
					unsigned r, g, b;
					if (is565) {
						r = (p >> 11) & 0x1F; g = (p >> 5) & 0x3F; b = p & 0x1F;
						r = (r << 3) | (r >> 2); g = (g << 2) | (g >> 4); b = (b << 3) | (b >> 2);
					} else {
						r = (p >> 10) & 0x1F; g = (p >> 5) & 0x1F; b = p & 0x1F;
						r = (r << 3) | (r >> 2); g = (g << 3) | (g >> 2); b = (b << 3) | (b >> 2);
					}
					out[x] = 0xFF000000u | (r << 16) | (g << 8) | b;
				}
			}
			surface->Unlock();
		}
	}

	for (int index2 = 0; index2 < MapPreviewClass::MAX_PREVIEW_WAYPOINTS; index2++) {
		Waypoints[index2].Valid = preview.Waypoints[index2].Valid;
		Waypoints[index2].X = preview.Waypoints[index2].NormX;
		Waypoints[index2].Y = preview.Waypoints[index2].NormY;
	}
}


// Start positions the selected map does not have go back to any, until a map has them again.
void SkirmishScreenClass::Fit_Starts_To_Map(void)
{
	int count = Map_Count(MapIndex);
	if (count <= 0) count = 8;
	for (int slot = 0; slot < SLOT_COUNT; slot++) {
		SlotType & entry = Slots[slot];
		if (entry.Start >= count) {
			HeldStart[slot] = entry.Start;
			entry.Start = -1;
		} else if (HeldStart[slot] >= 0 && HeldStart[slot] < count) {
			if (entry.Start < 0 && !Start_Taken(HeldStart[slot], slot)) entry.Start = HeldStart[slot];
			HeldStart[slot] = -1;
		}
	}
}


/*
**	The seats that play on the map. An observing local seat is not one of them.
*/
int SkirmishScreenClass::Open_Slots(void) const
{
	int count = 0;
	for (int slot = 0; slot < SLOT_COUNT; slot++) {
		if (slot == 0 && Observing) continue;
		if (Slots[slot].Status != SLOT_CLOSED) count++;
	}
	return(count);
}


bool SkirmishScreenClass::Color_Taken(int color, int except) const
{
	for (int slot = 0; slot < SLOT_COUNT; slot++) {
		if (slot == 0 && Observing) continue;
		if (slot != except && Slots[slot].Status != SLOT_CLOSED && Slots[slot].Color == color) return(true);
	}
	return(false);
}


bool SkirmishScreenClass::Start_Taken(int start, int except) const
{
	for (int slot = 0; slot < SLOT_COUNT; slot++) {
		if (slot == 0 && Observing) continue;
		if (slot != except && Slots[slot].Status != SLOT_CLOSED && Slots[slot].Start == start) return(true);
	}
	return(false);
}


char const * SkirmishScreenClass::Side_Name(int house) const
{
	if (house < 0) return("Random");
	for (int index = 0; index < HouseTypes.Count(); index++) {
		if (HouseTypes[index]->House == house) return(HouseTypes[index]->GivenName);
	}
	return("?");
}


// The side the picked mode seats everyone on, or -1. A seat keeps its own choice underneath,
// so it comes back when another mode is picked.
int SkirmishScreenClass::Forced_Side(void) const
{
	int const type = GameModes::Forced_House_Type(Session.Options.GameMode);
	return(type >= 0 && type < HouseTypes.Count() ? (int)HouseTypes[type]->House : -1);
}


unsigned SkirmishScreenClass::Side_Color(int house) const
{
	if (house < 0) return(SHELL_PANEL2);
	char const * name = Side_Name(house);
	if (strnicmp(name, "GDI", 3) == 0) return(SHELL_AMBER);
	if (strnicmp(name, "Nod", 3) == 0) return(SHELL_RED);
	return(SHELL_BLUE);
}


void SkirmishScreenClass::Cycle(int id, int slot, int direction)
{
	SlotType & entry = Slots[slot];

	switch (id) {
		case SK_SLOT_TYPE: {
			if (entry.Status == SLOT_HUMAN) return;

			// A closed seat cannot be opened while the map has no room left for another player.
			if (entry.Status == SLOT_CLOSED && Open_Slots() >= Map_Max()) return;
			int const order[] = {SLOT_CLOSED, DIFF_EASY, DIFF_NORMAL, DIFF_HARD};
			int at = 0;
			for (int i = 0; i < 4; i++) if (order[i] == entry.Status) at = i;
			at = (at + direction + 4) % 4;
			entry.Status = order[at];
			HeldStatus[slot] = SLOT_CLOSED;
			if (entry.Status != SLOT_CLOSED) Settle_Seat(slot);
			break;
		}

		case SK_SLOT_SIDE: {
			// The local seat can also watch: Observer follows the sides in its list. The side
			// it last had is kept, so it returns there on leaving Observer.
			int const extra = Table_Seats();
			SkirmishStartRules::SideCycleInput in;
			in.IsHuman = entry.Status == SLOT_HUMAN;
			in.MayObserve = !Live;
			in.Observing = Observing;
			in.Side = entry.Side;
			in.Team = entry.Team;
			in.ForcedSide = Forced_Side();
			in.Direction = direction;
			in.OpenPlayingSlots = Open_Slots();
			in.MapMaxPlayers = Map_Max();
			in.ExtraObserverSeatOpen = extra < SLOT_COUNT && Slots[extra].Status != SLOT_CLOSED;
			in.ExtraObserverSeatNumber = extra + 1;
			in.Houses = Houses;
			SkirmishStartRules::SideCycleResult const result = SkirmishStartRules::Apply_Side_Cycle(in);
			if (!result.Error.empty()) {
				Status = result.Error;
				StatusError = true;
				return;
			}
			if (!result.Changed) {
				return;
			}
			Observing = result.Observing;
			entry.Side = result.Side;
			entry.Team = result.Team;
			if (result.LeftObserver) {
				if (StatusError) {
					Status.clear();
					StatusError = false;
				}
				if (Color_Taken(entry.Color, slot)) {
					for (int c = 0; c < PlayerColors::COUNT; c++) {
						if (!Color_Taken(c, slot)) {
							entry.Color = c;
							break;
						}
					}
				}
				if (entry.Start >= 0 && Start_Taken(entry.Start, slot)) entry.Start = -1;
			}
			break;
		}

		case SK_SLOT_TEAM:
			if (entry.Status == SLOT_HUMAN && Observing) return;
			if (GameModes::At(Session.Options.GameMode).Teams == MODETEAMS_NONE && !Horde::Setup_Versus(Session.Options.GameMode, Session.Options.HordeSetup)) return;
			entry.Team = (entry.Team + direction + 5) % 5;
			break;

		case SK_SLOT_STYLE:
			if (entry.Status == SLOT_HUMAN) return;
			entry.Style = (std::clamp(entry.Style, 0, (int)AIP_RANDOM) + (direction < 0 ? -1 : 1) + AIP_RANDOM + 1) % (AIP_RANDOM + 1);
			break;
		case SK_SLOT_START: {
			if (Is_Sole_Survivor_Active()) return;
			if (entry.Status == SLOT_HUMAN && Observing) return;
			int count = Map_Count(MapIndex);
			if (count <= 0) count = MAX_START_POSITIONS;
			count = std::min(count, MAX_START_POSITIONS);
			int value = entry.Start;
			for (int tries = 0; tries <= count + 1; tries++) {
				value += direction;
				if (value >= count) value = -1;
				if (value < -1) value = count - 1;
				if (value == -1 || !Start_Taken(value, slot)) break;
			}
			entry.Start = value;
			HeldStart[slot] = -1;
			break;
		}

		case SK_SLOT_COLOR: {
			if (entry.Status == SLOT_HUMAN && Observing) return;
			int low = entry.Status == SLOT_HUMAN ? 0 : -1;
			int value = entry.Color;
			for (int tries = 0; tries <= PlayerColors::COUNT + 1; tries++) {
				value = PlayerColors::Step(value, direction, low);
				if (value == -1 || !Color_Taken(value, slot)) break;
			}
			entry.Color = value;
			break;
		}
	}
}


bool SkirmishScreenClass::Tick(DWORD now)
{
	Discord_Presence(Live ? "Setting up the map editor" : "Setting up a skirmish", GameModes::Active().Name);

	if (!GenMode && !On_Missions_Tab() && MapIndex >= 0 && MapIndex < Session.Scenarios.Count() && now - PreviewPoll >= 500) {
		PreviewPoll = now;
		MapPreviewClass preview;
		if (ModeMaps::Upgrade_Preview(preview, Session.Scenarios[MapIndex]->Get_Filename(), Session.Options.GameMode, PreviewSource)) {
			Show_Preview(preview);
			return true;
		}
	}

	// Player counts are read from the map files a few at a time, so the screen opens at once.
	bool changed = false;
	for (int step = 0; step < 2 && CountCursor < (int)MapCounts.size(); step++, CountCursor++) {
		if (MapCounts[CountCursor] < 0) {
			Map_Count(CountCursor);
			changed = true;
		}
	}
	if (!On_Missions_Tab() && changed && (Filter != 0 || CountCursor >= (int)MapCounts.size() || (CountCursor % 16) == 0)) {
		Build_Visible();
		return(true);
	}

	// Live preview: once the settings have rested for a moment the map is built again, so the
	// preview follows the sliders and menus. Maps that take too long to build are left to the
	// GENERATE button.
	// Not while a seed is typed: the input drained after a build would take the digits typed meanwhile.
	if (GenMode && GenPending && !Generating && !Naming && !Deleting && !SeedEditing && now - GenChangeTick >= 250) {
		GenPending = false;
		// Settings put back to those of the map on show need no build.
		if (GenStale && !GenShownKey.empty() && MapIndex >= 0 && MapIndex == Random_Index() && Gen_Settings_Key() == GenShownKey) {
			GenStale = false;
			GenChanged = false;
			Dirty = true;
			return(true);
		}
		if (Live_Preview_Allowed()) {
			Generate("live");
			return(true);
		}
		Dirty = true;
		return(true);
	}
	if ((Editing || Naming) && (now / 500) % 2 != ((now - 16) / 500) % 2) {
		return(true);
	}
	return(false);
}


void SkirmishScreenClass::Render(ShellCanvasClass & canvas)
{
	bool const missions_tab = On_Missions_Tab();
	bool const ready = missions_tab ? (MissionIndex >= 0 && MissionIndex < (int)Missions.size()) : (MapIndex >= 0);
	std::vector<ShellTileType> tiles;
	if (!missions_tab) {
		char buffer[64];
		snprintf(buffer, sizeof(buffer), Observing ? "%d / %d + OBS" : "%d / %d", Open_Slots(), Map_Max());
		tiles.push_back({"PLAYERS", buffer, SHELL_WHITE, SHELL_BLACK});
	}
	tiles.push_back({"STATUS", StatusError ? "CHECK SETUP" : (!ready ? (missions_tab ? "NO MISSION" : "NO MAP") : "READY"),
		StatusError ? SHELL_RED : (!ready ? SHELL_AMBER : SHELL_GREEN), SHELL_BLACK});
	Header(canvas, Live ? "MAP EDITOR" : "SKIRMISH", "", tiles);

	float top = SHELL_BODY_Y;

	// The three panels share one height, taken from what the rules panel needs: the table of
	// players starts below it, and the whole stack ends above the buttons at the foot.
	float height = MAP_PANEL_H;
	Render_Maps(canvas, SHELL_MARGIN, top, 820.0f, height);
	if (missions_tab) {
		if (!PreviewPixels.empty()) {
			Render_Preview(canvas, SHELL_MARGIN + 844.0f, top, 1180.0f, height);
			Render_Mission_Details(canvas, SHELL_MARGIN + 2048.0f, top, SHELL_CONTENT_W - 2048.0f, height);
		} else {
			Render_Mission_Details(canvas, SHELL_MARGIN + 844.0f, top, SHELL_CONTENT_W - 844.0f, height);
		}
	} else {
		Render_Preview(canvas, SHELL_MARGIN + 844.0f, top, 1180.0f, height);
		Render_Rules(canvas, SHELL_MARGIN + 2048.0f, top, SHELL_CONTENT_W - 2048.0f, height);
		Render_Players(canvas, SHELL_MARGIN, top + height + 28.0f, SHELL_CONTENT_W);
	}

	Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, "MAIN MENU", SK_BACK, 0, false);
	if (Live) {
		Button(canvas, SHELL_MARGIN + 464.0f, SHELL_FOOT_Y, 380.0f, SHELL_FOOT_H, "NEW MAP", SK_NEW_MAP, 0, false, !Generating);
		Tip(SHELL_MARGIN + 464.0f, SHELL_FOOT_Y, 380.0f, SHELL_FOOT_H,
			"Create a blank battle or mission map and open it in the editor.");
	}
	Button(canvas, SHELL_MARGIN + SHELL_CONTENT_W - 560.0f, SHELL_FOOT_Y, 560.0f, SHELL_FOOT_H, Live ? "OPEN EDITOR" : "PLAY", SK_PLAY, 0, true, ready && !Generating);
	if (Live) {
		Tip(SHELL_MARGIN + SHELL_CONTENT_W - 560.0f, SHELL_FOOT_Y, 560.0f, SHELL_FOOT_H,
			missions_tab
				? "Opens the mission with time held and shroud away. Campaign progress, profile and saves stay untouched."
				: "Opens the map with time held, ready to be changed. Offline and unrated. The map file stays as it is.");
	}
	// While the generator is open its messages show in its own status slot only.
	if (!Status.empty() && !GenMode && !Generating) {
		canvas.Text(SHELL_MARGIN + SHELL_CONTENT_W - 600.0f, SHELL_FOOT_Y + 38.0f, Status.c_str(), SHELL_FONT_MONO, 26.0f, StatusError ? SHELL_RED : SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);
	}

	// The random map generator opens as a window of its own over the setup: the map it makes
	// on the left, its settings on the right. A window hides the tips of what lies under it.
	if (GenMode) {
		Clear_Tips();
		Darken_Page(canvas, 170);
		Hit(0.0f, 0.0f, (float)SHELL_DESIGN_WIDTH, (float)SHELL_DESIGN_HEIGHT, SK_GEN_BLOCK, 0);
		float bw = 3000.0f;
		float bh = 1440.0f;
		float bx = (SHELL_DESIGN_WIDTH - bw) / 2.0f;
		float by = (SHELL_DESIGN_HEIGHT - bh) / 2.0f + 40.0f;
		float pw = 1560.0f;
		Modal_Backing(canvas, bx, by, bw, bh);
		Render_Preview(canvas, bx, by, pw, bh);
		Render_Generator(canvas, bx + pw + 24.0f, by, bw - pw - 24.0f, bh);
		if (Naming) {
			Clear_Tips();
			Render_Name_Prompt(canvas);
		}
	}

	if (Deleting) {
		Clear_Tips();
		Render_Delete_Prompt(canvas);
	}
}


static void Map_Row_Hover(ShellCanvasClass & canvas, float x, float y, float w)
{
	Shell_Quiet_Ground(canvas, x, y, w, MAP_ROW_H - 4.0f);
}


void SkirmishScreenClass::Render_Map_Filters(ShellCanvasClass & canvas, float x, float y, float w)
{
	auto choice = [&](float left, float width, int id, int value, char const * label, bool selected) {
		bool const hover = Is_Hover(id, value);
		auto const mark = Shell_Open_Tab(canvas, left, y, width, 54.0f, selected, hover);
		canvas.Text(left + width / 2.0f, y + 14.0f, label, SHELL_FONT_MONO, 22.0f,
			selected ? mark.Ink : (hover ? SHELL_WHITE : SHELL_SOFT), SHELL_ALIGN_CENTER);
		Hit(left, y, width, 54.0f, id, value, SHELL_HIT_BUTTON);
	};

	if (GameFirestorm) {
		char const * const games[] = {"All official maps", "Tiberian Sun maps", "Firestorm maps"};
		for (int kind = MAPKIND_ANY; kind <= MAPKIND_FS; ++kind) {
			float const left = x + 16.0f + kind * 76.0f;
			choice(left, 72.0f, SK_KIND, kind, MapKindTag[kind], KindFilter == kind);
			Tip(left, y, 72.0f, 54.0f, games[kind]);
		}
	}

	bool const sole = Is_Sole_Survivor_Active();
	char const * const seats[] = {"ALL", "2", "3" EN_DASH "4", "5" EN_DASH "6", "7" EN_DASH "8"};
	char const * const arenas[] = {"ALL", "SOLE", "STD"};
	int const count = sole ? 3 : 5;
	float const step = sole ? 100.0f : 80.0f;
	float const start = x + w - 16.0f - count * step;
	canvas.Text(start - 14.0f, y + 16.0f, sole ? "ARENA" : "PLAYERS", SHELL_FONT_MONO, 19.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.08f);
	for (int index = 0; index < count; ++index) {
		float const left = start + index * step;
		choice(left, step - 4.0f, SK_FILTER, index, sole ? arenas[index] : seats[index], Filter == index);
		if (sole) Tip(left, y, step - 4.0f, 54.0f, index == 1 ? "Sole Survivor arenas" : (index == 2 ? "Standard maps" : "All arenas"));
	}
}


void SkirmishScreenClass::Render_Mission_Filters(ShellCanvasClass & canvas, float x, float y, float w)
{
	auto choice = [&](float left, float width, int id, int value, char const * label, bool selected) {
		bool const hover = Is_Hover(id, value);
		auto const mark = Shell_Open_Tab(canvas, left, y, width, 54.0f, selected, hover);
		canvas.Text(left + width / 2.0f, y + 14.0f, label, SHELL_FONT_MONO, 22.0f,
			selected ? mark.Ink : (hover ? SHELL_WHITE : SHELL_SOFT), SHELL_ALIGN_CENTER);
		Hit(left, y, width, 54.0f, id, value, SHELL_HIT_BUTTON);
	};

	if (Addon_Installed(ADDON_FIRESTORM)) {
		char const * const games[] = {"All missions", "Tiberian Sun missions", "Firestorm missions"};
		for (int kind = MAPKIND_ANY; kind <= MAPKIND_FS; ++kind) {
			float const left = x + 16.0f + kind * 76.0f;
			choice(left, 72.0f, SK_MISSION_GAME, kind, MapKindTag[kind], MissionGameFilter == kind);
			Tip(left, y, 72.0f, 54.0f, games[kind]);
		}
	}

	char const * const sides[MSIDE_COUNT] = {"ALL", "GDI", "NOD", "OWN"};
	char const * const side_tips[MSIDE_COUNT] = {"All missions", "GDI campaign missions", "Nod campaign missions", "Your saved missions"};
	float const step = 80.0f;
	float const start = x + w - 16.0f - (float)MSIDE_COUNT * step;
	for (int side = 0; side < MSIDE_COUNT; ++side) {
		float const left = start + side * step;
		choice(left, step - 4.0f, SK_MISSION_SIDE, side, sides[side], MissionSideFilter == side);
		Tip(left, y, step - 4.0f, 54.0f, side_tips[side]);
	}
}


void SkirmishScreenClass::Render_Mission_Details(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	if (MissionIndex < 0 || MissionIndex >= (int)Missions.size()) {
		Panel_Head(canvas, x, y, w, "MSN", "MISSION", SHELL_BLUE);
		canvas.Text(x + w / 2.0f, y + h / 2.0f - 16.0f, "SELECT A MISSION", SHELL_FONT_DISPLAY, 32.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.12f);
		return;
	}

	MissionEntryType const & mission = Missions[MissionIndex];
	unsigned const accent = mission.Side == MSIDE_NOD ? SHELL_RED : (mission.Side == MSIDE_GDI ? SHELL_AMBER : SHELL_BLUE);
	float row = Panel_Head(canvas, x, y, w, "MSN", "BRIEFING", accent) + 20.0f;

	Fit_Line(canvas, x + 36.0f, row, w - 72.0f, mission.Name.c_str(), SHELL_FONT_DISPLAY, 36.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.04f);
	row += 62.0f;

	canvas.Text(x + 36.0f, row + 10.0f, "Difficulty", SHELL_FONT_BODY, 30.0f, SHELL_WHITE);
	char const * const diffs[DIFF_COUNT] = {"Easy", "Normal", "Hard"};
	char const * const diff_tips[DIFF_COUNT] = {"Play the mission on Easy.", "Play the mission on Normal.", "Play the mission on Hard."};
	float const dx = x + 260.0f;
	float const dw = 176.0f;
	for (int d = 0; d < DIFF_COUNT; ++d) {
		float const left = dx + d * (dw + 12.0f);
		bool const selected = MissionDifficulty == d;
		bool const hover = Is_Hover(SK_MISSION_DIFF, d);
		auto const mark = Shell_Open_Tab(canvas, left, row, dw, 54.0f, selected, hover);
		canvas.Text(left + dw / 2.0f, row + 12.0f, diffs[d], SHELL_FONT_BODY_BOLD, 26.0f,
			selected ? mark.Ink : (hover ? SHELL_WHITE : SHELL_SOFT), SHELL_ALIGN_CENTER);
		Hit(left, row, dw, 54.0f, SK_MISSION_DIFF, d, SHELL_HIT_BUTTON);
		Tip(left, row, dw, 54.0f, diff_tips[d]);
	}
	row += 74.0f;
	Shell_Row_Rule(canvas, x + 36.0f, row, w - 72.0f);
	row += 24.0f;

	if (mission.Briefing.empty()) {
		canvas.Text(x + 36.0f, row, "No briefing text.", SHELL_FONT_BODY, 28.0f, SHELL_MUTED);
		return;
	}

	float const textw = std::min(w - 72.0f, 1520.0f);
	float const availh = y + h - 28.0f - row;
	std::vector<std::string> paragraphs;
	size_t pos = 0;
	while (pos <= mission.Briefing.size()) {
		size_t const nl = mission.Briefing.find('\n', pos);
		std::string para = nl == std::string::npos ? mission.Briefing.substr(pos) : mission.Briefing.substr(pos, nl - pos);
		while (!para.empty() && (para.back() == '\r' || para.back() == ' ')) para.pop_back();
		size_t lead = 0;
		while (lead < para.size() && para[lead] == ' ') ++lead;
		if (lead > 0) para.erase(0, lead);
		paragraphs.push_back(std::move(para));
		if (nl == std::string::npos) break;
		pos = nl + 1;
	}

	float chosen_size = 20.0f;
	std::vector<std::string> lines;
	for (float size : {28.0f, 26.0f, 24.0f, 22.0f, 20.0f}) {
		std::vector<std::string> trial;
		float used = 0.0f;
		float const step = size * 1.45f;
		float const gap = size * 0.65f;
		bool had_text = false;
		bool pending_gap = false;
		for (std::string const & para : paragraphs) {
			if (para.empty()) {
				if (had_text) pending_gap = true;
				continue;
			}
			if (pending_gap) {
				trial.emplace_back();
				used += gap;
				pending_gap = false;
			}
			for (std::string const & line : Shell_Wrap(canvas, para.c_str(), SHELL_FONT_BODY, size, textw)) {
				trial.push_back(line);
				used += step;
			}
			had_text = true;
		}
		chosen_size = size;
		lines = std::move(trial);
		if (used <= availh) break;
	}

	float const step = chosen_size * 1.45f;
	float const gap = chosen_size * 0.65f;
	canvas.Set_Clip(x + 28.0f, row, w - 56.0f, std::max(0.0f, availh));
	for (std::string const & line : lines) {
		if (line.empty()) {
			row += gap;
			continue;
		}
		if (row + chosen_size > y + h - 20.0f) break;
		canvas.Text(x + 36.0f, row, line.c_str(), SHELL_FONT_BODY, chosen_size, SHELL_SOFT);
		row += step;
	}
	canvas.Clear_Clip();
}


void SkirmishScreenClass::Render_Maps(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);

	bool const custom = Tab == MapTabs::TAB_CUSTOM;
	bool const missions_tab = On_Missions_Tab();
	int const tabs_n = Tab_Count();
	char const * const tabs[3] = {"OFFICIAL", "CUSTOM", "MISSIONS"};
	char const * const tab_tips[3] = {
		"Maps included with the game.",
		"Generated maps and downloaded maps. Put MAP or MPR files in Maps\\Custom.",
		"Campaign missions and your own saved missions.",
	};
	float const tabw = (w - 32.0f - 8.0f * (tabs_n - 1)) / (float)tabs_n;
	for (int tab = 0; tab < tabs_n; tab++) {
		float const tx = x + 16.0f + tab * (tabw + 8.0f);
		bool const on = Tab == tab;
		bool const hover = Is_Hover(SK_TAB, tab);
		ShellFocusInkType const mark = Shell_Open_Tab(canvas, tx, y + 12.0f, tabw, 76.0f, on, hover);
		canvas.Text(tx + tabw / 2.0f, y + 34.0f, tabs[tab], SHELL_FONT_DISPLAY, 28.0f, on ? mark.Ink : (hover ? SHELL_WHITE : SHELL_MUTED), SHELL_ALIGN_CENTER, 0.1f);
		Hit(tx, y + 12.0f, tabw, 76.0f, SK_TAB, tab, SHELL_HIT_BUTTON);
		Tip(tx, y + 12.0f, tabw, 76.0f, tab_tips[tab]);
	}
	if (missions_tab) {
		Render_Mission_Filters(canvas, x, y + 100.0f, w);
	} else if (custom) {
		bool const offered = Mode_Has_Random();
		Button(canvas, x + 16.0f, y + 98.0f, w - 32.0f, 58.0f, "MAP GENERATOR", SK_GENERATOR, 0, false, offered && !Generating);
		Tip(x + 16.0f, y + 98.0f, w - 32.0f, 58.0f, offered ? "Choose terrain, size, starting positions and other settings." : "This mode uses its own maps.");
		if (TabFocus == MapTabs::FOCUS_GENERATOR) Shell_Key_Bar(canvas, x + 16.0f, y + 98.0f, 58.0f);
	} else {
		Render_Map_Filters(canvas, x, y + 100.0f, w);
	}

	bool const ss_active = Is_Sole_Survivor_Active();
	float const listy = y + MAP_LIST_TOP;
	float listh = y + h - 8.0f - listy;
	Scroll = std::clamp(Scroll, 0, std::max(0, (int)Visible.size() - ListRows));
	Hit(x, listy, w, listh, SK_MAP_LIST, 0);

	float rowx = x + 8.0f;
	float roww = w - 40.0f;
	for (int row = 0; row < ListRows && Scroll + row < (int)Visible.size(); row++) {
		int index = Visible[Scroll + row];
		float ry = listy + row * MAP_ROW_H;
		if (row + 1 < ListRows && Scroll + row + 1 < (int)Visible.size()) {
			Shell_Row_Rule(canvas, x + 24.0f, ry + MAP_ROW_H - 3.0f, w - 72.0f);
		}
		if (missions_tab) {
			MissionEntryType const & mission = Missions[index];
			bool const selected = index == MissionIndex;
			bool const hover = Is_Hover(SK_MISSION, index);
			ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
			if (selected) {
				mark = Shell_Focus(canvas, rowx, ry, roww, MAP_ROW_H - 4.0f);
			} else if (hover) {
				Map_Row_Hover(canvas, rowx, ry, roww);
			}
			unsigned const ink = selected ? mark.Ink : SHELL_WHITE;
			unsigned const sub = selected ? mark.InkSoft : SHELL_MUTED;
			unsigned const badge_ink = selected && mark.BarW > 0.0f ? mark.Accent : sub;
			char badge[24];
			if (mission.Side == MSIDE_OWN) {
				strcpy(badge, "OWN");
			} else {
				snprintf(badge, sizeof(badge), "%s %s", mission.Side == MSIDE_NOD ? "NOD" : "GDI", mission.Code.c_str());
			}
			float const badge_w = canvas.Measure(badge, SHELL_FONT_MONO, 22.0f);
			canvas.Text(rowx + roww - 20.0f, ry + 17.0f, badge, SHELL_FONT_MONO, 22.0f, badge_ink, SHELL_ALIGN_RIGHT);
			Render_Kind_Tag(canvas, rowx + roww - 32.0f - badge_w, ry + 14.0f, mission.Kind, selected ? &mark : nullptr);
			Fit_Line(canvas, rowx + 20.0f, ry + 13.0f, roww - 140.0f - badge_w, mission.Name.c_str(), SHELL_FONT_BODY, 28.0f, ink);
			Hit(rowx, ry, roww, MAP_ROW_H - 4.0f, SK_MISSION, index, SHELL_HIT_BUTTON);
			continue;
		}
		if (index <= -2) {
			// A saved generated map: picking it builds it again.
			SavedMapType const & saved = SavedMaps[-2 - index];
			bool chosen = !GenMode && Chosen_Saved() == index;
			bool const keyed = TabFocus == MapTabs::FOCUS_MAP + Scroll + row;
			bool over = Is_Hover(SK_SAVED, -2 - index) || keyed;
			ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
			if (chosen) {
				mark = Shell_Focus(canvas, rowx, ry, roww, MAP_ROW_H - 4.0f);
			} else if (over) {
				Map_Row_Hover(canvas, rowx, ry, roww);
			}
			if (keyed) Shell_Key_Bar(canvas, rowx, ry, MAP_ROW_H - 4.0f);
			char seats[16];
			snprintf(seats, sizeof(seats), "%dP", saved.Players);
			canvas.Text(rowx + roww - 76.0f, ry + 16.0f, seats, SHELL_FONT_MONO, 24.0f, chosen ? (mark.BarW > 0.0f ? mark.Accent : mark.InkSoft) : SHELL_MUTED, SHELL_ALIGN_RIGHT);
			Render_Kind_Tag(canvas, rowx + roww - 136.0f, ry + 14.0f, MAPKIND_GENERATED, chosen ? &mark : nullptr);
			Fit_Line(canvas, rowx + 20.0f, ry + 13.0f, roww - 320.0f, saved.Name.c_str(), SHELL_FONT_BODY, 28.0f, chosen ? mark.Ink : SHELL_WHITE);
			Hit(rowx, ry, roww, MAP_ROW_H - 4.0f, SK_SAVED, -2 - index, SHELL_HIT_BUTTON);

			// A cross at the end of the row deletes the saved map, after asking.
			bool crossover = Is_Hover(SK_SAVED_DELETE, -2 - index);
			float cx = rowx + roww - 44.0f;
			float cy = ry + (MAP_ROW_H - 4.0f) / 2.0f;
			unsigned crossink = crossover ? SHELL_RED : (chosen ? (mark.BarW > 0.0f ? mark.Accent : mark.InkSoft) : SHELL_MUTED);
			float line1[] = {cx - 10.0f, cy - 10.0f, cx + 10.0f, cy + 10.0f};
			float line2[] = {cx - 10.0f, cy + 10.0f, cx + 10.0f, cy - 10.0f};
			canvas.Polyline(line1, 2, crossover ? 5.0f : 3.0f, crossink);
			canvas.Polyline(line2, 2, crossover ? 5.0f : 3.0f, crossink);
			Hit(cx - 26.0f, ry, 52.0f, MAP_ROW_H - 4.0f, SK_SAVED_DELETE, -2 - index, SHELL_HIT_BUTTON);
			continue;
		}
		bool selected = index == MapIndex && !GenMode;
		bool const keyed = TabFocus == MapTabs::FOCUS_MAP + Scroll + row;
		bool hover = Is_Hover(SK_MAP, index) || keyed;
		ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
		if (selected) {
			mark = Shell_Focus(canvas, rowx, ry, roww, MAP_ROW_H - 4.0f);
		} else if (hover) {
			Map_Row_Hover(canvas, rowx, ry, roww);
		}
		if (keyed) Shell_Key_Bar(canvas, rowx, ry, MAP_ROW_H - 4.0f);
		unsigned ink = selected ? mark.Ink : SHELL_WHITE;
		unsigned sub = selected ? mark.InkSoft : SHELL_MUTED;
		// On the holotable the selected row's small value (its seats) takes the accent (decision 32).
		unsigned const seatink = selected && mark.BarW > 0.0f ? mark.Accent : sub;
		int count = MapCounts[index];
		char players[20];
		if (ss_active) {
			bool const free_map = (count == 0) || Session.Scenarios[index]->Is_Waypoint_Free() || Session.Scenarios[index]->Is_Sole_Survivor_Only();
			strcpy(players, free_map ? "16P FREE" : "16P");
		} else if (count > 0) {
			snprintf(players, sizeof(players), "%dP", count);
		} else {
			strcpy(players, count == 0 ? EN_DASH : "..");
		}
		float const badge_w = canvas.Measure(players, SHELL_FONT_MONO, 24.0f);
		// On the Custom tab the counts share the saved maps' column, left of their delete cross.
		float const seatend = custom ? 76.0f : 20.0f;
		float const tagend = custom ? std::max(136.0f, seatend + 16.0f + badge_w) : seatend + 16.0f + badge_w;
		canvas.Text(rowx + roww - seatend, ry + 16.0f, players, SHELL_FONT_MONO, 24.0f, seatink, SHELL_ALIGN_RIGHT);
		Render_Kind_Tag(canvas, rowx + roww - tagend, ry + 14.0f, Map_Kind(index), selected ? &mark : nullptr);
		std::string const title = Shown_Name(std::string(MapTabs::List_Title(Session.Scenarios[index]->Description())));
		Fit_Line(canvas, rowx + 20.0f, ry + 13.0f, roww - (custom ? 212.0f : 156.0f) - badge_w, title.c_str(), SHELL_FONT_BODY, 28.0f, ink);
		Hit(rowx, ry, roww, MAP_ROW_H - 4.0f, SK_MAP, index, SHELL_HIT_BUTTON);
	}

	if (Visible.empty()) {
		char const * const none = missions_tab ? (MissionSideFilter == MSIDE_OWN ? "NO OWN MISSIONS YET" : "NO MATCHING MISSIONS")
			: (custom ? (Mode_Has_Random() ? "NO CUSTOM MAPS YET" : "NO CUSTOM MAPS FOR THIS MODE")
			: (CountCursor < (int)MapCounts.size() ? "INDEXING MAPS" ELLIPSIS : "NO MATCHING MAPS"));
		canvas.Text(x + w / 2.0f, listy + 60.0f, none, SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
	}

	// The scroll bar doubles as a track to jump through a long list.
	if ((int)Visible.size() > ListRows) {
		float const barx = x + w - 24.0f;
		canvas.Fill(barx, listy, 8.0f, listh, SHELL_RULE);
		float thumb = std::max(48.0f, listh * ListRows / Visible.size());
		float range = (float)(Visible.size() - ListRows);
		float ty = listy + (listh - thumb) * (Scroll / range);
		canvas.Fill(barx, ty, 8.0f, thumb, Is_Hover_Id(SK_SCROLL) ? SHELL_WHITE : SHELL_SOFT);
		Hit(barx - 12.0f, listy, 32.0f, listh, SK_SCROLL, 0, SHELL_HIT_DRAG);
	}
}


void SkirmishScreenClass::Render_Preview(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);

	float infoh = 112.0f;
	float areax = x + 24.0f;
	float areay = y + 24.0f;
	float areaw = w - 48.0f;
	float areah = h - infoh - 48.0f;

	float imagex = areax + 24.0f;
	float imagey = areay + 24.0f;
	float imagew = areaw - 48.0f;
	float imageh = areah - 48.0f;
	bool randomshown = MapIndex >= 0 && MapIndex == Random_Index();
	if (Generating) {
		// The map on show stays, dimmed, under the ring while the next one is built.
		if (randomshown && !PreviewPixels.empty()) {
			float scale = std::min(imagew / PreviewWidth, imageh / PreviewHeight);
			float dw = PreviewWidth * scale;
			float dh = PreviewHeight * scale;
			float dx = imagex + (imagew - dw) / 2.0f;
			float dy = imagey + (imageh - dh) / 2.0f;
			canvas.Draw_Pixels(PreviewPixels.data(), PreviewWidth, PreviewHeight, dx, dy, dw, dh);
			canvas.Fill(dx, dy, dw, dh, SHELL_BLACK, 170);
		}
		float cx = imagex + imagew / 2.0f;
		float cy = imagey + imageh / 2.0f;
		float t = GetTickCount() / 1000.0f;
		canvas.Ellipse_Outline(cx, cy - 60.0f, 120.0f, 120.0f, 3.0f, SHELL_RULE2);
		canvas.Arc(cx, cy - 60.0f, 120.0f, 120.0f, std::fmod(t * 240.0f, 360.0f), 90.0f, 8.0f, Shell_Highlight(canvas));
		canvas.Text(cx, cy + 100.0f, Gen_Progress_Text(), SHELL_FONT_DISPLAY, 32.0f, SHELL_WHITE, SHELL_ALIGN_CENTER, 0.12f);
		float barw = imagew * 0.6f;
		float fraction = std::clamp(RMGProgressPercent / 100.0f, 0.0f, 1.0f);
		canvas.Fill(cx - barw / 2.0f, cy + 170.0f, barw, 8.0f, SHELL_RULE);
		canvas.Fill(cx - barw / 2.0f, cy + 170.0f, barw * fraction, 8.0f, Shell_Highlight(canvas));
		char percent[16];
		snprintf(percent, sizeof(percent), "%d%%", RMGProgressPercent);
		canvas.Text(cx, cy + 200.0f, percent, SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_CENTER);
	} else if (GenMode && !randomshown) {
		canvas.Text(imagex + imagew / 2.0f, imagey + imageh / 2.0f - 40.0f, "NO MAP GENERATED YET", SHELL_FONT_DISPLAY, 32.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.12f);
		canvas.Text(imagex + imagew / 2.0f, imagey + imageh / 2.0f + 20.0f, "SET IT UP ON THE RIGHT, THEN GENERATE", SHELL_FONT_MONO, 22.0f, SHELL_RULE2, SHELL_ALIGN_CENTER, 0.14f);
	} else if (!PreviewPixels.empty()) {
		float scale = std::min(imagew / PreviewWidth, imageh / PreviewHeight);
		float dw = PreviewWidth * scale;
		float dh = PreviewHeight * scale;
		float dx = imagex + (imagew - dw) / 2.0f;
		float dy = imagey + (imageh - dh) / 2.0f;
		canvas.Draw_Pixels(PreviewPixels.data(), PreviewWidth, PreviewHeight, dx, dy, dw, dh);

		// Start positions, with the seat that claimed each one in its color.
		// Sole Survivor uses seeded free-spread placement rather than fixed numbered waypoints.
		for (int index = 0; !Is_Sole_Survivor_Active() && index < MapPreviewClass::MAX_PREVIEW_WAYPOINTS; index++) {
			if (!Waypoints[index].Valid) continue;
			float px = dx + Waypoints[index].X * dw;
			float py = dy + Waypoints[index].Y * dh;
			int owner = -1;
			for (int slot = 0; slot < SLOT_COUNT; slot++) {
				if (slot == 0 && Observing) continue;
				if (Slots[slot].Status != SLOT_CLOSED && Slots[slot].Start == index) owner = slot;
			}
			unsigned fill = SHELL_BLACK;
			if (owner >= 0 && Slots[owner].Color >= 0) {
				fill = Shell_Colorref_To_RGB(PlayerColorTable[Slots[owner].Color]);
			}
			// Filled, on a dark patch so it reads on any ground: a claimed start in its seat's colour, a free one white.
			// The local seat claims a free start or gives back its own; a free one fills white under the pointer.
			bool const pickable = !Observing && (owner < 0 || owner == 0);
			bool const over = pickable && owner < 0 && Is_Hover(SK_PREVIEW_START, index);
			if (pickable) {
				Hit(px - 30.0f, py - 30.0f, 60.0f, 60.0f, SK_PREVIEW_START, index, SHELL_HIT_BUTTON);
			}
			if (Holo_Drawing(canvas)) {
				unsigned const pcol = owner >= 0 ? fill : 0xD8E0DB;
				canvas.Ellipse(px, py, 20.0f, 20.0f, over ? SHELL_WHITE : 0x010605, over ? 255 : 224);
				canvas.Ellipse_Outline(px, py, 19.0f, 19.0f, 3.0f, over ? SHELL_WHITE : pcol, owner >= 0 || over ? 255 : 165);
				char label[8];
				if (owner >= 0) snprintf(label, sizeof(label), "P%d", owner + 1);
				else snprintf(label, sizeof(label), "%d", index + 1);
				canvas.Text(px, py - 11.0f, label, SHELL_FONT_MONO, 20.0f, over ? SHELL_BLACK : pcol, SHELL_ALIGN_CENTER);
			} else {
				float const r = owner >= 0 ? 14.0f : (over ? 18.0f : 10.0f);
				Shell_Popup_Ground(canvas, px - 18.0f, py - 18.0f, 36.0f, 36.0f);
				canvas.Fill(px - r, py - r, r * 2.0f, r * 2.0f, owner >= 0 ? fill : SHELL_WHITE);
				char label[8];
				if (owner >= 0) {
					snprintf(label, sizeof(label), "P%d", owner + 1);
				} else {
					snprintf(label, sizeof(label), "%d", index + 1);
				}
				canvas.Fill(px + 24.0f, py - 18.0f, canvas.Measure(label, SHELL_FONT_MONO, 22.0f) + 16.0f, 36.0f, SHELL_BLACK, 200);
				canvas.Text(px + 32.0f, py - 13.0f, label, SHELL_FONT_MONO, 22.0f, SHELL_WHITE);
			}
		}
		if (Holo_Drawing(canvas)) {
			// MenuStudio viewfinder corner L-brackets (#E5E9CE, skirmish.js:55-58).
			for (int ix : {-1, 1}) {
				for (int iy : {-1, 1}) {
					float const ax = ix > 0 ? dx + dw + 10.0f : dx - 10.0f;
					float const ay = iy > 0 ? dy + dh + 10.0f : dy - 10.0f;
					float const br[6] = {ax - ix * 46.0f, ay, ax, ay, ax, ay - iy * 34.0f};
					canvas.Polyline(br, 3, 4.0f, 0xE5E9CE);
				}
			}
		}
	} else {
		canvas.Text(imagex + imagew / 2.0f, imagey + imageh / 2.0f - 20.0f, MapIndex >= 0 ? "NO PREVIEW" : "SELECT A MAP", SHELL_FONT_DISPLAY, 32.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.12f);
	}
	// On the page itself PLAY takes the map in the picture, so the note says which one that is. The page
	// under the open generator shows none.
	if (!Generating && randomshown && (!GenMode || y > SHELL_BODY_Y) && (GenMode ? GenStale : (GenFailed || GenChanged))) {
		char const * note = GenFailed ? "NOT BUILT " DOT " TRY ANOTHER SEED" : "SETTINGS CHANGED " DOT " GENERATE TO UPDATE";
		if (!GenMode) note = GenFailed ? "NOT BUILT " DOT " THIS IS THE MAP BEFORE IT" : "BUILT BEFORE THE SETTINGS CHANGED";
		float nw = canvas.Measure(note, SHELL_FONT_MONO, 20.0f, 0.12f) + 32.0f;
		canvas.Fill(imagex + (imagew - nw) / 2.0f, imagey, nw, 44.0f, SHELL_AMBER);
		canvas.Text(imagex + imagew / 2.0f, imagey + 10.0f, note, SHELL_FONT_MONO, 20.0f, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.12f);
	}

	float infoy = y + h - infoh;
	float const buttonw = 432.0f;
	if (!GenMode && !On_Missions_Tab()) {
		bool const offered = Mode_Has_Random();
		float const bx = x + w - buttonw - 24.0f;
		Button(canvas, bx, infoy + 14.0f, buttonw, 76.0f, "RANDOM MAP", SK_RANDOM_MAP, 0, false, offered && !Generating);
		Tip(bx, infoy + 14.0f, buttonw, 76.0f, offered ? "Generate a new map with random settings for the current players." : "This mode uses its own maps.");
		if (TabFocus == MapTabs::FOCUS_NEW_MAP) Shell_Key_Bar(canvas, bx, infoy + 14.0f, 76.0f);
	}
	if (On_Missions_Tab() && MissionIndex >= 0 && MissionIndex < (int)Missions.size()) {
		Marquee(canvas, x + 32.0f, infoy + 38.0f, w - 64.0f, Missions[MissionIndex].Name.c_str(), SHELL_FONT_DISPLAY, 30.0f, SHELL_WHITE, 0.06f);
	} else if (!Generating && MapIndex >= 0 && (!GenMode || randomshown)) {
		float const available = w - 64.0f - (GenMode ? 0.0f : buttonw + 16.0f);
		std::string const title = Shown_Name(std::string(MapTabs::List_Title(Session.Scenarios[MapIndex]->Description())));
		Marquee(canvas, x + 32.0f, infoy + 38.0f, available, title.c_str(), SHELL_FONT_DISPLAY, 30.0f, SHELL_WHITE, 0.06f);
		if (randomshown && GenShownSeed >= 0) {
			std::string const detail = "Seed " + std::to_string(GenShownSeed);
			Tip(x + 32.0f, infoy, available, infoh, detail.c_str());
		}
	}
}


void SkirmishScreenClass::Render_Rules(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	float row = Panel_Head(canvas, x, y, w, "RUL", "RULES", SHELL_BLUE) + 12.0f;

	// The rows are spaced from what the panel holds: the pickers, four sliders and the rules in
	// three columns (the mode's description is the Mode row's hover tip). If the panel is ever too
	// short for them at their natural pitch, the pitch shrinks to fit, so nothing is clipped or overlaps.
	int const rulerows = (SKR_COUNT + 2 + 2) / 3;	// The rules, Ion storms, and Lifeforms.
	float const fixed = 14.0f + 26.0f + 16.0f;
	int const hordepicks = GameModes::At(Session.Options.GameMode).Horde ? 3 : 0;
	bool const zone_offered = ZoneMode::Offered(Session.Options.GameMode);
	int const zonepicks = zone_offered ? 1 : 0;
	// Mode, Game and Time limit stand in the left half, what a mode adds to them in the right one.
	int const pickrows = std::max(3, hordepicks + zonepicks);
	float const wanted = pickrows * 64.0f + (float)SKS_COUNT * 58.0f + rulerows * 58.0f;
	float const fit = std::clamp((h - 70.0f - fixed) / wanted, 0.7f, 1.0f);
	float const pickpitch = 64.0f * fit;
	float const sliderpitch = 58.0f * fit;
	float const rulepitch = 58.0f * fit;
	row += 2.0f;

	// What kind of match this is, and the game it is played as, lead the rules they shape.
	GameModeType const & mode = GameModes::At(Session.Options.GameMode);
	float const pickw = 240.0f;
	// The left half leaves the longest mode name room between the arrows.
	float const leftw = 762.0f;
	float const rightx = x + 32.0f + leftw + 28.0f;
	float const rightw = w - 64.0f - leftw - 28.0f;
	float const top = row;
	canvas.Text(x + 32.0f, row + 8.0f, "Mode", SHELL_FONT_BODY, 30.0f, SHELL_WHITE);
	Cycler(canvas, x + 32.0f + pickw, row, leftw - pickw, 56.0f, mode.Name, SK_MODE, 0, GameModes::Count() > 1);
	Tip(x + 32.0f, row, leftw, pickpitch, ShellRuleTips::Mode(mode));
	row += pickpitch;
	canvas.Text(x + 32.0f, row + 8.0f, "Game", SHELL_FONT_BODY, 30.0f, SHELL_WHITE);
	Cycler(canvas, x + 32.0f + pickw, row, leftw - pickw, 56.0f, GameFirestorm ? "Firestorm" : "Tiberian Sun", SK_GAME, 0, Addon_Installed(ADDON_FIRESTORM));
	Tip(x + 32.0f, row, leftw, pickpitch, ShellRuleTips::GAME);
	row += pickpitch;
	bool const timed = GameModes::Takes_Time_Limit(Session.Options.GameMode);
	std::string const limit = timed ? TimeLimit::Label(GameModes::Time_Limit(Session.Options.GameMode, Session.Options.TimeLimit)) : std::string("Mode's own");
	canvas.Text(x + 32.0f, row + 8.0f, "Time limit", SHELL_FONT_BODY, 30.0f, SHELL_WHITE);
	Cycler(canvas, x + 32.0f + pickw, row, leftw - pickw, 56.0f, limit.c_str(), SK_TIMELIMIT, 0, timed);
	Tip(x + 32.0f, row, leftw, pickpitch, ShellRuleTips::Time_Limit(timed));

	float rightrow = top;
	if (hordepicks > 0) {
		char const * const hordelabels[3] = {"Horde", "Levels", "Teams"};
		for (int field = Horde::SETUP_DIFFICULTY; field <= Horde::SETUP_TEAMS; field++) {
			canvas.Text(rightx, rightrow + 8.0f, hordelabels[field], SHELL_FONT_BODY, 30.0f, SHELL_WHITE);
			Cycler(canvas, rightx + pickw, rightrow, rightw - pickw, 56.0f, Horde::Setup_Text(Session.Options.GameMode, Session.Options.HordeSetup, field), SK_HORDE, field);
			Tip(rightx, rightrow, rightw, pickpitch, ShellRuleTips::HORDE[field]);
			rightrow += pickpitch;
		}
	}

	if (zonepicks > 0) {
		canvas.Text(rightx, rightrow + 8.0f, "Shrinking zone", SHELL_FONT_BODY, 30.0f, zone_offered ? SHELL_WHITE : SHELL_MUTED);
		Cycler(canvas, rightx + pickw, rightrow, rightw - pickw, 56.0f, zone_offered ? (Session.Options.ShrinkingZone ? "On" : "Off") : "Last Standing only", SK_ZONE, 0, zone_offered);
		Tip(rightx, rightrow, rightw, pickpitch, ShellRuleTips::ZONE);
		rightrow += pickpitch;
	}

	// A hairline under each picker; the last one, across the panel, parts the pickers from the sliders.
	float const ruleline = (pickpitch + 56.0f) / 2.0f - 1.0f;
	for (int index = 0; index + 1 < pickrows; index++) {
		if (index < 2) Shell_Row_Rule(canvas, x + 32.0f, top + index * pickpitch + ruleline, leftw);
		if (index < hordepicks + zonepicks) Shell_Row_Rule(canvas, rightx, top + index * pickpitch + ruleline, rightw);
	}
	Shell_Row_Rule(canvas, x + 32.0f, top + (pickrows - 1) * pickpitch + ruleline, w - 64.0f);
	row = top + pickrows * pickpitch;
	row += 4.0f;

	char buffer[64];
	struct {
		char const * Label;
		std::string Value;
		float Fraction;
	} sliders[SKS_COUNT];

	sliders[SKS_SPEED] = {"Game speed", Shell_Upper(Fetch_String(GameSpeedNames[std::clamp(6 - Speed, 0, 6)])), (6 - Speed) / 6.0f};
	int const creditcap = GameModes::Start_Credits_Cap(Session.Options.GameMode);
	if (creditcap > 0 && Credits > creditcap) {
		snprintf(buffer, sizeof(buffer), "%d CAP", creditcap);
	} else {
		snprintf(buffer, sizeof(buffer), "%d", Credits);
	}
	int maxmoney = std::max(Rule->MPMaxMoney, MIN_MONEY + MONEY_STEP);
	sliders[SKS_CREDITS] = {"Starting credits", buffer, (Credits - MIN_MONEY) / (float)(maxmoney - MIN_MONEY)};
	snprintf(buffer, sizeof(buffer), "%d", Units);
	int unitspan = std::max(1, SessionClass::CountMax[1] - SessionClass::CountMin[1]);
	sliders[SKS_UNITS] = {"Starting units", buffer, (Units - SessionClass::CountMin[1]) / (float)unitspan};
	// Horde Defence starts lower and climbs to the slider's level as levels are cleared.
	int const starttech = Horde::Start_Tech(Session.Options.GameMode, Tech);
	if (starttech < Tech) {
		snprintf(buffer, sizeof(buffer), "%d TO %d", starttech, Tech);
	} else {
		snprintf(buffer, sizeof(buffer), "%d", Tech);
	}
	sliders[SKS_TECH] = {"Tech level", buffer, (Tech - 1) / (float)std::max(1, MPLAYER_BUILD_LEVEL_MAX - 1)};

	char const * const slider_tips[SKS_COUNT] = {ShellRuleTips::SPEED, ShellRuleTips::CREDITS, ShellRuleTips::UNITS, ShellRuleTips::TECH};
	float labelw = 340.0f;
	float valuew = 220.0f;
	for (int index = 0; index < SKS_COUNT; index++) {
		canvas.Text(x + 32.0f, row + 8.0f, sliders[index].Label, SHELL_FONT_BODY, 30.0f, SHELL_WHITE);
		Slider(canvas, x + 32.0f + labelw, row + 26.0f, w - 64.0f - labelw - valuew, sliders[index].Fraction, SK_SLIDER, index);
		canvas.Text(x + w - 32.0f, row + 10.0f, sliders[index].Value.c_str(), SHELL_FONT_MONO, 26.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
		Tip(x + 32.0f, row, w - 64.0f, sliderpitch, slider_tips[index]);
		if (index + 1 < SKS_COUNT) Shell_Row_Rule(canvas, x + 32.0f, row + 25.0f + sliderpitch / 2.0f, w - 64.0f);
		row += sliderpitch;
	}

	row += 6.0f;
	Shell_Row_Rule(canvas, x + 32.0f, row, w - 64.0f);
	row += 20.0f;

	// A rule the mode fixes shows the mode's value and cannot be changed.
	// Three equal columns, filled row by row in the order the rules are listed.
	float colw = (w - 64.0f) / 3.0f;
	for (int index = 0; index < SKR_COUNT; index++) {
		float cx = x + 32.0f + (index % 3) * colw;
		float cy = row + (index / 3) * rulepitch;
		bool forced = false;
		bool on = Rule_Value(index, &forced);
		Checkbox(canvas, cx, cy, colw - 16.0f, RuleName[index], on, SK_RULE, index, !forced, rulepitch);
		Tip(cx, cy, colw - 16.0f, rulepitch, Live && (index == SKR_SHROUD || index == SKR_FOG)
			? "The map editor always shows the whole battlefield." : ShellRuleTips::Rule(index, forced).c_str());
	}

	// Ion storms and Lifeforms take the next places after the mode-controlled rules.
	{
		bool enabled = false;
		bool const on = Ion_Storms_Value(enabled);
		float const cx = x + 32.0f + (SKR_COUNT % 3) * colw;
		float const cy = row + (SKR_COUNT / 3) * rulepitch;
		Checkbox(canvas, cx, cy, colw - 16.0f, "Ion storms", on, SK_IONSTORMS, 0, enabled, rulepitch);
		Tip(cx, cy, colw - 16.0f, rulepitch, ShellRuleTips::ION);
	}
	{
		bool const on = Lifeforms_Value();
		int const life_slot = SKR_COUNT + 1;
		float const cx = x + 32.0f + (life_slot % 3) * colw;
		float const cy = row + (life_slot / 3) * rulepitch;
		Checkbox(canvas, cx, cy, colw - 16.0f, "Lifeforms", on, SK_LIFEFORMS, 0, true, rulepitch);
		Tip(cx, cy, colw - 16.0f, rulepitch, "Allows Tiberium creatures to appear and fallen infantry to turn into visceroids.");
	}
}


void SkirmishScreenClass::Render_Players(ShellCanvasClass & canvas, float x, float y, float w)
{
	/*
	**	Eight rows normally. An observing local seat adds a ninth, a computer seat that takes the
	**	place the local seat would have played in; the rows share the same panel height. A mode
	**	of more seats lists them in two columns.
	*/
	int const rows = Table_Rows();
	float headh = 64.0f;
	float rowh = 66.0f * DEFAULT_MAX_PLAYERS / rows;
	float h = headh + 66.0f * DEFAULT_MAX_PLAYERS;
	Panel(canvas, x, y, w, h);
	if (SeatLimit::Table_Columns(rows) > 1) {
		Render_Seat_Columns(canvas, x, y, w, h);
		return;
	}

	struct {
		char const * Title;
		float X;
		float W;
	} const columns[] = {
		{"#", 0.0f, 120.0f},
		{"PLAYER", 120.0f, 700.0f},
		{"SIDE", 1340.0f, 540.0f},
		{"TEAM", 1880.0f, 340.0f},
		{"START", 2220.0f, 340.0f},
		{"COLOR", 2560.0f, 960.0f},
		{"STYLE", 820.0f, 520.0f},
	};
	int const forced = Forced_Side();
	std::string const forcedtitle = forced >= 0 ? std::string("SIDE " DOT " ") + Shell_Upper(Side_Name(forced)) + " ONLY" : std::string();
	for (auto const & column : columns) {
		bool const lock = forced >= 0 && &column == &columns[2];
		canvas.Text(x + column.X + 32.0f, y + 20.0f, lock ? forcedtitle.c_str() : column.Title, SHELL_FONT_MONO, 22.0f, lock ? SHELL_AMBER : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	}

	int count = Map_Count(MapIndex);
	if (count <= 0) count = 8;

	for (int slot = 0; slot < rows; slot++) {
		SlotType const & entry = Slots[slot];
		float ry = y + headh + slot * rowh;
		float cy = ry + 8.0f;
		float ch = rowh - 16.0f;
		bool open = entry.Status != SLOT_CLOSED;
		if (slot > 0) {
			Shell_Row_Rule(canvas, x + 24.0f, ry, w - 48.0f);
		}

		char number[8];
		snprintf(number, sizeof(number), "%02d", slot + 1);
		canvas.Text(x + 32.0f, ry + 22.0f, number, SHELL_FONT_MONO, 24.0f, open ? SHELL_SOFT : SHELL_RULE2);

		// The player column holds the name for the local seat and the opponent level otherwise.
		float px = x + columns[1].X + 16.0f;
		float pw = columns[1].W - 32.0f;
		if (entry.Status == SLOT_HUMAN) {
			bool hover = Is_Hover(SK_SLOT_NAME, slot);
			Shell_Entry_Ground(canvas, px, cy, pw, ch, Editing, hover);
			float tw = canvas.Text(px + 24.0f, cy + ch / 2.0f - 18.0f, Name.c_str(), SHELL_FONT_BODY_BOLD, 28.0f, SHELL_WHITE);
			if (Editing && (GetTickCount() / 500) % 2 == 0) {
				canvas.Fill(px + 28.0f + tw, cy + 12.0f, 3.0f, ch - 24.0f, Shell_Highlight(canvas));
			}
			if (!Editing) canvas.Text(px + pw - 24.0f, cy + ch / 2.0f - 14.0f, "YOU", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
			Hit(px, cy, pw, ch, SK_SLOT_NAME, slot, SHELL_HIT_BUTTON);
		} else {
			char const * level = "Closed";
			if (entry.Status == DIFF_EASY) level = "Easy AI";
			if (entry.Status == DIFF_NORMAL) level = "Medium AI";
			if (entry.Status == DIFF_HARD) level = "Hard AI";
			bool full = entry.Status == SLOT_CLOSED && Open_Slots() >= Map_Max();
			if (full) continue;		// The map holds no more players: the seat stays blank.
			Cycler(canvas, px, cy, pw, ch, level, SK_SLOT_TYPE, slot, !full);
			// styles-2432: a computer level's gift and lasting edges.
			if (!full && entry.Status >= DIFF_EASY && entry.Status <= DIFF_HARD) {
				Tip(px, cy, pw, ch, AIPersonality::Level_Tip(entry.Status));
			}
		}

		if (!open) {
			continue;
		}

		if (entry.Status != SLOT_HUMAN) {
			Cycler(canvas, x + columns[6].X + 16.0f, cy, columns[6].W - 32.0f, ch, AIPersonality::Name(entry.Style), SK_SLOT_STYLE, slot);
			Tip(x + columns[6].X + 16.0f, cy, columns[6].W - 32.0f, ch, AIPersonality::Summary(entry.Style));
		}
		float sx = x + columns[2].X + 16.0f;
		float sw = columns[2].W - 32.0f;
		if (entry.Status == SLOT_HUMAN && Observing) {
			// Watching: no side, team, start or colour on the map, so only the side cycler shows.
			Cycler(canvas, sx, cy, sw, ch, "Observer", SK_SLOT_SIDE, slot, true, SHELL_PANEL2);
			Hud_Icon_Draw(canvas, HudIcon::Find("eye"), sx + SHELL_CYCLER_ARROW + 18.0f, cy + ch / 2.0f, 1.4f, SHELL_WHITE);
			Tip(sx, cy, sw, ch, "Watch the battle without taking a starting position.");
			continue;
		}
		// Under a mode that fixes the side only the local seat's cycler works, to watch instead.
		int const side = forced >= 0 ? forced : entry.Side;
		int const logo = side == 0 ? SPIN_GDI : side == 1 ? SPIN_NOD : -1;
		Cycler(canvas, sx, cy, sw, ch, Side_Name(side), SK_SLOT_SIDE, slot, forced < 0 || entry.Status == SLOT_HUMAN, logo >= 0 ? 0xFFFFFFFF : (side >= 0 ? Side_Color(side) : 0xFFFFFFFF), logo);

		// Horde Defence in co-op has every seat on one side: the column says so.
		bool const coop = GameModes::At(Session.Options.GameMode).Horde && !Horde::Setup_Versus(Session.Options.GameMode, Session.Options.HordeSetup);
		Cycler(canvas, x + columns[3].X + 16.0f, cy, columns[3].W - 32.0f, ch, coop ? "Co-op" : TeamName[entry.Team], SK_SLOT_TEAM, slot,
			!coop && (GameModes::At(Session.Options.GameMode).Teams != MODETEAMS_NONE || Horde::Setup_Versus(Session.Options.GameMode, Session.Options.HordeSetup)));

		if (Is_Sole_Survivor_Active()) {
			Cycler(canvas, x + columns[4].X + 16.0f, cy, columns[4].W - 32.0f, ch, "AUTO / FREE", SK_SLOT_START, slot, false);
			Tip(x + columns[4].X + 16.0f, cy, columns[4].W - 32.0f, ch, "Seeded free-spread placement across playable ground");
		} else {
			char start[16];
			if (entry.Start >= 0) {
				snprintf(start, sizeof(start), "%d", entry.Start + 1);
			} else {
				strcpy(start, "Any");
			}
			Cycler(canvas, x + columns[4].X + 16.0f, cy, columns[4].W - 32.0f, ch, start, SK_SLOT_START, slot);
		}

		char const * colorname = Player_Color_Name(entry.Color);
		Dropdown(canvas, x + columns[5].X + 16.0f, cy, 440.0f, ch, colorname, SK_SLOT_COLOR, slot,
			!(entry.Status == SLOT_HUMAN && Observing),
			entry.Color >= 0 ? Shell_Colorref_To_RGB(PlayerColorTable[entry.Color]) : 0xFFFFFFFF, 28.0f);
	}
}


// The seat table of a mode of more than eight seats: two columns of the same rows, side by side.
void SkirmishScreenClass::Render_Seat_Columns(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	int const rows = Table_Rows();
	int const per = SeatLimit::Rows_Per_Column(rows);
	float const headh = 64.0f;
	float const rowh = 66.0f * DEFAULT_MAX_PLAYERS / per;
	float const gap = 24.0f;
	float const cw = (w - gap) / 2.0f;

	struct {
		char const * Title;
		float X;
		float W;
	} const columns[] = {
		{"#", 0.0f, 72.0f},
		{"PLAYER", 72.0f, 420.0f},
		{"STYLE", 492.0f, 300.0f},
		{"SIDE", 792.0f, 260.0f},
		{"TEAM", 1052.0f, 160.0f},
		{"START", 1212.0f, 180.0f},
		{"COLOR", 1392.0f, cw - 1392.0f},
	};
	int const forced = Forced_Side();
	std::string const forcedtitle = forced >= 0 ? std::string("SIDE " DOT " ") + Shell_Upper(Side_Name(forced)) + " ONLY" : std::string();
	for (int half = 0; half < 2; half++) {
		float const hx = x + half * (cw + gap);
		for (auto const & column : columns) {
			bool const lock = forced >= 0 && &column == &columns[3];
			canvas.Text(hx + column.X + 24.0f, y + 20.0f, lock ? forcedtitle.c_str() : column.Title, SHELL_FONT_MONO, 20.0f, lock ? SHELL_AMBER : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		}
	}

	bool const coop = GameModes::At(Session.Options.GameMode).Horde && !Horde::Setup_Versus(Session.Options.GameMode, Session.Options.HordeSetup);
	bool const teams = !coop && (GameModes::At(Session.Options.GameMode).Teams != MODETEAMS_NONE || Horde::Setup_Versus(Session.Options.GameMode, Session.Options.HordeSetup));

	for (int slot = 0; slot < rows; slot++) {
		SlotType const & entry = Slots[slot];
		float const hx = x + (slot / per) * (cw + gap);
		float const ry = y + headh + (slot % per) * rowh;
		float const cy = ry + 6.0f;
		float const ch = rowh - 12.0f;
		bool const open = entry.Status != SLOT_CLOSED;
		if (slot % per > 0) {
			Shell_Row_Rule(canvas, hx + 16.0f, ry, cw - 32.0f);
		}

		char number[8];
		snprintf(number, sizeof(number), "%02d", slot + 1);
		canvas.Text(hx + 24.0f, ry + rowh / 2.0f - 14.0f, number, SHELL_FONT_MONO, 22.0f, open ? SHELL_SOFT : SHELL_RULE2);

		float const px = hx + columns[1].X + 8.0f;
		float const pw = columns[1].W - 16.0f;
		if (entry.Status == SLOT_HUMAN) {
			bool hover = Is_Hover(SK_SLOT_NAME, slot);
			Shell_Entry_Ground(canvas, px, cy, pw, ch, Editing, hover);
			// While typed in, the caret follows the fitted text; otherwise the name fits (on the holotable: never cut).
			float tw = 0.0f;
			if (Editing) {
				tw = Fit_Field(canvas, px + 16.0f, cy + ch / 2.0f - 15.0f, pw - 110.0f, Name.c_str(), SHELL_FONT_BODY_BOLD, 24.0f, SHELL_WHITE);
			} else {
				Fit_Line(canvas, px + 16.0f, cy + ch / 2.0f - 15.0f, pw - 110.0f, Name.c_str(), SHELL_FONT_BODY_BOLD, 24.0f, SHELL_WHITE);
			}
			if (Editing && (GetTickCount() / 500) % 2 == 0) {
				canvas.Fill(px + 20.0f + tw, cy + 8.0f, 3.0f, ch - 16.0f, Shell_Highlight(canvas));
			}
			if (!Editing) canvas.Text(px + pw - 16.0f, cy + ch / 2.0f - 11.0f, "YOU", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
			Hit(px, cy, pw, ch, SK_SLOT_NAME, slot, SHELL_HIT_BUTTON);
			Tip(px, cy, pw, ch, Editing ? "Enter sets the name" : Name.c_str());
		} else {
			char const * level = "Closed";
			if (entry.Status == DIFF_EASY) level = "Easy AI";
			if (entry.Status == DIFF_NORMAL) level = "Medium AI";
			if (entry.Status == DIFF_HARD) level = "Hard AI";
			bool full = entry.Status == SLOT_CLOSED && Open_Slots() >= Map_Max();
			if (full) continue;		// The map holds no more players: the seat stays blank.
			Compact_Cycler(canvas, px, cy, pw, ch, level, SK_SLOT_TYPE, slot, !full);
			// styles-2432: a computer level's hover names its gift and lasting edges.
			bool const computer = !full && entry.Status >= DIFF_EASY && entry.Status <= DIFF_HARD;
			Tip(px, cy, pw, ch, computer ? AIPersonality::Level_Tip(entry.Status) : "Open or close the seat, or set the computer's level");
		}

		if (!open) {
			continue;
		}

		if (entry.Status != SLOT_HUMAN) {
			Compact_Cycler(canvas, hx + columns[2].X + 8.0f, cy, columns[2].W - 16.0f, ch, AIPersonality::Name(entry.Style), SK_SLOT_STYLE, slot);
			Tip(hx + columns[2].X + 8.0f, cy, columns[2].W - 16.0f, ch, AIPersonality::Summary(entry.Style));
		}
		float const sx = hx + columns[3].X + 8.0f;
		float const sw = columns[3].W - 16.0f;
		if (entry.Status == SLOT_HUMAN && Observing) {
			Compact_Cycler(canvas, sx, cy, sw, ch, "Observer", SK_SLOT_SIDE, slot, true, SHELL_PANEL2);
			Hud_Icon_Draw(canvas, HudIcon::Find("eye"), sx + 40.0f + std::min(30.0f, ch - 12.0f) / 2.0f, cy + ch / 2.0f, 1.1f, SHELL_WHITE);
			Tip(sx, cy, sw, ch, "Watch the battle without taking a starting position.");
			continue;
		}
		int const side = forced >= 0 ? forced : entry.Side;
		int const logo = side == 0 ? SPIN_GDI : side == 1 ? SPIN_NOD : -1;
		Compact_Cycler(canvas, sx, cy, sw, ch, Side_Name(side), SK_SLOT_SIDE, slot, forced < 0 || entry.Status == SLOT_HUMAN, logo >= 0 ? 0xFFFFFFFF : (side >= 0 ? Side_Color(side) : 0xFFFFFFFF), logo);

		Compact_Cycler(canvas, hx + columns[4].X + 8.0f, cy, columns[4].W - 16.0f, ch, coop ? "Co-op" : TeamName[entry.Team], SK_SLOT_TEAM, slot, teams);
		Tip(hx + columns[4].X + 8.0f, cy, columns[4].W - 16.0f, ch, teams ? "Team: seats on one team are allies" : "This mode plays without teams");

		if (Is_Sole_Survivor_Active()) {
			Compact_Cycler(canvas, hx + columns[5].X + 8.0f, cy, columns[5].W - 16.0f, ch, "FREE", SK_SLOT_START, slot, false);
			Tip(hx + columns[5].X + 8.0f, cy, columns[5].W - 16.0f, ch, "AUTO / FREE: seeded free-spread placement");
		} else {
			char start[16];
			if (entry.Start >= 0) {
				snprintf(start, sizeof(start), "%d", entry.Start + 1);
			} else {
				strcpy(start, "Any");
			}
			Compact_Cycler(canvas, hx + columns[5].X + 8.0f, cy, columns[5].W - 16.0f, ch, start, SK_SLOT_START, slot);
			Tip(hx + columns[5].X + 8.0f, cy, columns[5].W - 16.0f, ch, "Start position; Any lets the game choose");
		}

		float const colx = hx + columns[6].X + 8.0f;
		float const colw = columns[6].W - 24.0f;
		Dropdown(canvas, colx, cy, colw, ch, Player_Color_Name(entry.Color), SK_SLOT_COLOR, slot,
			!(entry.Status == SLOT_HUMAN && Observing),
			PlayerColors::Is_Valid(entry.Color) ? Shell_Colorref_To_RGB(PlayerColorTable[entry.Color]) : 0xFFFFFFFF, 24.0f);
		Tip(colx, cy, colw, ch, Player_Color_Name(entry.Color));
	}
}


// Test only (-SHELLSHOT=): the seat table under Battle (eight seats) and Sole Survivor (sixteen,
// playing and observing), each at 3840x2160 and 1920x1080, as BMP files in the folder.
void SkirmishScreenClass::Shoot_Seats(char const * folder)
{
	struct {
		char const * Name;
		char const * Mode;
		bool Observe;
	} const shots[] = {
		{"battle", "Battle", false},
		{"survivor16", "SoleSurvivor", false},
		{"survivor16_observer", "SoleSurvivor", true},
	};
	int const levels[3] = {DIFF_EASY, DIFF_NORMAL, DIFF_HARD};
	for (auto const & shot : shots) {
		Session.Options.GameMode = std::max(0, GameModes::Find(shot.Mode));
		Mode_Changed();
		Observing = shot.Observe;
		for (int slot = 1; slot < SLOT_COUNT; slot++) {
			SlotType & entry = Slots[slot];
			entry.Status = slot < Table_Rows() ? levels[slot % 3] : SLOT_CLOSED;
			entry.Side = Houses.empty() ? -1 : Houses[slot % Houses.size()];
			entry.Color = Observing ? slot - 1 : (slot < PlayerColors::COUNT ? slot : -1);
			entry.Start = slot < 4 ? slot : -1;
			entry.Team = 0;
			entry.Style = slot % (AIP_RANDOM + 1);
		}
		Slots[0].Color = 0;
		Enforce_Slot_Limit();
		int const sizes[2][2] = {{3840, 2160}, {1920, 1080}};
		for (auto const & size : sizes) {
			char path[MAX_PATH];
			snprintf(path, sizeof(path), "%s/skirmish_%s_%dx%d.bmp", folder, shot.Name, size[0], size[1]);
			Snapshot(path, size[0], size[1]);
		}
	}
}


// Test only (HoloShot, HoloShotSet=r6): Skirmish with a map row selected (the next map picked by the down arrow, as
// the player does it), at 1920x1080 and below.
void SkirmishScreenClass::Holo_Shoot_Round6(char const * folder, char const * scheme)
{
	HoloShellClass & holo = HoloShellClass::Get();
	holo.Freeze(Holo_Shot_Clock());
	Begin();
	Holo_Shot_Passes(72);
	if (HiddenSurface->Get_Height() <= 1080) {
		bool const focus = GameInFocus;
		GameInFocus = true;
		Shot_Key(VK_DOWN);
		GameInFocus = focus;
		DebugString("HoloShot: r6_%s_skirmish map %d (%s)\n", scheme, MapIndex, GenMode ? "generator" : "map row");
		Dirty = true;
		Holo_Shot_Passes(20, true);
		char name[64];
		snprintf(name, sizeof(name), "r6_%s_skirmish", scheme);
		Holo_Shot_Still(folder, name);
	}
	Holo_Shot_Passes(3, true);
	End();
}


// Test only (HoloShot, HoloShotSet=p1; queue/w2/holopages-2520.md, step 3): the page on the holotable as it opens
// (mid-transition and settled), a map row under the pointer with a seat's colour list open, a flat still, and the
// time a pass takes. Stills only at 1920x1080 and below; the time at any size.
void SkirmishScreenClass::Holo_Shoot_Open(char const * folder, char const * scheme)
{
	HoloShellClass & holo = HoloShellClass::Get();
	holo.Freeze(Holo_Shot_Clock());
	Begin();
	Holo_Shot_Passes(72);
	auto still = [&](char const * what) {
		Dirty = true;
		Holo_Shot_Passes(6, true);
		char name[64];
		snprintf(name, sizeof(name), "%s_%s", what, scheme);
		Holo_Shot_Still(folder, name);
	};
	still("skirmish");
	char path[MAX_PATH];
	snprintf(path, sizeof(path), "%s/flat_skirmish_%s.bmp", folder, scheme);
	Snapshot(path, 3840, 2160);
	Shot_Hover(SK_PLAY, 0);
	Click(SK_SLOT_COLOR, 0, 1);
	still("skirmish_list");
	Close_Dropdown();
	// Claimed starts in every seat's colour.
	SlotType const kept[2] = {Slots[0], Slots[1]};
	Slots[0].Start = 0;
	Slots[1].Start = 1;
	Shot_Hover(SK_SLOT_NAME, 0);
	still("skirmish_starts");
	Slots[0] = kept[0];
	Slots[1] = kept[1];
	Shot_Hover(-1, -1);
	Holo_Shot_Passes(3, true);
	End();
}


// Test only (HoloShot, HoloShotSet=unbox): the two tabs over the map list, worked by clicks, keys and the wheel with real
// builds, and a still of each state. It leaves the setup on a generated map, which the next page opens with.
void SkirmishScreenClass::Holo_Shoot_Tabs(char const * folder, char const * scheme)
{
	HoloShellClass & holo = HoloShellClass::Get();
	holo.Freeze(Holo_Shot_Clock());
	Begin();
	Holo_Shot_Passes(12);
	bool const focus = GameInFocus;
	GameInFocus = true;
	auto still = [&](char const * what) {
		MouseX = MouseY = 0.0f;
		Dirty = true;
		Holo_Shot_Passes(6, true);
		char name[64];
		snprintf(name, sizeof(name), "tabs_%s_%s", what, scheme);
		Holo_Shot_Still(folder, name);
	};
	auto check = [&](char const * what, bool ok) {
		DebugString("MapTabs: tab %d, map %d of random %d, seed %d, shown %d, failed %d\n", Tab, MapIndex, Random_Index(), RandomMapGen.SeedData.Seed, GenShownSeed, GenFailed ? 1 : 0);
		Holo_Input_Check("maptabs", scheme, what, ok);
	};
	// A state set here and not by a click or key has no hits on the page before it is drawn.
	auto drawn = [&](void) {
		Dirty = true;
		Holo_Shot_Passes(2, true);
	};
	MapSeedClass & seed = RandomMapGen.SeedData;
	seed.Biome = BIOME_TEMPERATE;
	seed.Width = seed.Height = 1;
	seed.NumPlayers = 4;
	seed.Symmetry = SYMMETRY_ROT180;
	seed.WaterAmount = seed.Hills = seed.Cliffs = seed.Vegetation = 40;
	seed.Tiberium = seed.TiberiumLayout = seed.Accessibility = 50;
	seed.Seed = 4821;
	MapSeedClass known;
	known.Copy_Settings(seed);
	auto rule_tips = [&]() {
		int rules = 0;
		for (ShellHitType const & hit : Page_Hits()) {
			if (hit.Id != SK_RULE && hit.Id != SK_SLIDER && hit.Id != SK_MODE && hit.Id != SK_GAME
				&& hit.Id != SK_TIMELIMIT && hit.Id != SK_ZONE && hit.Id != SK_HORDE && hit.Id != SK_LIFEFORMS && hit.Id != SK_IONSTORMS) continue;
			if (Find_Tip(hit.X + hit.W / 2.0f, hit.Y + hit.H / 2.0f) == nullptr) return false;
			rules++;
		}
		return rules >= SKS_COUNT;
	};
	check("every visible rule control has a tip", rule_tips());

	Shot_Key(VK_DOWN);
	int const listed = MapIndex;
	Shot_Hover(-1, -1);
	Holo_Shot_Passes(48, true);
	still("maps");
	bool const watching = Observing;
	Observing = true;
	still("observer");
	check("Observer has an eye icon", HudIcon::Find("eye") >= 0);
	Observing = watching;
	Session.Options.GameMode = std::max(0, GameModes::Find("SoleSurvivor"));
	Mode_Changed();
	still("maps_sole");
	Session.Options.GameMode = std::max(0, GameModes::Find("Battle"));
	Mode_Changed();

	check("opening Custom with no prior selection never builds a map", Shot_Click(SK_TAB, MapTabs::TAB_CUSTOM) == -1 && Tab == MapTabs::TAB_CUSTOM && MapIndex == -1);
	check("and Enter starts no match", Shot_Key(VK_RETURN) == -1 && MapIndex == -1);
	Shot_Hover(-1, -1);
	still("random_none");
	Shot_Key(VK_LEFT);
	check("the left arrow goes back to the listed map", Tab == MapTabs::TAB_MAPS && MapIndex == listed);
	Wheel(SK_TAB, MapTabs::TAB_MAPS, -1);
	check("the wheel over the tabs opens Custom", Tab == MapTabs::TAB_CUSTOM && MapIndex == -1);
	drawn();

	// A loose map uses a normal map row. Picking it must never trigger the generator.
	int loose = -1;
	for (ShellHitType const & hit : Page_Hits()) {
		if (hit.Id == SK_MAP && Map_Kind(hit.Arg) == MAPKIND_CUSTOM) {
			loose = hit.Arg;
			break;
		}
	}
	if (loose >= 0) {
		std::vector<SlotType> const seats(Slots, Slots + SLOT_COUNT);
		int const before = seed.Seed;
		check("an installed map opens in Custom without a build", Shot_Click(SK_MAP, loose) == -1
			&& Tab == MapTabs::TAB_CUSTOM && MapIndex == loose && seed.Seed == before && !GenMode);
		Shot_Key(VK_LEFT);
		Shot_Key(VK_RIGHT);
		check("Custom remembers the installed map", Tab == MapTabs::TAB_CUSTOM && MapIndex == loose);
		std::copy(seats.begin(), seats.end(), Slots);
	}

	Shot_Key(VK_LEFT);
	drawn();
	auto new_map = [&](void) {
		int const seats = Open_Slots();
		Shot_Click(SK_RANDOM_MAP, 0);
		drawn();
		check("Random map keeps the open seats and selects the result in Custom", Tab == MapTabs::TAB_CUSTOM && Open_Slots() == seats
			&& MapIndex >= 0 && MapIndex == Random_Index() && Map_Count(MapIndex) >= seats);
	};
	char const * const names[3] = {"Frozen Delta", "Two Rivers", "Long Valley"};
	int seeds[3] = {};
	for (int map = 0; map < 3; map++) {
		int const before = seed.Seed;
		new_map();
		check("Random map generates new terrain and a different seed", !GenFailed && MapIndex >= 0 && MapIndex == Random_Index()
			&& seed.Seed != before && GenShownSeed == seed.Seed
			&& (seed.Hills != known.Hills || seed.WaterAmount != known.WaterAmount || seed.Cities != known.Cities || seed.Time != known.Time));
		seeds[map] = seed.Seed;
		Save_Generated(names[map]);
		drawn();
	}
	Status.clear();
	Shot_Hover(-1, -1);
	still("random_built");

	// The frame a build draws, at 43 %; the build itself is over before a still could be read back.
	Generating = true;
	RMGProgressPercent = 43;
	still("random_building");
	Generating = false;
	drawn();

	int saved = -1;
	for (int index = 0; index < (int)SavedMaps.size(); index++) {
		if (SavedMaps[index].Name == names[0]) saved = index;
	}
	check("a click on a saved map builds it again", Shot_Click(SK_SAVED, saved) == -1 && seed.Seed == seeds[0] && Chosen_Saved() == -2 - saved);
	Shot_Click(SK_TAB, MapTabs::TAB_MAPS);
	check("a click on Official goes back to the listed map", Tab == MapTabs::TAB_MAPS && MapIndex == listed);
	Shot_Key(VK_RIGHT);
	check("the right arrow brings the saved map back", Tab == MapTabs::TAB_CUSTOM && MapIndex == Random_Index() && Chosen_Saved() == -2 - saved);
	Shot_Key(VK_DOWN);
	Shot_Key(VK_DOWN);
	check("two arrows down mark Random map", TabFocus == MapTabs::FOCUS_NEW_MAP);
	int const before = seed.Seed;
	Shot_Key(VK_RETURN);
	check("Enter there builds a map of another seed", seed.Seed != before && GenShownSeed == seed.Seed && TabFocus == MapTabs::FOCUS_NEW_MAP);
	Shot_Key(VK_DOWN);
	check("the fresh map heads the custom list", !Visible.empty() && Visible[0] == MapIndex);
	Shot_Key(VK_DOWN);
	Shot_Hover(-1, -1);
	still("random_keys");
	int const marked = Visible.size() > 1 ? Visible[1] : -1;
	check("Enter on the marked saved map builds it", marked <= -2 && Shot_Key(VK_RETURN) == -1 && Chosen_Saved() == marked && TabFocus == MapTabs::FOCUS_NONE);
	check("a click on Map generator opens the window", Shot_Click(SK_GENERATOR, 0) == -1 && GenMode);
	Shot_Key(VK_ESCAPE);
	check("escape closes it and the map stays", !GenMode && Tab == MapTabs::TAB_CUSTOM && MapIndex == Random_Index());

	// The terrain generator retries difficult seeds. Feed its failure result to the same
	// completion path so this check is independent of which terrains can fit the starts.
	int const shown = GenShownSeed;
	int const selected = MapIndex;
	seed.Copy_Settings(known);
	Reroll_Seed();
	bool const accepted = Finish_Generation(false, seed.Start_Count() - 1);
	check("a failed build keeps the map before it", !accepted && GenFailed && GenStale && StatusError && !Status.empty()
		&& selected >= 0 && MapIndex == selected && MapIndex == Random_Index() && GenShownSeed == shown);
	Shot_Hover(-1, -1);
	still("random_failed");
	new_map();
	check("Random map after a failed build clears the message", !GenFailed && Status.empty() && MapIndex == Random_Index());

	// Modes that refuse the generated map: Horde Defence takes its own maps only, Duel none for more than four.
	auto mode = [&](char const * id) {
		Session.Options.GameMode = std::max(0, GameModes::Find(id));
		Mode_Changed();
		drawn();
	};
	mode("HordeDefence");
	check("Horde rule controls have tips", rule_tips());
	check("Horde leads from the generated map to one of its own", Tab == MapTabs::TAB_MAPS && Mode_Takes(MapIndex));
	Shot_Key(VK_RIGHT);
	check("its Custom tab selects nothing", Tab == MapTabs::TAB_CUSTOM && MapIndex == -1);
	Shot_Hover(-1, -1);
	still("random_horde");
	int const hordeseed = seed.Seed;
	Shot_Click(SK_RANDOM_MAP, 0);
	Shot_Key(VK_DOWN);
	Shot_Key(VK_RETURN);
	bool const closed = !GenMode;
	Shot_Key(VK_DOWN);
	Shot_Key(VK_RETURN);
	check("Map generator and Random map do nothing there, by click or key", closed && !GenMode && seed.Seed == hordeseed && MapIndex == -1);
	mode("Battle");
	check("Battle takes the generated map up again", Tab == MapTabs::TAB_CUSTOM && MapIndex >= 0 && MapIndex == Random_Index());
	KindFilter = MAPKIND_CUSTOM;
	mode("HordeDefence");
	check("Horde gets one of its maps with all of them filtered out", Tab == MapTabs::TAB_MAPS && Mode_Takes(MapIndex));
	KindFilter = MAPKIND_ANY;
	mode("Battle");
	Shot_Key(VK_RIGHT);
	check("the tab has its own number of rows before it is drawn", ListRows == MAP_LIST_ROWS);

	mode("Duel");
	seed.NumPlayers = 6;
	new_map();
	check("Random map respects Duel even after a six-player setup", !GenFailed && MapIndex >= 0 && MapIndex == Random_Index()
		&& Map_Count(MapIndex) <= 4 && Mode_Takes(MapIndex));
	Shot_Click(SK_GENERATOR, 0);
	drawn();
	seed.Copy_Settings(known);
	seed.NumPlayers = 6;
	for (int press = 0; press < 12 && (press == 0 || GenFailed); press++) {
		Reroll_Seed();
		Generate("button");
	}
	bool const large = !GenFailed && Map_Count(MapIndex) == 6;
	Shot_Key(VK_ESCAPE);
	check("closing the window on a map for six selects nothing and says why", large && !GenMode && MapIndex == -1 && StatusError && !Status.empty());
	check("and the setup remembers a listed map", stricmp(LastSkirmishMap.c_str(), RANDOM_MAP_FILE_NAME) != 0);
	Shot_Hover(-1, -1);
	still("random_duel");
	mode("Battle");
	check("Battle takes the map for six", MapIndex >= 0 && MapIndex == Random_Index() && Map_Count(MapIndex) == 6);

	// The hover texts of the page do not come through the windows over it.
	for (int button : {(int)SK_GENERATOR, (int)SK_SAVED_DELETE}) {
		Shot_Hover(-1, -1);
		drawn();
		float x = 0.0f;
		float y = 0.0f;
		for (ShellHitType const & hit : Page_Hits()) {
			if (hit.Id == SK_GENERATOR) {
				x = hit.X + hit.W / 2.0f;
				y = hit.Y + hit.H / 2.0f;
			}
		}
		bool const before_window = Find_Tip(x, y) != nullptr;
		Shot_Click(button, 0);
		drawn();
		check("a window hides the hover texts of the page", before_window && (GenMode || Deleting) && Find_Tip(x, y) == nullptr);
		Shot_Key(VK_ESCAPE);
		drawn();
	}

	// The other game: what was built is gone, and the setup must not come back to it.
	bool const firestorm = GameFirestorm;
	Set_Game(!firestorm);
	check("the other game on this tab remembers a listed map", Tab == MapTabs::TAB_CUSTOM && MapIndex == -1
		&& stricmp(LastSkirmishMap.c_str(), RANDOM_MAP_FILE_NAME) != 0);
	Set_Game(firestorm);
	drawn();
	seed.NumPlayers = 4;
	new_map();
	check("and Random map builds again", !GenFailed && MapIndex >= 0 && MapIndex == Random_Index());

	int const count = (int)SavedMaps.size();
	int const visible = (int)Visible.size();
	Shot_Click(SK_SAVED_DELETE, 0);
	check("the cross asks before it deletes", Deleting && (int)SavedMaps.size() == count);
	check("a click on DELETE takes the saved map away", Shot_Click(SK_DEL_CONFIRM, 0) == -1 && (int)SavedMaps.size() == count - 1 && (int)Visible.size() == visible - 1);
	Save_Setup();
	GameInFocus = focus;
	Holo_Shot_Passes(3, true);
	End();
}


namespace {
struct NewMapShotState {
	std::string Folder;
	int Step = 0;
	bool AskedShot = false;
	bool Open = false;
};
NewMapShotState _NewMapShot;

void CALLBACK New_Map_Shot_Timer(HWND, UINT, UINT_PTR id, DWORD)
{
	if (!_NewMapShot.Open) {
		KillTimer(nullptr, id);
		return;
	}
	switch (++_NewMapShot.Step) {
	case 1:
		for (wchar_t const c : std::wstring_view(L"New Arena")) {
			PostMessageW(MainWindow, WM_CHAR, c, 1);
		}
		return;
	case 2:
		PostMessageW(MainWindow, WM_KEYDOWN, VK_RETURN, 1);
		PostMessageW(MainWindow, WM_KEYUP, VK_RETURN, 0xC0000001);
		return;
	case 3:
		if (!_NewMapShot.Folder.empty()) {
			std::string const path = _NewMapShot.Folder + "\\objects-00-new-map-dialog.png";
			_NewMapShot.AskedShot = Backend_Request_Screenshot_Report(path.c_str(), "objects-00-new-map-dialog");
		}
		return;
	case 4:
		PostMessageW(MainWindow, WM_KEYDOWN, VK_ESCAPE, 1);
		PostMessageW(MainWindow, WM_KEYUP, VK_ESCAPE, 0xC0000001);
		return;
	default:
		KillTimer(nullptr, id);
		PostMessageW(MainWindow, WM_KEYDOWN, VK_ESCAPE, 1);
		PostMessageW(MainWindow, WM_KEYUP, VK_ESCAPE, 0xC0000001);
		return;
	}
}
}

int SkirmishScreenClass::Holo_Match_Shoot(char const * folder)
{
	bool const focus = GameInFocus;
	GameInFocus = true;
	Begin();
	// The page settles on the running holotable clock (the menu's cover fades out over it), as the player sees it.
	for (int pass = 0; pass < 90; pass++) {
		Windows_Message_Handler();
		Redraw_Holo_Screen(true);
		Sleep(10);
	}
	DebugString("HoloShot: match: skirmish setup up (holotable %s)\n", Holo_Page() ? "page" : "NOT USED");
	if (Live && Holo_Shot_Is_Mission()) {
		Shot_Click(SK_TAB, TAB_MISSIONS);
		Redraw_Holo_Screen(true);
		char wanted[64] = "";
		ConfigINI.Get_String("Benchmark", "LivePlayMission", "", wanted, sizeof(wanted));
		if (wanted[0] == '\0') strcpy(wanted, "FSGDI01.MAP");
		int pick = Pick_Mission(wanted, false);
		if (pick < 0 || _stricmp(Missions[pick].File.c_str(), wanted) != 0) {
			int const ts_pick = Pick_Mission("GDI1A.MAP", false);
			if (ts_pick >= 0) pick = ts_pick;
		}
		if (pick >= 0) {
			MissionGameFilter = MAPKIND_ANY;
			MissionSideFilter = MSIDE_ALL;
			Build_Visible();
			MissionIndex = pick;
			Scroll_To_Selection();
			Dirty = true;
			Redraw_Holo_Screen(true);
			Shot_Click(SK_MISSION, pick);
		}
		for (int pass = 0; pass < 60; pass++) {
			Windows_Message_Handler();
			Redraw_Holo_Screen(true);
			Sleep(10);
		}
		if (folder != nullptr && Holo_Page()) Holo_Shot_Still(folder, "mission-00-tab");
	} else if (folder != nullptr && Holo_Page()) {
		Holo_Shot_Still(folder, Live ? "live-0-page" : "p2_match_setup");
	}
	if (Live && !Holo_Shot_Is_Mission() && ConfigINI.Get_Bool("Benchmark", "LivePlayObjects", false)) {
		_NewMapShot = {folder != nullptr ? std::string(folder) : std::string(), 0, false, true};
		UINT_PTR const tid = SetTimer(nullptr, 0, 600, New_Map_Shot_Timer);
		int const new_res = Shot_Click(SK_NEW_MAP, 0);
		_NewMapShot.Open = false;
		if (tid != 0) KillTimer(nullptr, tid);
		bool const wrote = !_NewMapShot.AskedShot || Backend_Wait_Screenshots(5000);
		for (int pass = 0; pass < 6; pass++) {
			Windows_Message_Handler();
			Redraw_Holo_Screen(true);
			Sleep(10);
		}
		bool const ok = (_NewMapShot.Step >= 4 && new_res == -1 && (folder == nullptr || (_NewMapShot.AskedShot && wrote)));
		DebugString("LivePlay test: %s NEW MAP dialog opens from MAP EDITOR page (steps=%d, res=%d, shot=%d)\n",
			ok ? "PASS" : "FAIL", _NewMapShot.Step, new_res, int(_NewMapShot.AskedShot && wrote));
	}
	SuppressProfileArm = true;
	int result = Shot_Click(SK_PLAY, 0);
	SuppressProfileArm = false;
	DebugString("HoloShot: match: START clicked, result %d\n", result);
	End();
	GameInFocus = focus;
	return(result == 1 ? 1 : 0);
}


void SkirmishScreenClass::Holo_Shoot(char const * folder, char const * scheme)
{
	char name[64];
	bool const stills = HiddenSurface->Get_Height() <= 1080;
	HoloShellClass & holo = HoloShellClass::Get();
	holo.Freeze(Holo_Shot_Clock());
	Begin();
	if (Holo_Shot_Logos()) {
		Holo_Shot_Passes(72);
		snprintf(name, sizeof(name), "logos_%s_skirmish", scheme);
		Holo_Shot_Logo(folder, name, SK_SLOT_SIDE, 0);
		int large = -1;
		int small_map = -1;
		for (int index = 0; index < Session.Scenarios.Count(); index++) {
			if (Map_Kind(index) == MAPKIND_CUSTOM || index == Random_Index() || !Mode_Takes(index)) continue;
			int const count = Map_Count(index);
			if (large < 0 && count >= 8) large = index;
			if (small_map < 0 && count == 2) small_map = index;
		}
		int const levels[3] = {DIFF_EASY, DIFF_NORMAL, DIFF_HARD};
		auto same = [&](int seats) {
			bool ok = Computers() == seats;
			for (int slot = 1; slot <= seats; slot++) ok = ok && Slots[slot].Status == levels[slot % 3];
			return(ok);
		};
		Select_Map(large);
		for (int slot = 1; slot < 8; slot++) Slots[slot].Status = levels[slot % 3];
		Slots[0].Start = 5;
		bool passed = large >= 0 && small_map >= 0 && same(7);
		Select_Map(small_map);
		passed = passed && same(1) && Slots[0].Start == -1;
		Select_Map(large);
		Holo_Input_Check("logos", scheme, "seats a smaller map closed come back", passed && same(7) && Slots[0].Start == 5);
		Select_Map(small_map);
		while (Slots[1].Status != SLOT_CLOSED) Cycle(SK_SLOT_TYPE, 1, 1);
		Select_Map(large);
		Holo_Input_Check("logos", scheme, "a seat the player closed stays closed", Computers() == 0);
		for (int slot = 1; slot < 8; slot++) Slots[slot].Status = levels[slot % 3];
		HeldOpen = 0;
		Select_Map(small_map);
		Slots[1].Status = SLOT_CLOSED;
		Remember_Profile();
		Holo_Input_Check("logos", scheme, "and is not saved to come back", std::all_of(std::begin(HeldStatus), std::end(HeldStatus), [](int level) {return(level == SLOT_CLOSED);}));
		End();
		return;
	}
	Holo_Shot_Passes(12);
	snprintf(name, sizeof(name), "p1_skirmish_%s_opening", scheme);
	if (stills) Holo_Shot_Still(folder, name);
	Holo_Shot_Passes(60);
	snprintf(name, sizeof(name), "p1_skirmish_%s_open", scheme);
	if (stills) Holo_Shot_Still(folder, name);
	double const steady = Holo_Shot_Passes(60);
	double const page = Holo_Shot_Passes(30, true);
	DebugString("HoloShot: p1_skirmish_%s %dx%d pass %.2f ms steady, %.2f ms with the page drawn again\n", scheme, HiddenSurface->Get_Width(), HiddenSurface->Get_Height(), steady, page);
	if (stills) {
		Shot_Hover(SK_MAP, 1);
		Click(SK_SLOT_COLOR, 0, 1);
		Holo_Shot_Passes(10);
		snprintf(name, sizeof(name), "p1_skirmish_%s_focus_list", scheme);
		Holo_Shot_Still(folder, name);
		Close_Dropdown();
		Shot_Hover(-1, -1);
		char path[MAX_PATH];
		snprintf(path, sizeof(path), "%s/p1_skirmish_flat_1920x1080.bmp", folder);
		Snapshot(path, 1920, 1080);

		// Keys and clicks as the player gives them, through Step, on the holotable page (review step).
		bool const focus = GameInFocus;
		GameInFocus = true;
		Dirty = true;
		Holo_Shot_Passes(2);
		int const map = MapIndex;
		Shot_Key(VK_DOWN);
		Holo_Input_Check("skirmish", scheme, "down arrow picks the next map", MapIndex != map && MapIndex >= 0);
		Holo_Shot_Passes(20);
		snprintf(name, sizeof(name), "p1_skirmish_%s_map_by_key", scheme);
		Holo_Shot_Still(folder, name);
		int target = -1;
		for (int index : Visible) {
			if (index >= 0 && index != MapIndex && index != map) {
				target = index;
				break;
			}
		}
		Holo_Input_Check("skirmish", scheme, "click on another map row", target >= 0 && Shot_Click(SK_MAP, target) == -1 && MapIndex == target);
		Holo_Shot_Passes(20);
		snprintf(name, sizeof(name), "p1_skirmish_%s_map_by_click", scheme);
		Holo_Shot_Still(folder, name);
		int const color = Slots[0].Color;
		Holo_Input_Check("skirmish", scheme, "click opens seat 1's colour list", Shot_Click(SK_SLOT_COLOR, 0) == -1 && Shot_Dropdown_Open());
		int alternate = -1;
		for (ShellHitType const & hit : Page_Hits()) {
			if (hit.Id == SHELL_DROPDOWN_ITEM_HIT && !(hit.Flags & SHELL_HIT_STATE_ON)) {
				alternate = hit.Arg;
				break;
			}
		}
		Holo_Input_Check("skirmish", scheme, "click on another colour in the list", alternate >= 0 &&
			Shot_Click(SHELL_DROPDOWN_ITEM_HIT, alternate) == -1 && !Shot_Dropdown_Open() && Slots[0].Color != color);
		Holo_Input_Check("skirmish", scheme, "click on seat 1's name starts editing", Shot_Click(SK_SLOT_NAME, 0) == -1 && Editing);
		size_t const length = Name.size();
		Shot_Key('X');
		Holo_Input_Check("skirmish", scheme, "a letter is typed into the name", Name.size() == length + 1);
		Shot_Key(VK_BACK);
		Holo_Input_Check("skirmish", scheme, "backspace takes it out", Name.size() == length);
		Shot_Key(VK_ESCAPE);
		Holo_Input_Check("skirmish", scheme, "escape ends the editing", !Editing);
		Holo_Input_Check("skirmish", scheme, "escape leaves the page", Shot_Key(VK_ESCAPE) == 0);
		GameInFocus = focus;

		Holo_Shot_Passes(3, true);
	}
	End();
}


void SkirmishScreenClass::Drag(int id, int arg, float fraction)
{
	if (id == SK_GEN_SLIDER) {
		GenSliderType const & slider = GenSliders[arg];
		int const smax = Gen_Slider_Max(arg);
		int const value = slider.Min + (int)std::lround(fraction * (smax - slider.Min));
		// A slider held or clicked at its current value changes nothing and starts no build.
		if (RandomMapGen.SeedData.*slider.Field == value) {
			return;
		}
		RandomMapGen.SeedData.*slider.Field = value;
		if (slider.Field == &MapSeedClass::NumPlayers && !GenSymmetryCustom) {
			RandomMapGen.SeedData.Symmetry = MapSeedClass::Default_Symmetry_For_Players(RandomMapGen.SeedData.NumPlayers);
		}
		Gen_Apply_Rules();
		return;
	}
	if (id == SK_SCROLL) {
		int range = std::max(0, (int)Visible.size() - ListRows);
		Scroll = (int)std::lround(fraction * range);
		return;
	}
	if (id != SK_SLIDER) {
		return;
	}
	switch (arg) {
		case SKS_SPEED:
			Speed = 6 - (int)std::lround(fraction * 6.0f);
			break;
		case SKS_CREDITS: {
			int maxmoney = std::max(Rule->MPMaxMoney, MIN_MONEY + MONEY_STEP);
			int steps = (maxmoney - MIN_MONEY) / MONEY_STEP;
			Credits = MIN_MONEY + (int)std::lround(fraction * steps) * MONEY_STEP;
			Credits = std::min(Credits, maxmoney);
			break;
		}
		case SKS_UNITS:
			Units = SessionClass::CountMin[1] + (int)std::lround(fraction * (SessionClass::CountMax[1] - SessionClass::CountMin[1]));
			break;
		case SKS_TECH:
			Tech = 1 + (int)std::lround(fraction * (MPLAYER_BUILD_LEVEL_MAX - 1));
			break;
	}
}


void SkirmishScreenClass::Wheel(int id, int arg, int steps)
{
	switch (id) {
		case SK_TAB:
			Open_Tab(std::clamp(Tab + (steps > 0 ? -1 : 1), 0, Tab_Count() - 1));
			break;

		case SK_MAP:
		case SK_MISSION:
		case SK_MAP_LIST:
		case SK_SCROLL:
		case SK_SAVED:
		case SK_SAVED_DELETE:
		case SK_GENERATOR:
		case SK_RANDOM_MAP:
			Scroll = std::clamp(Scroll - steps * 3, 0, std::max(0, (int)Visible.size() - ListRows));
			break;

		case SK_MISSION_DIFF:
			MissionDifficulty = std::clamp(MissionDifficulty - steps, 0, DIFF_COUNT - 1);
			LastLiveMissionDifficulty = MissionDifficulty;
			break;

		case SK_SLOT_TYPE:
		case SK_SLOT_SIDE:
		case SK_SLOT_TEAM:
		case SK_SLOT_START:
		case SK_SLOT_COLOR:
		case SK_SLOT_STYLE:
			Cycle(id, arg, -steps);
			break;

		case SK_MODE: {
			int count = GameModes::Count();
			int step = steps > 0 ? -1 : 1;
			int mode = std::clamp(Session.Options.GameMode, 0, count - 1);
			for (int tries = 0; tries < count; tries++) {
				mode = (mode + step + count) % count;
				if (!Live || Live_Takes_Mode(GameModes::At(mode))) break;
			}
			Session.Options.GameMode = mode;
			Mode_Changed();
			break;
		}

		case SK_RULESET: {
			// Rulesets whose files are not installed are passed over.
			int step = steps > 0 ? -1 : 1;
			int ruleset = std::clamp(Session.Options.Ruleset, 0, RULESET_COUNT - 1);
			for (int tries = 0; tries < RULESET_COUNT; tries++) {
				ruleset = (ruleset + step + RULESET_COUNT) % RULESET_COUNT;
				if (Rulesets::Available(ruleset)) break;
			}
			if (ruleset != Session.Options.Ruleset) {
				Session.Options.Ruleset = ruleset;
				GenStale = true;
			}
			break;
		}

		case SK_HORDE:
			if (GameModes::At(Session.Options.GameMode).Horde) {
				Session.Options.HordeSetup = Horde::Next_Setup(Session.Options.GameMode, Session.Options.HordeSetup, arg, steps > 0 ? -1 : 1);
				if (!Horde::Setup_Versus(Session.Options.GameMode, Session.Options.HordeSetup)) {
					for (SlotType & slot : Slots) {
						slot.Team = 0;
					}
				}
			}
			break;

		case SK_TIMELIMIT:
			if (GameModes::Takes_Time_Limit(Session.Options.GameMode)) {
				Session.Options.TimeLimit = TimeLimit::Next(GameModes::Time_Limit(Session.Options.GameMode, Session.Options.TimeLimit), steps > 0 ? -1 : 1);
			}
			break;

		case SK_GEN_CYCLE:
			Gen_Cycle(arg, -steps);
			break;

		case SK_GEN_SEED:
			// The wheel turns the seed the way it turns the other pickers.
			SeedEditing = false;
			RandomMapGen.SeedData.Seed = (RandomMapGen.SeedData.Seed - steps + 65536) % 65536;
			Gen_Apply_Rules();
			break;

		case SK_GEN_SLIDER:
			Gen_Step(arg, steps);
			break;

		case SK_SLIDER: {
			if (arg == SKS_SPEED) Speed = std::clamp(Speed - steps, 0, 6);
			if (arg == SKS_CREDITS) Credits = std::clamp(Credits + steps * MONEY_STEP, MIN_MONEY, std::max(Rule->MPMaxMoney, MIN_MONEY));
			if (arg == SKS_UNITS) Units = std::clamp(Units + steps, SessionClass::CountMin[1], SessionClass::CountMax[1]);
			if (arg == SKS_TECH) Tech = std::clamp(Tech + steps, 1, MPLAYER_BUILD_LEVEL_MAX);
			break;
		}
	}
}


int SkirmishScreenClass::Click(int id, int arg, int direction)
{
	if (Editing && id != SK_SLOT_NAME) {
		Editing = false;
	}
	// A seed being typed is applied with Enter, GENERATE or PLAY; a click anywhere else drops it.
	if (SeedEditing && id != SK_GEN_SEED) {
		if (id == SK_GEN_GENERATE || id == SK_PLAY) {
			Apply_Typed_Seed();
		}
		SeedEditing = false;
	}
	TabFocus = MapTabs::FOCUS_NONE;

	switch (id) {
		case SK_BACK:
			Scenario_Set_Lifeforms_Override(-1);
			Remember_Profile();
			return(0);

		case SK_PLAY:
			return(Start_Game() ? 1 : -1);

		case SK_NEW_MAP:
			if (Live && !Generating) {
				return(Open_New_Map() ? 1 : -1);
			}
			break;

		case SK_FILTER:
			Filter = arg;
			Build_Visible();
			Scroll_To_Selection();
			break;

		case SK_MAP:
			GenMode = false;
			Select_Map(arg);
			break;

		case SK_MISSION:
			GenMode = false;
			Select_Mission(arg);
			break;

		case SK_MISSION_GAME:
			MissionGameFilter = arg;
			Build_Visible();
			if (MissionIndex < 0 || !Matches_Mission_Filter(MissionIndex)) {
				int const pick = Pick_Mission(LastLiveMission.c_str(), true);
				if (pick >= 0) Select_Mission(pick);
				else {
					MissionIndex = -1;
					PreviewPixels.clear();
					PreviewWidth = PreviewHeight = 0;
				}
			}
			Scroll_To_Selection();
			break;

		case SK_MISSION_SIDE:
			MissionSideFilter = arg;
			Build_Visible();
			if (MissionIndex < 0 || !Matches_Mission_Filter(MissionIndex)) {
				int const pick = Pick_Mission(LastLiveMission.c_str(), true);
				if (pick >= 0) Select_Mission(pick);
				else {
					MissionIndex = -1;
					PreviewPixels.clear();
					PreviewWidth = PreviewHeight = 0;
				}
			}
			Scroll_To_Selection();
			break;

		case SK_MISSION_DIFF:
			MissionDifficulty = std::clamp(arg, 0, DIFF_COUNT - 1);
			LastLiveMissionDifficulty = MissionDifficulty;
			break;

		case SK_TAB:
			Open_Tab(arg);
			break;

		case SK_GENERATOR:
			Enter_Generator();
			break;

		case SK_RANDOM_MAP:
			New_Map();
			break;

		case SK_KIND:
			KindFilter = arg;
			Build_Visible();
			Scroll_To_Selection();
			break;

		case SK_SAVED:
			Load_Saved_File(arg);
			break;

		case SK_NAME_SAVE:
			if (!SaveName.empty()) {
				Naming = false;
				Save_Generated(SaveName.c_str());
			}
			break;

		case SK_NAME_CANCEL:
			Naming = false;
			break;

		case SK_GEN_CYCLE:
			Gen_Cycle(arg, direction);
			break;

		case SK_GEN_SEED:
			// The arrows step the seed; a left click on the number itself starts typing one.
			if (direction > 0 && ClickButton == VK_LBUTTON && MouseX < SeedArrowX) {
				if (!SeedEditing) {
					SeedEditing = true;
					SeedText.clear();
				}
				break;
			}
			SeedEditing = false;
			RandomMapGen.SeedData.Seed = (RandomMapGen.SeedData.Seed + direction + 65536) % 65536;
			Gen_Apply_Rules();
			break;

		case SK_GEN_REROLL:
			Reroll_Seed();
			Gen_Apply_Rules();
			break;

		case SK_GEN_CHECK: {
			MapSeedClass & seed = RandomMapGen.SeedData;
			if (arg == 0) {
				seed.TiberiumWildlife = seed.TiberiumWildlife > 0 ? 0 : 30;
				Lifeforms = seed.TiberiumWildlife > 0 ? 1 : 0;
			}
			if (arg == 1) seed.UseIonStorms = !seed.UseIonStorms;
			if (arg == 2) seed.UseTransitions = !seed.UseTransitions;
			if (arg == 3) seed.UseTechStructures = !seed.UseTechStructures;
			Gen_Apply_Rules();
			break;
		}

		case SK_GEN_SURPRISE:
			RandomMapGen.SeedData.Randomize();
			GenSymmetryCustom = false;
			Gen_Apply_Rules();
			break;

		case SK_GEN_GENERATE:
			Generate("button");
			break;

		case SK_GEN_SAVE:
			if (GenStale || Generating) {
				Status = "GENERATE A MAP FIRST";
				StatusError = true;
			} else {
				// The player names the map before it is kept.
				Naming = true;
				SaveName = Default_Save_Name();
			}
			break;

		case SK_GEN_DELETE: {
			int saved = Saved_Index_For_Current();
			if (saved >= 0) Request_Delete(saved);
			break;
		}

		case SK_SAVED_DELETE:
			Request_Delete(arg);
			break;

		case SK_DEL_CONFIRM:
			Confirm_Delete();
			break;

		case SK_DEL_CANCEL:
			Deleting = false;
			break;

		case SK_GEN_DONE:
			Leave_Generator();
			break;

		case SK_GEN_BLOCK:
			break;

		case SK_MODE:
		case SK_RULESET:
		case SK_TIMELIMIT:
		case SK_HORDE:
			Wheel(id, arg, -direction);
			break;

		case SK_GAME:
			Set_Game(!GameFirestorm);
			break;

		case SK_ZONE:
			if (ZoneMode::Offered(Session.Options.GameMode)) Session.Options.ShrinkingZone = !Session.Options.ShrinkingZone;
			break;

		case SK_RULE:
			Rules[arg] = !Rules[arg];
			// A short game needs bases to lose, so the two are tied as in the dialog.
			if (arg == SKR_SHORT && Rules[SKR_SHORT]) Rules[SKR_BASES] = true;
			if (arg == SKR_BASES && !Rules[SKR_BASES]) Rules[SKR_SHORT] = false;
			break;

		case SK_IONSTORMS: {
			bool enabled = false;
			bool const on = Ion_Storms_Value(enabled);
			if (enabled) Session.Options.IonStorms = on ? 0 : 1;
			break;
		}

		case SK_LIFEFORMS: {
			bool const on = Lifeforms_Value();
			Lifeforms = on ? 0 : 1;
			if (GenMode || (MapIndex >= 0 && MapIndex == Random_Index())) {
				RandomMapGen.SeedData.TiberiumWildlife = (Lifeforms > 0)
					? std::max(RandomMapGen.SeedData.TiberiumWildlife, 30)
					: 0;
			}
			break;
		}

		case SK_SLOT_NAME:
			Editing = !Editing;
			break;

		case SK_SLOT_TYPE:
		case SK_SLOT_SIDE:
		case SK_SLOT_TEAM:
		case SK_SLOT_START:
		case SK_SLOT_STYLE:
			Cycle(id, arg, direction);
			break;

		case SK_PREVIEW_START:
			if (!Observing && !Is_Sole_Survivor_Active() && arg >= 0 && arg < MapPreviewClass::MAX_PREVIEW_WAYPOINTS && Waypoints[arg].Valid) {
				HeldStart[0] = -1;
				if (Slots[0].Start == arg) {
					Slots[0].Start = -1;
				} else {
					bool taken = false;
					for (int s = 1; s < SLOT_COUNT; s++) {
						if (Slots[s].Status != SLOT_CLOSED && Slots[s].Start == arg) { taken = true; break; }
					}
					if (!taken) Slots[0].Start = arg;
				}
			}
			break;

		case SK_SLOT_COLOR:
			if (direction > 0) {
				if (arg >= 0 && arg < SLOT_COUNT && !(Slots[arg].Status == SLOT_HUMAN && Observing)) {
					bool const include_random = (Slots[arg].Status != SLOT_HUMAN);
					unsigned mask = 0;
					for (int c = 0; c < PlayerColors::COUNT; ++c) {
						if (Color_Taken(c, arg)) {
							mask |= (1u << c);
						}
					}
					Open_Dropdown(SK_SLOT_COLOR, arg, Slots[arg].Color,
						Shell_Color_Dropdown_Options(include_random, -1, 0, mask, Slots[arg].Color));
				}
			} else {
				Cycle(id, arg, direction);
			}
			break;
	}
	return(-1);
}


void SkirmishScreenClass::Select_Dropdown(int id, int arg, int value)
{
	if (id != SK_SLOT_COLOR || arg < 0 || arg >= SLOT_COUNT) {
		return;
	}
	SlotType & entry = Slots[arg];
	if (entry.Status == SLOT_CLOSED || (entry.Status == SLOT_HUMAN && Observing)) {
		return;
	}
	if (value == -1 && entry.Status != SLOT_HUMAN) {
		entry.Color = -1;
		return;
	}
	if (PlayerColors::Is_Valid(value) && !Color_Taken(value, arg)) {
		entry.Color = value;
	}
}


int SkirmishScreenClass::Key(int code, int key)
{
	if (Deleting) {
		if (code == VK_ESCAPE) {
			Deleting = false;
		} else if (code == VK_RETURN) {
			Shell_Play_Sound(SHELL_SFX_SELECT);
			Confirm_Delete();
		}
		return(-1);
	}

	if (Naming) {
		if (code == VK_ESCAPE) {
			Naming = false;
		} else if (code == VK_RETURN) {
			if (!SaveName.empty()) {
				Shell_Play_Sound(SHELL_SFX_SELECT);
				Naming = false;
				Save_Generated(SaveName.c_str());
			}
		} else if (code == VK_BACK) {
			if (!SaveName.empty()) SaveName.pop_back();
		} else {
			char ch = Keyboard->To_ASCII((KeyNumType)key);
			if (ch >= 32 && ch < 127 && SaveName.size() < 60) {
				SaveName.push_back(ch);
			}
		}
		return(-1);
	}

	// A seed typed into the seed field: digits only, put in force with Enter.
	if (SeedEditing) {
		if (code == VK_ESCAPE) {
			SeedEditing = false;
		} else if (code == VK_RETURN) {
			Shell_Play_Sound(SHELL_SFX_SELECT);
			Apply_Typed_Seed();
		} else if (code == VK_BACK) {
			if (!SeedText.empty()) SeedText.pop_back();
		} else {
			char ch = Keyboard->To_ASCII((KeyNumType)key);
			if (ch >= '0' && ch <= '9' && SeedText.size() < 5) {
				SeedText.push_back(ch);
			}
		}
		return(-1);
	}

	if (Editing) {
		if (code == VK_RETURN || code == VK_ESCAPE) {
			if (code == VK_RETURN) {
				Shell_Play_Sound(SHELL_SFX_SELECT);
			}
			Editing = false;
			if (Name.empty()) Name = Session.Handle;
			return(-1);
		}
		if (code == VK_BACK) {
			if (!Name.empty()) Name.pop_back();
			return(-1);
		}
		char ch = Keyboard->To_ASCII((KeyNumType)key);
		if (ch >= 32 && ch < 127 && (int)Name.size() < MPLAYER_NAME_MAX - 1) {
			Name.push_back(ch);
		}
		return(-1);
	}

	switch (code) {
		case VK_ESCAPE:
			// Escape closes the generator window first, and only then the setup.
			if (GenMode) {
				Leave_Generator();
				return(-1);
			}
			Remember_Profile();
			return(0);

		case VK_TAB:
		case VK_LEFT:
		case VK_RIGHT: {
			int const tab = code == VK_TAB
				? (Tab + 1) % Tab_Count()
				: std::clamp(Tab + (code == VK_LEFT ? -1 : 1), 0, Tab_Count() - 1);
			if (!GenMode && tab != Tab) {
				Shell_Play_Sound(SHELL_SFX_ROLLOVER);
				Open_Tab(tab);
			}
			break;
		}

		case VK_RETURN:
		case VK_SPACE: {
			// What the keyboard is on in the Custom tab comes first; otherwise Enter plays.
			int const focus = GenMode ? MapTabs::FOCUS_NONE : TabFocus;
			if (focus == MapTabs::FOCUS_NONE) {
				if (code == VK_SPACE) break;
				Shell_Play_Sound(SHELL_SFX_SELECT);
				return(Start_Game() ? 1 : -1);
			}
			Shell_Play_Sound(SHELL_SFX_SELECT);
			if (focus >= MapTabs::FOCUS_MAP) {
				// Picked: the next Enter plays it.
				if (focus - MapTabs::FOCUS_MAP < (int)Visible.size()) {
					int const index = Visible[focus - MapTabs::FOCUS_MAP];
					if (index <= -2) Click(SK_SAVED, -2 - index, 1);
					else Click(SK_MAP, index, 1);
				}
			} else {
				Click(focus == MapTabs::FOCUS_GENERATOR ? SK_GENERATOR : SK_RANDOM_MAP, 0, 1);
				TabFocus = focus;
			}
			break;
		}

		case VK_DELETE:
			if (!GenMode && TabFocus >= MapTabs::FOCUS_MAP && TabFocus - MapTabs::FOCUS_MAP < (int)Visible.size()) {
				int const index = Visible[TabFocus - MapTabs::FOCUS_MAP];
				if (index <= -2) Request_Delete(-2 - index);
			}
			break;

		case VK_UP:
		case VK_DOWN: {
			// The arrows step through the ready-made maps; on the Custom tab they only move the mark, as a saved
			// map is built when it is picked, which takes a moment. The list is hidden under the generator.
			if (GenMode) {
				break;
			}
			if (On_Missions_Tab()) {
				auto found = std::find(Visible.begin(), Visible.end(), MissionIndex);
				int row = found == Visible.end() ? 0 : (int)(found - Visible.begin()) + (code == VK_DOWN ? 1 : -1);
				if (!Visible.empty()) {
					row = std::clamp(row, 0, (int)Visible.size() - 1);
					if (Visible[row] != MissionIndex) {
						Shell_Play_Sound(SHELL_SFX_ROLLOVER);
					}
					Select_Mission(Visible[row]);
					Scroll_To_Selection();
				}
				break;
			}
			if (Tab == MapTabs::TAB_CUSTOM) {
				int const focus = MapTabs::Step_Focus(TabFocus, code == VK_DOWN ? 1 : -1, (int)Visible.size());
				if (focus != TabFocus) Shell_Play_Sound(SHELL_SFX_ROLLOVER);
				TabFocus = focus;
				int const row = focus - MapTabs::FOCUS_MAP;
				if (row >= 0) Scroll = std::clamp(Scroll, row - ListRows + 1, row);
				break;
			}
			auto found = std::find(Visible.begin(), Visible.end(), MapIndex);
			int row = found == Visible.end() ? 0 : (int)(found - Visible.begin()) + (code == VK_DOWN ? 1 : -1);
			if (!Visible.empty()) {
				row = std::clamp(row, 0, (int)Visible.size() - 1);
				if (Visible[row] >= 0) {
					if (Visible[row] != MapIndex) {
						Shell_Play_Sound(SHELL_SFX_ROLLOVER);
					}
					Select_Map(Visible[row]);
					Scroll_To_Selection();
				}
			}
			break;
		}

		case VK_PRIOR:
			Scroll = std::max(0, Scroll - ListRows);
			break;

		case VK_NEXT:
			Scroll = std::clamp(Scroll + ListRows, 0, std::max(0, (int)Visible.size() - ListRows));
			break;
	}
	return(-1);
}


void SkirmishScreenClass::Remember_Profile(void)
{
	// The name, side and color a player goes by in matches are not the map editor's to change.
	if (!Live) {
		strncpy(Session.Handle, Name.empty() ? Session.Handle : Name.c_str(), sizeof(Session.Handle) - 1);
		Session.Handle[sizeof(Session.Handle) - 1] = '\0';
		Session.House = Slots[0].Side;
		Session.ColorIdx = Slots[0].Color;
		Session.PrefColor = Session.ColorIdx;
	}
	// Seats are held only while the map is full. Room left on it is the player's own choice, and is kept.
	if (Open_Slots() < Map_Max()) std::fill(std::begin(HeldStatus), std::end(HeldStatus), SLOT_CLOSED);
	Save_Setup();
}

static std::string RuleKey(int rule)
{
	return("Rule" + std::to_string(rule));
}


/*
**	Puts the setup the player left behind back on the screen. Anything missing or out of range
**	keeps the default the constructor chose, and a seat table that does not hang together (two
**	seats of one colour, a side this game does not have) is dropped whole rather than half used.
*/
void SkirmishScreenClass::Load_Setup(void)
{
	char const * const setup_sec = "Setup";
	char const * const rules_sec = "Rules";
	char const * const seat_pfx = "Seat";

	// The first visit to the map editor starts from the skirmish setup; from then on it has its own.
	INIClass ini;
	bool const own = Live && Profiles.Load_Live_Play(ini);
	if ((!own && !Profiles.Load_Skirmish(ini)) || !ini.Is_Present(setup_sec)) {
		return;
	}
	if (own) {
		char name[MPLAYER_NAME_MAX];
		ini.Get_String(setup_sec, "Name", Name.c_str(), name, sizeof(name));
		if (name[0] != '\0') Name = name;
	}

	Speed = std::clamp(ini.Get_Int(setup_sec, "Speed", Speed), 0, 6);
	int maxmoney = std::max(Rule->MPMaxMoney, MIN_MONEY + MONEY_STEP);
	Credits = std::clamp(ini.Get_Int(setup_sec, "Credits", Credits), MIN_MONEY, maxmoney);
	Units = std::clamp(ini.Get_Int(setup_sec, "Units", Units), SessionClass::CountMin[1], SessionClass::CountMax[1]);
	Tech = std::clamp(ini.Get_Int(setup_sec, "Tech", Tech), 1, MPLAYER_BUILD_LEVEL_MAX);

	for (int rule = 0; rule < SKR_COUNT; rule++) {
		Rules[rule] = ini.Get_Int(rules_sec, RuleKey(rule).c_str(), Rules[rule] ? 1 : 0) != 0;
	}

	char named[32];
	ini.Get_String(setup_sec, "Mode", GameModes::At(Session.Options.GameMode).ID, named, sizeof(named));
	Session.Options.GameMode = std::max(0, GameModes::Find(named));
	Session.Options.TimeLimit = std::clamp(ini.Get_Int(setup_sec, "TimeLimit", -1), -1, TimeLimit::MAX_MINUTES);
	Session.Options.HordeSetup = std::max(-1, ini.Get_Int(setup_sec, "HordeSetup", -1));
	Session.Options.ShrinkingZone = ini.Get_Bool(setup_sec, "ShrinkingZone", true);
	GameFirestorm = ini.Get_Bool(setup_sec, "Firestorm", GameFirestorm);

	SlotType loaded[SLOT_COUNT];
	int held[SLOT_COUNT];
	std::fill(std::begin(held), std::end(held), SLOT_CLOSED);
	bool valid = true;
	unsigned colors = 0;
	char seat0[32];
	snprintf(seat0, sizeof(seat0), "%s0", seat_pfx);
	bool const observe = !Live && ini.Get_Bool(seat0, "Observe", false);
	for (int slot = 0; slot < SLOT_COUNT && valid; slot++) {
		char section[32];
		snprintf(section, sizeof(section), "%s%d", seat_pfx, slot);
		if (!ini.Is_Present(section)) {
			// Setups saved before the observer's ninth seat, or before sixteen seats, leave the rest closed.
			if (slot >= DEFAULT_MAX_PLAYERS) {
				loaded[slot] = Slots[slot];
				loaded[slot].Status = SLOT_CLOSED;
				continue;
			}
			valid = false;
			break;
		}

		SlotType entry = Slots[slot];
		entry.Status = ini.Get_Int(section, "Status", entry.Status);
		entry.Side = ini.Get_Int(section, "Side", entry.Side);
		entry.Color = ini.Get_Int(section, "Color", entry.Color);
		entry.Start = ini.Get_Int(section, "Start", entry.Start);
		entry.Team = ini.Get_Int(section, "Team", entry.Team);
		entry.Style = std::clamp(ini.Get_Int(section, "Style", entry.Style), 0, (int)AIP_RANDOM);

		if ((slot == 0) != (entry.Status == SLOT_HUMAN)) valid = false;
		if (entry.Status != SLOT_HUMAN && entry.Status != SLOT_CLOSED && entry.Status != DIFF_EASY && entry.Status != DIFF_NORMAL && entry.Status != DIFF_HARD) valid = false;
		if (entry.Color < -1 || entry.Color >= PlayerColors::COUNT || entry.Team < 0 || entry.Team > 4 || entry.Start < -1 || entry.Start >= MAX_START_POSITIONS) valid = false;
		if (entry.Side != -1 && std::find(Houses.begin(), Houses.end(), entry.Side) == Houses.end()) valid = false;
		if (entry.Status != SLOT_CLOSED && entry.Color >= 0 && !(slot == 0 && observe)) {
			if (colors & (1u << entry.Color)) valid = false;
			colors |= 1u << entry.Color;
		}
		int const level = ini.Get_Int(section, "Held", SLOT_CLOSED);
		if (slot > 0 && entry.Status == SLOT_CLOSED && (level == DIFF_EASY || level == DIFF_NORMAL || level == DIFF_HARD)) held[slot] = level;
		loaded[slot] = entry;
	}
	// A skirmish without opponents leaves the map editor nobody to place units for but the player: its first visit keeps the usual three.
	if (valid && Live && !own && std::all_of(loaded + 1, loaded + SLOT_COUNT, [](SlotType const & seat) {return(seat.Status == SLOT_CLOSED);})) valid = false;
	if (valid) {
		// The human seat's side and colour are the player's own and already came from them, except in the map editor.
		if (!own || loaded[0].Side < 0) loaded[0].Side = Slots[0].Side;
		if (!own || loaded[0].Color < 0) loaded[0].Color = Slots[0].Color;
		for (int slot = 0; slot < SLOT_COUNT; slot++) {
			Slots[slot] = loaded[slot];
			HeldStatus[slot] = held[slot];
		}
		Observing = observe;
		for (int slot = Table_Rows(); slot < SLOT_COUNT; slot++) {
			Slots[slot].Status = SLOT_CLOSED;
		}
	}

	char map[MAX_PATH];
	ini.Get_String(setup_sec, "Map", "", map, sizeof(map));
	if (map[0] != '\0') {
		LastSkirmishMap = map;
	}
	if (own) {
		char mission[MAX_PATH] = "";
		ini.Get_String(setup_sec, "Mission", "", mission, sizeof(mission));
		if (mission[0] != '\0') {
			LastLiveMission = mission;
		}
		LastLiveTab = std::clamp(ini.Get_Int(setup_sec, "Tab", LastLiveTab), 0, TAB_MISSIONS);
		MissionDifficulty = std::clamp(ini.Get_Int(setup_sec, "MissionDifficulty", MissionDifficulty), 0, DIFF_COUNT - 1);
		LastLiveMissionDifficulty = MissionDifficulty;
	}

	// The random map generator's settings, as Save_Setup left them. They are fixed up when the
	// generator opens (Enter_Generator), once the game the match is played as is in force.
	char const * const gen_sec = "Generator";
	if (ini.Is_Present(gen_sec)) {
		MapSeedClass & seed = RandomMapGen.SeedData;
		seed.Width = ini.Get_Int(gen_sec, "Width", seed.Width);
		seed.Height = ini.Get_Int(gen_sec, "Height", seed.Height);
		seed.NumPlayers = ini.Get_Int(gen_sec, "NumPlayers", seed.NumPlayers);
		seed.Seed = ini.Get_Int(gen_sec, "Seed", seed.Seed);
		seed.Biome = ini.Get_Int(gen_sec, "Biome", seed.Biome);
		seed.Time = ini.Get_Int(gen_sec, "Time", seed.Time);
		seed.Cliffs = ini.Get_Int(gen_sec, "RegionSize", seed.Cliffs);
		seed.Hills = ini.Get_Int(gen_sec, "Ruggedness", seed.Hills);
		seed.Accessibility = ini.Get_Int(gen_sec, "Accessibility", seed.Accessibility);
		seed.WaterAmount = ini.Get_Int(gen_sec, "WaterAmount", seed.WaterAmount);
		seed.Tiberium = ini.Get_Int(gen_sec, "Tiberium", seed.Tiberium);
		seed.TiberiumLayout = ini.Get_Int(gen_sec, "TiberiumLayout", seed.TiberiumLayout);
		seed.Vegetation = ini.Get_Int(gen_sec, "Vegetation", seed.Vegetation);
		seed.Cities = ini.Get_Int(gen_sec, "UrbanPresence", seed.Cities);
		seed.VeinholeMonsters = ini.Get_Int(gen_sec, "VeinholeMonsters", seed.VeinholeMonsters);
		seed.TiberiumWildlife = ini.Get_Int(gen_sec, "TiberiumWildlife", seed.TiberiumWildlife);
		seed.TechStructures = ini.Get_Int(gen_sec, "TechStructures", seed.TechStructures);
		seed.Symmetry = ini.Get_Int(gen_sec, "Symmetry", seed.Symmetry);
		seed.UseTechStructures = ini.Get_Bool(gen_sec, "UseTechStructures", seed.UseTechStructures);
		seed.UseIonStorms = ini.Get_Bool(gen_sec, "UseIonStorms", seed.UseIonStorms);
		seed.UseBlueTiberium = ini.Get_Bool(gen_sec, "UseBlueTiberium", seed.UseBlueTiberium);
		seed.UseTransitions = ini.Get_Bool(gen_sec, "UseTransitions", seed.UseTransitions);
		GenSymmetryCustom = ini.Get_Bool(gen_sec, "SymmetryChosen", GenSymmetryCustom);
		seed.Seed = seed.Seed >= 0 ? std::min(seed.Seed, 65535) : -1;
	}
}


/*
**	Writes the setup down for the next visit, beside the player's other things.
*/
void SkirmishScreenClass::Save_Setup(void) const
{
	char const * const setup_sec = "Setup";
	char const * const rules_sec = "Rules";
	char const * const seat_pfx = "Seat";

	INIClass ini;
	if (Live) {
		Profiles.Load_Live_Play(ini);
		ini.Put_String(setup_sec, "Name", Name.c_str());
	} else {
		Profiles.Load_Skirmish(ini);
	}
	ini.Put_Int(setup_sec, "Speed", Speed);
	ini.Put_Int(setup_sec, "Credits", Credits);
	ini.Put_Int(setup_sec, "Units", Units);
	ini.Put_Int(setup_sec, "Tech", Tech);
	ini.Put_String(setup_sec, "Mode", GameModes::At(Session.Options.GameMode).ID);
	ini.Put_String(setup_sec, "Ruleset", Rulesets::ID(RULESET_DEFINITIVE));
	ini.Put_Int(setup_sec, "TimeLimit", Session.Options.TimeLimit);
	ini.Put_Int(setup_sec, "HordeSetup", Session.Options.HordeSetup);
	ini.Put_Bool(setup_sec, "ShrinkingZone", Session.Options.ShrinkingZone);
	ini.Put_Bool(setup_sec, "Firestorm", GameFirestorm);
	if (!LastSkirmishMap.empty()) {
		ini.Put_String(setup_sec, "Map", LastSkirmishMap.c_str());
	}
	if (Live) {
		ini.Put_Int(setup_sec, "Tab", Tab);
		ini.Put_Int(setup_sec, "MissionDifficulty", MissionDifficulty);
		if (!LastLiveMission.empty()) {
			ini.Put_String(setup_sec, "Mission", LastLiveMission.c_str());
		}
	}

	// The random map generator's settings, under the names a saved map's file uses.
	char const * const gen_sec = "Generator";
	MapSeedClass const & seed = RandomMapGen.SeedData;
	ini.Put_Int(gen_sec, "Width", seed.Width);
	ini.Put_Int(gen_sec, "Height", seed.Height);
	ini.Put_Int(gen_sec, "NumPlayers", seed.NumPlayers);
	ini.Put_Int(gen_sec, "Seed", seed.Seed);
	ini.Put_Int(gen_sec, "Biome", seed.Biome);
	ini.Put_Int(gen_sec, "Time", seed.Time);
	ini.Put_Int(gen_sec, "RegionSize", seed.Cliffs);
	ini.Put_Int(gen_sec, "Ruggedness", seed.Hills);
	ini.Put_Int(gen_sec, "Accessibility", seed.Accessibility);
	ini.Put_Int(gen_sec, "WaterAmount", seed.WaterAmount);
	ini.Put_Int(gen_sec, "Tiberium", seed.Tiberium);
	ini.Put_Int(gen_sec, "TiberiumLayout", seed.TiberiumLayout);
	ini.Put_Int(gen_sec, "Vegetation", seed.Vegetation);
	ini.Put_Int(gen_sec, "UrbanPresence", seed.Cities);
	ini.Put_Int(gen_sec, "VeinholeMonsters", seed.VeinholeMonsters);
	ini.Put_Int(gen_sec, "TiberiumWildlife", seed.TiberiumWildlife);
	ini.Put_Int(gen_sec, "TechStructures", seed.TechStructures);
	ini.Put_Int(gen_sec, "Symmetry", seed.Symmetry);
	ini.Put_Bool(gen_sec, "UseTechStructures", seed.UseTechStructures);
	ini.Put_Bool(gen_sec, "UseIonStorms", seed.UseIonStorms);
	ini.Put_Bool(gen_sec, "UseBlueTiberium", seed.UseBlueTiberium);
	ini.Put_Bool(gen_sec, "UseTransitions", seed.UseTransitions);
	ini.Put_Bool(gen_sec, "SymmetryChosen", GenSymmetryCustom);

	for (int rule = 0; rule < SKR_COUNT; rule++) {
		ini.Put_Int(rules_sec, RuleKey(rule).c_str(), Rules[rule] ? 1 : 0);
	}

	for (int slot = 0; slot < SLOT_COUNT; slot++) {
		char section[32];
		snprintf(section, sizeof(section), "%s%d", seat_pfx, slot);
		ini.Put_Int(section, "Status", Slots[slot].Status);
		ini.Put_Int(section, "Held", HeldStatus[slot]);
		ini.Put_Int(section, "Side", Slots[slot].Side);
		ini.Put_Int(section, "Color", Slots[slot].Color);
		ini.Put_Int(section, "Start", Slots[slot].Start);
		ini.Put_Int(section, "Team", Slots[slot].Team);
		ini.Put_Int(section, "Style", Slots[slot].Style);
	}
	char seat0[32];
	snprintf(seat0, sizeof(seat0), "%s0", seat_pfx);
	ini.Put_Bool(seat0, "Observe", Observing);

	if (Live) {
		Profiles.Save_Live_Play(ini);
	} else {
		Profiles.Save_Skirmish(ini);
	}
}



/*
**	Hands the setup over to the session, seat by seat, the same way the skirmish dialog does.
*/
bool SkirmishScreenClass::Start_Game(void)
{
	if (GenShownAt != 0) {
		DebugString("Shell: START, %.1f s after the last generated map came on show\n", (GetTickCount() - GenShownAt) / 1000.0);
	}
	if (Live && (!LivePlay::Available(On_Missions_Tab() ? false : Observing) || !Hud_Active())) {
		Status = Hud_Active() ? "THE MAP EDITOR CANNOT RECORD OR REPLAY A BATTLE" : "THE MAP EDITOR NEEDS A HIGHER RESOLUTION";
		StatusError = true;
		return(false);
	}

	if (On_Missions_Tab()) {
		if (MissionIndex < 0 || MissionIndex >= (int)Missions.size()) {
			return(false);
		}
		MissionEntryType const & mission = Missions[MissionIndex];
		if (!CCFileClass(mission.File.c_str()).Is_Available()) {
			Status = "MISSION FILE MISSING";
			StatusError = true;
			return(false);
		}
		{
			CCFileClass file(mission.File.c_str());
			INIClass ini;
			if (!Load_Map_INI_Header(file, ini, false) || !ini.Is_Present("Map")) {
				Status = "MISSION FILE COULD NOT BE READ";
				StatusError = true;
				return(false);
			}
			AddonType const req = (AddonType)ini.Get_Int("Basic", "RequiredAddOn", ADDON_BASE_GAME);
			if (!Addon_Installed(req)) {
				Status = "FIRESTORM IS REQUIRED FOR THIS MISSION";
				StatusError = true;
				return(false);
			}
		}
		if (!SuppressProfileArm) {
			Remember_Profile();
		}
		Scen->Set_Scenario_Name(mission.File.c_str());
		IsRandomMap = false;
		Clear_Vector(&Session.Players);
		Clear_Vector(&Session.Computers);
		AIProfileControl::Disarm_Skirmish_Setup();
		_LivePlayMission = true;
		_LivePlayMissionDifficulty = MissionDifficulty;
		LivePlay::Request();
		ModeMaps::Stop_Worker();
		return(true);
	}
	_LivePlayMission = false;

	// Playing from the generator plays what it is set to, generating it first if need be.
	if (GenMode && (GenStale || MapIndex != Random_Index()) && !Generate("play")) {
		return(false);
	}

	if (MapIndex < 0) {
		return(false);
	}

	// The seats were not fitted to a map the open generator built (Select_Map); the starts are
	// fitted now, and too many open seats are refused below.
	if (GenMode) {
		Fit_Starts_To_Map();
	}

	// The slots were trimmed when the map was picked, so this only guards against a seat count
	// the screen let through, or one left open while the generator was.
	int total = Open_Slots();
	int waypoints = Map_Max();
	if (waypoints < total) {
		char buffer[96];
		snprintf(buffer, sizeof(buffer), "THIS MAP SEATS %d " EN_DASH " CLOSE %d SLOT%s", waypoints, total - waypoints, total - waypoints > 1 ? "S" : "");
		Status = buffer;
		StatusError = true;
		return(false);
	}

	// What the mode asks of the seats and the map.
	GameModeType const & mode = GameModes::At(Session.Options.GameMode);
	bool unassigned = false;
	unsigned teams = 0;
	if (mode.Teams == MODETEAMS_FIXED) {
		for (int slot = 0; slot < SLOT_COUNT; slot++) {
			if (Slots[slot].Status == SLOT_CLOSED || (slot == 0 && Observing)) continue;
			if (Slots[slot].Team <= 0) unassigned = true;
			teams |= 1u << Slots[slot].Team;
		}
		teams &= ~1u;
	}
	std::string const mode_upper = Shell_Upper(mode.Name);
	SkirmishStartRules::TeamCheckInput check = {};
	check.Observing = Observing;
	check.TotalPlayers = total;
	check.MinPlayers = mode.MinPlayers;
	check.MaxPlayers = mode.MaxPlayers;
	check.MapMaxPlayers = mode.MapMaxPlayers;
	check.MapPlayerCount = Map_Count(MapIndex);
	check.MapOfferedByMode = !(MapIndex >= 0 && MapIndex < Session.Scenarios.Count() && !GameModes::Offers_Map(Session.Options.GameMode, Session.Scenarios[MapIndex]));
	check.FixedTeams = mode.Teams == MODETEAMS_FIXED;
	check.AnyUnassignedTeam = unassigned;
	check.TeamMaskExcludingNone = teams;
	check.ModeNameUpper = mode_upper.c_str();
	std::string const refusal = SkirmishStartRules::Validate(check);
	if (!refusal.empty()) {
		Status = refusal;
		StatusError = true;
		return(false);
	}

	Remember_Profile();

	Session.Options.UnitCount = Units;
	BuildLevel = Tech;
	Session.Options.Credits = Credits;
	Session.Options.GameSpeed = Speed;
	Options.GameSpeed = Speed;

	Clear_Vector(&Session.Players);
	Clear_Vector(&Session.Computers);

	NodeNameType * who = new NodeNameType;
	std::snprintf(who->Name, sizeof(who->Name), "%s", Live && !Name.empty() ? Name.c_str() : Session.Handle);
	int const forced = Forced_Side();
	who->Player.House = forced >= 0 ? forced : Slots[0].Side;
	who->Player.Color = Slots[0].Color;
	// An observer's house starts defeated, holds no start and is nobody's ally (scenario.cpp).
	// Sole Survivor ignores fixed start waypoints so all combatants use seeded free-spread.
	who->Player.SpawnChoice = (Observing || mode.SoleSurvivor) ? -1 : Slots[0].Start;
	who->Player.ProcessTime = -1;
	who->Player.IsObserver = Observing;
	Session.Players.Add(who);

	int seat_teams[SLOT_COUNT];
	memset(seat_teams, 0, sizeof(seat_teams));
	seat_teams[0] = Observing ? 0 : Slots[0].Team;
	int seated = 1;
	std::vector<int> computer_commanders;

	bool color_taken[PlayerColors::COUNT];
	memset(color_taken, 0, sizeof(color_taken));
	for (int slot = 0; slot < SLOT_COUNT; slot++) {
		if (slot == 0 && Observing) continue;
		if (Slots[slot].Status != SLOT_CLOSED && PlayerColors::Is_Valid(Slots[slot].Color)) {
			color_taken[Slots[slot].Color] = true;
		}
	}

	for (int slot = 1; slot < SLOT_COUNT; slot++) {
		SlotType const & entry = Slots[slot];
		if (entry.Status == SLOT_CLOSED) {
			continue;
		}

		// The seat keeps the level it shows (and SKIRMISH.INI stores); the house plays its handicap.
		NodeNameType * bot = new NodeNameType;
		bot->Player.Handicap = Computer_Handicap(entry.Status);
		bot->Player.Personality = entry.Style;
		bot->Player.House = forced >= 0 ? forced : entry.Side;

		int color = entry.Color;
		if (!PlayerColors::Is_Valid(color)) {
			color = 0;
			for (int c = 0; c < PlayerColors::COUNT; c++) {
				if (!color_taken[c]) {
					color = c;
					color_taken[c] = true;
					break;
				}
			}
		}
		bot->Player.Color = color;
		bot->Player.SpawnChoice = mode.SoleSurvivor ? -1 : entry.Start;
		seat_teams[seated] = entry.Team;

		// The match start gives the seat its commander's name (AIProfileControl::Match_Start).
		snprintf(bot->Name, sizeof(bot->Name), "%s", Fetch_String(TXT_COMPUTER));
		bot->Player.ProcessTime = -1;
		bot->Player.IsObserver = false;
		Session.Computers.Add(bot);
		computer_commanders.push_back(AIProfile::CMD_CHOICE_AUTO);
		seated++;
	}

	// The observer's house has no units to show its colour on; it takes one the players left.
	if (Observing) {
		for (int c = 0; c < PlayerColors::COUNT; c++) {
			if (!color_taken[c]) {
				who->Player.Color = c;
				break;
			}
		}
	}

	Session.Options.AIPlayers = Session.Computers.Count();
	if (Session.Computers.Count() > 0) {
		Session.Options.AIDifficulty = Computer_Level(Session.Computers[0]->Player.Handicap);
	}

	for (int s = 0; s < seated; s++) {
		unsigned mask = 0;
		if (seat_teams[s] > 0) {
			for (int t = 0; t < seated; t++) {
				if (s != t && seat_teams[s] == seat_teams[t]) {
					mask |= (1u << t);
				}
			}
		}
		if (s == 0) {
			Session.Players[0]->Player.AlliesMask = mask;
		} else {
			Session.Computers[s - 1]->Player.AlliesMask = mask;
		}
	}

	Session.Options.Bases = Rules[SKR_BASES];
	Session.Options.Goodies = Rules[SKR_CRATES];
	Session.Options.FogOfWar = Rules[SKR_FOG];
	Session.Options.Shroud = Rules[SKR_SHROUD];
	Session.Options.Weather = Rules[SKR_WEATHER];
	Session.Options.SupportPowers = Rules[SKR_SUPPORTPOWERS];
	Session.Options.MultipleQueues = Rules[SKR_BUILDQUEUES];
	Session.Options.FriendlyFire = Rules[SKR_FRIENDLYFIRE];
	Session.Options.SharedCredits = Rules[SKR_SHAREDCREDITS];
	Session.Options.AmbientTrains = Rules[SKR_AMBIENTTRAINS];
	Session.Options.UrbanCivilians = Rules[SKR_URBANCIVILIANS];
	Session.Options.BridgeDestruction = Rules[SKR_BRIDGES];
	Session.Options.MCVRedeploy = Rules[SKR_REDEPLOY];
	Session.Options.ShortGame = Rules[SKR_SHORT];
	Session.Options.HarvTruce = Rules[SKR_TRUCE];
	Session.Options.AlliesAllowed = Rules[SKR_ALLIES];
	Session.Options.CrapEngineers = Rules[SKR_ENGINEER];
	GameModes::Apply_Forced(Session.Options);

	// The simulation reads the truce and lifeform flags from the scenario's special flags,
	// which only a match against other machines fills from the session.
	Special.IsHarvesterImmune = Session.Options.HarvTruce;
	Scen->Special.IsHarvesterImmune = Session.Options.HarvTruce;
	bool const is_random_skirmish = (GenMode || MapIndex == Random_Index());
	IsRandomMap = is_random_skirmish;
	bool const lifeforms_on = Lifeforms_Value();
	Scenario_Set_Lifeforms_Override(Lifeforms);
	Special.IsVisceroid = lifeforms_on;
	Scen->Special.IsVisceroid = lifeforms_on;
	if (is_random_skirmish) {
		RandomMapGen.SeedData.TiberiumWildlife = lifeforms_on
			? std::max(RandomMapGen.SeedData.TiberiumWildlife, 30)
			: 0;
	}
	if (!SuppressProfileArm && !Live) {
		AIProfileControl::Arm_Skirmish_Setup(
			Observing ? AIProfile::SIDE_UNKNOWN_IDX : AIProfileControl::Side_Index_From_House_Type(who->Player.House),
			computer_commanders);
	} else {
		AIProfileControl::Disarm_Skirmish_Setup();
	}
	if (Live) LivePlay::Request();
	ModeMaps::Stop_Worker();
	return(true);
}


//---------------------------------------------------------------------------------------
// Random map generator
//---------------------------------------------------------------------------------------

SkirmishScreenClass * GeneratingScreen = nullptr;

// Runs through the generation's own progress hook, so the screen keeps drawing while the map
// is built. It is left installed afterwards, and does nothing once the screen has gone.
bool Generate_Call_Back(void)
{
	if (GeneratingScreen != nullptr) {
		GeneratingScreen->Generation_Frame();
	}
	return(MapGen_Call_Back());
}


/*
**	Changes the game the match is played as. Each game lists its own maps, so the list is read
**	again and everything worked out from the old one is dropped; the map that was picked stays
**	picked if the new list has it, and the first map on show takes its place if not.
*/
void SkirmishScreenClass::Set_Game(bool firestorm)
{
	std::string keep;
	if (MapIndex >= 0 && MapIndex < Session.Scenarios.Count()) {
		keep = Session.Scenarios[MapIndex]->Get_Filename();
	}
	if (!Shell_Set_Expansion(firestorm)) {
		return;
	}
	GameFirestorm = Addon_Enabled(ADDON_FIRESTORM);
	Add_Custom_Maps();

	MapCounts.assign(Session.Scenarios.Count(), -1);
	MapKinds.assign(Session.Scenarios.Count(), -1);
	CountCursor = 0;
	LastCustom = -1;
	LoadedSaved.clear();
	RandomBuilt = false;
	Read_Firestorm_Maps();
	MapIndex = -1;
	PreviewPixels.clear();
	PreviewWidth = PreviewHeight = 0;

	// Tiberian Sun alone lists no Firestorm maps, so a list narrowed to them would be empty.
	if (KindFilter == MAPKIND_FS && !GameFirestorm) {
		KindFilter = MAPKIND_ANY;
	}
	Build_Visible();

	if (Tab == MapTabs::TAB_MAPS) {
		Select_Map(Listed_Pick(keep.c_str()));
		Scroll_To_Selection();
	} else {
		Remember_Listed();
		for (int index : Visible) {
			if (index >= 0 && stricmp(Session.Scenarios[index]->Get_Filename(), keep.c_str()) == 0 && Mode_Takes(index)) {
				Select_Map(index);
				Scroll_To_Selection();
				break;
			}
		}
	}

	// A generated map went with the old list, and what the generator may use differs between the games.
	GenStale = true;
	GenFailed = false;
	GenChanged = false;
	GenShownKey.clear();
	if (GenMode) {
		Gen_Apply_Rules();
	}
}


int SkirmishScreenClass::Random_Index(void) const
{
	for (int index = 0; index < Session.Scenarios.Count(); index++) {
		if (stricmp(Session.Scenarios[index]->Get_Filename(), RANDOM_MAP_FILE_NAME) == 0) {
			return(index);
		}
	}
	return(-1);
}


void SkirmishScreenClass::Enter_Generator(void)
{
	if (!Mode_Has_Random()) {
		Status = Random_Refusal();
		StatusError = true;
		return;
	}
	GenMode = true;
	SeedEditing = false;
	Status.clear();
	StatusError = false;
	MapSeedClass & seed = RandomMapGen.SeedData;
	if (seed.Seed < 0) {
		seed.Seed = (int)((GetTickCount() * 2654435761u) >> 16) & 0xFFFF;
	}
	seed.Fixup_Settings();

	// A map made earlier this session is shown again; one left on disk from before is not
	// trusted to match the settings, so it is generated afresh.
	int index = Random_Index();
	if (index >= 0 && !GenStale) {
		Select_Map(index);
	} else if (GenStale && Live_Preview_Allowed()) {
		// Nothing built yet for these settings: show a preview straight away.
		GenPending = true;
		GenChangeTick = GetTickCount() - 250;
	}
}


/*
**	Closes the generator. The map it last built stays picked, and the seats are fitted to it now,
**	since the generator's own builds leave them alone. The generator's messages close with it.
**	A map the mode refuses is not kept, and the page says why.
*/
void SkirmishScreenClass::Leave_Generator(void)
{
	GenMode = false;
	SeedEditing = false;
	Status.clear();
	StatusError = false;
	if (MapIndex >= 0 && !Mode_Takes(MapIndex)) {
		Status = Mode_Refusal(Mode_Has_Random(), Map_Count(MapIndex));
		StatusError = true;
		Clear_Map();
		Remember_Listed();
	}
	if (MapIndex >= 0) {
		Fit_Starts_To_Map();
		Enforce_Slot_Limit();
	}
	Build_Visible();
	Scroll_To_Selection();
}


/*
**	Does the slider do anything with the settings as they are? Tech structures need their option,
**	and veinholes are placed only on temperate ground (Generate_Random_Map), which Tundra and Taiga
**	are not. A slider that does nothing keeps its value and shows OFF.
*/
bool SkirmishScreenClass::Gen_Slider_Enabled(int slider) const
{
	MapSeedClass const & seed = RandomMapGen.SeedData;
	GenSliderType const & entry = GenSliders[slider];
	if (entry.TechOnly && !seed.UseTechStructures) {
		return(false);
	}
	if (entry.Field == &MapSeedClass::VeinholeMonsters && (seed.Biome == BIOME_TUNDRA || seed.Biome == BIOME_TAIGA)) {
		return(false);
	}
	return(true);
}


// Puts the seed typed into the seed field in force; nothing typed leaves the seed as it was.
void SkirmishScreenClass::Apply_Typed_Seed(void)
{
	SeedEditing = false;
	if (SeedText.empty()) {
		return;
	}
	int const value = std::clamp(atoi(SeedText.c_str()), 0, 65535);
	SeedText.clear();
	if (value != RandomMapGen.SeedData.Seed) {
		RandomMapGen.SeedData.Seed = value;
		Gen_Apply_Rules();
	}
}


void SkirmishScreenClass::Gen_Apply_Rules(void)
{
	MapSeedClass & seed = RandomMapGen.SeedData;
	seed.UseBlueTiberium = (double)seed.Tiberium > 0.75;
	seed.Fixup_Settings();
	GenStale = true;
	GenFailed = false;
	GenChanged = true;
	LoadedSaved.clear();
	// A message about the map before the change no longer applies.
	Status.clear();
	StatusError = false;

	// The preview follows the settings once they stop changing.
	GenPending = true;
	GenChangeTick = GetTickCount();
}


/*
**	Is building the map again on every change quick enough? A size that has been built before
**	answers from the longest time it took; one not tried yet is judged by its cell count against
**	the sizes that were (rmgspeed.h). Maps served from the cache are not counted.
*/
bool SkirmishScreenClass::Live_Preview_Allowed(void) const
{
	MapSeedClass const & seed = RandomMapGen.SeedData;
	return(GenSpeed.Allowed(seed.Width, seed.Height, seed.NumPlayers));
}


/*
**	What the generated map on show must match to need no new build: the map's digest with the
**	preview cache version, the ruleset and the game (Tiberian Sun or Firestorm) it was built for.
*/
std::string SkirmishScreenClass::Gen_Settings_Key(void) const
{
	PlayedSettingsClass const played;
	char * digest = CalcRandomMapDigest(true);
	char key[64];
	snprintf(key, sizeof(key), "%s/%d/%d", digest, Session.Options.Ruleset, Addon_Enabled(ADDON_FIRESTORM) ? 1 : 0);
	delete [] digest;
	return(key);
}


/*
**	The saved map that the generator's current settings would make, if one was kept.
*/
int SkirmishScreenClass::Saved_Index_For_Current(void) const
{
	std::string file = Saved_File_Name();
	for (int saved = 0; saved < (int)SavedMaps.size(); saved++) {
		if (stricmp(SavedMaps[saved].File.c_str(), file.c_str()) == 0) return(saved);
	}
	if (!LoadedSaved.empty()) {
		for (int saved = 0; saved < (int)SavedMaps.size(); saved++) {
			if (stricmp(SavedMaps[saved].File.c_str(), LoadedSaved.c_str()) == 0) return(saved);
		}
	}
	return(-1);
}


/*
**	Asks whether a saved generated map should really be deleted.
*/
void SkirmishScreenClass::Request_Delete(int saved)
{
	if (saved < 0 || saved >= (int)SavedMaps.size() || Generating) return;
	Deleting = true;
	DeleteFileName = SavedMaps[saved].File;
	DeleteName = SavedMaps[saved].Name;
}


/*
**	Removes the saved map's settings file and takes it out of the list. Maps already built
**	from it, and the generator's own working map, are left alone.
*/
void SkirmishScreenClass::Confirm_Delete(void)
{
	Deleting = false;
	if (DeleteFileName.empty()) return;

	if (DeleteFile(Saved_Game_Name(DeleteFileName.c_str()).c_str())) {
		if (stricmp(LoadedSaved.c_str(), DeleteFileName.c_str()) == 0) LoadedSaved.clear();
		Refresh_Saved();
		Build_Visible();
		Status = "DELETED " + DeleteName;
		StatusError = false;
	} else {
		Status = "COULD NOT DELETE MAP";
		StatusError = true;
	}
	DeleteFileName.clear();
	DeleteName.clear();
	Dirty = true;
}


void SkirmishScreenClass::Gen_Cycle(int which, int direction)
{
	MapSeedClass & seed = RandomMapGen.SeedData;
	switch (which) {
		case 0:
			do {
				seed.Biome = (seed.Biome + (direction < 0 ? BIOME_COUNT - 1 : 1)) % BIOME_COUNT;
			} while (!Biome_Is_Offered(seed.Biome));
			break;
		case 1:
			seed.Time = (seed.Time + direction + TIME_OF_DAY_COUNT) % TIME_OF_DAY_COUNT;
			break;
		case 2:
			seed.Width = (seed.Width + direction + MAPSIZE_OFFERED) % MAPSIZE_OFFERED;
			break;
		case 3:
			seed.Height = (seed.Height + direction + MAPSIZE_OFFERED) % MAPSIZE_OFFERED;
			break;
		case 4:
			seed.Symmetry = (seed.Symmetry + direction + SYMMETRY_COUNT) % SYMMETRY_COUNT;
			GenSymmetryCustom = true;
			break;
	}
	Gen_Apply_Rules();
}


void SkirmishScreenClass::Gen_Step(int slider, int steps)
{
	GenSliderType const & entry = GenSliders[slider];
	if (!Gen_Slider_Enabled(slider)) {
		return;
	}
	int const smax = Gen_Slider_Max(slider);
	int step = (smax - entry.Min) > 20 ? 5 : 1;
	int & value = RandomMapGen.SeedData.*entry.Field;
	int const stepped = std::clamp(value + steps * step, entry.Min, smax);
	if (stepped == value) {
		return;
	}
	value = stepped;
	if (entry.Field == &MapSeedClass::NumPlayers && !GenSymmetryCustom) {
		RandomMapGen.SeedData.Symmetry = MapSeedClass::Default_Symmetry_For_Players(RandomMapGen.SeedData.NumPlayers);
	}
	Gen_Apply_Rules();
}


// The progress ring is redrawn at most about ten times a second: each redraw is the whole screen.
// The finished ring is always drawn, so a build is seen to reach 100 %.
void SkirmishScreenClass::Generation_Frame(void)
{
	DWORD now = GetTickCount();
	if (now - GenLastFrame < 100 && RMGProgressPercent < RMGSpeed::RING_DONE) {
		return;
	}
	GenLastFrame = now;
	Dirty = true;
	Redraw();
}


/*
**	Builds the map the generator is set to and enters it in the map list, as the generator
**	dialog and the map picker did between them.
*/
// Returns false when no start layout was found; the map is then not saved and stays not built.
// 'why' names what started the build for the log: live, button, play, load or new.
bool SkirmishScreenClass::Generate(char const * why)
{
	MapSeedClass & seed = RandomMapGen.SeedData;
	if (seed.Seed < 0) {
		seed.Seed = (int)((GetTickCount() * 2654435761u) >> 16) & 0xFFFF;
	}
	seed.Fixup_Settings();
	// START plays the map with the player's own choice of lifeforms. Built with it here already, the terrain chosen
	// now is taken again at START instead of being looked for a second time (MapSeedClass::Save_File, Retry).
	if (LoadedSaved.empty() && Lifeforms >= 0) {
		seed.TiberiumWildlife = Lifeforms > 0 ? std::max(seed.TiberiumWildlife, 30) : 0;
	}
	// A loaded map keeps its chosen name. A fresh or edited map describes the terrain on show.
	if (LoadedSaved.empty()) {
		snprintf(seed.MapDescription, sizeof(seed.MapDescription), "%s " DOT " %s",
			Fetch_String(BiomeText[seed.Biome]), Fetch_String(TimeText[seed.Time]));
	}
	PlayedSettingsClass const played;

	GenPending = false;
	DWORD began = GetTickCount();
	Generating = true;
	GeneratingScreen = this;
	RMGQuietProgress = true;
	RMG_Begin_Progress();
	Dirty = true;
	Redraw();
	// The ring was just drawn: the generator's first progress call need not draw it again.
	GenLastFrame = began;

	bool const built = Do_Random_Map(NULL, Generate_Call_Back);

	RMGQuietProgress = false;
	GeneratingScreen = nullptr;
	Generating = false;

	// Nothing reads the window's messages during a build, so clicks and keys made meanwhile are
	// still queued; handled now, they would land wherever the cursor has moved to. They are dropped.
	MSG pending;
	while (PeekMessage(&pending, NULL, WM_KEYFIRST, WM_KEYLAST, PM_REMOVE)) {}
	while (PeekMessage(&pending, NULL, WM_LBUTTONDOWN, WM_MOUSELAST, PM_REMOVE)) {}
	Keyboard->Clear();

	int const took = (int)std::max<DWORD>(1, GetTickCount() - began);
	GenSpeed.Record(seed.Width, seed.Height, took, RMGCacheHit);
	DebugString("RMG: Generate (%s): %s, %d ms\n", why != nullptr ? why : "?",
		RMGCacheHit ? "cache hit" : (built ? "cache miss, built" : "cache miss, failed"), took);
	return(Finish_Generation(built, RandomMapGen.StartsPlaced));
}


// Only a successful build can replace the working map and its preview.
bool SkirmishScreenClass::Finish_Generation(bool built, int placed)
{
	MapSeedClass & seed = RandomMapGen.SeedData;
	if (!built) {
		GenStale = true;
		GenFailed = true;
		GenShownKey.clear();
		char failed[96];
		snprintf(failed, sizeof(failed), "ONLY %d OF %d STARTS FIT " EN_DASH " TRY ANOTHER SEED", placed, seed.Start_Count());
		Status = failed;
		StatusError = true;
		Dirty = true;
		return(false);
	}

	IsRandomMap = true;
	DWORD const saving = GetTickCount();
	seed.Save(RANDOM_MAP_FILE_NAME);
	DWORD const listing = GetTickCount();

	char * digest = CalcRandomMapDigest();
	int index = Random_Index();
	if (index < 0) {
		Session.Scenarios.Add(new MultiMission(RANDOM_MAP_FILE_NAME, seed.MapDescription, digest));
		index = Session.Scenarios.Count() - 1;
		MapCounts.push_back(-1);
	} else {
		Session.Scenarios[index]->Set_Description(seed.MapDescription);
		Session.Scenarios[index]->Set_Digest(digest);
		MapCounts[index] = -1;
	}
	delete [] digest;

	RandomBuilt = true;
	GenStale = false;
	GenFailed = false;
	GenChanged = false;
	GenShownKey = Gen_Settings_Key();
	GenShownSeed = seed.Seed;
	GenPlaced = RandomMapGen.Placed;
	Select_Map(index);
	Dirty = true;
	GenShownAt = GetTickCount();
	DebugString("RMG: settings saved in %u ms, map chosen in %u ms, waiting for the player\n", (unsigned)(listing - saving), (unsigned)(GenShownAt - listing));
	return(true);
}


// The saved map on show as the list numbers it (-2 for the first), or -1 when the map on show is not one of them.
int SkirmishScreenClass::Chosen_Saved(void) const
{
	if (GenStale || LoadedSaved.empty() || MapIndex < 0 || MapIndex != Random_Index()) return(-1);
	for (int saved = 0; saved < (int)SavedMaps.size(); saved++) {
		if (SavedMaps[saved].File == LoadedSaved) return(-2 - saved);
	}
	return(-1);
}


/*
**	Lists the generated maps that were saved, by file name. The generator's own working file is
**	never one of them.
*/
int SkirmishScreenClass::Saved_Files(std::vector<std::string> & names) const
{
	names.clear();
	WIN32_FIND_DATAA found;
	HANDLE find = FindFirstFileA(Saved_Game_Name("GEN*.SED").c_str(), &found);
	if (find != INVALID_HANDLE_VALUE) {
		do {
			if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
				names.push_back(found.cFileName);
			}
		} while (FindNextFileA(find, &found));
		FindClose(find);
	}
	std::sort(names.begin(), names.end());
	return((int)names.size());
}


/*
**	Keeps the map the generator last built. Only its settings are written: the terrain follows
**	from them exactly, and the same small file is what the other players are sent to build it.
**	The saved map can be brought back for a skirmish here or hosted for a network game.
*/
void SkirmishScreenClass::Save_Generated(char const * name)
{
	MapSeedClass & seed = RandomMapGen.SeedData;
	if (GenStale || Generating) {
		Status = "GENERATE A MAP FIRST";
		StatusError = true;
		return;
	}

	PlayedSettingsClass const played;
	std::string file = Saved_File_Name();

	// Another map saved under this name keeps it: this one is numbered, so the list tells them apart.
	std::vector<std::string> others;
	for (SavedMapType const & saved : SavedMaps) {
		if (stricmp(saved.File.c_str(), file.c_str()) != 0) others.push_back(saved.Name);
	}
	std::string const unique = RMGSaveName::Unique(name, others);
	name = unique.c_str();

	if (seed.Save_File(file.c_str(), name)) {
		strncpy(seed.MapDescription, name, sizeof(seed.MapDescription) - 1);
		seed.MapDescription[sizeof(seed.MapDescription) - 1] = '\0';
		int index = Random_Index();
		if (index >= 0) Session.Scenarios[index]->Set_Description(seed.MapDescription);
		LoadedSaved = file;
		Refresh_Saved();
		Build_Visible();
		Status = std::string("SAVED ") + name;
		StatusError = false;
	} else {
		Status = "COULD NOT SAVE MAP";
		StatusError = true;
	}
}


/*
**	The file a generated map is kept in. The name comes from the settings, so saving the same
**	map again (under a new name, say) writes the same file.
*/
std::string SkirmishScreenClass::Saved_File_Name(void) const
{
	PlayedSettingsClass const played;
	MapSeedClass const & seed = RandomMapGen.SeedData;
	unsigned int hash = 2166136261u;
	int const fields[] = {seed.Width, seed.Height, seed.NumPlayers, seed.Seed, seed.Biome, seed.Time, seed.Cliffs,
		seed.Hills, seed.Accessibility, seed.WaterAmount, seed.Tiberium, seed.TiberiumLayout, seed.Vegetation,
		seed.Cities, seed.VeinholeMonsters, seed.TiberiumWildlife, seed.UseIonStorms ? 1 : 0,
		seed.UseBlueTiberium ? 1 : 0, seed.UseTransitions ? 1 : 0};
	for (int value : fields) {
		hash = (hash ^ (unsigned int)value) * 16777619u;
	}
	// Tech structures are mixed in only when they differ from the old always-on behaviour, so
	// maps saved before the option existed keep their file names.
	if (!seed.UseTechStructures || seed.TechStructures != 4) {
		hash = (hash ^ (unsigned int)(seed.UseTechStructures ? seed.TechStructures : 0)) * 16777619u;
	}
	if (seed.Symmetry != SYMMETRY_NONE) {
		hash = (hash ^ (unsigned int)(0x53594D00u + (unsigned)seed.Symmetry)) * 16777619u;
	}
	char file[32];
	snprintf(file, sizeof(file), "GEN%05d_%08X.SED", seed.Seed, hash);
	return(file);
}


/*
**	What a map about to be saved is called unless the player types something else: its own
**	name when it was saved before, otherwise its land and size.
*/
std::string SkirmishScreenClass::Default_Save_Name(void) const
{
	std::string file = Saved_File_Name();
	for (SavedMapType const & saved : SavedMaps) {
		if (stricmp(saved.File.c_str(), file.c_str()) == 0) return(saved.Name);
	}
	// Maps that differ only in what the name leaves out are numbered by Unique.
	MapSeedClass const & seed = RandomMapGen.SeedData;
	char name[96];
	snprintf(name, sizeof(name), "%s %s x %s %dP %d",
		Fetch_String(BiomeText[std::clamp(seed.Biome, 0, BIOME_COUNT - 1)]),
		Fetch_String(SizeText[std::clamp(seed.Width, 0, MAPSIZE_COUNT - 1)]),
		Fetch_String(SizeText[std::clamp(seed.Height, 0, MAPSIZE_COUNT - 1)]), seed.NumPlayers, seed.Seed);
	std::vector<std::string> others;
	for (SavedMapType const & saved : SavedMaps) {
		others.push_back(saved.Name);
	}
	return(RMGSaveName::Unique(name, others));
}


/*
**	Reads the names and seat counts of the saved generated maps for the list.
*/
void SkirmishScreenClass::Refresh_Saved(void)
{
	SavedMaps.clear();
	std::vector<std::string> files;
	Saved_Files(files);
	for (std::string const & file : files) {
		std::string const owned_name = Saved_Game_Name(file.c_str());
		RawFileClass raw(owned_name.c_str());
		INIClass ini;
		SavedMapType entry = {file, file, 2};
		if (ini.Load(raw)) {
			char text[128] = "";
			ini.Get_String("RandomMap", "Description", file.c_str(), text, sizeof(text));
			entry.Name = text;
			// Maps saved before they could be named carry a "Saved:" prefix.
			if (entry.Name.compare(0, 7, "Saved: ") == 0) entry.Name = entry.Name.substr(7);
			entry.Players = ini.Get_Int("RandomMap", "NumPlayers", 2);
		}
		SavedMaps.push_back(entry);
	}
	std::sort(SavedMaps.begin(), SavedMaps.end(), [](SavedMapType const & a, SavedMapType const & b) {
		return(_stricmp(a.Name.c_str(), b.Name.c_str()) < 0);
	});
}


/*
**	Builds a saved generated map again from its settings and selects it.
*/
void SkirmishScreenClass::Load_Saved_File(int saved)
{
	if (saved < 0 || saved >= (int)SavedMaps.size() || Generating) return;
	MapSeedClass & seed = RandomMapGen.SeedData;
	if (!seed.Load_File(SavedMaps[saved].File.c_str())) {
		Status = "COULD NOT READ SAVED MAP";
		StatusError = true;
		return;
	}
	seed.Fixup_Settings();
	std::string name = seed.MapDescription;
	LoadedSaved = SavedMaps[saved].File;
	if (!Generate("load")) {
		LoadedSaved.clear();
		Build_Visible();
		return;
	}
	strncpy(seed.MapDescription, name.c_str(), sizeof(seed.MapDescription) - 1);
	int index = Random_Index();
	if (index >= 0) Session.Scenarios[index]->Set_Description(seed.MapDescription);
	Build_Visible();
	Scroll_To_Selection();
	Status.clear();
	StatusError = false;
}


/*
**	Where a map in the list comes from. The tag on a row and the filter above the list both
**	go by this one answer. A map the game's own packets list as Firestorm's is Firestorm's; a
**	file of the player's own beside the game is custom; failing both, the archive that holds
**	the map says whether it shipped with Tiberian Sun or Firestorm.
*/
int SkirmishScreenClass::Map_Kind(int index)
{
	if (index < 0 || index >= (int)MapKinds.size()) return(MAPKIND_TS);
	if (MapKinds[index] >= 0) return(MapKinds[index]);

	char name[_MAX_PATH];
	strncpy(name, Session.Scenarios[index]->Get_Filename(), sizeof(name) - 1);
	name[sizeof(name) - 1] = '\0';

	int kind = MAPKIND_TS;
	_strupr(name);
	if (stricmp(name, RANDOM_MAP_FILE_NAME) == 0) {
		kind = MAPKIND_GENERATED;
	} else if (std::find(FirestormMaps.begin(), FirestormMaps.end(), name) != FirestormMaps.end()) {
		kind = MAPKIND_FS;
	} else if (std::find(TiberianSunMaps.begin(), TiberianSunMaps.end(), name) != TiberianSunMaps.end()) {
		kind = MAPKIND_TS;
	} else if (CDFileClass(name).Is_Available() || !Session.Scenarios[index]->Get_Official()) {
		kind = MAPKIND_CUSTOM;
	} else {
		MixFileClass * mix = nullptr;
		if (MixFileClass::Offset(name, nullptr, &mix) && mix != nullptr && mix->Filename != nullptr) {
			char upper[_MAX_PATH];
			strncpy(upper, mix->Filename, sizeof(upper) - 1);
			upper[sizeof(upper) - 1] = '\0';
			_strupr(upper);
			if (strstr(upper, "EXPAND") != nullptr || strstr(upper, "E01") != nullptr || strstr(upper, "FIRE") != nullptr || strstr(upper, "MAPS03") != nullptr) {
				kind = MAPKIND_FS;
			}
		}
	}
	MapKinds[index] = kind;
	return(kind);
}


void SkirmishScreenClass::Render_Kind_Tag(ShellCanvasClass & canvas, float right, float y, int kind, ShellFocusInkType const * mark)
{
	if (kind <= MAPKIND_ANY || kind >= MAPKIND_COUNT) return;
	char const * tag = MapKindTag[kind];
	unsigned ink = kind == MAPKIND_GENERATED ? SHELL_GREEN : (kind == MAPKIND_CUSTOM ? SHELL_BLUE : SHELL_SOFT);
	// On the focus mark of a selected row: its inks (Shell_Focus).
	// On the holotable's mark (decision 32) the tag is a small value: in the accent, its frame too.
	bool const accent = mark != nullptr && mark->BarW > 0.0f;
	if (mark != nullptr) ink = accent ? mark->Accent : mark->Ink;
	float tw = canvas.Measure(tag, SHELL_FONT_MONO, 18.0f, 0.1f) + 20.0f;
	canvas.Text(right - tw / 2.0f, y + 6.0f, tag, SHELL_FONT_MONO, 18.0f, ink, SHELL_ALIGN_CENTER, 0.1f);
}


/*
**	The window that asks what to call a generated map before it is saved.
*/
void SkirmishScreenClass::Render_Name_Prompt(ShellCanvasClass & canvas)
{
	Darken_Page(canvas, 140);
	Hit(0.0f, 0.0f, (float)SHELL_DESIGN_WIDTH, (float)SHELL_DESIGN_HEIGHT, SK_GEN_BLOCK, 0);
	float bw = 1400.0f;
	float bh = 520.0f;
	float bx = (SHELL_DESIGN_WIDTH - bw) / 2.0f;
	float by = (SHELL_DESIGN_HEIGHT - bh) / 2.0f;
	Modal_Backing(canvas, bx, by, bw, bh);
	Panel(canvas, bx, by, bw, bh);
	Panel_Head(canvas, bx, by, bw, "SAV", "SAVE GENERATED MAP", SHELL_GREEN);
	canvas.Text(bx + 60.0f, by + 130.0f, "MAP NAME", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	float fy = by + 166.0f;
	Shell_Entry_Ground(canvas, bx + 60.0f, fy, bw - 120.0f, 84.0f, true, false);
	float tw = Fit_Field(canvas, bx + 84.0f, fy + 20.0f, bw - 180.0f, SaveName.c_str(), SHELL_FONT_BODY, 34.0f, SHELL_WHITE);
	if ((GetTickCount() / 500) % 2 == 0) {
		canvas.Fill(bx + 88.0f + tw, fy + 18.0f, 3.0f, 48.0f, SHELL_WHITE);
	}
	canvas.Text(bx + 60.0f, fy + 104.0f, "SAVING THE SAME MAP AGAIN RENAMES IT", SHELL_FONT_MONO, 18.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.14f);
	Button(canvas, bx + 60.0f, by + bh - 130.0f, 440.0f, 90.0f, "CANCEL", SK_NAME_CANCEL, 0, false);
	Button(canvas, bx + bw - 500.0f, by + bh - 130.0f, 440.0f, 90.0f, "SAVE", SK_NAME_SAVE, 0, true, !SaveName.empty());
}


/*
**	The window that asks before a saved generated map is deleted.
*/
void SkirmishScreenClass::Render_Delete_Prompt(ShellCanvasClass & canvas)
{
	Darken_Page(canvas, 170);
	Hit(0.0f, 0.0f, (float)SHELL_DESIGN_WIDTH, (float)SHELL_DESIGN_HEIGHT, SK_GEN_BLOCK, 0);
	float bw = 1400.0f;
	float bh = 460.0f;
	float bx = (SHELL_DESIGN_WIDTH - bw) / 2.0f;
	float by = (SHELL_DESIGN_HEIGHT - bh) / 2.0f;
	Modal_Backing(canvas, bx, by, bw, bh);
	Panel(canvas, bx, by, bw, bh);
	Panel_Head(canvas, bx, by, bw, "DEL", "DELETE SAVED MAP", SHELL_RED);
	Fit_Line(canvas, bx + 60.0f, by + 130.0f, bw - 120.0f, DeleteName.c_str(), SHELL_FONT_BODY, 34.0f, SHELL_WHITE);
	canvas.Text(bx + 60.0f, by + 190.0f, "ONLY THE SAVED SETTINGS ARE REMOVED " DOT " THIS CANNOT BE UNDONE", SHELL_FONT_MONO, 18.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.14f);
	Button(canvas, bx + 60.0f, by + bh - 130.0f, 440.0f, 90.0f, "CANCEL", SK_DEL_CANCEL, 0, false);
	Button(canvas, bx + bw - 500.0f, by + bh - 130.0f, 440.0f, 90.0f, "DELETE", SK_DEL_CONFIRM, 0, true);
}


void SkirmishScreenClass::Render_Generator(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "GEN", "MAP GENERATOR", SHELL_GREEN);

	MapSeedClass const & seed = RandomMapGen.SeedData;
	bool firestorm = Addon_Enabled(ADDON_FIRESTORM);
	float colw = (w - 64.0f - 24.0f) / 2.0f;

	struct {
		char const * Label;
		int Text;
		char const * Tip;
	} const cycles[4] = {
		{"ENVIRONMENT", BiomeText[std::clamp(seed.Biome, 0, BIOME_COUNT - 1)], "Sets the landscape, vegetation and weather available on the map."},
		{"TIME OF DAY", TimeText[std::clamp(seed.Time, 0, TIME_OF_DAY_COUNT - 1)], "Sets the lighting at the start of the match."},
		{"WIDTH", SizeText[std::clamp(seed.Width, 0, MAPSIZE_COUNT - 1)], "Sets the width of the battlefield."},
		{"HEIGHT", SizeText[std::clamp(seed.Height, 0, MAPSIZE_COUNT - 1)], "Sets the height of the battlefield."},
	};
	for (int index = 0; index < 4; index++) {
		float cx = x + 32.0f + (index % 2) * (colw + 24.0f);
		float cy = top + 30.0f + (index / 2) * 130.0f;
		Tip(cx, cy, colw, 84.0f, cycles[index].Tip);
		canvas.Text(cx, cy, cycles[index].Label, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		Cycler(canvas, cx, cy + 26.0f, colw, 58.0f, Fetch_String(cycles[index].Text), SK_GEN_CYCLE, index);
	}

	float sy = top + 30.0f + 2 * 130.0f;
	float seedw = std::floor((colw - 16.0f) * 0.56f);
	float rerollw = colw - 16.0f - seedw;
	canvas.Text(x + 32.0f, sy, "SEED", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	char seedtext[16];
	snprintf(seedtext, sizeof(seedtext), "%d", seed.Seed);
	SeedArrowX = x + 32.0f + seedw - SHELL_CYCLER_ARROW;
	if (SeedEditing) {
		// The seed being typed, in a field like the map name's.
		Shell_Entry_Ground(canvas, x + 32.0f, sy + 26.0f, seedw, 58.0f, true, false);
		float tw = canvas.Text(x + 32.0f + SHELL_CYCLER_ARROW, sy + 26.0f + 11.0f, SeedText.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_WHITE);
		canvas.Fill(x + 32.0f + SHELL_CYCLER_ARROW + tw + 4.0f, sy + 26.0f + 10.0f, 3.0f, 38.0f, SHELL_WHITE);
		Hit(x + 32.0f, sy + 26.0f, seedw, 58.0f, SK_GEN_SEED, 0);
	} else {
		Cycler(canvas, x + 32.0f, sy + 26.0f, seedw, 58.0f, seedtext, SK_GEN_SEED, 0);
		Tip(x + 32.0f, sy, seedw, 84.0f, "Use the same seed and settings to recreate a map. Click to enter a number from 0 to 65535.");
	}
	Button(canvas, x + 32.0f + seedw + 16.0f, sy + 26.0f, rerollw, 58.0f, "REROLL", SK_GEN_REROLL, 0, false);

	Tip(x + 32.0f + seedw + 16.0f, sy + 26.0f, rerollw, 58.0f, "Pick a new seed and keep the other settings.");

	float symx = x + 32.0f + colw + 24.0f;
	auto const symmetry = RMGSymmetry::Clamp_Mode(seed.Symmetry);
	bool const lone = RMGSymmetry::Unmirrored_Starts(symmetry, seed.Start_Count()) > 0;
	bool const paired = RMGSymmetry::Paired_Starts(symmetry, seed.Start_Count()) > 0;
	canvas.Text(symx, sy, "SYMMETRY", SHELL_FONT_MONO, 20.0f, lone || paired ? SHELL_AMBER : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	Tip(symx, sy, colw, 84.0f, lone ? "With this player count one starting position has no mirror."
		: (paired ? "With this player count two starts mirror only each other."
			: "Repeat the layout across two or four parts of the map for more even starting positions."));
	Cycler(canvas, symx, sy + 26.0f, colw, 58.0f, SymmetryName[std::clamp(seed.Symmetry, 0, SYMMETRY_COUNT - 1)], SK_GEN_CYCLE, 4);

	float ry = sy + 26.0f + 58.0f + 60.0f;
	int shown = 0;
	for (int index = 0; index < (int)(sizeof(GenSliders) / sizeof(GenSliders[0])); index++) {
		GenSliderType const & entry = GenSliders[index];
		if (entry.Firestorm && !firestorm) continue;
		int value = seed.*entry.Field;
		int const smax = Gen_Slider_Max(index);
		if (value > smax) value = smax;
		float sx = x + 32.0f + (shown % 2) * (colw + 24.0f);
		float rowy = ry + (shown / 2) * 96.0f;
		bool enabled = Gen_Slider_Enabled(index);
		Tip(sx, rowy, colw, 56.0f, entry.Tip);
		canvas.Text(sx, rowy + 8.0f, entry.Label, SHELL_FONT_BODY, 26.0f, enabled ? SHELL_WHITE : SHELL_RULE2);
		float fraction = (value - entry.Min) / (float)std::max(1, smax - entry.Min);
		Slider(canvas, sx + 220.0f, rowy + 26.0f, colw - 220.0f - 84.0f, fraction, SK_GEN_SLIDER, index, enabled);
		// A count that came out another way than asked shows both, while the map on show is the one of these settings.
		int placed = -1;
		if (enabled && !GenStale && MapIndex >= 0 && MapIndex == Random_Index()) {
			if (entry.Field == &MapSeedClass::TechStructures) placed = GenPlaced.Tech;
			if (entry.Field == &MapSeedClass::VeinholeMonsters) placed = GenPlaced.Veinholes;
		}
		std::string const text = enabled ? RMGPlaced::Shown(value, placed) : "OFF";
		canvas.Text(sx + colw, rowy + 10.0f, text.c_str(), SHELL_FONT_MONO, 24.0f, enabled ? SHELL_WHITE : SHELL_RULE2, SHELL_ALIGN_RIGHT);
		if (placed >= 0 && placed != value) {
			char tip[96];
			snprintf(tip, sizeof(tip), "Asked for %d, and this map has %d", value, placed);
			Tip(sx + colw - 84.0f, rowy, 84.0f, 52.0f, tip);
		}
		shown++;
	}
	ry += ((shown + 1) / 2) * 96.0f + 48.0f;

	// The tech structures option is always offered; the other three are Firestorm only.
	struct {
		int Name;
		bool On;
		bool Enabled;
	} checks[4];
	int check_count = 0;
	checks[check_count++] = {3, seed.UseTechStructures, true};
	if (firestorm) {
		bool const ion_box = (seed.Biome == BIOME_MUTATED || seed.Biome == BIOME_PACIFICNW) && Session.Options.IonStorms < 0;
		checks[check_count++] = {0, seed.TiberiumWildlife > 0, true};
		checks[check_count++] = {1, ion_box ? seed.UseIonStorms : RMG_Ion_Storms_Applied(seed), ion_box};
		checks[check_count++] = {2, seed.UseTransitions, true};
	}
	char const * const check_tips[] = {
		"Place Tiberium creatures on the map.",
		ShellRuleTips::ION,
		"Let the lighting change as day turns to night.",
		"Place neutral tech structures that players can capture."
	};
	float checkw = (w - 64.0f) / (float)check_count;
	for (int index = 0; index < check_count; index++) {
		float const checkx = x + 32.0f + index * checkw;
		Checkbox(canvas, checkx, ry, checkw - 16.0f, GenCheckName[checks[index].Name], checks[index].On, SK_GEN_CHECK, checks[index].Name, checks[index].Enabled);
		char const * const tip = checks[index].Enabled ? check_tips[checks[index].Name]
			: (Session.Options.IonStorms < 0 ? "The map environment controls ion storms here." : "The match rule overrides this setting.");
		Tip(checkx, ry - 10.0f, checkw - 16.0f, 64.0f, tip);
	}

	float bh = 84.0f;
	float by = y + h - 24.0f - bh;
	float gap = 16.0f;
	float bw = (w - 64.0f - gap * 4.0f) / 5.0f;

	// The generator's status line: what a build is doing, else the last message (saved, deleted,
	// loaded, or what went wrong), else whether the preview follows the settings by itself.
	bool const live = Live_Preview_Allowed();
	{
		char const * readout = nullptr;
		unsigned ink = SHELL_MUTED;
		if (Generating) {
			readout = Gen_Progress_Text();
			ink = SHELL_GREEN;
		} else if (!Status.empty()) {
			readout = Status.c_str();
			ink = StatusError ? SHELL_RED : SHELL_MUTED;
		} else {
			readout = live ? (GenPending ? "PREVIEW UPDATES WHEN YOU PAUSE" : "LIVE PREVIEW ON")
				: "LARGE MAP " DOT " PRESS GENERATE TO UPDATE THE PREVIEW";
			ink = live ? SHELL_GREEN : SHELL_MUTED;
		}
		std::string const fitted = Fit(canvas, readout, SHELL_FONT_MONO, 20.0f, w - 64.0f, 0.14f);
		canvas.Text(x + 32.0f, by - 44.0f, fitted.c_str(), SHELL_FONT_MONO, 20.0f, ink, SHELL_ALIGN_LEFT, 0.14f);
	}

	// GENERATE is for a map not built yet: the map on show already matches the settings unless
	// they changed since, and a size too slow for live preview can always be built again.
	bool const typed = SeedEditing && !SeedText.empty();
	bool const shown_matches = !GenStale && !typed && MapIndex >= 0 && MapIndex == Random_Index();
	bool const can_save = !Generating && !GenStale;
	bool const can_delete = !Generating && Saved_Index_For_Current() >= 0;
	// CLOSE stands at the foot's left and GENERATE, the main action, at its right.
	float const savex = x + 32.0f + (bw + gap) * 2.0f;
	float const deletex = x + 32.0f + (bw + gap) * 3.0f;
	Button(canvas, x + 32.0f, by, bw, bh, "CLOSE", SK_GEN_DONE, 0, false);
	Button(canvas, x + 32.0f + (bw + gap), by, bw, bh, "SURPRISE", SK_GEN_SURPRISE, 0, false);
	Button(canvas, savex, by, bw, bh, "SAVE", SK_GEN_SAVE, 0, false, can_save);
	Button(canvas, deletex, by, bw, bh, "DELETE", SK_GEN_DELETE, 0, false, can_delete);
	Button(canvas, x + 32.0f + (bw + gap) * 4.0f, by, bw, bh, "GENERATE", SK_GEN_GENERATE, 0, true, !Generating && (!shown_matches || !live));
	if (!can_save && !Generating) {
		Tip(savex, by, bw, bh, GenFailed ? "This map could not be built, so there is nothing to save" : "Generate the map first: only a built map can be saved");
	}
	if (!can_delete && !Generating) {
		Tip(deletex, by, bw, bh, "These settings are not one of your saved maps");
	}
}


//---------------------------------------------------------------------------------------
// Options
//---------------------------------------------------------------------------------------

enum OptionSectionType {
	OPS_GAME,
	OPS_VIDEO,
	OPS_AUDIO,
	OPS_INTERFACE,
	OPS_CONTROLS,
	OPS_ACCESS,
	OPS_ONLINE,
	OPS_DEVELOPER,		// Listed only with [Debug] Developer=yes (devoptions.h).

	OPS_COUNT
};

static char const * const OptionPageNames[OPS_COUNT] = {"GAME", "VIDEO", "AUDIO", "INTERFACE", "CONTROLS", "ACCESSIBILITY", "ONLINE", "DEVELOPER"};

enum OptionHitType {
	OP_BACK,
	OP_NAV,
	OP_SETTING,
	OP_APPLY_MODE,
	OP_HOTKEYS,
	OP_CAPTURE_OPEN_FOLDER,
	OP_CAPTURE_OPEN_CLIPS_FOLDER,
	OP_PERFMON_OPEN_LOGS,
	OP_PLAYLIST_OPEN,
	OP_PLAYLIST_CLOSE,
	OP_PLAYLIST_TOGGLE,
	OP_PLAYLIST_PLAY,
	OP_PLAYLIST_FILTER,
	OP_PLAYLIST_ALL,
	OP_PLAYLIST_SCROLL,
	OP_PLAYLIST_PLAYPAUSE,
	OP_PLAYLIST_PREV,
	OP_PLAYLIST_NEXT,
	OP_PLAYLIST_SEEK,
	OP_PLAYLIST_SHUFFLE,
	OP_PLAYLIST_REPEAT,
	OP_KEEP,
	OP_REVERT,
	OP_NET_TOGGLE,
	OP_NET_GAME,
	OP_EPIC_TERMS,
	OP_EPIC_PRIVACY,
	OP_EDIT,
	OP_REPLIES_OPEN,		// The quick replies (quickreply.h).
	OP_REPLIES_CLOSE,
	OP_REPLIES_ICON,
	OP_REPLIES_RESET,
	OP_SUBTAB,
	OP_DISCORD_AUTH,
	OP_DEV_BENCH_VIEW,
	OP_DEV_BENCH_RERUN,
	OP_DEV_BENCH_CTEST,
	OP_DEV_BENCH_COPY,
	OP_DEV_BENCH_CLOSE,
	OP_DEV_BENCH_SCROLL,
	OP_UPDATE_AUTO,
	OP_UPDATE_CHECK,
	OP_UPDATE_VERIFY,
	OP_CUTSCENES_LOCATE,
	OP_CUTSCENES_AUTODETECT,
	OP_CUTSCENES_DOWNLOAD,
	OP_CUTSCENES_CLEAR,
};

enum OptionSettingType {
	OS_DIFFICULTY,
	OS_GAMESPEED,
	OS_CONNECTION,
	OS_SCROLLRATE,
	OS_COASTING,
	OS_EDGESCROLL,
	OS_CAMERA_ZOOM,
	OS_CAMERA_ZOOM_START,
	OS_VECTOR_CURSOR,
	OS_CLICKSCHEME,
	OS_AUTOSAVE,
	OS_HDINDICATORS,
	OS_UNIT_LOOK,
	OS_KEYHINTS,
	OS_HOLOSHELL,
	OS_SKIPINTRO,
	OS_SHELLTHEME,
	OS_AUTOUPGRADE,
	OS_CAMPAIGNQUEUES,
	OS_FSMAP,
	OS_REMEMBER_HABITS,
	OS_AI_CHATTER,
	OS_RESOLUTION,
	OS_FULLSCREEN,
	OS_VSYNC,
	OS_SCALEMODE,
	OS_WORLD_SCALER,
	OS_WORLD_SHARPEN,
	OS_INTEGER,
	OS_HIDDEN_OBJECTS,
	OS_BURROW_TRAIL,
	OS_NIGHT_LIGHTS,
	OS_EMERGENCY_FLARES,
	OS_SMOOTH_STRUCT,
	OS_SOFT_TERRAIN,
	OS_GROUND_VARIATION,
	OS_GRASS_BLADES,
	OS_CROWD_DENSITY,
	OS_VEHICLE_TRACKS,
	OS_GARRISON_ART,
	OS_ZOOM_DETAIL,
	OS_REFLECTIONS,
	OS_WATER_DISPLACEMENT,
	OS_EDGE_SCENERY,
	OS_DAMAGE_DETAIL,
	OS_BUILDING_COLLAPSE,
	OS_COLLAPSE_STYLE,
	OS_VEHICLE_DESTRUCTION,
	OS_INFANTRY_RAGDOLLS,
	OS_IMPACT_SPARKS,
	OS_SMOOTH_TURNING,
	OS_IDLE_ANIM,
	OS_MOVIE_FILTER,
	OS_MOVIE_SHAPE,
	OS_DETAIL,
	OS_SHROUD_FEATHER,
	OS_MUSIC,
	OS_SOUND,
	OS_VOICE,
	OS_FX_INCOME,
	OS_FADE,
	OS_ANNOUNCER,
	OS_ANNOUNCER_DUCK,
	OS_UNIT_VOICES,
	OS_IDLE_CHATTER,
	OS_CHATTER_LEVEL,
	OS_BUILDING_SELECT,
	OS_ION_RADIO,
	OS_AMBIENT,
	OS_AMBIENTLEVEL,
	OS_AMB_VEHICLES,
	OS_AMB_INFANTRY,
	OS_AMB_AIRCRAFT,
	OS_AMB_WEATHER,
	OS_AMB_BASE,
	OS_AMB_ENVIRONMENT,
	OS_FX_WEAPONS,
	OS_FX_EXPLOSIONS,
	OS_FX_OTHER,
	OS_MIX_PRESET,
	OS_CLASSIC_MUSIC_ENHANCE,
	OS_DYNAMIC_MUSIC,
	OS_ACOUSTIC_REVERB,
	OS_BLAST_CONCUSSION,
	OS_HEADPHONE_CROSSFEED,
	OS_FOLEY_DESTRUCTION,
	OS_RADIO_VOICE_FILTER,
	OS_SPATIAL_CMD_VOICES,
	OS_DIEGETIC_UI_AUDIO,
	OS_CAMEOTEXT,
	OS_ACTIONLINES,
	OS_BOX_HARVESTERS,
	OS_FILTER_BANDBOX,
	OS_MOVE_PREVIEW,
	OS_TOOLTIPS,
	OS_NET_AUTOCONNECT,
	OS_NET_JOINQUIT,
	OS_NET_HOSTSOUND,
	OS_NET_ONLYVERSION,
	OS_NET_RELAYMODE,
	OS_NET_MESSAGES,
	OS_XWIS_REMEMBER,
	OS_XWIS_UNFINISHED,
	OS_CHEAT_GOD,
	OS_CHEAT_MONEY,
	OS_CHEAT_TECH,
	OS_CHEAT_SUPER,
	OS_CHEAT_SEE,
	OS_DEV_STATS,
	OS_DEV_ANIMLOG,
	OS_DEV_HTOL,
	OS_DEV_EPIC_LOBBY,
	OS_DEV_INFANTRY_PHYSICS,
	OS_DEV_FLIGHT_DYNAMICS,
	OS_DEV_VEHICLE_DYNAMICS,
	OS_DEV_CLIFFJUMP,
	OS_DEV_FPS_VIEW,
	OS_DEV_BENCH_PROFILE,
	OS_DEV_BENCH_RUN,
	OS_DEV_RESET,
	OS_DEV_LOOK,									// The Developer page's sliders: OS_DEV_LOOK + a DevLookType group.
	OS_DEV_LOOK_LAST = OS_DEV_LOOK + DEVLOOK_COUNT - 1,

	// The Accessibility page's rows; each lane adds its own below.
	OS_ACCESS_CURSOR,
	OS_ACCESS_TEXTBG,
	OS_ACCESS_HUDCOLOUR,
	OS_ACCESS_HEALTHBARS,
	OS_ACCESS_GRIDKEYS,
	OS_ACCESS_HOUSELOGOS,
	OS_ACCESS_POPUP_BG,
	OS_ACCESS_FLASHES,
	OS_ACCESS_SHAKE,
	OS_ACCESS_SCANLINES,
	OS_ACCESS_STATIC,
	OS_ACCESS_CAPTION_CUTSCENE,
	OS_ACCESS_CAPTION_SIZE,
	OS_ACCESS_CAPTION_BG,
	OS_ACCESS_CAPTION_SPEAKERS,
	OS_ACCESS_CAPTION_ANNOUNCER,
	OS_ACCESS_TTS,
	OS_ACCESS_TTS_FROM,
	OS_ACCESS_TTS_VOICE,
	OS_ACCESS_TTS_RATE,
	OS_ACCESS_TTS_VOLUME,
	OS_ACCESS_TTS_TEST,
	OS_ACCESS_TTS_OWN,
	OS_ACCESS_TTS_NAMES,
	OS_ACCESS_TTS_ENGINE,
	OS_ACCESS_TTS_LANGUAGES,
	OS_ACCESS_TTS_PITCH,
	OS_LOW_POWER_INTERFERENCE,
	OS_RENDER_FPS,
	OS_HDR_OUTPUT,
	OS_HDR_PAPER_WHITE,
	OS_HDR_PEAK,
	OS_ANTI_ALIAS,
	OS_ANISO_MODE,
	OS_WORLD_SSAA,
	OS_SHARPEN_3D,
	OS_DISCORD_STATUS,
	OS_DISCORD_INVITES,
	OS_HOLD_KEYBOARD,
	OS_CAPTURE_CLIPBOARD,
	OS_CAPTURE_CLIP_QUALITY,
	OS_CAPTURE_CLIP_AUDIO,
	OS_CAPTURE_REPLAY_BUFFER,
	OS_CLOUD_BACKUP,
	OS_EPIC_INVITES,
	OS_PERFMON_MODE,
	OS_PERFMON_CORNER,
	OS_PERFMON_OPACITY,
	OS_PERFMON_SCALE,
	OS_PERFMON_SPIKE,
	OS_PERFMON_AUTOLOG,
	OS_PERFMON_LOG_NOW,
};

// The Developer page's sliders: what each one scales.
static char const * Dev_Look_Tip(int group)
{
	switch (group) {
		case DEVLOOK_SUN:				return("Contrast between the sides of the land and structures that face the sun or moon and those that do not.");
		case DEVLOOK_LIGHTS:			return("Brightness of lamps, light towers and structure lights, and of the light they throw on the ground.");
		case DEVLOOK_VEHICLE_LIGHTS:	return("Brightness of the headlights and taillights of vehicles and the lights infantry carry.");
		case DEVLOOK_SHADOWS:			return("Darkness of the shadows that units, structures and ground throw away from lamps and other lights.");
		case DEVLOOK_RELIEF:			return("How much bumps and grooves stand out on the ground, structures and vehicles.");
		case DEVLOOK_BLOOM:				return("Softness and size of the shine around bright spots and lit parts of structures.");
		case DEVLOOK_FIRE:				return("Light that fires, firestorm walls and laser fences throw on what is near them.");
		case DEVLOOK_TIBERIUM:			return("Brightness of tiberium fields, silos and tiberium creatures.");
		case DEVLOOK_WATER:				return("Strength of waves, foam, light patterns and mirror images on water.");
		case DEVLOOK_COMBAT:			return("Brightness of beams, tracers, muzzle flashes and hits.");
		case DEVLOOK_WEATHER:			return("Strength of rain, snow, dust, lightning and cloud shadows, and of the tint they give the map.");
		case DEVLOOK_SHROUD:			return("Width of the fade at the edge of unexplored ground, and the haze over ground out of sight.");
		case DEVLOOK_IDLE_RATE:			return("How often standing vehicles make a small movement.");
		case DEVLOOK_DAMAGE:			return("Strength of scorch and bullet marks, sparks of badly hurt units, blood stains and repair sparks.");
		case DEVLOOK_FLAMES:			return("Size and strength of drawn fires with their embers, smoke and light.");
		case DEVLOOK_BURROW:			return("Amount of cracks, thrown earth, dust and underground soil trails where units dive, travel or come up.");
		case DEVLOOK_STRUCTURE_FX:		return("Strength of moving details on structures: radar dishes, steam, the refinery flare and collapse smoke.");
		case DEVLOOK_DAYLIGHT:			return("How much the hour changes colours, sunlight and shadows.");
		case DEVLOOK_HAZE:				return("Thickness of fog, the haze over tiberium and the shimmer of midday heat.");
		case DEVLOOK_ION_STORM:			return("Strength of the picture disturbance and the shine on metal during an ion storm.");
		case DEVLOOK_GROUND_VARIATION:	return("How far the large lighter and warmer patches differ from the plain ground around them.");
		case DEVLOOK_BUILDING_LAMPS:	return("Light that a structure's own lamps throw on its walls and the ground around it.");
		case DEVLOOK_GARRISON:			return("Strength of the flashes, tracers and door dust of structures held by infantry.");
		default:						break;
	}
	return(nullptr);
}


/// A row's hover text: one sentence or two on what the setting changes for the player, two lines of the box at most.
static char const * Option_Tip(int setting)
{
	if (setting >= OS_DEV_LOOK && setting <= OS_DEV_LOOK_LAST) return(Dev_Look_Tip(setting - OS_DEV_LOOK));
	switch (setting) {
		// Game
		case OS_GAMESPEED:			return("How fast everything in a match happens. In a network match the change counts for all players.");
		case OS_CONNECTION:			return("Extra input delay reserve for network matches. Raise it if a player's connection stutters; applies to everyone.");
		case OS_AUTOUPGRADE:		return("A finished upgrade, such as a power turbine, goes onto a structure with room for it without a click.");
		case OS_CAMPAIGNQUEUES:		return("In campaign missions each factory builds on its own, so two war factories work on two vehicles at once.");
		case OS_FSMAP:				return("Shows the map where you pick the next mission after each Firestorm mission you win. Off goes straight on.");
		case OS_REMEMBER_HABITS:	return("Computer opponents in single-player skirmishes prepare for the attacks you used in earlier matches. Needs the Definitive rules.");
		case OS_AI_CHATTER:			return("Computer opponents write short remarks in the chat during skirmishes. Needs the Definitive rules.");
		case OS_AUTOSAVE:			return("Saves a single-player match by itself each time this much time has passed.");
		case OS_EPIC_INVITES:		return("Signs in to Epic in the menus, so Epic friends can invite you to CnCNet rooms. Turning it on opens Epic's sign-in page.");
		case OS_CLOUD_BACKUP:		return("Sends new saves and progress to Epic Cloud while you are in the menus, never during a match. To get saves back, open the saved games list.");

		// Video
		case OS_RESOLUTION:			return("How many pixels the game draws. After APPLY the old mode comes back in 12 seconds unless you keep the new one.");
		case OS_FULLSCREEN:			return("On fills the whole screen, off runs the game in a window. Takes effect the next time the game starts.");
		case OS_VSYNC:				return("Shows frames in step with the monitor, so the picture does not tear when it moves.");
		case OS_RENDER_FPS:			return("The most frames drawn each second. Monitor follows your screen; a lower number saves power.");
		case OS_SCALEMODE:			return("How the picture is enlarged to fit the screen: Linear is soft, Nearest is blocky, Pixel art is in between.");
		case OS_INTEGER:			return("Enlarges the picture only by whole steps, so every pixel is the same size. Can leave black borders.");
		case OS_MOVIE_FILTER:		return(MovieView::Filter_Info(Options.MovieFilter).Tip);
		case OS_MOVIE_SHAPE:		return(MovieView::Shape_Info(Options.MovieShape).Tip);
		case OS_HDR_OUTPUT:			return("Sends a picture with brighter highlights to an HDR screen. Auto does so when HDR is on in Windows.");
		case OS_HDR_PAPER_WHITE:	return("How bright plain white is in HDR. Menus and the sidebar are always shown at this brightness.");
		case OS_HDR_PEAK:			return("How bright glows, snow and pale ground may become in HDR. Off keeps them as they look without HDR.");
		case OS_ANTI_ALIAS:			return("Smooths jagged edges on 3D buildings, vehicles and terrain before the interface is drawn. SMAA 1x preserves fine detail.");
		case OS_ANISO_MODE:			return("16x anisotropic filtering with selectable texture sharpness (Soft, Sharp, Crisp) on 3D surfaces and ground.");
		case OS_WORLD_SSAA:			return("Renders the 3D battlefield at a higher internal resolution and downsamples it. Auto follows camera zoom and draws a little less while the graphics card cannot keep up.");
		case OS_SHARPEN_3D:			return("Contrast-adaptive sharpening (FidelityFX CAS) on the 3D battlefield only; menus and text stay untouched.");
		case OS_PERFMON_MODE:		return("Live overlay showing FPS, frame times, CPU/thread load, GPU views, memory, and network latency. Shift+F12 cycles modes.");
		case OS_PERFMON_CORNER:		return("Which corner of the viewport the performance overlay anchors to.");
		case OS_PERFMON_OPACITY:	return("Background opacity of the performance overlay card.");
		case OS_PERFMON_SCALE:		return("Text and graph size of the performance overlay.");
		case OS_PERFMON_SPIKE:		return("Marks frame intervals above this threshold as stutter spikes on the graph and in session logs.");
		case OS_PERFMON_AUTOLOG:	return("Writes a CSV telemetry log and JSON summary to Debug\\PerfLogs for every match.");
		case OS_PERFMON_LOG_NOW:	return("Starts or stops recording telemetry to Debug\\PerfLogs. Ctrl+Shift+F12 toggles logging.");
		case OS_SHROUD_FEATHER:		return("How gradually explored ground fades into the black of unexplored ground.");
		case OS_DETAIL:				return("Lower settings leave out some animations and draw fewer sparks, less smoke and simpler lasers.");
		case OS_REFLECTIONS:		return("Water, wet ground and ice mirror what stands behind them.");
		case OS_WATER_DISPLACEMENT:	return("Vehicles leave wakes, explosions send rings out over the water, and a broken dam floods the river below it.");
		case OS_EDGE_SCENERY:		return("On maps made for it the land goes on past the edge of the playable area: mountains, sea and forest. Off: the black border.");
		case OS_NIGHT_LIGHTS:		return("Structures have lit windows and glowing lamps when it is dark.");
		case OS_EMERGENCY_FLARES:	return("Crash sites burn crimson road flares and critically damaged or blacked-out base structures pulse a warning strobe.");
		case OS_LOW_POWER_INTERFERENCE:	return("While your base is short of power, the screen shows faint lines and static and you hear a hum.");
		case OS_SOFT_TERRAIN:		return("Rounds sloped ground and craters into smoother terrain without changing cliffs or gameplay. Only with the Modern HD look.");
		case OS_GROUND_VARIATION:	return("Gives plain ground large lighter and warmer patches, so it looks less uniform.");
		case OS_GRASS_BLADES:		return("Grass that sways in the wind and bends where units pass. Only on Temperate and Pacific Northwest maps with the Modern HD look.");
		case OS_CROWD_DENSITY:		return("Pedestrians on city streets and sidewalks who flee combat, shelter indoors, and scatter from blasts and heavy vehicles. Visual only.");
		case OS_VEHICLE_TRACKS:		return("Tyre and tread tracks left by ground vehicles. High draws shaded ruts with tread detail; Standard uses lighter flat bands.");
		case OS_GARRISON_ART:		return("Garrisoned buildings show fortified artwork with the holder's banner and matching clean art when empty. Off uses sandbags and window plates.");
		case OS_ZOOM_DETAIL:		return("Zoomed in, structures with high-resolution artwork show all of its detail. Off enlarges them like the rest of the view.");
		case OS_SMOOTH_STRUCT:		return("Structures, effects and walking units move fluidly instead of in visible steps.");
		case OS_SMOOTH_TURNING:		return("Vehicles turn through every angle instead of jumping from one direction to the next.");
		case OS_IDLE_ANIM:			return("Units that stand still move a little now and then. Subtle leaves out the showy movements.");
		case OS_DAMAGE_DETAIL:		return("Damaged units, structures and ground show marks and sparks, and repairs can be seen at work.");
		case OS_BUILDING_COLLAPSE:	return("A destroyed structure sinks into its own dust cloud instead of vanishing.");
		case OS_COLLAPSE_STYLE:		return("Crush folds the walls floor by floor, Fall drops them outward and Classic sinks the structure in slabs.");
		case OS_VEHICLE_DESTRUCTION:	return("Destroyed vehicles throw off turrets and scrap, or spark and buckle, instead of vanishing.");
		case OS_INFANTRY_RAGDOLLS:		return("Soldiers killed by a blast are thrown through the air.");
		case OS_IMPACT_SPARKS:		return("Sparks and electric arcs fly off vehicles and structures hit by lasers, railguns and cannons.");

		// Audio
		case OS_MUSIC:				return("How loud the music plays, in the menus and in matches.");
		case OS_SOUND:				return("Sets the overall level of game effects and unit replies. The Effects Mix sliders adjust individual sounds.");
		case OS_VOICE:				return("Sets the volume of EVA and CABAL.");
		case OS_FX_WEAPONS:			return("How loud shots and launches are compared with the other effects.");
		case OS_FX_EXPLOSIONS:		return("How loud blasts and hits are compared with the other effects.");
		case OS_FX_OTHER:			return("How loud effects are that are neither weapons nor explosions.");
		case OS_FX_INCOME:			return("How loud the ticking is while your credits count up or down.");
		case OS_ANNOUNCER:			return("EVA and CABAL report more events than in the original game.");
		case OS_ANNOUNCER_DUCK:		return("How much quieter music and other sounds get while EVA or CABAL speaks and during video messages.");
		case OS_UNIT_VOICES:		return("Your units speak more often, such as when they open fire or come under fire.");
		case OS_IDLE_CHATTER:		return("Units with nothing to do talk among themselves and remark on enemies they see.");
		case OS_CHATTER_LEVEL:		return("Adjusts idle chatter and reactions. Unit replies to orders follow the Effects slider.");
		case OS_BUILDING_SELECT:	return("Clicking one of your structures plays a short sound that belongs to it.");
		case OS_FADE:				return("The music fades from one track into the next instead of stopping in between.");
		case OS_ION_RADIO:			return("During an ion storm, music and voices crackle and drop out like a bad radio link.");
		case OS_AMBIENT:			return("Adds quiet background sounds to the battlefield: engines, wind, machinery and water.");
		case OS_AMBIENTLEVEL:		return("How loud all background sounds are together. The rows below set each kind.");
		case OS_AMB_VEHICLES:		return("How loud the engines of vehicles near the view are.");
		case OS_AMB_INFANTRY:		return("How loud footsteps and jump jets near the view are.");
		case OS_AMB_AIRCRAFT:		return("How loud the engines of aircraft near the view are.");
		case OS_AMB_WEATHER:		return("How loud wind, rain and storms are, and events such as a falling bridge.");
		case OS_AMB_BASE:			return("How loud the machinery of structures near the view is.");
		case OS_AMB_ENVIRONMENT:	return("How loud water, tiberium fields and tiberium creatures near the view are.");
		case OS_MIX_PRESET:			return("Adjusts dynamic range, reverb and ambience. Headphones also enables crossfeed.");
		case OS_CLASSIC_MUSIC_ENHANCE:	return("Adds live stereo, upper-octave air, warmth and loudness matching to classic mono or 22 kHz tracks. Modern 44.1 kHz stereo tracks bypass it.");
		case OS_DYNAMIC_MUSIC:		return("Smoothly adapts the soundtrack mood to battlefield intensity and surges into combat tracks during sustained fighting.");
		case OS_ACOUSTIC_REVERB:	return("Adds biome-adaptive outdoor reflections (temperate, snow, desert, and cave echoes) to distant world sounds.");
		case OS_BLAST_CONCUSSION:	return("Superweapon detonations and major collapses trigger a brief low-frequency shockwave and ear-ringing pressure dip.");
		case OS_HEADPHONE_CROSSFEED:	return("Blends a little of each channel into the other ear. The Headphones preset keeps this on and remembers your manual choice.");
		case OS_FOLEY_DESTRUCTION:	return("Adds collapse debris, vehicle hull buckling, aircraft spiral whines, impact materials, shell brass, and ambient fire loops.");
		case OS_RADIO_VOICE_FILTER:	return("Applies subtle cockpit and helmet radio coloration to armored vehicles, aircraft, cyborgs, and armored infantry.");
		case OS_SPATIAL_CMD_VOICES:	return("Pans unit order acknowledgements lightly toward the unit's position on screen.");
		case OS_DIEGETIC_UI_AUDIO:	return("Plays subtle holotable hum, tab, queue, zoom, beacon, and alert audio cues on the dedicated UI bus.");

		// Interface
		case OS_CAMEOTEXT:			return("Writes the name under each build picture in the sidebar.");
		case OS_TOOLTIPS:			return("Explains sidebar pictures and buttons when the pointer rests on them in a match. Menus always do.");
		case OS_KEYHINTS:			return("Shows on each button in a match which key presses it.");
		case OS_ACCESS_HUDCOLOUR:	return("Side draws the match display in the colours of GDI or Nod. House uses your own colour for its highlights.");
		case OS_ACCESS_HOUSELOGOS:	return("The GDI and Nod emblems in a match take your own colour.");
		case OS_ACCESS_POPUP_BG:	return("How dark the plate behind chat messages and super weapon timers is. At 0% there is none.");
		case OS_HOLOSHELL:			return("Shows the main menu and the World Domination Tour on a lit 3D table. Off shows them as flat screens.");
		case OS_SKIPINTRO:			return("Off plays the Westwood logo and your shell theme's intro before the menu.");
		case OS_SHELLTHEME:			return("Auto follows your tour side in the menus and your faction during a match. Unassigned, GDI and Nod keep the same menu colours in both.");
		case OS_ACCESS_HEALTHBARS:	return("Selected units always show one. The wider choices add damaged ones, or everything you can see.");
		case OS_HDINDICATORS:		return("Draws selection boxes and health bars sharp instead of with the original's large pixels.");
		case OS_UNIT_LOOK:			return("How selected units are marked: Classic by corner brackets, Ring by a ring on the ground, Arrow by a small arrow above, Outline by a line around their shape.");
		case OS_HIDDEN_OBJECTS:		return("Outlines units that stand behind structures or hills, and friendly units in tunnels.");
		case OS_BURROW_TRAIL:		return("Shows a moving ridge of broken earth and a settling furrow where subterranean units travel underground.");
		case OS_ACTIONLINES:		return("Draws a line from selected units to the place they move to or the target they attack.");

		// Controls
		case OS_ACCESS_GRIDKEYS:	return("Gives each build picture in the sidebar a letter key, so you can order it without the mouse.");
		case OS_HOLD_KEYBOARD:		return("Windows-key shortcuts and the like do not pull you out of the game. Alt+Tab, Win+L and Ctrl+Alt+Del still work.");
		case OS_CAPTURE_CLIPBOARD:	return("Also puts each screenshot on the clipboard so you can paste it straight into chat.");
		case OS_CAPTURE_CLIP_QUALITY:	return("Resolution and frame rate of recorded MP4 video clips.");
		case OS_CAPTURE_CLIP_AUDIO:		return("Records the game's own sound and music inside video clips. Never records a microphone or other programs.");
		case OS_CAPTURE_REPLAY_BUFFER:	return("Keeps the last 15, 30, or 60 seconds in memory so Shift+F10 saves them. Off by default with zero performance cost.");
		case OS_CLICKSCHEME:		return("Classic selects and gives orders with the left button. Modern gives orders with the right button.");
		case OS_MOVE_PREVIEW:		return("Hold the order button to see where each unit of the group will stand.");
		case OS_BOX_HARVESTERS:		return("Dragging a box over your units leaves harvesters out of a mixed group. Hold Alt to include them.");
		case OS_FILTER_BANDBOX:		return("Dragging a box over your units leaves transports and other flagged types out of a mixed group. Hold Alt to include them.");
		case OS_SCROLLRATE:			return("How fast the view moves over the map.");
		case OS_EDGESCROLL:			return("The view moves when the pointer touches the edge of the screen.");
		case OS_COASTING:			return("On, the view keeps moving for as long as you hold a right-button drag. Off, it moves only with the mouse.");
		case OS_CAMERA_ZOOM:		return("The mouse wheel brings the battlefield closer or moves it back.");
		case OS_CAMERA_ZOOM_START:	return("How close the view is when a match begins. Auto is 1.5x on 4K screens and 1x on smaller ones.");
		case OS_VECTOR_CURSOR:		return("Draws the pointer sharp at every size instead of using the original pictures.");

		// Accessibility
		case OS_ACCESS_CURSOR:		return("How large the mouse pointer is. Auto chooses by the size of your screen.");
		case OS_ACCESS_TEXTBG:		return("Puts a black plate behind the messages in a match, so they are easier to read over the map.");
		case OS_ACCESS_FLASHES:		return("Reduced softens bright flashes and skips menu transitions and the moving music trace.");
		case OS_ACCESS_SHAKE:		return("The view shakes when something large explodes or collapses.");
		case OS_ACCESS_SCANLINES:	return("Thin dark lines over the videos in menus and briefings, like on an old screen.");
		case OS_ACCESS_STATIC:		return("Bursts of static when one menu video follows another. Reduced only dims the picture for a moment.");
		case OS_ACCESS_CAPTION_CUTSCENE:	return("Shows as text what is said in cutscenes and in video messages during a match.");
		case OS_ACCESS_CAPTION_ANNOUNCER:	return("Shows as text what EVA and CABAL say in a match.");
		case OS_ACCESS_CAPTION_SIZE:	return("How large the text of the captions is.");
		case OS_ACCESS_CAPTION_BG:	return("How dark the plate behind the captions is.");
		case OS_ACCESS_CAPTION_SPEAKERS:	return("Puts the name of whoever is speaking before each caption, with a colour of their own if you like.");
		case OS_ACCESS_TTS:			return("A computer voice speaks the chat messages you receive.");
		case OS_ACCESS_TTS_FROM:	return("Whose messages the voice speaks.");
		case OS_ACCESS_TTS_OWN:		return("The voice also speaks the messages you send.");
		case OS_ACCESS_TTS_NAMES:	return("Each spoken message begins with who wrote it.");
		case OS_ACCESS_TTS_ENGINE:	return("The program that does the speaking. Automatic uses Piper if it is installed, otherwise Windows.");
		case OS_ACCESS_TTS_VOICE:	return("The voice that reads the chat. Automatic picks one that speaks the game's language.");
		case OS_ACCESS_TTS_LANGUAGES:	return("Whether the row above offers only voices for the game's language or every voice on this computer.");
		case OS_ACCESS_TTS_RATE:	return("How fast the voice speaks.");
		case OS_ACCESS_TTS_PITCH:	return("How high or low the voice sounds. Only the voices of Windows can change this.");
		case OS_ACCESS_TTS_VOLUME:	return("How loud the voice is.");
		case OS_ACCESS_TTS_TEST:	return("Speaks a sample sentence with the settings above.");

		// Online
		case OS_NET_RELAYMODE:		return("The server that passes on the traffic of games you host: the closest one, or one you pick.");
		case OS_NET_MESSAGES:		return("Who can write to you privately in the CnCNet lobby.");
		case OS_DISCORD_STATUS:		return("Your Discord profile shows what you are playing.");
		case OS_DISCORD_INVITES:	return("Use Discord to invite friends to CnCNet rooms or to Private Play through Epic.");

		// Developer
		case OS_DEV_STATS:			return("Writes frame times and graphics card figures over the picture.");
		case OS_DEV_ANIMLOG:		return("Notes soldiers whose animation has stopped moving in the debug log.");
		case OS_DEV_HTOL:			return("Skirmishes with the Definitive rules get the runway aircraft and their airstrip. This changes play, not only looks.");
		case OS_DEV_EPIC_LOBBY:		return("Test feature, requires legal clearance. Shows Online " DOT " Epic in Multiplayer.");
		case OS_DEV_INFANTRY_PHYSICS:return("Enables deterministic infantry collisions, fender deflection, blast knockback, and allied nudging in skirmish.");
		case OS_DEV_FLIGHT_DYNAMICS:return("Aircraft inertia, smooth 3D attitude, terrain look-ahead, separation, wind drift, and ballistic crash arcs. On by default in Definitive skirmish and multiplayer.");
		case OS_DEV_VEHICLE_DYNAMICS:return("Ground vehicle payload mass, momentum hill torque, traction on mud and ice, hover drift, walker gait, and 3D suspension/recoil. On by default in Definitive skirmish and multiplayer.");
		case OS_DEV_CLIFFJUMP:		return("Ten clicks in a row on the ground below a cliff send your soldier over its edge to his death. Off: he never jumps.");
		case OS_DEV_FPS_VIEW:		return("Experimental first-person view. Press \\ to toggle in a match, Tab to switch Free-Roam and Unit POV, Esc to exit.");
		case OS_DEV_BENCH_PROFILE:	return("The kind of network connection the test below imitates, from a clean one to one that drops out.");
		case OS_WORLD_SHARPEN:		return("Makes the zoomed-in battlefield crisper, only while the camera zoom magnifies it and in Developer mode. Menus and the sidebar stay as they are.");
		default:					break;
	}
	return(nullptr);
}

/*
 * The Accessibility page is laid out from this table (docs: modernization/docs/accessibility.md).
 * A group sits in one column; groups run down their column in table order, and a column that
 * would pass the bottom of the body goes on to the next screenful (the footer's PAGE button). A group with no rows is not drawn. To add a row: raise that group's row count in
 * Access_Group_Rows, draw the row in Draw_Access_Group with the other Row_ calls, add an
 * OS_ACCESS_ value above and its case to Change, and keep the settings in AccessOptionsType.
 */
enum AccessGroupType {
	AG_VISION,
	AG_CAPTIONS,
	AG_CHAT_SPEECH,
	AG_CHAT_VOICE,
	AG_MOTION,

	AG_COUNT
};

struct AccessGroupInfoType {
	char const * Code;
	char const * Title;
	unsigned Bar;
	int Column;
};

// Both columns come to 12 rows, so the whole page fits one screenful with the two chat groups side by side.
AccessGroupInfoType const AccessGroups[AG_COUNT] = {
	{"VIS", "VISION AND HUD", SHELL_AMBER, 0},
	{"CAP", "CAPTIONS", SHELL_GREEN, 1},
	{"TTS", "CHAT SPEECH", SHELL_BLUE, 0},
	{"VOX", "CHAT VOICE", SHELL_BLUE, 1},
	{"MOT", "MOTION AND FLASHES", SHELL_WHITE, 0},
};

/*
 * How many 100 unit rows a group draws. A group is 94 units taller than its rows (heading and
 * padding), the gap between groups is 40, and a column holds 1580 units (SHELL_BODY_Y to 20 above
 * the footer), so a screenful holds 14 rows in one group, 13 in two, 12 in three. The
 * design space is 3840 x 2160 at every resolution, so this holds at 1080p and 4K alike.
 */
static int Access_Group_Rows(int group)
{
	switch (group) {
		case AG_VISION:			return(4);
		case AG_CAPTIONS:		return(5);
		case AG_MOTION:			return(4);
		case AG_CHAT_SPEECH:	return(4);
		case AG_CHAT_VOICE:		return(7);
		default:				break;
	}
	return(0);
}

struct AccessPlaceType {
	int Group;
	int Column;
	int Page;
	float Y;
};

float const ACCESS_GROUP_GAP = 40.0f;
float const ACCESS_BODY_BOTTOM = SHELL_FOOT_Y - 20.0f;

// From the end of a group's rows to the top of the next group, the same gap every page has.
float const OPTIONS_NEXT_GROUP = 16.0f + ACCESS_GROUP_GAP;

static std::vector<AccessPlaceType> Access_Layout(int & pages)
{
	std::vector<AccessPlaceType> places;
	float y[2] = {SHELL_BODY_Y, SHELL_BODY_Y};
	int page[2] = {0, 0};
	for (int group = 0; group < AG_COUNT; group++) {
		int const rows = Access_Group_Rows(group);
		if (rows <= 0) continue;
		int const column = AccessGroups[group].Column;
		float const height = 94.0f + rows * 100.0f;
		if (y[column] > SHELL_BODY_Y && y[column] + height > ACCESS_BODY_BOTTOM) {
			page[column]++;
			y[column] = SHELL_BODY_Y;
		}
		places.push_back({group, column, page[column], y[column]});
		y[column] += height + ACCESS_GROUP_GAP;
	}
	pages = std::max(1, std::max(page[0], page[1]) + 1);
	return(places);
}

/*
 * The cheats' rows, in the order they are drawn. On the front end they set Options.CheatFlags,
 * which the next match takes once at its start (cheats.h); in game they show the match's cheats.
 */
struct CheatRowType {
	int Setting;
	int Flag;
	char const * Label;
	char const * Note;
};

CheatRowType const CheatRows[] = {
	{OS_CHEAT_GOD, CHEAT_GOD_MODE, "God mode", "Your units and structures take no damage"},
	{OS_CHEAT_MONEY, CHEAT_MONEYBAGS, "Moneybags", "Spending never lowers your credits"},
	{OS_CHEAT_TECH, CHEAT_SOCIAL_ENGINEERING, "Social Engineering", "You can build everything both sides have, without anything else first"},
	{OS_CHEAT_SUPER, CHEAT_MANIFEST_DESTINY, "Manifest Destiny", "Your super weapons are ready again at once"},
	{OS_CHEAT_SEE, CHEAT_SEE_EVERYTHING, "I can see everything", "The whole map is open to your view"},
};

/*
 * Why the cheat rows cannot be changed, or NULL when they can. They are set on the front end
 * only, for the next skirmish or campaign mission.
 */
static char const * Cheat_Rows_Refusal(bool ingame)
{
	if (ingame) {
		char const * refusal = Cheats::Session_Refusal();
		return(refusal != nullptr ? refusal : "SET FROM THE MAIN MENU OPTIONS BEFORE A MATCH");
	}
	return(Spawner_Is_Active() ? "NOT IN LAUNCHED GAMES" : nullptr);
}

static bool Preset_Crossfeed(void)
{
	auto const preset = static_cast<AudioDsp::MixPreset>(std::clamp(Options.AudioMixPreset, 0, (int)AudioDsp::MIX_COUNT - 1));
	return AudioDsp::Preset_Params(preset).CrossfeedOn;
}



/*
 * The ambient layer's levels: the overall level and a trim for each kind of sound. They
 * move in steps of five percent.
 */
static float * Ambient_Setting(int setting)
{
	switch (setting) {
		case OS_AMB_VEHICLES:	return(&Options.AmbientVehicles);
		case OS_AMB_INFANTRY:	return(&Options.AmbientInfantry);
		case OS_AMB_AIRCRAFT:	return(&Options.AmbientAircraft);
		case OS_AMB_WEATHER:	return(&Options.AmbientWeather);
		case OS_AMB_BASE:		return(&Options.AmbientBase);
		case OS_AMB_ENVIRONMENT:	return(&Options.AmbientEnvironment);
		case OS_FX_WEAPONS:		return(&Options.EffectsWeapons);
		case OS_FX_EXPLOSIONS:	return(&Options.EffectsExplosions);
		case OS_FX_OTHER:		return(&Options.EffectsOther);
		case OS_FX_INCOME:		return(&Options.EffectsIncome);
		case OS_CHATTER_LEVEL:	return(&Options.ChatterVolume);
		default:				break;
	}
	return(&Options.AmbientVolume);
}


static void Set_Ambient(int setting, float value)
{
	*Ambient_Setting(setting) = std::clamp(std::round(value * 20.0f) / 20.0f, 0.0f, 1.0f);
}


// The sample an audio row is heard with when it is changed.
static AudioSample Setting_Sample(int setting)
{
	switch (setting) {
		case OS_MIX_PRESET:				return(AUDIOSAMPLE_MIX_PRESET);
		case OS_SOUND:					return(AUDIOSAMPLE_EFFECTS);
		case OS_VOICE:					return(AUDIOSAMPLE_ANNOUNCER);
		case OS_ANNOUNCER_DUCK:			return(AUDIOSAMPLE_DUCK);
		case OS_CHATTER_LEVEL:			return(AUDIOSAMPLE_CHATTER_LEVEL);
		case OS_FX_WEAPONS:				return(AUDIOSAMPLE_WEAPONS);
		case OS_FX_EXPLOSIONS:			return(AUDIOSAMPLE_EXPLOSIONS);
		case OS_FX_OTHER:				return(AUDIOSAMPLE_OTHER_EFFECTS);
		case OS_FX_INCOME:				return(AUDIOSAMPLE_INCOME);
		case OS_AMBIENTLEVEL:			return(AUDIOSAMPLE_AMBIENT_LEVEL);
		case OS_AMB_VEHICLES:			return(AUDIOSAMPLE_VEHICLES);
		case OS_AMB_INFANTRY:			return(AUDIOSAMPLE_INFANTRY);
		case OS_AMB_AIRCRAFT:			return(AUDIOSAMPLE_AIRCRAFT);
		case OS_AMB_WEATHER:			return(AUDIOSAMPLE_WEATHER);
		case OS_AMB_BASE:				return(AUDIOSAMPLE_BASE);
		case OS_AMB_ENVIRONMENT:		return(AUDIOSAMPLE_ENVIRONMENT);
		case OS_ANNOUNCER:				return(AUDIOSAMPLE_NEW_ANNOUNCER);
		case OS_UNIT_VOICES:			return(AUDIOSAMPLE_UNIT_VOICES);
		case OS_IDLE_CHATTER:			return(AUDIOSAMPLE_IDLE_CHATTER);
		case OS_FOLEY_DESTRUCTION:		return(AUDIOSAMPLE_FOLEY);
		case OS_ACOUSTIC_REVERB:		return(AUDIOSAMPLE_REVERB);
		case OS_BLAST_CONCUSSION:		return(AUDIOSAMPLE_CONCUSSION);
		case OS_HEADPHONE_CROSSFEED:	return(AUDIOSAMPLE_CROSSFEED);
		case OS_RADIO_VOICE_FILTER:		return(AUDIOSAMPLE_RADIO_FILTER);
		case OS_SPATIAL_CMD_VOICES:		return(AUDIOSAMPLE_SPATIAL_VOICES);
		case OS_BUILDING_SELECT:		return(AUDIOSAMPLE_BUILDING_SELECT);
		default:						break;
	}
	return(AUDIOSAMPLE_NONE);
}


// How an audio switch stands; true for the rows that are not switches.
static bool Setting_On(int setting)
{
	switch (setting) {
		case OS_ANNOUNCER:				return(Options.IsExtendedAnnouncer);
		case OS_UNIT_VOICES:			return(Options.IsExtendedUnitVoices);
		case OS_IDLE_CHATTER:			return(Options.IsIdleChatter);
		case OS_FOLEY_DESTRUCTION:		return(Options.IsFoleyDestruction);
		case OS_ACOUSTIC_REVERB:		return(Options.IsAcousticReverb);
		case OS_BLAST_CONCUSSION:		return(Options.IsSuperweaponConcussion);
		case OS_HEADPHONE_CROSSFEED:	return(Options.IsHeadphoneCrossfeed);
		case OS_RADIO_VOICE_FILTER:		return(Options.IsRadioVoiceFilter);
		case OS_SPATIAL_CMD_VOICES:		return(Options.IsSpatialCommandVoices);
		case OS_BUILDING_SELECT:		return(Options.IsBuildingSelectSounds);
		default:						break;
	}
	return(true);
}

DWORD const CONFIRM_MS = 12000;


class OptionsScreenClass : public ShellScreenClass
{
	public:
		OptionsScreenClass(bool ingame);
		~OptionsScreenClass(void);
		void Shoot_Controls(char const * folder);
		void Holo_Shoot(char const * folder, char const * scheme);
		void Holo_Off_Shoot(char const * folder);
		void Holo_Shoot_Round6(char const * folder, char const * scheme);
		void Holo_Shoot_Sections(char const * folder);
		void Holo_Shoot_Open(char const * folder);
		void Match_Shoot(void);
		void Shoot_Previews(char const * folder);

		void Commit(void);
		void Shoot_Dev(char const * folder);
		ShellThemeMode Holo_Page_Theme(void) const override
		{
			return(InGame ? ShellScreenClass::Holo_Page_Theme() : Shell_Resolve_Theme_Option(Options.ShellTheme, AutoThemeSide));
		}
		void Holo_Frame(double dt) override
		{
			if (!Holo_Page()) return;
			HoloShellClass & holo = HoloShellClass::Get();
			holo.Set_Pointer(MouseX, MouseY);
			holo.Fill_Chip_Theme(dt, Holo_Page_Theme(), true, 1.0f);
			holo.Add_Page();
			Pump_Preview();
			HoloDrawType ground, film;
			if (Preview.Film_Draw(ground, film)) {
				holo.Add_Draw(ground);
				holo.Add_Draw(film);
			}
			auto & layout = holo.Navigation_Layout();
			if (Confirming) {
				layout.Popup = {1220.0f, 820.0f, 1400.0f, 520.0f};
			} else if (PlaylistOpen || RepliesOpen || DevBenchOpen) {
				if (PlaylistOpen) layout.Lifted = CompactPlayer;
				if (!Kept.empty()) {
					auto const & box = Kept.front();
					layout.Popup = {box.X, box.Y, box.W, box.H};
				}
			} else {
				int rows[2] = {};
				for (auto const & box : Kept) {
					if (box.Y < SHELL_BODY_Y) continue;
					if (box.X == SHELL_MARGIN) {
						layout.Sidebar = {box.X, SHELL_BODY_Y, box.W, box.Y + box.H - SHELL_BODY_Y};
						if (layout.Count < HoloLayoutType::MaxItems) {
							layout.Items[layout.Count++] = {box.X, box.Y, box.W, box.H};
						}
					} else if (box.H >= 94.0f) {
						int const column = box.X >= SHELL_DESIGN_WIDTH * 0.5f;
						if (rows[column] < HoloLayoutType::Rows) {
							layout.Groups[column][rows[column]++] = {box.X, box.Y, box.W, box.H};
						}
					}
				}
				if (PreviewPane.W > 0.0f && rows[1] < HoloLayoutType::Rows) {
					layout.Groups[1][rows[1]++] = {PreviewPane.X, PreviewPane.Y, PreviewPane.W, PreviewPane.H};
				}
			}
			PageMarquees.Pass();
		}
		int AutoThemeSide = 0;

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual bool Modal_Backdrop_Rect(int & x, int & y, int & w, int & h) const override
		{
			if (!InGame) return(ShellScreenClass::Modal_Backdrop_Rect(x, y, w, h));
			// The window Shell_Match_Frame draws.
			return(Design_Rect_To_Backdrop(SHELL_MARGIN - 24.0f, 16.0f, SHELL_CONTENT_W + 48.0f, SHELL_DESIGN_HEIGHT - 32.0f, x, y, w, h));
		}
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual void Drag(int id, int arg, float fraction) override;
		virtual void Release(int id, int arg) override;
		virtual void Wheel(int id, int arg, int steps) override;
		virtual bool Quiet_Tick(int id, int arg) const override;
		virtual bool Tick(DWORD now) override;
		virtual int Poll(void) override;
		virtual void Place_Tip(ShellTipType const & tip, float w, float h, float bw, float bh, float & x, float & y) const override;

	private:
		std::vector<ShellTip::Box> Kept;	// What a tip must not cover, gathered as the page is drawn.
		void Row_Tip(float x, float y, float w, char const * text, float height = 100.0f);
		void Log_Tips(char const * page, int lines);
		float Group(ShellCanvasClass & canvas, float x, float y, float w, char const * code, char const * title, unsigned bar, int rows, float row_height = 100.0f);
		float Row(ShellCanvasClass & canvas, float x, float y, float w, char const * label);
		void Row_Rule(ShellCanvasClass & canvas, float x, float y, float w);
		void Row_Hover(ShellCanvasClass & canvas, float x, float y, float w, float height, bool hover);
		float GroupEnd = 0.0f;		// the bottom of the rows of the group being drawn (Group)
		void Row_Slider(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, float fraction, int setting, char const * value, bool enabled = true, float height = 100.0f);
		void Row_Toggle(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, bool on, int setting, char const * chip = nullptr, bool enabled = true, float height = 100.0f);
		void Row_Cycler(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, char const * value, int setting, bool enabled = true, float height = 100.0f);
		void Row_Cheat(ShellCanvasClass & canvas, float x, float & y, float w, CheatRowType const & row, bool on, bool enabled);
		void Row_Pointer(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, int section);
		void Draw_Access_Group(ShellCanvasClass & canvas, int group, float x, float & y, float w);
		void Change(int setting, int direction);
		void Set_Level(int setting, int level, bool feedback);
		bool Sample_Tick(DWORD now);
		AudioSample WheelSample = AUDIOSAMPLE_NONE;		// Waits for the wheel to rest.
		DWORD WheelTurned = 0;							// 0 until the pass after the turn.
		DWORD SampleDrawn = 0;
		void Apply_Mode(void);
		void Revert_Mode(void);

		bool InGame;
		bool Networked;
		uint64_t UpdateRevision = 0;
		uint64_t CutscenePackRevision = 0;
		int Speed;
		int InitialSpeed;
		int LatencyFudge;
		int InitialLatencyFudge;
		ShellCloudStatusClass Cloud;
		std::vector<int> Sections;
		int Section;
		std::vector<int> Modes;
		int ModeIndex;
		std::vector<ThemeType> Tracks;
		std::vector<ThemeType> AllTracks;
		bool PlaylistOpen;
		HoloRectType CompactPlayer;
		int PlaylistFilter;
		int PlaylistScroll;
		ShellRowScrollClass PlaylistBar;
		int PlaylistRows;
		bool SeekDragging;
		float SeekFraction;
		MusicTrace::Wave PlayerTrace{};
		ThemeType TraceTrack = THEME_NONE;
		DWORD TraceTick = 0;
		struct PlaylistRowType {
			ThemeType Theme;
			int Category;
		};
		void Rebuild_Tracks(void);
		std::vector<ThemeType> Filtered_Playlist_Tracks(void) const;
		std::vector<PlaylistRowType> Build_Playlist_Rows(void) const;
		void Set_Track_Enabled(ThemeType theme, bool on);
		void Draw_Player_Bar(ShellCanvasClass & canvas, float x, float y, float w, float h, bool compact);

		struct DevBenchRowType {
			enum KindType { SECTION, CONTRACT, SIM_HEADER, SIM_ROW, TEXT } Kind = TEXT;
			std::string Col1;
			std::string Col2;
			std::string Col3;
			std::string Col4;
			std::string Col5;
			std::string Col6;
			std::string Col7;
			bool Ok = true;
		};
		struct DevBenchLiveItemType {
			std::string Stage;
			std::string Name;
			bool Passed = true;
			double ElapsedMs = 0.0;
		};
		struct DevBenchAsyncState {
			std::mutex Mutex;
			std::atomic<bool> Cancel{false};
			std::atomic<bool> Done{false};
			int CompletedSteps = 0;
			int TotalSteps = 0;
			int ContractsDone = 0;
			int ContractsTotal = 0;
			int SimsDone = 0;
			int SimsTotal = 0;
			int PassedSoFar = 0;
			int FailedSoFar = 0;
			bool RunningCTest = false;
			std::string Stage;
			std::string CurrentItem;
			std::vector<DevBenchLiveItemType> LiveItems;
			DevSuite::Report Result;
		};
		bool DevBenchOpen;
		bool DevBenchHasReport;
		bool DevBenchCopied;
		bool DevBenchRunning;
		bool DevBenchRunningCTest;
		int DevBenchScroll;
		int DevBenchRows;
		int DevBenchRunCount;
		DWORD DevBenchRunStartTick;
		DWORD DevBenchCompleteTick;
		DWORD DevBenchLastDrawTick;
		std::string DevBenchTimestamp;
		DevSuite::Report DevBenchReport;
		std::shared_ptr<DevBenchAsyncState> DevBenchJob;
		std::thread DevBenchWorker;
		std::vector<DevBenchRowType> Build_Dev_Bench_Rows(void) const;
		void Run_Dev_Bench(bool run_ctest);
		void Run_Dev_Bench_Sync(bool run_ctest);
		void Stop_Dev_Bench(void);
		void Copy_Dev_Bench_Report(void);

		bool RepliesOpen;
		void Render_Replies(ShellCanvasClass & canvas);

		static int const EDIT_LOBBY_PORT = 2;
		static int const EDIT_MATCH_PORT = 3;
		static int const EDIT_REPLY = 10;
		int EditField;
		std::string EditText;
		void Commit_Edit(void);
		void Row_Edit(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, int field, std::string const & value);
		virtual bool Text_Active(void) const override {return(EditField != 0);}
		int Navigation_Page(void) const override {return(DevBenchOpen || Confirming ? 1 : 0);}
		HoloRectType Navigation_Region(void) const override
		{
			auto body = ShellScreenClass::Navigation_Region();
			body.X += 640.0f;
			body.W -= 640.0f;
			return body;
		}

		bool Confirming;
		DWORD ConfirmStart;
		int OldWidth;
		int OldHeight;
		std::string Status;
		int LastSecond;
		int AccessPage;
		int VideoPage;
		int AudioPage;

		// The Developer section's second page: the experimental zoom filters and their demo (Render_Dev_Zoom).
		int DevPage;
		void Render_Dev_Zoom(ShellCanvasClass & canvas, float cx, float c2, float cw);
		struct TabsType {
			int * Current = nullptr;
			std::vector<char const *> Labels;
		};
		TabsType Section_Tabs(void);
		void Draw_Section_Tabs(ShellCanvasClass & canvas, float x);

		// The preview pane beside the rows of Video and Interface (optionpreview.h).
		static int const VIDEO_PAGES = 3;
		OptionPreviewClass Preview;
		OptionPreview::Subject PreviewSubjects[VIDEO_PAGES] = {};	// per Video tab the setting last touched
		ShellTip::Box PreviewPane;		// where the page being shown has it, W 0 when it has none
		mutable ShellTip::Box TipBox;	// where the last tip was placed
		OptionPreview::Page Preview_Page(void) const;
		void Preview_Touch(int setting);
		void Draw_Preview(ShellCanvasClass & canvas);
		OptionPreviewClass::RouteType Preview_Route(void) const;
		void Pump_Preview(void);
		void Shoot_Dev_Zoom(char const * folder);
};


namespace {

// The display's modes take Windows a second or more to list on some drivers, so they are
// listed once, on a thread of their own, while the main menu is up.
std::shared_future<std::vector<int>> & Display_Mode_List(void)
{
	static std::shared_future<std::vector<int>> _list;
	return(_list);
}

}


OptionsScreenClass::OptionsScreenClass(bool ingame) :
	InGame(ingame),
	Networked(ingame && Session.Type != GAME_NORMAL && Session.Type != GAME_SKIRMISH),
	Speed(ingame ? Options.GameSpeed : Options_Own_Game_Speed()),
	InitialSpeed(Speed),
	LatencyFudge(std::clamp(Session.LatencyFudge, 0, 3)),
	InitialLatencyFudge(LatencyFudge),
	Sections(),
	Section(OPS_GAME),
	Modes(),
	ModeIndex(-1),
	Tracks(),
	AllTracks(),
	PlaylistOpen(false),
	PlaylistFilter(0),
	PlaylistScroll(0),
	PlaylistRows(10),
	SeekDragging(false),
	SeekFraction(0.0f),
	DevBenchOpen(false),
	DevBenchHasReport(false),
	DevBenchCopied(false),
	DevBenchRunning(false),
	DevBenchRunningCTest(false),
	DevBenchScroll(0),
	DevBenchRows(12),
	DevBenchRunCount(0),
	DevBenchRunStartTick(0),
	DevBenchCompleteTick(0),
	DevBenchLastDrawTick(0),
	DevBenchTimestamp(),
	DevBenchReport(),
	DevBenchJob(),
	DevBenchWorker(),
	RepliesOpen(false),
	EditField(0),
	EditText(),
	Confirming(false),
	ConfirmStart(0),
	OldWidth(0),
	OldHeight(0),
	Status(),
	LastSecond(-1),
	AccessPage(0),
	VideoPage(0),
	AudioPage(0),
	DevPage(0)
{
	DWORD started = GetTickCount();
	Cloud.Refresh();
	Shell_Prefetch_Display_Modes();
	Modes = Display_Mode_List().get();
	DWORD listed = GetTickCount();
	for (int index = 0; index + 1 < (int)Modes.size(); index += 2) {
		if (Modes[index] == Options.ScreenWidth && Modes[index + 1] == Options.ScreenHeight) {
			ModeIndex = index / 2;
		}
	}

	for (int theme = THEME_FIRST; theme < Theme.Max_Themes(); theme++) {
		if (Theme.Is_Available((ThemeType)theme)) {
			AllTracks.push_back((ThemeType)theme);
		}
	}
	Rebuild_Tracks();

	// Over a running game the display mode stays as it is, and the game shows through.
	CnCNet_Load_Settings();
	Xwis_Load_Settings();
	for (int section = 0; section < OPS_COUNT; section++) {
		if (section == OPS_DEVELOPER && !DevOptions.Enabled) continue;
		if (!(InGame && section == OPS_ONLINE)) {
			Sections.push_back(section);
		}
	}
	if (InGame) {
		Use_Backdrop(165);
		Use_MenuStudio_Skin();
	} else {
		// Out of a game it is drawn on the holotable when that is up (queue/w2/holopages-2520.md).
		Use_Holotable();
	}
	{
		ShellThemeMode const cur = HoloShellClass::Get().Scheme_Theme();
		AutoThemeSide = (cur == SHELL_THEME_NOD) ? 3 : ((cur == SHELL_THEME_GDI) ? 2 : 0);
	}
	DebugString("Shell options: display modes %u ms, the rest %u ms\n", (unsigned)(listed - started), (unsigned)(GetTickCount() - listed));
}


OptionsScreenClass::~OptionsScreenClass(void)
{
	Audio_Sample_Stop();
	Stop_Dev_Bench();
}


void OptionsScreenClass::Rebuild_Tracks(void)
{
	Tracks.clear();
	for (ThemeType theme : AllTracks) {
		if (Theme.Is_Enabled(theme)) {
			Tracks.push_back(theme);
		}
	}
}


static bool Is_Renegade_Base(char const * base)
{
	if (!base) return(false);
	static char const * const ren[] = {
		"COMMANDO", "GOTAPRES", "SNIPER", "ACTONINS", "STOMP",
		"ONYOURFT", "SNEAKATK", "MOVEIT", "DOGFIGHT", "PACKIRON",
		"INDAMB", "BEACH", "AMMOCLIP", "LINEFIRE", "MECHMAN",
		"RENMENU", "JUNGLE", "SAKURA", "STOPTHEM", "DEFUNKT"
	};
	for (char const * name : ren) {
		if (stricmp(base, name) == 0) return(true);
	}
	return(false);
}


static int Playlist_Category(ThemeType theme)
{
	char const * base = Theme.Base_Name(theme);
	char const * full = Theme.Full_Name(theme);
	if (full && strstr(full, "(FKTS)") != nullptr) return(4);
	if (Is_Renegade_Base(base)) return(1);
	if (base && (strnicmp(base, "TDR_", 4) == 0 || strnicmp(base, "TDB_", 4) == 0)) return(2);
	if (base && (strnicmp(base, "RAR_", 4) == 0 || strnicmp(base, "RAB_", 4) == 0)) return(3);
	return(0);
}


std::vector<ThemeType> OptionsScreenClass::Filtered_Playlist_Tracks(void) const
{
	std::vector<ThemeType> out;
	for (ThemeType theme : AllTracks) {
		if (PlaylistFilter == 0 || Playlist_Category(theme) == PlaylistFilter - 1) {
			out.push_back(theme);
		}
	}
	return(out);
}


std::vector<OptionsScreenClass::PlaylistRowType> OptionsScreenClass::Build_Playlist_Rows(void) const
{
	std::vector<PlaylistRowType> rows;
	int first_cat = (PlaylistFilter == 0) ? 0 : (PlaylistFilter - 1);
	int last_cat = (PlaylistFilter == 0) ? 4 : (PlaylistFilter - 1);
	for (int cat = first_cat; cat <= last_cat; cat++) {
		std::vector<ThemeType> bucket;
		for (ThemeType theme : AllTracks) {
			if (Playlist_Category(theme) == cat) {
				bucket.push_back(theme);
			}
		}
		if (bucket.empty()) continue;
		rows.push_back({THEME_NONE, cat});
		for (ThemeType theme : bucket) {
			rows.push_back({theme, cat});
		}
	}
	return(rows);
}


static char const * Playlist_Artist(ThemeType theme)
{
	int cat = Playlist_Category(theme);
	if (cat == 4) return("Frank Klepacki & The Tiberian Sons");
	if (cat == 0) {
		char const * base = Theme.Base_Name(theme);
		static char const * const mendelson_solo[] = {
			"PHAROTEK", "LONETROP", "SCOUT", "GLOOM", "HEROISM", "DEFENSE"
		};
		static char const * const both[] = {
			"FLURRY", "MUTANTS", "DUSKHOUR"
		};
		if (base) {
			for (char const * m : mendelson_solo) {
				if (stricmp(base, m) == 0) return("Jarrid Mendelson");
			}
			for (char const * b : both) {
				if (stricmp(base, b) == 0) return("Frank Klepacki & Jarrid Mendelson");
			}
		}
	}
	return("Frank Klepacki");
}


static char const * Playlist_Extra_Tag(ThemeType theme)
{
	int cat = Playlist_Category(theme);
	if (cat == 4) return("METAL / ROCK");

	char const * base = Theme.Base_Name(theme);
	if (!base) return("");

	static char const * const cs_tracks[] = {
		"RAR_BOG", "RAR_FLOATING", "RAR_GLOOM", "RAR_GROUNDWIRE",
		"RAR_RUNNING_PIPES", "RAR_THE_SEARCH", "RAR_TRACTION", "RAR_WASTELAND"
	};
	static char const * const am_tracks[] = {
		"RAR_ARAZOID", "RAR_BACKSTAB", "RAR_CHAOS", "RAR_SHUT_IT",
		"RAR_THE_SECOND_HAND", "RAR_UNDER_THOUGHTS", "RAR_VOICE_RHYTHM_2"
	};
	for (char const * s : cs_tracks) {
		if (stricmp(base, s) == 0) return("COUNTERSTRIKE");
	}
	for (char const * s : am_tracks) {
		if (stricmp(base, s) == 0) return("AFTERMATH");
	}
	if (stricmp(base, "INTRO") == 0 || stricmp(base, "RENMENU") == 0 ||
		stricmp(base, "TDR_INTRO_MENU") == 0 || stricmp(base, "RAR_INTRO_MENU") == 0) {
		return("MENU");
	}
	if (stricmp(base, "SCORE") == 0 || stricmp(base, "MAPS") == 0 ||
		stricmp(base, "TDR_GDI_MAP_THEME") == 0 || stricmp(base, "TDR_NOD_MAP_THEME") == 0 ||
		stricmp(base, "TDR_NOD_SCORE") == 0 || stricmp(base, "RAR_MAP_THEME") == 0) {
		return("SCORE / MAP");
	}
	if (cat == 0) {
		if (stricmp(base, "STORM") == 0) return("ION STORM");
		if (stricmp(base, "MADRAP") == 0) return("HIP-HOP");
		static char const * const ambient[] = {
			"PHAROTEK", "LONETROP", "SCOUT", "GLOOM", "HEROISM", "DEFENSE",
			"FLURRY", "MUTANTS", "DUSKHOUR"
		};
		for (char const * s : ambient) {
			if (stricmp(base, s) == 0) return("AMBIENT / ELEC");
		}
		return("INDUSTRIAL");
	}
	if (cat == 1) {
		if (stricmp(base, "INDAMB") == 0) return("AMBIENT");
		return("INDUSTRIAL ROCK");
	}
	if (cat == 2) {
		if (stricmp(base, "TDR_RIDE_OF_THE_VALKYRIES") == 0) return("ORCHESTRAL");
		if (stricmp(base, "TDR_CC_80S_MIX") == 0) return("80S / SYNTH");
		return("INDUSTRIAL");
	}
	if (cat == 3) {
		if (stricmp(base, "RAR_HELL_MARCH") == 0 || stricmp(base, "RAR_CRUSH") == 0 ||
			stricmp(base, "RAR_WORKMEN") == 0 || stricmp(base, "RAR_BIG_FOOT") == 0) {
			return("INDUSTRIAL METAL");
		}
		return("INDUSTRIAL");
	}
	return("");
}


static std::string Format_Playlist_Title(ThemeType theme, std::string & tag_out)
{
	std::string name = Theme.Full_Name(theme) ? Theme.Full_Name(theme) : "";
	tag_out.clear();
	if (name.rfind("TD: ", 0) == 0 || name.rfind("RA: ", 0) == 0) {
		name.erase(0, 4);
	}
	size_t fkts_pos = name.rfind(" (FKTS)");
	if (fkts_pos != std::string::npos) {
		name.erase(fkts_pos, 7);
		tag_out = "FKTS";
		return(name);
	}
	size_t lp = name.rfind(" (");
	if (lp != std::string::npos && !name.empty() && name.back() == ')') {
		tag_out = name.substr(lp + 2, name.size() - lp - 3);
		name.erase(lp);
	}
	return(name);
}


void OptionsScreenClass::Set_Track_Enabled(ThemeType theme, bool on)
{
	Options.Set_Theme_Enabled(Theme.Base_Name(theme), on);
	Theme.Set_Enabled(theme, on);
	Rebuild_Tracks();
	if (!on && Theme.What_Is_Playing() == theme) {
		if (Theme.Is_Player_Paused()) {
			Theme.Stop();
			return;
		}
		ThemeType next = Theme.Next_Song(theme);
		if (next != THEME_NONE) {
			Theme.Play_Song(next);
		} else {
			Theme.Stop(true);
		}
	}
}


static std::string Format_Playlist_Title(ThemeType theme, std::string & tag_out);
static char const * Playlist_Artist(ThemeType theme);


static bool Player_Available(void)
{
	return(Audio_Available() && Options.ScoreVolume > 0.0f && !Theme.Is_Low_Power_Hold() &&
		(!Theme.Is_Suspended() || Theme.Is_Player_Paused()));
}


static void Draw_Seek_Wave(ShellCanvasClass & canvas, float x, float y, float w, float h, float progress, bool loaded, bool hover,
	ShellThemeMode theme, MusicTrace::Wave const & trace)
{
	using ShellSkin::Blend;
	HoloPaletteType const & pal = Holo_Palette_For(theme);
	unsigned const tint = theme == SHELL_THEME_UNASSIGNED ? 0xFF4D27 : pal.WashInk;
	unsigned const signal = theme == SHELL_THEME_UNASSIGNED ? 0xFF986Eu : pal.Signal;
	unsigned const core = Blend(signal, pal.White, 185);
	float const inset = 15.0f;
	float const head = x + 2.0f + std::clamp(progress, 0.0f, 1.0f) * (w - 4.0f);
	canvas.Fill_Linear_Gradient(x, y, w, h, Blend(pal.Page, tint, 63), 255, Blend(pal.Page, tint, 116), 255, true);
	canvas.Fill_Linear_Gradient(x, y, w, h * 0.5f, tint, 0, tint, 42, true);
	canvas.Fill_Linear_Gradient(x, y + h * 0.5f, w, h * 0.5f, tint, 42, tint, 0, true);
	canvas.Frame(x, y, w, h, 2.0f, signal, hover ? 240 : 126);
	canvas.Fill(x + 2.0f, y + 2.0f, w - 4.0f, 4.0f, pal.Page, 132);

	constexpr int LAST = MusicTrace::VISIBLE - 1;
	constexpr int STEPS = LAST * 3;
	auto const smooth = MusicTrace::Contour(trace);
	float line[(STEPS + 1) * 2];
	for (int i = 0; i <= STEPS; i++) {
		float const u = i / (float)STEPS;
		int const k = i / 3;
		float const t = (i % 3) / 3.0f;
		float const a = smooth[std::max(k - 1, 0)], b = smooth[k], c = smooth[std::min(k + 1, LAST)];
		float const sample = b + 0.5f * ((a - b) * (1.0f - t) * (1.0f - t) + (c - b) * t * t);
		line[2 * i] = x + inset + u * (w - 2.0f * inset);
		line[2 * i + 1] = y + h * (0.50f - 0.32f * sample);
	}
	canvas.Polyline(line, STEPS + 1, 23.0f, tint, 40, false, true);
	canvas.Polyline(line, STEPS + 1, 13.0f, signal, 70, false, true);
	canvas.Polyline(line, STEPS + 1, 6.0f, signal, 210, false, true);
	canvas.Polyline(line, STEPS + 1, 3.0f, core, hover ? 230 : 155, false, true);
	if (loaded) {
		float const tail = std::min(124.0f, head - x - 2.0f);
		if (head > x + 2.0f) {
			canvas.Fill(x + 2.0f, y + 2.0f, head - x - 2.0f, h - 4.0f, signal, 30);
			canvas.Fill_Linear_Gradient(head - tail, y + 2.0f, tail, h - 4.0f, signal, 0, signal, hover ? 112 : 80, false);
		}
		if (head < x + w - 2.0f) canvas.Fill(head, y + 2.0f, x + w - 2.0f - head, h - 4.0f, pal.Page, 116);
		canvas.Fill(head - 2.0f, y + 2.0f, 4.0f, h - 4.0f, core, hover ? 255 : 210);
	}
}


void OptionsScreenClass::Draw_Player_Bar(ShellCanvasClass & canvas, float x, float y, float w, float h, bool compact)
{
	ThemeType const current = Theme.What_Is_Playing();
	bool const paused = Theme.Is_Player_Paused();
	bool const playing = Theme.Still_Playing();
	bool const loaded = Theme.Is_Available(current) && (playing || paused);
	bool const enabled = Player_Available() && (loaded || !AllTracks.empty());
	auto const & pool = Tracks.empty() ? AllTracks : Tracks;
	ThemeType const track = loaded ? current : pool.empty() ? THEME_NONE : pool.front();
	int const duration = Theme.Track_Length(track);
	bool const seekable = loaded && enabled && duration > 0;
	bool const dragging = seekable && SeekDragging;
	float const progress = dragging ? SeekFraction : loaded ? Theme.Play_Progress() : 0.0f;
	int const elapsed = dragging ? (int)(duration * progress) : loaded ? Theme.Play_Elapsed_Seconds() : 0;
	bool const hover = seekable && (Is_Hover(OP_PLAYLIST_SEEK, current) || dragging);

	Shell_Quiet_Ground(canvas, x, y, w, h);
	float const left = x + 24.0f;
	float const right = x + w - 24.0f;
	float const control = 72.0f;
	float const pitch = control + 12.0f;
	float const controls = right - 4.0f * pitch - control;
	float const meta_w = compact ? controls - left - 32.0f : 510.0f;
	float const top = compact ? y + 12.0f : y + (h - 116.0f) * 0.5f;
	char const * state = "READY";
	if (!Audio_Available()) state = "NO AUDIO DEVICE";
	else if (Options.ScoreVolume <= 0.0f) state = "MUTED";
	else if (!enabled) state = "UNAVAILABLE";
	else if (dragging) state = "SEEKING";
	else if (paused) state = "PAUSED";
	else if (playing) state = "NOW PLAYING";
	ShellThemeMode const theme = Holo_Page_Theme();
	unsigned const signal = Shell_Highlight(canvas);
	unsigned const accent = enabled ? signal : SHELL_SOFT;
	canvas.Ellipse(left + 7.0f, top + 14.0f, 6.0f, 6.0f, accent);
	canvas.Text(left + 26.0f, top, state, SHELL_FONT_MONO, 22.0f, accent, SHELL_ALIGN_LEFT, 0.12f);
	if (track != THEME_NONE) {
		std::string tag;
		std::string const title = Format_Playlist_Title(track, tag);
		Marquee(canvas, left, top + 30.0f, meta_w, title.c_str(), SHELL_FONT_BODY_BOLD, 35.0f, SHELL_WHITE);
		Marquee(canvas, left, top + 76.0f, meta_w, Playlist_Artist(track), SHELL_FONT_BODY, 26.0f, SHELL_SOFT);
	} else {
		canvas.Text(left, top + 38.0f, "No tracks available", SHELL_FONT_BODY, 32.0f, SHELL_SOFT);
	}
	if (duration > 0) {
		char time[64];
		snprintf(time, sizeof(time), "%d:%02d / %d:%02d", elapsed / 60, elapsed % 60, duration / 60, duration % 60);
		Digits(canvas, right, top, time, SHELL_FONT_MONO, 26.0f, dragging ? signal : SHELL_WHITE, SHELL_ALIGN_RIGHT, 0.04f);
	}

	float const wx = compact ? left : left + meta_w + 24.0f;
	float const wy = compact ? y + 138.0f : y + 18.0f;
	float const ww = (compact ? right : controls - 24.0f) - wx;
	float const wh = y + h - wy - 18.0f;
	if (!enabled || !loaded || AccessOptions.ReduceFlashes != ACCESS_FLASHES_FULL) {
		PlayerTrace = {};
		TraceTrack = THEME_NONE;
	} else if (paused) {
		// Freeze the last trace. Resume requests fresh data even for a brief pause.
		TraceTrack = THEME_NONE;
	} else {
		DWORD const now = GetTickCount();
		bool const restart = TraceTrack != current || now - TraceTick >= 2000;
		if (AudioEngine::Poll_Music_Trace(PlayerTrace, restart) || restart) TraceTick = now;
		else if (now - TraceTick >= 250) PlayerTrace = {};
		TraceTrack = current;
	}
	Draw_Seek_Wave(canvas, wx, wy, ww, wh, progress, seekable, hover, theme, PlayerTrace);
	if (seekable) {
		Hit(wx, wy, ww, wh, OP_PLAYLIST_SEEK, current, SHELL_HIT_DRAG);
		Tip(wx, wy, ww, wh, "Click or drag to seek. Release to set the position.");
	}

	float const cy = top + 77.0f;
	auto button = [&](int slot, int id, bool on, bool available, char const * tip) {
		float const bx = controls + slot * pitch;
		float const by = cy - control * 0.5f;
		bool const over = available && Is_Hover(id, 0);
		bool const primary = id == OP_PLAYLIST_PLAYPAUSE;
		if (available) Hit(bx, by, control, control, id, 0, SHELL_HIT_BUTTON);
		Tip(bx, by, control, control, tip);
		if (!available) return(SHELL_MUTED);
		if (over || primary || on) {
			auto const mark = Shell_Focus(canvas, bx, by, control, control, ShellFocusPaletteType(), true);
			if (over && (on || primary)) canvas.Fill(bx, by, control, control, signal, ShellSkin::FOCUS_TINT_ALPHA);
			return(Holo_Drawing(canvas) && !over ? signal : mark.Ink);
		}
		return(SHELL_WHITE);
	};
	auto arrow = [&](float cx, float center, float width, float half, unsigned ink) {
		float const vertices[] = {cx - width, center - half, cx + width, center, cx - width, center + half};
		canvas.Polygon(vertices, 3, ink);
	};

	float cx = controls + control * 0.5f;
	unsigned ink = button(0, OP_PLAYLIST_SHUFFLE, Options.IsScoreShuffle, true, Options.IsScoreShuffle ? "Shuffle on" : "Shuffle off");
	for (int sign : {-1, 1}) {
		float const dy = sign * 13.0f;
		float const path[] = {cx - 22, cy - dy, cx - 14, cy - dy, cx + 8, cy + dy, cx + 15, cy + dy};
		canvas.Polyline(path, 4, 4.0f, ink);
		arrow(cx + 19, cy + dy, 6.0f, 8.0f, ink);
	}

	cx += pitch;
	ink = button(1, OP_PLAYLIST_PREV, false, enabled, "Previous track");
	canvas.Fill(cx - 15, cy - 15, 5, 30, ink);
	arrow(cx + 4, cy, -11.0f, 15.0f, ink);

	cx += pitch;
	ink = button(2, OP_PLAYLIST_PLAYPAUSE, false, enabled, paused ? "Resume (Space)" : playing ? "Pause (Space)" : "Play (Space)");
	if (playing) {
		canvas.Fill(cx - 12, cy - 16, 8, 32, ink);
		canvas.Fill(cx + 4, cy - 16, 8, 32, ink);
	} else {
		arrow(cx + 3, cy, 13.0f, 17.0f, ink);
	}

	cx += pitch;
	ink = button(3, OP_PLAYLIST_NEXT, false, enabled, "Next track");
	arrow(cx - 4, cy, 11.0f, 15.0f, ink);
	canvas.Fill(cx + 10, cy - 15, 5, 30, ink);

	cx += pitch;
	int const repeat = Options.ScoreRepeatMode;
	ink = button(4, OP_PLAYLIST_REPEAT, repeat != THEME_REPEAT_OFF, true,
		repeat == THEME_REPEAT_ONE ? "Repeat one track" : repeat == THEME_REPEAT_ALL ? "Repeat playlist" : "Repeat off");
	for (int sign : {-1, 1}) {
		float const dx = sign * 19.0f;
		float const dy = sign * 14.0f;
		float const path[] = {cx - dx, cy + dy * 0.4f, cx - dx, cy - dy, cx + dx * 0.5f, cy - dy};
		canvas.Polyline(path, 3, 4.0f, ink);
		arrow(cx + dx * 0.65f, cy - dy, sign * 6.0f, 8.0f, ink);
	}
	if (repeat == THEME_REPEAT_ONE) canvas.Text(cx, cy - 12, "1", SHELL_FONT_MONO, 19.0f, ink, SHELL_ALIGN_CENTER);
}


/// <summary>
/// Puts the game speed into effect. In a network game the change is sent to every machine as
/// an event, the way the game controls dialog does it.
/// </summary>
void OptionsScreenClass::Commit(void)
{
	// Another player may have changed the delay while this page was open; only a change made here is sent.
	if (Networked && PlayerPtr != NULL && !PlayerPtr->IsObserver && LatencyFudge != InitialLatencyFudge && LatencyFudge != Session.LatencyFudge) {
		OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::LATENCYFUDGE, LatencyFudge));
		DebugString("LATENCYFUDGE event created - %d\n", LatencyFudge);
	}
	if (Speed == InitialSpeed) {
		return;
	}
	if (Networked) {
		if (PlayerPtr != NULL && Speed != Options.GameSpeed) {
			OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::GAMESPEED, Speed));
		}
	} else if (InGame && Session.Type == GAME_SKIRMISH && !Session.IsWDT) {
		Options.GameSpeed = Speed;
		Session.Options.GameSpeed = Speed;
	} else {
		Options_Set_Own_Game_Speed(Speed);
		Options.GameSpeed = Speed;
		if (InGame && Session.IsWDT) {
			Session.Options.GameSpeed = Speed;
		}
	}
	InitialSpeed = Speed;
}


/// A setting's hover text over its whole row.
void OptionsScreenClass::Row_Tip(float x, float y, float w, char const * text, float height)
{
	Tip(x + 32.0f, y, w - 64.0f, height, text);
}


// Place option tooltips right next to the hovered row, clamped to the row's column so left-column tips never overlap the right column.
void OptionsScreenClass::Place_Tip(ShellTipType const & tip, float w, float h, float bw, float bh, float & x, float & y) const
{
	(void)bh;
	float const footer = SHELL_FOOT_Y - 12.0f;
	float const lo = std::max(96.0f, tip.X);
	float const hi = (w <= tip.W) ? std::max(lo, tip.X + tip.W - w) : std::max(96.0f, bw - w - 96.0f);
	x = std::clamp(MouseX + 24.0f, lo, hi);
	y = tip.Y + tip.H + 10.0f;
	if (y + h > footer) {
		y = std::max(96.0f, tip.Y - h - 10.0f);
	}
	TipBox = {x, y, w, h};
}


float OptionsScreenClass::Group(ShellCanvasClass & canvas, float x, float y, float w, char const * code, char const * title, unsigned bar, int rows, float row_height)
{
	float h = 70.0f + 24.0f + rows * row_height;
	Kept.push_back({x, y, w, h});
	Panel(canvas, x, y, w, h);
	GroupEnd = y + h - 16.0f;
	return(Panel_Head(canvas, x, y, w, code, title, bar) + 8.0f);
}


// The line under a row; none is drawn under a group's last row.
void OptionsScreenClass::Row_Rule(ShellCanvasClass & canvas, float x, float y, float w)
{
	if (y > GroupEnd - 6.0f) return;
	Shell_Row_Rule(canvas, x, y, w);
}


// The ground of the row under the pointer.
void OptionsScreenClass::Row_Hover(ShellCanvasClass & canvas, float x, float y, float w, float height, bool hover)
{
	if (hover) {
		Shell_Quiet_Ground(canvas, x, y - 1.0f, w, height);
	}
}


float OptionsScreenClass::Row(ShellCanvasClass & canvas, float x, float y, float w, char const * label)
{
	canvas.Text(x + 32.0f, y + 30.0f, label, SHELL_FONT_BODY, 30.0f, SHELL_WHITE);
	return(y);
}


void OptionsScreenClass::Row_Slider(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, float fraction, int setting, char const * value, bool enabled, float height)
{
	Row_Hover(canvas, x, y, w, height, enabled && Is_Hover(OP_SETTING, setting));
	Row(canvas, x, y + (height - 100.0f) * 0.5f, w, label);
	Row_Tip(x, y, w, Option_Tip(setting), height);
	float sx = x + 520.0f;
	float sw = w - 520.0f - 240.0f;
	Slider(canvas, sx, y + height * 0.5f, sw, fraction, OP_SETTING, setting, enabled, Audio_Sample_Level(Setting_Sample(setting)));
	canvas.Text(x + w - 32.0f, y + height * 0.5f - 18.0f, value, SHELL_FONT_MONO, 26.0f, enabled ? SHELL_WHITE : SHELL_RULE2, SHELL_ALIGN_RIGHT);
	Row_Rule(canvas, x + 32.0f, y + height - 2.0f, w - 64.0f);
	y += height;
}


void OptionsScreenClass::Row_Toggle(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, bool on, int setting, char const * chip, bool enabled, float height)
{
	Row_Hover(canvas, x, y, w, height, enabled && Is_Hover(OP_SETTING, setting));
	Row(canvas, x, y + (height - 100.0f) * 0.5f, w, label);
	Row_Tip(x, y, w, Option_Tip(setting), height);
	if (chip != nullptr) {
		float cw = canvas.Measure(chip, SHELL_FONT_MONO, 20.0f, 0.12f) + 28.0f;
		float cx = x + w - 32.0f - 96.0f - 140.0f - cw;
		canvas.Text(cx + 14.0f, y + height * 0.5f - 12.0f, chip, SHELL_FONT_MONO, 20.0f, Shell_Highlight(canvas), SHELL_ALIGN_LEFT, 0.12f);
	}
	Toggle(canvas, x + w - 32.0f - 96.0f, y + (height - 48.0f) * 0.5f, on, OP_SETTING, setting, enabled);
	Row_Rule(canvas, x + 32.0f, y + height - 2.0f, w - 64.0f);
	y += height;
}


void OptionsScreenClass::Row_Cycler(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, char const * value, int setting, bool enabled, float height)
{
	Row_Hover(canvas, x, y, w, height, enabled && Is_Hover(OP_SETTING, setting));
	Row(canvas, x, y + (height - 100.0f) * 0.5f, w, label);
	Row_Tip(x, y, w, Option_Tip(setting), height);
	Cycler(canvas, x + 520.0f, y + (height - 64.0f) * 0.5f, w - 520.0f - 32.0f, 64.0f, value, OP_SETTING, setting, enabled);
	Row_Rule(canvas, x + 32.0f, y + height - 2.0f, w - 64.0f);
	y += height;
}


// A cheat's toggle; what it does is the row's hover tip.
void OptionsScreenClass::Row_Cheat(ShellCanvasClass & canvas, float x, float & y, float w, CheatRowType const & row, bool on, bool enabled)
{
	Row_Hover(canvas, x, y, w, 100.0f, enabled && Is_Hover(OP_SETTING, row.Setting));
	canvas.Text(x + 32.0f, y + 30.0f, row.Label, SHELL_FONT_BODY, 30.0f, enabled || on ? SHELL_WHITE : SHELL_MUTED);
	Row_Tip(x, y, w, (std::string(row.Note) + (InGame ? ". Set from the main menu before a match." : ". Counts from your next skirmish or mission, which is then unrated.")).c_str());
	Toggle(canvas, x + w - 32.0f - 96.0f, y + 26.0f, on, OP_SETTING, row.Setting, enabled);
	Row_Rule(canvas, x + 32.0f, y + 98.0f, w - 64.0f);
	y += 100.0f;
}


// A setting that lives on another page: the button goes there.
void OptionsScreenClass::Row_Pointer(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, int section)
{
	Row(canvas, x, y, w, label);
	Row_Tip(x, y, w, "This setting is on the Interface page. The button takes you there.");
	Button(canvas, x + w - 32.0f - 360.0f, y + 18.0f, 360.0f, 64.0f, OptionPageNames[section], OP_NAV, section, false);
	Row_Rule(canvas, x + 32.0f, y + 98.0f, w - 64.0f);
	y += 100.0f;
}


// A value typed in place: clicking the box starts typing, Enter keeps it and Escape drops it.
void OptionsScreenClass::Row_Edit(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, int field, std::string const & value)
{
	Row(canvas, x, y, w, label);
	Row_Tip(x, y, w, field == EDIT_LOBBY_PORT ? "Network port for finding games on the local network. Everyone must use the same one."
		: "Network port your local matches run on. It must differ from the lobby port.");
	bool editing = EditField == field;
	bool hover = Is_Hover(OP_EDIT, field);
	float bw = 520.0f;
	float bx = x + w - 32.0f - bw;
	Shell_Entry_Ground(canvas, bx, y + 18.0f, bw, 64.0f, editing, hover);
	std::string shown = editing ? EditText : (value.empty() ? std::string("Not set") : value);
	float tw = canvas.Text(bx + 24.0f, y + 32.0f, shown.c_str(), SHELL_FONT_MONO, 28.0f, value.empty() && !editing ? SHELL_MUTED : SHELL_WHITE);
	if (editing && (GetTickCount() / 500) % 2 == 0) {
		canvas.Fill(bx + 28.0f + tw, y + 30.0f, 3.0f, 40.0f, Shell_Highlight(canvas));
	}
	if (!editing) {
		Icon(canvas, SHELL_ICON_EDIT, bx + bw - 34.0f, y + 50.0f, 14.0f, hover ? SHELL_WHITE : SHELL_MUTED);
	}
	Hit(bx, y + 18.0f, bw, 64.0f, OP_EDIT, field, SHELL_HIT_BUTTON);
	Row_Rule(canvas, x + 32.0f, y + 98.0f, w - 64.0f);
	y += 100.0f;
}


/// <summary>
/// Draws one group's rows on the Accessibility page. The rows must come to exactly the row
/// count Access_Group_Rows gives the group.
/// </summary>
void OptionsScreenClass::Draw_Access_Group(ShellCanvasClass & canvas, int group, float x, float & y, float w)
{
	char buffer[32];
	switch (group) {
		case AG_VISION: {
			char const * cursor = "Auto";
			if (Options.CursorScale > 0) {
				snprintf(buffer, sizeof(buffer), "%dx", std::min(Options.CursorScale, 8));
				cursor = buffer;
			}
			Row_Cycler(canvas, x, y, w, "Cursor size", cursor, OS_ACCESS_CURSOR);
			Row_Pointer(canvas, x, y, w, "Health bars", OPS_INTERFACE);
			Row_Pointer(canvas, x, y, w, "HUD colours", OPS_INTERFACE);
			Row_Toggle(canvas, x, y, w, "Message text background", Options.TextBackgroundColor != 0, OS_ACCESS_TEXTBG);
			break;
		}

		case AG_CAPTIONS: {
			static char const * const sizes[] = {"Small", "Medium", "Large", "Extra large"};
			static char const * const speakers[] = {"Names and colour", "Names", "Off"};
			Row_Toggle(canvas, x, y, w, "Cutscene captions", AccessOptions.CutsceneCaptions, OS_ACCESS_CAPTION_CUTSCENE);
			Row_Toggle(canvas, x, y, w, "Announcer captions", AccessOptions.AnnouncerCaptions, OS_ACCESS_CAPTION_ANNOUNCER);
			Row_Cycler(canvas, x, y, w, "Caption size", sizes[std::clamp(AccessOptions.CaptionSize, 0, 3)], OS_ACCESS_CAPTION_SIZE);
			snprintf(buffer, sizeof(buffer), "%d%%", std::clamp(AccessOptions.CaptionBackground, 0, 100));
			Row_Slider(canvas, x, y, w, "Caption background", std::clamp(AccessOptions.CaptionBackground, 0, 100) / 100.0f, OS_ACCESS_CAPTION_BG, buffer);
			Row_Cycler(canvas, x, y, w, "Speaker names", speakers[std::clamp(AccessOptions.CaptionSpeakers, 0, 2)], OS_ACCESS_CAPTION_SPEAKERS);
			break;
		}

		case AG_MOTION: {
			Row_Cycler(canvas, x, y, w, "Reduce flashes", AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED ? "Reduced" : "Full", OS_ACCESS_FLASHES);
			Row_Toggle(canvas, x, y, w, "Screen shake", AccessOptions.ScreenShake, OS_ACCESS_SHAKE);
			Row_Toggle(canvas, x, y, w, "Menu video scanlines", Options.MenuScanlines, OS_ACCESS_SCANLINES);
			char const * stat = !Options.MenuNoise ? "Off" : (AccessOptions.MenuStaticReduced ? "Reduced" : "Full");
			Row_Cycler(canvas, x, y, w, "Menu video static", stat, OS_ACCESS_STATIC);
			break;
		}

		case AG_CHAT_SPEECH: {
			int const voices = Chat_Speech_Voice_Count();
			bool const speaks = voices != 0;
			bool const silent = voices > 0 && Chat_Speech_Resolved(nullptr)[0] == '\0';
			static char const * const from[] = {"Everyone", "Allies and private", "Private only"};
			Row_Toggle(canvas, x, y, w, "Read chat aloud", AccessOptions.ChatSpeech && speaks, OS_ACCESS_TTS, speaks && !silent ? nullptr : "NO VOICE", speaks);
			Row_Cycler(canvas, x, y, w, "Read from", from[std::clamp(AccessOptions.ChatSpeechFrom, 0, 2)], OS_ACCESS_TTS_FROM, speaks);
			Row_Toggle(canvas, x, y, w, "Read my own messages", AccessOptions.ChatSpeechOwn, OS_ACCESS_TTS_OWN, nullptr, speaks);
			Row_Toggle(canvas, x, y, w, "Say sender name", AccessOptions.ChatSpeechNames, OS_ACCESS_TTS_NAMES, nullptr, speaks);
			break;
		}

		case AG_CHAT_VOICE: {
			int const voices = Chat_Speech_Voice_Count();
			bool const speaks = voices != 0;
			bool can_pitch = false;
			std::string const resolved = Chat_Speech_Resolved(&can_pitch);
			std::string language = Chat_Speech_Language_Name();

			static char const * const engines[] = {"Automatic", "Piper", "Windows"};
			std::string engine = engines[std::clamp(AccessOptions.ChatEngine, 0, 2)];
			if (AccessOptions.ChatEngine == ACCESS_CHAT_ENGINE_PIPER && voices >= 0 && !Chat_Speech_Piper_Present()) {
				engine += " (not installed)";
			}
			Row_Cycler(canvas, x, y, w, "Engine", engine.c_str(), OS_ACCESS_TTS_ENGINE, speaks);

			std::string voice;
			bool named = false;
			if (voices < 0) {
				voice = "Looking for voices";
			} else if (voices == 0) {
				voice = "NO VOICE";
			} else if (Chat_Speech_Voice_Index(AccessOptions.ChatVoice) >= 0) {
				voice = Chat_Speech_Voice_Label(Chat_Speech_Voice_Index(AccessOptions.ChatVoice));
				named = true;
			} else {
				voice = resolved.empty() ? "Automatic " DOT " no voice in " + language : "Automatic " DOT " " + resolved;
			}
			Row_Cycler(canvas, x, y, w, "Voice", voice.c_str(), OS_ACCESS_TTS_VOICE, voices > 0);
			Row_Cycler(canvas, x, y, w, "Voice language", AccessOptions.ChatVoiceAllLanguages ? "All languages" : (language + " only").c_str(), OS_ACCESS_TTS_LANGUAGES, voices > 0);

			if (AccessOptions.ChatSpeechRate == 0) {
				snprintf(buffer, sizeof(buffer), "Normal");
			} else {
				snprintf(buffer, sizeof(buffer), "%+d", AccessOptions.ChatSpeechRate);
			}
			Row_Slider(canvas, x, y, w, "Speech rate", (AccessOptions.ChatSpeechRate + 10) / 20.0f, OS_ACCESS_TTS_RATE, buffer, speaks);

			bool const pitched = speaks && can_pitch;
			if (!can_pitch && voices > 0) {
				snprintf(buffer, sizeof(buffer), "Windows only");
			} else if (AccessOptions.ChatSpeechPitch == 0) {
				snprintf(buffer, sizeof(buffer), "Normal");
			} else {
				snprintf(buffer, sizeof(buffer), "%+d", AccessOptions.ChatSpeechPitch);
			}
			Row_Slider(canvas, x, y, w, "Speech pitch", (AccessOptions.ChatSpeechPitch + 10) / 20.0f, OS_ACCESS_TTS_PITCH, buffer, pitched);

			snprintf(buffer, sizeof(buffer), "%d%%", AccessOptions.ChatSpeechVolume);
			Row_Slider(canvas, x, y, w, "Speech volume", AccessOptions.ChatSpeechVolume / 100.0f, OS_ACCESS_TTS_VOLUME, buffer, speaks);

			// TEST speaks a sample with the settings above. The line beside it speaks up only when
			// that is not the voice the Voice row names (a chosen Piper voice after Piper stopped working).
			float const bw = 240.0f;
			Row(canvas, x, y, w, "Test voice");
			Row_Tip(x, y, w, Option_Tip(OS_ACCESS_TTS_TEST));
			std::string note;
			if (resolved.empty()) {
				if (voices > 0) note = "Try another engine or All languages";
			} else if (named && resolved != voice) {
				note = "Uses " + resolved;
			}
			Marquee(canvas, x + 520.0f, y + 36.0f, w - 520.0f - bw - 32.0f - 24.0f, note.c_str(), SHELL_FONT_MONO, 22.0f, resolved.empty() ? SHELL_AMBER : SHELL_MUTED);
			Button(canvas, x + w - 32.0f - bw, y + 18.0f, bw, 64.0f, "TEST", OP_SETTING, OS_ACCESS_TTS_TEST, false, voices > 0 && !resolved.empty());
			Row_Rule(canvas, x + 32.0f, y + 98.0f, w - 64.0f);
			y += 100.0f;
			break;
		}
	}
}


void OptionsScreenClass::Commit_Edit(void)
{
	int field = EditField;
	EditField = 0;
	if (field >= EDIT_REPLY) {
		QuickReplies.Set_Words(field - EDIT_REPLY, EditText);
		Options.Save_Settings();
		return;
	}
	CnCNetSettingsType & net = CnCNet_Settings();
	if (field == EDIT_LOBBY_PORT || field == EDIT_MATCH_PORT) {
		int port = atoi(EditText.c_str());
		if (port < 1024 || port > 65535) {
			Status = "PORTS RUN FROM 1024 TO 65535";
			return;
		}
		if ((field == EDIT_LOBBY_PORT && port == net.LanGamePort) || (field == EDIT_MATCH_PORT && port == net.LanLobbyPort)) {
			Status = "THE LOBBY AND MATCH PORTS MUST DIFFER";
			return;
		}
		(field == EDIT_LOBBY_PORT ? net.LanLobbyPort : net.LanGamePort) = port;
		CnCNet_Save_Settings();
	}
	Status.clear();
}


/// <summary>
/// The quick reply page over the options: each of the arch's eleven replies (quickreply.h) with its icon, which a click
/// changes, and its words, which are typed in place. Emptied words give the default back.
/// </summary>
void OptionsScreenClass::Render_Replies(ShellCanvasClass & canvas)
{
	Darken_Page(canvas, 170);
	float const rowh = 92.0f;
	float const bw = 1500.0f;
	float const bh = 70.0f + 24.0f + QUICK_REPLY_COUNT * rowh + 132.0f;
	float const bx = (SHELL_DESIGN_WIDTH - bw) / 2.0f;
	float const by = (SHELL_DESIGN_HEIGHT - bh) / 2.0f;
	Kept.push_back({bx, by, bw, bh});
	Hit(0.0f, 0.0f, (float)SHELL_DESIGN_WIDTH, (float)SHELL_DESIGN_HEIGHT, -2, 0);
	Modal_Backing(canvas, bx, by, bw, bh);
	Panel(canvas, bx, by, bw, bh);
	Panel_Head(canvas, bx, by, bw, "MSG", "QUICK REPLIES", SHELL_GREEN);

	float y = by + 70.0f + 24.0f;
	for (int index = 0; index < QUICK_REPLY_COUNT; index++, y += rowh) {
		QuickReplyType const & reply = QuickReplies.Reply[index];
		float const h = 72.0f;
		float const ix = bx + 36.0f;
		bool const over = Is_Hover(OP_REPLIES_ICON, index);
		Shell_Quiet_Ground(canvas, ix, y, 96.0f, h, over);
		Hud_Icon_Draw(canvas, HudIcon::Find(reply.Icon), ix + 48.0f, y + h / 2.0f, 2.3f, over ? SHELL_WHITE : Shell_Highlight(canvas));
		Hit(ix, y, 96.0f, h, OP_REPLIES_ICON, index, SHELL_HIT_BUTTON);
		Tip(ix, y, 96.0f, h, "Click: next icon. Right-click: the one before.");

		int const field = EDIT_REPLY + index;
		bool const editing = (EditField == field);
		bool const hover = Is_Hover(OP_EDIT, field);
		float const fx = ix + 116.0f;
		float const fw = bx + bw - 36.0f - fx;
		Shell_Entry_Ground(canvas, fx, y, fw, h, editing, hover);
		float const tw = canvas.Text(fx + 24.0f, y + 16.0f, editing ? EditText.c_str() : reply.Words, SHELL_FONT_BODY_BOLD, 32.0f, SHELL_WHITE);
		if (editing) {
			if ((GetTickCount() / 500) % 2 == 0) {
				canvas.Fill(fx + 28.0f + (EditText.empty() ? 0.0f : tw), y + 16.0f, 3.0f, 42.0f, SHELL_GREEN);
			}
		} else {
			Icon(canvas, SHELL_ICON_EDIT, fx + fw - 34.0f, y + h / 2.0f, 14.0f, hover ? SHELL_WHITE : SHELL_MUTED);
		}
		Hit(fx, y, fw, h, OP_EDIT, field, SHELL_HIT_BUTTON);
	}

	Button(canvas, bx + 36.0f, by + bh - 120.0f, 520.0f, 96.0f, "BACK TO DEFAULTS", OP_REPLIES_RESET, 0, false, !QuickReplies.Is_Default());
	Button(canvas, bx + bw - 36.0f - 440.0f, by + bh - 120.0f, 440.0f, 96.0f, "CLOSE", OP_REPLIES_CLOSE, 0, true);
}


static double Shell_Dev_Bench_Now_Ms(void * user)
{
	(void)user;
	return(static_cast<double>(Monotonic_Milliseconds()));
}


std::vector<OptionsScreenClass::DevBenchRowType> OptionsScreenClass::Build_Dev_Bench_Rows(void) const
{
	std::vector<DevBenchRowType> rows;
	if (!DevBenchHasReport) {
		return(rows);
	}

	char buf[256];
	struct CatEntry {
		char const * Key;
		char const * Title;
	};
	static CatEntry const categories[] = {
		{"LIGHT/VFX", "CONTRACT CHECKS : LIGHTING & VFX"},
		{"WEATHER", "CONTRACT CHECKS : WEATHER & ATMOSPHERE"},
		{"DENSITY", "CONTRACT CHECKS : UNIT DENSITY & CROWD"},
		{"MOVEMENT", "CONTRACT CHECKS : MOVEMENT"},
		{"NET/SYNC", "CONTRACT CHECKS : NET & SYNC"},
	};
	for (CatEntry const & cat : categories) {
		int cat_total = 0;
		int cat_passed = 0;
		for (DevSuite::ContractCheckResult const & c : DevBenchReport.Contracts) {
			if (c.Category == cat.Key) {
				cat_total++;
				if (c.Passed()) cat_passed++;
			}
		}
		if (cat_total == 0) continue;

		DevBenchRowType sec;
		sec.Kind = DevBenchRowType::SECTION;
		sec.Col1 = cat.Title;
		snprintf(buf, sizeof(buf), "%d / %d PASSED", cat_passed, cat_total);
		sec.Col2 = buf;
		sec.Ok = (cat_passed == cat_total);
		rows.push_back(sec);

		for (DevSuite::ContractCheckResult const & c : DevBenchReport.Contracts) {
			if (c.Category != cat.Key) continue;
			DevBenchRowType row;
			row.Kind = DevBenchRowType::CONTRACT;
			row.Col1 = c.Name;
			row.Col2 = c.Passed() ? "PASS" : "FAIL";
			snprintf(buf, sizeof(buf), "%d checks  %.1f ms", c.Assertions, c.ElapsedMs);
			row.Col3 = buf;
			row.Col4 = c.Detail;
			row.Ok = c.Passed();
			rows.push_back(row);
		}
	}

	if (!DevBenchReport.Simulations.empty()) {
		DevBenchRowType sec;
		sec.Kind = DevBenchRowType::SECTION;
		sec.Col1 = "NET / PING SIMULATION";
		snprintf(buf, sizeof(buf), "%d / %d PASSED", DevBenchReport.SimPassed, DevBenchReport.SimTotal);
		sec.Col2 = buf;
		sec.Ok = (DevBenchReport.SimPassed == DevBenchReport.SimTotal);
		rows.push_back(sec);

		DevBenchRowType hdr;
		hdr.Kind = DevBenchRowType::SIM_HEADER;
		hdr.Col1 = "SCENARIO";
		hdr.Col2 = "TARGET";
		hdr.Col3 = "AVG/P95 RTT";
		hdr.Col4 = "LOSS/RESEND";
		hdr.Col5 = "MAXAHEAD";
		hdr.Col6 = "STALL MS";
		hdr.Col7 = "RES";
		rows.push_back(hdr);

		for (NetBench::ScenarioMetrics const & s : DevBenchReport.Simulations) {
			DevBenchRowType row;
			row.Kind = DevBenchRowType::SIM_ROW;
			row.Col1 = s.Name;
			row.Col2 = s.TargetSummary;
			snprintf(buf, sizeof(buf), "%d / %d ms", s.AvgRttMs, s.P95RttMs);
			row.Col3 = buf;
			snprintf(buf, sizeof(buf), "%llu / %llu", (unsigned long long)s.DatagramsDropped, (unsigned long long)s.DatagramsResent);
			row.Col4 = buf;
			snprintf(buf, sizeof(buf), "%d->%d", s.MaxAheadPeak, s.MaxAheadEnd);
			row.Col5 = buf;
			snprintf(buf, sizeof(buf), "%llu ms", (unsigned long long)s.StallMs);
			row.Col6 = buf;
			row.Col7 = s.Passed ? "PASS" : "FAIL";
			row.Ok = s.Passed;
			rows.push_back(row);

			if (!s.Passed && !s.FailureDetail.empty()) {
				DevBenchRowType fail;
				fail.Kind = DevBenchRowType::TEXT;
				fail.Col1 = std::string("FAIL DETAIL: ") + s.FailureDetail;
				fail.Ok = false;
				rows.push_back(fail);
			}
		}
	}

	{
		DevBenchRowType sec;
		sec.Kind = DevBenchRowType::SECTION;
		sec.Col1 = "EXTERNAL CTEST";
		sec.Col2 = DevBenchReport.CTest.StatusLine;
		sec.Ok = (!DevBenchReport.CTest.Executed || DevBenchReport.CTest.Passed);
		rows.push_back(sec);

		if (!DevBenchReport.CTest.Executed) {
			DevBenchRowType line;
			line.Kind = DevBenchRowType::TEXT;
			line.Col1 = DevBenchReport.CTest.BuildTreeFound
				? "CMake build tree detected. Click RUN CTEST below to execute external suite."
				: "External CTest: not present (standalone runtime).";
			rows.push_back(line);
		} else if (!DevBenchReport.CTest.OutputTail.empty()) {
			std::string const & tail = DevBenchReport.CTest.OutputTail;
			size_t pos = 0;
			int lines_added = 0;
			while (pos < tail.size() && lines_added < 24) {
				size_t nl = tail.find('\n', pos);
				std::string sub = (nl == std::string::npos) ? tail.substr(pos) : tail.substr(pos, nl - pos);
				if (!sub.empty() && sub.back() == '\r') sub.pop_back();
				if (!sub.empty()) {
					DevBenchRowType line;
					line.Kind = DevBenchRowType::TEXT;
					line.Col1 = sub;
					line.Ok = DevBenchReport.CTest.Passed;
					rows.push_back(line);
					lines_added++;
				}
				if (nl == std::string::npos) break;
				pos = nl + 1;
			}
		}
	}

	if (!DevBenchReport.ReportFilePath.empty()) {
		DevBenchRowType sec;
		sec.Kind = DevBenchRowType::SECTION;
		sec.Col1 = "REPORT FILE";
		sec.Col2 = "WRITTEN";
		rows.push_back(sec);

		DevBenchRowType path_row;
		path_row.Kind = DevBenchRowType::TEXT;
		path_row.Col1 = DevBenchReport.ReportFilePath;
		rows.push_back(path_row);
	}

	return(rows);
}


static DWORD const DEVBENCH_MIN_VISUAL_MS = 350;
static DWORD const DEVBENCH_FLASH_MS = 2600;


static std::string Shell_Dev_Bench_Timestamp(void)
{
	SYSTEMTIME st{};
	GetLocalTime(&st);
	char buf[32];
	snprintf(buf, sizeof(buf), "%02u:%02u:%02u", st.wHour, st.wMinute, st.wSecond);
	return(std::string(buf));
}


void OptionsScreenClass::Stop_Dev_Bench(void)
{
	if (DevBenchJob) {
		DevBenchJob->Cancel.store(true, std::memory_order_relaxed);
	}
	if (DevBenchWorker.joinable()) {
		DevBenchWorker.join();
	}
	DevBenchRunning = false;
	DevBenchRunningCTest = false;
	DevBenchJob.reset();
}


void OptionsScreenClass::Run_Dev_Bench_Sync(bool run_ctest)
{
	Stop_Dev_Bench();
	DevSuite::RunConfig cfg;
	cfg.ProfileFilter = std::clamp(DevOptions.NetBenchProfile, 0, NetBench::PROFILE_COUNT);
	cfg.RunContracts = true;
	cfg.RunSimulations = true;
	cfg.RunExternalCTest = run_ctest;
	cfg.AllowExternalCTest = (Session.Type != GAME_IPX && Session.Type != GAME_INTERNET);
	cfg.WriteReportFile = true;
	cfg.LogToDebug = true;
	cfg.NowMs = Shell_Dev_Bench_Now_Ms;
	cfg.NowMsUser = nullptr;
	DevBenchReport = DevSuite::Run(cfg);
	DevBenchHasReport = true;
	DevBenchCopied = false;
	DevBenchScroll = 0;
	DevBenchOpen = true;
	DevBenchRunCount++;
	DevBenchTimestamp = Shell_Dev_Bench_Timestamp();
	DevBenchCompleteTick = 0;
	Status.clear();
}


void OptionsScreenClass::Run_Dev_Bench(bool run_ctest)
{
	if (DevBenchRunning) {
		DevBenchOpen = true;
		return;
	}
	Stop_Dev_Bench();

	int const profile_filter = std::clamp(DevOptions.NetBenchProfile, 0, NetBench::PROFILE_COUNT);
	bool const allow_ctest = (Session.Type != GAME_IPX && Session.Type != GAME_INTERNET);
	auto job = std::make_shared<DevBenchAsyncState>();
	job->Stage = "STARTING";
	job->CurrentItem = run_ctest ? "Preparing suite & external CTest..." : "Preparing contract checks & NetSim...";

	DevBenchJob = job;
	DevBenchRunning = true;
	DevBenchRunningCTest = run_ctest;
	DevBenchCopied = false;
	DevBenchScroll = 0;
	DevBenchOpen = true;
	DevBenchRunCount++;
	DevBenchRunStartTick = GetTickCount();
	DevBenchCompleteTick = 0;
	DevBenchLastDrawTick = 0;
	Status.clear();

	DevBenchWorker = std::thread([job, profile_filter, run_ctest, allow_ctest]() {
		DevSuite::RunConfig cfg;
		cfg.ProfileFilter = profile_filter;
		cfg.RunContracts = true;
		cfg.RunSimulations = true;
		cfg.RunExternalCTest = run_ctest;
		cfg.AllowExternalCTest = allow_ctest;
		cfg.WriteReportFile = true;
		cfg.LogToDebug = true;
		cfg.NowMs = Shell_Dev_Bench_Now_Ms;
		cfg.NowMsUser = nullptr;
		cfg.CancelFlag = &job->Cancel;
		cfg.ProgressUser = job.get();
		cfg.OnProgress = [](DevSuite::ProgressInfo const & info, void * user) {
			auto * state = static_cast<DevBenchAsyncState *>(user);
			std::lock_guard<std::mutex> lock(state->Mutex);
			state->CompletedSteps = info.CompletedSteps;
			state->TotalSteps = info.TotalSteps;
			state->ContractsDone = info.ContractsDone;
			state->ContractsTotal = info.ContractsTotal;
			state->SimsDone = info.SimsDone;
			state->SimsTotal = info.SimsTotal;
			state->PassedSoFar = info.PassedSoFar;
			state->FailedSoFar = info.FailedSoFar;
			state->RunningCTest = info.RunningCTest;
			state->Stage = info.Stage != nullptr ? info.Stage : "";
			state->CurrentItem = info.CurrentItem != nullptr ? info.CurrentItem : "";
			if (info.ItemFinished && info.CurrentItem != nullptr && info.CurrentItem[0] != '\0') {
				DevBenchLiveItemType item;
				item.Stage = state->Stage;
				item.Name = info.CurrentItem;
				item.Passed = info.ItemPassed;
				item.ElapsedMs = info.ItemElapsedMs;
				state->LiveItems.push_back(std::move(item));
			}
		};

		DevSuite::Report report = DevSuite::Run(cfg);
		{
			std::lock_guard<std::mutex> lock(job->Mutex);
			job->Result = std::move(report);
		}
		job->Done.store(true, std::memory_order_release);
	});
}


void OptionsScreenClass::Shoot_Dev(char const * folder)
{
	if (folder == nullptr || folder[0] == '\0') {
		return;
	}
	if (std::find(Sections.begin(), Sections.end(), (int)OPS_DEVELOPER) == Sections.end()) {
		Sections.push_back((int)OPS_DEVELOPER);
	}
	char path[MAX_PATH];
	// The Video page with the scale filter and the zoom's experimental filters.
	Section = OPS_VIDEO;
	VideoPage = 0;
	snprintf(path, sizeof(path), "%s/options_video_1920x1080.bmp", folder);
	Snapshot(path, 1920, 1080);
	Section = OPS_VIDEO;
	VideoPage = 1;
	snprintf(path, sizeof(path), "%s/options_video2_1920x1080.bmp", folder);
	Snapshot(path, 1920, 1080);
	VideoPage = 2;
	snprintf(path, sizeof(path), "%s/options_video3_1920x1080.bmp", folder);
	Snapshot(path, 1920, 1080);

	VideoPage = 0;

	Section = OPS_DEVELOPER;
	snprintf(path, sizeof(path), "%s/options_dev_1920x1080.bmp", folder);
	Snapshot(path, 1920, 1080);

	{
		auto preview_job = std::make_shared<DevBenchAsyncState>();
		preview_job->CompletedSteps = 34;
		preview_job->TotalSteps = 38;
		preview_job->ContractsDone = 32;
		preview_job->ContractsTotal = 32;
		preview_job->SimsDone = 2;
		preview_job->SimsTotal = 6;
		preview_job->PassedSoFar = 34;
		preview_job->FailedSoFar = 0;
		preview_job->Stage = "NET/PING SIM";
		preview_job->CurrentItem = "LOSSY_WAN";
		preview_job->LiveItems = {
			{"CONTRACTS", "SyncParts", true, 0.0},
			{"CONTRACTS", "SoakPlan", true, 0.0},
			{"CONTRACTS", "DesyncClass", true, 0.0},
			{"NET/PING SIM", "CLEAN_LAN", true, 4.2},
			{"NET/PING SIM", "METRO_JITTER", true, 5.8},
		};
		DevBenchJob = preview_job;
		DevBenchRunning = true;
		DevBenchRunningCTest = false;
		DevBenchOpen = true;
		DevBenchRunCount = 1;
		DevBenchRunStartTick = GetTickCount() - 180;
		snprintf(path, sizeof(path), "%s/options_devbench_running_1920x1080.bmp", folder);
		Snapshot(path, 1920, 1080);
		DevBenchRunning = false;
		DevBenchJob.reset();
		DevBenchRunCount = 0;
	}

	Run_Dev_Bench_Sync(false);
	snprintf(path, sizeof(path), "%s/options_devbench_1920x1080.bmp", folder);
	Snapshot(path, 1920, 1080);

	DevBenchOpen = false;
	Shoot_Dev_Zoom(folder);
	Section = OPS_AUDIO;
	snprintf(path, sizeof(path), "%s/options_audio_1920x1080.bmp", folder);
	Snapshot(path, 1920, 1080);
	Shoot_Controls(folder);
}


/// <summary>
/// Test only (-SHELLSHOT=): the Developer section's zoom filter page with the pointer elsewhere, with no filter
/// chosen and with xBR chosen, and with the demo of three chosen filters, at 3840x2160 (the demo's true size) and
/// once at 1920x1080. The chosen filter and page are put back.
/// </summary>
void OptionsScreenClass::Shoot_Dev_Zoom(char const * folder)
{
	int const section = Section;
	int const page = DevPage;
	int const scaler = DevOptions.WorldScaler;
	char path[MAX_PATH];
	Section = OPS_DEVELOPER;
	DevPage = 1;
	DevOptions.WorldScaler = WorldFilter::SCALER_NONE;
	snprintf(path, sizeof(path), "%s/options_devzoom_idle_3840x2160.bmp", folder);
	Snapshot(path, 3840, 2160);
	DevOptions.WorldScaler = WorldFilter::SCALER_XBR;
	snprintf(path, sizeof(path), "%s/options_devzoom_idle_%s_3840x2160.bmp", folder, WorldFilter::Name(DevOptions.WorldScaler));
	Snapshot(path, 3840, 2160);
	for (int shown : {(int)WorldFilter::SCALER_PIXEL_AA, (int)WorldFilter::SCALER_XBR, (int)WorldFilter::SCALER_HQ4X}) {
		DevOptions.WorldScaler = shown;
		snprintf(path, sizeof(path), "%s/options_devzoom_%s_3840x2160.bmp", folder, WorldFilter::Name(shown));
		Snapshot(path, 3840, 2160);
	}
	snprintf(path, sizeof(path), "%s/options_devzoom_%s_1920x1080.bmp", folder, WorldFilter::Name(DevOptions.WorldScaler));
	Snapshot(path, 1920, 1080);
	DevOptions.WorldScaler = scaler;
	DevPage = page;
	Section = section;
}


OptionsScreenClass::TabsType OptionsScreenClass::Section_Tabs(void)
{
	switch (Section) {
		case OPS_AUDIO: return {&AudioPage, {"MIXER & MUSIC", "AMBIENCE & ACOUSTICS"}};
		case OPS_VIDEO: return {&VideoPage, {"DISPLAY & FILTERING", "WORLD", "ANIMATION & DESTRUCTION"}};
		case OPS_DEVELOPER: return {&DevPage, {"TUNING & TOOLS", "ZOOM FILTERS"}};
		case OPS_ACCESS: {
			int pages = 1;
			auto const places = Access_Layout(pages);
			if (pages <= 1) break;
			TabsType result{&AccessPage, {}};
			for (auto const & place : places) {
				if ((int)result.Labels.size() == place.Page) result.Labels.push_back(AccessGroups[place.Group].Title);
			}
			return(result);
		}
	}
	return {};
}


void OptionsScreenClass::Draw_Section_Tabs(ShellCanvasClass & canvas, float x)
{
	auto const tabs = Section_Tabs();
	if (!tabs.Current) return;
	int const count = (int)tabs.Labels.size();
	*tabs.Current = std::clamp(*tabs.Current, 0, count - 1);
	float const width = std::min(706.0f, (SHELL_MARGIN + SHELL_CONTENT_W - x) / count - 16.0f);
	float const y = SHELL_TITLE_Y - 36.0f;
	for (int i = 0; i < count; ++i, x += width + 16.0f) {
		bool const active = *tabs.Current == i;
		bool const hover = Is_Hover(OP_SUBTAB, i);
		auto const mark = Shell_Open_Tab(canvas, x, y, width, 94.0f, active, hover);
		Fit_Line(canvas, x + width * 0.5f, y + 27.0f, width - 48.0f, tabs.Labels[i],
			SHELL_FONT_BODY_BOLD, 30.0f, active ? mark.Ink : (hover ? SHELL_WHITE : SHELL_SOFT), SHELL_ALIGN_CENTER);
		Hit(x, y, width, 94.0f, OP_SUBTAB, i, SHELL_HIT_BUTTON);
		Kept.push_back({x, y, width, 94.0f});
	}
}


/// <summary>
/// The Developer section's second page: the zoomed battlefield's experimental filters ([Developer] WorldScaler and
/// WorldSharpen, acting only in Developer mode) and, always, a demo of the chosen filter: a fixed piece of a game
/// capture at 2x zoom with the filter off and with it on, or the unfiltered piece alone with None (zoomdemo.h).
/// </summary>
void OptionsScreenClass::Render_Dev_Zoom(ShellCanvasClass & canvas, float cx, float c2, float cw)
{
	char buffer[96];
	int const scaler = std::clamp(DevOptions.WorldScaler, 0, (int)WorldFilter::SCALER_COUNT - 1);
	float y = Group(canvas, cx, SHELL_BODY_Y, cw, "ZMF", "EXPERIMENTAL ZOOM FILTERS", SHELL_AMBER, 2);
	std::string const tip = std::string(WorldFilter::Info(scaler).Tip) + ". Filters act only while the camera zoom magnifies the battlefield, and only in Developer mode.";
	Tip(cx + 32.0f, y, cw - 64.0f, 100.0f, tip.c_str());
	Row_Cycler(canvas, cx, y, cw, "> Experimental", WorldFilter::Info(scaler).Label, OS_WORLD_SCALER);
	snprintf(buffer, sizeof(buffer), DevOptions.WorldSharpen <= 0 ? "Off" : "%d%%", DevOptions.WorldSharpen);
	Row_Slider(canvas, cx, y, cw, "Zoom sharpening", DevOptions.WorldSharpen / 100.0f, OS_WORLD_SHARPEN, buffer);

	// The demo: Off and the filter shown, the same piece of the same scene, each at its true size at 3840x2160.
	float const pane_row = 600.0f;
	y = Group(canvas, c2, SHELL_BODY_Y, cw, "DMO", "FILTER DEMO", SHELL_BLUE, 1, pane_row);
	Row_Tip(c2, y, cw, "The same piece of a zoomed-in match without and with the filter chosen on the left.", pane_row);
	// Always the chosen filter (the cycler commits each value it shows); with None chosen, only the unfiltered sample.
	{
		canvas.Text(c2 + 32.0f, y + 24.0f, WorldFilter::Info(scaler).Label, SHELL_FONT_DISPLAY, 34.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.08f);
		snprintf(buffer, sizeof(buffer), "2X ZOOM " DOT " GAME CAPTURE " DOT " TRUE SIZE AT 3840" "\xC3\x97" "2160");
		canvas.Text(c2 + cw - 32.0f, y + 36.0f, buffer, SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);
		float const slot_w = (cw - 64.0f - 24.0f) / 2.0f;
		float const slot_h = 420.0f;
		float const pic_y = y + 100.0f;
		int const shown[2] = {(int)WorldFilter::SCALER_NONE, scaler};
		int const sides = scaler == WorldFilter::SCALER_NONE ? 1 : 2;
		for (int side = 0; side < sides; side++) {
			float const sx = c2 + 32.0f + side * (slot_w + 24.0f);
			ZoomDemoPictureType const * picture = Zoom_Demo_Picture(shown[side]);
			if (picture != nullptr) {
				float const fit = std::min({1.0f, slot_w / picture->Width, slot_h / picture->Height});
				canvas.Draw_Pixels(picture->Pixels.data(), picture->Width, picture->Height, sx, pic_y, picture->Width * fit, picture->Height * fit, 255, true);
			} else {
				char file[64];
				WorldFilter::Demo_File(shown[side], file, sizeof(file));
				Shell_Quiet_Ground(canvas, sx, pic_y, slot_w, slot_h);
				snprintf(buffer, sizeof(buffer), "Shell\\%s missing", file);
				canvas.Text(sx + 24.0f, pic_y + 24.0f, buffer, SHELL_FONT_MONO, 20.0f, SHELL_MUTED);
			}
			char const * caption = side == 0 ? "OFF" : WorldFilter::Info(scaler).Label;
			canvas.Text(sx, pic_y + slot_h + 16.0f, caption, SHELL_FONT_MONO, 22.0f, side == 0 ? SHELL_MUTED : SHELL_WHITE, SHELL_ALIGN_LEFT, 0.12f);
		}
	}
}


void OptionsScreenClass::Copy_Dev_Bench_Report(void)
{
	if (!DevBenchHasReport || DevBenchReport.FormattedText.empty()) {
		return;
	}
	if (OpenClipboard(MainWindow)) {
		EmptyClipboard();
		HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, DevBenchReport.FormattedText.size() + 1);
		if (mem != nullptr) {
			void * dst = GlobalLock(mem);
			if (dst != nullptr) {
				memcpy(dst, DevBenchReport.FormattedText.c_str(), DevBenchReport.FormattedText.size() + 1);
				GlobalUnlock(mem);
				SetClipboardData(CF_TEXT, mem);
			} else {
				GlobalFree(mem);
			}
		}
		CloseClipboard();
		DevBenchCopied = true;
	}
}


// Test only (HoloShot, HoloShotSet=p1; queue/w2/holopages-2520.md, step 3): the page on the holotable as it opens
// (mid-transition and settled), Video with a control under the pointer, Audio with the playlist open, Interface,
// a flat still, and the time a pass takes. Stills only at 1920x1080 and below; the time at any size. At 1920x1080
// the page is then worked by keys and clicks given through Step (review step: Holo_Input_Check lines in the log).
void OptionsScreenClass::Holo_Shoot(char const * folder, char const * scheme)
{
	char name[64];
	bool const stills = HiddenSurface->Get_Height() <= 1080;
	HoloShellClass & holo = HoloShellClass::Get();
	holo.Freeze(Holo_Shot_Clock());
	Section = OPS_GAME;
	Begin();
	Holo_Shot_Passes(12);
	snprintf(name, sizeof(name), "p1_options_%s_opening", scheme);
	if (stills) Holo_Shot_Still(folder, name);
	Holo_Shot_Passes(60);
	snprintf(name, sizeof(name), "p1_options_%s_open", scheme);
	if (stills) Holo_Shot_Still(folder, name);
	double const steady = Holo_Shot_Passes(60);
	double const page = Holo_Shot_Passes(30, true);
	DebugString("HoloShot: p1_options_%s %dx%d pass %.2f ms steady, %.2f ms with the page drawn again\n", scheme, HiddenSurface->Get_Width(), HiddenSurface->Get_Height(), steady, page);
	if (stills) {
		Section = OPS_VIDEO;
		Shot_Hover(OP_SETTING, OS_RESOLUTION);
		Holo_Shot_Passes(10);
		snprintf(name, sizeof(name), "p1_options_%s_video_focus", scheme);
		Holo_Shot_Still(folder, name);
		Shot_Hover(-1, -1);
		Section = OPS_AUDIO;
		PlaylistOpen = true;
		PlaylistScroll = 0;
		Dirty = true;
		Holo_Shot_Passes(10);
		snprintf(name, sizeof(name), "p1_options_%s_audio_list", scheme);
		Holo_Shot_Still(folder, name);
		PlaylistOpen = false;
		Section = OPS_INTERFACE;
		Shot_Hover(OP_SETTING, OS_HOLOSHELL);
		Holo_Shot_Passes(10);
		snprintf(name, sizeof(name), "p1_options_%s_interface", scheme);
		Holo_Shot_Still(folder, name);
		Shot_Hover(-1, -1);
		RepliesOpen = true;
		Dirty = true;
		Holo_Shot_Passes(10);
		snprintf(name, sizeof(name), "p1_options_%s_replies", scheme);
		Holo_Shot_Still(folder, name);
		RepliesOpen = false;
		Section = OPS_GAME;
		char path[MAX_PATH];
		snprintf(path, sizeof(path), "%s/p1_options_flat_1920x1080.bmp", folder);
		Snapshot(path, 1920, 1080);

		// Keys and clicks as the player gives them, through Step, on the holotable page.
		bool const focus = GameInFocus;
		GameInFocus = true;
		Dirty = true;
		Holo_Shot_Passes(2);
		int const first = Section;
		Shot_Key(VK_DOWN);
		Holo_Input_Check("options", scheme, "down arrow goes to the next section", Section != first);
		Shot_Key(VK_UP);
		Holo_Input_Check("options", scheme, "up arrow comes back", Section == first);
		Shot_Key(VK_TAB);
		Holo_Input_Check("options", scheme, "tab goes to the next section", Section != first);
		Holo_Input_Check("options", scheme, "click on the Audio tab", Shot_Click(OP_NAV, OPS_AUDIO) == -1 && Section == OPS_AUDIO);
		std::vector<int> mixer;
		for (auto const & hit : Page_Hits()) {
			if (hit.Id == OP_SETTING) mixer.push_back(hit.Arg);
		}
		int const saved_preset = Options.AudioMixPreset;
		Options.AudioMixPreset = AudioDsp::MIX_HEADPHONES_NIGHT;
		Holo_Input_Check("options", scheme, "select ambience by name", Shot_Click(OP_SUBTAB, 1) == -1 && AudioPage == 1);
		bool distinct = true;
		bool has_crossfeed = false;
		for (auto const & hit : Page_Hits()) {
			if (hit.Id != OP_SETTING) continue;
			if (std::find(mixer.begin(), mixer.end(), hit.Arg) != mixer.end()) distinct = false;
			if (hit.Arg == OS_HEADPHONE_CROSSFEED) has_crossfeed = true;
		}
		Holo_Input_Check("options", scheme, "mixer and ambience have distinct controls", distinct);
		Holo_Input_Check("options", scheme, "headphones preset owns crossfeed", Preset_Crossfeed() && !has_crossfeed);
		Options.AudioMixPreset = saved_preset;
		Shot_Key(VK_LEFT);
		Holo_Input_Check("options", scheme, "return to the mixer by keyboard", AudioPage == 0);
		Holo_Input_Check("options", scheme, "click Edit Playlist", Shot_Click(OP_PLAYLIST_OPEN, 0) == -1 && PlaylistOpen);
		Holo_Input_Check("options", scheme, "playlist has one set of playback controls",
			std::count_if(Page_Hits().begin(), Page_Hits().end(), [](ShellHitType const & hit) {return hit.Id == OP_PLAYLIST_SHUFFLE;}) == 1);
		int const scroll = PlaylistScroll;
		Shot_Key(VK_DOWN);
		Holo_Input_Check("options", scheme, "down arrow scrolls the playlist", PlaylistScroll == scroll + 1);
		Shot_Key(VK_ESCAPE);
		Holo_Input_Check("options", scheme, "escape closes the playlist", !PlaylistOpen);
		if (ShellHitType const * slider = Shot_Find_Flags(SHELL_HIT_DRAG)) {
			int const id = slider->Id;
			int const arg = slider->Arg;
			Holo_Input_Check("options", scheme, "click on a slider (drag and release)", Shot_Click(id, arg) == -1);
		} else {
			Holo_Input_Check("options", scheme, "a slider on the Audio section", false);
		}
		Holo_Input_Check("options", scheme, "click on the Video tab", Shot_Click(OP_NAV, OPS_VIDEO) == -1 && Section == OPS_VIDEO);
		// Options' selects are cyclers (it has no drop-down list): one on the Game section, stepped on and back.
		Holo_Input_Check("options", scheme, "click on the Game tab", Shot_Click(OP_NAV, OPS_GAME) == -1 && Section == OPS_GAME);
		if (ShellHitType const * cycler = Shot_Find_Flags(SHELL_HIT_CYCLE)) {
			int const id = cycler->Id;
			int const arg = cycler->Arg;
			Holo_Input_Check("options", scheme, "left click steps a cycler on", Shot_Click(id, arg) == -1);
			Holo_Input_Check("options", scheme, "right click steps it back", Shot_Click(id, arg, VK_RBUTTON) == -1);
		} else {
			Holo_Input_Check("options", scheme, "a cycler on the Game section", false);
		}
		Holo_Input_Check("options", scheme, "click on the Online tab", Shot_Click(OP_NAV, OPS_ONLINE) == -1 && Section == OPS_ONLINE);
		Holo_Input_Check("options", scheme, "Online offers Epic's terms and privacy policy",
			Shot_Point(OP_EPIC_TERMS, 0) && Shot_Point(OP_EPIC_PRIVACY, 0));
		Holo_Input_Check("options", scheme, "only the LAN ports take text on the Online tab",
			Shot_Point(OP_EDIT, EDIT_LOBBY_PORT) && Shot_Point(OP_EDIT, EDIT_MATCH_PORT)
			&& std::count_if(Page_Hits().begin(), Page_Hits().end(), [](ShellHitType const & hit) {return hit.Id == OP_EDIT;}) == 2);
		Holo_Input_Check("options", scheme, "click on the Interface tab", Shot_Click(OP_NAV, OPS_INTERFACE) == -1 && Section == OPS_INTERFACE);
		int const popup_before = AccessOptions.HudPopupBackground;
		Change(OS_ACCESS_POPUP_BG, -1);
		bool const popup_stepped = AccessOptions.HudPopupBackground == std::clamp(popup_before - 5, 0, 100);
		Change(OS_ACCESS_POPUP_BG, 1);
		Holo_Input_Check("options", scheme, "Pop-up background slider steps cleanly", popup_stepped && AccessOptions.HudPopupBackground == popup_before);
		QuickRepliesType const replies = QuickReplies;
		QuickReplies.Reset();
		Holo_Input_Check("options", scheme, "click on the quick replies' EDIT button", Shot_Click(OP_REPLIES_OPEN, 0) == -1 && RepliesOpen);
		Holo_Input_Check("options", scheme, "click on a reply's icon changes it", Shot_Click(OP_REPLIES_ICON, 0) == -1 && !QuickReplies.Is_Default());
		Holo_Input_Check("options", scheme, "right click changes it back", Shot_Click(OP_REPLIES_ICON, 0, VK_RBUTTON) == -1 && QuickReplies.Is_Default());
		Holo_Input_Check("options", scheme, "click on a reply's words edits them", Shot_Click(OP_EDIT, EDIT_REPLY) == -1 && EditField == EDIT_REPLY);
		Shot_Key('A');
		Shot_Key(VK_RETURN);
		Holo_Input_Check("options", scheme, "a typed letter is kept, the page stays open", EditField < EDIT_REPLY && strlen(QuickReplies.Reply[0].Words) == 4 && RepliesOpen);
		Holo_Input_Check("options", scheme, "click on Back to defaults", Shot_Click(OP_REPLIES_RESET, 0) == -1 && QuickReplies.Is_Default());
		Shot_Key(VK_ESCAPE);
		Holo_Input_Check("options", scheme, "escape closes the quick replies", !RepliesOpen && Section == OPS_INTERFACE);
		QuickReplies = replies;
		Options.Save_Settings();
		bool const holo_on = Options.HoloShell;
		Holo_Input_Check("options", scheme, "click on the Holotable menu toggle", Shot_Click(OP_SETTING, OS_HOLOSHELL) == -1 && Options.HoloShell != holo_on);
		Holo_Input_Check("options", scheme, "click on it again", Shot_Click(OP_SETTING, OS_HOLOSHELL) == -1 && Options.HoloShell == holo_on);
		bool const skip_intro = Options.SkipIntro;
		Holo_Input_Check("options", scheme, "click on the Skip intro toggle", Shot_Click(OP_SETTING, OS_SKIPINTRO) == -1 && Options.SkipIntro != skip_intro);
		Holo_Input_Check("options", scheme, "click on it again", Shot_Click(OP_SETTING, OS_SKIPINTRO) == -1 && Options.SkipIntro == skip_intro);
		Section = OPS_GAME;
		Holo_Input_Check("options", scheme, "escape leaves the page", Shot_Key(VK_ESCAPE) == 0);
		GameInFocus = focus;

		Holo_Shot_Passes(3, true);
	}
	End();
}


// Test only (HoloShot, HoloShotSet=r6): Options with a section chosen (Controls, the focus mark on its tab) and a control
// focused (its EDIT button under the pointer), at 1920x1080 and below.
void OptionsScreenClass::Holo_Shoot_Round6(char const * folder, char const * scheme)
{
	HoloShellClass & holo = HoloShellClass::Get();
	holo.Freeze(Holo_Shot_Clock());
	Section = OPS_CONTROLS;
	Begin();
	Holo_Shot_Passes(72);
	if (HiddenSurface->Get_Height() <= 1080) {
		Shot_Hover(OP_HOTKEYS, 0);
		Dirty = true;
		Holo_Shot_Passes(20, true);
		char name[64];
		snprintf(name, sizeof(name), "r6_%s_options", scheme);
		Holo_Shot_Still(folder, name);
		Shot_Hover(-1, -1);
	}
	Section = OPS_GAME;
	Holo_Shot_Passes(3, true);
	End();
}


// Test only (HoloShot, HoloShotSet=options): a still of every page of every section at the run's own size.
void OptionsScreenClass::Holo_Shoot_Sections(char const * folder)
{
	HoloShellClass & holo = HoloShellClass::Get();
	holo.Freeze(Holo_Shot_Clock());
	Begin();
	Holo_Shot_Passes(72);
	for (int section : Sections) {
		Section = section;
		auto const tabs = Section_Tabs();
		int const pages = tabs.Current ? (int)tabs.Labels.size() : 1;
		if (tabs.Current) *tabs.Current = 0;
		for (int page = 0; page < pages; page++) {
			if (page > 0) {
				Shot_Key(VK_NEXT);
				Holo_Input_Check("options", OptionPageNames[section], "Page Down selects next tab", *tabs.Current == page);
			}
			Dirty = true;
			Holo_Shot_Passes(26, true);
			char name[64];
			snprintf(name, sizeof(name), "options_%s_%d", OptionPageNames[section], page + 1);
			Holo_Shot_Still(folder, name);
			Log_Tips(name, 2);
		}
		if (tabs.Current) {
			Shot_Key(VK_RIGHT);
			Holo_Input_Check("options", OptionPageNames[section], "right arrow wraps to first tab", *tabs.Current == 0);
		}
		if (section == OPS_AUDIO) {
			PlaylistOpen = true;
			Dirty = true;
			Holo_Shot_Passes(26, true);
			Holo_Shot_Still(folder, "options_playlist");
			PlaylistOpen = false;
		}
	}
	// The hover box as a resting pointer brings it up, through Step: a full page's top, middle and bottom rows on both
	// sides, a short page's, and the row of the owner's picture's page.
	bool const focus = GameInFocus;
	GameInFocus = true;
	struct {int Section; int Page; int Setting; char const * Name;} const tips[] = {
		{OPS_AUDIO, 0, OS_MUSIC, "top"}, {OPS_AUDIO, 0, OS_FX_OTHER, "middle"}, {OPS_AUDIO, 0, OS_CHATTER_LEVEL, "bottom"},
		{OPS_AUDIO, 0, OS_FX_INCOME, "right_bottom"}, {OPS_INTERFACE, 0, OS_ACCESS_HUDCOLOUR, "short_page"},
		{OPS_VIDEO, 2, OS_COLLAPSE_STYLE, "video3"}, {OPS_DEVELOPER, 0, OS_DEV_LOOK + DEVLOOK_SUN, "dev"},
	};
	for (auto const & tip : tips) {
		Section = tip.Section;
		if (auto const tabs = Section_Tabs(); tabs.Current) *tabs.Current = tip.Page;
		Dirty = true;
		Holo_Shot_Passes(6, true);
		Shot_Point(OP_SETTING, tip.Setting);
		Step();		// Leaves the row before, whose text goes.
		for (int pass = 0; pass < 300 && !Tip_Shown(); pass++) {
			Step();
			Sleep(10);
		}
		Dirty = true;
		Holo_Shot_Passes(6, true);
		char name[64];
		snprintf(name, sizeof(name), "tip_%s", tip.Name);
		Holo_Shot_Still(folder, name);
	}
	GameInFocus = focus;
	End();
}


// Test only (HoloShot, HoloShotSet=unbox): Video and Controls at rest, Video with a value row under the pointer, the
// playlist window, the Online page (its text entries) and a flat still of Video.
void OptionsScreenClass::Holo_Shoot_Open(char const * folder)
{
	HoloShellClass & holo = HoloShellClass::Get();
	holo.Freeze(Holo_Shot_Clock());
	Begin();
	Holo_Shot_Passes(72);
	auto still = [&](char const * what) {
		Dirty = true;
		Holo_Shot_Passes(6, true);
		Holo_Shot_Still(folder, what);
	};
	VideoPage = 0;
	Section = OPS_VIDEO;
	still("options_video");
	char path[MAX_PATH];
	snprintf(path, sizeof(path), "%s/flat_options_video.bmp", folder);
	Snapshot(path, 3840, 2160);
	Shot_Hover(OP_SETTING, OS_RENDER_FPS);
	still("options_video_hover");
	Shot_Hover(OP_NAV, OPS_AUDIO);
	Section = OPS_CONTROLS;
	still("options_controls_hover");
	Shot_Hover(-1, -1);
	still("options_controls");
	Section = OPS_INTERFACE;
	RepliesOpen = true;
	EditField = EDIT_REPLY + 2;
	EditText = QuickReplies.Reply[2].Words;
	Shot_Hover(OP_REPLIES_ICON, 4);
	still("options_replies");
	EditField = 0;
	RepliesOpen = false;
	Shot_Hover(-1, -1);
	Section = OPS_ONLINE;
	still("options_online");
	Section = OPS_AUDIO;
	PlaylistOpen = true;
	still("options_playlist");
	PlaylistOpen = false;
	Section = OPS_GAME;
	Holo_Shot_Passes(3, true);
	End();
}


// Test only: what a page's tips come to: how many rows have one, how many take more lines than allowed or lie over
// anything the page shows, wherever the mouse is.
void OptionsScreenClass::Log_Tips(char const * page, int lines)
{
	ShellCanvasClass canvas;
	canvas.Resize(64, 64);
	int longest = 0;
	int covers = 0;
	int outside = 0;
	int foot = 0;
	int bare = 0;
	for (ShellHitType const & hit : Page_Hits()) {
		if (hit.X >= SHELL_MARGIN + 640.0f && hit.Y >= SHELL_BODY_Y && hit.Y < SHELL_FOOT_Y && Find_Tip(hit.X + hit.W / 2.0f, hit.Y + hit.H / 2.0f) == nullptr) {
			bare++;
			DebugString("OptionTips: %s: no tip on control %d/%d\n", page, hit.Id, hit.Arg);
		}
	}
	for (ShellTipType const & tip : Page_Tips()) {
		float w = 0.0f;
		float h = 0.0f;
		float x = 0.0f;
		float y = 0.0f;
		int const count = (int)Tip_Lines(canvas, tip.Text.c_str(), w, h).size();
		longest = std::max(longest, count);
		if (count > lines) DebugString("OptionTips: %s: %d lines: %s\n", page, count, tip.Text.c_str());
		Place_Tip(tip, w, h, (float)SHELL_DESIGN_WIDTH, (float)SHELL_DESIGN_HEIGHT, x, y);
		for (ShellTip::Box const & box : Kept) {
			if (ShellTip::Overlaps({x, y, w, h}, box)) covers++;
		}
		for (ShellTip::Box const & button : {ShellTip::Box{SHELL_MARGIN, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H}, ShellTip::Box{SHELL_MARGIN + 464.0f, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H}}) {
			if (ShellTip::Overlaps({x, y, w, h}, button)) covers++;
		}
		if (x < 0.0f || y < 0.0f || x + w > SHELL_DESIGN_WIDTH || y + h > SHELL_DESIGN_HEIGHT) outside++;
		if (y >= SHELL_FOOT_Y) foot++;
	}
	DebugString("OptionTips: %s: %d tips, longest %d lines, %d cover something, %d leave the page, %d at the foot, %d controls without\n",
		page, (int)Page_Tips().size(), longest, covers, outside, foot, bare);
}


// Test only (HoloShot, HoloShotSet=p1, review step): the Holotable menu row turned off by a click on the page, the
// page left by Escape (the holotable is handed over and released), and the same page opened again flat.
void OptionsScreenClass::Holo_Off_Shoot(char const * folder)
{
	HoloShellClass & holo = HoloShellClass::Get();
	holo.Freeze(Holo_Shot_Clock());
	Section = OPS_INTERFACE;
	Begin();
	Holo_Shot_Passes(40);
	bool const focus = GameInFocus;
	GameInFocus = true;
	Holo_Input_Check("options", "off", "page is on the holotable", Holo_Page() && (GpuShell_Has_Layer(HOLO_PAGE_A) || GpuShell_Has_Layer(HOLO_PAGE_B)));
	Holo_Input_Check("options", "off", "click turns the Holotable menu off", Shot_Click(OP_SETTING, OS_HOLOSHELL) == -1 && !Options.HoloShell);
	Holo_Input_Check("options", "off", "escape leaves the page", Shot_Key(VK_ESCAPE) == 0);
	End();
	Holo_Input_Check("options", "off", "holotable released on leaving", !GpuShell_Has_Layer(HOLO_PAGE_A) && !GpuShell_Has_Layer(HOLO_PAGE_B));
	{
		OptionsScreenClass flat(false);
		flat.Section = OPS_INTERFACE;
		flat.Begin();
		Holo_Input_Check("options", "off", "the page opened again is flat", !flat.Holo_Page());
		for (int step = 0; step < 20; step++) {
			flat.Step();
			Sleep(17);
		}
		std::string const path = std::string(folder) + "\\p1_options_flat_after_off.png";
		bool const asked = Backend_Request_Screenshot_Report(path.c_str(), "p1_options_flat_after_off");
		for (int step = 0; step < 30; step++) {
			flat.Dirty = true;
			flat.Step();
			Sleep(17);
		}
		bool const written = Backend_Wait_Screenshots(5000);
		DebugString("HoloShot: p1_options_flat_after_off %s\n", asked && written ? "saved" : "FAILED");
		flat.Shot_Surface((std::string(folder) + "\\p1_options_flat_after_off_surface.bmp").c_str());
		flat.End();
	}
	GameInFocus = focus;
	Options.HoloShell = true;
}


/// <summary>
/// Test only (-SHELLSHOT=): the Controls page with the Hold the keyboard row on and off, and once with its hover tip.
/// </summary>
void OptionsScreenClass::Shoot_Controls(char const * folder)
{
	if (folder == nullptr || folder[0] == '\0') {
		return;
	}
	int const section = Section;
	bool const hold = Options.HoldKeyboard;
	bool const bench = DevBenchOpen;
	Section = OPS_CONTROLS;
	DevBenchOpen = false;
	char path[MAX_PATH];
	for (int on = 1; on >= 0; on--) {
		Options.HoldKeyboard = on != 0;
		snprintf(path, sizeof(path), "%s/options_controls_hold_%s_1920x1080.bmp", folder, on ? "on" : "off");
		Snapshot(path, 1920, 1080);
		snprintf(path, sizeof(path), "%s/options_controls_hold_%s_3840x2160.bmp", folder, on ? "on" : "off");
		Snapshot(path, 3840, 2160);
	}
	Options.HoldKeyboard = true;
	snprintf(path, sizeof(path), "%s/options_controls_hold_tip_3840x2160.bmp", folder);
	Snapshot(path, 3840, 2160, Option_Tip(OS_HOLD_KEYBOARD));
	Options.HoldKeyboard = hold;
	DevBenchOpen = bench;
	Section = section;
}


static OptionPreview::Subject Preview_Subject(int setting)
{
	using OptionPreview::Subject;
	switch (setting) {
		case OS_SCALEMODE:
		case OS_INTEGER:				return(Subject::Screen);
		case OS_ANTI_ALIAS:				return(Subject::AntiAlias);
		case OS_ANISO_MODE:				return(Subject::Anisotropy);
		case OS_WORLD_SSAA:				return(Subject::Supersampling);
		case OS_SHARPEN_3D:				return(Subject::Sharpening);
		case OS_SHROUD_FEATHER:			return(Subject::SoftEdge);
		case OS_DETAIL:					return(Subject::Detail);
		case OS_REFLECTIONS:			return(Subject::Reflections);
		case OS_WATER_DISPLACEMENT:		return(Subject::MovingWater);
		case OS_EDGE_SCENERY:			return(Subject::EdgeScenery);
		case OS_NIGHT_LIGHTS:			return(Subject::NightLights);
		case OS_EMERGENCY_FLARES:		return(Subject::Flares);
		case OS_LOW_POWER_INTERFERENCE:	return(Subject::LowPower);
		case OS_SOFT_TERRAIN:			return(Subject::SoftSlopes);
		case OS_GROUND_VARIATION:		return(Subject::GroundVariation);
		case OS_GRASS_BLADES:			return(Subject::Grass);
		case OS_CROWD_DENSITY:			return(Subject::Crowds);
		case OS_SMOOTH_STRUCT:			return(Subject::SmoothAnimation);
		case OS_SMOOTH_TURNING:			return(Subject::SmoothTurning);
		case OS_IDLE_ANIM:				return(Subject::IdleAnimation);
		case OS_GARRISON_ART:			return(Subject::Garrison);
		case OS_ZOOM_DETAIL:			return(Subject::ZoomDetail);
		case OS_DAMAGE_DETAIL:			return(Subject::DamageDetail);
		case OS_BUILDING_COLLAPSE:
		case OS_COLLAPSE_STYLE:			return(Subject::Collapse);
		case OS_VEHICLE_DESTRUCTION:	return(Subject::Wrecks);
		case OS_INFANTRY_RAGDOLLS:		return(Subject::Ragdolls);
		case OS_IMPACT_SPARKS:			return(Subject::Sparks);
	}
	return(Subject::None);
}


// The value a preview picture's file is named after (OptionPreview::Stem).
static int Preview_Value(OptionPreview::Subject subject)
{
	using OptionPreview::Subject;
	switch (subject) {
		case Subject::AntiAlias:		return((int)AA3D::Clamp_AntiAlias(AA3DOptions.AntiAliasMode));
		case Subject::Anisotropy:		return((int)AA3D::Clamp_Aniso(AA3DOptions.AnisoMode));
		case Subject::Supersampling:	return((int)AA3D::Clamp_WorldSsaa(AA3DOptions.WorldSsaaMode));
		case Subject::Sharpening:		return(AA3D::Clamp_Sharpen(AA3DOptions.Sharpen3D));
		case Subject::SoftEdge:			return((int)std::lround(Options.ShroudFeatherWidth * 10.0f));
		case Subject::Detail:			return(Options.DetailLevel);
		case Subject::Reflections:		return(Options.Reflections);
		case Subject::MovingWater:		return(Options.WaterDisplacement);
		case Subject::EdgeScenery:		return(Options.EdgeScenery);
		case Subject::NightLights:		return(Options.BuildingNightLights);
		case Subject::Flares:			return(Options.EmergencyFlares);
		case Subject::LowPower:			return(Options.LowPowerInterference);
		case Subject::SoftSlopes:		return(Options.SoftTerrain);
		case Subject::GroundVariation:	return(Options.GroundVariation);
		case Subject::Grass:			return(Options.GrassBlades);
		case Subject::Crowds:			return(Options.CrowdDensity);
		case Subject::SmoothAnimation:	return(Options.SmoothStructureAnims);
		case Subject::SmoothTurning:	return(Options.SmoothTurning);
		case Subject::IdleAnimation:	return(Options.VehicleIdleAnimations);
		case Subject::Garrison:			return(Options.GarrisonArt);
		case Subject::ZoomDetail:		return(Options.ZoomDetail);
		case Subject::DamageDetail:		return(Options.DamageDetail);
		case Subject::Collapse:			return(Options.BuildingCollapse ? std::clamp(Options.CollapseStyle, 0, 2) : -1);
		case Subject::Wrecks:			return(Options.VehicleDestruction);
		case Subject::Ragdolls:			return(Options.InfantryRagdolls);
		case Subject::Sparks:			return(Options.ImpactSparks);
		default:						return(0);
	}
}


OptionPreview::Page OptionsScreenClass::Preview_Page(void) const
{
	if (Section == OPS_INTERFACE) return(OptionPreview::Page::Interface);
	if (Section != OPS_VIDEO) return(OptionPreview::Page::None);
	return(VideoPage <= 0 ? OptionPreview::Page::Display : VideoPage == 1 ? OptionPreview::Page::World : OptionPreview::Page::Animation);
}


// A setting without a picture leaves the one shown.
void OptionsScreenClass::Preview_Touch(int setting)
{
	OptionPreview::PictureType const * const picture = OptionPreview::Find(Preview_Subject(setting));
	if (picture != nullptr && Section == OPS_VIDEO && picture->On == Preview_Page()) {
		PreviewSubjects[std::clamp(VideoPage, 0, VIDEO_PAGES - 1)] = picture->Of;
	}
}


void OptionsScreenClass::Draw_Preview(ShellCanvasClass & canvas)
{
	OptionPreview::RequestType request;
	request.On = Preview_Page();
	if (request.On == OptionPreview::Page::Interface) {
		request.Part[0].Name = OptionPreview::Units_Stem(OptionChoice::Bars_Choice(AccessOptions.HealthBars, Options.DamagedHealthBars),
			Options.HdUnitIndicators, Options.ShowHiddenObjects, Options.ActionLines, Options.UnitIndicatorStyle);
		request.Part[0].Standby = OptionPreview::Units_Stem(OptionChoice::BARS_VEHICLES, true, true, true);
		request.Part[1].Name = OptionPreview::Side_Stem(Options.SidebarCameoText, AccessOptions.HudHouseColour);
		request.Part[1].Standby = OptionPreview::Side_Stem(true, false);
		for (OptionPreview::PartType & part : request.Part) {
			part.Shown = part.StandbyShown = OptionPreview::Look::Top;	// The bar over the unit stands near the edge.
		}
	} else {
		OptionPreview::PictureType const * const first = OptionPreview::Find(OptionPreview::Default_Subject(request.On));
		OptionPreview::PictureType const * picture = OptionPreview::Find(PreviewSubjects[std::clamp(VideoPage, 0, VIDEO_PAGES - 1)]);
		if (picture == nullptr) picture = first;
		if (picture == nullptr) return;
		OptionPreview::PartType & part = request.Part[0];
		part.Name = OptionPreview::Stem(picture->Of, Preview_Value(picture->Of));
		part.Shown = picture->Shown;
		part.Standby = OptionPreview::Stem(first->Of, Preview_Value(first->Of));
		part.StandbyShown = first->Shown;
		request.Scaling = Options.ScaleMode == VIDEO_SCALE_NEAREST ? OptionPreview::Filter::Nearest
			: Options.ScaleMode == VIDEO_SCALE_PIXELART ? OptionPreview::Filter::PixelArt : OptionPreview::Filter::Linear;
		request.Whole = Options.IntegerScaling;
	}
	if (!Preview.Draw(canvas, request)) return;
	OptionPreview::BoxType const pane = OptionPreview::Pane(request.On);
	PreviewPane = {(float)pane.X, (float)pane.Y, (float)pane.W, (float)pane.H};
	Motion_Panel(PreviewPane.X, PreviewPane.Y, PreviewPane.W, PreviewPane.H);
}


// A film plays only while its pane lies open and still, never beside a running network match.
OptionPreviewClass::RouteType OptionsScreenClass::Preview_Route(void) const
{
	if (Networked || AccessOptions.ReduceFlashes != ACCESS_FLASHES_FULL) return(OptionPreviewClass::ROUTE_NONE);
	if (Confirming || PlaylistOpen || RepliesOpen || DevBenchOpen || Dropdown_Open()) return(OptionPreviewClass::ROUTE_NONE);
	if (Tip_Shown() && ShellTip::Overlaps(TipBox, PreviewPane)) return(OptionPreviewClass::ROUTE_NONE);
	if (!Holo_Page()) return(OptionPreviewClass::ROUTE_PIXELS);
	return(HoloShellClass::Get().Cover_Active() ? OptionPreviewClass::ROUTE_NONE : OptionPreviewClass::ROUTE_GPU);
}


void OptionsScreenClass::Pump_Preview(void)
{
	if (PreviewPane.W <= 0.0f) {
		Preview.Leave();
		return;
	}
	// Without a layer of its own a film costs the flat page a whole drawing a frame.
	bool const flat = !Holo_Page() && !Is_Ingame_Modal();
	OptionPreviewClass::ChangeType const change = Preview.Pump(Preview_Route(), flat ? 66 : 0);
	if (change == OptionPreviewClass::CHANGE_PICTURE || (flat && change == OptionPreviewClass::CHANGE_FRAME)) {
		Dirty = true;
	} else if (change == OptionPreviewClass::CHANGE_FRAME && Is_Ingame_Modal()) {
		int x, y, width, height;
		if (uint32_t const * const film = Preview.Film_Pixels(x, y, width, height)) {
			Refresh_Modal(film, x, y, width, height);
		}
	}
}


void OptionsScreenClass::Render(ShellCanvasClass & canvas)
{
	Kept.clear();
	PreviewPane = {};
	if (InGame) Shell_Match_Frame(canvas);
	Header(canvas, InGame ? "SETTINGS" : "OPTIONS", "", {});

	float ny = SHELL_BODY_Y;
	static int const _opt_inst[OPS_COUNT] = {3, 0, 1, 2, 12, 4, 17, 16};
	for (int at = 0; at < (int)Sections.size(); at++) {
		int index = Sections[at];
		char const * const * sections = OptionPageNames;
		bool on = index == Section;
		bool hover = Is_Hover(OP_NAV, index);
		// The selected section is the focus mark (item 9); the list is one column.
		ShellFocusInkType const mark = Shell_Open_Cell(canvas, SHELL_MARGIN, ny, 600.0f, 120.0f, 12.0f, at == 0, at + 1 == (int)Sections.size(), on, hover);
		if (Holo_Drawing(canvas) || InGame) {
			int const slot = _opt_inst[std::clamp(index, 0, OPS_COUNT - 1)];
			float const sx = (float)((slot % 8) * 128);
			float const sy = (float)((slot / 8) * 128);
			canvas.Draw_Image_Slice_Mask("MENU_INSTRUMENTS.PNG", sx, sy, 128.0f, 128.0f, SHELL_MARGIN + 38.0f, ny + 38.0f, 44.0f, 44.0f, on ? mark.Ink : (hover ? SHELL_WHITE : SHELL_MUTED), 240);
		}
		canvas.Text(SHELL_MARGIN + 116.0f, ny + 38.0f, sections[index], SHELL_FONT_DISPLAY, 34.0f, on ? mark.Ink : SHELL_WHITE, SHELL_ALIGN_LEFT, 0.08f);
		Hit(SHELL_MARGIN, ny, 600.0f, 120.0f, OP_NAV, index, SHELL_HIT_BUTTON);
		Kept.push_back({SHELL_MARGIN, ny, 600.0f, 120.0f});
		ny += 132.0f;
	}

	if (InGame) Motion_Panel(SHELL_MARGIN, SHELL_BODY_Y, 600.0f, ny - SHELL_BODY_Y - 12.0f);
	float cx = SHELL_MARGIN + 640.0f;
	float cw = (SHELL_CONTENT_W - 640.0f - 24.0f) / 2.0f;
	float c2 = cx + cw + 24.0f;
	char buffer[96];
	Draw_Section_Tabs(canvas, cx);

	switch (Section) {
		case OPS_GAME: {
			float y = Group(canvas, cx, SHELL_BODY_Y, cw, "GMP", "GAMEPLAY", SHELL_GREEN, 6);
			int speed = std::clamp((OptionsClass::MAX_SPEED_SETTING - 1) - Speed, 0, OptionsClass::MAX_SPEED_SETTING - 1);
			std::string speedname = Fetch_String(GameSpeedNames[speed]);
			Row_Slider(canvas, cx, y, cw, "Game speed", speed / 6.0f, OS_GAMESPEED, speedname.c_str());
			Row_Toggle(canvas, cx, y, cw, "Auto-place upgrades", Options.AutoAssignUpgrades, OS_AUTOUPGRADE);
			Row_Toggle(canvas, cx, y, cw, "Campaign queue per factory", Options.CampaignBuildQueues, OS_CAMPAIGNQUEUES);
			Row_Toggle(canvas, cx, y, cw, "Firestorm mission map", Options.FirestormMissionMap, OS_FSMAP);
			Row_Toggle(canvas, cx, y, cw, "Computers remember your habits", Options.RememberHabits, OS_REMEMBER_HABITS);
			Row_Toggle(canvas, cx, y, cw, "AI text chatter", Options.AIChatter, OS_AI_CHATTER);

			y = Group(canvas, cx, y + OPTIONS_NEXT_GROUP, cw, "SAV", "SAVING", SHELL_BLUE, 1);
			if (Options.AutoSave) {
				snprintf(buffer, sizeof(buffer), Options.AutoSaveMinutes == 1 ? "%d minute" : "%d minutes", Options.AutoSaveMinutes);
			} else {
				strcpy(buffer, "Off");
			}
			Row_Cycler(canvas, cx, y, cw, "Auto-save", buffer, OS_AUTOSAVE);

			if (!InGame) {
				UpdateSnapshot const upd = UpdateService::Instance().Snapshot();
				UpdateRevision = upd.revision;
				y = Group(canvas, cx, y + OPTIONS_NEXT_GROUP, cw, "UPD", "GAME UPDATES", SHELL_AMBER, 3);

				Row(canvas, cx, y, cw, "Check for updates on startup");
				Row_Tip(cx, y, cw, "Automatically check for game updates on the main menu.");
				Toggle(canvas, cx + cw - 32.0f - 96.0f, y + 26.0f, upd.auto_check_enabled, OP_UPDATE_AUTO, 0, true);
				Row_Rule(canvas, cx + 32.0f, y + 98.0f, cw - 64.0f);
				y += 100.0f;

				std::string upd_label = "Game updates";
				if (upd.has_update && !upd.latest_release_id.empty()) {
					upd_label = "Update " + upd.latest_release_id + " available";
				} else if (upd.update_checked && upd.phase == UpdatePhase::UpToDate) {
					upd_label = "Up to date";
				}
				Row(canvas, cx, y, cw, upd_label.c_str());
				Row_Tip(cx, y, cw, "Check for a newer version of the game.");
				Button(canvas, cx + cw - 32.0f - 440.0f, y + 18.0f, 440.0f, 64.0f,
					upd.has_update ? "VIEW UPDATE" : "CHECK FOR UPDATES", OP_UPDATE_CHECK, 0, upd.has_update);
				Row_Rule(canvas, cx + 32.0f, y + 98.0f, cw - 64.0f);
				y += 100.0f;

				Row(canvas, cx, y, cw, "Game files");
				Row_Tip(cx, y, cw, "Check installed files and repair any that are missing or damaged.");
				Button(canvas, cx + cw - 32.0f - 440.0f, y + 18.0f, 440.0f, 64.0f, "VERIFY & REPAIR", OP_UPDATE_VERIFY, 0, false);
				Row_Rule(canvas, cx + 32.0f, y + 98.0f, cw - 64.0f);
				y += 100.0f;
			}

			// Skirmish and the campaign only; a match a cheat was ever on in stays unrated.
			char const * refusal = Cheat_Rows_Refusal(InGame);
			float const cheat_y = SHELL_BODY_Y;
			y = Group(canvas, c2, cheat_y, cw, "CHT", "CHEATS", SHELL_RED, 6);
			// In game the rows show the match's own cheats, read only.
			for (CheatRowType const & row : CheatRows) {
				bool const on = InGame ? Cheats::Is_On(PlayerPtr, row.Flag) : refusal == nullptr && (Options.CheatFlags & row.Flag) != 0;
				Row_Cheat(canvas, c2, y, cw, row, on, refusal == nullptr);
			}
			Tip(c2, cheat_y, cw, 70.0f, "Skirmish and campaign only. A match with cheats is unrated.");
			char const * status = refusal;
			if (InGame && Cheats::Match_Unrated()) {
				status = "THIS MATCH IS UNRATED";
			}
			if (status != nullptr) {
				canvas.Text(c2 + 32.0f, y + 34.0f, status, SHELL_FONT_MONO, 20.0f, refusal != nullptr && !(InGame && Cheats::Match_Unrated()) ? SHELL_MUTED : SHELL_AMBER, SHELL_ALIGN_LEFT, 0.12f);
			}
			if (Networked && PlayerPtr != NULL && !PlayerPtr->IsObserver) {
				static char const * const conn_names[4] = {"Normal", "Buffered (+10)", "High (+20)", "Maximum (+30)"};
				float ny = Group(canvas, c2, GroupEnd + 16.0f + OPTIONS_NEXT_GROUP, cw, "NET", "NETWORK", SHELL_BLUE, 1);
				Row_Cycler(canvas, c2, ny, cw, "Connection", conn_names[std::clamp(LatencyFudge, 0, 3)], OS_CONNECTION);
			}
			if (!InGame) {
				CutscenePath::Resolution const mv = CutscenePath::Current_Resolution();
				CutscenePack::Snapshot const pk = CutscenePack::Service::Instance().Get_Snapshot();
				CutscenePackRevision = pk.revision;
				bool const pk_busy = pk.Is_Busy();
				bool const picker_ok = CutscenePath::Is_Folder_Picker_Allowed();
				bool const has_url = !CutscenePath::Effective_Pack_Url(CutscenePath::Global()).empty();
				bool const has_ext = !mv.external_dir.empty();

				float cy = Group(canvas, c2, GroupEnd + 16.0f + OPTIONS_NEXT_GROUP, cw, "MOV", "CUTSCENES", SHELL_AMBER, 3);
				std::string status_text = (mv.status == CutscenePath::MovieStatus::External)
					? ("External: " + CutscenePath::Shorten_Path_For_Display(mv.external_dir, 32))
					: mv.status_label;
				unsigned status_col = (mv.status == CutscenePath::MovieStatus::NotInstalled) ? SHELL_AMBER : SHELL_GREEN;
				if (pk_busy) {
					if (pk.bytes_total > 0) {
						unsigned long long const pct = static_cast<unsigned long long>((pk.bytes_done * 100ULL) / pk.bytes_total);
						status_text = "Downloading " + std::to_string(pct) + "%";
					} else {
						status_text = pk.stage_label.empty() ? "Downloading..." : pk.stage_label;
					}
					status_col = SHELL_WHITE;
				} else if (pk.phase == CutscenePack::Phase::Error) {
					status_text = "Download failed";
					status_col = SHELL_RED;
				}
				Row(canvas, c2, cy, cw, "Status");
				if (mv.status == CutscenePath::MovieStatus::External) {
					Row_Tip(c2, cy, cw, mv.external_dir.c_str());
				} else if (pk.phase == CutscenePack::Phase::Error && !pk.error_message.empty()) {
					Row_Tip(c2, cy, cw, pk.error_message.c_str());
				} else {
					Row_Tip(c2, cy, cw, "Current cutscene source (local, external, or missing).");
				}
				canvas.Text(c2 + cw - 32.0f, cy + 36.0f, status_text.c_str(), SHELL_FONT_MONO, 22.0f, status_col, SHELL_ALIGN_RIGHT, 0.08f);
				Row_Rule(canvas, c2 + 32.0f, cy + 98.0f, cw - 64.0f);
				cy += 100.0f;

				float const half_w = (cw - 64.0f - 16.0f) * 0.5f;
				float const bx1 = c2 + 32.0f;
				float const bx2 = bx1 + half_w + 16.0f;
				Button(canvas, bx1, cy + 18.0f, half_w, 64.0f, "LOCATE FOLDER", OP_CUTSCENES_LOCATE, 0, false, picker_ok && !pk_busy);
				Tip(bx1, cy + 18.0f, half_w, 64.0f, picker_ok ? "Locate cutscenes folder." : "Disabled in unattended/background mode.");
				Button(canvas, bx2, cy + 18.0f, half_w, 64.0f, "AUTO-DETECT", OP_CUTSCENES_AUTODETECT, 0, false, !pk_busy);
				Tip(bx2, cy + 18.0f, half_w, 64.0f, "Detect standard Tiberian Sun cutscene folders.");
				Row_Rule(canvas, c2 + 32.0f, cy + 98.0f, cw - 64.0f);
				cy += 100.0f;

				Button(canvas, bx1, cy + 18.0f, half_w, 64.0f, pk_busy ? "CANCEL DOWNLOAD" : "DOWNLOAD PACK", OP_CUTSCENES_DOWNLOAD, 0, has_url && !pk_busy, pk_busy || has_url);
				Tip(bx1, cy + 18.0f, half_w, 64.0f, pk_busy ? "Cancel active cutscene pack download." : (has_url ? "Download configured cutscene pack." : "Set [Movies] PackURL in SUN.INI or -MOVIEPACKURL."));
				Button(canvas, bx2, cy + 18.0f, half_w, 64.0f, "CLEAR LINK", OP_CUTSCENES_CLEAR, 0, false, has_ext && !pk_busy);
				Tip(bx2, cy + 18.0f, half_w, 64.0f, "Clear external cutscenes link.");
				cy += 100.0f;
			}
			break;
		}

		case OPS_VIDEO: {
			if (VideoPage == 0) {
				float y = Group(canvas, cx, SHELL_BODY_Y, cw, "DSP", "DISPLAY", SHELL_WHITE, 8);
				bool pending = !InGame && ModeIndex >= 0 && (Modes[ModeIndex * 2] != Options.ScreenWidth || Modes[ModeIndex * 2 + 1] != Options.ScreenHeight);
				if (InGame) {
					snprintf(buffer, sizeof(buffer), "%d " "\xC3\x97" " %d", Options.ScreenWidth, Options.ScreenHeight);
				} else if (ModeIndex >= 0) {
					static int s_desk_w = -1;
					static int s_desk_h = -1;
					if (s_desk_w < 0) {
						DEVMODE desktop = {};
						desktop.dmSize = sizeof(desktop);
						if (EnumDisplaySettings(NULL, ENUM_CURRENT_SETTINGS, &desktop)) {
							s_desk_w = (int)desktop.dmPelsWidth;
							s_desk_h = (int)desktop.dmPelsHeight;
						} else {
							s_desk_w = 0;
							s_desk_h = 0;
						}
					}
					int const scale = (s_desk_w > 0 && s_desk_h > 0)
						? ScaledModes::Scale_Of(Modes[ModeIndex * 2], Modes[ModeIndex * 2 + 1], s_desk_w, s_desk_h) : 0;
					char times[16] = "";
					if (scale > 0) {
						snprintf(times, sizeof(times), "  (%dx)", scale);
					}
					snprintf(buffer, sizeof(buffer), "%d " "\xC3\x97" " %d%s%s", Modes[ModeIndex * 2], Modes[ModeIndex * 2 + 1], times, pending ? "  (PENDING)" : "");
				} else {
					snprintf(buffer, sizeof(buffer), "%d " "\xC3\x97" " %d", Options.ScreenWidth, Options.ScreenHeight);
				}
				float rowy = y;
				Row(canvas, cx, rowy, cw, InGame ? "Resolution (in menu)" : "Resolution");
				Row_Tip(cx, rowy, cw, InGame ? "Can be changed from the main menu only, not during a match." : Option_Tip(OS_RESOLUTION));
				// A match keeps its resolution, so there is nothing to apply there.
				float const applyw = 220.0f;
				float const pickerw = cw - 520.0f - 32.0f - (InGame ? 0.0f : applyw + 16.0f);
				Cycler(canvas, cx + 520.0f, rowy + 18.0f, pickerw, 64.0f, buffer, OP_SETTING, OS_RESOLUTION, !InGame && !Modes.empty());
				if (!InGame) Button(canvas, cx + cw - 32.0f - applyw, rowy + 18.0f, applyw, 64.0f, "APPLY", OP_APPLY_MODE, 0, pending, pending);
				Row_Rule(canvas, cx + 32.0f, rowy + 98.0f, cw - 64.0f);
				y += 100.0f;
				Row_Toggle(canvas, cx, y, cw, "Fullscreen", Options.Fullscreen, OS_FULLSCREEN, "ON RESTART");
				Row_Toggle(canvas, cx, y, cw, "VSync", Options.VSync, OS_VSYNC);
				if (Options.RenderFPS <= 0) {
					strcpy(buffer, "Monitor");
				} else {
					snprintf(buffer, sizeof(buffer), "%d FPS", Options.RenderFPS);
				}
				Row_Cycler(canvas, cx, y, cw, "Frame rate cap", buffer, OS_RENDER_FPS);
				char const * filter = "Linear";
				if (Options.ScaleMode == VIDEO_SCALE_PIXELART) filter = "Pixel art";
				if (Options.ScaleMode == VIDEO_SCALE_NEAREST) filter = "Nearest";
				Row_Cycler(canvas, cx, y, cw, "Scale filter", filter, OS_SCALEMODE);
				Row_Toggle(canvas, cx, y, cw, "Integer scaling", Options.IntegerScaling, OS_INTEGER);
				Row_Cycler(canvas, cx, y, cw, "Movie filter", MovieView::Filter_Info(Options.MovieFilter).Label, OS_MOVIE_FILTER);
				Row_Cycler(canvas, cx, y, cw, "Movie shape", MovieView::Shape_Info(Options.MovieShape).Label, OS_MOVIE_SHAPE);

				// HDR10 output: the rows say what the game is sending and what Windows reports for the display.
				VideoHdrStatus const hdr = Video_Hdr_Status();
				y = Group(canvas, cx, y + OPTIONS_NEXT_GROUP, cw, "HDR", "HIGH DYNAMIC RANGE", SHELL_AMBER, 3);
				char const * const hdr_modes[] = {"Auto", "On", "Off"};
				if (!hdr.Available) {
					snprintf(buffer, sizeof(buffer), "%s (not with this renderer)", hdr_modes[std::clamp(Options.HdrOutput, 0, 2)]);
				} else {
					snprintf(buffer, sizeof(buffer), "%s (%s)", hdr_modes[std::clamp(Options.HdrOutput, 0, 2)], hdr.Active ? "HDR10" : "SDR");
				}
				Row_Cycler(canvas, cx, y, cw, "HDR output", buffer, OS_HDR_OUTPUT, hdr.Available);
				if (Options.HdrPaperWhite > 0) {
					snprintf(buffer, sizeof(buffer), "%d nits", Options.HdrPaperWhite);
				} else if (hdr.SystemWhite > 0.0f) {
					snprintf(buffer, sizeof(buffer), "Windows (%.0f nits)", hdr.SystemWhite);
				} else {
					strcpy(buffer, "Windows");
				}
				Row_Cycler(canvas, cx, y, cw, "Paper white", buffer, OS_HDR_PAPER_WHITE, hdr.Active);
				if (Options.HdrPeakBrightness < 0) {
					strcpy(buffer, "Off");
				} else if (Options.HdrPeakBrightness > 0) {
					snprintf(buffer, sizeof(buffer), "%d nits", Options.HdrPeakBrightness);
				} else if (hdr.DisplayPeak > 0.0f) {
					snprintf(buffer, sizeof(buffer), "Display (%.0f nits)", hdr.DisplayPeak);
				} else {
					strcpy(buffer, "Display");
				}
				Row_Cycler(canvas, cx, y, cw, "Peak brightness", buffer, OS_HDR_PEAK, hdr.Active);

				y = Group(canvas, cx, y + OPTIONS_NEXT_GROUP, cw, "SHD", "SHROUD", SHELL_BLUE, 1);
				float const feather = std::clamp(Options.ShroudFeatherWidth, MapBounds::SHROUD_FEATHER_MIN, MapBounds::SHROUD_FEATHER_MAX);
				snprintf(buffer, sizeof(buffer), "%.1f", feather);
				Row_Slider(canvas, cx, y, cw, "Soft edge width", (feather - MapBounds::SHROUD_FEATHER_MIN) / (MapBounds::SHROUD_FEATHER_MAX - MapBounds::SHROUD_FEATHER_MIN), OS_SHROUD_FEATHER, buffer);

				y = Group(canvas, c2, SHELL_BODY_Y, cw, "AA", "ANTI-ALIASING & FILTERING", SHELL_GREEN, 4);
				Row_Cycler(canvas, c2, y, cw, "Anti-aliasing", AA3D::AntiAlias_Label(AA3DOptions.AntiAliasMode), OS_ANTI_ALIAS);
				Row_Cycler(canvas, c2, y, cw, "Anisotropic filtering", AA3D::Aniso_Label(AA3DOptions.AnisoMode), OS_ANISO_MODE);
				Row_Cycler(canvas, c2, y, cw, "World supersampling", AA3D::WorldSsaa_Label(AA3DOptions.WorldSsaaMode), OS_WORLD_SSAA);
				int const sharpen3d = AA3D::Clamp_Sharpen(AA3DOptions.Sharpen3D);
				if (sharpen3d <= 0) {
					strcpy(buffer, "Off");
				} else {
					snprintf(buffer, sizeof(buffer), "%d%%", sharpen3d);
				}
				Row_Slider(canvas, c2, y, cw, "3D sharpening", AA3D::Sharpen_Fraction(sharpen3d), OS_SHARPEN_3D, buffer);

				y = Group(canvas, c2, y + OPTIONS_NEXT_GROUP, cw, "MON", "PERFORMANCE MONITOR", SHELL_BLUE, 8);
				Row_Cycler(canvas, c2, y, cw, "Performance overlay", PerfMonMath::Mode_Label(PerfMonOptions.Mode), OS_PERFMON_MODE);
				Row_Cycler(canvas, c2, y, cw, "Overlay corner", PerfMonMath::Corner_Label(PerfMonOptions.Corner), OS_PERFMON_CORNER);
				int const pm_opacity = PerfMonMath::Clamp_Opacity(PerfMonOptions.Opacity);
				snprintf(buffer, sizeof(buffer), "%d%%", pm_opacity);
				Row_Slider(canvas, c2, y, cw, "Overlay opacity", static_cast<float>(pm_opacity - 50) / 50.0f, OS_PERFMON_OPACITY, buffer);
				snprintf(buffer, sizeof(buffer), "%d%%", PerfMonMath::Clamp_Scale(PerfMonOptions.Scale));
				Row_Cycler(canvas, c2, y, cw, "Overlay scale", buffer, OS_PERFMON_SCALE);
				int const pm_spike = PerfMonMath::Clamp_Spike_Threshold(PerfMonOptions.SpikeThresholdMs);
				if (pm_spike <= 0) {
					strcpy(buffer, "Off");
				} else {
					snprintf(buffer, sizeof(buffer), "%d ms", pm_spike);
				}
				Row_Cycler(canvas, c2, y, cw, "Spike threshold", buffer, OS_PERFMON_SPIKE);
				Row_Toggle(canvas, c2, y, cw, "Auto-log matches", PerfMonOptions.AutoLog, OS_PERFMON_AUTOLOG);
				bool const pm_logging = PerfMon::Is_Logging();
				Row_Toggle(canvas, c2, y, cw, "Log performance now", pm_logging, OS_PERFMON_LOG_NOW, pm_logging ? "REC" : nullptr);
				Row(canvas, c2, y, cw, "Perf logs folder");
				Row_Tip(c2, y, cw, "Opens Debug\\PerfLogs where CSV logs and JSON summaries are saved.");
				Button(canvas, c2 + cw - 32.0f - 360.0f, y + 18.0f, 360.0f, 64.0f, "OPEN FOLDER", OP_PERFMON_OPEN_LOGS, 0, false);
				y += 100.0f;
			} else if (VideoPage == 1) {
				float y = Group(canvas, cx, SHELL_BODY_Y, cw, "QLT", "WORLD AND EFFECTS", SHELL_BLUE, 12);
				char const * const detail[] = {"Low", "Medium", "High"};
				int level = std::clamp(Options.DetailLevel, 0, OptionsClass::MAX_DETAIL_SETTING - 1);
				Row_Slider(canvas, cx, y, cw, "Detail", level / (float)(OptionsClass::MAX_DETAIL_SETTING - 1), OS_DETAIL, detail[level]);
				Row_Toggle(canvas, cx, y, cw, "Water reflections", Options.Reflections, OS_REFLECTIONS);
				Row_Toggle(canvas, cx, y, cw, "Moving water", Options.WaterDisplacement, OS_WATER_DISPLACEMENT);
				Row_Toggle(canvas, cx, y, cw, "Land beyond the edge", Options.EdgeScenery, OS_EDGE_SCENERY);
				Row_Toggle(canvas, cx, y, cw, "Building lights at night", Options.BuildingNightLights, OS_NIGHT_LIGHTS);
				Row_Toggle(canvas, cx, y, cw, "Emergency flares", Options.EmergencyFlares, OS_EMERGENCY_FLARES);
				Row_Toggle(canvas, cx, y, cw, "Low-power interference", Options.LowPowerInterference, OS_LOW_POWER_INTERFERENCE);
				Row_Toggle(canvas, cx, y, cw, "Soft terrain slopes", Options.SoftTerrain, OS_SOFT_TERRAIN);
				Row_Toggle(canvas, cx, y, cw, "Ground variation", Options.GroundVariation, OS_GROUND_VARIATION);
				Row_Toggle(canvas, cx, y, cw, "Grass blades", Options.GrassBlades, OS_GRASS_BLADES);
				Row_Cycler(canvas, cx, y, cw, "Urban crowds", CrowdMath::Density_Name(Options.CrowdDensity), OS_CROWD_DENSITY);
				Row_Cycler(canvas, cx, y, cw, "Vehicle tracks", TrackMath::Quality_Name(Options.TrackQuality), OS_VEHICLE_TRACKS);
			} else {
				float y = Group(canvas, cx, SHELL_BODY_Y, cw, "ANI", "ANIMATION", SHELL_BLUE, 3);
				Row_Toggle(canvas, cx, y, cw, "Smooth animation", Options.SmoothStructureAnims, OS_SMOOTH_STRUCT);
				Row_Toggle(canvas, cx, y, cw, "Smooth turning", Options.SmoothTurning, OS_SMOOTH_TURNING);
				char const * const idle[] = {"Off", "Subtle", "All"};
				Row_Cycler(canvas, cx, y, cw, "Vehicle idle animations", idle[std::clamp(Options.VehicleIdleAnimations, 0, 2)], OS_IDLE_ANIM);

				y = Group(canvas, cx, y + OPTIONS_NEXT_GROUP, cw, "HD", "HD ARTWORK", SHELL_BLUE, 2);
				Row_Toggle(canvas, cx, y, cw, "Fortified buildings", Options.GarrisonArt, OS_GARRISON_ART);
				Row_Toggle(canvas, cx, y, cw, "Full detail when zoomed", Options.ZoomDetail, OS_ZOOM_DETAIL);

				y = Group(canvas, cx, y + OPTIONS_NEXT_GROUP, cw, "DST", "DESTRUCTION", SHELL_AMBER, 6);
				Row_Toggle(canvas, cx, y, cw, "Damage detail", Options.DamageDetail, OS_DAMAGE_DETAIL);
				Row_Toggle(canvas, cx, y, cw, "Building collapse", Options.BuildingCollapse, OS_BUILDING_COLLAPSE);
				char const * const collapse[] = {"Classic", "Crush", "Fall"};
				Row_Cycler(canvas, cx, y, cw, "Collapse style", collapse[std::clamp(Options.CollapseStyle, 0, 2)], OS_COLLAPSE_STYLE, Options.BuildingCollapse);
				Row_Toggle(canvas, cx, y, cw, "Vehicle destruction", Options.VehicleDestruction, OS_VEHICLE_DESTRUCTION);
				Row_Toggle(canvas, cx, y, cw, "Infantry ragdolls", Options.InfantryRagdolls, OS_INFANTRY_RAGDOLLS);
				char const * const sparks[] = {"Off", "Normal", "Strong"};
				Row_Cycler(canvas, cx, y, cw, "Impact sparks", sparks[std::clamp(Options.ImpactSparks, 0, 2)], OS_IMPACT_SPARKS);
			}
			Draw_Preview(canvas);
			break;
		}

		case OPS_AUDIO: {
			bool const audio = Audio_Available();
			if (AudioPage == 0) {
				float const level_row = 150.0f;
				float y = Group(canvas, cx, SHELL_BODY_Y, cw, "LVL", "MASTER MIX", SHELL_AMBER, 4, level_row);
				char const * const presets[] = {"Standard", "Cinematic", "Competitive", "Headphones"};
				Row_Cycler(canvas, cx, y, cw, "Mix preset", presets[std::clamp(Options.AudioMixPreset, 0, 3)], OS_MIX_PRESET, audio, level_row);
				auto level = [&](char const * label, int setting, float value) {
					float const fraction = std::round(value * 10.0f) / 10.0f;
					snprintf(buffer, sizeof(buffer), "%d%%", (int)std::lround(fraction * 100.0f));
					Row_Slider(canvas, cx, y, cw, label, fraction, setting, buffer, audio, level_row);
				};
				level("Music", OS_MUSIC, Options.ScoreVolume);
				level("Effects", OS_SOUND, Options.SoundVolume);
				level("Announcer", OS_VOICE, Options.VoiceVolume);

				float const lower = y + OPTIONS_NEXT_GROUP;
				y = Group(canvas, cx, lower, cw, "VOX", "VOICES", SHELL_AMBER, 5);
				Row_Toggle(canvas, cx, y, cw, "New announcer lines", Options.IsExtendedAnnouncer, OS_ANNOUNCER, nullptr, audio);
				float const duck = OptionChoice::Duck_Level(Options.IsAnnouncerDuck, Options.AnnouncerDuckAmount);
				snprintf(buffer, sizeof(buffer), duck <= 0.0f ? "Off" : "%.1f dB", duck * AnnounceDuck::Tuning().DepthDb);
				Row_Slider(canvas, cx, y, cw, "Duck for announcer", duck, OS_ANNOUNCER_DUCK, buffer, audio);
				Row_Toggle(canvas, cx, y, cw, "Extended unit voices", Options.IsExtendedUnitVoices, OS_UNIT_VOICES, nullptr, audio);
				Row_Toggle(canvas, cx, y, cw, "Idle chatter", Options.IsIdleChatter, OS_IDLE_CHATTER, nullptr, audio);
				snprintf(buffer, sizeof(buffer), "%d%%", (int)std::lround(Options.ChatterVolume * 100.0f));
				Row_Slider(canvas, cx, y, cw, "Chatter level", Options.ChatterVolume, OS_CHATTER_LEVEL, buffer, audio && (Options.IsExtendedUnitVoices || Options.IsIdleChatter));

				y = Group(canvas, c2, SHELL_BODY_Y, cw, "MUS", "MUSIC", SHELL_GREEN, 6);
				snprintf(buffer, sizeof(buffer), "%d / %d active", (int)Tracks.size(), (int)AllTracks.size());
				canvas.Text(c2 + cw - 460.0f, y - 58.0f, buffer, SHELL_FONT_MONO, 25.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.06f);
				Button(canvas, c2 + cw - 428.0f, y - 70.0f, 396.0f, 56.0f, "EDIT PLAYLIST", OP_PLAYLIST_OPEN, 0, false);
				Tip(c2 + cw - 428.0f, y - 70.0f, 396.0f, 56.0f, "Choose which tracks play or preview a track.");
				CompactPlayer = {c2 + 16.0f, y + 8.0f, cw - 32.0f, 284.0f};
				if (PlaylistOpen) Motion_Lift(CompactPlayer);
				if (!PlaylistOpen) {
					Draw_Player_Bar(canvas, CompactPlayer.X, CompactPlayer.Y, CompactPlayer.W, CompactPlayer.H, true);
				}
				y += 300.0f;
				auto const classic_mode = static_cast<AudioDsp::ClassicMusicMode>(std::clamp(ClassicMusicEnhance, 0, (int)AudioDsp::CLASSIC_MUSIC_COUNT - 1));
				Row_Cycler(canvas, c2, y, cw, "Enhance classic music", AudioDsp::Classic_Music_Mode_Name(classic_mode), OS_CLASSIC_MUSIC_ENHANCE, audio);
				Row_Toggle(canvas, c2, y, cw, "Dynamic music", Options.IsDynamicMusic, OS_DYNAMIC_MUSIC, nullptr, audio);
				Row_Toggle(canvas, c2, y, cw, "Fade between tracks", Options.IsScoreFade, OS_FADE, nullptr, audio);

				y = Group(canvas, c2, lower, cw, "MIX", "EFFECTS MIX", SHELL_BLUE, 5);
				struct { char const * Label; int Setting; } const mix_rows[] = {
					{"Weapons", OS_FX_WEAPONS}, {"Explosions and impacts", OS_FX_EXPLOSIONS}, {"Other effects", OS_FX_OTHER},
					{"Income tick", OS_FX_INCOME}
				};
				for (auto const & row : mix_rows) {
					float const value = *Ambient_Setting(row.Setting);
					snprintf(buffer, sizeof(buffer), "%d%%", (int)std::lround(value * 100.0f));
					Row_Slider(canvas, c2, y, cw, row.Label, value, row.Setting, buffer, audio);
				}
				Row_Toggle(canvas, c2, y, cw, "Destruction and impact foley", Options.IsFoleyDestruction, OS_FOLEY_DESTRUCTION, nullptr, audio);
			} else {
				float y = Group(canvas, cx, SHELL_BODY_Y, cw, "AMB", "AMBIENT", SHELL_BLUE, 8);
				Row_Toggle(canvas, cx, y, cw, "Ambient sounds", Options.IsAmbient, OS_AMBIENT, nullptr, audio);
				struct { char const * Label; int Setting; } const ambient_rows[] = {
					{"Overall level", OS_AMBIENTLEVEL}, {"Vehicles", OS_AMB_VEHICLES}, {"Infantry", OS_AMB_INFANTRY},
					{"Aircraft", OS_AMB_AIRCRAFT}, {"Weather and events", OS_AMB_WEATHER}, {"Base", OS_AMB_BASE},
					{"Environment", OS_AMB_ENVIRONMENT}
				};
				for (auto const & row : ambient_rows) {
					float const value = *Ambient_Setting(row.Setting);
					snprintf(buffer, sizeof(buffer), "%d%%", (int)std::lround(value * 100.0f));
					Row_Slider(canvas, cx, y, cw, row.Label, value, row.Setting, buffer, audio && Options.IsAmbient);
				}

				y = Group(canvas, c2, SHELL_BODY_Y, cw, "DSP", "ACOUSTICS", SHELL_AMBER, 3);
				Row_Toggle(canvas, c2, y, cw, "Acoustic reverb", Options.IsAcousticReverb, OS_ACOUSTIC_REVERB, nullptr, audio);
				Row_Toggle(canvas, c2, y, cw, "Blast concussion", Options.IsSuperweaponConcussion, OS_BLAST_CONCUSSION, nullptr, audio);
				bool const forced = Preset_Crossfeed();
				Row_Toggle(canvas, c2, y, cw, "Headphone crossfeed", forced || Options.IsHeadphoneCrossfeed,
					OS_HEADPHONE_CROSSFEED, forced ? "HEADPHONES PRESET" : nullptr, audio && !forced);

				y = Group(canvas, c2, y + OPTIONS_NEXT_GROUP, cw, "COM", "RADIO", SHELL_BLUE, 3);
				Row_Toggle(canvas, c2, y, cw, "Radio voice filter", Options.IsRadioVoiceFilter, OS_RADIO_VOICE_FILTER, nullptr, audio);
				Row_Toggle(canvas, c2, y, cw, "Spatial command voices", Options.IsSpatialCommandVoices, OS_SPATIAL_CMD_VOICES, nullptr, audio);
				Row_Toggle(canvas, c2, y, cw, "Ion storm interference", Options.IsIonStormRadio, OS_ION_RADIO, nullptr, audio);

				y = Group(canvas, c2, y + OPTIONS_NEXT_GROUP, cw, "UI", "INTERFACE", SHELL_BLUE, 2);
				Row_Toggle(canvas, c2, y, cw, "Building select sounds", Options.IsBuildingSelectSounds, OS_BUILDING_SELECT, nullptr, audio);
				Row_Toggle(canvas, c2, y, cw, "Diegetic UI audio", Options.IsDiegeticUiAudio, OS_DIEGETIC_UI_AUDIO, nullptr, audio);
			}
			break;
		}

		case OPS_INTERFACE: {
			char buffer[32];
			float y = Group(canvas, cx, SHELL_BODY_Y, cw, "HUD", "TEXT AND HINTS", SHELL_AMBER, 10);
			Row_Toggle(canvas, cx, y, cw, "Sidebar captions", Options.SidebarCameoText, OS_CAMEOTEXT);
			Row_Toggle(canvas, cx, y, cw, "Tooltips", Options.ToolTips, OS_TOOLTIPS);
			Row_Toggle(canvas, cx, y, cw, "Show shortcut hints", Options.ShowKeyHints, OS_KEYHINTS);
			Row_Cycler(canvas, cx, y, cw, "HUD colours", AccessOptions.HudHouseColour ? "House" : "Side", OS_ACCESS_HUDCOLOUR);
			Row_Toggle(canvas, cx, y, cw, "House-colour logos", AccessOptions.HouseLogos, OS_ACCESS_HOUSELOGOS);
			snprintf(buffer, sizeof(buffer), "%d%%", std::clamp(AccessOptions.HudPopupBackground, 0, 100));
			Row_Slider(canvas, cx, y, cw, "Pop-up background", std::clamp(AccessOptions.HudPopupBackground, 0, 100) / 100.0f, OS_ACCESS_POPUP_BG, buffer);
			Row_Toggle(canvas, cx, y, cw, "Holotable menu", Options.HoloShell, OS_HOLOSHELL);
			static char const * const shell_themes[4] = {"Auto", "Unassigned", "GDI", "Nod"};
			Row_Cycler(canvas, cx, y, cw, "Shell theme", shell_themes[std::clamp(Options.ShellTheme, 0, 3)], OS_SHELLTHEME);
			Row_Toggle(canvas, cx, y, cw, "Skip intro", Options.SkipIntro, OS_SKIPINTRO);
			Row(canvas, cx, y, cw, "Quick replies");
			Row_Tip(cx, y, cw, "The ready-made lines behind the Chat button in a match. Here you change their words and icons.");
			Button(canvas, cx + cw - 32.0f - 360.0f, y + 18.0f, 360.0f, 64.0f, "EDIT", OP_REPLIES_OPEN, 0, false);
			Row_Rule(canvas, cx + 32.0f, y + 98.0f, cw - 64.0f);
			y += 100.0f;

			y = Group(canvas, c2, SHELL_BODY_Y, cw, "UNT", "UNITS", SHELL_GREEN, 6);
			char const * const bars[OptionChoice::BARS_COUNT] = {"Selected only", "Damaged vehicles", "Damaged units and structures", "All visible"};
			Row_Cycler(canvas, c2, y, cw, "Health bars", bars[OptionChoice::Bars_Choice(AccessOptions.HealthBars, Options.DamagedHealthBars)], OS_ACCESS_HEALTHBARS);
			Row_Toggle(canvas, c2, y, cw, "HD unit indicators", Options.HdUnitIndicators, OS_HDINDICATORS);
			char const * const looks[] = {"Classic", "Ring", "Arrow", "Outline"};
			Row_Cycler(canvas, c2, y, cw, "Selected units", looks[Options.HdUnitIndicators ? std::clamp(Options.UnitIndicatorStyle, 0, 3) : 0], OS_UNIT_LOOK, Options.HdUnitIndicators);
			Row_Toggle(canvas, c2, y, cw, "Show hidden objects", Options.ShowHiddenObjects, OS_HIDDEN_OBJECTS);
			Row_Toggle(canvas, c2, y, cw, "Burrowing trail", Options.BurrowTrail, OS_BURROW_TRAIL);
			Row_Toggle(canvas, c2, y, cw, "Target lines", Options.ActionLines, OS_ACTIONLINES);
			Draw_Preview(canvas);
			break;
		}

		case OPS_CONTROLS: {
			float y = Group(canvas, cx, SHELL_BODY_Y, cw, "KEY", "KEYBOARD", SHELL_BLUE, 3);
			Row(canvas, cx, y, cw, "Hotkeys");
			Row_Tip(cx, y, cw, "Opens the list of commands, where each can be given another key.");
			Button(canvas, cx + cw - 32.0f - 360.0f, y + 18.0f, 360.0f, 64.0f, "EDIT", OP_HOTKEYS, 0, false);
			Row_Rule(canvas, cx + 32.0f, y + 98.0f, cw - 64.0f);
			y += 100.0f;
			Row_Toggle(canvas, cx, y, cw, "Build grid keys", AccessOptions.HudGridKeys, OS_ACCESS_GRIDKEYS);
			Row_Toggle(canvas, cx, y, cw, "Hold the keyboard", Options.HoldKeyboard, OS_HOLD_KEYBOARD);

			y = Group(canvas, cx, y + OPTIONS_NEXT_GROUP, cw, "CAP", "CAPTURE", SHELL_BLUE, 6);
			Row_Toggle(canvas, cx, y, cw, "Copy screenshot to clipboard", CaptureOptions.CopyToClipboard, OS_CAPTURE_CLIPBOARD);
			int const clip_q = (CaptureOptions.ClipQuality >= 0 && CaptureOptions.ClipQuality < ClipPacing::CLIP_QUALITY_COUNT)
				? CaptureOptions.ClipQuality
				: ClipPacing::Default_Quality(ClipEncoder_Probe_Hardware_H264());
			Row_Cycler(canvas, cx, y, cw, "Clip quality", ClipPacing::Get_Quality_Spec(clip_q).Label, OS_CAPTURE_CLIP_QUALITY);
			Row_Toggle(canvas, cx, y, cw, "Include game audio", CaptureOptions.IncludeGameAudio, OS_CAPTURE_CLIP_AUDIO);
			Row_Cycler(canvas, cx, y, cw, "Instant replay buffer", ClipRing::Buffer_Seconds_Label(CaptureOptions.ReplayBufferSeconds), OS_CAPTURE_REPLAY_BUFFER);
			Row(canvas, cx, y, cw, "Screenshots folder");
			Row_Tip(cx, y, cw, "Opens the folder where screenshots are saved.");
			Button(canvas, cx + cw - 32.0f - 360.0f, y + 18.0f, 360.0f, 64.0f, "OPEN FOLDER", OP_CAPTURE_OPEN_FOLDER, 0, false);
			Row_Rule(canvas, cx + 32.0f, y + 98.0f, cw - 64.0f);
			y += 100.0f;
			Row(canvas, cx, y, cw, "Clips folder");
			Row_Tip(cx, y, cw, "Opens the folder where video clips are saved.");
			Button(canvas, cx + cw - 32.0f - 360.0f, y + 18.0f, 360.0f, 64.0f, "OPEN FOLDER", OP_CAPTURE_OPEN_CLIPS_FOLDER, 0, false);
			y += 100.0f;

			y = Group(canvas, c2, SHELL_BODY_Y, cw, "MSE", "MOUSE", SHELL_GREEN, 10);
			Row_Cycler(canvas, c2, y, cw, "Click scheme", Options.ClickScheme == OptionsClass::CLICK_SCHEME_MODERN ? "Modern" : "Classic", OS_CLICKSCHEME);
			Row_Toggle(canvas, c2, y, cw, "Move preview", Options.MovePreview, OS_MOVE_PREVIEW);
			Row_Toggle(canvas, c2, y, cw, "Box select skips harvesters", Options.BoxSelectSkipsHarvesters, OS_BOX_HARVESTERS);
			Row_Toggle(canvas, c2, y, cw, "Filter box selection", Options.FilterBandBoxSelection, OS_FILTER_BANDBOX);
			int scroll = (OptionsClass::MAX_SCROLL_SETTING - 1) - Options.ScrollRate;
			snprintf(buffer, sizeof(buffer), "%d", scroll + 1);
			Row_Slider(canvas, c2, y, cw, "Scroll speed", scroll / 6.0f, OS_SCROLLRATE, buffer);
			Row_Toggle(canvas, c2, y, cw, "Edge scrolling", !Options.DisableEdgeScrolling, OS_EDGESCROLL);
			Row_Toggle(canvas, c2, y, cw, "Scroll coasting", Options.ScrollMethod == 0, OS_COASTING);
			// Players zoom under the Definitive rules only; observers always (observerzoom.h).
			Row_Toggle(canvas, c2, y, cw, "Camera zoom", Options.CameraZoom, OS_CAMERA_ZOOM);
			char const * const zoomstart[] = {"Auto", "1x", "1.25x", "1.5x", "2x"};
			Row_Cycler(canvas, c2, y, cw, "Starting zoom", zoomstart[std::clamp(Options.CameraZoomStart, 0, 4)], OS_CAMERA_ZOOM_START);
			Row_Toggle(canvas, c2, y, cw, "HD cursor", Options.VectorCursor, OS_VECTOR_CURSOR);
			break;
		}

		case OPS_ACCESS: {
			int pages = 1;
			std::vector<AccessPlaceType> const places = Access_Layout(pages);
			AccessPage = std::clamp(AccessPage, 0, pages - 1);
			for (AccessPlaceType const & place : places) {
				if (place.Page != AccessPage) continue;
				AccessGroupInfoType const & info = AccessGroups[place.Group];
				float const x = place.Column == 0 ? cx : c2;
				int const rows = Access_Group_Rows(place.Group);
				float y = Group(canvas, x, place.Y, cw, info.Code, info.Title, info.Bar, rows);
				float const first = y;
				Draw_Access_Group(canvas, place.Group, x, y, cw);
				static bool _warned[AG_COUNT] = {};
				if (std::fabs((y - first) - rows * 100.0f) > 0.5f && !_warned[place.Group]) {
					_warned[place.Group] = true;
					DebugString("Accessibility page: group %s declares %d rows but drew %d\n", info.Code, rows, (int)std::lround((y - first) / 100.0f));
				}
			}
			break;
		}

		case OPS_ONLINE: {
			// The same settings as the lobbies' own settings windows.
			CnCNetSettingsType & net = CnCNet_Settings();
			std::vector<CnCNetToggleType> const & toggles = CnCNet_Toggles();
			int online = 0;
			int lobby = 0;
			// Discord has its own dedicated panel below on this page; PingUnofficialRelays is a SUN.INI key only here.
			auto left_out = [](CnCNetToggleType const & toggle) {
				return(toggle.Value == &CnCNetSettingsType::DiscordStatus || toggle.Value == &CnCNetSettingsType::DiscordInvites
					|| toggle.Value == &CnCNetSettingsType::PingUnofficial);
			};
			for (CnCNetToggleType const & toggle : toggles) if (!left_out(toggle)) (toggle.Lobby ? lobby : online)++;

			float y = Group(canvas, cx, SHELL_BODY_Y, cw, "CNC", "CNCNET", SHELL_GREEN, online + 3);
			Row(canvas, cx, y, cw, "Player profile");
			Row_Tip(cx, y, cw, "Your CnCNet name comes from the active player profile. Change profiles on the main menu.");
			std::string const nick = CnCNet_Profile_Nick();
			Icon(canvas, SHELL_ICON_PERSON, cx + cw - 48.0f, y + 50.0f, 16.0f, SHELL_GREEN);
			canvas.Text(cx + cw - 84.0f, y + 30.0f, nick.c_str(), SHELL_FONT_BODY_BOLD, 30.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
			Row_Rule(canvas, cx + 32.0f, y + 98.0f, cw - 64.0f);
			y += 100.0f;
			for (int index = 0; index < (int)toggles.size(); index++) {
				if (toggles[index].Lobby || left_out(toggles[index])) continue;
				Row(canvas, cx, y, cw, toggles[index].Label);
				Row_Tip(cx, y, cw, toggles[index].Note);
				Toggle(canvas, cx + cw - 32.0f - 96.0f, y + 26.0f, net.*(toggles[index].Value), OP_NET_TOGGLE, index, toggles[index].Available);
				Row_Rule(canvas, cx + 32.0f, y + 98.0f, cw - 64.0f);
				y += 100.0f;
			}
			char const * const modes[2] = {"Closest relay", "A relay I choose"};
			Row_Cycler(canvas, cx, y, cw, "Relay for games I host", modes[net.RelayMode != 0 ? 1 : 0], OS_NET_RELAYMODE);
			Row(canvas, cx, y, cw, "Chosen relay");
			std::string relay = net.Relay.empty() ? std::string("Not set") : net.Relay;
			canvas.Text(cx + cw - 32.0f, y + 32.0f, relay.c_str(), SHELL_FONT_MONO, 22.0f, net.Relay.empty() ? SHELL_MUTED : SHELL_SOFT, SHELL_ALIGN_RIGHT, 0.06f);
			Tip(cx + 32.0f, y, cw - 64.0f, 100.0f, "The relay your games use when the row above says A relay I choose. Pick it in the CnCNet lobby's settings.");
			y += 100.0f;

			// Other games' rooms, listed beside this game's.
			std::vector<CnCNetOtherGameType> const & games = CnCNet_Other_Games();
			int gamerows = ((int)games.size() + 1) / 2;
			float gy = y + OPTIONS_NEXT_GROUP;
			float const gh = 70.0f + 40.0f + gamerows * 76.0f;
			Panel(canvas, cx, gy, cw, gh);
			Kept.push_back({cx, gy, cw, gh});
			y = Panel_Head(canvas, cx, gy, cw, "GMS", "SHOW GAME ROOMS FROM", SHELL_AMBER) + 24.0f;
			float colw = (cw - 64.0f) / 2.0f;
			for (int index = 0; index < (int)games.size(); index++) {
				Tip(cx + 32.0f + (index % 2) * colw, y + (index / 2) * 76.0f, colw - 20.0f, 64.0f, (std::string("Also lists the rooms of ") + games[index].Name + " in the CnCNet lobby.").c_str());
				Checkbox(canvas, cx + 32.0f + (index % 2) * colw, y + (index / 2) * 76.0f, colw - 20.0f, games[index].Name, net.Shows_Game(games[index].Code), OP_NET_GAME, index);
			}

			float const epic_row = 74.0f;
			y = Group(canvas, cx, gy + gh + ACCESS_GROUP_GAP, cw, "EOS", "EPIC ONLINE SERVICES", SHELL_BLUE, Cloud.Available ? 4 : 1, epic_row);
			if (Cloud.Available) {
				Row_Toggle(canvas, cx, y, cw, "Cloud backup", Cloud.On, OS_CLOUD_BACKUP, nullptr, Cloud.Linked, epic_row);
				Fit_Line(canvas, cx + 32.0f, y + (epic_row - 32.0f) * 0.5f, cw - 64.0f, Cloud.Line.c_str(), SHELL_FONT_BODY, 26.0f, Cloud.Ink);
				Row_Tip(cx, y, cw, "The active profile's last backup. Link a profile to Epic in Player Profiles on the main menu.", epic_row);
				Row_Rule(canvas, cx + 32.0f, y + epic_row - 2.0f, cw - 64.0f);
				y += epic_row;
				Row_Toggle(canvas, cx, y, cw, "Invites from Epic friends", net.EpicInvites, OS_EPIC_INVITES, nullptr, true, epic_row);
			}
			float const right = cx + cw - 32.0f;
			Row(canvas, cx, y + (epic_row - 100.0f) * 0.5f, cw, "Legal");
			Tip(right - 936.0f, y, 480.0f, epic_row, "Open the Epic Games Terms of Service in your browser.");
			Button(canvas, right - 936.0f, y + (epic_row - 64.0f) * 0.5f, 480.0f, 64.0f, "TERMS OF SERVICE", OP_EPIC_TERMS, 0, false);
			Tip(right - 440.0f, y, 440.0f, epic_row, "Open the Epic Games Privacy Policy in your browser.");
			Button(canvas, right - 440.0f, y + (epic_row - 64.0f) * 0.5f, 440.0f, 64.0f, "PRIVACY POLICY", OP_EPIC_PRIVACY, 0, false);

			// Rows stand closer only while the overlay warning takes its own.
			char const * const hostile = Overlay_Hostile_Compat_Layer();
			float const lby_row = hostile != nullptr ? 80.0f : 100.0f;
			y = Group(canvas, c2, SHELL_BODY_Y, cw, "LBY", "LOBBIES", SHELL_BLUE, lobby + 1, lby_row);
			for (int index = 0; index < (int)toggles.size(); index++) {
				if (!toggles[index].Lobby) continue;
				Row(canvas, c2, y + (lby_row - 100.0f) * 0.5f, cw, toggles[index].Label);
				Row_Tip(c2, y, cw, toggles[index].Note, lby_row);
				Toggle(canvas, c2 + cw - 32.0f - 96.0f, y + (lby_row - 48.0f) * 0.5f, net.*(toggles[index].Value), OP_NET_TOGGLE, index, toggles[index].Available);
				Row_Rule(canvas, c2 + 32.0f, y + lby_row - 2.0f, cw - 64.0f);
				y += lby_row;
			}
			Row_Cycler(canvas, c2, y, cw, "Private messages from", CnCNet_Message_Rule(net.AllowMessages), OS_NET_MESSAGES, true, lby_row);

			y = Group(canvas, c2, y + OPTIONS_NEXT_GROUP, cw, "LAN", "LOCAL NETWORK", SHELL_AMBER, 2);
			Row_Edit(canvas, c2, y, cw, "Lobby port (UDP)", EDIT_LOBBY_PORT, std::to_string(net.LanLobbyPort));
			Row_Edit(canvas, c2, y, cw, "Match port (UDP)", EDIT_MATCH_PORT, std::to_string(net.LanGamePort));

			// The whole game's Discord switches and Social SDK account link ([Discord], mirrored to [CnCNet]; discordrpc.h).
			DiscordSettingsType const & discord = Discord_Settings();
			bool const bridge = DiscordSocial::Bridge_Installed();
			int const dsc_rows = 2 + (bridge ? 2 : 0) + (hostile != nullptr ? 1 : 0);
			float const dsc_row = (hostile != nullptr) ? 92.0f : 100.0f;
			y = Group(canvas, c2, y + OPTIONS_NEXT_GROUP, cw, "DSC", "DISCORD", SHELL_BLUE, dsc_rows, dsc_row);
			Row_Toggle(canvas, c2, y, cw, "Discord status", discord.Status && Discord_Available, OS_DISCORD_STATUS, nullptr, Discord_Available, dsc_row);
			Row_Toggle(canvas, c2, y, cw, "Discord invites", discord.Status && discord.Invites && Discord_Available, OS_DISCORD_INVITES, nullptr, discord.Status && Discord_Available, dsc_row);
			if (bridge) {
				DiscordSocialLogic::AuthStateType const & auth = DiscordSocial::Auth_State();
				bool const busy = auth.Status == DiscordSocialLogic::AuthStateType::Refreshing ||
					auth.Status == DiscordSocialLogic::AuthStateType::Authorizing ||
					auth.Status == DiscordSocialLogic::AuthStateType::Connecting;
				std::string acct_label = "Discord account";
				if (auth.Connected && !auth.Display_Or_User().empty()) {
					acct_label = "Connected: " + auth.Display_Or_User();
				}
				Fit_Line(canvas, c2 + 32.0f, y + (dsc_row - 30.0f) * 0.5f, cw - 540.0f, acct_label.c_str(), SHELL_FONT_BODY, 30.0f, SHELL_WHITE);
				Row_Tip(c2, y, cw, "Invite Discord friends to a CnCNet room or Private Play, or share room chat with Discord.", dsc_row);
				char const * btn_text = busy ? "CONNECTING" ELLIPSIS : (auth.Connected ? "DISCONNECT" : "CONNECT DISCORD");
				bool const btn_enabled = !busy && (auth.Connected || (discord.Status && Discord_Available));
				Button(canvas, c2 + cw - 32.0f - 440.0f, y + (dsc_row - 64.0f) * 0.5f, 440.0f, 64.0f, btn_text, OP_DISCORD_AUTH, auth.Connected ? 0 : 1, !auth.Connected && !busy, btn_enabled);
				Row_Rule(canvas, c2 + 32.0f, y + dsc_row - 2.0f, cw - 64.0f);
				y += dsc_row;

				std::string const status_line = auth.Status_Line(true);
				unsigned const status_color = (!auth.LastError.empty() || auth.Status == DiscordSocialLogic::AuthStateType::Error)
					? SHELL_RED : (auth.Connected ? SHELL_GREEN : SHELL_MUTED);
				Fit_Line(canvas, c2 + 32.0f, y + 32.0f, cw - 64.0f, status_line.c_str(), SHELL_FONT_BODY, 24.0f, status_color);
				if (!auth.LastError.empty()) {
					Tip(c2 + 32.0f, y, cw - 64.0f, dsc_row, auth.LastError.c_str());
				} else {
					Row_Tip(c2, y, cw, "Whether the game is connected to your Discord account right now.", dsc_row);
				}
				Row_Rule(canvas, c2 + 32.0f, y + dsc_row - 2.0f, cw - 64.0f);
				y += dsc_row;
			}
			if (hostile != nullptr) {
				canvas.Fill(c2 + 32.0f, y + 12.0f, 8.0f, dsc_row - 24.0f, SHELL_AMBER);
				bool const auto_cleared = Overlay_Hostile_Compat_Cleared();
				std::string warn_title = std::string("OVERLAY BLOCKED: Windows compatibility mode (") + hostile + ")";
				Fit_Line(canvas, c2 + 52.0f, y + 14.0f, cw - 88.0f, warn_title.c_str(), SHELL_FONT_BODY_BOLD, 24.0f, SHELL_AMBER);
				char const * fix_msg = auto_cleared
					? "Legacy 16-bit color mode was automatically cleared -- restart Game.exe for 32-bit color"
					: "Clear Properties -> Compatibility on Game.exe to enable Discord overlay";
				Fit_Line(canvas, c2 + 52.0f, y + 48.0f, cw - 88.0f, fix_msg, SHELL_FONT_BODY, 22.0f, SHELL_SOFT);
				Tip(c2 + 32.0f, y, cw - 64.0f, dsc_row, "A Windows compatibility setting on the game keeps Discord's overlay from showing in matches.");
				Row_Rule(canvas, c2 + 32.0f, y + dsc_row - 2.0f, cw - 64.0f);
				y += dsc_row;
			}
			break;
		}

		case OPS_DEVELOPER: {
			if (DevPage != 0) {
				Render_Dev_Zoom(canvas, cx, c2, cw);
				break;
			}
			// Render-only strength scales (devoptions.h); 100% is the shipped look.
			static int const light_rows[] = {DEVLOOK_SUN, DEVLOOK_DAYLIGHT, DEVLOOK_LIGHTS, DEVLOOK_VEHICLE_LIGHTS, DEVLOOK_SHADOWS, DEVLOOK_RELIEF, DEVLOOK_BLOOM, DEVLOOK_FIRE, DEVLOOK_TIBERIUM, DEVLOOK_GROUND_VARIATION, DEVLOOK_BUILDING_LAMPS};
			static int const effect_rows[] = {DEVLOOK_WATER, DEVLOOK_COMBAT, DEVLOOK_DAMAGE, DEVLOOK_FLAMES, DEVLOOK_BURROW, DEVLOOK_STRUCTURE_FX, DEVLOOK_WEATHER, DEVLOOK_HAZE, DEVLOOK_ION_STORM, DEVLOOK_GARRISON, DEVLOOK_SHROUD, DEVLOOK_IDLE_RATE};
			auto look_row = [&](float x, float & y, int group, float row_height = 100.0f) {
				float const value = std::clamp(DevOptions.Look[group], 0.0f, DEVLOOK_MAX);
				snprintf(buffer, sizeof(buffer), "%d%%", (int)std::lround(value * 100.0f));
				Row_Slider(canvas, x, y, cw, Dev_Look_Label(group), value / DEVLOOK_MAX, OS_DEV_LOOK + group, buffer, true, row_height);
			};
			float const light_row = 67.0f;
			float y = Group(canvas, cx, SHELL_BODY_Y, cw, "LGT", "LIGHT AND SHADING", SHELL_AMBER, (int)std::size(light_rows), light_row);
			for (int group : light_rows) look_row(cx, y, group, light_row);

			float const tools_row = 63.0f;
			y = Group(canvas, cx, y + OPTIONS_NEXT_GROUP, cw, "DBG", "TOOLS", SHELL_WHITE, 9, tools_row);
			Row_Toggle(canvas, cx, y, cw, "Frame stats overlay", DevOptions.FrameStats, OS_DEV_STATS, nullptr, true, tools_row);
			Row_Toggle(canvas, cx, y, cw, "Log stuck infantry animations", DevOptions.InfantryAnimLog, OS_DEV_ANIMLOG, "Log", true, tools_row);
			Row_Toggle(canvas, cx, y, cw, "HTOL demo", DevOptions.HtolDemo, OS_DEV_HTOL, nullptr, true, tools_row);
			Row_Toggle(canvas, cx, y, cw, "Epic online lobby", DevOptions.EpicLobby, OS_DEV_EPIC_LOBBY, "Test", true, tools_row);
			Row_Toggle(canvas, cx, y, cw, "Flight dynamics", DevOptions.FlightDynamics, OS_DEV_FLIGHT_DYNAMICS, nullptr, true, tools_row);
			Row_Toggle(canvas, cx, y, cw, "Ground vehicle dynamics", DevOptions.VehicleDynamics, OS_DEV_VEHICLE_DYNAMICS, nullptr, true, tools_row);
			Row_Toggle(canvas, cx, y, cw, "Soldiers jump off cliffs", DevOptions.CliffJump, OS_DEV_CLIFFJUMP, nullptr, true, tools_row);
			Row_Toggle(canvas, cx, y, cw, "First-person view", DevOptions.FpsView, OS_DEV_FPS_VIEW, "Proto", true, tools_row);
			Row(canvas, cx, y + (tools_row - 100.0f) * 0.5f, cw, "Every scale to 100%");
			Row_Tip(cx, y, cw, "Puts every slider on this page back to the normal look.", tools_row);
			Button(canvas, cx + cw - 32.0f - 360.0f, y + (tools_row - 50.0f) * 0.5f, 360.0f, 50.0f, "RESET ALL", OP_SETTING, OS_DEV_RESET, false);
			Row_Rule(canvas, cx + 32.0f, y + tools_row - 2.0f, cw - 64.0f);
			y += tools_row;

			y = Group(canvas, c2, SHELL_BODY_Y, cw, "FX", "EFFECTS", SHELL_BLUE, (int)std::size(effect_rows), 94.0f);
			for (int group : effect_rows) look_row(c2, y, group, 94.0f);

			float const ben_y = y + OPTIONS_NEXT_GROUP;
			y = Group(canvas, c2, ben_y, cw, "BEN", "TEST & NET BENCHMARK", SHELL_GREEN, 2);
			Row_Cycler(canvas, c2, y, cw, "Net profile", DevSuite::Profile_Label(DevOptions.NetBenchProfile), OS_DEV_BENCH_PROFILE);
			Row_Tip(c2, y, cw, "Runs the game's own checks and the simulated network matches, then shows a report and saves it in the Debug folder.");
			char bench_row_label[128];
			if (DevBenchRunning) {
				snprintf(bench_row_label, sizeof(bench_row_label), "Suite & net bench (running #%d" ELLIPSIS ")", DevBenchRunCount);
			} else if (DevBenchHasReport) {
				snprintf(bench_row_label, sizeof(bench_row_label), "Suite & net bench (%s #%d, %.0f ms)",
					DevBenchReport.AllPassed ? "PASS" : "FAIL",
					std::max(1, DevBenchRunCount),
					DevBenchReport.ElapsedMs);
			} else {
				snprintf(bench_row_label, sizeof(bench_row_label), "In-process suite & net bench");
			}
			Row(canvas, c2, y, cw, bench_row_label);
			if (DevBenchRunning) {
				Button(canvas, c2 + cw - 32.0f - 260.0f - 16.0f - 260.0f, y + 18.0f, 260.0f, 64.0f, "VIEW PROGRESS", OP_DEV_BENCH_VIEW, 0, true);
				Button(canvas, c2 + cw - 32.0f - 260.0f, y + 18.0f, 260.0f, 64.0f, "RUNNING" ELLIPSIS, OP_SETTING, OS_DEV_BENCH_RUN, false, false);
			} else if (DevBenchHasReport) {
				Button(canvas, c2 + cw - 32.0f - 260.0f - 16.0f - 260.0f, y + 18.0f, 260.0f, 64.0f, "VIEW REPORT", OP_DEV_BENCH_VIEW, 0, false);
				Button(canvas, c2 + cw - 32.0f - 260.0f, y + 18.0f, 260.0f, 64.0f, "RUN SUITE", OP_SETTING, OS_DEV_BENCH_RUN, true);
			} else {
				Button(canvas, c2 + cw - 32.0f - 360.0f, y + 18.0f, 360.0f, 64.0f, "RUN SUITE", OP_SETTING, OS_DEV_BENCH_RUN, true);
			}
			Row_Rule(canvas, c2 + 32.0f, y + 98.0f, cw - 64.0f);
			y += 100.0f;
			break;
		}
	}

	Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, "BACK", OP_BACK, 0, false);
	if (!Status.empty()) {
		canvas.Text(SHELL_MARGIN + SHELL_CONTENT_W, SHELL_FOOT_Y + 38.0f, Status.c_str(), SHELL_FONT_MONO, 26.0f, SHELL_RED, SHELL_ALIGN_RIGHT, 0.12f);
	}

	// A window over the page: only its own rows have tips, and they go under it.
	if (PlaylistOpen || DevBenchOpen || Confirming || RepliesOpen) {
		Clear_Tips();
		Kept.clear();
	}

	if (RepliesOpen) {
		Render_Replies(canvas);
	}

	if (PlaylistOpen) {
		Darken_Page(canvas, 170);
		float bw = 1860.0f;
		float bh = 1852.0f;
		float bx = (SHELL_DESIGN_WIDTH - bw) / 2.0f;
		float by = (SHELL_DESIGN_HEIGHT - bh) / 2.0f;
		Kept.push_back({bx, by, bw, bh});
		Hit(0.0f, 0.0f, (float)SHELL_DESIGN_WIDTH, (float)SHELL_DESIGN_HEIGHT, -2, 0);
		Modal_Backing(canvas, bx, by, bw, bh);
		Panel(canvas, bx, by, bw, bh);
		Panel_Head(canvas, bx, by, bw, "MUS", "MUSIC PLAYLIST", SHELL_GREEN);

		static char const * const filters[] = {"ALL", "TS", "REN", "TD", "RA", "FKTS"};
		unsigned const highlight = Shell_Highlight(canvas);
		float fx = bx + 32.0f;
		float fy = by + 94.0f;
		for (int f = 0; f < 6; f++) {
			float fw = 112.0f;
			bool active = (PlaylistFilter == f);
			bool hover = Is_Hover(OP_PLAYLIST_FILTER, f);
			ShellFocusInkType const mark = Shell_Open_Tab(canvas, fx, fy, fw, 52.0f, active, hover);
			canvas.Text(fx + fw / 2.0f, fy + 13.0f, filters[f], SHELL_FONT_DISPLAY, 22.0f, mark.Ink, SHELL_ALIGN_CENTER, 0.1f);
			Hit(fx, fy, fw, 52.0f, OP_PLAYLIST_FILTER, f, SHELL_HIT_BUTTON);
			fx += fw + 12.0f;
		}
		std::vector<ThemeType> filtered_tracks = Filtered_Playlist_Tracks();
		bool all_filtered_on = !filtered_tracks.empty();
		for (ThemeType t : filtered_tracks) {
			if (!Theme.Is_Enabled(t)) {
				all_filtered_on = false;
				break;
			}
		}
		canvas.Text(bx + bw - 252.0f, fy + 16.0f, "ENABLE SHOWN", SHELL_FONT_MONO, 22.0f, SHELL_SOFT, SHELL_ALIGN_RIGHT, 0.1f);
		Toggle(canvas, bx + bw - 32.0f - 96.0f, fy + 2.0f, all_filtered_on, OP_PLAYLIST_ALL, all_filtered_on ? 0 : 1, !filtered_tracks.empty());

		Draw_Player_Bar(canvas, bx + 32.0f, by + 162.0f, bw - 64.0f, 164.0f, false);

		std::vector<PlaylistRowType> rows = Build_Playlist_Rows();
		float row_left = bx + 32.0f;
		float roww = bw - 88.0f;
		float toggle_x = row_left + roww - 112.0f;
		float col_title_x = row_left + 22.0f;
		float col_title_w = 590.0f;
		float col_artist_x = row_left + 634.0f;
		float col_artist_w = 420.0f;
		float col_audio_x = row_left + 1078.0f;
		float col_tag_x = row_left + 1208.0f;
		float col_time_x = toggle_x - 130.0f;

		float heady = by + 344.0f;
		canvas.Text(col_title_x, heady, "TRACK", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
		canvas.Text(col_artist_x, heady, "ARTIST(S)", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
		canvas.Text(col_audio_x, heady, "AUDIO", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
		canvas.Text(col_tag_x, heady, "TAG", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
		canvas.Text(col_time_x, heady, "TIME", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);
		canvas.Text(toggle_x + 48.0f, heady, "ACTIVE", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.12f);

		float listy = heady + 36.0f;
		float listh = bh - (listy - by) - 128.0f;
		float rowh = 64.0f;
		PlaylistRows = std::max(1, (int)(listh / rowh));
		int max_scroll = std::max(0, (int)rows.size() - PlaylistRows);
		PlaylistScroll = std::clamp(PlaylistScroll, 0, max_scroll);

		static char const * const section_titles[] = {
			"TIBERIAN SUN",
			"RENEGADE",
			"TIBERIAN DAWN",
			"RED ALERT",
			"FRANK KLEPACKI & THE TIBERIAN SONS",
		};
		ThemeType playing_row = Theme.What_Is_Playing();
		for (int i = 0; i < PlaylistRows && PlaylistScroll + i < (int)rows.size(); i++) {
			PlaylistRowType const & item = rows[PlaylistScroll + i];
			float ry = listy + i * rowh;
			if (item.Theme == THEME_NONE) {
				int cat_active = 0;
				int cat_total = 0;
				for (ThemeType t : AllTracks) {
					if (Playlist_Category(t) == item.Category) {
						cat_total++;
						if (Theme.Is_Enabled(t)) cat_active++;
					}
				}
				canvas.Fill(row_left, ry + 12.0f, 6.0f, rowh - 24.0f, highlight);
				canvas.Text(row_left + 18.0f, ry + 17.0f, section_titles[item.Category], SHELL_FONT_MONO, 24.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.12f);
				snprintf(buffer, sizeof(buffer), "%d / %d ACTIVE", cat_active, cat_total);
				canvas.Text(row_left + roww - 16.0f, ry + 19.0f, buffer, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.08f);
				Shell_Row_Rule(canvas, row_left, ry + rowh - 4.0f, roww);
				continue;
			}

			ThemeType theme = item.Theme;
			bool on = Theme.Is_Enabled(theme);
			bool const is_playing = theme == playing_row && (Theme.Still_Playing() || Theme.Is_Player_Paused());
			if (is_playing || Is_Hover(OP_PLAYLIST_PLAY, theme)) Shell_Quiet_Ground(canvas, row_left, ry, roww, rowh - 4.0f);
			Shell_Row_Rule(canvas, row_left, ry + rowh - 4.0f, roww);
			if (is_playing) {
				canvas.Fill(row_left, ry, 6.0f, rowh - 4.0f, highlight);
			}

			std::string tag;
			std::string title = Format_Playlist_Title(theme, tag);
			Marquee(canvas, col_title_x, ry + 16.0f, col_title_w, title.c_str(), SHELL_FONT_BODY, 25.0f, on ? SHELL_WHITE : SHELL_MUTED);
			Marquee(canvas, col_artist_x, ry + 18.0f, col_artist_w, Playlist_Artist(theme), SHELL_FONT_BODY, 22.0f, on ? SHELL_SOFT : SHELL_MUTED);

			int ch = Theme.Track_Channels(theme);
			char const * ch_str = (ch == 2) ? "STEREO" : (ch == 1 ? "MONO" : "--");
			unsigned const ch_col = on && ch ? SHELL_SOFT : SHELL_MUTED;
			canvas.Text(col_audio_x, ry + 20.0f, ch_str, SHELL_FONT_MONO, 19.0f, ch_col, SHELL_ALIGN_LEFT, 0.08f);

			if (is_playing) {
				canvas.Text(col_tag_x, ry + 20.0f, Theme.Is_Player_Paused() ? "PAUSED" : "PLAYING", SHELL_FONT_MONO, 19.0f, highlight, SHELL_ALIGN_LEFT, 0.08f);
			} else {
				if (tag.empty() || tag == "FKTS") {
					tag = Playlist_Extra_Tag(theme);
				} else if (tag == "CS") {
					tag = "COUNTERSTRIKE";
				} else if (tag == "AM") {
					tag = "AFTERMATH";
				} else if (tag == "Bonus, AM") {
					tag = "AFTERMATH";
				} else if (tag == "Bonus, CS") {
					tag = "COUNTERSTRIKE";
				} else if (tag == "Bonus, CO") {
					tag = "COVERT OPS";
				}
				if (!tag.empty()) {
					for (char & c : tag) c = (char)toupper((unsigned char)c);
					Marquee(canvas, col_tag_x, ry + 20.0f, (col_time_x - 80.0f) - col_tag_x, tag.c_str(), SHELL_FONT_MONO, 18.0f, SHELL_MUTED, 0.08f);
				}
			}

			int length = Theme.Track_Length(theme);
			snprintf(buffer, sizeof(buffer), "%d:%02d", length / 60, length % 60);
			canvas.Text(col_time_x, ry + 18.0f, buffer, SHELL_FONT_MONO, 22.0f, on ? SHELL_SOFT : SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.06f);

			if (Player_Available()) {
				Hit(row_left, ry, (toggle_x - 104.0f) - row_left, rowh - 4.0f, OP_PLAYLIST_PLAY, theme, SHELL_HIT_BUTTON);
				Tip(row_left, ry, (toggle_x - 104.0f) - row_left, rowh - 4.0f, "Click to hear the track.");
			}
			Toggle(canvas, toggle_x, ry + 8.0f, on, OP_PLAYLIST_TOGGLE, theme, true);
		}

		float const track_h = PlaylistRows * rowh - 4.0f;
		if (PlaylistBar.Draw(canvas, bx + bw - 16.0f, listy, track_h, (int)rows.size(), PlaylistRows, PlaylistScroll, Is_Hover_Id(OP_PLAYLIST_SCROLL))) {
			float const width = ShellRowScrollClass::WIDTH;
			Hit(bx + bw - 16.0f - width, listy, width, track_h, OP_PLAYLIST_SCROLL, 0, SHELL_HIT_DRAG);
		}

		snprintf(buffer, sizeof(buffer), "%d / %d TRACKS ACTIVE", (int)Tracks.size(), (int)AllTracks.size());
		canvas.Text(bx + 36.0f, by + bh - 84.0f, buffer, SHELL_FONT_MONO, 21.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.08f);
		Button(canvas, bx + bw - 32.0f - 440.0f, by + bh - 120.0f, 440.0f, 96.0f, "CLOSE", OP_PLAYLIST_CLOSE, 0, true);
	}

	if (DevBenchOpen && (DevBenchRunning || DevBenchHasReport)) {
		Darken_Page(canvas, 180);
		float bw = 2460.0f;
		float bh = 1440.0f;
		float bx = (SHELL_DESIGN_WIDTH - bw) / 2.0f;
		float by = (SHELL_DESIGN_HEIGHT - bh) / 2.0f;
		Kept.push_back({bx, by, bw, bh});
		Hit(0.0f, 0.0f, (float)SHELL_DESIGN_WIDTH, (float)SHELL_DESIGN_HEIGHT, -2, 0);
		Modal_Backing(canvas, bx, by, bw, bh);
		Panel(canvas, bx, by, bw, bh);

		DWORD const now_tick = GetTickCount();
		if (DevBenchRunning && DevBenchJob) {
			int completed = 0;
			int total = 0;
			int contracts_done = 0;
			int contracts_total = 0;
			int sims_done = 0;
			int sims_total = 0;
			int passed_so_far = 0;
			int failed_so_far = 0;
			bool running_ctest = false;
			bool worker_done = DevBenchJob->Done.load(std::memory_order_acquire);
			std::string stage;
			std::string current_item;
			std::vector<DevBenchLiveItemType> live_items;
			{
				std::lock_guard<std::mutex> lock(DevBenchJob->Mutex);
				completed = DevBenchJob->CompletedSteps;
				total = DevBenchJob->TotalSteps;
				contracts_done = DevBenchJob->ContractsDone;
				contracts_total = DevBenchJob->ContractsTotal;
				sims_done = DevBenchJob->SimsDone;
				sims_total = DevBenchJob->SimsTotal;
				passed_so_far = DevBenchJob->PassedSoFar;
				failed_so_far = DevBenchJob->FailedSoFar;
				running_ctest = DevBenchJob->RunningCTest;
				stage = DevBenchJob->Stage;
				current_item = DevBenchJob->CurrentItem;
				live_items = DevBenchJob->LiveItems;
			}

			DWORD const elapsed_ui = now_tick - DevBenchRunStartTick;
			int shown_count = (int)live_items.size();
			if (worker_done && elapsed_ui < DEVBENCH_MIN_VISUAL_MS && !live_items.empty()) {
				float const sweep = std::clamp(elapsed_ui / (float)DEVBENCH_MIN_VISUAL_MS, 0.08f, 1.0f);
				shown_count = std::clamp((int)std::ceil(sweep * (float)live_items.size()), 1, (int)live_items.size());
				contracts_done = 0;
				sims_done = 0;
				passed_so_far = 0;
				failed_so_far = 0;
				for (int i = 0; i < shown_count; i++) {
					if (live_items[i].Stage == "CONTRACTS") contracts_done++;
					else if (live_items[i].Stage == "NET/PING SIM") sims_done++;
					if (live_items[i].Passed) passed_so_far++;
					else failed_so_far++;
				}
				completed = shown_count;
				stage = live_items[shown_count - 1].Stage;
				current_item = live_items[shown_count - 1].Name;
				running_ctest = false;
			}

			Panel_Head(canvas, bx, by, bw, "BEN",
				DevBenchRunningCTest ? "DEV SUITE & EXTERNAL CTEST \xE2\x80\x94 RUNNING" : "DEV SUITE & NET/PING BENCHMARK \xE2\x80\x94 RUNNING",
				SHELL_AMBER);

			float sy = by + 98.0f;
			canvas.Fill(bx + 32.0f, sy, bw - 64.0f, 116.0f, SHELL_PANEL2);
			int const pulse = ((now_tick / 220) % 2 == 0) ? 255 : 190;
			canvas.Fill(bx + 48.0f, sy + 16.0f, 140.0f, 56.0f, SHELL_AMBER, pulse);
			canvas.Text(bx + 118.0f, sy + 27.0f, "RUN", SHELL_FONT_DISPLAY, 30.0f, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.12f);

			char elapsed_buf[32];
			if (elapsed_ui < 1000) {
				snprintf(elapsed_buf, sizeof(elapsed_buf), "%u MS", (unsigned)elapsed_ui);
			} else {
				snprintf(elapsed_buf, sizeof(elapsed_buf), "%.1f S", elapsed_ui / 1000.0f);
			}
			char bench_buf[256];
			snprintf(bench_buf, sizeof(bench_buf),
				"RUN #%d   \xE2\x80\xA2   CONTRACTS %d/%d   \xE2\x80\xA2   SIMS %d/%d   \xE2\x80\xA2   ELAPSED %s",
				DevBenchRunCount,
				contracts_done, contracts_total,
				sims_done, sims_total,
				elapsed_buf);
			canvas.Text(bx + 212.0f, sy + 16.0f, bench_buf, SHELL_FONT_MONO, 24.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.08f);

			static char const * const dots[] = {".", "..", "..."};
			char const * const spin = dots[(now_tick / 250) % 3];
			snprintf(bench_buf, sizeof(bench_buf), "STAGE: %s   \xE2\x80\xA2   %s%s",
				stage.empty() ? "RUNNING" : stage.c_str(),
				current_item.empty() ? "Executing" : current_item.c_str(),
				spin);
			Marquee(canvas, bx + 212.0f, sy + 50.0f, bw - 260.0f, bench_buf, SHELL_FONT_MONO, 20.0f, SHELL_AMBER, 0.06f);

			float const track_x = bx + 48.0f;
			float const track_y = sy + 90.0f;
			float const track_w = bw - 96.0f;
			float const track_h = 12.0f;
			canvas.Fill(track_x, track_y, track_w, track_h, SHELL_RULE);
			float const frac = (total > 0) ? std::clamp(completed / (float)total, 0.03f, 1.0f) : 0.08f;
			float const fill_w = track_w * frac;
			canvas.Fill(track_x, track_y, fill_w, track_h, SHELL_AMBER);
			if (running_ctest) {
				float const sweep_w = std::max(140.0f, track_w * 0.18f);
				float const sweep_phase = (float)(now_tick % 1200) / 1200.0f;
				float const sweep_x = track_x + (track_w - sweep_w) * sweep_phase;
				canvas.Fill(sweep_x, track_y, sweep_w, track_h, SHELL_WHITE, 210);
			} else if (fill_w > 12.0f) {
				canvas.Fill(track_x + fill_w - 10.0f, track_y, 10.0f, track_h, SHELL_WHITE, 220);
			}

			float const row_left = bx + 32.0f;
			float const roww = bw - 64.0f;
			float const listy = sy + 132.0f;
			float const listh = bh - (listy - by) - 118.0f;
			float const rowh = 56.0f;
			int const visible_rows = std::max(2, (int)(listh / rowh));

			// Section header row
			canvas.Fill(row_left, listy + 10.0f, 6.0f, rowh - 20.0f, SHELL_AMBER);
			canvas.Text(row_left + 18.0f, listy + 14.0f, "LIVE EXECUTION", SHELL_FONT_MONO, 23.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.12f);
			if (failed_so_far > 0) {
				snprintf(bench_buf, sizeof(bench_buf), "%d PASSED   \xE2\x80\xA2   %d FAILED", passed_so_far, failed_so_far);
			} else {
				snprintf(bench_buf, sizeof(bench_buf), "%d / %d STEPS COMPLETED", completed, std::max(completed, total));
			}
			canvas.Text(row_left + roww - 16.0f, listy + 15.0f, bench_buf, SHELL_FONT_MONO, 20.0f, failed_so_far > 0 ? SHELL_RED : SHELL_AMBER, SHELL_ALIGN_RIGHT, 0.08f);
			canvas.Fill(row_left, listy + rowh - 4.0f, roww, 2.0f, SHELL_RULE);

			int const log_slots = std::max(1, visible_rows - 2);
			int const start_idx = std::max(0, shown_count - log_slots);
			int row_idx = 1;
			for (int i = start_idx; i < shown_count && row_idx < visible_rows - 1; i++, row_idx++) {
				DevBenchLiveItemType const & item = live_items[i];
				float const ry = listy + row_idx * rowh;
				canvas.Fill(row_left, ry, roww, rowh - 4.0f, (row_idx % 2 == 0) ? SHELL_PANEL : SHELL_PANEL2);
				canvas.Text(row_left + 18.0f, ry + 15.0f, item.Stage.c_str(), SHELL_FONT_MONO, 19.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.08f);
				canvas.Text(row_left + 260.0f, ry + 14.0f, item.Name.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.06f);
				canvas.Text(row_left + 760.0f, ry + 14.0f, item.Passed ? "PASS" : "FAIL", SHELL_FONT_MONO, 22.0f, item.Passed ? SHELL_GREEN : SHELL_RED, SHELL_ALIGN_LEFT, 0.10f);
				snprintf(bench_buf, sizeof(bench_buf), "%.1f ms", item.ElapsedMs);
				canvas.Text(row_left + roww - 20.0f, ry + 15.0f, bench_buf, SHELL_FONT_MONO, 20.0f, SHELL_SOFT, SHELL_ALIGN_RIGHT, 0.06f);
			}

			// Active in-flight row
			{
				float const ry = listy + row_idx * rowh;
				canvas.Fill(row_left, ry, roww, rowh - 4.0f, SHELL_PANEL2);
				canvas.Fill(row_left, ry, 6.0f, rowh - 4.0f, SHELL_AMBER);
				canvas.Text(row_left + 18.0f, ry + 15.0f, stage.empty() ? "RUNNING" : stage.c_str(), SHELL_FONT_MONO, 19.0f, SHELL_AMBER, SHELL_ALIGN_LEFT, 0.08f);
				Marquee(canvas, row_left + 260.0f, ry + 14.0f, roww - 500.0f, current_item.empty() ? "Running benchmark..." : current_item.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_WHITE, 0.06f);
				snprintf(bench_buf, sizeof(bench_buf), "RUNNING%s", spin);
				canvas.Text(row_left + roww - 20.0f, ry + 15.0f, bench_buf, SHELL_FONT_MONO, 20.0f, SHELL_AMBER, SHELL_ALIGN_RIGHT, 0.10f);
			}

			canvas.Text(bx + 36.0f, by + bh - 74.0f,
				"RUNNING IN BACKGROUND  \xE2\x80\xA2  ESC OR CANCEL TO ABORT",
				SHELL_FONT_MONO, 21.0f, SHELL_AMBER, SHELL_ALIGN_LEFT, 0.08f);

			float btn_x = bx + bw - 32.0f - 240.0f;
			Button(canvas, btn_x, by + bh - 92.0f, 240.0f, 68.0f, "CANCEL", OP_DEV_BENCH_CLOSE, 0, false, true);
			btn_x -= 16.0f + 260.0f;
			Button(canvas, btn_x, by + bh - 92.0f, 260.0f, 68.0f, "RUNNING" ELLIPSIS, OP_DEV_BENCH_RERUN, 0, true, false);
		} else if (DevBenchHasReport) {
			bool const just_finished = (DevBenchCompleteTick != 0 && (now_tick - DevBenchCompleteTick) < DEVBENCH_FLASH_MS);
			Panel_Head(canvas, bx, by, bw, "BEN", "DEV SUITE & NET/PING BENCHMARK", DevBenchReport.AllPassed ? SHELL_GREEN : SHELL_RED);

			float sy = by + 98.0f;
			canvas.Fill(bx + 32.0f, sy, bw - 64.0f, 96.0f, SHELL_PANEL2);
			canvas.Fill(bx + 32.0f, sy + 92.0f, bw - 64.0f, 4.0f,
				DevBenchReport.AllPassed ? SHELL_GREEN : SHELL_RED,
				just_finished ? 255 : 140);
			canvas.Fill(bx + 48.0f, sy + 18.0f, 140.0f, 56.0f, DevBenchReport.AllPassed ? SHELL_GREEN : SHELL_RED);
			canvas.Text(bx + 118.0f, sy + 29.0f, DevBenchReport.AllPassed ? "PASS" : "FAIL", SHELL_FONT_DISPLAY, 30.0f, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.12f);

			char bench_buf[256];
			if (DevBenchRunCount > 0 && !DevBenchTimestamp.empty()) {
				snprintf(bench_buf, sizeof(bench_buf),
					"RUN #%d (%s)   \xE2\x80\xA2   CONTRACTS %d/%d   \xE2\x80\xA2   SIMS %d/%d   \xE2\x80\xA2   PROFILE %s   \xE2\x80\xA2   ELAPSED %.1f MS",
					DevBenchRunCount, DevBenchTimestamp.c_str(),
					DevBenchReport.ContractPassed, DevBenchReport.ContractTotal,
					DevBenchReport.SimPassed, DevBenchReport.SimTotal,
					DevSuite::Profile_Label(DevBenchReport.ProfileFilter),
					DevBenchReport.ElapsedMs);
			} else {
				snprintf(bench_buf, sizeof(bench_buf),
					"CONTRACTS %d/%d   \xE2\x80\xA2   SIMS %d/%d   \xE2\x80\xA2   PROFILE %s   \xE2\x80\xA2   ELAPSED %.1f MS",
					DevBenchReport.ContractPassed, DevBenchReport.ContractTotal,
					DevBenchReport.SimPassed, DevBenchReport.SimTotal,
					DevSuite::Profile_Label(DevBenchReport.ProfileFilter),
					DevBenchReport.ElapsedMs);
			}
			Marquee(canvas, bx + 212.0f, sy + 18.0f, bw - 260.0f, bench_buf, SHELL_FONT_MONO, 24.0f, SHELL_WHITE, 0.08f);

			snprintf(bench_buf, sizeof(bench_buf), "%s   \xE2\x80\xA2   REPORT: %s",
				DevBenchReport.CTest.StatusLine.c_str(),
				DevBenchReport.ReportFilePath.empty() ? "in-memory" : DevBenchReport.ReportFilePath.c_str());
			Marquee(canvas, bx + 212.0f, sy + 52.0f, bw - 260.0f, bench_buf, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, 0.06f);

			std::vector<DevBenchRowType> rows = Build_Dev_Bench_Rows();
			float row_left = bx + 32.0f;
			float roww = bw - 88.0f;
			float listy = sy + 114.0f;
			float listh = bh - (listy - by) - 118.0f;
			float rowh = 56.0f;
			DevBenchRows = std::max(1, (int)(listh / rowh));
			int max_scroll = std::max(0, (int)rows.size() - DevBenchRows);
			DevBenchScroll = std::clamp(DevBenchScroll, 0, max_scroll);

			float col_sim1 = row_left + 18.0f;
			float col_sim2 = row_left + 350.0f;
			float col_sim3 = row_left + 910.0f;
			float col_sim4 = row_left + 1170.0f;
			float col_sim5 = row_left + 1440.0f;
			float col_sim6 = row_left + 1680.0f;
			float col_sim7 = row_left + roww - 24.0f;

			for (int i = 0; i < DevBenchRows && DevBenchScroll + i < (int)rows.size(); i++) {
				DevBenchRowType const & item = rows[DevBenchScroll + i];
				float ry = listy + i * rowh;
				if (item.Kind == DevBenchRowType::SECTION) {
					canvas.Fill(row_left, ry + 10.0f, 6.0f, rowh - 20.0f, item.Ok ? SHELL_GREEN : SHELL_RED);
					canvas.Text(row_left + 18.0f, ry + 14.0f, item.Col1.c_str(), SHELL_FONT_MONO, 23.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.12f);
					canvas.Text(row_left + roww - 16.0f, ry + 15.0f, item.Col2.c_str(), SHELL_FONT_MONO, 20.0f, item.Ok ? SHELL_GREEN : SHELL_RED, SHELL_ALIGN_RIGHT, 0.08f);
					canvas.Fill(row_left, ry + rowh - 4.0f, roww, 2.0f, SHELL_RULE);
				} else if (item.Kind == DevBenchRowType::SIM_HEADER) {
					canvas.Text(col_sim1, ry + 16.0f, item.Col1.c_str(), SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.10f);
					canvas.Text(col_sim2, ry + 16.0f, item.Col2.c_str(), SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.10f);
					canvas.Text(col_sim3, ry + 16.0f, item.Col3.c_str(), SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.10f);
					canvas.Text(col_sim4, ry + 16.0f, item.Col4.c_str(), SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.10f);
					canvas.Text(col_sim5, ry + 16.0f, item.Col5.c_str(), SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.10f);
					canvas.Text(col_sim6, ry + 16.0f, item.Col6.c_str(), SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.10f);
					canvas.Text(col_sim7, ry + 16.0f, item.Col7.c_str(), SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.10f);
					canvas.Fill(row_left, ry + rowh - 4.0f, roww, 2.0f, SHELL_RULE);
				} else if (item.Kind == DevBenchRowType::CONTRACT) {
					canvas.Fill(row_left, ry, roww, rowh - 4.0f, (i % 2 == 0) ? SHELL_PANEL : SHELL_PANEL2);
					canvas.Text(row_left + 18.0f, ry + 14.0f, item.Col1.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.06f);
					canvas.Text(row_left + 350.0f, ry + 14.0f, item.Col2.c_str(), SHELL_FONT_MONO, 22.0f, item.Ok ? SHELL_GREEN : SHELL_RED, SHELL_ALIGN_LEFT, 0.10f);
					canvas.Text(row_left + 480.0f, ry + 15.0f, item.Col3.c_str(), SHELL_FONT_MONO, 20.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.06f);
					Marquee(canvas, row_left + 780.0f, ry + 15.0f, roww - 800.0f, item.Col4.c_str(), SHELL_FONT_MONO, 20.0f, SHELL_MUTED, 0.04f);
				} else if (item.Kind == DevBenchRowType::SIM_ROW) {
					canvas.Fill(row_left, ry, roww, rowh - 4.0f, (i % 2 == 0) ? SHELL_PANEL : SHELL_PANEL2);
					canvas.Text(col_sim1, ry + 14.0f, item.Col1.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.06f);
					Marquee(canvas, col_sim2, ry + 15.0f, col_sim3 - col_sim2 - 20.0f, item.Col2.c_str(), SHELL_FONT_MONO, 20.0f, SHELL_MUTED, 0.04f);
					canvas.Text(col_sim3, ry + 15.0f, item.Col3.c_str(), SHELL_FONT_MONO, 21.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.06f);
					canvas.Text(col_sim4, ry + 15.0f, item.Col4.c_str(), SHELL_FONT_MONO, 21.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.06f);
					canvas.Text(col_sim5, ry + 15.0f, item.Col5.c_str(), SHELL_FONT_MONO, 21.0f, SHELL_AMBER, SHELL_ALIGN_LEFT, 0.06f);
					canvas.Text(col_sim6, ry + 15.0f, item.Col6.c_str(), SHELL_FONT_MONO, 21.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.06f);
					canvas.Text(col_sim7, ry + 14.0f, item.Col7.c_str(), SHELL_FONT_MONO, 22.0f, item.Ok ? SHELL_GREEN : SHELL_RED, SHELL_ALIGN_RIGHT, 0.10f);
				} else {
					canvas.Fill(row_left, ry, roww, rowh - 4.0f, SHELL_PANEL);
					Marquee(canvas, row_left + 18.0f, ry + 15.0f, roww - 36.0f, item.Col1.c_str(), SHELL_FONT_MONO, 20.0f, item.Ok ? SHELL_MUTED : SHELL_RED, 0.04f);
				}
			}

			if (max_scroll > 0) {
				float sb_x = bx + bw - 38.0f;
				float sb_h = DevBenchRows * rowh - 4.0f;
				canvas.Fill(sb_x, listy, 10.0f, sb_h, SHELL_RULE);
				float thumb_h = std::max(44.0f, sb_h * (DevBenchRows / (float)rows.size()));
				float thumb_y = listy + (sb_h - thumb_h) * (DevBenchScroll / (float)max_scroll);
				canvas.Fill(sb_x, thumb_y, 10.0f, thumb_h, Is_Hover_Id(OP_DEV_BENCH_SCROLL) ? SHELL_WHITE : SHELL_GREEN);
				Hit(sb_x - 14.0f, listy, 36.0f, sb_h, OP_DEV_BENCH_SCROLL, 0, SHELL_HIT_DRAG);
			}

			if (DevBenchCopied) {
				canvas.Text(bx + 36.0f, by + bh - 74.0f, "COPIED REPORT TO CLIPBOARD",
					SHELL_FONT_MONO, 21.0f, SHELL_GREEN, SHELL_ALIGN_LEFT, 0.08f);
			} else if (just_finished) {
				snprintf(bench_buf, sizeof(bench_buf), "RUN #%d COMPLETE IN %.1f MS (%s)  \xE2\x80\xA2  REPORT SAVED",
					std::max(1, DevBenchRunCount), DevBenchReport.ElapsedMs, DevBenchTimestamp.c_str());
				canvas.Text(bx + 36.0f, by + bh - 74.0f, bench_buf,
					SHELL_FONT_MONO, 21.0f, DevBenchReport.AllPassed ? SHELL_GREEN : SHELL_RED, SHELL_ALIGN_LEFT, 0.08f);
			} else {
				canvas.Text(bx + 36.0f, by + bh - 74.0f, "SCROLL OR DRAG BAR  \xE2\x80\xA2  ESC TO CLOSE",
					SHELL_FONT_MONO, 21.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.08f);
			}

			float btn_x = bx + bw - 32.0f - 240.0f;
			Button(canvas, btn_x, by + bh - 92.0f, 240.0f, 68.0f, "CLOSE", OP_DEV_BENCH_CLOSE, 0, true);
			btn_x -= 16.0f + 290.0f;
			Button(canvas, btn_x, by + bh - 92.0f, 290.0f, 68.0f, "COPY REPORT", OP_DEV_BENCH_COPY, 0, false);
			btn_x -= 16.0f + 240.0f;
			Button(canvas, btn_x, by + bh - 92.0f, 240.0f, 68.0f, "RE-RUN", OP_DEV_BENCH_RERUN, 0, false);
			if (DevBenchReport.CTest.BuildTreeFound) {
				btn_x -= 16.0f + 260.0f;
				Button(canvas, btn_x, by + bh - 92.0f, 260.0f, 68.0f, "RUN CTEST", OP_DEV_BENCH_CTEST, 0, false);
			}
		}
	}

	// A new display mode stays only if the player can see well enough to keep it.
	if (Confirming) {
		Darken_Page(canvas, 170);
		float bw = 1400.0f;
		float bh = 520.0f;
		float bx = (SHELL_DESIGN_WIDTH - bw) / 2.0f;
		float by = (SHELL_DESIGN_HEIGHT - bh) / 2.0f;
		Modal_Backing(canvas, bx, by, bw, bh);
		Panel(canvas, bx, by, bw, bh);
		Panel_Head(canvas, bx, by, bw, "DSP", "CONFIRM DISPLAY MODE", SHELL_AMBER);
		Hit(0.0f, 0.0f, (float)SHELL_DESIGN_WIDTH, (float)SHELL_DESIGN_HEIGHT, -2, 0);
		int left = (int)((CONFIRM_MS - std::min<DWORD>(GetTickCount() - ConfirmStart, CONFIRM_MS)) / 1000);
		snprintf(buffer, sizeof(buffer), "Keep %d " "\xC3\x97" " %d?", Options.ScreenWidth, Options.ScreenHeight);
		canvas.Text(bx + bw / 2.0f, by + 140.0f, buffer, SHELL_FONT_DISPLAY, 40.0f, SHELL_WHITE, SHELL_ALIGN_CENTER, 0.08f);
		snprintf(buffer, sizeof(buffer), "REVERTING IN %d S", left);
		Digits(canvas, bx + bw / 2.0f, by + 220.0f, buffer, SHELL_FONT_MONO, 26.0f, Shell_Highlight(canvas), SHELL_ALIGN_CENTER, 0.16f);
		float fraction = std::min<DWORD>(GetTickCount() - ConfirmStart, CONFIRM_MS) / (float)CONFIRM_MS;
		canvas.Fill(bx + 80.0f, by + 290.0f, bw - 160.0f, 6.0f, SHELL_RULE);
		canvas.Fill(bx + 80.0f, by + 290.0f, (bw - 160.0f) * (1.0f - fraction), 6.0f, Shell_Highlight(canvas));
		Button(canvas, bx + 80.0f, by + bh - 160.0f, 520.0f, 104.0f, "REVERT", OP_REVERT, 0, false);
		Button(canvas, bx + bw - 600.0f, by + bh - 160.0f, 520.0f, 104.0f, "KEEP", OP_KEEP, 0, true);
	}
}


void OptionsScreenClass::Set_Level(int setting, int level, bool feedback)
{
	level = std::clamp(level, 0, 10);
	float volume = level / 10.0f;
	if (setting == OS_MUSIC) Options.Set_Score_Volume(volume, feedback);
	if (setting == OS_SOUND) Options.Set_Sound_Volume(volume, feedback);
	if (setting == OS_VOICE) Options.Set_Voice_Volume(volume, feedback);
}


// A Developer page scale, in steps of 5%; shown at once (each is read every frame or at upload).
static void Set_Dev_Look(int setting, float value)
{
	int const group = setting - OS_DEV_LOOK;
	if (group < 0 || group >= DEVLOOK_COUNT) return;
	DevOptions.Look[group] = std::clamp(std::round(value * 20.0f) / 20.0f, 0.0f, DEVLOOK_MAX);
	if (group == DEVLOOK_SHROUD) {
		ShroudFX_Configure(Options.ShroudFeatherWidth, Options.ShroudBorderWidth, Options.ShroudHaze);
	}
}


static void Set_Shroud_Feather(float width)
{
	Options.ShroudFeatherWidth = std::clamp(width, MapBounds::SHROUD_FEATHER_MIN, MapBounds::SHROUD_FEATHER_MAX);
	ShroudFX_Configure(Options.ShroudFeatherWidth, Options.ShroudBorderWidth, Options.ShroudHaze);
}


void OptionsScreenClass::Drag(int id, int arg, float fraction)
{
	if (id == OP_PLAYLIST_SEEK) {
		SeekDragging = arg == Theme.What_Is_Playing();
		SeekFraction = std::clamp(fraction, 0.0f, 0.995f);
		return;
	}
	if (id == OP_PLAYLIST_SCROLL && PlaylistOpen) {
		PlaylistScroll = PlaylistBar.Drag(fraction);
		return;
	}
	if (id == OP_DEV_BENCH_SCROLL && DevBenchOpen && !DevBenchRunning) {
		int total = (int)Build_Dev_Bench_Rows().size();
		int max_scroll = std::max(0, total - DevBenchRows);
		DevBenchScroll = (int)std::lround(fraction * max_scroll);
		return;
	}
	if (id != OP_SETTING) return;
	Preview_Touch(arg);
	if (Setting_Sample(arg) != AUDIOSAMPLE_NONE) {
		Audio_Sample_Stop();
		WheelSample = AUDIOSAMPLE_NONE;
	}
	if (arg >= OS_DEV_LOOK && arg <= OS_DEV_LOOK_LAST) {
		Set_Dev_Look(arg, fraction * DEVLOOK_MAX);
		return;
	}
	switch (arg) {
		case OS_GAMESPEED:
			Speed = (OptionsClass::MAX_SPEED_SETTING - 1) - (int)std::lround(fraction * (OptionsClass::MAX_SPEED_SETTING - 1));
			break;
		case OS_SCROLLRATE:
			Options.ScrollRate = (OptionsClass::MAX_SCROLL_SETTING - 1) - (int)std::lround(fraction * (OptionsClass::MAX_SCROLL_SETTING - 1));
			break;
		case OS_DETAIL: {
			int level = (int)std::lround(fraction * (OptionsClass::MAX_DETAIL_SETTING - 1));
			if (level != Options.DetailLevel) {
				Options.DetailLevel = level;
				Map.Reinit_Cell_Drawers();
			}
			break;
		}
		case OS_SHROUD_FEATHER:
			Set_Shroud_Feather(MapBounds::SHROUD_FEATHER_MIN + std::lround(fraction * std::lround((MapBounds::SHROUD_FEATHER_MAX - MapBounds::SHROUD_FEATHER_MIN) * 10.0f)) * 0.1f);
			break;
		case OS_WORLD_SHARPEN:
			DevOptions.WorldSharpen = WorldFilter::Clamp_Sharpen((int)std::lround(fraction * (100.0f / WorldFilter::SHARPEN_STEP)) * WorldFilter::SHARPEN_STEP);
			break;
		case OS_SHARPEN_3D:
			AA3DOptions.Sharpen3D = AA3D::Clamp_Sharpen((int)std::lround(fraction * (100.0f / AA3D::SHARPEN_STEP)) * AA3D::SHARPEN_STEP);
			Backend_Set_AA3D(AA3DOptions.AntiAliasMode, AA3DOptions.AnisoMode, AA3DOptions.Sharpen3D);
			break;
		case OS_PERFMON_OPACITY:
			PerfMonOptions.Opacity = PerfMonMath::Clamp_Opacity(50 + static_cast<int>(std::lround(fraction * 10.0f)) * 5);
			break;
		case OS_MUSIC:
		case OS_SOUND:
		case OS_VOICE:
			Set_Level(arg, (int)std::lround(fraction * 10.0f), false);
			break;
		case OS_AMBIENTLEVEL:
		case OS_AMB_VEHICLES:
		case OS_AMB_INFANTRY:
		case OS_AMB_AIRCRAFT:
		case OS_AMB_WEATHER:
		case OS_AMB_BASE:
		case OS_AMB_ENVIRONMENT:
		case OS_FX_WEAPONS:
		case OS_FX_EXPLOSIONS:
		case OS_FX_OTHER:
		case OS_FX_INCOME:
		case OS_CHATTER_LEVEL:
			Set_Ambient(arg, fraction);
			break;
		case OS_ANNOUNCER_DUCK:
			OptionChoice::Set_Duck(fraction, Options.IsAnnouncerDuck, Options.AnnouncerDuckAmount);
			break;
		case OS_ACCESS_TTS_RATE:
			AccessOptions.ChatSpeechRate = std::clamp((int)std::lround(fraction * 20.0f) - 10, -10, 10);
			break;
		case OS_ACCESS_TTS_PITCH:
			AccessOptions.ChatSpeechPitch = std::clamp((int)std::lround(fraction * 20.0f) - 10, -10, 10);
			break;
		case OS_ACCESS_TTS_VOLUME:
			AccessOptions.ChatSpeechVolume = std::clamp((int)std::lround(fraction * 20.0f) * 5, 0, 100);
			break;
		case OS_ACCESS_POPUP_BG:
			AccessOptions.HudPopupBackground = std::clamp((int)std::lround(fraction * 20.0f) * 5, 0, 100);
			break;
		case OS_ACCESS_CAPTION_BG:
			AccessOptions.CaptionBackground = std::clamp((int)std::lround(fraction * 4.0f) * 25, 0, 100);
			break;
	}
}


void OptionsScreenClass::Release(int id, int arg)
{
	if (id == OP_PLAYLIST_SCROLL) {
		PlaylistBar.Release();
		return;
	}
	if (id == OP_PLAYLIST_SEEK) {
		if (SeekDragging) {
			SeekDragging = false;
			if (arg == Theme.What_Is_Playing() && Player_Available()) {
				Theme.Seek_Fraction(SeekFraction);
				PlayerTrace = {};
				TraceTrack = THEME_NONE;
			}
		}
		return;
	}
	// An audio slider gives a sample of the new level once it is let go.
	if (id == OP_SETTING) {
		Audio_Sample_Play(Setting_Sample(arg), true, Holo_Page_Nod());
	}
}


void OptionsScreenClass::Wheel(int id, int arg, int steps)
{
	if (PlaylistOpen) {
		int total = (int)Build_Playlist_Rows().size();
		int max_scroll = std::max(0, total - PlaylistRows);
		PlaylistScroll = std::clamp(PlaylistScroll - steps * 3, 0, max_scroll);
		return;
	}
	if (DevBenchOpen && !DevBenchRunning) {
		int total = (int)Build_Dev_Bench_Rows().size();
		int max_scroll = std::max(0, total - DevBenchRows);
		DevBenchScroll = std::clamp(DevBenchScroll - steps * 3, 0, max_scroll);
		return;
	}
	if (id != OP_SETTING) return;
	if (arg >= OS_DEV_LOOK && arg <= OS_DEV_LOOK_LAST) {
		Set_Dev_Look(arg, DevOptions.Look[arg - OS_DEV_LOOK] + steps * 0.05f);
		return;
	}
	// A slider's sample waits until the wheel rests; a turn over any other row leaves it be.
	if (Setting_Sample(arg) != AUDIOSAMPLE_NONE && AudioSampleLogic::Find(Setting_Sample(arg))->Slider) {
		Audio_Sample_Stop();
		WheelSample = Setting_Sample(arg);
		WheelTurned = 0;
	}
	switch (arg) {
		case OS_GAMESPEED:
			Speed = std::clamp(Speed - steps, 0, OptionsClass::MAX_SPEED_SETTING - 1);
			break;
		case OS_SCROLLRATE:
			Options.ScrollRate = std::clamp(Options.ScrollRate - steps, 0, OptionsClass::MAX_SCROLL_SETTING - 1);
			break;
		case OS_DETAIL: {
			Preview_Touch(arg);
			int level = std::clamp(Options.DetailLevel + steps, 0, OptionsClass::MAX_DETAIL_SETTING - 1);
			if (level != Options.DetailLevel) {
				Options.DetailLevel = level;
				Map.Reinit_Cell_Drawers();
			}
			break;
		}
		case OS_SHROUD_FEATHER:
			Preview_Touch(arg);
			Set_Shroud_Feather(Options.ShroudFeatherWidth + steps * 0.1f);
			break;
		case OS_WORLD_SHARPEN:
			DevOptions.WorldSharpen = WorldFilter::Clamp_Sharpen(DevOptions.WorldSharpen + steps * WorldFilter::SHARPEN_STEP);
			break;
		case OS_SHARPEN_3D:
			Preview_Touch(arg);
			AA3DOptions.Sharpen3D = AA3D::Clamp_Sharpen(AA3DOptions.Sharpen3D + steps * AA3D::SHARPEN_STEP);
			Backend_Set_AA3D(AA3DOptions.AntiAliasMode, AA3DOptions.AnisoMode, AA3DOptions.Sharpen3D);
			break;
		case OS_PERFMON_OPACITY:
			PerfMonOptions.Opacity = PerfMonMath::Clamp_Opacity(PerfMonOptions.Opacity + steps * 5);
			break;
		case OS_MUSIC:
			Set_Level(arg, (int)std::lround(Options.ScoreVolume * 10.0f) + steps, false);
			break;
		case OS_SOUND:
			Set_Level(arg, (int)std::lround(Options.SoundVolume * 10.0f) + steps, false);
			break;
		case OS_VOICE:
			Set_Level(arg, (int)std::lround(Options.VoiceVolume * 10.0f) + steps, false);
			break;
		case OS_AMBIENTLEVEL:
		case OS_AMB_VEHICLES:
		case OS_AMB_INFANTRY:
		case OS_AMB_AIRCRAFT:
		case OS_AMB_WEATHER:
		case OS_AMB_BASE:
		case OS_AMB_ENVIRONMENT:
		case OS_FX_WEAPONS:
		case OS_FX_EXPLOSIONS:
		case OS_FX_OTHER:
		case OS_FX_INCOME:
		case OS_CHATTER_LEVEL:
			Set_Ambient(arg, *Ambient_Setting(arg) + steps * 0.05f);
			break;
		case OS_ANNOUNCER_DUCK:
			Change(arg, steps);
			break;
		case OS_ACCESS_TTS_RATE:
			AccessOptions.ChatSpeechRate = std::clamp(AccessOptions.ChatSpeechRate + steps, -10, 10);
			break;
		case OS_ACCESS_TTS_PITCH:
			AccessOptions.ChatSpeechPitch = std::clamp(AccessOptions.ChatSpeechPitch + steps, -10, 10);
			break;
		case OS_ACCESS_TTS_VOLUME:
			AccessOptions.ChatSpeechVolume = std::clamp(AccessOptions.ChatSpeechVolume + steps * 5, 0, 100);
			break;
		case OS_ACCESS_POPUP_BG:
			AccessOptions.HudPopupBackground = std::clamp(AccessOptions.HudPopupBackground + steps * 5, 0, 100);
			break;
		case OS_ACCESS_CAPTION_BG:
			AccessOptions.CaptionBackground = std::clamp(AccessOptions.CaptionBackground + steps * 25, 0, 100);
			break;
		case OS_DIFFICULTY:
		case OS_RESOLUTION:
		case OS_SCALEMODE:
		case OS_MOVIE_FILTER:
		case OS_MOVIE_SHAPE:
		case OS_WORLD_SCALER:
		case OS_IDLE_ANIM:
		case OS_COLLAPSE_STYLE:
		case OS_IMPACT_SPARKS:
		case OS_CROWD_DENSITY:
		case OS_VEHICLE_TRACKS:
		case OS_CLICKSCHEME:
		case OS_CAMERA_ZOOM_START:
		case OS_RENDER_FPS:
		case OS_HDR_OUTPUT:
		case OS_HDR_PAPER_WHITE:
		case OS_HDR_PEAK:
		case OS_ANTI_ALIAS:
		case OS_ANISO_MODE:
		case OS_WORLD_SSAA:
		case OS_PERFMON_MODE:
		case OS_PERFMON_CORNER:
		case OS_PERFMON_SCALE:
		case OS_PERFMON_SPIKE:
		case OS_AUTOSAVE:
		case OS_CONNECTION:
		case OS_NET_RELAYMODE:
		case OS_NET_MESSAGES:
		case OS_ACCESS_CURSOR:
		case OS_ACCESS_HUDCOLOUR:
		case OS_SHELLTHEME:
		case OS_ACCESS_HEALTHBARS:
		case OS_UNIT_LOOK:
		case OS_ACCESS_FLASHES:
		case OS_ACCESS_STATIC:
		case OS_ACCESS_CAPTION_SIZE:
		case OS_ACCESS_CAPTION_SPEAKERS:
		case OS_ACCESS_TTS_FROM:
		case OS_ACCESS_TTS_ENGINE:
		case OS_ACCESS_TTS_VOICE:
		case OS_ACCESS_TTS_LANGUAGES:
		case OS_DEV_BENCH_PROFILE:
			Preview_Touch(arg);
			Change(arg, -steps);
			break;
	}
}


void OptionsScreenClass::Change(int setting, int direction)
{
	if (setting >= OS_DEV_LOOK && setting <= OS_DEV_LOOK_LAST) {
		Set_Dev_Look(setting, DevOptions.Look[setting - OS_DEV_LOOK] + (direction < 0 ? -0.05f : 0.05f));
		return;
	}
	switch (setting) {
		case OS_DEV_STATS:
			DevOptions.FrameStats = !DevOptions.FrameStats;
			Dev_Apply_Frame_Stats();
			break;

		case OS_DEV_ANIMLOG:
			DevOptions.InfantryAnimLog = !DevOptions.InfantryAnimLog;
			break;

		case OS_DEV_HTOL:
			DevOptions.HtolDemo = !DevOptions.HtolDemo;
			break;

		case OS_DEV_EPIC_LOBBY:
			DevOptions.EpicLobby = !DevOptions.EpicLobby;
			break;

		case OS_DEV_INFANTRY_PHYSICS:
			DevOptions.InfantryPhysics = !DevOptions.InfantryPhysics;
			break;

		case OS_DEV_FLIGHT_DYNAMICS:
			DevOptions.FlightDynamics = !DevOptions.FlightDynamics;
			break;

		case OS_DEV_VEHICLE_DYNAMICS:
			DevOptions.VehicleDynamics = !DevOptions.VehicleDynamics;
			break;

		case OS_DEV_CLIFFJUMP:
			DevOptions.CliffJump = !DevOptions.CliffJump;
			break;

		case OS_DEV_FPS_VIEW:
			DevOptions.FpsView = !DevOptions.FpsView;
			Dev_Apply_Fps_View();
			break;

		case OS_DEV_RESET:
			DevOptions.Reset();
			ShroudFX_Configure(Options.ShroudFeatherWidth, Options.ShroudBorderWidth, Options.ShroudHaze);
			break;

		case OS_DEV_BENCH_PROFILE: {
			int const count = NetBench::PROFILE_COUNT + 1;
			DevOptions.NetBenchProfile = ((std::clamp(DevOptions.NetBenchProfile, 0, NetBench::PROFILE_COUNT) + (direction < 0 ? -1 : 1)) % count + count) % count;
			break;
		}

		case OS_DEV_BENCH_RUN:
			Run_Dev_Bench(false);
			break;

		case OS_DIFFICULTY:
			Options.Difficulty = (Options.Difficulty + direction + OptionsClass::MAX_DIFFICULTY_SETTING) % OptionsClass::MAX_DIFFICULTY_SETTING;
			break;

		case OS_COASTING:
			Options.ScrollMethod = Options.ScrollMethod == 0 ? 1 : 0;
			break;

		case OS_EDGESCROLL:
			Options.DisableEdgeScrolling = !Options.DisableEdgeScrolling;
			break;

		case OS_CAMERA_ZOOM:
			Options.CameraZoom = !Options.CameraZoom;	// Input and display only (observerzoom.h).
			break;

		case OS_CAMERA_ZOOM_START:
			Options.CameraZoomStart = ((std::clamp(Options.CameraZoomStart, 0, 4) + direction) % 5 + 5) % 5;
			break;

		case OS_VECTOR_CURSOR:
			Options.VectorCursor = !Options.VectorCursor;
			Win_Cursor_Rebuild();
			break;

		case OS_CLICKSCHEME:
			Options.ClickScheme = Options.ClickScheme == OptionsClass::CLICK_SCHEME_MODERN ? OptionsClass::CLICK_SCHEME_CLASSIC : OptionsClass::CLICK_SCHEME_MODERN;
			break;

		case OS_CLOUD_BACKUP:
			if (!Cloud.Linked) break;
			Profiles.Set_Auto_Backup(!Cloud.On);
			Commander::Auto_Backup_Forget();
			Cloud.Refresh();
			break;

		case OS_EPIC_INVITES:
			if (CnCNet_Settings().EpicInvites) OpenTSEpic::Disconnect();
			else OpenTSEpic::Connect();
			break;

		case OS_AUTOSAVE:
			OptionChoice::Set_AutoSave(OptionChoice::Step(OptionChoice::AutoSave_Choice(Options.AutoSave, Options.AutoSaveMinutes), direction, OptionChoice::AUTOSAVE_COUNT),
				Options.AutoSave, Options.AutoSaveMinutes);
			Options.Apply_AutoSave();
			break;

		case OS_CONNECTION:
			LatencyFudge = ((LatencyFudge + direction) % 4 + 4) % 4;
			break;

		case OS_HDINDICATORS:
			Options.HdUnitIndicators = !Options.HdUnitIndicators;
			break;

		case OS_UNIT_LOOK:
			Options.UnitIndicatorStyle = OptionChoice::Step(std::clamp(Options.UnitIndicatorStyle, 0, 3), direction, 4);
			break;

		case OS_KEYHINTS:
			Options.ShowKeyHints = !Options.ShowKeyHints;
			break;

		case OS_HOLOSHELL:
			Options.HoloShell = !Options.HoloShell;
			break;

		case OS_SKIPINTRO:
			Options.SkipIntro = !Options.SkipIntro;
			break;

		case OS_AUTOUPGRADE:
			Options.AutoAssignUpgrades = !Options.AutoAssignUpgrades;
			break;

		case OS_CAMPAIGNQUEUES:
			Options.CampaignBuildQueues = !Options.CampaignBuildQueues;
			break;

		case OS_FSMAP:
			Options.FirestormMissionMap = !Options.FirestormMissionMap;
			break;

		case OS_REMEMBER_HABITS:
			Options.RememberHabits = !Options.RememberHabits;
			break;

		case OS_AI_CHATTER:
			Options.AIChatter = !Options.AIChatter;
			break;

		case OS_CHEAT_GOD:
		case OS_CHEAT_MONEY:
		case OS_CHEAT_TECH:
		case OS_CHEAT_SUPER:
		case OS_CHEAT_SEE:
			if (Cheat_Rows_Refusal(InGame) == nullptr) {
				for (CheatRowType const & row : CheatRows) {
					if (row.Setting == setting) {
						Options.CheatFlags ^= row.Flag;
					}
				}
			}
			break;

		case OS_RESOLUTION:
			if (!InGame && !Modes.empty()) {
				int count = (int)Modes.size() / 2;
				ModeIndex = ((ModeIndex < 0 ? 0 : ModeIndex) + direction + count) % count;
			}
			break;

		case OS_FULLSCREEN:
			Options.Fullscreen = !Options.Fullscreen;
			break;

		case OS_VSYNC:
			Options.VSync = !Options.VSync;
			Video_Apply_Display_Options();
			break;

		case OS_SCALEMODE: {
			int const order[] = {VIDEO_SCALE_PIXELART, VIDEO_SCALE_NEAREST, VIDEO_SCALE_LINEAR};
			int at = 0;
			for (int i = 0; i < 3; i++) if (order[i] == Options.ScaleMode) at = i;
			Options.ScaleMode = order[(at + direction + 3) % 3];
			Video_Apply_Display_Options();
			break;
		}

		case OS_INTEGER:
			Options.IntegerScaling = !Options.IntegerScaling;
			Video_Apply_Display_Options();
			break;

		case OS_HIDDEN_OBJECTS:
			Options.ShowHiddenObjects = !Options.ShowHiddenObjects;	// Render-only; read each frame by tactical.cpp.
			break;

		case OS_BURROW_TRAIL:
			Options.BurrowTrail = !Options.BurrowTrail;	// Render-only; read each frame by shaderfx.cpp and tactical.cpp.
			break;

		case OS_NIGHT_LIGHTS:
			Options.BuildingNightLights = !Options.BuildingNightLights;	// Render-only; read each frame by tactical.cpp.
			break;

		case OS_EMERGENCY_FLARES:
			Options.EmergencyFlares = !Options.EmergencyFlares;	// Render-only; read each frame by flare.cpp.
			break;

		case OS_DISCORD_STATUS:
		case OS_DISCORD_INVITES: {
			DiscordSettingsType const & discord = Discord_Settings();
			bool const status = setting == OS_DISCORD_STATUS ? !discord.Status : discord.Status;
			bool const invites = setting == OS_DISCORD_INVITES ? !discord.Invites : discord.Invites;
			Discord_Change_Settings(status, invites);
			Options.Save_Settings();
			break;
		}

		case OS_SMOOTH_STRUCT:
			Options.SmoothStructureAnims = !Options.SmoothStructureAnims;	// Render-only; read each frame by anim.cpp.
			break;

		case OS_WORLD_SCALER:
			DevOptions.WorldScaler = WorldFilter::Next(DevOptions.WorldScaler, direction);	// Read at each present (video.cpp Zoom_Send).
			break;

		case OS_WORLD_SHARPEN:
			DevOptions.WorldSharpen = WorldFilter::Clamp_Sharpen(DevOptions.WorldSharpen + (direction < 0 ? -WorldFilter::SHARPEN_STEP : WorldFilter::SHARPEN_STEP));
			break;

		case OS_LOW_POWER_INTERFERENCE:
			Options.LowPowerInterference = !Options.LowPowerInterference;
			break;

		case OS_RENDER_FPS: {
			int const choices[] = {0, 30, 60, 90, 120, 144, 240};
			int at = 0;
			for (int i = 0; i < 7; i++) {
				if (std::abs(choices[i] - Options.RenderFPS) < std::abs(choices[at] - Options.RenderFPS)) at = i;
			}
			Options.RenderFPS = choices[(at + (direction < 0 ? -1 : 1) + 7) % 7];
			break;
		}

		case OS_HDR_OUTPUT:
			Options.HdrOutput = (Options.HdrOutput + (direction < 0 ? HdrEncode::MODE_COUNT - 1 : 1)) % HdrEncode::MODE_COUNT;
			Video_Apply_Display_Options();
			break;

		case OS_HDR_PAPER_WHITE:
			Options.HdrPaperWhite = HdrEncode::Step_Paper_White(Options.HdrPaperWhite, direction, Video_Hdr_Status().SystemWhite);
			Video_Apply_Display_Options();
			break;

		case OS_HDR_PEAK: {
			VideoHdrStatus const hdr = Video_Hdr_Status();
			Options.HdrPeakBrightness = HdrEncode::Step_Peak(Options.HdrPeakBrightness, direction, hdr.DisplayPeak,
				HdrEncode::Paper_White(Options.HdrPaperWhite, hdr.SystemWhite));
			Video_Apply_Display_Options();
			break;
		}

		case OS_ANTI_ALIAS:
			AA3DOptions.AntiAliasMode = AA3D::Next_AntiAlias(AA3DOptions.AntiAliasMode, direction);
			Backend_Set_AA3D(AA3DOptions.AntiAliasMode, AA3DOptions.AnisoMode, AA3DOptions.Sharpen3D);
			break;

		case OS_ANISO_MODE:
			AA3DOptions.AnisoMode = AA3D::Next_Aniso(AA3DOptions.AnisoMode, direction);
			Backend_Set_AA3D(AA3DOptions.AntiAliasMode, AA3DOptions.AnisoMode, AA3DOptions.Sharpen3D);
			break;

		case OS_WORLD_SSAA:
			AA3DOptions.WorldSsaaMode = AA3D::Next_WorldSsaa(AA3DOptions.WorldSsaaMode, direction);
			break;

		case OS_SHARPEN_3D:
			AA3DOptions.Sharpen3D = AA3D::Step_Sharpen(AA3DOptions.Sharpen3D, direction);
			Backend_Set_AA3D(AA3DOptions.AntiAliasMode, AA3DOptions.AnisoMode, AA3DOptions.Sharpen3D);
			break;

		case OS_PERFMON_MODE:
			PerfMonOptions.Mode = ((PerfMonMath::Clamp_Mode(PerfMonOptions.Mode) + direction) % static_cast<int>(PerfMonMath::Mode::Count)
				+ static_cast<int>(PerfMonMath::Mode::Count)) % static_cast<int>(PerfMonMath::Mode::Count);
			PerfMon::Apply_Options();
			break;

		case OS_PERFMON_CORNER:
			PerfMonOptions.Corner = ((PerfMonMath::Clamp_Corner(PerfMonOptions.Corner) + direction) % static_cast<int>(PerfMonMath::Corner::Count)
				+ static_cast<int>(PerfMonMath::Corner::Count)) % static_cast<int>(PerfMonMath::Corner::Count);
			PerfMon::Apply_Options();
			break;

		case OS_PERFMON_OPACITY:
			PerfMonOptions.Opacity = PerfMonMath::Clamp_Opacity(PerfMonOptions.Opacity + direction * 5);
			break;

		case OS_PERFMON_SCALE:
			PerfMonOptions.Scale = PerfMonMath::Step_Scale(PerfMonOptions.Scale, direction);
			PerfMon::Apply_Options();
			break;

		case OS_PERFMON_SPIKE:
			PerfMonOptions.SpikeThresholdMs = PerfMonMath::Step_Spike_Threshold(PerfMonOptions.SpikeThresholdMs, direction);
			PerfMon::Apply_Options();
			break;

		case OS_PERFMON_AUTOLOG:
			PerfMonOptions.AutoLog = !PerfMonOptions.AutoLog;
			break;

		case OS_PERFMON_LOG_NOW:
			PerfMon::Toggle_Logging();
			break;

		case OS_DAMAGE_DETAIL:
			Options.DamageDetail = !Options.DamageDetail;	// Render-only; read each frame by damagefx.cpp.
			break;

		case OS_BUILDING_COLLAPSE:
			Options.BuildingCollapse = !Options.BuildingCollapse;	// Render-only; read by collapsefx.cpp.
			break;

		case OS_COLLAPSE_STYLE:
			Options.CollapseStyle = ((std::clamp(Options.CollapseStyle, 0, 2) + direction) % 3 + 3) % 3;	// Render-only (collapsesurf.h).
			break;

		case OS_VEHICLE_DESTRUCTION:
			Options.VehicleDestruction = !Options.VehicleDestruction;	// Render-only; read by collapsefx.cpp.
			break;

		case OS_INFANTRY_RAGDOLLS:
			Options.InfantryRagdolls = !Options.InfantryRagdolls;	// Render-only; read by infantryphysicsfx.cpp.
			break;

		case OS_GROUND_VARIATION:
			Options.GroundVariation = !Options.GroundVariation;	// Render-only; read each frame by gputerrain.cpp.
			break;

		case OS_GARRISON_ART:
			Options.GarrisonArt = !Options.GarrisonArt;	// Render-only; read by building.cpp each time a structure is drawn.
			break;

		case OS_ZOOM_DETAIL:
			Options.ZoomDetail = !Options.ZoomDetail;	// Render-only; read by zoomdetail.cpp each frame.
			break;

		case OS_GRASS_BLADES:
			Options.GrassBlades = !Options.GrassBlades;	// Render-only; read each frame by gputerrain.cpp.
			break;

		case OS_CROWD_DENSITY:
			Options.CrowdDensity = ((std::clamp(Options.CrowdDensity, 0, 3) + direction) % 4 + 4) % 4;	// Render-only (gpucrowds.h).
			break;

		case OS_VEHICLE_TRACKS:
			Options.TrackQuality = TrackMath::Cycle_Quality(Options.TrackQuality, direction);	// Render-only (trackmath.h).
			break;

		case OS_SOFT_TERRAIN:
			Options.SoftTerrain = !Options.SoftTerrain;	// Render-only; read each frame by gputerrain.cpp.
			break;

		case OS_REFLECTIONS:
			Options.Reflections = !Options.Reflections;	// Render-only; read each frame by gputerrain.cpp.
			break;

		case OS_WATER_DISPLACEMENT:
			Options.WaterDisplacement = !Options.WaterDisplacement;	// Render-only; read each frame by gputerrain.cpp.
			break;

		case OS_EDGE_SCENERY:
			Options.EdgeScenery = !Options.EdgeScenery;	// Render-only; read each frame by edgescenery.cpp.
			EdgeScenery::Option_Changed();
			break;

		case OS_SMOOTH_TURNING:
			Options.SmoothTurning = !Options.SmoothTurning;	// Render-only; read each frame by voxel.cpp and renderinterp.cpp.
			break;

		case OS_IDLE_ANIM:
			Options.VehicleIdleAnimations = ((std::clamp(Options.VehicleIdleAnimations, 0, 2) + direction) % 3 + 3) % 3;	// Render-only (idleanim.h).
			break;

		case OS_IMPACT_SPARKS:
			Options.ImpactSparks = ((std::clamp(Options.ImpactSparks, 0, 2) + direction) % 3 + 3) % 3;	// Render-only (hitsparks.h).
			break;

		case OS_MOVIE_FILTER:
			Options.MovieFilter = MovieView::Filter_Next(Options.MovieFilter, direction);
			break;

		case OS_MOVIE_SHAPE:
			Options.MovieShape = MovieView::Shape_Next(Options.MovieShape, direction);
			Options.StretchMovies = true;
			break;

		case OS_FADE:
			Options.Set_Score_Fade(!Options.IsScoreFade);
			break;


		case OS_AMBIENT:
			Options.IsAmbient = !Options.IsAmbient;
			break;

		case OS_ANNOUNCER:
			Options.IsExtendedAnnouncer = !Options.IsExtendedAnnouncer;
			break;

		case OS_ANNOUNCER_DUCK:
			OptionChoice::Set_Duck(OptionChoice::Duck_Level(Options.IsAnnouncerDuck, Options.AnnouncerDuckAmount) + direction * 0.05f,
				Options.IsAnnouncerDuck, Options.AnnouncerDuckAmount);
			break;

		case OS_UNIT_VOICES:
			Options.IsExtendedUnitVoices = !Options.IsExtendedUnitVoices;
			break;

		case OS_BUILDING_SELECT:
			Options.IsBuildingSelectSounds = !Options.IsBuildingSelectSounds;
			break;

		case OS_ION_RADIO:
			Options.IsIonStormRadio = !Options.IsIonStormRadio;
			break;

		case OS_MIX_PRESET:
			Options.AudioMixPreset = (Options.AudioMixPreset + (direction < 0 ? 3 : 1)) % 4;
			Spatial.Apply_Mix_Preset();
			break;

		case OS_ACOUSTIC_REVERB:
			Options.IsAcousticReverb = !Options.IsAcousticReverb;
			Spatial.Apply_Mix_Preset();
			break;

		case OS_BLAST_CONCUSSION:
			Options.IsSuperweaponConcussion = !Options.IsSuperweaponConcussion;
			break;

		case OS_HEADPHONE_CROSSFEED:
			if (Preset_Crossfeed()) break;
			Options.IsHeadphoneCrossfeed = !Options.IsHeadphoneCrossfeed;
			Spatial.Apply_Mix_Preset();
			break;

		case OS_DYNAMIC_MUSIC:
			Options.IsDynamicMusic = !Options.IsDynamicMusic;
			break;

		case OS_CLASSIC_MUSIC_ENHANCE:
			ClassicMusicEnhance = (ClassicMusicEnhance + (direction < 0 ? (int)AudioDsp::CLASSIC_MUSIC_COUNT - 1 : 1)) % (int)AudioDsp::CLASSIC_MUSIC_COUNT;
			AudioEngine::Set_Classic_Music_Enhance(static_cast<AudioDsp::ClassicMusicMode>(ClassicMusicEnhance));
			break;

		case OS_FOLEY_DESTRUCTION:
			Options.IsFoleyDestruction = !Options.IsFoleyDestruction;
			break;

		case OS_RADIO_VOICE_FILTER:
			Options.IsRadioVoiceFilter = !Options.IsRadioVoiceFilter;
			Spatial.Apply_Mix_Preset();
			break;

		case OS_SPATIAL_CMD_VOICES:
			Options.IsSpatialCommandVoices = !Options.IsSpatialCommandVoices;
			break;

		case OS_DIEGETIC_UI_AUDIO:
			Options.IsDiegeticUiAudio = !Options.IsDiegeticUiAudio;
			break;

		case OS_IDLE_CHATTER:
			Options.IsIdleChatter = !Options.IsIdleChatter;
			break;

		case OS_CAMEOTEXT:
			Options.SidebarCameoText = !Options.SidebarCameoText;
			Map.Toggle_Cameo_Text(Options.SidebarCameoText);
			break;

		case OS_BOX_HARVESTERS:
			Options.BoxSelectSkipsHarvesters = !Options.BoxSelectSkipsHarvesters;
			break;

		case OS_FILTER_BANDBOX:
			Options.FilterBandBoxSelection = !Options.FilterBandBoxSelection;
			break;

		case OS_MOVE_PREVIEW:
			Options.MovePreview = !Options.MovePreview;	// Local input and drawing only (moveprev.h).
			break;

		case OS_ACTIONLINES:
			Options.ActionLines = !Options.ActionLines;
			TechnoClass::Set_Action_Lines(Options.ActionLines);
			break;

		case OS_TOOLTIPS:
			Options.ToolTips = !Options.ToolTips;
			if (ToolTips != nullptr) ToolTips->Activate(Options.ToolTips);
			break;

		case OS_ACCESS_CURSOR: {
			// Auto, then 1x to 4x; a size set by hand beyond 4x starts again from Auto.
			int const sizes[] = {0, 1, 2, 3, 4};
			int at = 0;
			for (int index = 0; index < 5; index++) {
				if (sizes[index] == Options.CursorScale) at = index;
			}
			Options.CursorScale = sizes[(at + (direction < 0 ? 4 : 1)) % 5];
			Win_Cursor_Rebuild();
			break;
		}

		case OS_ACCESS_TEXTBG:
			// 12 is the palette's black, the colour the CnCNet client's chat background option writes.
			Options.TextBackgroundColor = Options.TextBackgroundColor != 0 ? 0 : 12;
			break;

		case OS_ACCESS_HUDCOLOUR:
			AccessOptions.HudHouseColour = !AccessOptions.HudHouseColour;
			break;

		case OS_SHELLTHEME:
			Options.ShellTheme = (std::clamp(Options.ShellTheme, 0, 3) + (direction < 0 ? 3 : 1)) % 4;
			if (!InGame && Options.ShellTheme == 0) AutoThemeSide = HoloShellClass::Get().Tour_Side();
			if (Holo_Page()) {
				HoloShellClass::Get().Set_Scheme_Theme(Holo_Page_Theme());
			}
			break;

		case OS_ACCESS_HEALTHBARS:
			OptionChoice::Set_Bars(OptionChoice::Step(OptionChoice::Bars_Choice(AccessOptions.HealthBars, Options.DamagedHealthBars), direction, OptionChoice::BARS_COUNT),
				AccessOptions.HealthBars, Options.DamagedHealthBars);
			break;

		case OS_ACCESS_GRIDKEYS:
			AccessOptions.HudGridKeys = !AccessOptions.HudGridKeys;
			break;

		case OS_HOLD_KEYBOARD:
			Options.HoldKeyboard = !Options.HoldKeyboard;
			break;

		case OS_CAPTURE_CLIPBOARD:
			CaptureOptions.CopyToClipboard = !CaptureOptions.CopyToClipboard;
			break;

		case OS_CAPTURE_CLIP_QUALITY: {
			int cur = (CaptureOptions.ClipQuality >= 0 && CaptureOptions.ClipQuality < ClipPacing::CLIP_QUALITY_COUNT)
				? CaptureOptions.ClipQuality
				: ClipPacing::Default_Quality(ClipEncoder_Probe_Hardware_H264());
			CaptureOptions.ClipQuality = (cur + direction + ClipPacing::CLIP_QUALITY_COUNT) % ClipPacing::CLIP_QUALITY_COUNT;
			ClipCapture_Apply_Options();
			break;
		}

		case OS_CAPTURE_CLIP_AUDIO:
			CaptureOptions.IncludeGameAudio = !CaptureOptions.IncludeGameAudio;
			ClipCapture_Apply_Options();
			break;

		case OS_CAPTURE_REPLAY_BUFFER: {
			int const idx = ClipRing::Buffer_Seconds_To_Index(CaptureOptions.ReplayBufferSeconds);
			CaptureOptions.ReplayBufferSeconds = ClipRing::Buffer_Index_To_Seconds(idx + direction);
			ClipCapture_Apply_Options();
			break;
		}

		case OS_ACCESS_HOUSELOGOS:
			AccessOptions.HouseLogos = !AccessOptions.HouseLogos;
			break;

		case OS_ACCESS_FLASHES:
			AccessOptions.ReduceFlashes = AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL ? ACCESS_FLASHES_REDUCED : ACCESS_FLASHES_FULL;
			break;

		case OS_ACCESS_SHAKE:
			AccessOptions.ScreenShake = !AccessOptions.ScreenShake;
			break;

		case OS_ACCESS_SCANLINES:
			Options.MenuScanlines = !Options.MenuScanlines;
			break;

		case OS_ACCESS_STATIC: {
			// Full, Reduced, Off: Off is the plain cut of [Options] MenuNoise=no.
			int const now = !Options.MenuNoise ? 2 : (AccessOptions.MenuStaticReduced ? 1 : 0);
			int const next = (now + (direction < 0 ? 2 : 1)) % 3;
			Options.MenuNoise = next != 2;
			AccessOptions.MenuStaticReduced = next == 1 || (next == 2 && AccessOptions.MenuStaticReduced);
			break;
		}

		case OS_ACCESS_CAPTION_CUTSCENE:
			AccessOptions.CutsceneCaptions = !AccessOptions.CutsceneCaptions;
			break;

		case OS_ACCESS_CAPTION_ANNOUNCER:
			AccessOptions.AnnouncerCaptions = !AccessOptions.AnnouncerCaptions;
			break;

		case OS_ACCESS_CAPTION_SIZE:
			AccessOptions.CaptionSize = (AccessOptions.CaptionSize + (direction < 0 ? 3 : 1)) % 4;
			break;

		case OS_ACCESS_CAPTION_BG:
			AccessOptions.CaptionBackground = std::clamp(AccessOptions.CaptionBackground + (direction < 0 ? -25 : 25), 0, 100);
			break;

		case OS_ACCESS_POPUP_BG:
			AccessOptions.HudPopupBackground = std::clamp(AccessOptions.HudPopupBackground + (direction < 0 ? -5 : 5), 0, 100);
			break;

		case OS_ACCESS_CAPTION_SPEAKERS:
			AccessOptions.CaptionSpeakers = (AccessOptions.CaptionSpeakers + (direction < 0 ? 2 : 1)) % 3;
			break;

		case OS_ACCESS_TTS:
			AccessOptions.ChatSpeech = !AccessOptions.ChatSpeech;
			if (!AccessOptions.ChatSpeech) Chat_Speech_Stop();
			break;

		case OS_ACCESS_TTS_FROM:
			AccessOptions.ChatSpeechFrom = (AccessOptions.ChatSpeechFrom + (direction < 0 ? 2 : 1)) % 3;
			break;

		case OS_ACCESS_TTS_ENGINE:
		case OS_ACCESS_TTS_LANGUAGES: {
			if (setting == OS_ACCESS_TTS_ENGINE) {
				AccessOptions.ChatEngine = (AccessOptions.ChatEngine + (direction < 0 ? 2 : 1)) % 3;
			} else {
				AccessOptions.ChatVoiceAllLanguages = !AccessOptions.ChatVoiceAllLanguages;
			}
			// A stored voice the new engine or language setting no longer lists goes back to Automatic.
			int const stored = Chat_Speech_Voice_Index(AccessOptions.ChatVoice);
			if (stored >= 0 && !Chat_Speech_Voice_Listed(stored)) AccessOptions.ChatVoice[0] = '\0';
			break;
		}

		case OS_ACCESS_TTS_VOICE: {
			// Automatic first, then each voice the Engine and Voice language rows list.
			int const count = Chat_Speech_Voice_Count();
			if (count <= 0) break;
			std::vector<int> choices(1, -1);
			for (int index = 0; index < count; index++) {
				if (Chat_Speech_Voice_Listed(index)) choices.push_back(index);
			}
			int at = 0;
			int const stored = Chat_Speech_Voice_Index(AccessOptions.ChatVoice);
			for (int choice = 1; choice < (int)choices.size(); choice++) {
				if (choices[choice] == stored) at = choice;
			}
			int const next = (at + (direction < 0 ? (int)choices.size() - 1 : 1)) % (int)choices.size();
			snprintf(AccessOptions.ChatVoice, sizeof(AccessOptions.ChatVoice), "%s", choices[next] < 0 ? "" : Chat_Speech_Voice_Name(choices[next]));
			break;
		}

		case OS_ACCESS_TTS_TEST:
			Chat_Speech_Test();
			break;

		case OS_ACCESS_TTS_OWN:
			AccessOptions.ChatSpeechOwn = !AccessOptions.ChatSpeechOwn;
			break;

		case OS_ACCESS_TTS_NAMES:
			AccessOptions.ChatSpeechNames = !AccessOptions.ChatSpeechNames;
			break;

		case OS_XWIS_REMEMBER:
		case OS_XWIS_UNFINISHED: {
			XwisSettingsType & xwis = Xwis_Settings();
			if (setting == OS_XWIS_REMEMBER) xwis.Remember = !xwis.Remember;
			else xwis.AllowUnfinished = !xwis.AllowUnfinished;
			Xwis_Save_Settings();
			break;
		}

		case OS_NET_AUTOCONNECT:
		case OS_NET_JOINQUIT:
		case OS_NET_HOSTSOUND:
		case OS_NET_ONLYVERSION:
		case OS_NET_RELAYMODE:
		case OS_NET_MESSAGES: {
			CnCNetSettingsType & net = CnCNet_Settings();
			switch (setting) {
				case OS_NET_AUTOCONNECT: net.AutoConnect = !net.AutoConnect; break;
				case OS_NET_JOINQUIT: net.JoinQuitMessages = !net.JoinQuitMessages; break;
				case OS_NET_HOSTSOUND: net.HostedSound = !net.HostedSound; break;
				case OS_NET_ONLYVERSION: net.OnlyThisVersion = !net.OnlyThisVersion; break;
				case OS_NET_RELAYMODE: net.RelayMode = net.RelayMode != 0 ? 0 : 1; break;
				case OS_NET_MESSAGES: net.AllowMessages = (net.AllowMessages + (direction < 0 ? CNCNET_MESSAGE_RULES - 1 : 1)) % CNCNET_MESSAGE_RULES; break;
			}
			CnCNet_Save_Settings();
			break;
		}
	}
}


void OptionsScreenClass::Apply_Mode(void)
{
	if (InGame || ModeIndex < 0) return;
	int width = Modes[ModeIndex * 2];
	int height = Modes[ModeIndex * 2 + 1];
	if (width == Options.ScreenWidth && height == Options.ScreenHeight) return;

	OldWidth = Options.ScreenWidth;
	OldHeight = Options.ScreenHeight;
	if (Change_Display_Mode(width, height)) {
		LogicalSurface = HiddenSurface;
		Options.ScreenWidth = width;
		Options.ScreenHeight = height;
		Confirming = true;
		ConfirmStart = GetTickCount();
		LastSecond = -1;
		Status.clear();
	} else {
		Change_Display_Mode(OldWidth, OldHeight);
		LogicalSurface = HiddenSurface;
		Status = "THAT DISPLAY MODE FAILED";
	}
}


void OptionsScreenClass::Revert_Mode(void)
{
	Confirming = false;
	Options.ScreenWidth = OldWidth;
	Options.ScreenHeight = OldHeight;
	Change_Display_Mode(OldWidth, OldHeight);
	LogicalSurface = HiddenSurface;
	for (int index = 0; index + 1 < (int)Modes.size(); index += 2) {
		if (Modes[index] == OldWidth && Modes[index + 1] == OldHeight) {
			ModeIndex = index / 2;
		}
	}
}


bool OptionsScreenClass::Quiet_Tick(int id, int arg) const
{
	if (id != OP_SETTING || Section != OPS_AUDIO) return(false);
	AudioSample const sample = Setting_Sample(arg);
	if (sample == AUDIOSAMPLE_NONE) return(false);
	// Asked before a click changes a switch, so the switch is about to stand the other way.
	AudioSampleLogic::Row const & row = *AudioSampleLogic::Find(sample);
	return(row.Slider || AudioSampleLogic::Plays(sample, !row.OnlyWhenOn || !Setting_On(arg)));
}


bool OptionsScreenClass::Sample_Tick(DWORD now)
{
	if (Section != OPS_AUDIO || PlaylistOpen) {
		WheelSample = AUDIOSAMPLE_NONE;
		Audio_Sample_Stop();
		return(false);
	}
	if (WheelSample != AUDIOSAMPLE_NONE && WheelTurned == 0) WheelTurned = now;
	if (WheelSample != AUDIOSAMPLE_NONE && AudioSampleLogic::Wheel_Rested(now, WheelTurned)) {
		Audio_Sample_Play(WheelSample, true, Holo_Page_Nod());
		WheelSample = AUDIOSAMPLE_NONE;
	}
	// The slider is redrawn about twenty times a second while its sample sounds.
	if (now - SampleDrawn < 50) return(false);
	SampleDrawn = now;
	return(Audio_Sample_Update());
}


bool OptionsScreenClass::Tick(DWORD now)
{
	Pump_Preview();
	if (Sample_Tick(now)) return(true);
	if (Cloud.Update() && Section == OPS_ONLINE) return(true);
	if (DevBenchRunning) {
		bool const worker_done = DevBenchJob && DevBenchJob->Done.load(std::memory_order_acquire);
		bool const cancelled = DevBenchJob && DevBenchJob->Cancel.load(std::memory_order_relaxed);
		if (worker_done && (cancelled || (now - DevBenchRunStartTick) >= DEVBENCH_MIN_VISUAL_MS)) {
			if (DevBenchWorker.joinable()) {
				DevBenchWorker.join();
			}
			if (!cancelled && DevBenchJob) {
				std::lock_guard<std::mutex> lock(DevBenchJob->Mutex);
				DevBenchReport = std::move(DevBenchJob->Result);
				DevBenchHasReport = true;
				DevBenchCopied = false;
				DevBenchScroll = 0;
				DevBenchTimestamp = Shell_Dev_Bench_Timestamp();
				DevBenchCompleteTick = now;
				Shell_Play_Sound(DevBenchReport.AllPassed ? SHELL_SFX_SELECT : SHELL_SFX_BACK);
			}
			DevBenchRunning = false;
			DevBenchRunningCTest = false;
			DevBenchLastDrawTick = now;
			DevBenchJob.reset();
			return(true);
		}
		if (DevBenchLastDrawTick == 0 || (now - DevBenchLastDrawTick) >= 33) {
			DevBenchLastDrawTick = now;
			return(true);
		}
		return(false);
	}
	if (DevBenchOpen && DevBenchCompleteTick != 0 && (now - DevBenchCompleteTick) >= DEVBENCH_FLASH_MS) {
		DevBenchCompleteTick = 0;
		return(true);
	}
	if (Confirming) {
		if (now - ConfirmStart >= CONFIRM_MS) {
			Revert_Mode();
			return(true);
		}
		// The countdown bar moves smoothly at ~15 Hz while the box is up (avoid 60 Hz 4K full-page redraws).
		static DWORD _last_confirm_tick = 0;
		if (now - _last_confirm_tick >= 66) {
			_last_confirm_tick = now;
			return(true);
		}
		return(false);
	}
	if ((PlaylistOpen || (Section == OPS_AUDIO && AudioPage == 0)) && Theme.Still_Playing()) {
		static DWORD _last_audio_tick = 0;
		if (now - _last_audio_tick >= 66) {
			_last_audio_tick = now;
			return(true);
		}
		return(false);
	}
	// The Voice row says it is looking until the speech thread has listed the voices.
	static bool _voices_listed = false;
	if (Section == OPS_ACCESS && !_voices_listed && Chat_Speech_Voice_Count() >= 0) {
		_voices_listed = true;
		return(true);
	}
	if (Section == OPS_ONLINE && DiscordSocial::Bridge_Installed() && DiscordSocial::Consume_Auth_Dirty()) {
		return(true);
	}
	if (Section == OPS_AUDIO) {
		int second = (int)(now / 1000);
		if (second != LastSecond) {
			LastSecond = second;
			return(true);
		}
	}
	if (!InGame && Section == OPS_GAME) {
		uint64_t const rev = UpdateService::Instance().Revision();
		uint64_t const pk_rev = CutscenePack::Service::Instance().Revision();
		if (rev != UpdateRevision || pk_rev != CutscenePackRevision) {
			UpdateRevision = rev;
			CutscenePackRevision = pk_rev;
			return(true);
		}
	}
	return(false);
}


int OptionsScreenClass::Poll(void)
{
	if (!InGame && UpdateService::Instance().Is_Exit_Requested()) {
		return(0);
	}
	return(-1);
}


int OptionsScreenClass::Click(int id, int arg, int direction)
{
	if (Confirming) {
		if (id == OP_KEEP) {
			Confirming = false;
			Options.Save_Settings();
		} else if (id == OP_REVERT) {
			Revert_Mode();
		}
		return(-1);
	}

	if (EditField != 0 && !(id == OP_EDIT && arg == EditField)) {
		Commit_Edit();
	}

	switch (id) {
		case OP_BACK:
			return(0);

		case OP_NAV:
			Transition_Section(Section, arg);
			Section = arg;
			break;

		case OP_NET_TOGGLE: {
			std::vector<CnCNetToggleType> const & toggles = CnCNet_Toggles();
			if (arg >= 0 && arg < (int)toggles.size() && toggles[arg].Available) {
				bool & value = CnCNet_Settings().*(toggles[arg].Value);
				value = !value;
				CnCNet_Save_Settings();
				if (toggles[arg].Value == &CnCNetSettingsType::DiscordStatus || toggles[arg].Value == &CnCNetSettingsType::DiscordInvites) Discord_Refresh();
			}
			break;
		}

		case OP_NET_GAME: {
			std::vector<CnCNetOtherGameType> const & games = CnCNet_Other_Games();
			if (arg < 0 || arg >= (int)games.size()) break;
			std::vector<std::string> & shown = CnCNet_Settings().ShownGames;
			auto found = std::find(shown.begin(), shown.end(), std::string(games[arg].Code));
			if (found != shown.end()) shown.erase(found);
			else shown.push_back(games[arg].Code);
			CnCNet_Save_Settings();
			break;
		}

		case OP_EPIC_TERMS:
		case OP_EPIC_PRIVACY: {
			char const * url = id == OP_EPIC_TERMS
				? "https://legal.epicgames.com/epicgames/tos"
				: "https://legal.epicgames.com/epicgames/privacy-policy";
			Status.clear();
			if (reinterpret_cast<INT_PTR>(ShellExecuteA(nullptr, "open", url, nullptr, nullptr, SW_SHOWNORMAL)) <= 32) {
				Status = std::string("OPEN IN YOUR BROWSER  ") + url;
			}
			break;
		}

		case OP_EDIT:
			if (EditField != arg) {
				EditField = arg;
				EditText = arg >= EDIT_REPLY
					? std::string(QuickReplies.Reply[arg - EDIT_REPLY].Words)
					: std::to_string(arg == EDIT_LOBBY_PORT ? CnCNet_Settings().LanLobbyPort : CnCNet_Settings().LanGamePort);
			}
			break;

		case OP_SETTING:
			Preview_Touch(arg);
			Change(arg, direction);
			if (AudioSample const sample = Setting_Sample(arg); Section == OPS_AUDIO && sample != AUDIOSAMPLE_NONE) {
				WheelSample = AUDIOSAMPLE_NONE;
				bool const on = Setting_On(arg);
				// A switch whose sample cannot be heard keeps the interface's click.
				if (!Audio_Sample_Play(sample, on, Holo_Page_Nod()) && !AudioSampleLogic::Find(sample)->Slider && AudioSampleLogic::Plays(sample, on)) {
					Shell_Play_Sound(SHELL_SFX_TOGGLE);
				}
			}
			break;

		case OP_APPLY_MODE:
			Apply_Mode();
			break;

		case OP_SUBTAB: {
			auto const tabs = Section_Tabs();
			if (tabs.Current && arg >= 0 && arg < (int)tabs.Labels.size()) {
				Transition_Tab(*tabs.Current, arg);
				*tabs.Current = arg;
			}
			break;
		}

		case OP_DISCORD_AUTH:
			if (arg == 0) {
				DiscordSocial::Auth_Disconnect();
			} else {
				DiscordSocial::Auth_Connect();
			}
			break;

		case OP_UPDATE_AUTO:
			if (!InGame) {
				UpdateService::Instance().Set_Auto_Check_Enabled(!UpdateService::Instance().Snapshot().auto_check_enabled);
			}
			break;

		case OP_UPDATE_CHECK:
			if (!InGame) {
				bool const exit_now = UpdateService::Instance().Snapshot().has_update
					? Shell_Update_Run_Available()
					: Shell_Update_Run_Check();
				if (exit_now || UpdateService::Instance().Is_Exit_Requested()) {
					return(0);
				}
			}
			break;

		case OP_UPDATE_VERIFY:
			if (!InGame) {
				if (Shell_Update_Run_Verify() || UpdateService::Instance().Is_Exit_Requested()) {
					return(0);
				}
			}
			break;

		case OP_CUTSCENES_LOCATE:
			if (!InGame && CutscenePath::Is_Folder_Picker_Allowed()) {
				OwnerDraw::Release_Mouse();
				std::string const picked = CutscenePath::Pick_Cutscenes_Folder_Dialog(MainWindow);
				OwnerDraw::Capture_Mouse();
				Keyboard->Clear();
				if (!picked.empty()) {
					CutscenePath::Set_External_Path_And_Reload(picked);
				}
				Dirty = true;
			}
			break;

		case OP_CUTSCENES_AUTODETECT:
			if (!InGame) {
				CutscenePath::Auto_Detect_And_Link();
				Dirty = true;
			}
			break;

		case OP_CUTSCENES_DOWNLOAD:
			if (!InGame) {
				if (CutscenePack::Service::Instance().Get_Snapshot().Is_Busy()) {
					CutscenePack::Service::Instance().Cancel();
				} else {
					CutscenePack::Service::Instance().Start_Download();
				}
				Dirty = true;
			}
			break;

		case OP_CUTSCENES_CLEAR:
			if (!InGame) {
				CutscenePath::Clear_External_Link();
				Dirty = true;
			}
			break;

		case OP_HOTKEYS:
			// The key editor is still the dialog. On the front end it is drawn at the size its
			// art was made for; over a game it keeps the game's display mode.
			if (Shell_Hotkey_Editor()) {
				break;
			}
			OwnerDraw::Release_Mouse();
			if (!InGame) Enter_Menu_Display_Mode();
			Options.Hotkey_Dialog();
			if (!InGame) Enter_Play_Display_Mode();
			OwnerDraw::Capture_Mouse();
			Keyboard->Clear();
			break;

		case OP_CAPTURE_OPEN_FOLDER:
			ScreenCapture_Open_Folder();
			break;

		case OP_CAPTURE_OPEN_CLIPS_FOLDER:
			ClipCapture_Open_Folder();
			break;

		case OP_PERFMON_OPEN_LOGS:
			PerfMon::Open_Logs_Folder();
			break;

		case OP_REPLIES_OPEN:
			Transition_Tab(0, 1);
			RepliesOpen = true;
			break;

		case OP_REPLIES_CLOSE:
			Transition_Tab(1, 0);
			RepliesOpen = false;
			break;

		case OP_REPLIES_ICON:
			QuickReplies.Next_Icon(arg, direction);
			Options.Save_Settings();
			break;

		case OP_REPLIES_RESET:
			QuickReplies.Reset();
			Options.Save_Settings();
			break;

		case OP_PLAYLIST_OPEN:
			Transition_Tab(0, 1);
			PlaylistOpen = true;
			PlaylistScroll = 0;
			break;

		case OP_PLAYLIST_CLOSE:
			Transition_Tab(1, 0);
			PlaylistOpen = false;
			Options.Save_Settings();
			break;

		case OP_PLAYLIST_FILTER:
			PlaylistFilter = std::clamp(arg, 0, 5);
			PlaylistScroll = 0;
			break;

		case OP_PLAYLIST_TOGGLE: {
			ThemeType theme = (ThemeType)arg;
			Set_Track_Enabled(theme, !Theme.Is_Enabled(theme));
			Options.Save_Settings();
			break;
		}

		case OP_PLAYLIST_PLAY: {
			SeekDragging = false;
			if (!Player_Available()) break;
			ThemeType theme = (ThemeType)arg;
			Theme.Play_Song(theme);
			break;
		}

		case OP_PLAYLIST_ALL: {
			bool on = (arg != 0);
			for (ThemeType theme : Filtered_Playlist_Tracks()) {
				Set_Track_Enabled(theme, on);
			}
			Options.Save_Settings();
			break;
		}

		case OP_PLAYLIST_PLAYPAUSE:
			SeekDragging = false;
			if (!Player_Available()) break;
			if (Theme.Still_Playing() || Theme.Is_Player_Paused()) {
				Theme.Toggle_Player_Pause();
			} else if (!Tracks.empty()) {
				Theme.Play_Song(Tracks.front());
			} else if (!AllTracks.empty()) {
				Theme.Play_Song(AllTracks.front());
			}
			break;

		case OP_PLAYLIST_PREV: {
			SeekDragging = false;
			if (!Player_Available()) break;
			std::vector<ThemeType> const & pool = !Tracks.empty() ? Tracks : AllTracks;
			if (!pool.empty()) {
				int idx = 0;
				ThemeType cur = Theme.What_Is_Playing();
				for (int i = 0; i < (int)pool.size(); i++) {
					if (pool[i] == cur) {
						idx = (i - 1 + (int)pool.size()) % (int)pool.size();
						break;
					}
				}
				Theme.Play_Song(pool[idx]);
			}
			break;
		}

		case OP_PLAYLIST_SHUFFLE:
			Options.Set_Shuffle(!Options.IsScoreShuffle);
			Options.Save_Settings();
			break;

		case OP_PLAYLIST_REPEAT:
			Options.Set_Repeat_Mode((Options.ScoreRepeatMode + 1) % THEME_REPEAT_COUNT);
			Options.Save_Settings();
			break;

		case OP_PLAYLIST_NEXT: {
			SeekDragging = false;
			if (!Player_Available()) break;
			ThemeType next = Theme.Next_Song(Theme.What_Is_Playing(), true);
			if (next != THEME_NONE) {
				Theme.Play_Song(next);
			} else if (!Tracks.empty()) {
				Theme.Play_Song(Tracks.front());
			}
			break;
		}

		case OP_DEV_BENCH_VIEW:
			if (DevBenchRunning || DevBenchHasReport) {
				DevBenchCopied = false;
				DevBenchOpen = true;
			}
			break;

		case OP_DEV_BENCH_RERUN:
			if (!DevBenchRunning) {
				Run_Dev_Bench(false);
			}
			break;

		case OP_DEV_BENCH_CTEST:
			if (!DevBenchRunning) {
				Run_Dev_Bench(true);
			}
			break;

		case OP_DEV_BENCH_COPY:
			if (!DevBenchRunning) {
				Copy_Dev_Bench_Report();
			}
			break;

		case OP_DEV_BENCH_CLOSE:
			if (DevBenchRunning && DevBenchJob) {
				DevBenchJob->Cancel.store(true, std::memory_order_relaxed);
			}
			DevBenchOpen = false;
			break;
	}
	return(-1);
}


int OptionsScreenClass::Key(int code, int key)
{
	if (Confirming) {
		if (code == VK_RETURN) {
			Shell_Play_Sound(SHELL_SFX_SELECT);
			Confirming = false;
			Options.Save_Settings();
		}
		if (code == VK_ESCAPE) {
			Revert_Mode();
		}
		return(-1);
	}

	if (code == VK_SPACE && Section == OPS_AUDIO && (PlaylistOpen || AudioPage == 0)) {
		return(Click(OP_PLAYLIST_PLAYPAUSE, 0, 1));
	}
	if (PlaylistOpen) {
		if (code == VK_ESCAPE || code == VK_RETURN) {
			if (code == VK_RETURN) {
				Shell_Play_Sound(SHELL_SFX_SELECT);
			}
			Transition_Tab(1, 0);
			PlaylistOpen = false;
			Options.Save_Settings();
		} else if (code == VK_UP || code == VK_DOWN || code == VK_PRIOR || code == VK_NEXT) {
			int step = (code == VK_PRIOR || code == VK_NEXT) ? PlaylistRows : 1;
			if (code == VK_UP || code == VK_PRIOR) step = -step;
			int total = (int)Build_Playlist_Rows().size();
			int max_scroll = std::max(0, total - PlaylistRows);
			PlaylistScroll = std::clamp(PlaylistScroll + step, 0, max_scroll);
		}
		return(-1);
	}
	if (DevBenchOpen) {
		if (DevBenchRunning) {
			if (code == VK_ESCAPE) {
				if (DevBenchJob) {
					DevBenchJob->Cancel.store(true, std::memory_order_relaxed);
				}
				DevBenchOpen = false;
			}
			return(-1);
		}
		if (code == VK_ESCAPE || code == VK_RETURN) {
			if (code == VK_RETURN) {
				Shell_Play_Sound(SHELL_SFX_SELECT);
			}
			DevBenchOpen = false;
		} else if (code == VK_HOME) {
			DevBenchScroll = 0;
		} else if (code == VK_END) {
			int total = (int)Build_Dev_Bench_Rows().size();
			DevBenchScroll = std::max(0, total - DevBenchRows);
		} else if (code == VK_UP || code == VK_DOWN || code == VK_PRIOR || code == VK_NEXT) {
			int step = (code == VK_PRIOR || code == VK_NEXT) ? DevBenchRows : 1;
			if (code == VK_UP || code == VK_PRIOR) step = -step;
			int total = (int)Build_Dev_Bench_Rows().size();
			int max_scroll = std::max(0, total - DevBenchRows);
			DevBenchScroll = std::clamp(DevBenchScroll + step, 0, max_scroll);
		}
		return(-1);
	}

	if (EditField != 0) {
		switch (code) {
			case VK_RETURN:
				Shell_Play_Sound(SHELL_SFX_SELECT);
				Commit_Edit();
				return(-1);
			case VK_ESCAPE:
				EditField = 0;
				return(-1);
			case VK_BACK:
				if (!EditText.empty()) EditText.pop_back();
				return(-1);
			case VK_TAB:
				if (EditField >= EDIT_REPLY) {
					int const next = (EditField - EDIT_REPLY + 1) % QUICK_REPLY_COUNT;
					Commit_Edit();
					EditField = EDIT_REPLY + next;
					EditText = QuickReplies.Reply[next].Words;
				}
				return(-1);
		}
		char ch = Keyboard->To_ASCII((KeyNumType)key);
		if (EditField >= EDIT_REPLY) {
			if (Quick_Reply_Char(ch) && (int)EditText.size() < QUICK_REPLY_WORDS) EditText.push_back(ch);
			return(-1);
		}
		if (isdigit((unsigned char)ch) && EditText.size() < 5) EditText.push_back(ch);
		return(-1);
	}

	if (RepliesOpen) {
		if (code == VK_ESCAPE || code == VK_RETURN) {
			Transition_Tab(1, 0);
			RepliesOpen = false;
		}
		return(-1);
	}

	switch (code) {
		case VK_ESCAPE:
			return(0);
		case VK_LEFT:
		case VK_RIGHT:
		case VK_PRIOR:
		case VK_NEXT: {
			auto const tabs = Section_Tabs();
			if (!tabs.Current) break;
			int const count = (int)tabs.Labels.size();
			int const step = code == VK_LEFT || code == VK_PRIOR ? -1 : 1;
			if (count > 1) Transition_Tab(0, step);
			*tabs.Current = (*tabs.Current + step + count) % count;
			Shell_Play_Sound(SHELL_SFX_SELECT);
			break;
		}
		case VK_UP:
		case VK_DOWN:
		case VK_TAB: {
			int at = 0;
			for (int i = 0; i < (int)Sections.size(); i++) if (Sections[i] == Section) at = i;
			int count = (int)Sections.size();
			int const step = code == VK_UP || (code == VK_TAB && (key & WWKEY_SHIFT_BIT)) ? -1 : 1;
			at = (at + count + step) % count;
			if (Sections[at] != Section) {
				Transition_Section(0, step);
				Shell_Play_Sound(SHELL_SFX_SELECT);
			}
			Section = Sections[at];
			break;
		}
	}
	return(-1);
}

}


/// <summary>
/// Puts the game a match is to be played as in force, the way the main menu's rules switch
/// used to: Firestorm switched on and required, or the base game alone.
/// </summary>
/// <returns>bool; Did the game in force change? If so the map list was read again.</returns>
bool Shell_Set_Expansion(bool firestorm)
{
	firestorm = firestorm && Addon_Installed(ADDON_FIRESTORM);
	if (Addon_Enabled(ADDON_FIRESTORM) == firestorm && Is_Required_Addon(firestorm ? ADDON_FIRESTORM : ADDON_BASE_GAME)) {
		return(false);
	}
	Disable_Addon(ADDON_ANY);
	if (firestorm) {
		Enable_Addon(ADDON_FIRESTORM);
		Set_Required_Addon(ADDON_FIRESTORM);
	} else {
		Set_Required_Addon(ADDON_BASE_GAME);
	}
	Session.Read_Scenario_Descriptions();
	return(true);
}


/// <summary>
/// Runs the v2 skirmish setup screen in place of the skirmish dialog.
/// </summary>
/// <returns>Returns 1 if the player started a game, 0 if they backed out, and -1 if the shell
/// is unavailable at this resolution and the dialog should be used.</returns>
void Shell_Skirmish_Request_Quick_Start(bool on)
{
	_QuickStart = on;
}


void Shell_Live_Play_Page(bool on)
{
	// What the page and its battles set is put back when the player leaves for the main menu, so no other game sees it.
	static GameOptionsType _options;
	static int _level = 0;
	static int _speed = 0;
	static bool _firestorm = false;
	if (on == _LivePlayPage) return;
	if (on) {
		_firestorm = Addon_Enabled(ADDON_FIRESTORM);
		_options = Session.Options;
		_level = BuildLevel;
		_speed = Options.GameSpeed;
	} else {
		Session.Options = _options;
		BuildLevel = _level;
		Options.GameSpeed = _speed;
		_LivePlayMission = false;
		Shell_Set_Expansion(_firestorm);
	}
	_LivePlayPage = on;
}


bool Shell_Live_Play_Page(void)
{
	return(_LivePlayPage);
}


bool Shell_Live_Play_Mission(int & difficulty)
{
	if (!_LivePlayPage || !_LivePlayMission) return(false);
	difficulty = _LivePlayMissionDifficulty;
	return(true);
}


bool Shell_Skirmish_Saved_Setup(std::string & map, int & credits)
{
	INIClass ini;
	if (!Profiles.Load_Skirmish(ini) || !ini.Is_Present("Setup")) return(false);
	char buffer[128] = "";
	ini.Get_String("Setup", "Map", "", buffer, sizeof(buffer));
	map = buffer;
	credits = ini.Get_Int("Setup", "Credits", 0);
	return(true);
}


int Shell_Skirmish_Setup(void)
{
	ModeMaps::Stop_Worker();
	// Taken here so that a request is never left over for a later visit by the early return below.
	bool const live = _LivePlayPage;
	bool const quick = _QuickStart && !live;
	_QuickStart = false;
	Enter_Play_Display_Mode();
	if (!Shell_Menu_Available()) {
		// The menu left the holotable up for this screen (queue/w2/holopages-2520.md): it hands over here instead.
		Shell_Holo_Hand_Over();
		Shell_Holo_Release();
		Enter_Menu_Display_Mode();
		return(-1);
	}

	// Each page returns to its own map, not to the one picked last on the other.
	static std::string _live_map, _live_listed;
	if (live) {
		std::swap(LastSkirmishMap, _live_map);
		std::swap(LastListedMap, _live_listed);
	}

	int result = 0;
	{
		SkirmishScreenClass screen(live);
		if (Shell_Shot_Folder() != nullptr) {
			screen.Shoot_Seats(Shell_Shot_Folder());
			// A test run ends here; nothing of the session needs saving.
			ExitProcess(0);
		}
		if (Holo_Shot_Match()) {
			// Test only (HoloShotSet=p2cmatch): the page as the player sees it, then START clicked through Step.
			result = screen.Holo_Match_Shoot(Holo_Shot_Folder());
		} else {
			// A start the setup refuses (a map gone, seats the map cannot hold) shows the screen as usual.
			result = (quick && screen.Quick_Start()) ? 1 : screen.Run();
		}
	}
	if (live) {
		std::swap(LastSkirmishMap, _live_map);
		std::swap(LastListedMap, _live_listed);
	}

	if (MultiplayerMapPreview != NULL) {
		delete MultiplayerMapPreview;
		MultiplayerMapPreview = NULL;
	}

	if (result != 1) {
		_LivePlayMission = false;
		Scenario_Set_Lifeforms_Override(-1);
		Enter_Menu_Display_Mode();
		return(0);
	}
	ModeMaps::Stop_Worker();
	// Into a match: the holotable fades out over the battle's loading and its GPU layers go, as the tour's deploy does.
	Shell_Holo_Hand_Over();
	Shell_Holo_Release();
	return(1);
}


void Shell_Prefetch_Display_Modes(void)
{
	if (Display_Mode_List().valid()) return;
	Display_Mode_List() = std::async(std::launch::async, []() {
		std::vector<int> list;
		int * modes = EnumDisplayModes(640, 400, 8192, 8192);
		if (modes != NULL) {
			for (int * mode = modes; mode[0] != 0; mode += 2) {
				list.push_back(mode[0]);
				list.push_back(mode[1]);
			}
			delete [] modes;
		}
		DEVMODE desktop = {};
		desktop.dmSize = sizeof(desktop);
		if (EnumDisplaySettings(NULL, ENUM_CURRENT_SETTINGS, &desktop)) {
			ScaledModes::Add(list, (int)desktop.dmPelsWidth, (int)desktop.dmPelsHeight);
		}
		return(list);
	}).share();
}


/// <summary>
/// Runs the v2 options screen in place of the options dialogs.
/// </summary>
/// <returns>bool; Did the screen run? If not, the dialogs should be used.</returns>
bool Shell_Options_Setup(void)
{
	Enter_Play_Display_Mode();
	if (!Shell_Menu_Available()) {
		// The menu left the holotable up for this screen (queue/w2/holopages-2520.md): it hands over here instead.
		Shell_Holo_Hand_Over();
		Shell_Holo_Release();
		Enter_Menu_Display_Mode();
		return(false);
	}

	// Game logic is held off while the options are up, as the dialog does.
	bool old_game_active = GameActive;
	GameActive = false;
	{
		OptionsScreenClass screen(false);
		screen.Run();
		screen.Commit();
	}
	GameActive = old_game_active;

	Options.Save_Settings();
	Enter_Menu_Display_Mode();
	return(true);
}


void Shell_Options_Holo_Shoot(char const * folder)
{
	{
		OptionsScreenClass screen(false);
		screen.Holo_Shoot_Sections(folder);
		screen.Commit();
	}
	Options.Save_Settings();
}


void Shell_Options_Updater_Holo_Shoot(char const * folder)
{
	if (folder == nullptr || folder[0] == '\0') {
		return;
	}
	OptionsScreenClass screen(false);
	HoloShellClass::Get().Freeze(Holo_Shot_Clock());
	screen.Begin();
	screen.Holo_Shot_Passes(48);
	screen.Holo_Shot_Still(folder, "updater_options_gdi");
	screen.End();
}


void Shell_Options_Preview_Shoot(char const * folder)
{
	{
		OptionsScreenClass screen(false);
		screen.Shoot_Previews(folder);
	}
	Shell_Hotkeys_Holo_Shoot(folder, "optprev_menu");
}


// Test only (HoloShot, HoloShotSet=p1): both pilot pages on the holotable in the scheme the menu shows.
void Shell_Pages_Holo_Shoot(char const * folder, char const * scheme)
{
	if (!Holo_Shot_Logos()) {
		OptionsScreenClass screen(false);
		screen.Holo_Shoot(folder, scheme);
	}
	{
		SkirmishScreenClass screen;
		screen.Holo_Shoot(folder, scheme);
	}
	if (MultiplayerMapPreview != NULL) {
		delete MultiplayerMapPreview;
		MultiplayerMapPreview = NULL;
	}
}


// Test only (HoloShot, HoloShotSet=r6; queue/w2/holoshell-2500-r6.md, Captures): Options and Skirmish on the holotable
// in the scheme the menu shows, each with its focus marks.
void Shell_Pages_Round6_Shoot(char const * folder, char const * scheme)
{
	{
		OptionsScreenClass screen(false);
		screen.Holo_Shoot_Round6(folder, scheme);
	}
	{
		SkirmishScreenClass screen;
		screen.Holo_Shoot_Round6(folder, scheme);
	}
	if (MultiplayerMapPreview != NULL) {
		delete MultiplayerMapPreview;
		MultiplayerMapPreview = NULL;
	}
}


// Test only (HoloShot, HoloShotSet=s3001w/s3001l): Options as opened over the match, and its Video page.
void OptionsScreenClass::Match_Shoot(void)
{
	bool const focus = GameInFocus;
	GameInFocus = true;
	Begin();
	for (int section : {Section, (int)OPS_VIDEO}) {
		if (section != Section) Transition_Section(Section, section);
		Section = section;
		Dirty = true;
		char name[64];
		snprintf(name, sizeof(name), "match_options_%s", OptionPageNames[section]);
		if (Holo_Shot_Hud_Trial() && Holo_Shot_Folder() != nullptr) {
			Video_Hold_Cloud_Overlay(true);
			for (int step = 0; step < 22; step++) {
				Dirty = true;
				Step();
				Sleep(17);
			}
			std::string const path = std::string(Holo_Shot_Folder()) + "\\" + name + ".png";
			bool const asked = Backend_Request_Screenshot_Report(path.c_str(), name);
			for (int step = 0; step < 8; step++) {
				Dirty = true;
				Step();
				Sleep(17);
			}
			bool const written = Backend_Wait_Screenshots(5000);
			Video_Hold_Cloud_Overlay(false);
			DebugString("HoloShot: %s %s (gpu-modal)\n", name, asked && written ? "saved" : "FAILED");
		} else {
			Step();
			Holo_Shot_Page_Still(*this, Holo_Page(), name);
		}
	}
	if (Holo_Shot_Hud_Trial()) {
		Holo_Input_Check("settings", "match", "match colours", Holo_Page_Theme() == Shell_Match_Theme());
		Holo_Input_Check("settings", "match", "switch to Audio", Shot_Click(OP_NAV, OPS_AUDIO) == -1 && Section == OPS_AUDIO);
		Holo_Input_Check("settings", "match", "expand player", Shot_Click(OP_PLAYLIST_OPEN, 0) == -1 && PlaylistOpen);
		Holo_Input_Check("settings", "match", "dismiss player", Shot_Key(VK_ESCAPE) == -1 && !PlaylistOpen && Section == OPS_AUDIO);
		Holo_Input_Check("settings", "match", "ambience", Shot_Click(OP_SUBTAB, 1) == -1 && AudioPage == 1);
		Holo_Input_Check("settings", "match", "back to mix", Shot_Click(OP_SUBTAB, 0) == -1 && AudioPage == 0);
	}
	End();
	GameInFocus = focus;
}


// Test only (HoloShotSet=optprev, or HudTrialTag=optprev over a match): the pages with preview pictures as a player
// changes their settings, and on the holotable sixty frames of one film. Every change is taken back by the same rows.
void OptionsScreenClass::Shoot_Previews(char const * folder)
{
	if (folder == nullptr) return;
	char const * const where = InGame ? "match" : "menu";
	auto values = []() {
		return(std::make_tuple(AccessOptions.HealthBars, Options.DamagedHealthBars, Options.HdUnitIndicators, Options.UnitIndicatorStyle, Options.SidebarCameoText,
			AccessOptions.HudHouseColour, Options.ScaleMode, Options.IntegerScaling, AA3DOptions.AntiAliasMode, AA3DOptions.Sharpen3D,
			Options.ShroudFeatherWidth, Options.WaterDisplacement, Options.GrassBlades, Options.CrowdDensity, Options.CollapseStyle,
			Options.BuildingCollapse, Options.ImpactSparks));
	};
	auto const before = values();
	int const sharpen = AA3DOptions.Sharpen3D;
	float const feather = Options.ShroudFeatherWidth;
	bool const focus = GameInFocus;
	GameInFocus = true;
	Begin();
	if (InGame) Video_Hold_Cloud_Overlay(true);

	auto settle = [&](DWORD least) {
		DWORD const start = GetTickCount();
		do {
			Windows_Message_Handler();
			Step();
			Sleep(5);
		} while (GetTickCount() - start < least || (GetTickCount() - start < 4000 && !Preview.Settled(true)));
		return(Preview.Settled(true));
	};
	auto still = [&](char const * what, bool rest = true) {
		// The pointer rests on the section's own name, so that no tip comes up.
		if (rest) Shot_Point(OP_NAV, Section);
		bool const ready = settle(rest ? 700 : 1200);
		Holo_Input_Check("preview", where, what, ready);
		char name[80];
		snprintf(name, sizeof(name), "optprev_%s_%s", where, what);
		Preview.Hold(true);
		if (InGame) {
			std::string const path = std::string(folder) + "\\" + name + ".png";
			bool const asked = Backend_Request_Screenshot_Report(path.c_str(), name);
			for (int step = 0; step < 8; step++) {
				Dirty = true;
				Step();
				Sleep(17);
			}
			bool const written = Backend_Wait_Screenshots(5000);
			DebugString("HoloShot: %s %s\n", name, asked && written ? "saved" : "FAILED");
		} else {
			Holo_Shot_Still(folder, name);
		}
		Preview.Hold(false);
	};
	auto click = [&](int id, int arg, int button = VK_LBUTTON) {
		if (Shot_Click(id, arg, button) != -1) {
			DebugString("HoloInput: preview %s: control %d/%d: FAILED\n", where, id, arg);
		}
	};

	settle(700);
	click(OP_NAV, OPS_INTERFACE);
	still("interface");
	click(OP_SETTING, OS_ACCESS_HEALTHBARS);
	click(OP_SETTING, OS_HDINDICATORS);
	still("interface_units");
	click(OP_SETTING, OS_HDINDICATORS);
	click(OP_SETTING, OS_ACCESS_HEALTHBARS, VK_RBUTTON);
	click(OP_SETTING, OS_UNIT_LOOK);
	still("interface_ring");
	click(OP_SETTING, OS_UNIT_LOOK);
	still("interface_arrow");
	click(OP_SETTING, OS_UNIT_LOOK);
	still("interface_outline");
	click(OP_SETTING, OS_UNIT_LOOK);
	click(OP_SETTING, OS_CAMEOTEXT);
	click(OP_SETTING, OS_ACCESS_HUDCOLOUR);
	still("interface_sidebar");
	click(OP_SETTING, OS_ACCESS_HUDCOLOUR);
	click(OP_SETTING, OS_CAMEOTEXT);

	click(OP_NAV, OPS_VIDEO);
	still("video1_display");
	click(OP_SETTING, OS_SCALEMODE);
	still("video1_scale_filter");
	click(OP_SETTING, OS_INTEGER);
	still("video1_integer_scaling");
	click(OP_SETTING, OS_INTEGER);
	click(OP_SETTING, OS_SCALEMODE, VK_RBUTTON);
	click(OP_SETTING, OS_ANTI_ALIAS);
	still("video1_anti_aliasing");
	click(OP_SETTING, OS_ANTI_ALIAS, VK_RBUTTON);
	click(OP_SETTING, OS_SHARPEN_3D);
	still("video1_3d_sharpening");
	Shot_Point(OP_SETTING, OS_SHARPEN_3D);
	still("video1_tip_over_picture", false);
	click(OP_SETTING, OS_SHROUD_FEATHER);
	still("video1_soft_edge_width");
	AA3DOptions.Sharpen3D = sharpen;
	Backend_Set_AA3D(AA3DOptions.AntiAliasMode, AA3DOptions.AnisoMode, AA3DOptions.Sharpen3D);
	Set_Shroud_Feather(feather);

	click(OP_SUBTAB, 1);
	still("video2_water_reflections");
	click(OP_SETTING, OS_WATER_DISPLACEMENT);
	still("video2_moving_water");
	click(OP_SETTING, OS_WATER_DISPLACEMENT);
	click(OP_SETTING, OS_GRASS_BLADES);
	still("video2_grass_blades");
	click(OP_SETTING, OS_GRASS_BLADES);
	click(OP_SETTING, OS_CROWD_DENSITY);
	still("video2_urban_crowds");
	click(OP_SETTING, OS_CROWD_DENSITY, VK_RBUTTON);

	click(OP_SUBTAB, 2);
	still("video3_collapse");
	if (Holo_Page()) {
		int saved = 0;
		int moved = 0;
		for (int frame = 0; frame < 60; frame++) {
			unsigned const shown = Preview.Film_Frames();
			DWORD const start = GetTickCount();
			while (Preview.Film_Frames() == shown && GetTickCount() - start < 200) {
				Windows_Message_Handler();
				Step();
				Sleep(1);
			}
			Preview.Hold(true);
			if (Preview.Film_Frames() != shown) moved++;
			char name[32];
			snprintf(name, sizeof(name), "film_%03d", frame);
			std::string const path = std::string(folder) + "\\" + name + ".png";
			bool const asked = Backend_Request_Screenshot_Report(path.c_str(), name);
			Holo_Shot_Passes(3);
			if (asked && Backend_Wait_Screenshots(5000)) saved++;
			Preview.Hold(false);
		}
		DebugString("HoloShot: film: %d of 60 pictures saved, the film moved on in %d\n", saved, moved);
	}
	click(OP_SETTING, OS_COLLAPSE_STYLE);
	still("video3_collapse_style");
	click(OP_SETTING, OS_COLLAPSE_STYLE, VK_RBUTTON);
	click(OP_SETTING, OS_BUILDING_COLLAPSE);
	still("video3_collapse_off");
	click(OP_SETTING, OS_BUILDING_COLLAPSE);
	click(OP_SETTING, OS_IMPACT_SPARKS);
	still("video3_impact_sparks");
	click(OP_SETTING, OS_IMPACT_SPARKS, VK_RBUTTON);

	click(OP_NAV, OPS_AUDIO);
	still("audio1");
	Holo_Input_Check("preview", where, "every value put back", values() == before);
	if (InGame) Video_Hold_Cloud_Overlay(false);
	End();
	GameInFocus = focus;
}


void Shell_Options_Preview_Match_Shoot(void)
{
	if (Holo_Shot_Folder() == nullptr) return;
	{
		OptionsScreenClass screen(true);
		screen.Shoot_Previews(Holo_Shot_Folder());
	}
	bool const focus = GameInFocus;
	GameInFocus = true;
	Shell_Hotkeys_Holo_Shoot(Holo_Shot_Folder(), "optprev_match");
	GameInFocus = focus;
}


void Shell_Options_Match_Shoot(void)
{
	if (Holo_Shot_Options_Preview() && Holo_Shot_Folder() != nullptr) {
		Shell_Options_Preview_Match_Shoot();
		return;
	}
	OptionsScreenClass screen(true);
	screen.Match_Shoot();
}


// Test only (HoloShot, HoloShotSet=unbox): Options, the map tabs and the CnCNet pages (GDI only), and Skirmish. The second
// scheme's Skirmish opens as after a restart: the generated map is gone from the session's list.
void Shell_Pages_Open_Shoot(char const * folder, char const * scheme, bool options)
{
	if (options) {
		OptionsScreenClass screen(false);
		screen.Holo_Shoot_Open(folder);
	}
	if (!options) {
		Session.Read_Scenario_Descriptions();
	}
	{
		SkirmishScreenClass screen;
		screen.Holo_Shoot_Open(folder, scheme);
	}
	if (options) {
		{
			SkirmishScreenClass screen;
			screen.Holo_Shoot_Tabs(folder, scheme);
		}
		Shell_CnCNet_Holo_Shoot(folder, scheme);
	}
	if (MultiplayerMapPreview != NULL) {
		delete MultiplayerMapPreview;
		MultiplayerMapPreview = NULL;
	}
}


// Test only (HoloShot, HoloShotSet=p1): the holotable turned off on the Options page (the last of the set: the
// holotable is released).
void Shell_Pages_Holo_Off_Shoot(char const * folder)
{
	OptionsScreenClass screen(false);
	screen.Holo_Off_Shoot(folder);
}


/// <summary>
/// Runs the v2 settings screen over a game in progress, in place of the game controls dialog.
/// </summary>
/// <returns>bool; Did the screen run? If not, the dialog should be used.</returns>
void Shell_Options_Shoot(char const * folder)
{
	OptionsScreenClass screen(false);
	screen.Shoot_Dev(folder);
}


bool Shell_Game_Settings(void)
{
	if (!Shell_Dialogs_Available()) {
		return(false);
	}
	{
		OptionsScreenClass screen(true);
		screen.Run();
		screen.Commit();
	}
	Options.Save_Settings();
	return(true);
}
