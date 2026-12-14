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

#include "accessoptions.h"
#include "announceduck.h"
#include "addon.h"
#include "atmosfeatures.h"

#include "_keyboar.h"
#include "_map.h"
#include "_rules.h"
#include "_surface.h"
#include "_xmouse.h"
#include "ccfile.h"
#include "chatspeech.h"
#include "cheats.h"
#include "computerlevel.h"
#include "conquer.h"
#include "data.h"
#include "devoptions.h"
#include "zoomdemo.h"
#include "devsuite.h"
#include "discordrpc.h"
#include "discordsocial.h"
#include "dsaudio.h"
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
#include "goptions.h"
#include "ini.h"
#include "profile.h"
#include "house.h"
#include "houstype.h"
#include "init.h"
#include "keyboard.h"
#include "lamppost.h"
#include "language/language.h"
#include "mainopt.h"
#include "mapgen.h"
#include "modemaps.h"
#include "mplayer.h"
#include "mpload.h"
#include "msgloop.h"
#include "netshare.h"
#include "ownrdraw.h"
#include "overlayhost.h"
#include "playercolors.h"
#include "preview.h"
#include "queue.h"
#include "rules.h"
#include "scenario.h"
#include "seatlimit.h"
#include "session.h"
#include "shellcncnet.h"
#include "shellxwis.h"
#include "shelldraw.h"
#include "shellmenu.h"
#include "shellscreen.h"
#include "shroudfx.h"
#include "spawner.h"
#include "dbgprint.h"
#include "surface.h"
#include "techno.h"
#include "theme.h"
#include "timelimit.h"
#include "unit.h"
#include "zonemode.h"
#include "hdrencode.h"
#include "video.h"
#include "worldfilter.h"
#include "win.h"
#include "bgfxbackend.h"
#include "wincursor.h"
#include "xsurface.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <future>
#include <string>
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
	SK_SLOT_STYLE,
	SK_RANDOM,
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

char const * const MapKindTag[MAPKIND_COUNT] = {"ANY", "TS", "FS", "GEN", "CUSTOM"};

/*
**	The maps the game itself lists as Firestorm's, by file name in capitals. The game knows a
**	multiplayer map by the packet that lists it: MISSIONS.PKT holds Tiberian Sun's, and the
**	expansion's own packet (MULTI01.PKT) holds Firestorm's; each entry also names the disc it
**	shipped on, 2 being Firestorm's. The map files themselves say nothing: the patched
**	MULTI.MIX carries both games' maps side by side, so the archive cannot tell them apart.
*/
std::vector<std::string> FirestormMaps;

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
		if (!all && ini.Get_Int(name, "CD", 0) < 2) continue;
		std::string map = std::string(name) + ".MAP";
		_strupr(&map[0]);
		FirestormMaps.push_back(map);
	}
}

void Read_Firestorm_Maps(void)
{
	FirestormMaps.clear();
	Note_Firestorm_Maps("MISSIONS.PKT", false);
	char packet[32];
	snprintf(packet, sizeof(packet), "MULTI%02d.PKT", (int)ADDON_FIRESTORM);
	Note_Firestorm_Maps(packet, true);
}

bool Is_Firestorm_Map(char const * filename)
{
	std::string map(filename);
	_strupr(&map[0]);
	return(std::find(FirestormMaps.begin(), FirestormMaps.end(), map) != FirestormMaps.end());
}

int const BiomeText[BIOME_COUNT] = {TXT_BIOME_TUNDRA, TXT_BIOME_TAIGA, TXT_BIOME_TEMPERATE, TXT_BIOME_DESERT, TXT_BIOME_MUTATED};
int const TimeText[TIME_OF_DAY_COUNT] = {TXT_TIME_MORNING, TXT_TIME_AFTERNOON, TXT_TIME_DUSK, TXT_TIME_NIGHT};
int const SizeText[MAPSIZE_COUNT] = {TXT_MAPSIZE_SMALL, TXT_MAPSIZE_MEDIUM, TXT_MAPSIZE_LARGE, TXT_MAPSIZE_VERY_LARGE};
char const * const SymmetryName[SYMMETRY_COUNT] = {"OFF", "180\xC2\xB0", "4-WAY"};

// The generator's sliders, with the span the generator dialog gives each.
struct GenSliderType
{
	char const * Label;
	int MapSeedClass::* Field;
	int Min;
	int Max;
	bool Firestorm;
	bool TechOnly;		// Only meaningful while the tech structures option is on.
};

GenSliderType const GenSliders[] = {
	{"Players", &MapSeedClass::NumPlayers, 2, MAX_START_POSITIONS, false},
	{"Tiberium", &MapSeedClass::Tiberium, 1, 100, false},
	{"Fields", &MapSeedClass::TiberiumLayout, 0, 100, false},
	{"Hills", &MapSeedClass::Hills, 0, 100, false},
	{"Water", &MapSeedClass::WaterAmount, 0, 100, false},
	{"Cliffs", &MapSeedClass::Cliffs, 0, 100, false},
	{"Vegetation", &MapSeedClass::Vegetation, 0, 100, false},
	{"Cities", &MapSeedClass::Cities, 0, 100, false},
	{"Access", &MapSeedClass::Accessibility, 0, 100, false},
	{"Tech structures", &MapSeedClass::TechStructures, 1, 8, false, true},
	{"Veinholes", &MapSeedClass::VeinholeMonsters, 0, 5, true},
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

	SKR_COUNT
};

char const * const RuleName[SKR_COUNT] = {
	"Bases", "Crates", "Fog of war", "Shroud", "Destroyable bridges", "MCV redeploy", "Short game", "Multi-engineer",
	"Harvester truce", "Alliances", "Active weather", "Support powers", "Multiple build queues", "Friendly fire"
};

// A mode names the rules it fixes in the same order the screen lists them.
static_assert((int)SKR_COUNT == (int)MODERULE_COUNT && (int)SKR_BASES == (int)MODERULE_BASES && (int)SKR_SHROUD == (int)MODERULE_SHROUD
	&& (int)SKR_SHORT == (int)MODERULE_SHORT && (int)SKR_TRUCE == (int)MODERULE_TRUCE && (int)SKR_ALLIES == (int)MODERULE_ALLIES && (int)SKR_WEATHER == (int)MODERULE_WEATHER && (int)SKR_SUPPORTPOWERS == (int)MODERULE_SUPPORTPOWERS
	&& (int)SKR_BUILDQUEUES == (int)MODERULE_BUILDQUEUES && (int)SKR_FRIENDLYFIRE == (int)MODERULE_FRIENDLYFIRE,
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


class SkirmishScreenClass : public ShellScreenClass
{
	public:
		SkirmishScreenClass(void);

		void Generation_Frame(void);
		void Shoot_Seats(char const * folder);
		void Holo_Shoot(char const * folder, char const * scheme);
		void Holo_Shoot_Round6(char const * folder, char const * scheme);
		// Test only (HoloShotSet=p2cmatch): the page as opened, a still of it, then START clicked through Step; returns
		// what Run would have (1 when the match starts).
		int Holo_Match_Shoot(char const * folder);
		// The holotable menu's "play last setup": the saved setup started without showing the screen.
		bool Quick_Start(void) {return(Start_Game());}

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual bool Text_Active(void) const override {return(Editing || Naming || SeedEditing);}
		virtual void Drag(int id, int arg, float fraction) override;
		virtual void Wheel(int id, int arg, int steps) override;
		virtual bool Tick(DWORD now) override;

	private:
		void Render_Maps(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Preview(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Rules(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Players(ShellCanvasClass & canvas, float x, float y, float w);
		void Render_Seat_Columns(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Render_Generator(ShellCanvasClass & canvas, float x, float y, float w, float h);

		int Random_Index(void) const;
		void Enter_Generator(void);
		void Leave_Generator(void);
		bool Gen_Slider_Enabled(int slider) const;
		void Apply_Typed_Seed(void);
		void Gen_Apply_Rules(void);
		void Gen_Cycle(int which, int direction);
		void Gen_Step(int slider, int steps);
		bool Generate(char const * why);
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
		void Select_Map(int index);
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

		std::vector<int> Houses;
		bool SuppressProfileArm = false;
		SlotType Slots[SLOT_COUNT];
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

		// The map picked before the generator opened, and whether the player has since had a map
		// built (on request, or live after a change), saved or loaded; if not, closing the generator
		// picks that map again. GenChanged: a setting was changed since the generator opened.
		int GenPrevMap;
		bool GenKeep;
		bool GenChanged;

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


SkirmishScreenClass::SkirmishScreenClass(void) :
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
	GenPrevMap(-1),
	GenKeep(false),
	GenChanged(false),
	SeedEditing(false),
	SeedText(),
	SeedArrowX(0.0f),
	SavedMaps(),
	LoadedSaved(),
	MapKinds(),
	KindFilter(MAPKIND_ANY),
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
	Load_Setup();

	// The game picked here last time is put in force before the maps are listed, since each
	// game lists its own. Refresh missing mode maps and previews when switching expansions.
	if (Shell_Set_Expansion(GameFirestorm)) {
		ModeMaps::Build_Missing();
		MapPreviewClass::Render_Missing_Previews();
	}
	GameFirestorm = Addon_Enabled(ADDON_FIRESTORM);

	memset(Waypoints, 0, sizeof(Waypoints));
	MapCounts.assign(Session.Scenarios.Count(), -1);
	MapKinds.assign(Session.Scenarios.Count(), -1);
	Read_Firestorm_Maps();
	Refresh_Saved();

	Clear_Vector(&Session.Players);
	Clear_Vector(&Session.Computers);

	std::string const & remembered = LastSkirmishMap;
	int first = -1;
	for (int index = 0; index < Session.Scenarios.Count(); index++) {
		if (!GameModes::Offers_Map(Session.Options.GameMode, Session.Scenarios[index])) continue;
		if (first < 0) first = index;
		if (!remembered.empty() && stricmp(Session.Scenarios[index]->Get_Filename(), remembered.c_str()) == 0) {
			first = index;
		}
	}
	Build_Visible();
	if (first >= 0 && Session.Scenarios.Count() > 0) {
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
		&& Map_Has_Ion_Storms(Session.Scenarios[MapIndex]->Get_Filename(), Session.Scenarios[MapIndex]->Get_Digest());
	enabled = weather && Session.Options.Ruleset == RULESET_DEFINITIVE;
	if (!enabled) {
		return(weather && map);
	}
	return(Session.Options.IonStorms < 0 ? map : Session.Options.IonStorms > 0);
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
			GenShownKey.clear();
			LoadedSaved.clear();
		}
	}

	Build_Visible();
	bool const offered = MapIndex >= 0 && MapIndex < Session.Scenarios.Count() && GameModes::Offers_Map(Session.Options.GameMode, Session.Scenarios[MapIndex]);
	if ((mode.MapMaxPlayers > 0 && MapIndex >= 0 && Map_Count(MapIndex) > mode.MapMaxPlayers) || (MapIndex >= 0 && !offered)) {
		for (int index : Visible) {
			if (index >= 0) {
				Select_Map(index);
				break;
			}
		}
	} else if (MapIndex >= 0 && MapIndex < Session.Scenarios.Count() && stricmp(Session.Scenarios[MapIndex]->Get_Filename(), RANDOM_MAP_FILE_NAME) != 0) {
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
**	closed, so it always has a place.
*/
void SkirmishScreenClass::Enforce_Slot_Limit(void)
{
	// A row the table no longer lists is closed first.
	for (int slot = Table_Rows(); slot < SLOT_COUNT; slot++) {
		Slots[slot].Status = SLOT_CLOSED;
	}

	int limit = Map_Max();
	for (int slot = SLOT_COUNT - 1; slot > 0 && Open_Slots() > limit; slot--) {
		if (Slots[slot].Status != SLOT_CLOSED && Slots[slot].Status != SLOT_HUMAN) {
			Slots[slot].Status = SLOT_CLOSED;
		}
	}
}


bool SkirmishScreenClass::Matches_Filter(int index) const
{
	// Saved generated maps sit in the list as negative entries: -2 is the first of them.
	int kind = index <= -2 ? MAPKIND_GENERATED : (index < (int)MapKinds.size() ? MapKinds[index] : -1);
	if (KindFilter != MAPKIND_ANY && kind != KindFilter) {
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


void SkirmishScreenClass::Build_Visible(void)
{
	Visible.clear();

	// The generator adds its map to the list after the screen opened; keep step with it.
	if ((int)MapKinds.size() < Session.Scenarios.Count()) {
		MapKinds.resize(Session.Scenarios.Count(), -1);
	}
	for (int index = 0; index < Session.Scenarios.Count(); index++) {
		if (MapKinds[index] < 0) Map_Kind(index);
		if (Matches_Filter(index) && stricmp(Session.Scenarios[index]->Get_Filename(), RANDOM_MAP_FILE_NAME) != 0) {
			Visible.push_back(index);
		}
	}
	for (int saved = 0; saved < (int)SavedMaps.size(); saved++) {
		if (Matches_Filter(-2 - saved)) {
			Visible.push_back(-2 - saved);
		}
	}
	Scroll = std::clamp(Scroll, 0, std::max(0, (int)Visible.size() - ListRows));
}


void SkirmishScreenClass::Scroll_To_Selection(void)
{
	auto found = std::find(Visible.begin(), Visible.end(), MapIndex);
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
	Session.Options.ScenarioIndex = index;
	LastSkirmishMap = filename;
	Status.clear();
	StatusError = false;

	PreviewPixels.clear();
	PreviewWidth = PreviewHeight = 0;
	memset(Waypoints, 0, sizeof(Waypoints));

	MapPreviewClass preview;
	if (stricmp(filename, RANDOM_MAP_FILE_NAME) == 0) {
		preview.Read_PCX_Preview("RandMap.img");
	} else if (!ModeMaps::Read_Preview(preview, filename, Session.Options.GameMode)) {
		preview.Read_INI_Preview(Session.ScenarioFileName);
	}

	XSurface * surface = preview.Get_Preview_Surface();
	if (surface != nullptr && surface->Bytes_Per_Pixel() == 2 && surface->Get_Width() > 0 && surface->Get_Height() > 0) {
		PreviewWidth = surface->Get_Width();
		PreviewHeight = surface->Get_Height();
		PreviewPixels.assign((size_t)PreviewWidth * PreviewHeight, 0xFF000000u);
		bool is565 = Shell_Surface_Is_565();
		uint8_t const * base = (uint8_t const *)surface->Lock();
		if (base != nullptr) {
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

	// The seats are fitted to the map, except to a map the generator builds while it is open: its
	// previews pass through player counts on the way to the one wanted, and the seats are fitted
	// when the generator closes (Leave_Generator) or refused at PLAY (Start_Game).
	if (!GenMode) {
		Fit_Starts_To_Map();
		// A smaller map may seat fewer than are open now.
		Enforce_Slot_Limit();
	}
}


// Start positions the selected map does not have go back to any.
void SkirmishScreenClass::Fit_Starts_To_Map(void)
{
	int count = Map_Count(MapIndex);
	if (count <= 0) count = 8;
	for (SlotType & slot : Slots) {
		if (slot.Start >= count) {
			slot.Start = -1;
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
			if (entry.Status != SLOT_CLOSED) {
				// A reopened seat drops any color or start another seat took meanwhile.
				if (entry.Color >= 0 && Color_Taken(entry.Color, slot)) entry.Color = -1;
				if (entry.Start >= 0 && Start_Taken(entry.Start, slot)) entry.Start = -1;
			}
			break;
		}

		case SK_SLOT_SIDE: {
			// The local seat can also watch: Observer follows the sides in its list. The side
			// it last had is kept, so it returns there on leaving Observer.
			int const extra = Table_Seats();
			SkirmishStartRules::SideCycleInput in;
			in.IsHuman = entry.Status == SLOT_HUMAN;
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
	Discord_Presence("Setting up a skirmish", GameModes::Active().Name);

	// Player counts are read from the map files a few at a time, so the screen opens at once.
	bool changed = false;
	for (int step = 0; step < 2 && CountCursor < (int)MapCounts.size(); step++, CountCursor++) {
		if (MapCounts[CountCursor] < 0) {
			Map_Count(CountCursor);
			changed = true;
		}
	}
	if (changed && (Filter != 0 || CountCursor >= (int)MapCounts.size() || (CountCursor % 16) == 0)) {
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
	char buffer[64];
	snprintf(buffer, sizeof(buffer), Observing ? "%d / %d + OBS" : "%d / %d", Open_Slots(), Map_Max());
	std::vector<ShellTileType> tiles = {
		{"PLAYERS", buffer, SHELL_WHITE, SHELL_BLACK},
		{"STATUS", StatusError ? "CHECK SETUP" : "READY", StatusError ? SHELL_RED : SHELL_GREEN, SHELL_BLACK},
	};
	std::string code = std::string("SKR 01 ") + DOT + " SETUP " + DOT + " COMMANDER " + Shell_Upper(Name.c_str());
	Header(canvas, "SKIRMISH", code.c_str(), tiles);

	float top = SHELL_BODY_Y;

	// The three panels share one height, taken from what the rules panel needs: the table of
	// players starts below it, and the whole stack ends above the buttons at the foot.
	float height = 880.0f;
	Render_Maps(canvas, SHELL_MARGIN, top, 820.0f, height);
	Render_Preview(canvas, SHELL_MARGIN + 844.0f, top, 1180.0f, height);
	Render_Rules(canvas, SHELL_MARGIN + 2048.0f, top, SHELL_CONTENT_W - 2048.0f, height);
	Render_Players(canvas, SHELL_MARGIN, top + height + 28.0f, SHELL_CONTENT_W);

	Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, "MAIN MENU", SK_BACK, 0, false);
	Button(canvas, SHELL_MARGIN + SHELL_CONTENT_W - 560.0f, SHELL_FOOT_Y, 560.0f, SHELL_FOOT_H, "PLAY", SK_PLAY, 0, true, MapIndex >= 0);
	// While the generator is open its messages show in its own status slot only.
	if (!Status.empty() && !GenMode) {
		canvas.Text(SHELL_MARGIN + SHELL_CONTENT_W - 600.0f, SHELL_FOOT_Y + 38.0f, Status.c_str(), SHELL_FONT_MONO, 26.0f, StatusError ? SHELL_RED : SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);
	}

	// The random map generator opens as a window of its own over the setup: the map it makes
	// on the left, its settings on the right.
	if (GenMode) {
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
			Render_Name_Prompt(canvas);
		}
	}

	if (Deleting) {
		Render_Delete_Prompt(canvas);
	}
}


void SkirmishScreenClass::Render_Maps(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);

	// Where the maps come from, on the left; how many players they seat, on the right.
	float kx = x + 16.0f;
	for (int kind = 0; kind < MAPKIND_COUNT; kind++) {
		float kw = std::max(56.0f, canvas.Measure(MapKindTag[kind], SHELL_FONT_MONO, 20.0f) + 24.0f);
		bool on = KindFilter == kind;
		bool hover = Is_Hover(SK_KIND, kind);
		ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
		if (on) {
			mark = Shell_Focus(canvas, kx, y + 12.0f, kw, 48.0f);
		} else {
			canvas.Fill(kx, y + 12.0f, kw, 48.0f, SHELL_BLACK);
		}
		if (!on) mark.Border = hover ? (Holo_Drawing(canvas) ? SHELL_SOFT : SHELL_WHITE) : SHELL_RULE;
		Shell_Focus_Frame(canvas, kx, y + 12.0f, kw, 48.0f, 2.0f, mark);
		canvas.Text(kx + kw / 2.0f, y + 24.0f, MapKindTag[kind], SHELL_FONT_MONO, 20.0f, on ? mark.Ink : SHELL_WHITE, SHELL_ALIGN_CENTER);
		Hit(kx, y + 12.0f, kw, 48.0f, SK_KIND, kind, SHELL_HIT_BUTTON);
		kx += kw + 6.0f;
	}

	bool const ss_active = Is_Sole_Survivor_Active();
	char const * const std_filters[] = {"ALL", "2", "4", "6", "8"};
	char const * const ss_filters[] = {"ALL", "SOLE", "STD"};
	char const * const * filters = ss_active ? ss_filters : std_filters;
	int const filter_count = ss_active ? 3 : 5;
	float fx = x + w - 24.0f;
	for (int index = filter_count - 1; index >= 0; index--) {
		float fw = std::max(52.0f, canvas.Measure(filters[index], SHELL_FONT_MONO, 22.0f) + 24.0f);
		fx -= fw;
		bool on = Filter == index;
		bool hover = Is_Hover(SK_FILTER, index);
		ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
		if (on) {
			mark = Shell_Focus(canvas, fx, y + 12.0f, fw, 48.0f);
		} else {
			canvas.Fill(fx, y + 12.0f, fw, 48.0f, SHELL_BLACK);
		}
		if (!on) mark.Border = hover ? (Holo_Drawing(canvas) ? SHELL_SOFT : SHELL_WHITE) : SHELL_RULE;
		Shell_Focus_Frame(canvas, fx, y + 12.0f, fw, 48.0f, 2.0f, mark);
		canvas.Text(fx + fw / 2.0f, y + 22.0f, filters[index], SHELL_FONT_MONO, 22.0f, on ? mark.Ink : SHELL_WHITE, SHELL_ALIGN_CENTER);
		Hit(fx, y + 12.0f, fw, 48.0f, SK_FILTER, index, SHELL_HIT_BUTTON);
		fx -= 6.0f;
	}
	canvas.Fill(x, y + 72.0f, w, 2.0f, SHELL_RULE);

	float listy = y + 82.0f;

	// The generator sits pinned above the list, whatever the filter.
	{
		float rowx = x + 8.0f;
		float roww = w - 40.0f;
		bool selected = GenMode || (MapIndex >= 0 && MapIndex == Random_Index());
		bool hover = Is_Hover(SK_RANDOM, 0);
		ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
		if (selected) {
			mark = Shell_Focus(canvas, rowx, listy, roww, MAP_ROW_H - 4.0f);
		} else if (hover) {
			canvas.Fill(rowx, listy, roww, MAP_ROW_H - 4.0f, SHELL_PANEL2);
		}
		canvas.Fill(rowx + 20.0f, listy + 18.0f, 24.0f, 24.0f, SHELL_GREEN);
		canvas.Text(rowx + 64.0f, listy + 13.0f, "Random map", SHELL_FONT_BODY_BOLD, 28.0f, selected ? mark.Ink : SHELL_WHITE);
		canvas.Text(rowx + roww - 20.0f, listy + 16.0f, "GENERATE", SHELL_FONT_MONO, 22.0f, selected ? (mark.BarW > 0.0f ? mark.Accent : mark.InkSoft) : SHELL_GREEN, SHELL_ALIGN_RIGHT, 0.12f);
		Hit(rowx, listy, roww, MAP_ROW_H - 4.0f, SK_RANDOM, 0, SHELL_HIT_BUTTON);
		listy += MAP_ROW_H + 4.0f;
		canvas.Fill(x + 24.0f, listy - 4.0f, w - 48.0f, 2.0f, SHELL_RULE);
		listy += 6.0f;
	}
	float listh = y + h - 8.0f - listy;
	ListRows = std::max(1, (int)(listh / MAP_ROW_H));
	Scroll = std::clamp(Scroll, 0, std::max(0, (int)Visible.size() - ListRows));
	Hit(x, listy, w, listh, SK_MAP_LIST, 0);

	float rowx = x + 8.0f;
	float roww = w - 40.0f;
	for (int row = 0; row < ListRows && Scroll + row < (int)Visible.size(); row++) {
		int index = Visible[Scroll + row];
		float ry = listy + row * MAP_ROW_H;
		if (index <= -2) {
			// A saved generated map: picking it builds it again.
			SavedMapType const & saved = SavedMaps[-2 - index];
			bool chosen = !GenMode && !GenStale && MapIndex >= 0 && MapIndex == Random_Index() && LoadedSaved == saved.File;
			bool over = Is_Hover(SK_SAVED, -2 - index);
			ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
			if (chosen) {
				mark = Shell_Focus(canvas, rowx, ry, roww, MAP_ROW_H - 4.0f);
			} else if (over) {
				canvas.Fill(rowx, ry, roww, MAP_ROW_H - 4.0f, SHELL_PANEL2);
			}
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
			unsigned crossink = crossover ? SHELL_RED : (chosen ? mark.InkSoft : SHELL_MUTED);
			float line1[] = {cx - 10.0f, cy - 10.0f, cx + 10.0f, cy + 10.0f};
			float line2[] = {cx - 10.0f, cy + 10.0f, cx + 10.0f, cy - 10.0f};
			canvas.Polyline(line1, 2, crossover ? 5.0f : 3.0f, crossink);
			canvas.Polyline(line2, 2, crossover ? 5.0f : 3.0f, crossink);
			Hit(cx - 26.0f, ry, 52.0f, MAP_ROW_H - 4.0f, SK_SAVED_DELETE, -2 - index, SHELL_HIT_BUTTON);
			continue;
		}
		bool selected = index == MapIndex && !GenMode;
		bool hover = Is_Hover(SK_MAP, index);
		ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
		if (selected) {
			mark = Shell_Focus(canvas, rowx, ry, roww, MAP_ROW_H - 4.0f);
		} else if (hover) {
			canvas.Fill(rowx, ry, roww, MAP_ROW_H - 4.0f, SHELL_PANEL2);
		}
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
		canvas.Text(rowx + roww - 20.0f, ry + 16.0f, players, SHELL_FONT_MONO, 24.0f, seatink, SHELL_ALIGN_RIGHT);
		Render_Kind_Tag(canvas, rowx + roww - 36.0f - badge_w, ry + 14.0f, Map_Kind(index), selected ? &mark : nullptr);
		Fit_Line(canvas, rowx + 20.0f, ry + 13.0f, roww - 220.0f - badge_w, Session.Scenarios[index]->Description(), SHELL_FONT_BODY, 28.0f, ink);
		Hit(rowx, ry, roww, MAP_ROW_H - 4.0f, SK_MAP, index, SHELL_HIT_BUTTON);
	}

	if (Visible.empty()) {
		canvas.Text(x + w / 2.0f, listy + 60.0f, CountCursor < (int)MapCounts.size() ? "INDEXING MAPS" ELLIPSIS : "NO MAPS FOR THIS SIZE", SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
	}

	// The scroll bar doubles as a track to jump through a long list.
	float barx = x + w - 24.0f;
	canvas.Fill(barx, listy, 8.0f, listh, SHELL_RULE);
	if ((int)Visible.size() > ListRows) {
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

	// Corner ticks frame the image like a viewfinder.
	float tick = 36.0f;
	float frame[][4] = {
		{areax, areay, areax + tick, areay}, {areax, areay, areax, areay + tick},
		{areax + areaw, areay, areax + areaw - tick, areay}, {areax + areaw, areay, areax + areaw, areay + tick},
		{areax, areay + areah, areax + tick, areay + areah}, {areax, areay + areah, areax, areay + areah - tick},
		{areax + areaw, areay + areah, areax + areaw - tick, areay + areah}, {areax + areaw, areay + areah, areax + areaw, areay + areah - tick},
	};
	for (auto const & line : frame) {
		canvas.Line(line[0], line[1], line[2], line[3], 3.0f, SHELL_WHITE);
	}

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
		canvas.Arc(cx, cy - 60.0f, 120.0f, 120.0f, std::fmod(t * 240.0f, 360.0f), 90.0f, 8.0f, SHELL_GREEN);
		canvas.Text(cx, cy + 100.0f, Gen_Progress_Text(), SHELL_FONT_DISPLAY, 32.0f, SHELL_WHITE, SHELL_ALIGN_CENTER, 0.12f);
		float barw = imagew * 0.6f;
		float fraction = std::clamp(RMGProgressPercent / 100.0f, 0.0f, 1.0f);
		canvas.Fill(cx - barw / 2.0f, cy + 170.0f, barw, 8.0f, SHELL_RULE);
		canvas.Fill(cx - barw / 2.0f, cy + 170.0f, barw * fraction, 8.0f, SHELL_GREEN);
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
		canvas.Frame(dx, dy, dw, dh, 2.0f, SHELL_RULE2);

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
			canvas.Fill(px - 18.0f, py - 18.0f, 36.0f, 36.0f, fill, owner >= 0 ? 255 : 200);
			canvas.Frame(px - 18.0f, py - 18.0f, 36.0f, 36.0f, 3.0f, SHELL_WHITE);
			char label[8];
			if (owner >= 0) {
				snprintf(label, sizeof(label), "P%d", owner + 1);
			} else {
				snprintf(label, sizeof(label), "%d", index + 1);
			}
			canvas.Fill(px + 24.0f, py - 18.0f, canvas.Measure(label, SHELL_FONT_MONO, 22.0f) + 16.0f, 36.0f, SHELL_BLACK, 200);
			canvas.Text(px + 32.0f, py - 13.0f, label, SHELL_FONT_MONO, 22.0f, SHELL_WHITE);
		}
	} else {
		canvas.Text(imagex + imagew / 2.0f, imagey + imageh / 2.0f - 20.0f, MapIndex >= 0 ? "NO PREVIEW" : "SELECT A MAP", SHELL_FONT_DISPLAY, 32.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.12f);
	}
	if (!Generating && GenMode && randomshown && GenStale) {
		char const * note = GenFailed ? "NOT BUILT " DOT " TRY ANOTHER SEED" : "SETTINGS CHANGED " DOT " GENERATE TO UPDATE";
		float nw = canvas.Measure(note, SHELL_FONT_MONO, 20.0f, 0.12f) + 32.0f;
		canvas.Fill(imagex + (imagew - nw) / 2.0f, imagey, nw, 44.0f, SHELL_AMBER);
		canvas.Text(imagex + imagew / 2.0f, imagey + 10.0f, note, SHELL_FONT_MONO, 20.0f, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.12f);
	}

	float infoy = y + h - infoh;
	canvas.Fill(x, infoy, w, 2.0f, SHELL_RULE);
	if (GenMode && !randomshown) {
		canvas.Text(x + 32.0f, infoy + 38.0f, "RANDOM MAP", SHELL_FONT_DISPLAY, 30.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.06f);
	} else if (MapIndex >= 0) {
		Marquee(canvas, x + 32.0f, infoy + 38.0f, w - 400.0f, Session.Scenarios[MapIndex]->Description(), SHELL_FONT_DISPLAY, 30.0f, SHELL_WHITE, 0.06f);
		char detail[96];
		int count = MapCounts[MapIndex];
		// A generated map is told by its seed; its working file's name means nothing to the player.
		char source[32] = "GENERATED";
		if (randomshown && GenShownSeed >= 0) {
			snprintf(source, sizeof(source), "SEED %d", GenShownSeed);
		}
		char const * from = randomshown ? source : Session.ScenarioFileName;
		if (Is_Sole_Survivor_Active()) {
			snprintf(detail, sizeof(detail), "16P FREE  " DOT "  %s", from);
		} else {
			snprintf(detail, sizeof(detail), "%dP  " DOT "  %s", count > 0 ? count : 8, from);
		}
		if (Holo_Drawing(canvas)) {
			Fit_Line(canvas, x + w - 32.0f, infoy + 44.0f, 340.0f, detail, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.1f);
		} else {
			std::string fitted = Fit(canvas, detail, SHELL_FONT_MONO, 22.0f, 340.0f);
			canvas.Text(x + w - 32.0f, infoy + 44.0f, fitted.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.1f);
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
	int const rulerows = (SKR_COUNT + 1 + 2) / 3;	// The rules and Ion storms.
	float const fixed = 14.0f + 26.0f + 16.0f;
	int const hordepicks = GameModes::At(Session.Options.GameMode).Horde ? 3 : 0;
	bool const zone_offered = ZoneMode::Offered(Session.Options.GameMode);
	int const zonepicks = zone_offered ? 1 : 0;
	float const wanted = (3 + hordepicks + zonepicks) * 64.0f + SKS_COUNT * 58.0f + rulerows * 58.0f;
	float const fit = std::clamp((h - 70.0f - fixed) / wanted, 0.7f, 1.0f);
	float const pickpitch = 64.0f * fit;
	float const sliderpitch = 58.0f * fit;
	float const rulepitch = 58.0f * fit;
	row += 2.0f;

	// What kind of match this is, and the game it is played as, lead the rules they shape.
	GameModeType const & mode = GameModes::At(Session.Options.GameMode);
	float const pickw = 240.0f;
	canvas.Text(x + 32.0f, row + 14.0f, "Mode", SHELL_FONT_BODY, 30.0f, SHELL_WHITE);
	Cycler(canvas, x + 32.0f + pickw, row, w - 64.0f - pickw, 56.0f, mode.Name, SK_MODE, 0, GameModes::Count() > 1);
	Tip(x + 32.0f, row, w - 64.0f, 56.0f, mode.Summary);
	row += pickpitch;
	canvas.Text(x + 32.0f, row + 14.0f, "Game", SHELL_FONT_BODY, 30.0f, SHELL_WHITE);
	Cycler(canvas, x + 32.0f + pickw, row, w - 64.0f - pickw, 56.0f, GameFirestorm ? "Firestorm" : "Tiberian Sun", SK_GAME, 0, Addon_Installed(ADDON_FIRESTORM));
	row += pickpitch;
	bool const timed = GameModes::Takes_Time_Limit(Session.Options.GameMode);
	std::string const limit = timed ? TimeLimit::Label(GameModes::Time_Limit(Session.Options.GameMode, Session.Options.TimeLimit)) : std::string("Mode's own");
	canvas.Text(x + 32.0f, row + 14.0f, "Time limit", SHELL_FONT_BODY, 30.0f, SHELL_WHITE);
	Cycler(canvas, x + 32.0f + pickw, row, w - 64.0f - pickw, 56.0f, limit.c_str(), SK_TIMELIMIT, 0, timed);
	row += pickpitch;
	if (hordepicks > 0) {
		char const * const hordelabels[3] = {"Horde", "Levels", "Teams"};
		for (int field = Horde::SETUP_DIFFICULTY; field <= Horde::SETUP_TEAMS; field++) {
			canvas.Text(x + 32.0f, row + 14.0f, hordelabels[field], SHELL_FONT_BODY, 30.0f, SHELL_WHITE);
			Cycler(canvas, x + 32.0f + pickw, row, w - 64.0f - pickw, 56.0f, Horde::Setup_Text(Session.Options.GameMode, Session.Options.HordeSetup, field), SK_HORDE, field);
			row += pickpitch;
		}
	}

	if (zonepicks > 0) {
		canvas.Text(x + 32.0f, row + 14.0f, "Shrinking zone", SHELL_FONT_BODY, 30.0f, zone_offered ? SHELL_WHITE : SHELL_MUTED);
		Cycler(canvas, x + 32.0f + pickw, row, w - 64.0f - pickw, 56.0f, zone_offered ? (Session.Options.ShrinkingZone ? "On" : "Off") : "Last Standing only", SK_ZONE, 0, zone_offered);
		row += pickpitch;
	}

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

	float labelw = 340.0f;
	float valuew = 220.0f;
	for (int index = 0; index < SKS_COUNT; index++) {
		canvas.Text(x + 32.0f, row + 8.0f, sliders[index].Label, SHELL_FONT_BODY, 30.0f, SHELL_WHITE);
		Slider(canvas, x + 32.0f + labelw, row + 26.0f, w - 64.0f - labelw - valuew, sliders[index].Fraction, SK_SLIDER, index);
		canvas.Text(x + w - 32.0f, row + 10.0f, sliders[index].Value.c_str(), SHELL_FONT_MONO, 26.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
		row += sliderpitch;
	}

	row += 6.0f;
	canvas.Fill(x + 32.0f, row, w - 64.0f, 2.0f, SHELL_RULE);
	row += 20.0f;

	// A rule the mode fixes shows the mode's value and cannot be changed.
	// Three equal columns, filled row by row in the order the rules are listed.
	float colw = (w - 64.0f) / 3.0f;
	for (int index = 0; index < SKR_COUNT; index++) {
		float cx = x + 32.0f + (index % 3) * colw;
		float cy = row + (index / 3) * rulepitch;
		bool forced = false;
		bool on = Rule_Value(index, &forced);
		Checkbox(canvas, cx, cy, colw - 16.0f, RuleName[index], on, SK_RULE, index, !forced);
		if (forced) {
			Tip(cx, cy, colw - 16.0f, rulepitch, "Set by the mode");
		}
	}

	// Ion storms takes the next place after the rules (with thirteen rules, below Active weather).
	{
		bool enabled = false;
		bool const on = Ion_Storms_Value(enabled);
		Checkbox(canvas, x + 32.0f + (SKR_COUNT % 3) * colw, row + (SKR_COUNT / 3) * rulepitch, colw - 16.0f, "Ion storms", on, SK_IONSTORMS, 0, enabled);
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
	canvas.Fill(x, y + headh, w, 2.0f, SHELL_RULE);

	int count = Map_Count(MapIndex);
	if (count <= 0) count = 8;

	for (int slot = 0; slot < rows; slot++) {
		SlotType const & entry = Slots[slot];
		float ry = y + headh + slot * rowh;
		float cy = ry + 8.0f;
		float ch = rowh - 16.0f;
		bool open = entry.Status != SLOT_CLOSED;
		if (slot > 0) {
			canvas.Fill(x + 24.0f, ry, w - 48.0f, 2.0f, 0x15181C);
		}

		char number[8];
		snprintf(number, sizeof(number), "%02d", slot + 1);
		canvas.Text(x + 32.0f, ry + 22.0f, number, SHELL_FONT_MONO, 24.0f, open ? SHELL_SOFT : SHELL_RULE2);

		// The player column holds the name for the local seat and the opponent level otherwise.
		float px = x + columns[1].X + 16.0f;
		float pw = columns[1].W - 32.0f;
		if (entry.Status == SLOT_HUMAN) {
			bool hover = Is_Hover(SK_SLOT_NAME, slot);
			canvas.Fill(px, cy, pw, ch, Editing ? SHELL_PANEL2 : (hover ? SHELL_PANEL2 : SHELL_PANEL));
			canvas.Frame(px, cy, pw, ch, 2.0f, Editing ? SHELL_GREEN : (hover ? SHELL_SOFT : SHELL_RULE));
			float tw = canvas.Text(px + 24.0f, cy + ch / 2.0f - 18.0f, Name.c_str(), SHELL_FONT_BODY_BOLD, 28.0f, SHELL_WHITE);
			if (Editing && (GetTickCount() / 500) % 2 == 0) {
				canvas.Fill(px + 28.0f + tw, cy + 12.0f, 3.0f, ch - 24.0f, SHELL_GREEN);
			}
			canvas.Text(px + pw - 24.0f, cy + ch / 2.0f - 14.0f, Editing ? "ENTER TO SET" : "YOU", SHELL_FONT_MONO, 20.0f, Editing ? SHELL_GREEN : SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
			Hit(px, cy, pw, ch, SK_SLOT_NAME, slot, SHELL_HIT_BUTTON);
		} else {
			char const * level = "Closed";
			if (entry.Status == DIFF_EASY) level = "Easy AI";
			if (entry.Status == DIFF_NORMAL) level = "Medium AI";
			if (entry.Status == DIFF_HARD) level = "Hard AI";
			bool full = entry.Status == SLOT_CLOSED && Open_Slots() >= Map_Max();
			if (full) level = "Unavailable";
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
			Cycler(canvas, sx, cy, sw, ch, "Observer", SK_SLOT_SIDE, slot, true, SHELL_SOFT);
			float const said = canvas.Text(x + columns[3].X + 16.0f, cy + ch / 2.0f - 12.0f, "WATCHING", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
			Tip(sx, cy, x + columns[3].X + 16.0f + said - sx, ch, "Watching takes no seat on the map");
			continue;
		}
		// Under a mode that fixes the side only the local seat's cycler works, to watch instead.
		int const side = forced >= 0 ? forced : entry.Side;
		Cycler(canvas, sx, cy, sw, ch, Side_Name(side), SK_SLOT_SIDE, slot, forced < 0 || entry.Status == SLOT_HUMAN, side >= 0 ? Side_Color(side) : 0xFFFFFFFF);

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
		Dropdown(canvas, x + columns[5].X + 16.0f, cy, columns[5].W - 48.0f, ch, colorname, SK_SLOT_COLOR, slot,
			!(entry.Status == SLOT_HUMAN && Observing),
			entry.Color >= 0 ? Shell_Colorref_To_RGB(PlayerColorTable[entry.Color]) : 0xFFFFFFFF);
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
	canvas.Fill(x, y + headh, w, 2.0f, SHELL_RULE);
	canvas.Fill(x + cw + gap / 2.0f - 1.0f, y + 12.0f, 2.0f, h - 24.0f, SHELL_RULE);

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
			canvas.Fill(hx + 16.0f, ry, cw - 32.0f, 2.0f, 0x15181C);
		}

		char number[8];
		snprintf(number, sizeof(number), "%02d", slot + 1);
		canvas.Text(hx + 24.0f, ry + rowh / 2.0f - 14.0f, number, SHELL_FONT_MONO, 22.0f, open ? SHELL_SOFT : SHELL_RULE2);

		float const px = hx + columns[1].X + 8.0f;
		float const pw = columns[1].W - 16.0f;
		if (entry.Status == SLOT_HUMAN) {
			bool hover = Is_Hover(SK_SLOT_NAME, slot);
			canvas.Fill(px, cy, pw, ch, Editing || hover ? SHELL_PANEL2 : SHELL_PANEL);
			canvas.Frame(px, cy, pw, ch, 2.0f, Editing ? SHELL_GREEN : (hover ? SHELL_SOFT : SHELL_RULE));
			// While typed in, the caret follows the fitted text; otherwise the name fits (on the holotable: never cut).
			float tw = 0.0f;
			if (Editing) {
				tw = Fit_Field(canvas, px + 16.0f, cy + ch / 2.0f - 15.0f, pw - 110.0f, Name.c_str(), SHELL_FONT_BODY_BOLD, 24.0f, SHELL_WHITE);
			} else {
				Fit_Line(canvas, px + 16.0f, cy + ch / 2.0f - 15.0f, pw - 110.0f, Name.c_str(), SHELL_FONT_BODY_BOLD, 24.0f, SHELL_WHITE);
			}
			if (Editing && (GetTickCount() / 500) % 2 == 0) {
				canvas.Fill(px + 20.0f + tw, cy + 8.0f, 3.0f, ch - 16.0f, SHELL_GREEN);
			}
			canvas.Text(px + pw - 16.0f, cy + ch / 2.0f - 11.0f, Editing ? "ENTER" : "YOU", SHELL_FONT_MONO, 18.0f, Editing ? SHELL_GREEN : SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
			Hit(px, cy, pw, ch, SK_SLOT_NAME, slot, SHELL_HIT_BUTTON);
			Tip(px, cy, pw, ch, Editing ? "Enter sets the name" : Name.c_str());
		} else {
			char const * level = "Closed";
			if (entry.Status == DIFF_EASY) level = "Easy AI";
			if (entry.Status == DIFF_NORMAL) level = "Medium AI";
			if (entry.Status == DIFF_HARD) level = "Hard AI";
			bool full = entry.Status == SLOT_CLOSED && Open_Slots() >= Map_Max();
			if (full) level = "Unavailable";
			Compact_Cycler(canvas, px, cy, pw, ch, level, SK_SLOT_TYPE, slot, !full);
			// styles-2432: a computer level's hover names its gift and lasting edges.
			bool const computer = !full && entry.Status >= DIFF_EASY && entry.Status <= DIFF_HARD;
			Tip(px, cy, pw, ch, full ? "Every seat the match holds is taken" : (computer ? AIPersonality::Level_Tip(entry.Status) : "Open or close the seat, or set the computer's level"));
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
			Compact_Cycler(canvas, sx, cy, sw, ch, "Observer", SK_SLOT_SIDE, slot, true, SHELL_SOFT);
			float const said = canvas.Text(hx + columns[4].X + 8.0f, cy + ch / 2.0f - 11.0f, "WATCHING", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
			Tip(sx, cy, hx + columns[4].X + 8.0f + said - sx, ch, "Watching takes no seat on the map");
			continue;
		}
		int const side = forced >= 0 ? forced : entry.Side;
		Compact_Cycler(canvas, sx, cy, sw, ch, Side_Name(side), SK_SLOT_SIDE, slot, forced < 0 || entry.Status == SLOT_HUMAN, side >= 0 ? Side_Color(side) : 0xFFFFFFFF);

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
			PlayerColors::Is_Valid(entry.Color) ? Shell_Colorref_To_RGB(PlayerColorTable[entry.Color]) : 0xFFFFFFFF);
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
// (mid crossfade and settled), a map row under the pointer with a seat's colour list open, a flat still, and the
// time a pass takes. Stills only at 1920x1080 and below; the time at any size.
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
	if (folder != nullptr && Holo_Page()) Holo_Shot_Still(folder, "p2_match_setup");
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
		Holo_Input_Check("skirmish", scheme, "click on another colour in the list", Shot_Click(SHELL_DROPDOWN_ITEM_HIT, 3) == -1 && !Shot_Dropdown_Open()
			&& Slots[0].Color != color);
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

		// The frame the menu crossfades from is the page as it is left, not the last still.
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
		case SK_MAP:
		case SK_MAP_LIST:
		case SK_SCROLL:
			Scroll = std::clamp(Scroll - steps * 3, 0, std::max(0, (int)Visible.size() - ListRows));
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
			Session.Options.GameMode = (std::clamp(Session.Options.GameMode, 0, count - 1) + step + count) % count;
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
	// A seed being typed is applied with Enter; a click anywhere else drops it.
	if (SeedEditing && id != SK_GEN_SEED) {
		SeedEditing = false;
	}

	switch (id) {
		case SK_BACK:
			Remember_Profile();
			return(0);

		case SK_PLAY:
			return(Start_Game() ? 1 : -1);

		case SK_FILTER:
			Filter = arg;
			Build_Visible();
			Scroll_To_Selection();
			break;

		case SK_MAP:
			GenMode = false;
			Select_Map(arg);
			break;

		case SK_RANDOM:
			Enter_Generator();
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
			RandomMapGen.SeedData.Seed = (int)((GetTickCount() * 2654435761u) >> 16) & 0xFFFF;
			Gen_Apply_Rules();
			break;

		case SK_GEN_CHECK: {
			MapSeedClass & seed = RandomMapGen.SeedData;
			if (arg == 0) seed.TiberiumWildlife = seed.TiberiumWildlife > 0 ? 0 : 30;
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

		case VK_RETURN:
			Shell_Play_Sound(SHELL_SFX_SELECT);
			return(Start_Game() ? 1 : -1);

		case VK_UP:
		case VK_DOWN: {
			// The arrows step through the ready-made maps; a saved generated map is built only
			// when it is picked, which takes a moment. The list is hidden under the generator.
			if (GenMode) {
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
	strncpy(Session.Handle, Name.empty() ? Session.Handle : Name.c_str(), sizeof(Session.Handle) - 1);
	Session.Handle[sizeof(Session.Handle) - 1] = '\0';
	Session.House = Slots[0].Side;
	Session.ColorIdx = Slots[0].Color;
	Session.PrefColor = Session.ColorIdx;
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

	INIClass ini;
	if (!Profiles.Load_Skirmish(ini) || !ini.Is_Present(setup_sec)) {
		return;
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
	bool valid = true;
	unsigned colors = 0;
	char seat0[32];
	snprintf(seat0, sizeof(seat0), "%s0", seat_pfx);
	bool const observe = ini.Get_Bool(seat0, "Observe", false);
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
		loaded[slot] = entry;
	}
	if (valid) {
		// The human seat's side and colour are the player's own and already came from them.
		loaded[0].Side = Slots[0].Side;
		loaded[0].Color = Slots[0].Color;
		for (int slot = 0; slot < SLOT_COUNT; slot++) {
			Slots[slot] = loaded[slot];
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
	Profiles.Load_Skirmish(ini);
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
		ini.Put_Int(section, "Side", Slots[slot].Side);
		ini.Put_Int(section, "Color", Slots[slot].Color);
		ini.Put_Int(section, "Start", Slots[slot].Start);
		ini.Put_Int(section, "Team", Slots[slot].Team);
		ini.Put_Int(section, "Style", Slots[slot].Style);
	}
	char seat0[32];
	snprintf(seat0, sizeof(seat0), "%s0", seat_pfx);
	ini.Put_Bool(seat0, "Observe", Observing);

	Profiles.Save_Skirmish(ini);
}



/*
**	Hands the setup over to the session, seat by seat, the same way the skirmish dialog does.
*/
bool SkirmishScreenClass::Start_Game(void)
{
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
	strcpy(who->Name, Session.Handle);
	int const forced = Forced_Side();
	who->Player.House = forced >= 0 ? forced : Session.House;
	who->Player.Color = Session.ColorIdx;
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

		char const * dname = (entry.Status == DIFF_EASY) ? "Easy Enemy" : ((entry.Status == DIFF_HARD) ? "Brutal Enemy" : "Medium Enemy");
		sprintf(bot->Name, "%s %d", dname, slot);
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
	Session.Options.BridgeDestruction = Rules[SKR_BRIDGES];
	Session.Options.MCVRedeploy = Rules[SKR_REDEPLOY];
	Session.Options.ShortGame = Rules[SKR_SHORT];
	Session.Options.HarvTruce = Rules[SKR_TRUCE];
	Session.Options.AlliesAllowed = Rules[SKR_ALLIES];
	Session.Options.CrapEngineers = Rules[SKR_ENGINEER];
	GameModes::Apply_Forced(Session.Options);

	// The simulation reads the truce from the scenario's special flags, which only a match
	// against other machines fills from the session.
	Special.IsHarvesterImmune = Session.Options.HarvTruce;
	Scen->Special.IsHarvesterImmune = Session.Options.HarvTruce;
	if (!SuppressProfileArm) {
		AIProfileControl::Arm_Skirmish_Setup(
			Observing ? AIProfile::SIDE_UNKNOWN_IDX : AIProfileControl::Side_Index_From_House_Type(who->Player.House),
			computer_commanders);
	} else {
		AIProfileControl::Disarm_Skirmish_Setup();
	}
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
	ModeMaps::Build_Missing();
	MapPreviewClass::Render_Missing_Previews();

	MapCounts.assign(Session.Scenarios.Count(), -1);
	MapKinds.assign(Session.Scenarios.Count(), -1);
	CountCursor = 0;
	Read_Firestorm_Maps();
	MapIndex = -1;
	PreviewPixels.clear();
	PreviewWidth = PreviewHeight = 0;

	// Tiberian Sun alone lists no Firestorm maps, so a list narrowed to them would be empty.
	if (KindFilter == MAPKIND_FS && !GameFirestorm) {
		KindFilter = MAPKIND_ANY;
	}
	Build_Visible();

	int pick = -1;
	for (int index : Visible) {
		if (index < 0) continue;
		if (pick < 0) pick = index;
		if (stricmp(Session.Scenarios[index]->Get_Filename(), keep.c_str()) == 0) {
			pick = index;
			break;
		}
	}
	if (pick >= 0) {
		Select_Map(pick);
		Scroll_To_Selection();
	}

	// A generated map went with the old list, and what the generator may use differs between
	// the games, so it starts over.
	GenStale = true;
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
	GenMode = true;
	GenPrevMap = MapIndex;
	GenKeep = false;
	GenChanged = false;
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
**	Closes the generator. The generated map stays picked only after a build the player asked for
**	(GENERATE, PLAY, a load), a live build of settings they changed, or a save; otherwise, even
**	with settings changed but not yet built, the map picked before comes back. Either way the
**	seats are fitted to the map now, since the generator's own builds leave them alone. The
**	generator's messages close with it.
*/
void SkirmishScreenClass::Leave_Generator(void)
{
	GenMode = false;
	SeedEditing = false;
	Status.clear();
	StatusError = false;
	if (!GenKeep && GenPrevMap >= 0 && GenPrevMap < Session.Scenarios.Count() && GenPrevMap != Random_Index()) {
		Select_Map(GenPrevMap);
		Scroll_To_Selection();
	} else if (MapIndex >= 0) {
		Fit_Starts_To_Map();
		Enforce_Slot_Limit();
	}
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
	if (Addon_Enabled(ADDON_FIRESTORM)) {
		seed.UseBlueTiberium = (double)seed.Tiberium > 0.75;
	} else {
		seed.TiberiumWildlife = 0;
		seed.VeinholeMonsters = 0;
		seed.UseIonStorms = false;
		seed.UseTransitions = false;
		seed.UseBlueTiberium = false;
	}
	seed.Fixup_Settings();
	GenStale = true;
	GenFailed = false;
	// A change alone does not keep the generated map on CLOSE; the build that follows it does.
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
		case 0: {
			int count = Addon_Enabled(ADDON_FIRESTORM) ? BIOME_COUNT : BIOME_MUTATED;
			seed.Biome = (seed.Biome + direction + count) % count;
			break;
		}
		case 1:
			seed.Time = (seed.Time + direction + TIME_OF_DAY_COUNT) % TIME_OF_DAY_COUNT;
			break;
		case 2:
			seed.Width = (seed.Width + direction + MAPSIZE_COUNT) % MAPSIZE_COUNT;
			break;
		case 3:
			seed.Height = (seed.Height + direction + MAPSIZE_COUNT) % MAPSIZE_COUNT;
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
// 'why' names what started the build for the log: live, button, play or load.
bool SkirmishScreenClass::Generate(char const * why)
{
	MapSeedClass & seed = RandomMapGen.SeedData;
	if (seed.Seed < 0) {
		seed.Seed = (int)((GetTickCount() * 2654435761u) >> 16) & 0xFFFF;
	}
	seed.Fixup_Settings();

	GenPending = false;
	DWORD began = GetTickCount();
	Generating = true;
	GeneratingScreen = this;
	RMGQuietProgress = true;
	RMGProgressPercent = 0;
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
	// A map built on request, or built live from settings the player changed, is kept on CLOSE.
	// The automatic build when the generator opens is not; neither is a build that failed.
	if (built && (why == nullptr || strcmp(why, "live") != 0 || GenChanged)) {
		GenKeep = true;
	}

	int const took = (int)std::max<DWORD>(1, GetTickCount() - began);
	GenSpeed.Record(seed.Width, seed.Height, took, RMGCacheHit);
	DebugString("RMG: Generate (%s): %s, %d ms\n", why != nullptr ? why : "?",
		RMGCacheHit ? "cache hit" : (built ? "cache miss, built" : "cache miss, failed"), took);
	if (!built) {
		GenStale = true;
		GenFailed = true;
		GenShownKey.clear();
		char failed[96];
		snprintf(failed, sizeof(failed), "ONLY %d OF %d STARTS FIT " EN_DASH " TRY ANOTHER SEED", RandomMapGen.StartsPlaced, seed.Start_Count());
		Status = failed;
		StatusError = true;
		Dirty = true;
		return(false);
	}

	IsRandomMap = true;
	seed.Save(RANDOM_MAP_FILE_NAME);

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

	GenStale = false;
	GenFailed = false;
	GenShownKey = Gen_Settings_Key();
	GenShownSeed = seed.Seed;
	Select_Map(index);
	Dirty = true;
	return(true);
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

	std::string file = Saved_File_Name();

	// Another map saved under this name keeps it: this one is numbered, so the list tells them apart.
	std::vector<std::string> others;
	for (SavedMapType const & saved : SavedMaps) {
		if (stricmp(saved.File.c_str(), file.c_str()) != 0) others.push_back(saved.Name);
	}
	std::string const unique = RMGSaveName::Unique(name, others);
	name = unique.c_str();

	GenKeep = true;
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
	GenSymmetryCustom = true;
	std::string name = seed.MapDescription;
	LoadedSaved.clear();
	if (!Generate("load")) {
		// Generate says why in the status line; the map is not marked as the saved one.
		return;
	}
	strncpy(seed.MapDescription, name.c_str(), sizeof(seed.MapDescription) - 1);
	int index = Random_Index();
	if (index >= 0) Session.Scenarios[index]->Set_Description(seed.MapDescription);
	LoadedSaved = SavedMaps[saved].File;
	Status = "LOADED " + SavedMaps[saved].Name;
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
	if (Is_Firestorm_Map(name)) {
		kind = MAPKIND_FS;
	} else if (GetFileAttributesA(name) != INVALID_FILE_ATTRIBUTES) {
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
	canvas.Frame(right - tw, y, tw, 32.0f, 2.0f, mark != nullptr && !accent ? mark->InkSoft : ink);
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
	canvas.Fill(bx + 60.0f, fy, bw - 120.0f, 84.0f, SHELL_BLACK);
	canvas.Frame(bx + 60.0f, fy, bw - 120.0f, 84.0f, 2.0f, SHELL_WHITE);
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
	float top = Panel_Head(canvas, x, y, w, "GEN", "RANDOM MAP", SHELL_GREEN);

	MapSeedClass const & seed = RandomMapGen.SeedData;
	bool firestorm = Addon_Enabled(ADDON_FIRESTORM);
	float colw = (w - 64.0f - 24.0f) / 2.0f;

	struct {
		char const * Label;
		int Text;
	} const cycles[4] = {
		{"ENVIRONMENT", BiomeText[std::clamp(seed.Biome, 0, BIOME_COUNT - 1)]},
		{"TIME OF DAY", TimeText[std::clamp(seed.Time, 0, TIME_OF_DAY_COUNT - 1)]},
		{"WIDTH", SizeText[std::clamp(seed.Width, 0, MAPSIZE_COUNT - 1)]},
		{"HEIGHT", SizeText[std::clamp(seed.Height, 0, MAPSIZE_COUNT - 1)]},
	};
	for (int index = 0; index < 4; index++) {
		float cx = x + 32.0f + (index % 2) * (colw + 24.0f);
		float cy = top + 14.0f + (index / 2) * 92.0f;
		canvas.Text(cx, cy, cycles[index].Label, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		Cycler(canvas, cx, cy + 26.0f, colw, 58.0f, Fetch_String(cycles[index].Text), SK_GEN_CYCLE, index);
	}

	float sy = top + 14.0f + 2 * 92.0f;
	float seedw = std::floor((colw - 16.0f) * 0.56f);
	float rerollw = colw - 16.0f - seedw;
	canvas.Text(x + 32.0f, sy, "SEED", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	char seedtext[16];
	snprintf(seedtext, sizeof(seedtext), "%d", seed.Seed);
	SeedArrowX = x + 32.0f + seedw - SHELL_CYCLER_ARROW;
	if (SeedEditing) {
		// The seed being typed, in a field like the map name's; Enter puts it in force.
		canvas.Fill(x + 32.0f, sy + 26.0f, seedw, 58.0f, SHELL_BLACK);
		canvas.Frame(x + 32.0f, sy + 26.0f, seedw, 58.0f, 2.0f, SHELL_WHITE);
		float tw = canvas.Text(x + 32.0f + SHELL_CYCLER_ARROW, sy + 26.0f + 11.0f, SeedText.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_WHITE);
		canvas.Fill(x + 32.0f + SHELL_CYCLER_ARROW + tw + 4.0f, sy + 26.0f + 10.0f, 3.0f, 38.0f, SHELL_WHITE);
		Hit(x + 32.0f, sy + 26.0f, seedw, 58.0f, SK_GEN_SEED, 0);
	} else {
		Cycler(canvas, x + 32.0f, sy + 26.0f, seedw, 58.0f, seedtext, SK_GEN_SEED, 0);
		Tip(x + 32.0f + SHELL_CYCLER_ARROW, sy + 26.0f, seedw - 2.0f * SHELL_CYCLER_ARROW, 58.0f, "Click the number to type a seed, 0 to 65535; Enter puts it in force");
	}
	Button(canvas, x + 32.0f + seedw + 16.0f, sy + 26.0f, rerollw, 58.0f, "REROLL", SK_GEN_REROLL, 0, false);

	float symx = x + 32.0f + colw + 24.0f;
	// An odd count of starts leaves one without a mirrored twin; the label says so.
	int const lone = RMGSymmetry::Unmirrored_Starts(RMGSymmetry::Clamp_Mode(seed.Symmetry), seed.Start_Count());
	char symlabel[64];
	if (lone > 0) {
		snprintf(symlabel, sizeof(symlabel), "SYMMETRY " DOT " %dP LEAVES ONE START UNMIRRORED", seed.NumPlayers);
	} else {
		strcpy(symlabel, "SYMMETRY");
	}
	canvas.Text(symx, sy, symlabel, SHELL_FONT_MONO, 20.0f, lone > 0 ? SHELL_AMBER : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	Cycler(canvas, symx, sy + 26.0f, colw, 58.0f, SymmetryName[std::clamp(seed.Symmetry, 0, SYMMETRY_COUNT - 1)], SK_GEN_CYCLE, 4);

	float ry = sy + 26.0f + 58.0f + 26.0f;
	int shown = 0;
	for (int index = 0; index < (int)(sizeof(GenSliders) / sizeof(GenSliders[0])); index++) {
		GenSliderType const & entry = GenSliders[index];
		if (entry.Firestorm && !firestorm) continue;
		int value = seed.*entry.Field;
		int const smax = Gen_Slider_Max(index);
		if (value > smax) value = smax;
		float sx = x + 32.0f + (shown % 2) * (colw + 24.0f);
		float rowy = ry + (shown / 2) * 56.0f;
		bool enabled = Gen_Slider_Enabled(index);
		canvas.Text(sx, rowy + 8.0f, entry.Label, SHELL_FONT_BODY, 26.0f, enabled ? SHELL_WHITE : SHELL_RULE2);
		float fraction = (value - entry.Min) / (float)std::max(1, smax - entry.Min);
		Slider(canvas, sx + 220.0f, rowy + 26.0f, colw - 220.0f - 84.0f, fraction, SK_GEN_SLIDER, index, enabled);
		char text[16];
		snprintf(text, sizeof(text), enabled ? "%d" : "OFF", value);
		canvas.Text(sx + colw, rowy + 10.0f, text, SHELL_FONT_MONO, 24.0f, enabled ? SHELL_WHITE : SHELL_RULE2, SHELL_ALIGN_RIGHT);
		shown++;
	}
	ry += ((shown + 1) / 2) * 56.0f + 8.0f;

	// The tech structures option is always offered; the other three are Firestorm only.
	struct {
		int Name;
		bool On;
	} checks[4];
	int check_count = 0;
	checks[check_count++] = {3, seed.UseTechStructures};
	if (firestorm) {
		checks[check_count++] = {0, seed.TiberiumWildlife > 0};
		checks[check_count++] = {1, seed.UseIonStorms};
		checks[check_count++] = {2, seed.UseTransitions};
	}
	float checkw = (w - 64.0f) / (float)check_count;
	for (int index = 0; index < check_count; index++) {
		Checkbox(canvas, x + 32.0f + index * checkw, ry, checkw - 16.0f, GenCheckName[checks[index].Name], checks[index].On, SK_GEN_CHECK, checks[index].Name);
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
	bool const shown_matches = !GenStale && MapIndex >= 0 && MapIndex == Random_Index();
	bool const can_save = !Generating && !GenStale;
	bool const can_delete = !Generating && Saved_Index_For_Current() >= 0;
	float const savex = x + 32.0f + (bw + gap) * 2.0f;
	float const deletex = x + 32.0f + (bw + gap) * 3.0f;
	Button(canvas, x + 32.0f, by, bw, bh, "SURPRISE", SK_GEN_SURPRISE, 0, false);
	Button(canvas, x + 32.0f + (bw + gap), by, bw, bh, "GENERATE", SK_GEN_GENERATE, 0, true, !Generating && (!shown_matches || !live));
	Button(canvas, savex, by, bw, bh, "SAVE", SK_GEN_SAVE, 0, false, can_save);
	Button(canvas, deletex, by, bw, bh, "DELETE", SK_GEN_DELETE, 0, false, can_delete);
	Button(canvas, x + 32.0f + (bw + gap) * 4.0f, by, bw, bh, "CLOSE", SK_GEN_DONE, 0, false);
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
	OP_EDIT,
	OP_ACCESS_PAGE,
	OP_VIDEO_PAGE,
	OP_DEV_PAGE,
	OP_DISCORD_AUTH,
	OP_DEV_BENCH_VIEW,
	OP_DEV_BENCH_RERUN,
	OP_DEV_BENCH_CTEST,
	OP_DEV_BENCH_COPY,
	OP_DEV_BENCH_CLOSE,
	OP_DEV_BENCH_SCROLL,
};

enum OptionSettingType {
	OS_DIFFICULTY,
	OS_GAMESPEED,
	OS_SCROLLRATE,
	OS_COASTING,
	OS_EDGESCROLL,
	OS_CAMERA_ZOOM,
	OS_CAMERA_ZOOM_START,
	OS_VECTOR_CURSOR,
	OS_CLICKSCHEME,
	OS_AUTOSAVE,
	OS_AUTOSAVE_MINUTES,
	OS_DAMAGEBARS,
	OS_HDINDICATORS,
	OS_KEYHINTS,
	OS_HOLOSHELL,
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
	OS_NIGHT_LIGHTS,
	OS_SMOOTH_STRUCT,
	OS_SUN_SHADING,
	OS_BLEND_GROUND,
	OS_GROUND_VARIATION,
	OS_GRASS_BLADES,
	OS_REFLECTIONS,
	OS_WATER_DEPTH,
	OS_DAMAGE_DETAIL,
	OS_BUILDING_COLLAPSE,
	OS_COLLAPSE_STYLE,
	OS_VEHICLE_DESTRUCTION,
	OS_IMPACT_SPARKS,
	OS_VOXEL_SMOOTH,
	OS_SMOOTH_TURNING,
	OS_IDLE_ANIM,
	OS_ATMOSPHERE,
	OS_SKY_CLOUDS,
	OS_STRETCH,
	OS_DETAIL,
	OS_SHROUD_FEATHER,
	OS_SHROUD_BORDER,
	OS_SHROUD_HAZE,
	OS_MUSIC,
	OS_SOUND,
	OS_VOICE,
	OS_FX_INCOME,
	OS_SHUFFLE,
	OS_REPEAT,
	OS_FADE,
	OS_ANNOUNCER,
	OS_ANNOUNCER_DUCK,
	OS_ANNOUNCER_DUCK_AMOUNT,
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
	OS_CAMEOTEXT,
	OS_ACTIONLINES,
	OS_TARGETLASERS,
	OS_BOX_HARVESTERS,
	OS_MOVE_PREVIEW,
	OS_TOOLTIPS,
	OS_NET_AUTOCONNECT,
	OS_NET_JOINQUIT,
	OS_NET_HOSTSOUND,
	OS_NET_ONLYVERSION,
	OS_NET_PINGUNOFFICIAL,
	OS_NET_RELAYMODE,
	OS_NET_PROTOCOL,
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
	OS_HEADLIGHT_BEAMS,
	OS_LAMP_COLOR,
	OS_SINKING_TURRETS,
	OS_CONTACT_SHADOWS,
	OS_ISO_SORT,
	OS_ATMOS_HAZE,		// The eight atmosphere options, in AtmosFeatures::Option order (atmosfeatures.h).
	OS_ATMOS_MIST,
	OS_ATMOS_SAND,
	OS_ATMOS_RELIEF,
	OS_ATMOS_PATCHES,
	OS_ATMOS_GLOW,
	OS_ATMOS_DEW,
	OS_ATMOS_DUST,
	OS_SUN_SHADING_STRENGTH,
	OS_LOW_POWER_INTERFERENCE,
	OS_RENDER_FPS,
	OS_HDR_OUTPUT,
	OS_HDR_PAPER_WHITE,
	OS_HDR_PEAK,
	OS_DISCORD_STATUS,
	OS_DISCORD_INVITES,
	OS_HOLD_KEYBOARD,
};

char const HOLD_KEYBOARD_TIP[] = "While the game is in front, Ctrl, Alt, function and Windows-key shortcuts stay in the game; Alt+Tab, Win+L, Ctrl+Alt+Del and accessibility keys still work";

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
	{OS_CHEAT_GOD, CHEAT_GOD_MODE, "God mode", "Your units and buildings take no damage"},
	{OS_CHEAT_MONEY, CHEAT_MONEYBAGS, "Moneybags", "Infinite credits: spending never lowers your balance"},
	{OS_CHEAT_TECH, CHEAT_SOCIAL_ENGINEERING, "Social Engineering", "Both sides' build trees at top tech level, no prerequisites"},
	{OS_CHEAT_SUPER, CHEAT_MANIFEST_DESTINY, "Manifest Destiny", "Your super weapons recharge at once"},
	{OS_CHEAT_SEE, CHEAT_SEE_EVERYTHING, "I can see everything", "No shroud"},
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
		case OS_ANNOUNCER_DUCK_AMOUNT:	return(&Options.AnnouncerDuckAmount);
		default:				break;
	}
	return(&Options.AmbientVolume);
}


static void Set_Ambient(int setting, float value)
{
	*Ambient_Setting(setting) = std::clamp(std::round(value * 20.0f) / 20.0f, 0.0f, 1.0f);
}

DWORD const CONFIRM_MS = 12000;

char const SKY_CLOUDS_TIP[] = "Thin high cloud drifting over the battlefield, mostly see-through";

// The Video section's pages: display and world, animation and visibility, atmosphere.
int const VIDEO_PAGES = 3;
int const DEV_PAGES = 2;	// The Developer section: the scales and tools, then the experimental zoom filters.

// The atmosphere rows of the third Video page, in AtmosFeatures::Option order: the air options in the left column, the
// ground options in the right.
static char const * const ATMOS_LABEL[AtmosFeatures::OPT_COUNT] = {
	"Haze", "Dawn mist", "Sand drift", "Ground relief", "Ground patches", "Tiberium glow by day", "Dew at dawn", "Dust by day"
};
static char const * const ATMOS_TIP[AtmosFeatures::OPT_COUNT] = {
	"A thin standing haze in the air: blue-grey on Temperate maps, warm on Desert maps",
	"Low mist banks lying over the ground at dawn and at night. Temperate maps",
	"Fine sand skittering along the ground with the gusts. Desert maps",
	"Sunlit ground warmer and shade cooler, in the map's own colours, as on Mutated maps. Temperate and Desert maps",
	"Large still patches of damp ground (Temperate) or sun-bleached ground (Desert)",
	"Tiberium glows by day as well as by night, as on Mutated maps. Temperate and Desert maps",
	"Dew darkens the ground, grass and roads at dawn and dries by mid morning. Temperate maps; ground and roads in Modern HD only",
	"A film of dust on the ground, roads, vehicles and structures by day. Desert maps, Modern HD",
};
static_assert(OS_ATMOS_DUST - OS_ATMOS_HAZE + 1 == AtmosFeatures::OPT_COUNT, "one row per atmosphere option");


class OptionsScreenClass : public ShellScreenClass
{
	public:
		OptionsScreenClass(bool ingame);
		void Shoot_Controls(char const * folder);
		void Holo_Shoot(char const * folder, char const * scheme);
		void Holo_Off_Shoot(char const * folder);
		void Holo_Shoot_Round6(char const * folder, char const * scheme);

		void Shoot_Water_Depth(char const * folder);
		void Commit(void);
		void Shoot_Dev(char const * folder);
		void Shoot_Video(char const * folder);

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual void Drag(int id, int arg, float fraction) override;
		virtual void Release(int id, int arg) override;
		virtual void Wheel(int id, int arg, int steps) override;
		virtual bool Tick(DWORD now) override;

	private:
		float Group(ShellCanvasClass & canvas, float x, float y, float w, char const * code, char const * title, unsigned bar, int rows, float row_height = 100.0f);
		float Row(ShellCanvasClass & canvas, float x, float y, float w, char const * label);
		void Row_Slider(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, float fraction, int setting, char const * value, bool enabled = true, float height = 100.0f);
		void Row_Toggle(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, bool on, int setting, char const * chip = nullptr, bool enabled = true, float height = 100.0f);
		void Row_Cycler(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, char const * value, int setting, bool enabled = true, float height = 100.0f);
		void Row_Cheat(ShellCanvasClass & canvas, float x, float & y, float w, CheatRowType const & row, bool on, bool enabled);
		void Row_Pointer(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, int section);
		void Draw_Access_Group(ShellCanvasClass & canvas, int group, float x, float & y, float w);
		void Change(int setting, int direction);
		void Set_Level(int setting, int level, bool feedback);
		void Apply_Mode(void);
		void Revert_Mode(void);

		bool InGame;
		bool Networked;
		int Speed;
		std::vector<int> Sections;
		int Section;
		std::vector<int> Modes;
		int ModeIndex;
		std::vector<ThemeType> Tracks;
		std::vector<ThemeType> AllTracks;
		bool PlaylistOpen;
		int PlaylistFilter;
		int PlaylistScroll;
		int PlaylistRows;
		bool SeekDragging;
		float SeekFraction;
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
		bool DevBenchOpen;
		bool DevBenchHasReport;
		bool DevBenchCopied;
		int DevBenchScroll;
		int DevBenchRows;
		DevSuite::Report DevBenchReport;
		std::vector<DevBenchRowType> Build_Dev_Bench_Rows(void) const;
		void Run_Dev_Bench(bool run_ctest);
		void Copy_Dev_Bench_Report(void);

		// A field being typed in: 0 none, 1 the player's name, 2 the LAN lobby port, 3 the LAN match port.
		int EditField;
		std::string EditText;
		void Commit_Edit(void);
		void Row_Edit(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, int field, std::string const & value);
		virtual bool Text_Active(void) const override {return(EditField != 0);}

		bool Confirming;
		DWORD ConfirmStart;
		int OldWidth;
		int OldHeight;
		std::string Status;
		int LastSecond;
		int AccessPage;
		int VideoPage;

		// The Developer section's second page: the experimental zoom filters and their demo (Render_Dev_Zoom).
		int DevPage;
		void Render_Dev_Zoom(ShellCanvasClass & canvas, float cx, float c2, float cw);
		void Render_Dev_Page_Button(ShellCanvasClass & canvas);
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
	Speed(Options.GameSpeed),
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
	DevBenchScroll(0),
	DevBenchRows(12),
	DevBenchReport(),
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
	DevPage(0)
{
	DWORD started = GetTickCount();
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
	if (!InGame) {
		Session.Read_MultiPlayer_Settings();
	}
	for (int section = 0; section < OPS_COUNT; section++) {
		if (section == OPS_DEVELOPER && !DevOptions.Enabled) continue;
		if (!(InGame && section == OPS_ONLINE)) {
			Sections.push_back(section);
		}
	}
	if (InGame) {
		Use_Backdrop(215);
	} else {
		// Out of a game it is drawn on the holotable when that is up (queue/w2/holopages-2520.md).
		Use_Holotable();
	}
	DebugString("Shell options: display modes %u ms, the rest %u ms\n", (unsigned)(listed - started), (unsigned)(GetTickCount() - listed));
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


static char const * Repeat_Mode_Name(int mode)
{
	switch (mode) {
		case THEME_REPEAT_OFF: return("Off");
		case THEME_REPEAT_ONE: return("One track");
		default: return("All tracks");
	}
}


void OptionsScreenClass::Draw_Player_Bar(ShellCanvasClass & canvas, float x, float y, float w, float h, bool compact)
{
	char buffer[128];
	ThemeType playing = Theme.What_Is_Playing();
	bool is_playing_now = (playing != THEME_NONE && Theme.Is_Available(playing) && Theme.Still_Playing());

	canvas.Fill(x, y, w, h, SHELL_PANEL2);
	canvas.Frame(x, y, w, h, 2.0f, is_playing_now ? SHELL_GREEN : SHELL_RULE);
	if (is_playing_now) {
		canvas.Fill(x, y, 6.0f, h, SHELL_GREEN);
	}

	auto draw_tri = [&](float tx, float ty, float tw, float th, bool right, unsigned col) {
		int rows_t = (int)th;
		float half = th * 0.5f;
		for (int dy = 0; dy < rows_t; dy++) {
			float dist = fabsf((dy + 0.5f) - half) / std::max(half, 1.0f);
			float span = tw * (1.0f - dist);
			if (span >= 1.0f) {
				float sx = right ? tx : (tx + tw - span);
				canvas.Fill(sx, ty + dy, span, 1.0f, col);
			}
		}
	};

	bool seeking_this = SeekDragging && is_playing_now;

	auto draw_waveform = [&](float wx, float wy, float ww, float wh, int num_bars) {
		float step = ww / (float)num_bars;
		float bar_w = std::max(4.0f, step - 3.0f);
		float progress = is_playing_now ? (seeking_this ? SeekFraction : Theme.Play_Progress()) : 0.0f;
		int playhead = std::clamp((int)(progress * num_bars), 0, num_bars - 1);
		bool hov_wave = is_playing_now && (Is_Hover(OP_PLAYLIST_SEEK, 0) || SeekDragging);
		DWORD now_tick = GetTickCount();
		for (int b = 0; b < num_bars; b++) {
			unsigned hv = (unsigned)playing * 2654435761u ^ (unsigned)b * 2246822519u;
			hv ^= (hv >> 13);
			hv *= 1274126177u;
			float amp = 0.22f + 0.78f * ((hv & 0xFF) / 255.0f);
			if (is_playing_now && b <= playhead) {
				float pulse = 0.88f + 0.12f * sinf((float)now_tick * 0.012f + b * 0.45f);
				amp = std::clamp(amp * pulse, 0.15f, 1.0f);
			} else if (!is_playing_now) {
				amp = 0.18f;
			}
			float bh_bar = std::max(6.0f, wh * amp);
			float bx_bar = wx + b * step;
			float by_bar = wy + (wh - bh_bar) * 0.5f;
			unsigned col = !is_playing_now ? SHELL_RULE : (b < playhead ? SHELL_GREEN : (b == playhead ? SHELL_WHITE : (hov_wave ? SHELL_SOFT : SHELL_RULE2)));
			canvas.Fill(bx_bar, by_bar, bar_w, bh_bar, col);
		}
		if (is_playing_now) {
			float ph_x = std::clamp(wx + progress * ww - 1.5f, wx, wx + ww - 3.0f);
			canvas.Fill(ph_x, wy, 3.0f, wh, SHELL_WHITE);
			Hit(wx, wy, ww, wh, OP_PLAYLIST_SEEK, 0, SHELL_HIT_DRAG);
		}
	};

	// Shuffle, previous, play or pause, next, repeat; 330 wide from first_x.
	auto draw_transport = [&](float first_x, float btn_y) {
		float btn_w = 58.0f;
		float btn_h = 52.0f;
		float shuffle_x = first_x;
		float prev_x = shuffle_x + 68.0f;
		float play_x = prev_x + 68.0f;
		float next_x = play_x + 68.0f;
		float repeat_x = next_x + 68.0f;

		bool shuffle_on = Options.IsScoreShuffle;
		bool hov_shuffle = Is_Hover(OP_PLAYLIST_SHUFFLE, 0);
		canvas.Fill(shuffle_x, btn_y, btn_w, btn_h, hov_shuffle ? SHELL_PANEL2 : SHELL_PANEL);
		canvas.Frame(shuffle_x, btn_y, btn_w, btn_h, 2.0f, shuffle_on ? SHELL_GREEN : (hov_shuffle ? SHELL_WHITE : SHELL_RULE2));
		unsigned ic_shuffle = shuffle_on ? SHELL_GREEN : (hov_shuffle ? SHELL_WHITE : SHELL_SOFT);
		canvas.Line(shuffle_x + 13.0f, btn_y + 17.0f, shuffle_x + 39.0f, btn_y + 35.0f, 3.0f, ic_shuffle);
		canvas.Line(shuffle_x + 13.0f, btn_y + 35.0f, shuffle_x + 39.0f, btn_y + 17.0f, 3.0f, ic_shuffle);
		draw_tri(shuffle_x + 38.0f, btn_y + 11.0f, 9.0f, 12.0f, true, ic_shuffle);
		draw_tri(shuffle_x + 38.0f, btn_y + 29.0f, 9.0f, 12.0f, true, ic_shuffle);
		Hit(shuffle_x, btn_y, btn_w, btn_h, OP_PLAYLIST_SHUFFLE, 0, SHELL_HIT_BUTTON);

		bool hov_prev = Is_Hover(OP_PLAYLIST_PREV, 0);
		canvas.Fill(prev_x, btn_y, btn_w, btn_h, hov_prev ? SHELL_PANEL2 : SHELL_PANEL);
		canvas.Frame(prev_x, btn_y, btn_w, btn_h, 2.0f, hov_prev ? SHELL_WHITE : SHELL_RULE2);
		unsigned ic_prev = hov_prev ? SHELL_WHITE : SHELL_SOFT;
		canvas.Fill(prev_x + 17.0f, btn_y + 15.0f, 4.0f, 22.0f, ic_prev);
		draw_tri(prev_x + 23.0f, btn_y + 15.0f, 16.0f, 22.0f, false, ic_prev);
		Hit(prev_x, btn_y, btn_w, btn_h, OP_PLAYLIST_PREV, 0, SHELL_HIT_BUTTON);

		bool hov_play = Is_Hover(OP_PLAYLIST_PLAYPAUSE, 0);
		canvas.Fill(play_x, btn_y, btn_w, btn_h, is_playing_now ? (hov_play ? SHELL_WHITE : SHELL_GREEN) : (hov_play ? SHELL_PANEL2 : SHELL_PANEL));
		canvas.Frame(play_x, btn_y, btn_w, btn_h, 2.0f, is_playing_now ? SHELL_GREEN : (hov_play ? SHELL_WHITE : SHELL_RULE2));
		unsigned ic_play = is_playing_now ? SHELL_BLACK : (hov_play ? SHELL_WHITE : SHELL_SOFT);
		if (is_playing_now) {
			canvas.Fill(play_x + 19.0f, btn_y + 15.0f, 6.0f, 22.0f, ic_play);
			canvas.Fill(play_x + 33.0f, btn_y + 15.0f, 6.0f, 22.0f, ic_play);
		} else {
			draw_tri(play_x + 21.0f, btn_y + 15.0f, 18.0f, 22.0f, true, ic_play);
		}
		Hit(play_x, btn_y, btn_w, btn_h, OP_PLAYLIST_PLAYPAUSE, 0, SHELL_HIT_BUTTON);

		bool hov_next = Is_Hover(OP_PLAYLIST_NEXT, 0);
		canvas.Fill(next_x, btn_y, btn_w, btn_h, hov_next ? SHELL_PANEL2 : SHELL_PANEL);
		canvas.Frame(next_x, btn_y, btn_w, btn_h, 2.0f, hov_next ? SHELL_WHITE : SHELL_RULE2);
		unsigned ic_next = hov_next ? SHELL_WHITE : SHELL_SOFT;
		draw_tri(next_x + 18.0f, btn_y + 15.0f, 16.0f, 22.0f, true, ic_next);
		canvas.Fill(next_x + 36.0f, btn_y + 15.0f, 4.0f, 22.0f, ic_next);
		Hit(next_x, btn_y, btn_w, btn_h, OP_PLAYLIST_NEXT, 0, SHELL_HIT_BUTTON);

		int repeat = Options.ScoreRepeatMode;
		bool hov_repeat = Is_Hover(OP_PLAYLIST_REPEAT, 0);
		canvas.Fill(repeat_x, btn_y, btn_w, btn_h, hov_repeat ? SHELL_PANEL2 : SHELL_PANEL);
		canvas.Frame(repeat_x, btn_y, btn_w, btn_h, 2.0f, repeat != THEME_REPEAT_OFF ? SHELL_GREEN : (hov_repeat ? SHELL_WHITE : SHELL_RULE2));
		unsigned ic_repeat = repeat != THEME_REPEAT_OFF ? SHELL_GREEN : (hov_repeat ? SHELL_WHITE : SHELL_SOFT);
		canvas.Frame(repeat_x + 13.0f, btn_y + 16.0f, 32.0f, 21.0f, 3.0f, ic_repeat);
		canvas.Fill(repeat_x + 30.0f, btn_y + 14.0f, 8.0f, 7.0f, hov_repeat ? SHELL_PANEL2 : SHELL_PANEL);
		draw_tri(repeat_x + 30.0f, btn_y + 11.0f, 8.0f, 13.0f, true, ic_repeat);
		if (repeat == THEME_REPEAT_ONE) {
			canvas.Text(repeat_x + 29.0f, btn_y + 18.0f, "1", SHELL_FONT_MONO, 15.0f, ic_repeat, SHELL_ALIGN_CENTER);
		}
		Hit(repeat_x, btn_y, btn_w, btn_h, OP_PLAYLIST_REPEAT, 0, SHELL_HIT_BUTTON);
	};

	int total_s = is_playing_now ? Theme.Track_Length(playing) : 0;
	int elapsed = is_playing_now ? (seeking_this ? (int)(SeekFraction * total_s + 0.5f) : Theme.Play_Elapsed_Seconds()) : 0;
	snprintf(buffer, sizeof(buffer), "%d:%02d / %d:%02d", elapsed / 60, elapsed % 60, total_s / 60, total_s % 60);

	if (compact) {
		if (is_playing_now) {
			std::string ptag;
			std::string ptitle = Format_Playlist_Title(playing, ptag);
			canvas.Text(x + 24.0f, y + 14.0f, "NOW PLAYING", SHELL_FONT_MONO, 16.0f, SHELL_GREEN, SHELL_ALIGN_LEFT, 0.12f);
			Marquee(canvas, x + 24.0f, y + 36.0f, w - 396.0f, ptitle.c_str(), SHELL_FONT_BODY_BOLD, 26.0f, SHELL_WHITE);
			Marquee(canvas, x + 24.0f, y + 66.0f, w - 396.0f, Playlist_Artist(playing), SHELL_FONT_BODY, 19.0f, SHELL_SOFT);
		} else {
			canvas.Text(x + 24.0f, y + 14.0f, "NOW PLAYING", SHELL_FONT_MONO, 16.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
			canvas.Text(x + 24.0f, y + 40.0f, "Silence", SHELL_FONT_BODY, 26.0f, SHELL_MUTED, SHELL_ALIGN_LEFT);
		}
		Digits(canvas, x + w - 24.0f, y + 14.0f, buffer, SHELL_FONT_MONO, 20.0f, is_playing_now ? SHELL_WHITE : SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.06f);
		draw_transport(x + w - 354.0f, y + 44.0f);
		draw_waveform(x + 24.0f, y + 106.0f, w - 48.0f, h - 122.0f, 64);
	} else {
		if (is_playing_now) {
			std::string ptag;
			std::string ptitle = Format_Playlist_Title(playing, ptag);
			canvas.Text(x + 20.0f, y + 12.0f, "NOW PLAYING", SHELL_FONT_MONO, 16.0f, SHELL_GREEN, SHELL_ALIGN_LEFT, 0.12f);
			Marquee(canvas, x + 20.0f, y + 32.0f, 470.0f, ptitle.c_str(), SHELL_FONT_BODY_BOLD, 24.0f, SHELL_WHITE);
			Marquee(canvas, x + 20.0f, y + 58.0f, 470.0f, Playlist_Artist(playing), SHELL_FONT_BODY, 18.0f, SHELL_SOFT);
		} else {
			canvas.Text(x + 20.0f, y + 12.0f, "NOW PLAYING", SHELL_FONT_MONO, 16.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
			canvas.Text(x + 20.0f, y + 36.0f, "Silence", SHELL_FONT_BODY, 24.0f, SHELL_MUTED, SHELL_ALIGN_LEFT);
		}
		draw_waveform(x + 518.0f, y + 16.0f, 690.0f, h - 32.0f, 69);
		Digits(canvas, x + w - 370.0f, y + 32.0f, buffer, SHELL_FONT_MONO, 21.0f, is_playing_now ? SHELL_WHITE : SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.06f);
		draw_transport(x + w - 350.0f, y + 17.0f);
	}
}


/// <summary>
/// Puts the game speed into effect. In a network game the change is sent to every machine as
/// an event, the way the game controls dialog does it.
/// </summary>
void OptionsScreenClass::Commit(void)
{
	if (Speed == Options.GameSpeed) {
		return;
	}
	if (Networked) {
		OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::GAMESPEED, Speed));
	} else {
		Options.GameSpeed = Speed;
	}
}


float OptionsScreenClass::Group(ShellCanvasClass & canvas, float x, float y, float w, char const * code, char const * title, unsigned bar, int rows, float row_height)
{
	float h = 70.0f + 24.0f + rows * row_height;
	Panel(canvas, x, y, w, h);
	return(Panel_Head(canvas, x, y, w, code, title, bar) + 8.0f);
}


float OptionsScreenClass::Row(ShellCanvasClass & canvas, float x, float y, float w, char const * label)
{
	canvas.Text(x + 32.0f, y + 30.0f, label, SHELL_FONT_BODY, 30.0f, SHELL_WHITE);
	return(y);
}


void OptionsScreenClass::Row_Slider(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, float fraction, int setting, char const * value, bool enabled, float height)
{
	Row(canvas, x, y, w, label);
	float sx = x + 520.0f;
	float sw = w - 520.0f - 240.0f;
	Slider(canvas, sx, y + height * 0.5f, sw, fraction, OP_SETTING, setting, enabled);
	canvas.Text(x + w - 32.0f, y + height * 0.32f, value, SHELL_FONT_MONO, 26.0f, enabled ? SHELL_WHITE : SHELL_RULE2, SHELL_ALIGN_RIGHT);
	canvas.Fill(x + 32.0f, y + height - 2.0f, w - 64.0f, 2.0f, 0x15181C);
	y += height;
}


void OptionsScreenClass::Row_Toggle(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, bool on, int setting, char const * chip, bool enabled, float height)
{
	Row(canvas, x, y, w, label);
	if (chip != nullptr) {
		float cw = canvas.Measure(chip, SHELL_FONT_MONO, 20.0f, 0.12f) + 28.0f;
		float cx = x + w - 32.0f - 96.0f - 140.0f - cw;
		canvas.Frame(cx, y + 30.0f, cw, 40.0f, 2.0f, SHELL_AMBER);
		canvas.Text(cx + 14.0f, y + 38.0f, chip, SHELL_FONT_MONO, 20.0f, SHELL_AMBER, SHELL_ALIGN_LEFT, 0.12f);
	}
	Toggle(canvas, x + w - 32.0f - 96.0f, y + (height - 48.0f) * 0.5f, on, OP_SETTING, setting, enabled);
	canvas.Fill(x + 32.0f, y + height - 2.0f, w - 64.0f, 2.0f, 0x15181C);
	y += height;
}


void OptionsScreenClass::Row_Cycler(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, char const * value, int setting, bool enabled, float height)
{
	Row(canvas, x, y, w, label);
	Cycler(canvas, x + 520.0f, y + (height - 64.0f) * 0.5f, w - 520.0f - 32.0f, 64.0f, value, OP_SETTING, setting, enabled);
	canvas.Fill(x + 32.0f, y + height - 2.0f, w - 64.0f, 2.0f, 0x15181C);
	y += height;
}


// A cheat's toggle; what it does is the row's hover tip.
void OptionsScreenClass::Row_Cheat(ShellCanvasClass & canvas, float x, float & y, float w, CheatRowType const & row, bool on, bool enabled)
{
	canvas.Text(x + 32.0f, y + 30.0f, row.Label, SHELL_FONT_BODY, 30.0f, enabled || on ? SHELL_WHITE : SHELL_MUTED);
	Tip(x + 32.0f, y, w - 64.0f, 100.0f, row.Note);
	Toggle(canvas, x + w - 32.0f - 96.0f, y + 26.0f, on, OP_SETTING, row.Setting, enabled);
	canvas.Fill(x + 32.0f, y + 98.0f, w - 64.0f, 2.0f, 0x15181C);
	y += 100.0f;
}


// A setting that lives on another page: the button goes there.
void OptionsScreenClass::Row_Pointer(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, int section)
{
	Row(canvas, x, y, w, label);
	Button(canvas, x + w - 32.0f - 360.0f, y + 18.0f, 360.0f, 64.0f, OptionPageNames[section], OP_NAV, section, false);
	canvas.Fill(x + 32.0f, y + 98.0f, w - 64.0f, 2.0f, 0x15181C);
	y += 100.0f;
}


// A value typed in place: clicking the box starts typing, Enter keeps it and Escape drops it.
void OptionsScreenClass::Row_Edit(ShellCanvasClass & canvas, float x, float & y, float w, char const * label, int field, std::string const & value)
{
	Row(canvas, x, y, w, label);
	bool editing = EditField == field;
	bool hover = Is_Hover(OP_EDIT, field);
	float bw = 520.0f;
	float bx = x + w - 32.0f - bw;
	canvas.Fill(bx, y + 18.0f, bw, 64.0f, editing || hover ? SHELL_PANEL2 : SHELL_PANEL);
	canvas.Frame(bx, y + 18.0f, bw, 64.0f, 2.0f, editing ? SHELL_GREEN : (hover ? SHELL_SOFT : SHELL_RULE));
	std::string shown = editing ? EditText : (value.empty() ? std::string("Not set") : value);
	float tw = canvas.Text(bx + 24.0f, y + 32.0f, shown.c_str(), field == 1 ? SHELL_FONT_BODY_BOLD : SHELL_FONT_MONO, 28.0f, value.empty() && !editing ? SHELL_MUTED : SHELL_WHITE);
	if (editing && (GetTickCount() / 500) % 2 == 0) {
		canvas.Fill(bx + 28.0f + tw, y + 30.0f, 3.0f, 40.0f, SHELL_GREEN);
	}
	if (!editing) {
		Icon(canvas, SHELL_ICON_EDIT, bx + bw - 34.0f, y + 50.0f, 14.0f, hover ? SHELL_WHITE : SHELL_MUTED);
	} else {
		canvas.Text(bx + bw - 20.0f, y + 40.0f, "ENTER TO SET", SHELL_FONT_MONO, 18.0f, SHELL_GREEN, SHELL_ALIGN_RIGHT, 0.12f);
	}
	Hit(bx, y + 18.0f, bw, 64.0f, OP_EDIT, field, SHELL_HIT_BUTTON);
	canvas.Fill(x + 32.0f, y + 98.0f, w - 64.0f, 2.0f, 0x15181C);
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
			static char const * const plates[] = {"Off", "25%", "50%", "75%", "Solid"};
			static char const * const speakers[] = {"Names and colour", "Names", "Off"};
			Row_Toggle(canvas, x, y, w, "Cutscene captions", AccessOptions.CutsceneCaptions, OS_ACCESS_CAPTION_CUTSCENE);
			Row_Toggle(canvas, x, y, w, "Announcer captions", AccessOptions.AnnouncerCaptions, OS_ACCESS_CAPTION_ANNOUNCER);
			Row_Cycler(canvas, x, y, w, "Caption size", sizes[std::clamp(AccessOptions.CaptionSize, 0, 3)], OS_ACCESS_CAPTION_SIZE);
			Row_Cycler(canvas, x, y, w, "Caption background", plates[std::clamp(AccessOptions.CaptionBackground / 25, 0, 4)], OS_ACCESS_CAPTION_BG);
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
			std::string note;
			if (resolved.empty()) {
				if (voices > 0) note = "Try another engine or All languages";
			} else if (named && resolved != voice) {
				note = "Uses " + resolved;
			}
			Marquee(canvas, x + 520.0f, y + 36.0f, w - 520.0f - bw - 32.0f - 24.0f, note.c_str(), SHELL_FONT_MONO, 22.0f, resolved.empty() ? SHELL_AMBER : SHELL_MUTED);
			Button(canvas, x + w - 32.0f - bw, y + 18.0f, bw, 64.0f, "TEST", OP_SETTING, OS_ACCESS_TTS_TEST, false, voices > 0 && !resolved.empty());
			canvas.Fill(x + 32.0f, y + 98.0f, w - 64.0f, 2.0f, 0x15181C);
			y += 100.0f;
			break;
		}
	}
}


/// <summary>
/// Keeps what was typed, if it is a name the lobbies accept or a port that can be used.
/// </summary>
void OptionsScreenClass::Commit_Edit(void)
{
	int field = EditField;
	EditField = 0;
	CnCNetSettingsType & net = CnCNet_Settings();
	if (field == 1) {
		std::string name;
		for (char ch : EditText) {
			if (isalnum((unsigned char)ch) || strchr("[]\\`_^{|}-", ch) != nullptr) name.push_back(ch);
		}
		while (!name.empty() && (isdigit((unsigned char)name[0]) || name[0] == '-')) name.erase(0, 1);
		if (name.empty() || name.size() > 16) {
			Status = "NAMES ARE 1 TO 16 LETTERS AND NUMBERS";
			return;
		}
		strncpy(Session.Handle, name.c_str(), sizeof(Session.Handle) - 1);
		Session.Handle[sizeof(Session.Handle) - 1] = '\0';
		Session.Write_MultiPlayer_Settings();
	} else if (field == 2 || field == 3) {
		int port = atoi(EditText.c_str());
		if (port < 1024 || port > 65535) {
			Status = "PORTS RUN FROM 1024 TO 65535";
			return;
		}
		if ((field == 2 && port == net.LanGamePort) || (field == 3 && port == net.LanLobbyPort)) {
			Status = "THE LOBBY AND MATCH PORTS MUST DIFFER";
			return;
		}
		(field == 2 ? net.LanLobbyPort : net.LanGamePort) = port;
		CnCNet_Save_Settings();
	}
	Status.clear();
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


void OptionsScreenClass::Run_Dev_Bench(bool run_ctest)
{
	DevSuite::RunConfig cfg;
	cfg.ProfileFilter = std::clamp(DevOptions.NetBenchProfile, 0, NetBench::PROFILE_COUNT);
	cfg.RunContracts = true;
	cfg.RunSimulations = true;
	cfg.RunExternalCTest = run_ctest;
	cfg.AllowExternalCTest = true;
	cfg.WriteReportFile = true;
	cfg.LogToDebug = true;
	cfg.NowMs = Shell_Dev_Bench_Now_Ms;
	cfg.NowMsUser = nullptr;
	DevBenchReport = DevSuite::Run(cfg);
	DevBenchHasReport = true;
	DevBenchCopied = false;
	DevBenchScroll = 0;
	DevBenchOpen = true;
	Status.clear();
}


char const WATER_DEPTH_TIP[] = "See the ground under shallow water and vehicles sitting in it";


/// <summary>
/// Test only (-SHELLSHOT=): Video page 1 at 3840x2160 with the Water depth row on and off, and once with its hover tip.
/// </summary>
void OptionsScreenClass::Shoot_Water_Depth(char const * folder)
{
	if (folder == nullptr || folder[0] == '\0') {
		return;
	}
	int const section = Section;
	int const page = VideoPage;
	bool const depth = Options.WaterDepth;
	Section = OPS_VIDEO;
	VideoPage = 0;
	char path[MAX_PATH];
	for (int on = 1; on >= 0; on--) {
		Options.WaterDepth = on != 0;
		snprintf(path, sizeof(path), "%s/options_video1_waterdepth_%s_3840x2160.bmp", folder, on ? "on" : "off");
		Snapshot(path, 3840, 2160);
	}
	Options.WaterDepth = depth;
	snprintf(path, sizeof(path), "%s/options_video1_waterdepth_tip_3840x2160.bmp", folder);
	Snapshot(path, 3840, 2160, WATER_DEPTH_TIP);
	Section = section;
	VideoPage = page;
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

	// The atmosphere page of the Video section, with and without a hover text.
	Section = OPS_VIDEO;
	VideoPage = 2;
	snprintf(path, sizeof(path), "%s/options_atmosphere_1920x1080.bmp", folder);
	Snapshot(path, 1920, 1080);
	snprintf(path, sizeof(path), "%s/options_atmosphere_tip_1920x1080.bmp", folder);
	Snapshot(path, 1920, 1080, ATMOS_TIP[AtmosFeatures::OPT_DEW]);
	VideoPage = 0;

	Section = OPS_DEVELOPER;
	snprintf(path, sizeof(path), "%s/options_dev_1920x1080.bmp", folder);
	Snapshot(path, 1920, 1080);
	Shoot_Water_Depth(folder);

	Run_Dev_Bench(false);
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


// The Developer section's page switch, in the footer beside BACK as the Video section has it.
void OptionsScreenClass::Render_Dev_Page_Button(ShellCanvasClass & canvas)
{
	char label[32];
	snprintf(label, sizeof(label), "PAGE %d / %d", std::clamp(DevPage, 0, DEV_PAGES - 1) + 1, DEV_PAGES);
	Button(canvas, SHELL_MARGIN + 440.0f + 24.0f, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, label, OP_DEV_PAGE, 0, false);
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
	Tip(cx + 32.0f, y, cw - 64.0f, 100.0f, WorldFilter::Info(scaler).Tip);
	Row_Cycler(canvas, cx, y, cw, "> Experimental", WorldFilter::Info(scaler).Label, OS_WORLD_SCALER);
	Tip(cx + 32.0f, y, cw - 64.0f, 100.0f, "Contrast-adaptive sharpening of the zoomed battlefield; the interface is not sharpened");
	snprintf(buffer, sizeof(buffer), DevOptions.WorldSharpen <= 0 ? "Off" : "%d%%", DevOptions.WorldSharpen);
	Row_Slider(canvas, cx, y, cw, "Zoom sharpening", DevOptions.WorldSharpen / 100.0f, OS_WORLD_SHARPEN, buffer);
	canvas.Text(cx + 32.0f, y + 56.0f, "Both act only while the camera zoom magnifies the battlefield, and only in Developer mode.", SHELL_FONT_BODY, 24.0f, SHELL_MUTED);

	// The demo: Off and the filter shown, the same piece of the same scene, each at its true size at 3840x2160.
	float const pane_row = 600.0f;
	y = Group(canvas, c2, SHELL_BODY_Y, cw, "DMO", "FILTER DEMO", SHELL_BLUE, 1, pane_row);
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
				canvas.Frame(sx, pic_y, slot_w, slot_h, 2.0f, SHELL_RULE);
				snprintf(buffer, sizeof(buffer), "Shell\\%s missing", file);
				canvas.Text(sx + 24.0f, pic_y + 24.0f, buffer, SHELL_FONT_MONO, 20.0f, SHELL_MUTED);
			}
			char const * caption = side == 0 ? "OFF" : WorldFilter::Info(scaler).Label;
			canvas.Text(sx, pic_y + slot_h + 16.0f, caption, SHELL_FONT_MONO, 22.0f, side == 0 ? SHELL_MUTED : SHELL_WHITE, SHELL_ALIGN_LEFT, 0.12f);
		}
	}
	Render_Dev_Page_Button(canvas);
}


/// <summary>
/// Test only (-SHELLSHOT=): Video page 1 at 3840x2160 with the Sky clouds row at each value, and once with its hover tip.
/// </summary>
void OptionsScreenClass::Shoot_Video(char const * folder)
{
	if (folder == nullptr || folder[0] == '\0') {
		return;
	}
	int const section = Section;
	int const page = VideoPage;
	int const sky = Options.SkyClouds;
	Section = OPS_VIDEO;
	VideoPage = 0;
	char const * const names[] = {"off", "faint", "light"};
	char path[MAX_PATH];
	for (int level = 0; level < 3; level++) {
		Options.SkyClouds = level;
		snprintf(path, sizeof(path), "%s/options_video1_sky_%s_3840x2160.bmp", folder, names[level]);
		Snapshot(path, 3840, 2160);
	}
	Options.SkyClouds = sky;
	snprintf(path, sizeof(path), "%s/options_video1_sky_tip_3840x2160.bmp", folder);
	Snapshot(path, 3840, 2160, SKY_CLOUDS_TIP);
	Section = section;
	VideoPage = page;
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
// (mid crossfade and settled), Video with a control under the pointer, Audio with the playlist open, Interface,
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
		Holo_Input_Check("options", scheme, "click on the playlist's EDIT button", Shot_Click(OP_PLAYLIST_OPEN, 0) == -1 && PlaylistOpen);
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
		Holo_Input_Check("options", scheme, "click on the Interface tab", Shot_Click(OP_NAV, OPS_INTERFACE) == -1 && Section == OPS_INTERFACE);
		int const popup_before = AccessOptions.HudPopupBackground;
		Change(OS_ACCESS_POPUP_BG, -1);
		bool const popup_stepped = AccessOptions.HudPopupBackground == std::clamp(popup_before - 5, 0, 100);
		Change(OS_ACCESS_POPUP_BG, 1);
		Holo_Input_Check("options", scheme, "Pop-up background slider steps cleanly", popup_stepped && AccessOptions.HudPopupBackground == popup_before);
		bool const holo_on = Options.HoloShell;
		Holo_Input_Check("options", scheme, "click on the Holotable menu toggle", Shot_Click(OP_SETTING, OS_HOLOSHELL) == -1 && Options.HoloShell != holo_on);
		Holo_Input_Check("options", scheme, "click on it again", Shot_Click(OP_SETTING, OS_HOLOSHELL) == -1 && Options.HoloShell == holo_on);
		Section = OPS_GAME;
		Holo_Input_Check("options", scheme, "escape leaves the page", Shot_Key(VK_ESCAPE) == 0);
		GameInFocus = focus;

		// The frame the menu crossfades from is the page as it is left, not the last still.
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
	Snapshot(path, 3840, 2160, HOLD_KEYBOARD_TIP);
	Options.HoldKeyboard = hold;
	DevBenchOpen = bench;
	Section = section;
}


void OptionsScreenClass::Render(ShellCanvasClass & canvas)
{
	char resolution[32];
	snprintf(resolution, sizeof(resolution), "%d" "\xC3\x97" "%d", Options.ScreenWidth, Options.ScreenHeight);
	std::vector<ShellTileType> tiles = {
		{"OUTPUT", resolution, SHELL_WHITE, SHELL_BLACK},
		{"SAVED", "SUN.INI", SHELL_AMBER, SHELL_BLACK},
	};
	if (InGame) {
		Header(canvas, "SETTINGS", "OPT 05 " DOT " MISSION PAUSED" , tiles);
	} else {
		Header(canvas, "OPTIONS", "OPT 05 " DOT " CHANGES APPLY AS YOU MAKE THEM", tiles);
	}

	float ny = SHELL_BODY_Y;
	for (int at = 0; at < (int)Sections.size(); at++) {
		int index = Sections[at];
		char const * const * sections = OptionPageNames;
		bool on = index == Section;
		bool hover = Is_Hover(OP_NAV, index);
		// The selected section's tab is the focus mark (item 9); on the holotable the others stand on the menu's
		// row ground (the flat page leaves them open).
		ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
		if (on) {
			mark = Shell_Focus(canvas, SHELL_MARGIN, ny, 600.0f, 120.0f);
		} else if (Holo_Drawing(canvas)) {
			canvas.Fill(SHELL_MARGIN, ny, 600.0f, 120.0f, hover ? SHELL_PANEL2 : SHELL_BLACK);
		}
		// Hover stays weaker than the mark: on the holotable the scheme's hover border (the skin's soft stroke).
		if (!on) mark.Border = hover ? (Holo_Drawing(canvas) ? SHELL_SOFT : SHELL_WHITE) : SHELL_RULE;
		Shell_Focus_Frame(canvas, SHELL_MARGIN, ny, 600.0f, 120.0f, 2.0f, mark);
		char code[8];
		snprintf(code, sizeof(code), "%02d", at + 1);
		canvas.Text(SHELL_MARGIN + 32.0f, ny + 44.0f, code, SHELL_FONT_MONO, 26.0f, on ? mark.Accent : SHELL_MUTED);
		canvas.Text(SHELL_MARGIN + 116.0f, ny + 38.0f, sections[index], SHELL_FONT_DISPLAY, 34.0f, on ? mark.Ink : SHELL_WHITE, SHELL_ALIGN_LEFT, 0.08f);
		Hit(SHELL_MARGIN, ny, 600.0f, 120.0f, OP_NAV, index, SHELL_HIT_BUTTON);
		if (index == OPS_DEVELOPER) {
			Tip(SHELL_MARGIN, ny, 600.0f, 120.0f, "Shown with Developer=yes under [Debug] in SUN.INI; saved under [Developer]");
		}
		ny += 132.0f;
	}

	float cx = SHELL_MARGIN + 640.0f;
	float cw = (SHELL_CONTENT_W - 640.0f - 24.0f) / 2.0f;
	float c2 = cx + cw + 24.0f;
	char buffer[96];

	switch (Section) {
		case OPS_GAME: {
			float y = Group(canvas, cx, SHELL_BODY_Y, cw, "GMP", "GAMEPLAY", SHELL_GREEN, 6);
			int speed = std::clamp((OptionsClass::MAX_SPEED_SETTING - 1) - Speed, 0, OptionsClass::MAX_SPEED_SETTING - 1);
			std::string speedname = Fetch_String(GameSpeedNames[speed]);
			Row_Slider(canvas, cx, y, cw, "Game speed", speed / 6.0f, OS_GAMESPEED, speedname.c_str());
			Row_Toggle(canvas, cx, y, cw, "Auto-place upgrades", Options.AutoAssignUpgrades, OS_AUTOUPGRADE);
			Row_Toggle(canvas, cx, y, cw, "Campaign queue per factory", Options.CampaignBuildQueues, OS_CAMPAIGNQUEUES);
			Row_Toggle(canvas, cx, y, cw, "Firestorm mission map", Options.FirestormMissionMap, OS_FSMAP);
			Tip(cx + 32.0f, y, cw - 64.0f, 100.0f, "Single-player skirmish computers remember seen attack habits across matches. Never used in campaign, network, or replays.");
			Row_Toggle(canvas, cx, y, cw, "Computers remember your habits", Options.RememberHabits, OS_REMEMBER_HABITS);
			Tip(cx + 32.0f, y, cw - 64.0f, 100.0f, "Computer commanders send occasional text-only taunts and callouts during skirmishes.");
			Row_Toggle(canvas, cx, y, cw, "AI text chatter", Options.AIChatter, OS_AI_CHATTER);

			y = Group(canvas, cx, y + OPTIONS_NEXT_GROUP, cw, "SAV", "SAVING", SHELL_BLUE, 2);
			Row_Toggle(canvas, cx, y, cw, "Auto-save", Options.AutoSave, OS_AUTOSAVE);
			snprintf(buffer, sizeof(buffer), "%d real min", Options.AutoSaveMinutes);
			Row_Cycler(canvas, cx, y, cw, "Auto-save every", buffer, OS_AUTOSAVE_MINUTES, Options.AutoSave);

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
			break;
		}

		case OPS_VIDEO: {
			int const pages = VIDEO_PAGES;
			VideoPage = std::clamp(VideoPage, 0, pages - 1);
			if (VideoPage == 0) {
				float y = Group(canvas, cx, SHELL_BODY_Y, cw, "DSP", "DISPLAY", SHELL_WHITE, 6);
				bool pending = !InGame && ModeIndex >= 0 && (Modes[ModeIndex * 2] != Options.ScreenWidth || Modes[ModeIndex * 2 + 1] != Options.ScreenHeight);
				if (InGame) {
					snprintf(buffer, sizeof(buffer), "%d " "\xC3\x97" " %d", Options.ScreenWidth, Options.ScreenHeight);
				} else if (ModeIndex >= 0) {
					snprintf(buffer, sizeof(buffer), "%d " "\xC3\x97" " %d%s", Modes[ModeIndex * 2], Modes[ModeIndex * 2 + 1], pending ? "  (PENDING)" : "");
				} else {
					snprintf(buffer, sizeof(buffer), "%d " "\xC3\x97" " %d", Options.ScreenWidth, Options.ScreenHeight);
				}
				float rowy = y;
				Row(canvas, cx, rowy, cw, InGame ? "Resolution (in menu)" : "Resolution");
				float applyw = 220.0f;
				Cycler(canvas, cx + 520.0f, rowy + 18.0f, cw - 520.0f - 32.0f - applyw - 16.0f, 64.0f, buffer, OP_SETTING, OS_RESOLUTION, !InGame && !Modes.empty());
				Button(canvas, cx + cw - 32.0f - applyw, rowy + 18.0f, applyw, 64.0f, "APPLY", OP_APPLY_MODE, 0, pending, pending);
				canvas.Fill(cx + 32.0f, rowy + 98.0f, cw - 64.0f, 2.0f, 0x15181C);
				y += 100.0f;
				Row_Toggle(canvas, cx, y, cw, "Fullscreen", Options.Fullscreen, OS_FULLSCREEN, "ON RESTART");
				Row_Toggle(canvas, cx, y, cw, "VSync", Options.VSync, OS_VSYNC);
				char const * filter = "Linear";
				if (Options.ScaleMode == VIDEO_SCALE_PIXELART) filter = "Pixel art";
				if (Options.ScaleMode == VIDEO_SCALE_NEAREST) filter = "Nearest";
				Row_Cycler(canvas, cx, y, cw, "Scale filter", filter, OS_SCALEMODE);
				Row_Toggle(canvas, cx, y, cw, "Integer scaling", Options.IntegerScaling, OS_INTEGER);
				Row_Toggle(canvas, cx, y, cw, "Stretch movies", Options.StretchMovies, OS_STRETCH);

				y = Group(canvas, cx, y + OPTIONS_NEXT_GROUP, cw, "SHD", "SHROUD", SHELL_BLUE, 3);
				float const feather = std::clamp(Options.ShroudFeatherWidth, MapBounds::SHROUD_FEATHER_MIN, MapBounds::SHROUD_FEATHER_MAX);
				snprintf(buffer, sizeof(buffer), "%.1f", feather);
				Row_Slider(canvas, cx, y, cw, "Soft edge width", (feather - MapBounds::SHROUD_FEATHER_MIN) / (MapBounds::SHROUD_FEATHER_MAX - MapBounds::SHROUD_FEATHER_MIN), OS_SHROUD_FEATHER, buffer);
				float const border = std::clamp(Options.ShroudBorderWidth, 0.0f, 5.0f);
				snprintf(buffer, sizeof(buffer), border <= 0.05f ? "Off" : "%.1f", border);
				Row_Slider(canvas, cx, y, cw, "Map border fade", border / 5.0f, OS_SHROUD_BORDER, buffer);
				float const haze = std::clamp(Options.ShroudHaze, 0.0f, 2.0f);
				snprintf(buffer, sizeof(buffer), "%.0f%%", haze * 100.0f);
				Row_Slider(canvas, cx, y, cw, "Shroud haze", haze / 2.0f, OS_SHROUD_HAZE, buffer);

				y = Group(canvas, c2, SHELL_BODY_Y, cw, "QLT", "WORLD AND EFFECTS", SHELL_BLUE, 14);
				char const * const detail[] = {"Low", "Medium", "High"};
				int level = std::clamp(Options.DetailLevel, 0, OptionsClass::MAX_DETAIL_SETTING - 1);
				Row_Slider(canvas, c2, y, cw, "Detail", level / (float)(OptionsClass::MAX_DETAIL_SETTING - 1), OS_DETAIL, detail[level]);
				Tip(c2 + 32.0f, y, cw - 64.0f, 100.0f, "Water, wet ground and ice mirror what stands behind them");
				Row_Toggle(canvas, c2, y, cw, "Water reflections", Options.Reflections, OS_REFLECTIONS);
				Tip(c2 + 32.0f, y, cw - 64.0f, 100.0f, WATER_DEPTH_TIP);
				Row_Toggle(canvas, c2, y, cw, "Water depth", Options.WaterDepth, OS_WATER_DEPTH);
				Tip(c2 + 32.0f, y, cw - 64.0f, 100.0f, "Directional sunlight shading and cast shadows on cliffs and structures");
				Row_Toggle(canvas, c2, y, cw, "Sun shading & shadows", Options.SunShading, OS_SUN_SHADING);
				float const sun_str = std::clamp(Options.SunShadingStrength, 0.0f, 2.0f);
				snprintf(buffer, sizeof(buffer), "%.0f%%", sun_str * 100.0f);
				Row_Slider(canvas, c2, y, cw, "Sun shading strength", sun_str / 2.0f, OS_SUN_SHADING_STRENGTH, buffer, Options.SunShading);
				Tip(c2 + 32.0f, y, cw - 64.0f, 100.0f, "Dust, spores, mist and flurries of the map's weather, and spray mist where waterfalls land");
				char const * const atmosphere[] = {"Off", "Light", "Varied", "Heavy"};
				Row_Cycler(canvas, c2, y, cw, "Weather", atmosphere[std::clamp(Options.AtmosphereMode, 0, 3)], OS_ATMOSPHERE);
				Tip(c2 + 32.0f, y, cw - 64.0f, 100.0f, SKY_CLOUDS_TIP);
				char const * const sky[] = {"Off", "Faint", "Light"};
				Row_Cycler(canvas, c2, y, cw, "Sky clouds", sky[std::clamp(Options.SkyClouds, 0, 2)], OS_SKY_CLOUDS);
				Row_Toggle(canvas, c2, y, cw, "Building lights at night", Options.BuildingNightLights, OS_NIGHT_LIGHTS);
				Tip(c2 + 32.0f, y, cw - 64.0f, 100.0f, "A soft glow on the ground from vehicle headlights at night");
				Row_Toggle(canvas, c2, y, cw, "Headlight beams", Options.HeadlightBeams, OS_HEADLIGHT_BEAMS);
				Tip(c2 + 32.0f, y, cw - 64.0f, 100.0f, "Subtle CRT scanlines, screen static and electrical hum while base power is low");
				Row_Toggle(canvas, c2, y, cw, "Low-power interference", Options.LowPowerInterference, OS_LOW_POWER_INTERFERENCE);
				Row_Toggle(canvas, c2, y, cw, "Blend ground tiles", Options.BlendGround, OS_BLEND_GROUND);
				Row_Toggle(canvas, c2, y, cw, "Ground variation", Options.GroundVariation, OS_GROUND_VARIATION);
				Tip(c2 + 32.0f, y, cw - 64.0f, 100.0f, "Grass in tufts with short blades that sway in the wind and flatten where units pass. Temperate maps, Modern HD");
				Row_Toggle(canvas, c2, y, cw, "Grass blades", Options.GrassBlades, OS_GRASS_BLADES);
				Tip(c2 + 32.0f, y, cw - 64.0f, 100.0f, "Draw ground-layer objects in isometric screen-depth order instead of list order");
				Row_Toggle(canvas, c2, y, cw, "Isometric depth sort", Options.IsoSort, OS_ISO_SORT);
			} else if (VideoPage == 2) {
				// The atmosphere of Temperate and Desert maps (atmosfeatures.h): one row per option, all on by default.
				int const air = 3;
				float y = Group(canvas, cx, SHELL_BODY_Y, cw, "AIR", "ATMOSPHERE: AIR", SHELL_BLUE, air);
				for (int i = 0; i < air; i++) {
					Tip(cx + 32.0f, y, cw - 64.0f, 100.0f, ATMOS_TIP[i]);
					Row_Toggle(canvas, cx, y, cw, ATMOS_LABEL[i], (Options.AtmosFeatures & AtmosFeatures::Bit(static_cast<AtmosFeatures::Option>(i))) != 0, OS_ATMOS_HAZE + i);
				}
				y = Group(canvas, c2, SHELL_BODY_Y, cw, "GND", "ATMOSPHERE: GROUND", SHELL_BLUE, AtmosFeatures::OPT_COUNT - air);
				for (int i = air; i < AtmosFeatures::OPT_COUNT; i++) {
					Tip(c2 + 32.0f, y, cw - 64.0f, 100.0f, ATMOS_TIP[i]);
					Row_Toggle(canvas, c2, y, cw, ATMOS_LABEL[i], (Options.AtmosFeatures & AtmosFeatures::Bit(static_cast<AtmosFeatures::Option>(i))) != 0, OS_ATMOS_HAZE + i);
				}
			} else {
				float y = Group(canvas, cx, SHELL_BODY_Y, cw, "ANI", "ANIMATION AND DESTRUCTION", SHELL_BLUE, 9);
				Row_Toggle(canvas, cx, y, cw, "Smooth animation", Options.SmoothStructureAnims, OS_SMOOTH_STRUCT);
				Row_Toggle(canvas, cx, y, cw, "Smooth vehicles", Options.VoxelSupersample, OS_VOXEL_SMOOTH);
				Row_Toggle(canvas, cx, y, cw, "Smooth turning", Options.SmoothTurning, OS_SMOOTH_TURNING);
				char const * const idle[] = {"Off", "Subtle", "All"};
				Row_Cycler(canvas, cx, y, cw, "Vehicle idle animations", idle[std::clamp(Options.VehicleIdleAnimations, 0, 2)], OS_IDLE_ANIM);
				Row_Toggle(canvas, cx, y, cw, "Damage detail", Options.DamageDetail, OS_DAMAGE_DETAIL);
				Tip(cx + 32.0f, y, cw - 64.0f, 100.0f, "A destroyed structure sinks into its footprint in a cloud of dust instead of vanishing");
				Row_Toggle(canvas, cx, y, cw, "Building collapse", Options.BuildingCollapse, OS_BUILDING_COLLAPSE);
				Tip(cx + 32.0f, y, cw - 64.0f, 100.0f, "How a destroyed structure breaks: Crush folds its walls floor by floor, Fall drops walls outward, Classic sinks it in slabs");
				char const * const collapse[] = {"Classic", "Crush", "Fall"};
				Row_Cycler(canvas, cx, y, cw, "Collapse style", collapse[std::clamp(Options.CollapseStyle, 0, 2)], OS_COLLAPSE_STYLE, Options.BuildingCollapse);
				Tip(cx + 32.0f, y, cw - 64.0f, 100.0f, "Destroyed vehicles heave, blow off turrets and scrap, or spark and buckle instead of vanishing");
				Row_Toggle(canvas, cx, y, cw, "Vehicle destruction", Options.VehicleDestruction, OS_VEHICLE_DESTRUCTION);
				Tip(cx + 32.0f, y, cw - 64.0f, 100.0f, "Sparks and electric arcs fly off vehicles and structures hit by lasers, railguns and cannons");
				char const * const sparks[] = {"Off", "Normal", "Strong"};
				Row_Cycler(canvas, cx, y, cw, "Impact sparks", sparks[std::clamp(Options.ImpactSparks, 0, 2)], OS_IMPACT_SPARKS);

				y = Group(canvas, cx, y + OPTIONS_NEXT_GROUP, cw, "LMP", "LIGHTS AND STRUCTURES", SHELL_BLUE, 3);
				Tip(cx + 32.0f, y, cw - 64.0f, 100.0f, "Color of lamp post light pools in GPU view. Default uses each lamp post's own color");
				Row_Cycler(canvas, cx, y, cw, "Lamp post color", LampPost::Option_Name(Options.LampPostColor), OS_LAMP_COLOR);
				Tip(cx + 32.0f, y, cw - 64.0f, 100.0f, "Idle Nod laser turrets lower into their base and rise when an enemy comes near. Looks only: they fire as before");
				Row_Toggle(canvas, cx, y, cw, "Sinking laser turrets", Options.SinkingLaserTurrets, OS_SINKING_TURRETS);
				Tip(cx + 32.0f, y, cw - 64.0f, 100.0f, "Soft darkening of the ground at cliff bases, walls and structures");
				char const * const contact[] = {"Off", "Low", "High"};
				Row_Cycler(canvas, cx, y, cw, "Contact shadows", contact[std::clamp(Options.ContactShadows, 0, 2)], OS_CONTACT_SHADOWS);

				y = Group(canvas, c2, SHELL_BODY_Y, cw, "VIS", "VISIBILITY AND PERFORMANCE", SHELL_GREEN, 2);
				Row_Toggle(canvas, c2, y, cw, "Show hidden objects", Options.ShowHiddenObjects, OS_HIDDEN_OBJECTS);
				if (Options.RenderFPS <= 0) {
					strcpy(buffer, "Monitor");
				} else {
					snprintf(buffer, sizeof(buffer), "%d FPS", Options.RenderFPS);
				}
				Row_Cycler(canvas, c2, y, cw, "Frame rate cap", buffer, OS_RENDER_FPS);

				// HDR10 output: the rows say what the game is sending and what Windows reports for the display.
				VideoHdrStatus const hdr = Video_Hdr_Status();
				y = Group(canvas, c2, y + OPTIONS_NEXT_GROUP, cw, "HDR", "HIGH DYNAMIC RANGE", SHELL_AMBER, 3);
				char const * const hdr_modes[] = {"Auto", "On", "Off"};
				if (!hdr.Available) {
					snprintf(buffer, sizeof(buffer), "%s (not with this renderer)", hdr_modes[std::clamp(Options.HdrOutput, 0, 2)]);
				} else {
					snprintf(buffer, sizeof(buffer), "%s (%s)", hdr_modes[std::clamp(Options.HdrOutput, 0, 2)], hdr.Active ? "HDR10" : "SDR");
				}
				Tip(c2 + 32.0f, y, cw - 64.0f, 100.0f, "HDR10 output. Auto follows Windows' HDR setting for this display. Off sends SDR, which Windows shows at its own SDR content brightness");
				Row_Cycler(canvas, c2, y, cw, "HDR output", buffer, OS_HDR_OUTPUT, hdr.Available);
				if (Options.HdrPaperWhite > 0) {
					snprintf(buffer, sizeof(buffer), "%d nits", Options.HdrPaperWhite);
				} else if (hdr.SystemWhite > 0.0f) {
					snprintf(buffer, sizeof(buffer), "Windows (%.0f nits)", hdr.SystemWhite);
				} else {
					strcpy(buffer, "Windows");
				}
				Tip(c2 + 32.0f, y, cw - 64.0f, 100.0f, "Brightness of white in HDR10. The interface is always shown at this level");
				Row_Cycler(canvas, c2, y, cw, "Paper white", buffer, OS_HDR_PAPER_WHITE, hdr.Active);
				if (Options.HdrPeakBrightness < 0) {
					strcpy(buffer, "Off");
				} else if (Options.HdrPeakBrightness > 0) {
					snprintf(buffer, sizeof(buffer), "%d nits", Options.HdrPeakBrightness);
				} else if (hdr.DisplayPeak > 0.0f) {
					snprintf(buffer, sizeof(buffer), "Display (%.0f nits)", hdr.DisplayPeak);
				} else {
					strcpy(buffer, "Display");
				}
				Tip(c2 + 32.0f, y, cw - 64.0f, 100.0f, "Default Display: bright world pixels (snow, pale ground, glows) rise to this. Off keeps the SDR look");
				Row_Cycler(canvas, c2, y, cw, "Peak brightness", buffer, OS_HDR_PEAK, hdr.Active);
			}
			snprintf(buffer, sizeof(buffer), "PAGE %d / %d", VideoPage + 1, pages);
			Button(canvas, SHELL_MARGIN + 440.0f + 24.0f, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, buffer, OP_VIDEO_PAGE, 0, false);
			break;
		}

		case OPS_AUDIO: {
			bool audio = Audio_Available();
			float y = Group(canvas, cx, SHELL_BODY_Y, cw, "LVL", "LEVELS", SHELL_AMBER, 4);
			int music = (int)std::lround(Options.ScoreVolume * 10.0f);
			int sound = (int)std::lround(Options.SoundVolume * 10.0f);
			int voice = (int)std::lround(Options.VoiceVolume * 10.0f);
			snprintf(buffer, sizeof(buffer), "%d%%", music * 10);
			Row_Slider(canvas, cx, y, cw, "Music", music / 10.0f, OS_MUSIC, audio ? buffer : "NO DEVICE", audio);
			snprintf(buffer, sizeof(buffer), "%d%%", sound * 10);
			Row_Slider(canvas, cx, y, cw, "Effects", sound / 10.0f, OS_SOUND, audio ? buffer : "NO DEVICE", audio);
			snprintf(buffer, sizeof(buffer), "%d%%", voice * 10);
			Row_Slider(canvas, cx, y, cw, "EVA and units", voice / 10.0f, OS_VOICE, audio ? buffer : "NO DEVICE", audio);
			snprintf(buffer, sizeof(buffer), "%d%%", (int)std::lround(Options.EffectsIncome * 100.0f));
			Row_Slider(canvas, cx, y, cw, "Income tick", Options.EffectsIncome, OS_FX_INCOME, audio ? buffer : "NO DEVICE", audio);

			// Levels of the game's own world sounds by kind, on top of the Effects level.
			y = Group(canvas, cx, y + OPTIONS_NEXT_GROUP, cw, "MIX", "EFFECTS MIX", SHELL_BLUE, 3);
			struct { char const * Label; int Setting; } const mix_rows[] = {
				{"Weapons", OS_FX_WEAPONS}, {"Explosions and impacts", OS_FX_EXPLOSIONS}, {"Other effects", OS_FX_OTHER}
			};
			for (auto const & row : mix_rows) {
				float const value = *Ambient_Setting(row.Setting);
				snprintf(buffer, sizeof(buffer), "%d%%", (int)std::lround(value * 100.0f));
				Row_Slider(canvas, cx, y, cw, row.Label, value, row.Setting, audio ? buffer : "NO DEVICE", audio);
			}

			// Seven rows of 72 end at 1906 of the 1920 the column may use (LEVELS 340-834, MIX 874-1268, VOX 1308-1906).
			float const vox_row = 72.0f;
			y = Group(canvas, cx, y + OPTIONS_NEXT_GROUP, cw, "VOX", "VOICES", SHELL_AMBER, 7, vox_row);
			Row_Toggle(canvas, cx, y, cw, "New announcer lines", Options.IsExtendedAnnouncer, OS_ANNOUNCER, nullptr, audio, vox_row);
			Tip(cx + 32.0f, y, cw - 64.0f, vox_row, "Music, effects and ambience dip while EVA or CABAL is heard; game sound dips during transmissions and radar movies");
			Row_Toggle(canvas, cx, y, cw, "Duck for announcer", Options.IsAnnouncerDuck, OS_ANNOUNCER_DUCK, nullptr, audio, vox_row);
			float const duck = std::clamp(Options.AnnouncerDuckAmount, 0.0f, 1.0f);
			snprintf(buffer, sizeof(buffer), duck <= 0.0f ? "NONE" : "%.1f DB", duck * AnnounceDuck::Tuning().DepthDb);
			Tip(cx + 32.0f, y, cw - 64.0f, vox_row, "How far the sound dips under EVA or CABAL, and during transmissions and radar movies");
			Row_Slider(canvas, cx, y, cw, "Duck amount", duck, OS_ANNOUNCER_DUCK_AMOUNT, audio ? buffer : "NO DEVICE", audio && Options.IsAnnouncerDuck, vox_row);
			Row_Toggle(canvas, cx, y, cw, "Extended unit voices", Options.IsExtendedUnitVoices, OS_UNIT_VOICES, nullptr, audio, vox_row);
			Row_Toggle(canvas, cx, y, cw, "Idle chatter", Options.IsIdleChatter, OS_IDLE_CHATTER, nullptr, audio, vox_row);
			snprintf(buffer, sizeof(buffer), "%d%%", (int)std::lround(Options.ChatterVolume * 100.0f));
			Row_Slider(canvas, cx, y, cw, "Chatter level", Options.ChatterVolume, OS_CHATTER_LEVEL, audio ? buffer : "NO DEVICE", audio && (Options.IsExtendedUnitVoices || Options.IsIdleChatter), vox_row);
			Row_Toggle(canvas, cx, y, cw, "Building select sounds", Options.IsBuildingSelectSounds, OS_BUILDING_SELECT, nullptr, audio, vox_row);

			y = Group(canvas, c2, SHELL_BODY_Y, cw, "MUS", "MUSIC", SHELL_GREEN, 7);
			Draw_Player_Bar(canvas, c2 + 16.0f, y + 8.0f, cw - 32.0f, 184.0f, true);
			y += 200.0f;
			Row_Toggle(canvas, c2, y, cw, "Shuffle", Options.IsScoreShuffle, OS_SHUFFLE, nullptr, audio);
			Row_Cycler(canvas, c2, y, cw, "Repeat", Repeat_Mode_Name(Options.ScoreRepeatMode), OS_REPEAT, audio);
			Row_Toggle(canvas, c2, y, cw, "Fade between tracks", Options.IsScoreFade, OS_FADE, nullptr, audio);
			Row_Toggle(canvas, c2, y, cw, "Ion storm interference", Options.IsIonStormRadio, OS_ION_RADIO, nullptr, audio);
			Row(canvas, c2, y, cw, "Playlist");
			snprintf(buffer, sizeof(buffer), "%d / %d active", (int)Tracks.size(), (int)AllTracks.size());
			canvas.Text(c2 + cw - 244.0f, y + 32.0f, buffer, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.06f);
			Button(canvas, c2 + cw - 32.0f - 190.0f, y + 18.0f, 190.0f, 64.0f, "EDIT", OP_PLAYLIST_OPEN, 0, false);
			y += 100.0f;

			// Eight rows of 78 end at 1892 of the 1920 the column may use (MUSIC 340-1134, AMB 1174-1892).
			float const amb_y = y + OPTIONS_NEXT_GROUP;
			float const amb_row = 78.0f;
			y = Group(canvas, c2, amb_y, cw, "AMB", "AMBIENT", SHELL_BLUE, 8, amb_row);
			Row_Toggle(canvas, c2, y, cw, "Ambient sounds", Options.IsAmbient, OS_AMBIENT, nullptr, audio, amb_row);
			struct { char const * Label; int Setting; } const ambient_rows[] = {
				{"Overall level", OS_AMBIENTLEVEL}, {"Vehicles", OS_AMB_VEHICLES}, {"Infantry", OS_AMB_INFANTRY},
				{"Aircraft", OS_AMB_AIRCRAFT}, {"Weather and events", OS_AMB_WEATHER}, {"Base", OS_AMB_BASE},
				{"Environment", OS_AMB_ENVIRONMENT}
			};
			for (auto const & row : ambient_rows) {
				float const value = *Ambient_Setting(row.Setting);
				snprintf(buffer, sizeof(buffer), "%d%%", (int)std::lround(value * 100.0f));
				Row_Slider(canvas, c2, y, cw, row.Label, value, row.Setting, audio ? buffer : "NO DEVICE", audio && Options.IsAmbient, amb_row);
			}
			break;
		}

		case OPS_INTERFACE: {
			char buffer[32];
			float y = Group(canvas, cx, SHELL_BODY_Y, cw, "HUD", "TEXT AND HINTS", SHELL_AMBER, 7);
			Row_Toggle(canvas, cx, y, cw, "Sidebar captions", Options.SidebarCameoText, OS_CAMEOTEXT);
			Row_Toggle(canvas, cx, y, cw, "Tooltips", Options.ToolTips, OS_TOOLTIPS);
			Row_Toggle(canvas, cx, y, cw, "Show shortcut hints", Options.ShowKeyHints, OS_KEYHINTS);
			Tip(cx + 32.0f, y, cw - 64.0f, 100.0f, "Side: the HUD in your side's colours. House: its accent in your house colour.");
			Row_Cycler(canvas, cx, y, cw, "HUD colours", AccessOptions.HudHouseColour ? "House" : "Side", OS_ACCESS_HUDCOLOUR);
			Row_Toggle(canvas, cx, y, cw, "House-colour logos", AccessOptions.HouseLogos, OS_ACCESS_HOUSELOGOS);
			snprintf(buffer, sizeof(buffer), "%d%%", std::clamp(AccessOptions.HudPopupBackground, 0, 100));
			Tip(cx + 32.0f, y, cw - 64.0f, 100.0f, "Opacity of the dark backdrop behind in-game chat messages and superweapon timers (0% off to 100% solid).");
			Row_Slider(canvas, cx, y, cw, "Pop-up background", std::clamp(AccessOptions.HudPopupBackground, 0, 100) / 100.0f, OS_ACCESS_POPUP_BG, buffer);
			Tip(cx + 32.0f, y, cw - 64.0f, 100.0f, "Draws the main menu and the World Domination Tour on the GPU holotable. Off: the flat menu of 26.12.13.");
			Row_Toggle(canvas, cx, y, cw, "Holotable menu", Options.HoloShell, OS_HOLOSHELL);

			y = Group(canvas, c2, SHELL_BODY_Y, cw, "UNT", "UNITS", SHELL_GREEN, 6);
			char const * const bars[] = {"Default", "Damaged", "All visible"};
			Row_Cycler(canvas, c2, y, cw, "Health bars", bars[std::clamp(AccessOptions.HealthBars, 0, 2)], OS_ACCESS_HEALTHBARS);
			// Health bars at Damaged or All visible already shows these bars, whatever the toggle holds.
			bool const covered = AccessOptions.HealthBars >= ACCESS_BARS_DAMAGED;
			Row_Toggle(canvas, c2, y, cw, "Damaged unit health bars", Options.DamagedHealthBars || covered, OS_DAMAGEBARS, nullptr, !covered);
			Row_Toggle(canvas, c2, y, cw, "HD unit indicators", Options.HdUnitIndicators, OS_HDINDICATORS);
			Row_Toggle(canvas, c2, y, cw, "Target lines", Options.ActionLines, OS_ACTIONLINES);
			Tip(c2 + 32.0f, y, cw - 64.0f, 100.0f, "Draw the brief red targeting laser from equipped units such as Titans when firing");
			Row_Toggle(canvas, c2, y, cw, "Targeting lasers", Options.TargetLasers, OS_TARGETLASERS);
			Row_Toggle(canvas, c2, y, cw, "Box select skips harvesters", Options.BoxSelectSkipsHarvesters, OS_BOX_HARVESTERS);
			break;
		}

		case OPS_CONTROLS: {
			float y = Group(canvas, cx, SHELL_BODY_Y, cw, "KEY", "KEYBOARD", SHELL_BLUE, 3);
			Row(canvas, cx, y, cw, "Hotkeys");
			Button(canvas, cx + cw - 32.0f - 360.0f, y + 18.0f, 360.0f, 64.0f, "EDIT", OP_HOTKEYS, 0, false);
			y += 100.0f;
			Row_Toggle(canvas, cx, y, cw, "Build grid keys", AccessOptions.HudGridKeys, OS_ACCESS_GRIDKEYS);
			Tip(cx + 32.0f, y, cw - 64.0f, 100.0f, HOLD_KEYBOARD_TIP);
			Row_Toggle(canvas, cx, y, cw, "Hold the keyboard", Options.HoldKeyboard, OS_HOLD_KEYBOARD);

			y = Group(canvas, c2, SHELL_BODY_Y, cw, "MSE", "MOUSE", SHELL_GREEN, 8);
			Row_Cycler(canvas, c2, y, cw, "Click scheme", Options.ClickScheme == OptionsClass::CLICK_SCHEME_MODERN ? "Modern" : "Classic", OS_CLICKSCHEME);
			Tip(c2 + 32.0f, y, cw - 64.0f, 100.0f, "Hold the order button to see where the group will go");
			Row_Toggle(canvas, c2, y, cw, "Move preview", Options.MovePreview, OS_MOVE_PREVIEW);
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
			if (pages > 1) {
				snprintf(buffer, sizeof(buffer), "PAGE %d / %d", AccessPage + 1, pages);
				Button(canvas, SHELL_MARGIN + 440.0f + 24.0f, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, buffer, OP_ACCESS_PAGE, 0, false);
			}
			break;
		}

		case OPS_ONLINE: {
			// The same settings as the lobbies' own settings windows.
			CnCNetSettingsType & net = CnCNet_Settings();
			std::vector<CnCNetToggleType> const & toggles = CnCNet_Toggles();
			int online = 0;
			int lobby = 0;
			// Discord has its own dedicated panel below on this page.
			auto discord_row = [](CnCNetToggleType const & toggle) {
				return(toggle.Value == &CnCNetSettingsType::DiscordStatus || toggle.Value == &CnCNetSettingsType::DiscordInvites);
			};
			for (CnCNetToggleType const & toggle : toggles) if (!discord_row(toggle)) (toggle.Lobby ? lobby : online)++;

			float y = Group(canvas, cx, SHELL_BODY_Y, cw, "CNC", "CNCNET", SHELL_GREEN, online + 3);
			for (int index = 0; index < (int)toggles.size(); index++) {
				if (toggles[index].Lobby || discord_row(toggles[index])) continue;
				Row(canvas, cx, y, cw, toggles[index].Label);
				Toggle(canvas, cx + cw - 32.0f - 96.0f, y + 26.0f, net.*(toggles[index].Value), OP_NET_TOGGLE, index, toggles[index].Available);
				canvas.Fill(cx + 32.0f, y + 98.0f, cw - 64.0f, 2.0f, 0x15181C);
				y += 100.0f;
			}
			char const * const modes[2] = {"Closest relay", "A relay I choose"};
			Row_Cycler(canvas, cx, y, cw, "Relay for games I host", modes[net.RelayMode != 0 ? 1 : 0], OS_NET_RELAYMODE);
			Row(canvas, cx, y, cw, "Chosen relay");
			std::string relay = net.Relay.empty() ? std::string("Not set") : net.Relay;
			canvas.Text(cx + cw - 32.0f, y + 32.0f, relay.c_str(), SHELL_FONT_MONO, 22.0f, net.Relay.empty() ? SHELL_MUTED : SHELL_SOFT, SHELL_ALIGN_RIGHT, 0.06f);
			Tip(cx + 32.0f, y, cw - 64.0f, 100.0f, "Pick a relay in the CnCNet lobby's settings");
			y += 100.0f;
			char const * const protocols[2] = {"V3 static", "V2 legacy"};
			Row_Cycler(canvas, cx, y, cw, "Relay protocol", protocols[net.RelayVersion == 2 ? 1 : 0], OS_NET_PROTOCOL);

			// Other games' rooms, listed beside this game's.
			std::vector<CnCNetOtherGameType> const & games = CnCNet_Other_Games();
			int gamerows = ((int)games.size() + 2) / 2;
			float gy = y + OPTIONS_NEXT_GROUP;
			Panel(canvas, cx, gy, cw, 70.0f + 40.0f + gamerows * 76.0f);
			y = Panel_Head(canvas, cx, gy, cw, "GMS", "SHOW GAME ROOMS FROM", SHELL_AMBER) + 24.0f;
			float colw = (cw - 64.0f) / 2.0f;
			Checkbox(canvas, cx + 32.0f, y, colw - 20.0f, "Tiberian Sun", true, OP_NET_GAME, -1);
			for (int index = 0; index < (int)games.size(); index++) {
				int slot = index + 1;
				Checkbox(canvas, cx + 32.0f + (slot % 2) * colw, y + (slot / 2) * 76.0f, colw - 20.0f, games[index].Name, net.Shows_Game(games[index].Code), OP_NET_GAME, index);
			}

			float const lby_row = 80.0f;
			y = Group(canvas, c2, SHELL_BODY_Y, cw, "LBY", "LOBBIES", SHELL_BLUE, lobby + 1, lby_row);
			for (int index = 0; index < (int)toggles.size(); index++) {
				if (!toggles[index].Lobby) continue;
				canvas.Text(c2 + 32.0f, y + (lby_row - 30.0f) * 0.5f, toggles[index].Label, SHELL_FONT_BODY, 30.0f, SHELL_WHITE);
				Toggle(canvas, c2 + cw - 32.0f - 96.0f, y + (lby_row - 48.0f) * 0.5f, net.*(toggles[index].Value), OP_NET_TOGGLE, index, toggles[index].Available);
				canvas.Fill(c2 + 32.0f, y + lby_row - 2.0f, cw - 64.0f, 2.0f, 0x15181C);
				y += lby_row;
			}
			Row_Cycler(canvas, c2, y, cw, "Private messages from", CnCNet_Message_Rule(net.AllowMessages), OS_NET_MESSAGES, true, lby_row);

			y = Group(canvas, c2, y + OPTIONS_NEXT_GROUP, cw, "LAN", "LOCAL NETWORK", SHELL_AMBER, 3);
			Row_Edit(canvas, c2, y, cw, "Your name", 1, Session.Handle);
			Row_Edit(canvas, c2, y, cw, "Lobby port (UDP)", 2, std::to_string(net.LanLobbyPort));
			Row_Edit(canvas, c2, y, cw, "Match port (UDP)", 3, std::to_string(net.LanGamePort));

			// The whole game's Discord switches and Social SDK account link ([Discord], mirrored to [CnCNet]; discordrpc.h).
			DiscordSettingsType const & discord = Discord_Settings();
			bool const bridge = DiscordSocial::Bridge_Installed();
			char const * const hostile = Overlay_Hostile_Compat_Layer();
			int const dsc_rows = 2 + (bridge ? 2 : 0) + (hostile != nullptr ? 1 : 0);
			float const dsc_row = (hostile != nullptr) ? 92.0f : 100.0f;
			y = Group(canvas, c2, y + OPTIONS_NEXT_GROUP, cw, "DSC", "DISCORD", SHELL_BLUE, dsc_rows, dsc_row);
			Tip(c2 + 32.0f, y, cw - 64.0f, dsc_row, "Shows what you are playing on your Discord profile, in every mode. Discord's overlay is switched on in Discord's own settings");
			Row_Toggle(canvas, c2, y, cw, "Discord status", discord.Status && Discord_Available, OS_DISCORD_STATUS, nullptr, Discord_Available, dsc_row);
			Tip(c2 + 32.0f, y, cw - 64.0f, dsc_row, "Lets Discord friends join your online or local network room from your profile. Needs Discord status");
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
				Tip(c2 + 32.0f, y, cw - 520.0f, dsc_row, "Connect your Discord account to invite Discord friends in rooms, sync room chat, and use Discord matchmaking");
				char const * btn_text = busy ? "CONNECTING" ELLIPSIS : (auth.Connected ? "DISCONNECT" : "CONNECT DISCORD");
				bool const btn_enabled = !busy && (auth.Connected || (discord.Status && Discord_Available));
				Button(canvas, c2 + cw - 32.0f - 440.0f, y + (dsc_row - 64.0f) * 0.5f, 440.0f, 64.0f, btn_text, OP_DISCORD_AUTH, auth.Connected ? 0 : 1, !auth.Connected && !busy, btn_enabled);
				canvas.Fill(c2 + 32.0f, y + dsc_row - 2.0f, cw - 64.0f, 2.0f, 0x15181C);
				y += dsc_row;

				std::string const status_line = auth.Status_Line(true);
				unsigned const status_color = (!auth.LastError.empty() || auth.Status == DiscordSocialLogic::AuthStateType::Error)
					? SHELL_RED : (auth.Connected ? SHELL_GREEN : SHELL_MUTED);
				canvas.Text(c2 + 32.0f, y + 16.0f, "SOCIAL SDK", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
				Fit_Line(canvas, c2 + 32.0f, y + 46.0f, cw - 64.0f, status_line.c_str(), SHELL_FONT_BODY, 24.0f, status_color);
				if (!auth.LastError.empty()) {
					Tip(c2 + 32.0f, y, cw - 64.0f, dsc_row, auth.LastError.c_str());
				}
				canvas.Fill(c2 + 32.0f, y + dsc_row - 2.0f, cw - 64.0f, 2.0f, 0x15181C);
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
				Tip(c2 + 32.0f, y, cw - 64.0f, dsc_row, "Windows compatibility shims such as 16-bit color or Run as Administrator prevent Discord's overlay from attaching to Game.exe");
				canvas.Fill(c2 + 32.0f, y + dsc_row - 2.0f, cw - 64.0f, 2.0f, 0x15181C);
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
			float const light_row = 76.0f;
			float y = Group(canvas, cx, SHELL_BODY_Y, cw, "LGT", "LIGHT AND SHADING", SHELL_AMBER, (int)std::size(light_rows), light_row);
			for (int group : light_rows) look_row(cx, y, group, light_row);

			y = Group(canvas, cx, y + OPTIONS_NEXT_GROUP, cw, "DBG", "TOOLS", SHELL_WHITE, 4);
			Row_Toggle(canvas, cx, y, cw, "Frame stats overlay", DevOptions.FrameStats, OS_DEV_STATS);
			Row_Toggle(canvas, cx, y, cw, "Log stuck infantry animations", DevOptions.InfantryAnimLog, OS_DEV_ANIMLOG, "Log");
			Row_Toggle(canvas, cx, y, cw, "HTOL demo", DevOptions.HtolDemo, OS_DEV_HTOL);
			Row(canvas, cx, y, cw, "Every scale to 100%");
			Button(canvas, cx + cw - 32.0f - 360.0f, y + 18.0f, 360.0f, 64.0f, "RESET ALL", OP_SETTING, OS_DEV_RESET, false);
			canvas.Fill(cx + 32.0f, y + 98.0f, cw - 64.0f, 2.0f, 0x15181C);
			y += 100.0f;

			y = Group(canvas, c2, SHELL_BODY_Y, cw, "FX", "EFFECTS", SHELL_BLUE, (int)std::size(effect_rows), 94.0f);
			for (int group : effect_rows) look_row(c2, y, group, 94.0f);

			float const ben_y = y + OPTIONS_NEXT_GROUP;
			y = Group(canvas, c2, ben_y, cw, "BEN", "TEST & NET BENCHMARK", SHELL_GREEN, 2);
			Row_Cycler(canvas, c2, y, cw, "Net profile", DevSuite::Profile_Label(DevOptions.NetBenchProfile), OS_DEV_BENCH_PROFILE);
			Row(canvas, c2, y, cw, DevBenchHasReport ? "Suite & net bench (ready)" : "In-process suite & net bench");
			if (DevBenchHasReport) {
				Button(canvas, c2 + cw - 32.0f - 260.0f - 16.0f - 260.0f, y + 18.0f, 260.0f, 64.0f, "VIEW REPORT", OP_DEV_BENCH_VIEW, 0, false);
				Button(canvas, c2 + cw - 32.0f - 260.0f, y + 18.0f, 260.0f, 64.0f, "RUN SUITE", OP_SETTING, OS_DEV_BENCH_RUN, true);
			} else {
				Button(canvas, c2 + cw - 32.0f - 360.0f, y + 18.0f, 360.0f, 64.0f, "RUN SUITE", OP_SETTING, OS_DEV_BENCH_RUN, true);
			}
			canvas.Fill(c2 + 32.0f, y + 98.0f, cw - 64.0f, 2.0f, 0x15181C);
			y += 100.0f;
			Tip(c2, ben_y, cw, 294.0f, "Runs deterministic subsystem checks and lockstep UDP/ping simulation; writes Debug\\DEVBENCH_REPORT.TXT");
			Render_Dev_Page_Button(canvas);
			break;
		}
	}

	Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, "BACK", OP_BACK, 0, false);
	if (!Status.empty()) {
		canvas.Text(SHELL_MARGIN + SHELL_CONTENT_W, SHELL_FOOT_Y + 38.0f, Status.c_str(), SHELL_FONT_MONO, 26.0f, SHELL_RED, SHELL_ALIGN_RIGHT, 0.12f);
	}

	if (PlaylistOpen) {
		Darken_Page(canvas, 170);
		float bw = 1860.0f;
		float bh = 1120.0f;
		float bx = (SHELL_DESIGN_WIDTH - bw) / 2.0f;
		float by = (SHELL_DESIGN_HEIGHT - bh) / 2.0f;
		Hit(0.0f, 0.0f, (float)SHELL_DESIGN_WIDTH, (float)SHELL_DESIGN_HEIGHT, -2, 0);
		Modal_Backing(canvas, bx, by, bw, bh);
		Panel(canvas, bx, by, bw, bh);
		Panel_Head(canvas, bx, by, bw, "MUS", "MUSIC PLAYLIST", SHELL_GREEN);

		static char const * const filters[] = {"ALL", "TS", "REN", "TD", "RA", "FKTS"};
		static unsigned const filter_colors[] = {
			SHELL_WHITE,
			SHELL_GREEN,
			SHELL_AMBER,
			SHELL_BLUE,
			SHELL_RED,
			0xC084FC,
		};
		float fx = bx + 32.0f;
		float fy = by + 94.0f;
		for (int f = 0; f < 6; f++) {
			float fw = 112.0f;
			bool active = (PlaylistFilter == f);
			bool hover = Is_Hover(OP_PLAYLIST_FILTER, f);
			unsigned accent = filter_colors[f];
			canvas.Fill(fx, fy, fw, 52.0f, active ? accent : (hover ? SHELL_PANEL2 : SHELL_PANEL));
			canvas.Frame(fx, fy, fw, 52.0f, 2.0f, active ? accent : (hover ? SHELL_SOFT : SHELL_RULE));
			if (!active) {
				canvas.Fill(fx, fy + 48.0f, fw, 4.0f, accent);
			}
			canvas.Text(fx + fw / 2.0f, fy + 13.0f, filters[f], SHELL_FONT_DISPLAY, 22.0f, active ? SHELL_BLACK : SHELL_WHITE, SHELL_ALIGN_CENTER, 0.1f);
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
		canvas.Text(bx + bw - 252.0f, fy + 16.0f, "ALL", SHELL_FONT_MONO, 22.0f, SHELL_SOFT, SHELL_ALIGN_RIGHT, 0.1f);
		Toggle(canvas, bx + bw - 32.0f - 96.0f, fy + 2.0f, all_filtered_on, OP_PLAYLIST_ALL, all_filtered_on ? 0 : 1, !filtered_tracks.empty());

		Draw_Player_Bar(canvas, bx + 32.0f, by + 162.0f, bw - 64.0f, 86.0f, false);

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

		float heady = by + 266.0f;
		canvas.Text(col_title_x, heady, "TRACK", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
		canvas.Text(col_artist_x, heady, "ARTIST(S)", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
		canvas.Text(col_audio_x, heady, "AUDIO", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
		canvas.Text(col_tag_x, heady, "TAG", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.12f);
		canvas.Text(col_time_x, heady, "TIME", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.12f);
		canvas.Text(toggle_x + 48.0f, heady, "PLAYLIST", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.12f);
		canvas.Fill(row_left, heady + 28.0f, roww, 2.0f, SHELL_RULE);

		float listy = heady + 36.0f;
		float listh = bh - (listy - by) - 116.0f;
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
		static unsigned const section_colors[] = {
			SHELL_GREEN,
			SHELL_AMBER,
			SHELL_BLUE,
			SHELL_RED,
			0xC084FC,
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
				canvas.Fill(row_left, ry + 12.0f, 6.0f, rowh - 24.0f, section_colors[item.Category]);
				canvas.Text(row_left + 18.0f, ry + 17.0f, section_titles[item.Category], SHELL_FONT_MONO, 24.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.12f);
				snprintf(buffer, sizeof(buffer), "%d / %d ACTIVE", cat_active, cat_total);
				canvas.Text(row_left + roww - 16.0f, ry + 19.0f, buffer, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.08f);
				canvas.Fill(row_left, ry + rowh - 4.0f, roww, 2.0f, SHELL_RULE);
				continue;
			}

			ThemeType theme = item.Theme;
			bool on = Theme.Is_Enabled(theme);
			bool is_playing = (theme == playing_row);
			canvas.Fill(row_left, ry, roww, rowh - 4.0f, is_playing ? SHELL_PANEL2 : SHELL_PANEL);
			if (is_playing) {
				canvas.Fill(row_left, ry, 6.0f, rowh - 4.0f, SHELL_GREEN);
			}

			std::string tag;
			std::string title = Format_Playlist_Title(theme, tag);
			Marquee(canvas, col_title_x, ry + 16.0f, col_title_w, title.c_str(), SHELL_FONT_BODY, 25.0f, on ? SHELL_WHITE : SHELL_MUTED);
			Marquee(canvas, col_artist_x, ry + 18.0f, col_artist_w, Playlist_Artist(theme), SHELL_FONT_BODY, 22.0f, on ? SHELL_SOFT : SHELL_MUTED);

			int ch = Theme.Track_Channels(theme);
			char const * ch_str = (ch == 2) ? "STEREO" : (ch == 1 ? "MONO" : "--");
			unsigned ch_col = (ch == 2) ? (on ? SHELL_AMBER : SHELL_MUTED) : (ch == 1 ? (on ? SHELL_SOFT : SHELL_MUTED) : SHELL_MUTED);
			canvas.Text(col_audio_x, ry + 20.0f, ch_str, SHELL_FONT_MONO, 19.0f, ch_col, SHELL_ALIGN_LEFT, 0.08f);

			if (is_playing) {
				canvas.Text(col_tag_x, ry + 20.0f, "PLAYING", SHELL_FONT_MONO, 19.0f, SHELL_GREEN, SHELL_ALIGN_LEFT, 0.08f);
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

			Hit(row_left, ry, (toggle_x - 104.0f) - row_left, rowh - 4.0f, OP_PLAYLIST_PLAY, theme, SHELL_HIT_BUTTON);
			Tip(row_left, ry, (toggle_x - 104.0f) - row_left, rowh - 4.0f, "Click to preview the track");
			Toggle(canvas, toggle_x, ry + 8.0f, on, OP_PLAYLIST_TOGGLE, theme, true);
		}

		if (max_scroll > 0) {
			float sb_x = bx + bw - 38.0f;
			float sb_h = PlaylistRows * rowh - 4.0f;
			canvas.Fill(sb_x, listy, 10.0f, sb_h, SHELL_RULE);
			float thumb_h = std::max(44.0f, sb_h * (PlaylistRows / (float)rows.size()));
			float thumb_y = listy + (sb_h - thumb_h) * (PlaylistScroll / (float)max_scroll);
			canvas.Fill(sb_x, thumb_y, 10.0f, thumb_h, Is_Hover_Id(OP_PLAYLIST_SCROLL) ? SHELL_WHITE : SHELL_GREEN);
			Hit(sb_x - 14.0f, listy, 36.0f, sb_h, OP_PLAYLIST_SCROLL, 0, SHELL_HIT_DRAG);
		}

		snprintf(buffer, sizeof(buffer), "%d / %d TRACKS ACTIVE", (int)Tracks.size(), (int)AllTracks.size());
		canvas.Text(bx + 36.0f, by + bh - 74.0f, buffer, SHELL_FONT_MONO, 21.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.08f);
		Button(canvas, bx + bw - 32.0f - 280.0f, by + bh - 92.0f, 280.0f, 68.0f, "CLOSE", OP_PLAYLIST_CLOSE, 0, true);
	}

	if (DevBenchOpen && DevBenchHasReport) {
		Darken_Page(canvas, 180);
		float bw = 2460.0f;
		float bh = 1440.0f;
		float bx = (SHELL_DESIGN_WIDTH - bw) / 2.0f;
		float by = (SHELL_DESIGN_HEIGHT - bh) / 2.0f;
		Hit(0.0f, 0.0f, (float)SHELL_DESIGN_WIDTH, (float)SHELL_DESIGN_HEIGHT, -2, 0);
		Modal_Backing(canvas, bx, by, bw, bh);
		Panel(canvas, bx, by, bw, bh);
		Panel_Head(canvas, bx, by, bw, "BEN", "DEV SUITE & NET/PING BENCHMARK", DevBenchReport.AllPassed ? SHELL_GREEN : SHELL_RED);

		float sy = by + 98.0f;
		canvas.Fill(bx + 32.0f, sy, bw - 64.0f, 92.0f, SHELL_PANEL2);
		canvas.Frame(bx + 32.0f, sy, bw - 64.0f, 92.0f, 2.0f, DevBenchReport.AllPassed ? SHELL_GREEN : SHELL_RED);
		canvas.Fill(bx + 48.0f, sy + 18.0f, 140.0f, 56.0f, DevBenchReport.AllPassed ? SHELL_GREEN : SHELL_RED);
		canvas.Text(bx + 118.0f, sy + 29.0f, DevBenchReport.AllPassed ? "PASS" : "FAIL", SHELL_FONT_DISPLAY, 30.0f, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.12f);

		char bench_buf[256];
		snprintf(bench_buf, sizeof(bench_buf),
			"CONTRACTS %d/%d   \xE2\x80\xA2   SIMS %d/%d   \xE2\x80\xA2   PROFILE %s   \xE2\x80\xA2   ELAPSED %.1f MS",
			DevBenchReport.ContractPassed, DevBenchReport.ContractTotal,
			DevBenchReport.SimPassed, DevBenchReport.SimTotal,
			DevSuite::Profile_Label(DevBenchReport.ProfileFilter),
			DevBenchReport.ElapsedMs);
		canvas.Text(bx + 212.0f, sy + 18.0f, bench_buf, SHELL_FONT_MONO, 24.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.08f);

		snprintf(bench_buf, sizeof(bench_buf), "%s   \xE2\x80\xA2   REPORT: %s",
			DevBenchReport.CTest.StatusLine.c_str(),
			DevBenchReport.ReportFilePath.empty() ? "in-memory" : DevBenchReport.ReportFilePath.c_str());
		Marquee(canvas, bx + 212.0f, sy + 52.0f, bw - 260.0f, bench_buf, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, 0.06f);

		std::vector<DevBenchRowType> rows = Build_Dev_Bench_Rows();
		float row_left = bx + 32.0f;
		float roww = bw - 88.0f;
		float listy = sy + 112.0f;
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

		canvas.Text(bx + 36.0f, by + bh - 74.0f,
			DevBenchCopied ? "COPIED REPORT TO CLIPBOARD" : "SCROLL OR DRAG BAR  \xE2\x80\xA2  ESC TO CLOSE",
			SHELL_FONT_MONO, 21.0f, DevBenchCopied ? SHELL_GREEN : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.08f);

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
		Digits(canvas, bx + bw / 2.0f, by + 220.0f, buffer, SHELL_FONT_MONO, 26.0f, SHELL_AMBER, SHELL_ALIGN_CENTER, 0.16f);
		float fraction = std::min<DWORD>(GetTickCount() - ConfirmStart, CONFIRM_MS) / (float)CONFIRM_MS;
		canvas.Fill(bx + 80.0f, by + 290.0f, bw - 160.0f, 6.0f, SHELL_RULE);
		canvas.Fill(bx + 80.0f, by + 290.0f, (bw - 160.0f) * (1.0f - fraction), 6.0f, SHELL_AMBER);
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


static void Set_Shroud_Slider(int setting, float fraction, int wheel_steps, bool by_wheel)
{
	switch (setting) {
		case OS_SHROUD_FEATHER: {
			int const steps = (int)std::lround((MapBounds::SHROUD_FEATHER_MAX - MapBounds::SHROUD_FEATHER_MIN) * 10.0f);
			float v = by_wheel ? Options.ShroudFeatherWidth + wheel_steps * 0.1f : MapBounds::SHROUD_FEATHER_MIN + std::lround(fraction * steps) * 0.1f;
			Options.ShroudFeatherWidth = std::clamp(v, MapBounds::SHROUD_FEATHER_MIN, MapBounds::SHROUD_FEATHER_MAX);
			break;
		}
		case OS_SHROUD_BORDER: {
			float v = by_wheel ? Options.ShroudBorderWidth + wheel_steps * 0.1f : std::lround(fraction * 50.0f) * 0.1f;
			Options.ShroudBorderWidth = std::clamp(v, 0.0f, 5.0f);
			break;
		}
		case OS_SHROUD_HAZE: {
			float v = by_wheel ? Options.ShroudHaze + wheel_steps * 0.05f : std::lround(fraction * 40.0f) * 0.05f;
			Options.ShroudHaze = std::clamp(v, 0.0f, 2.0f);
			break;
		}
	}
	ShroudFX_Configure(Options.ShroudFeatherWidth, Options.ShroudBorderWidth, Options.ShroudHaze);
}


void OptionsScreenClass::Drag(int id, int arg, float fraction)
{
	if (id == OP_PLAYLIST_SEEK) {
		SeekDragging = true;
		SeekFraction = std::clamp(fraction, 0.0f, 0.995f);
		return;
	}
	if (id == OP_PLAYLIST_SCROLL && PlaylistOpen) {
		int total = (int)Build_Playlist_Rows().size();
		int max_scroll = std::max(0, total - PlaylistRows);
		PlaylistScroll = (int)std::lround(fraction * max_scroll);
		return;
	}
	if (id == OP_DEV_BENCH_SCROLL && DevBenchOpen) {
		int total = (int)Build_Dev_Bench_Rows().size();
		int max_scroll = std::max(0, total - DevBenchRows);
		DevBenchScroll = (int)std::lround(fraction * max_scroll);
		return;
	}
	if (id != OP_SETTING) return;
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
		case OS_SHROUD_BORDER:
		case OS_SHROUD_HAZE:
			Set_Shroud_Slider(arg, fraction, 0, false);
			break;
		case OS_WORLD_SHARPEN:
			DevOptions.WorldSharpen = WorldFilter::Clamp_Sharpen((int)std::lround(fraction * (100.0f / WorldFilter::SHARPEN_STEP)) * WorldFilter::SHARPEN_STEP);
			break;
		case OS_SUN_SHADING_STRENGTH:
			Options.SunShadingStrength = std::clamp(static_cast<float>(std::lround(fraction * 40.0f)) * 0.05f, 0.0f, 2.0f);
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
		case OS_ANNOUNCER_DUCK_AMOUNT:
			Set_Ambient(arg, fraction);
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
	}
}


void OptionsScreenClass::Release(int id, int arg)
{
	if (id == OP_PLAYLIST_SEEK) {
		if (SeekDragging) {
			SeekDragging = false;
			Theme.Seek_Fraction(SeekFraction);
		}
		return;
	}
	// Effects and voices give a sample of the new level once the slider is let go.
	if (id == OP_SETTING && (arg == OS_SOUND || arg == OS_VOICE)) {
		float volume = arg == OS_SOUND ? Options.SoundVolume : Options.VoiceVolume;
		Set_Level(arg, (int)std::lround(volume * 10.0f), true);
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
	if (DevBenchOpen) {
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
	switch (arg) {
		case OS_GAMESPEED:
			Speed = std::clamp(Speed - steps, 0, OptionsClass::MAX_SPEED_SETTING - 1);
			break;
		case OS_SCROLLRATE:
			Options.ScrollRate = std::clamp(Options.ScrollRate - steps, 0, OptionsClass::MAX_SCROLL_SETTING - 1);
			break;
		case OS_DETAIL: {
			int level = std::clamp(Options.DetailLevel + steps, 0, OptionsClass::MAX_DETAIL_SETTING - 1);
			if (level != Options.DetailLevel) {
				Options.DetailLevel = level;
				Map.Reinit_Cell_Drawers();
			}
			break;
		}
		case OS_SHROUD_FEATHER:
		case OS_SHROUD_BORDER:
		case OS_SHROUD_HAZE:
			Set_Shroud_Slider(arg, 0.0f, steps, true);
			break;
		case OS_WORLD_SHARPEN:
			DevOptions.WorldSharpen = WorldFilter::Clamp_Sharpen(DevOptions.WorldSharpen + steps * WorldFilter::SHARPEN_STEP);
			break;
		case OS_SUN_SHADING_STRENGTH:
			Options.SunShadingStrength = std::clamp(Options.SunShadingStrength + steps * 0.05f, 0.0f, 2.0f);
			break;
		case OS_MUSIC:
			Set_Level(arg, (int)std::lround(Options.ScoreVolume * 10.0f) + steps, false);
			break;
		case OS_SOUND:
			Set_Level(arg, (int)std::lround(Options.SoundVolume * 10.0f) + steps, true);
			break;
		case OS_VOICE:
			Set_Level(arg, (int)std::lround(Options.VoiceVolume * 10.0f) + steps, true);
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
		case OS_ANNOUNCER_DUCK_AMOUNT:
			Set_Ambient(arg, *Ambient_Setting(arg) + steps * 0.05f);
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
		case OS_DIFFICULTY:
		case OS_RESOLUTION:
		case OS_SCALEMODE:
		case OS_WORLD_SCALER:
		case OS_IDLE_ANIM:
		case OS_CONTACT_SHADOWS:
		case OS_COLLAPSE_STYLE:
		case OS_IMPACT_SPARKS:
		case OS_ATMOSPHERE:
		case OS_SKY_CLOUDS:
		case OS_CLICKSCHEME:
		case OS_CAMERA_ZOOM_START:
		case OS_RENDER_FPS:
		case OS_HDR_OUTPUT:
		case OS_HDR_PAPER_WHITE:
		case OS_HDR_PEAK:
		case OS_AUTOSAVE_MINUTES:
		case OS_NET_RELAYMODE:
		case OS_NET_PROTOCOL:
		case OS_NET_MESSAGES:
		case OS_ACCESS_CURSOR:
		case OS_ACCESS_HUDCOLOUR:
		case OS_ACCESS_HEALTHBARS:
		case OS_ACCESS_FLASHES:
		case OS_ACCESS_STATIC:
		case OS_ACCESS_CAPTION_SIZE:
		case OS_ACCESS_CAPTION_BG:
		case OS_ACCESS_CAPTION_SPEAKERS:
		case OS_ACCESS_TTS_FROM:
		case OS_ACCESS_TTS_ENGINE:
		case OS_ACCESS_TTS_VOICE:
		case OS_ACCESS_TTS_LANGUAGES:
		case OS_DEV_BENCH_PROFILE:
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

		case OS_AUTOSAVE:
			Options.AutoSave = !Options.AutoSave;
			Options.Apply_AutoSave();
			break;

		case OS_AUTOSAVE_MINUTES: {
			// A few sensible intervals; one set by hand in the file counts as the nearest.
			int const choices[] = {2, 5, 10, 15};
			int at = 0;
			for (int index = 0; index < 4; index++) {
				if (std::abs(choices[index] - Options.AutoSaveMinutes) < std::abs(choices[at] - Options.AutoSaveMinutes)) at = index;
			}
			Options.AutoSaveMinutes = choices[(at + (direction < 0 ? -1 : 1) + 4) % 4];
			Options.Apply_AutoSave();
			break;
		}

		case OS_DAMAGEBARS:
			Options.DamagedHealthBars = !Options.DamagedHealthBars;
			break;

		case OS_HDINDICATORS:
			Options.HdUnitIndicators = !Options.HdUnitIndicators;
			break;

		case OS_KEYHINTS:
			Options.ShowKeyHints = !Options.ShowKeyHints;
			break;

		case OS_HOLOSHELL:
			Options.HoloShell = !Options.HoloShell;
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

		case OS_NIGHT_LIGHTS:
			Options.BuildingNightLights = !Options.BuildingNightLights;	// Render-only; read each frame by tactical.cpp.
			break;

		case OS_HEADLIGHT_BEAMS:
			Options.HeadlightBeams = !Options.HeadlightBeams;	// Render-only; read each frame by tactical.cpp.
			break;

		case OS_LAMP_COLOR:
			Options.LampPostColor = (Options.LampPostColor + (direction < 0 ? LampPost::OPTION_COUNT - 1 : 1)) % LampPost::OPTION_COUNT;	// Render-only; read each frame by tactical.cpp.
			break;

		case OS_SINKING_TURRETS:
			Options.SinkingLaserTurrets = !Options.SinkingLaserTurrets;	// Render-only; read each frame by turretsink.cpp.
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

		case OS_SUN_SHADING:
			Options.SunShading = !Options.SunShading;	// Render-only; read each frame by tactical.cpp.
			break;

		case OS_SUN_SHADING_STRENGTH:
			Options.SunShadingStrength = std::clamp(Options.SunShadingStrength + (direction < 0 ? -0.05f : 0.05f), 0.0f, 2.0f);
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

		case OS_ISO_SORT:
			Options.IsoSort = !Options.IsoSort;
			break;

		case OS_ATMOS_HAZE:
		case OS_ATMOS_MIST:
		case OS_ATMOS_SAND:
		case OS_ATMOS_RELIEF:
		case OS_ATMOS_PATCHES:
		case OS_ATMOS_GLOW:
		case OS_ATMOS_DEW:
		case OS_ATMOS_DUST:
			// Render-only (atmosfeatures.h); read each frame by ion.cpp.
			Options.AtmosFeatures ^= AtmosFeatures::Bit(static_cast<AtmosFeatures::Option>(setting - OS_ATMOS_HAZE));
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

		case OS_GROUND_VARIATION:
			Options.GroundVariation = !Options.GroundVariation;	// Render-only; read each frame by gputerrain.cpp.
			break;

		case OS_GRASS_BLADES:
			Options.GrassBlades = !Options.GrassBlades;	// Render-only; read each frame by gputerrain.cpp.
			break;

		case OS_BLEND_GROUND:
			Options.BlendGround = !Options.BlendGround;	// Render-only; read each frame by gputerrain.cpp.
			break;

		case OS_REFLECTIONS:
			Options.Reflections = !Options.Reflections;	// Render-only; read each frame by gputerrain.cpp.
			break;

		case OS_WATER_DEPTH:
			Options.WaterDepth = !Options.WaterDepth;	// Render-only; read each frame by gputerrain.cpp and tactical.cpp.
			break;

		case OS_SMOOTH_TURNING:
			Options.SmoothTurning = !Options.SmoothTurning;	// Render-only; read each frame by voxel.cpp and renderinterp.cpp.
			break;

		case OS_VOXEL_SMOOTH:
			Options.VoxelSupersample = !Options.VoxelSupersample;	// Render-only; read each frame by gpuvoxel.cpp.
			break;

		case OS_ATMOSPHERE:
			Options.AtmosphereMode = ((std::clamp(Options.AtmosphereMode, 0, 3) + direction) % 4 + 4) % 4;	// Render-only (atmosphere.h).
			break;

		case OS_SKY_CLOUDS:
			Options.SkyClouds = ((std::clamp(Options.SkyClouds, 0, 2) + direction) % 3 + 3) % 3;	// Render-only (skyclouds.h).
			break;

		case OS_IDLE_ANIM:
			Options.VehicleIdleAnimations = ((std::clamp(Options.VehicleIdleAnimations, 0, 2) + direction) % 3 + 3) % 3;	// Render-only (idleanim.h).
			break;

		case OS_CONTACT_SHADOWS:
			Options.ContactShadows = ((std::clamp(Options.ContactShadows, 0, 2) + direction) % 3 + 3) % 3;	// Render-only (gputerrain.cpp).
			break;

		case OS_IMPACT_SPARKS:
			Options.ImpactSparks = ((std::clamp(Options.ImpactSparks, 0, 2) + direction) % 3 + 3) % 3;	// Render-only (hitsparks.h).
			break;

		case OS_STRETCH:
			Options.StretchMovies = !Options.StretchMovies;
			break;

		case OS_SHUFFLE:
			Options.Set_Shuffle(!Options.IsScoreShuffle);
			break;

		case OS_REPEAT:
			Options.Set_Repeat_Mode(((Options.ScoreRepeatMode + (direction < 0 ? -1 : 1)) % THEME_REPEAT_COUNT + THEME_REPEAT_COUNT) % THEME_REPEAT_COUNT);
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
			Options.IsAnnouncerDuck = !Options.IsAnnouncerDuck;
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

		case OS_MOVE_PREVIEW:
			Options.MovePreview = !Options.MovePreview;	// Local input and drawing only (moveprev.h).
			break;

		case OS_ACTIONLINES:
			Options.ActionLines = !Options.ActionLines;
			TechnoClass::Set_Action_Lines(Options.ActionLines);
			break;

		case OS_TARGETLASERS:
			Options.TargetLasers = !Options.TargetLasers;	// Render-only; clear active beams when switched off.
			if (!Options.TargetLasers) {
				for (int i = 0; i < Units.Count(); i++) {
					if (Units[i] != NULL) {
						Units[i]->TargetingLaserTimer = 0;
					}
				}
			}
			break;

		case OS_TOOLTIPS:
			Options.ToolTips = !Options.ToolTips;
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

		case OS_ACCESS_HEALTHBARS:
			AccessOptions.HealthBars = (AccessOptions.HealthBars + (direction < 0 ? 2 : 1)) % 3;
			break;

		case OS_ACCESS_GRIDKEYS:
			AccessOptions.HudGridKeys = !AccessOptions.HudGridKeys;
			break;

		case OS_HOLD_KEYBOARD:
			Options.HoldKeyboard = !Options.HoldKeyboard;
			break;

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
			AccessOptions.CaptionBackground = (AccessOptions.CaptionBackground / 25 + (direction < 0 ? 4 : 1)) % 5 * 25;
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
		case OS_NET_PINGUNOFFICIAL:
		case OS_NET_RELAYMODE:
		case OS_NET_PROTOCOL:
		case OS_NET_MESSAGES: {
			CnCNetSettingsType & net = CnCNet_Settings();
			switch (setting) {
				case OS_NET_AUTOCONNECT: net.AutoConnect = !net.AutoConnect; break;
				case OS_NET_JOINQUIT: net.JoinQuitMessages = !net.JoinQuitMessages; break;
				case OS_NET_HOSTSOUND: net.HostedSound = !net.HostedSound; break;
				case OS_NET_ONLYVERSION: net.OnlyThisVersion = !net.OnlyThisVersion; break;
				case OS_NET_PINGUNOFFICIAL: net.PingUnofficial = !net.PingUnofficial; break;
				case OS_NET_RELAYMODE: net.RelayMode = net.RelayMode != 0 ? 0 : 1; break;
				case OS_NET_PROTOCOL: net.RelayVersion = net.RelayVersion == 2 ? 3 : 2; break;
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


bool OptionsScreenClass::Tick(DWORD now)
{
	if (Confirming) {
		if (now - ConfirmStart >= CONFIRM_MS) {
			Revert_Mode();
			return(true);
		}
		// The countdown bar moves continuously while the box is up.
		return(true);
	}
	if ((PlaylistOpen || Section == OPS_AUDIO) && Theme.Still_Playing()) {
		return(true);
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
	return(false);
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

		case OP_EDIT:
			if (EditField != arg) {
				EditField = arg;
				EditText = arg == 1 ? std::string(Session.Handle) : std::to_string(arg == 2 ? CnCNet_Settings().LanLobbyPort : CnCNet_Settings().LanGamePort);
			}
			break;

		case OP_SETTING:
			Change(arg, direction);
			break;

		case OP_APPLY_MODE:
			Apply_Mode();
			break;

		case OP_ACCESS_PAGE: {
			int pages = 1;
			Access_Layout(pages);
			AccessPage = (AccessPage + (direction < 0 ? pages - 1 : 1)) % pages;
			break;
		}

		case OP_VIDEO_PAGE:
			VideoPage = (VideoPage + 1) % VIDEO_PAGES;
			break;

		case OP_DEV_PAGE:
			DevPage = (DevPage + 1) % DEV_PAGES;
			break;

		case OP_DISCORD_AUTH:
			if (arg == 0) {
				DiscordSocial::Auth_Disconnect();
			} else {
				DiscordSocial::Auth_Connect();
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

		case OP_PLAYLIST_OPEN:
			PlaylistOpen = true;
			PlaylistScroll = 0;
			break;

		case OP_PLAYLIST_CLOSE:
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
			if (Theme.Still_Playing()) {
				Theme.Stop(true);
			} else if (!Tracks.empty()) {
				Theme.Play_Song(Tracks.front());
			} else if (!AllTracks.empty()) {
				Theme.Play_Song(AllTracks.front());
			}
			break;

		case OP_PLAYLIST_PREV: {
			SeekDragging = false;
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
			ThemeType next = Theme.Next_Song(Theme.What_Is_Playing(), true);
			if (next != THEME_NONE) {
				Theme.Play_Song(next);
			} else if (!Tracks.empty()) {
				Theme.Play_Song(Tracks.front());
			}
			break;
		}

		case OP_DEV_BENCH_VIEW:
			if (DevBenchHasReport) {
				DevBenchCopied = false;
				DevBenchOpen = true;
			}
			break;

		case OP_DEV_BENCH_RERUN:
			Run_Dev_Bench(false);
			break;

		case OP_DEV_BENCH_CTEST:
			Run_Dev_Bench(true);
			break;

		case OP_DEV_BENCH_COPY:
			Copy_Dev_Bench_Report();
			break;

		case OP_DEV_BENCH_CLOSE:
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

	if (PlaylistOpen) {
		if (code == VK_ESCAPE || code == VK_RETURN) {
			if (code == VK_RETURN) {
				Shell_Play_Sound(SHELL_SFX_SELECT);
			}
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
		}
		char ch = Keyboard->To_ASCII((KeyNumType)key);
		bool allowed = EditField == 1 ? (isalnum((unsigned char)ch) || (ch != 0 && strchr("[]\\`_^{|}-", ch) != nullptr)) : isdigit((unsigned char)ch) != 0;
		size_t limit = EditField == 1 ? 16 : 5;
		if (allowed && EditText.size() < limit) EditText.push_back(ch);
		return(-1);
	}

	switch (code) {
		case VK_ESCAPE:
			return(0);
		case VK_UP:
		case VK_DOWN:
		case VK_TAB: {
			int at = 0;
			for (int i = 0; i < (int)Sections.size(); i++) if (Sections[i] == Section) at = i;
			int count = (int)Sections.size();
			at = (at + (code == VK_UP ? count - 1 : 1)) % count;
			if (Sections[at] != Section) {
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
	// Taken here so that a request is never left over for a later visit by the early return below.
	bool const quick = _QuickStart;
	_QuickStart = false;
	Enter_Play_Display_Mode();
	if (!Shell_Menu_Available()) {
		// The menu left the holotable up for this screen (queue/w2/holopages-2520.md): it hands over here instead.
		Shell_Holo_Hand_Over();
		Shell_Holo_Release();
		Enter_Menu_Display_Mode();
		return(-1);
	}

	int result = 0;
	{
		SkirmishScreenClass screen;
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

	if (MultiplayerMapPreview != NULL) {
		delete MultiplayerMapPreview;
		MultiplayerMapPreview = NULL;
	}

	if (result != 1) {
		Enter_Menu_Display_Mode();
		return(0);
	}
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


// Test only (HoloShot, HoloShotSet=p1): both pilot pages on the holotable in the scheme the menu shows.
void Shell_Pages_Holo_Shoot(char const * folder, char const * scheme)
{
	{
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
	screen.Shoot_Video(folder);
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
