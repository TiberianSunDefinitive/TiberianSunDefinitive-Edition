/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 in-game HUD. See hud.h for what it covers and how its cost is kept down.

#include "always.h"

#include "frameprof.h"

#include "hud.h"

#include "_bench.h"
#include "_convert.h"
#include "accessoptions.h"
#include "clockface.h"
#include "lunar.h"
#include "weatherword.h"
#include "atmosphere.h"
#include "aipersonality.h"
#include "computerlevel.h"
#include "_map.h"
#include "_rect.h"
#include "_rtti.h"
#include "_rules.h"
#include "_surface.h"
#include "_xmouse.h"
#include "beacon.h"
#include "buildplan.h"
#include "ccfile.h"
#include "chat.h"
#include "chatspeech.h"
#include "bench.h"
#include "captions.h"
#include "building.h"
#include "compositedirty.h"
#include "conquer.h"
#include "convert.h"
#include "data.h"
#include "dbgprint.h"
#include "draw.h"
#include "dropmode.h"
#include "ordermode.h"
#include "scoutorder.h"
#include "proneorder.h"
#include "rulegate.h"
#include "pronepick.h"
#include "dsaudio.h"
#include "event.h"
#include "ion.h"
#include "dsurface.h"
#include "factory.h"
#include "_command.h"
#include "command.h"
#include "gadget.h"
#include "gamewindow.h"
#include "globals.h"
#include "goptions.h"
#include "house.h"
#include "vidscale.h"
#include "logocolor.h"
#include "netlatency.h"
#include "wallcost.h"
#include "houstype.h"
#include "imagefile.h"
#include "index.h"
#include "language/language.h"
#include "shellscore.h"
#include "side.hh"
#include "_keyboar.h"
#include "keyboard.h"
#include "map.h"
#include "mixfile.h"
#include "movie.h"
#include "movies.h"
#include "observerview.h"
#include "observerzoom.h"
#include "ownrdraw.h"
#include "paveplan.h"
#include "pcx.h"
#include "queue.h"
#include "radarfx.h"
#include "zonemode.h"
#include "rect.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "gamemode.h"
#include "horde.h"
#include "musicalchairs.h"
#include "tacitus.h"
#include "shapeset.h"
#include "shelldraw.h"
#include "shellscreen.h"
#include "achievements.h"
#include "shellachieve.h"
#include "shellmissions.h"
#include "sidebar.h"
#include "spawner.h"
#include "speechcaptions.h"
#include "stimer.h"
#include "super.h"
#include "supercost.h"
#include "unit.h"
#include "unittype.h"
#include "taunt.h"
#include "suprtype.h"
#include "surface.h"
#include "tab.h"
#include "tactical.h"
#include "_tactica.h"
#include "_timer.h"
#include "scheme.h"
#include "video.h"
#include "voc.h"
#include "vox.h"
#include "vqa.h"
#include "weapon.h"

#include "bench.hh"
#include "color.hh"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include <windows.h>
#include <mmsystem.h>

ShapeSet const * Sidebar_Cameo_For_Player(TechnoTypeClass const * obj);
extern bool GameInFocus;
void Play_Ingame_Movie(const char * name);

namespace {

/*
**	The sidebar is laid out in the shell's design space: 440 units wide and 2160 tall, one
**	unit being one pixel on a 3840 x 2160 display.
*/
float const HUD_DESIGN_WIDTH = 440.0f;
float const HUD_DESIGN_HEIGHT = 2160.0f;
int const HUD_MIN_HEIGHT = 700;				// Displays shorter than this keep the old sidebar.
int const HUD_COLUMNS = SidebarClass::GRID_COLUMNS;
int const HUD_MAX_ROWS = 16;		// Upper bound on the rows the strip height can give; the number shown is _Rows.
int const HUD_CARDS = HUD_COLUMNS * HUD_MAX_ROWS;
float const HUD_CARD_GAP = 6.0f;
float const HUD_CARD_TOP = 4.0f;		// Space above the cameo inside a card.
float const HUD_CARD_BAR = 8.0f;		// The progress bar along the card's foot, clear of the cameo.
float const HUD_CARD_CAPTION = 28.0f;	// The name line under the cameo, present only with sidebar text on.
int const HUD_QUEUE = 6;
int const HUD_MODES = 4;		// Repair, Sell, Power, Move. The fifth defined, Options, is in the command bar.
int const HUD_MODES_DEFINED = 5;
int const HUD_TABS = 4;
unsigned const HUD_TIP_DELAY = 350;			// Milliseconds the mouse rests before a tooltip shows.

/// <summary>
/// Where the HUD takes the pointer to be. A frame-checksum run is a hands-off run, so the real
/// pointer (and the hover, highlight and tooltip it would start) stays out of the picture.
/// </summary>
static Point2D Hud_Pointer(void)
{
	if (Spawner_Frame_Checksum()) {
		return(Point2D(-1000, -1000));
	}
	return(Point2D(Get_Mouse_X(), Get_Mouse_Y()));
}
int const HUD_DISABLED_ALPHA = 150;				// SHELL_MUTED at alpha 150 (~3.0:1 contrast on SHELL_PANEL).
unsigned const HUD_OBSERVER_GREY = 0xA7ACB3;		// A spectator's own accent: no house colour.
unsigned const HUD_OBSERVER_GREY_TEXT = 0xCACDD2;
int const HUD_WATCH_HOUSES = MAX_PLAYERS;	// Houses a spectator's list and switcher show: every player.
int const HUD_WATCH_ONE_ROW = 8;		// The switcher holds this many houses in one row, more in two.
int const HUD_SCORE_TEAMS = MAX_PLAYERS;	// Teams a mode's score table and strip rank: every one.

enum HudPieceType {
	PIECE_BRAND,
	PIECE_CLOCK,
	PIECE_CREDITS,
	PIECE_POWER,
	PIECE_RADARHEAD,
	PIECE_RADAR,
	PIECE_MODE,
	PIECE_TAB = PIECE_MODE + HUD_MODES,
	PIECE_CARD = PIECE_TAB + HUD_TABS,
	PIECE_QUEUE = PIECE_CARD + HUD_CARDS,
	PIECE_PAGER = PIECE_QUEUE + HUD_QUEUE,
	PIECE_HOUSELIST,		// A spectator watching no house: the houses to pick from, in place of the build controls.
	PIECE_HOUSEBAR,			// A spectator watching a house: the switcher, in place of the mode buttons.
	PIECE_QTAB,				// The build queue tabs above the grid (buildqueue.h), laid out only with that rule on.

	PIECE_COUNT = PIECE_QTAB + BuildQueue::MAX
};

enum HudModeType {
	MODE_REPAIR,
	MODE_SELL,
	MODE_POWER,
	MODE_WAYPOINT,
	MODE_OPTIONS
};

enum HudCardStateType {
	CARD_EMPTY,
	CARD_IDLE,
	CARD_BUILDING,
	CARD_HOLD,
	CARD_READY,
	CARD_BUSY,
	CARD_LOCK,
	CARD_CHARGING
};

struct HudPieceStruct
{
	float X;
	float Y;
	float W;
	float H;
	unsigned long long Key;
	bool IsValid;
};

struct HudCardStruct
{
	int State;
	RTTIType Type;
	int ID;
	int Stage;
	int Count;
	int Cost;
	ShapeSet const * Cameo;
	char Stem[32];
	FactoryClass * Factory;
	char Name[64];
	char Badge[24];
	int Queue;			// 1 + the build queue a queue strip card comes from when that queue is not selected, else 0.
};

struct HudCameoStruct
{
	int Width;				// The size the card lays the cameo out at: the original 64 x 48 times the whole-number scale.
	int Height;
	int SourceWidth;		// Nonzero when Normal and Dim hold an HD picture of this size, drawn scaled to Width x Height.
	int SourceHeight;
	unsigned Used;			// Tick of the last fetch, for evicting HD pictures.
	std::vector<uint32_t> Normal;
	std::vector<uint32_t> Dim;
};

struct HudGlyphStruct
{
	bool IsParsed;
	std::vector<std::vector<float>> Paths;
	std::vector<bool> Closed;
};

/*
**	The line glyphs of the approved design, as 48 x 48 path data.
*/
enum HudGlyphType {
	GLYPH_REPAIR,
	GLYPH_SELL,
	GLYPH_POWER,
	GLYPH_WAY,
	GLYPH_GEAR,
	GLYPH_BARRACKS,
	GLYPH_TURRET,
	GLYPH_INF,
	GLYPH_TANK,
	GLYPH_UP,
	GLYPH_DOWN,
	GLYPH_GDI,
	GLYPH_NOD,
	GLYPH_FLAGS,
	GLYPH_CHAT,
	GLYPH_GUARD,
	GLYPH_STOP,
	GLYPH_SCATTER,
	GLYPH_DEPLOY,
	GLYPH_GROUP,
	GLYPH_BEACON,
	GLYPH_TAUNT,
	GLYPH_ATTACKMOVE,
	GLYPH_HOLDGROUND,
	GLYPH_REVERSE,
	GLYPH_EYE,
	GLYPH_SCOUT,
	GLYPH_PRONE,
	GLYPH_AGGRESSIVE,
	GLYPH_HOLDFIRE,

	GLYPH_COUNT
};

char const * const _GlyphData[GLYPH_COUNT] = {
	"M32 6 A9 9 0 0 0 22 18 L6 34 L12 42 L28 26 A9 9 0 0 0 40 16 L33 22 L27 15 Z",
	"M18 5 H30 L43 18 V30 L30 43 H18 L5 30 V18 Z M24 12 V36 M29.5 17.5 C29.5 15 27 14 24 14 C21 14 18.5 15.5 18.5 18.5 C18.5 23 29.5 21.5 29.5 27 C29.5 30.5 27 32 24 32 C21 32 18.5 30.5 18.5 28",
	"M27 4 L11 27 H22 L20 44 L37 19 H26 Z",
	"M10 42 V6 H34 L28 14 L34 22 H10",
	"M39.0 20.0 L43.6 20.2 L43.6 27.8 L39.0 28.0 L38.3 29.9 L37.4 31.8 L40.6 35.2 L35.2 40.6 L31.8 37.4 L29.9 38.3 L28.0 39.0 L27.8 43.6 L20.2 43.6 L20.0 39.0 L18.1 38.3 L16.3 37.4 L12.8 40.6 L7.4 35.2 L10.6 31.8 L9.7 29.9 L9.0 28.0 L4.4 27.8 L4.4 20.2 L9.0 20.0 L9.7 18.1 L10.6 16.3 L7.4 12.8 L12.8 7.4 L16.2 10.6 L18.1 9.7 L20.0 9.0 L20.2 4.4 L27.8 4.4 L28.0 9.0 L29.9 9.7 L31.8 10.6 L35.2 7.4 L40.6 12.8 L37.4 16.2 L38.3 18.1 Z M18 24 A6 6 0 1 0 30 24 A6 6 0 1 0 18 24 Z",
	"M6 40 H42 M10 40 V18 H38 V40 M6 18 L24 6 L42 18 M20 40 V28 H28 V40",
	"M10 38 H38 M14 38 V28 H34 V38 M24 28 V18 M24 18 H42",
	"M20 8 A4 4 0 1 0 28 8 A4 4 0 1 0 20 8 Z M24 16 V30 M14 22 H34 M24 30 L16 42 M24 30 L32 42",
	"M6 36 H42 V28 H6 Z M12 28 V20 H32 V28 M32 24 H44 M10 36 V40 M38 36 V40",
	"M10 30 L24 16 L38 30",
	"M10 18 L24 32 L38 18",
	"M24 4 L40 14 V32 L24 44 L8 32 V14 Z M16 26 L24 18 L32 26",
	"M24 6 L42 40 H6 Z M24 18 V34",
	"M10 6 V42 M10 8 H34 L28 16 L34 24 H10",
	"M6 10 H42 V32 H20 L10 40 V32 H6 Z",
	"M24 4 L40 10 V24 C40 34 32 40 24 44 C16 40 8 34 8 24 V10 Z",
	"M16 6 H32 L42 16 V32 L32 42 H16 L6 32 V16 Z",
	"M24 24 L8 8 M24 24 L40 8 M24 24 L8 40 M24 24 L40 40",
	"M8 28 L24 12 L40 28 M8 40 H40",
	"M8 8 H20 V20 H8 Z M28 8 H40 V20 H28 Z M8 28 H20 V40 H8 Z M28 28 H40 V40 H28 Z",
	"M24 6 V32 M14 42 H34 M16 32 H32",
	"M6 6 H42 V34 H24 L14 43 V34 H6 Z M12 18 H17 L24 12 V28 L17 22 H12 Z M29 16 C33 20 33 20 29 24 M33 13 C39 20 39 20 33 27",
	"M4 24 H17 M11 18 L17 24 L11 30 M31 14 A10 10 0 1 0 31 34 A10 10 0 1 0 31 14 Z M31 8 V18 M31 30 V40 M37 24 H45",
	"M24 6 A4 4 0 1 0 24 14 A4 4 0 1 0 24 6 Z M24 14 V42 M16 20 H32 M9 30 C10 37 16 42 24 42 C32 42 38 37 39 30 M5 34 L9 30 L13 33 M43 34 L39 30 L35 33",
	"M19 11 H39 M19 33 H39 M21 16 H37 V28 H21 Z M37 22 H46 M13 22 H3 M8 17 L3 22 L8 27",
	"M4 24 C11 13 18 10 24 10 C30 10 37 13 44 24 C37 35 30 38 24 38 C18 38 11 35 4 24 Z M17 24 A7 7 0 1 0 31 24 A7 7 0 1 0 17 24 Z M22.5 24 A1.5 1.5 0 1 0 25.5 24 A1.5 1.5 0 1 0 22.5 24 Z",
	"M5 32 A8 8 0 1 0 21 32 A8 8 0 1 0 5 32 Z M27 32 A8 8 0 1 0 43 32 A8 8 0 1 0 27 32 Z M7 27 L11 10 H19 V27 M41 27 L37 10 H29 V27 M19 18 H29",
	"M34 28 A4 4 0 1 0 42 28 A4 4 0 1 0 34 28 Z M34 32 H8 L4 35 M28 32 L32 22 M24 22 H46 M4 40 H44",
	"M24 4 L40 40 L24 31 L8 40 Z M24 14 V26",
	"M10 24 A14 14 0 1 0 38 24 A14 14 0 1 0 10 24 Z M24 4 V12 M24 36 V44 M4 24 H12 M36 24 H44 M8 8 L40 40",
};

char const * const _ModeNames[HUD_MODES_DEFINED] = {"Repair", "Sell", "Power toggle", "Waypoint mode", "Options"};
char const * const _ModeHelp[HUD_MODES_DEFINED] = {
	"Click a damaged structure to repair it.",
	"Click a structure to sell it for a refund.",
	"Click a structure to switch its power off or on.",
	"Click here, then click the map to lay a waypoint path. Left-click places a point, right-click or Escape cancels. A plain stepped move is an ordinary move order with the queue-move key held.",
	"Open the game menu.",
};
int const _ModeGlyph[HUD_MODES_DEFINED] = {GLYPH_REPAIR, GLYPH_SELL, GLYPH_POWER, GLYPH_WAY, GLYPH_GEAR};

char const * const _TabNames[HUD_TABS] = {"Structures", "Defences", "Infantry", "Vehicles and aircraft"};
char const * const _TabCommands[HUD_TABS] = {"SidebarTab1", "SidebarTab2", "SidebarTab3", "SidebarTab4"};
int const _TabGlyph[HUD_TABS] = {GLYPH_BARRACKS, GLYPH_TURRET, GLYPH_INF, GLYPH_TANK};


/// <summary>
/// The gadget that copies one of the HUD's battlefield readouts onto the composite.
/// It sits in the game screen's button list so that the screen names its rectangle as
/// interface (kept out of the weather grade) and draws it with the other buttons. It takes
/// no input at all.
/// </summary>
void Tx_Dim(void);


class HudOverlayClass : public GadgetClass
{
	public:
		HudOverlayClass(unsigned flags = 0) :
			GadgetClass(0, 0, 0, 0, flags),
			Image(nullptr),
			IsArmed(false),
			IsListed(false),
			IsDimming(false),
			IsFirst(false)
		{
			IsDisabled = (flags == 0);
		}

		virtual int Draw_Me(int forced = false) override
		{
			/*
			**	The button list is also walked while input is gathered; the picture is
			**	only wanted once, after the HUD has been brought up to date for the frame.
			*/
			if (IsArmed && Image != nullptr && Width > 0 && Height > 0 && CompositeSurface != NULL) {
				IsArmed = false;
				if (IsDimming) {
					Tx_Dim();
				}
				CompositeSurface->Blit_From(Rect(X, Y, Width, Height), *Image, Rect(0, 0, Width, Height));
			}
			return(GadgetClass::Draw_Me(forced));
		}

		DSurface * Image;
		bool IsArmed;
		bool IsListed;
		bool IsDimming;				// Is the battlefield dimmed behind the picture?
		bool IsFirst;				// Does it go ahead of the tactical map in the button list, so that it gets the clicks?
};


/// <summary>
/// A readout that also takes clicks. It is put at the head of the button list, ahead of the
/// tactical map's own button, so that a click on it never reaches the map beneath.
/// </summary>
class HudClickClass : public HudOverlayClass
{
	public:
		typedef bool (*HandlerType)(unsigned flags);

		HudClickClass(void) :
			HudOverlayClass(LEFTPRESS|LEFTRELEASE|RIGHTPRESS|RIGHTRELEASE),
			Handler(nullptr)
		{
			IsFirst = true;
		}

		virtual int Action(unsigned flags, KeyNumType & key) override
		{
			if (Handler != nullptr && Handler(flags)) {
				key = KN_NONE;
				return(true);
			}
			return(false);
		}

		HandlerType Handler;
};


bool _Decided = false;
bool _Active = false;

float _Scale = 1.0f;
int _Width = 0;
int _Height = 0;
int _CameoScale = 3;
float _CameoFit = 1.0f;		// Below 1 when even one whole-number step is wider than a card; the cameo is then shrunk to fit.
int _Rows = 3;				// Card rows the strip holds at the current display, set by Hud_Layout.
bool _IsLaidOut = false;

ShellCanvasClass * _Canvas = nullptr;
ShellCanvasClass * _Over = nullptr;
HudPieceStruct _Pieces[PIECE_COUNT];
RadarFx::Timeline _RadarTimeline;
HudCardStruct _Cards[HUD_CARDS];
HudCardStruct _Queue[HUD_QUEUE];
std::unordered_map<ShapeSet const *, HudCameoStruct> _Cameos;
std::unordered_map<std::string, HudCameoStruct> _CameosByName;
HudGlyphStruct _Glyphs[GLYPH_COUNT];

int _Hover = -1;
bool _QueueRow = false;			// The layout has a row of build queue tabs (RuleGate::Build_Queues).
int _QueueRows = 0;				// How many rows of build queue tabs the layout reserves; the tabs wrap, six to a row.
int const HUD_QTAB_COLS = 6;
int _HoverPart = 0;				// For the pager: -1 previous, +1 next.
unsigned _HoverSince = 0;
bool _IsPushAll = true;
bool _WasMovie = false;
int _LastGather = -1000;

/*
**	The command bar along the bottom of the battlefield: system, selection, orders, tools.
**	Each button runs the same command its hotkey does.
*/
enum HudBarType {
	BAR_OPTIONS,
	BAR_DIPLOMACY,
	BAR_CHAT,
	BAR_TAUNT,
	BAR_SELECTION,
	BAR_GUARD,
	BAR_STOP,
	BAR_SCATTER,
	BAR_DEPLOY,
	BAR_ATTACKMOVE,			// The order modes (ordermode.h): shown under the Definitive rules only.
	BAR_HOLDGROUND,
	BAR_AGGRESSIVE,			// The other stances (stance.h): after Hold ground, Definitive only.
	BAR_HOLDFIRE,
	BAR_REVERSE,
	BAR_SCOUT,				// The Scout order (scoutorder.h), also Definitive only.
	BAR_PRONE,				// The Prone order (proneorder.h), also Definitive only.
	BAR_SELECTTYPE,
	BAR_BEACON,

	BAR_COUNT
};

struct HudBarStruct
{
	char const * Label;
	char const * Command;		// The command's unique name, as the hotkey table knows it.
	int Glyph;
};

HudBarStruct const _BarDefs[BAR_COUNT] = {
	{"Options", "Options", GLYPH_GEAR},
	{"Diplomacy", "ToggleAlliance", GLYPH_FLAGS},
	{"Chat", "ChatLog", GLYPH_CHAT},
	{"Taunts", "TauntMenu", GLYPH_TAUNT},
	{"", NULL, -1},
	{"Guard", "GuardObject", GLYPH_GUARD},
	{"Stop", "StopObject", GLYPH_STOP},
	{"Scatter", "ScatterObject", GLYPH_SCATTER},
	{"Deploy", "DeployObject", GLYPH_DEPLOY},
	{"Attack-move", "AttackMove", GLYPH_ATTACKMOVE},
	{"Hold ground", "HoldGround", GLYPH_HOLDGROUND},
	{"Aggressive", "AggressiveStance", GLYPH_AGGRESSIVE},
	{"Hold fire", "HoldFire", GLYPH_HOLDFIRE},
	{"Reverse", "ReverseMove", GLYPH_REVERSE},
	{"Scout", "ScoutOrder", GLYPH_SCOUT},
	{"Prone", "ProneOrder", GLYPH_PRONE},
	{"Select type", "SelectType", GLYPH_GROUP},
	{"Beacon", "PlaceBeacon", GLYPH_BEACON},		// The beacon command (beacon.h); lit while a beacon is being placed.
};
char const * const _ModeCommands[HUD_MODES_DEFINED] = {"ToggleRepair", "ToggleSell", "TogglePower", "WaypointMode", "Options"};

class HudOverlayClass;
int _BarHeight = 0;
int _BarWidth = 0;
bool _BarHasLabels = true;
ShellCanvasClass * _BarCanvas = nullptr;
HudPieceStruct _BarPieces[BAR_COUNT];
CommandClass const * _BarCommands[BAR_COUNT];
bool _BarIsLooked = false;
char _SelName[64];
int _SelCount = 0;
int _SelHealth = 0;
int _SelPlus = 0;			// Power the selected structure type makes and uses.
int _SelMinus = 0;
TechnoTypeClass const * _SelType = NULL;	// Most numerous selected TechnoTypeClass for the D9 cameo well.
char _GridChip[HUD_CARDS][12];		// The key chip of each card in the grid, empty for none.
int _GridCode[HUD_CARDS];
int _TipPlus = 0;
int _TipMinus = 0;
int _SelFrame = -1000;
bool _SelIsScrolling = false;		// The selection's name is too long even at its smallest, and scrolls.
bool _BarHasOrders = false;			// Were the order mode buttons laid out (Definitive rules)?
bool _TauntIsOn = false;
float const HUD_POWER_CAUTION = 0.9f;		// Drain at or above this share of the output turns the power box to caution.

/*
**	The player's control groups, 1 to 9, as tabs in the command bar. They are read from the
**	objects' own group numbers a few times a second; nothing about them is kept in the game.
*/
int const HUD_TEAMS = 9;
float const HUD_TEAM_WIDTH = 88.0f;
struct HudTeamStruct
{
	int Count;
	int Health;							// Average health, as a percentage.
	int Worst;							// The health of its worst-off member, as a percentage.
	TechnoTypeClass const * Type;		// The most numerous type in the team.
	bool IsSelected;
	unsigned FlashUntil;				// The team is under attack until then.
};
HudTeamStruct _Teams[HUD_TEAMS];
HudPieceStruct _TeamPieces[HUD_TEAMS];
int _TeamFrame = -1000;
int _TeamClick = -1;
unsigned _TeamClickAt = 0;

bool _ScoreIsOn = false;
unsigned _ScoreAt = 0;
bool _ScoreIsScrolling = false;		// A side's name on the score card is too long and scrolls.
bool _BannerIsOn = false;
bool _BannerIsWon = false;
bool _BannerIsDrawn = false;
bool _BannerIsResult = false;		// A spectator's result: named winners, no victory or defeat.
int _BannerWinner = -1;			// Heap ID of the house whose colour and emblem the result takes.
char _BannerText[96];

HudOverlayClass _TimerGadget;
HudOverlayClass _TipGadget;
unsigned long long _TimerKey = 0;
unsigned long long _TipKey = 0;
unsigned _TimerFlashUntil = 0;
unsigned _ClockFlashUntil = 0;			// A click on the match timer lights it until this time (timeGetTime).
float _ClockSplitX = 150.0f;			// Where the match timer ends and the local time begins, in design units; set by Paint_Clock.

/*
**	The transmission window: an in-game movie decoded off screen at its own size and shown
**	enlarged by a whole number in a framed window over the battlefield.
*/
DSurface * _TxWork = nullptr;		// Where the movie decodes its frames.
std::vector<uint16_t> _TxScanRows;	// The scanline scale of each row of the movie picture.
int _TxScanScreen = 0;				// The screen height _TxScanRows was made for.
HudOverlayClass _TxGadget;			// Carries the window picture.
HudOverlayClass _BarGadget;
HudOverlayClass _ScoreGadget;
HudOverlayClass _BannerGadget;
HudOverlayClass _LogGadget;
HudClickClass _SuperGadget;
HudClickClass _CmdGadget;			// The selection command panel.

/*
**	The selection commands: what the current selection can be told to do. Stop, Guard,
**	Scatter and Deploy are the command bar's buttons, and Repair, Sell and Power the
**	sidebar's, so they get no button of their own; the context keys of the last three act
**	only while such a selection is current and show as chips on those sidebar buttons. The
**	panel, a row of buttons above the bar at the right, holds only what has no other button:
**	Harvest and Primary, and only while the selection can do them.
*/
enum {
	CMD_STOP,
	CMD_GUARD,
	CMD_SCATTER,
	CMD_DEPLOY,
	CMD_HARVEST,
	CMD_REPAIR,
	CMD_SELL,
	CMD_PRIMARY,
	CMD_POWER,

	CMD_COUNT
};

struct HudCmdStruct
{
	int ID;
	int Glyph;
	char Label[16];
	char Key[12];
	int Code;			// The context key this command claimed, or zero if it has none of its own.
	bool Enabled;
	bool On;
};

HudCmdStruct _Cmds[CMD_COUNT];
Rect _CmdRects[CMD_COUNT];
int _CmdCount = 0;
int _CmdShown[CMD_COUNT];		// The commands that have a button of the panel, as indexes into _Cmds.
int _CmdShownCount = 0;
int _CmdPressed = -1;
unsigned long long _CmdKey = 0;
DSurface * _CmdImage = nullptr;
int _CmdFrame = -1000;

std::string Command_Key(CommandClass const * command);

/// <summary>
/// The context key chip a sidebar mode button shows (Y, U or O for Repair, Sell and Power),
/// and whether that command applies to the selection now. False if the mode has no such key,
/// or the key is bound elsewhere.
/// </summary>
bool Mode_Chip(int mode, char * key, bool & applies)
{
	int id = (mode == MODE_REPAIR) ? CMD_REPAIR : ((mode == MODE_SELL) ? CMD_SELL : ((mode == MODE_POWER) ? CMD_POWER : -1));
	char const * cmdname = (mode == MODE_REPAIR) ? "RepairObject" : ((mode == MODE_SELL) ? "SellObject" : ((mode == MODE_POWER) ? "PowerObject" : nullptr));
	if (id < 0 || cmdname == nullptr || !Options.ShowKeyHints) return(false);
	std::string bound = Command_Key(Find_Command(cmdname));
	if (bound.empty() || bound.size() > 7) return(false);
	strcpy(key, bound.c_str());
	applies = false;
	for (int index = 0; index < _CmdCount; index++) {
		if (_Cmds[index].ID == id) {
			applies = _Cmds[index].Enabled;
		}
	}
	return(true);
}

int _SuperPressed = -1;

/*
**	The superweapon cards: a strip of small cards above the command bar, one for each
**	superweapon the local player owns, numbered in the order they were gained.
*/
int const HUD_SUPER_MAX = 8;
int const HUD_SUPER_HIT = 1000;		// Added to PIECE_COUNT to name a card as the thing the mouse is over.

enum {
	HSUP_CHARGING,
	HSUP_READY,
	HSUP_OFFLINE,		// Suspended for lack of power.
	HSUP_HOLD,			// Suspended otherwise: the engine's on-hold state.
	HSUP_FUNDS,			// Charged, but the owner cannot pay the cost: greyed out, not charging.
	HSUP_ACTIVE			// Charge-drain superweapon currently active (e.g. Firestorm Defense draining).
};

enum {
	SKIND_GENERIC,
	SKIND_ION,
	SKIND_PODS,
	SKIND_MISSILE,
	SKIND_SWIRL,
	SKIND_EMP
};

enum {
	HSUP_REASON_NONE,
	HSUP_REASON_LOW_POWER,
	HSUP_REASON_ION_STORM
};

struct HudSuperStruct
{
	int ID;
	int State;
	int Reason;
	int Stage;
	int Seconds;
	int Kind;
	int Cost;			// Credits each use takes; 0 for a free weapon.
	bool Short;			// Fewer credits than Cost on hand.
	int Level;			// Support power level reached, 0 for the first.
	int Levels;			// Levels above the first; 0 draws no pips.
	ShapeSet const * Cameo;
	char Stem[32];
	char Name[48];
};

HudSuperStruct _Supers[HUD_SUPER_MAX];
Rect _SuperRects[HUD_SUPER_MAX];
int _SuperCount = 0;
std::vector<int> _SuperOrder;						// Superweapon ids in the order the player gained them.
std::unordered_map<int, unsigned> _SuperReadyAt;	// When each last became ready, for the flash.
std::unordered_map<int, bool> _SuperWasReady;		// Has the ready flash already run for this charge?
std::unordered_map<int, int> _SuperLevel;			// Level last shown per weapon, for the level notice.
unsigned long long _SuperKey = 0;
DSurface * _SuperImage = nullptr;

/*
**	The message log: everything the message list has shown this game, kept so that the
**	player can read back what was said. Shown as a panel by the ChatLog command.
*/
struct HudLogStruct
{
	std::string Text;
	int Color;
	int Seconds;
};
std::vector<HudLogStruct> _Log;
bool _LogIsOn = false;
std::string _LogEdit;			// The line being typed at the foot of the chat panel.
int _LogScope = 0;				// 0 says it to everyone, 1 to the team (network games only).
Rect _LogBox(0, 0, 0, 0);		// The panel's place on the screen.
HudClickClass _LogClick;		// Takes every click while the panel is open.
int _LogScroll = 0;				// Rows scrolled back from the newest.
int _LogRows = 0;				// Rows in the whole log at the panel's width, from the last draw.
int _LogVisible = 1;
unsigned long long _LogKey = 0;

unsigned Health_Ink(int percent);
VQHandle * _TxMovie = nullptr;		// The movie the window is dressed for.
Rect _TxMovieRect;					// The movie's place inside the window.
Rect _TxBarRect;					// The playback bar's place inside the window.
Rect _TxCapRect;					// The caption strip's place inside the window; empty when it has none.
CaptionFollowType _TxCapFollow;
CaptionBlockType _TxCapBlock;
int _TxZoom = 1;
int _TxSrcWidth = 0;
int _TxSrcHeight = 0;
int _TxVolume = -1;					// The game volume to put back afterwards, or -1.
bool _TxIsSpoken = false;
bool _TxIsModal = false;
unsigned _TxLastFrame = 0;
unsigned _TxSpokenAt = 0;

/*
**	The message list (objectives, game messages, chat and the chat entry line) and the label
**	under the pointer, each a cached picture drawn again only when what it says changes.
*/
DSurface * _MsgImage = nullptr;
unsigned long long _MsgKey = 0;
int _MsgWidth = 0;
int _MsgHeight = 0;
DSurface * _LabelImage = nullptr;
std::string _LabelText;
int _LabelWidth = 0;
int _LabelHeight = 0;
Rect _TxWindow;						// The window's place on the composite, kept after it closes.
Rect _TxRowRect;					// The button row's place inside the window (solo play only).
Rect _TxButton[2];					// REPLAY and RESUME, inside the window.
bool _TxHasWindow = false;
bool _TxIsReplay = false;
std::vector<std::string> _TxNames;	// The movies of this transmission, for a replay.
struct TxEndLogoCache
{
	int Side = -1;
	uint32_t Tint = 0u;
	int Width = 0;
	int Height = 0;
	std::vector<uint32_t> Pixels;
	std::vector<uint32_t> EdgeRow;	// Per-row average opaque RGB + max alpha for edge-on 3D rim.
};
TxEndLogoCache _TxLogo;
unsigned _TxEndedAt = 0;
bool _TxEndHolding = false;
unsigned _TxEndLastDraw = 0;
int _TimerTotal = 0;

int const HUD_INCOME_RING = 61;			// A minute of one-second samples, and the one before it.
int _IncomeFrame[HUD_INCOME_RING];
unsigned _IncomeValue[HUD_INCOME_RING];
int _IncomeCount = 0;
int _IncomeHead = 0;
HouseClass const * _IncomeHouse = nullptr;


unsigned long long Hash_Add(unsigned long long hash, unsigned long long value)
{
	return((hash ^ value) * 1099511628211ULL);
}


unsigned long long Hash_Text(unsigned long long hash, char const * text)
{
	while (text != nullptr && *text != '\0') {
		hash = Hash_Add(hash, (unsigned char)*text++);
	}
	return(hash);
}


bool House_Is_Nod(HouseClass const * house)
{
	return((house != NULL) && (house->ActLike == HOUSE_BAD || (house->Class != NULL && (house->Class->Side == SIDE_NOD || house->Class->House == HOUSE_BAD))));
}


bool Player_Is_Nod(void)
{
	return(House_Is_Nod(PlayerPtr));
}


/// <summary>
/// Should the HUD take its accent from the player's house colour, rather than the faction's?
/// Set by the Accessibility page: SUN.INI [Accessibility] HudColour=House (the default) or Faction.
/// </summary>
bool Accent_Is_House(void)
{
	return(!AccessOptions.HudFactionColour);
}


/// <summary>
/// A house's own colour, lifted where it is dark so that black text on it and thin lines of it
/// stay readable, whatever the accent option. An observer has none and gets its side's colour.
/// </summary>
unsigned House_Accent(HouseClass const * house)
{
	if (house != NULL && !house->IsObserver) {
		int red = std::clamp(house->RemapColorRGB.Get_Red(), 0, 255);
		int green = std::clamp(house->RemapColorRGB.Get_Green(), 0, 255);
		int blue = std::clamp(house->RemapColorRGB.Get_Blue(), 0, 255);
		int peak = std::max(red, std::max(green, blue));
		if (peak > 0) {
			if (peak < 215) {
				red = red * 215 / peak;
				green = green * 215 / peak;
				blue = blue * 215 / peak;
			}
			// Towards white until it is bright enough to carry black text.
			for (int step = 0; step < 12 && (red * 77 + green * 150 + blue * 29) / 256 < 112; step++) {
				red += (255 - red) / 6 + 1;
				green += (255 - green) / 6 + 1;
				blue += (255 - blue) / 6 + 1;
			}
			return(((unsigned)std::min(red, 255) << 16) | ((unsigned)std::min(green, 255) << 8) | (unsigned)std::min(blue, 255));
		}
	}
	return(House_Is_Nod(house) ? SHELL_RED : SHELL_AMBER);
}


/// <summary>
/// The colour the faction emblems of a house are drawn in: its remap colour at full strength, so a
/// yellow GDI player keeps a gold-like emblem and a blue Nod player gets a blue one. An observer has
/// no colour and gets a neutral grey. Without the option, or without a house, the emblem keeps its
/// classic colour (LogoColor::NO_TINT).
/// </summary>
uint32_t Logo_Tint(HouseClass const * house)
{
	if (!AccessOptions.HouseLogos || house == NULL) {
		return(LogoColor::NO_TINT);
	}
	if (house->IsObserver) {
		return(LogoColor::Tint_Of(128, 128, 128));
	}
	return(LogoColor::Tint_Of(house->RemapColorRGB.Get_Red(), house->RemapColorRGB.Get_Green(), house->RemapColorRGB.Get_Blue()));
}


/// <summary>
/// The HUD's accent colour. By default it is the house colour (House_Accent); with the option
/// set to Faction it is the side's amber or red. An observer's is grey. The emblems are never
/// recoloured.
/// </summary>
unsigned Accent_For(HouseClass const * house)
{
	if (house != NULL && house->IsObserver) {
		return(HUD_OBSERVER_GREY);
	}
	if (Accent_Is_House() && house != NULL) {
		return(House_Accent(house));
	}
	return(House_Is_Nod(house) ? SHELL_RED : SHELL_AMBER);
}


/*
**	The house whose pieces are being painted when that is not the local player's: a spectator's
**	watched house, for its credits, tabs and production. Set only around those paints.
*/
HouseClass const * _PaintHouse = nullptr;


/// <summary>
/// The accent of what is being painted: a watched house's colour while its pieces are painted,
/// otherwise the local player's, which for a spectator is a neutral grey.
/// </summary>
unsigned Accent(void)
{
	if (_PaintHouse != nullptr) {
		return(Accent_For(_PaintHouse));
	}
	if (Observer_View_Spectating()) {
		return(HUD_OBSERVER_GREY);
	}
	return(Accent_For(PlayerPtr));
}


/// <summary>
/// A lighter cut of the accent, for text and thin marks on the dark panels.
/// </summary>
unsigned Accent_Text(void)
{
	if (_PaintHouse == nullptr && Observer_View_Spectating()) {
		return(HUD_OBSERVER_GREY_TEXT);
	}
	if (_PaintHouse != nullptr && !Accent_Is_House()) {
		return(House_Is_Nod(_PaintHouse) ? SHELL_RED : SHELL_AMBER);
	}
	if (Accent_Is_House() && PlayerPtr != NULL) {
		unsigned accent = Accent();
		int red = (int)((accent >> 16) & 0xFF);
		int green = (int)((accent >> 8) & 0xFF);
		int blue = (int)(accent & 0xFF);
		red += (255 - red) * 3 / 10;
		green += (255 - green) * 3 / 10;
		blue += (255 - blue) * 3 / 10;
		return(((unsigned)red << 16) | ((unsigned)green << 8) | (unsigned)blue);
	}
	return(Player_Is_Nod() ? SHELL_RED : SHELL_AMBER);
}


void Upper(char * text)
{
	for (; *text != '\0'; text++) {
		if (*text >= 'a' && *text <= 'z') {
			*text = (char)(*text - 'a' + 'A');
		}
	}
}


/// <summary>
/// Turns one glyph's path data into polylines, flattening its arcs and curves.
/// </summary>
void Parse_Glyph(int glyph)
{
	HudGlyphStruct & out = _Glyphs[glyph];
	out.IsParsed = true;

	char const * at = _GlyphData[glyph];
	std::vector<float> path;
	float cx = 0.0f;
	float cy = 0.0f;
	char command = 0;

	auto number = [&at](void) -> float {
		while (*at == ' ' || *at == ',') at++;
		char * end = nullptr;
		float value = strtof(at, &end);
		at = (end != nullptr && end != at) ? end : at + (*at != '\0' ? 1 : 0);
		return(value);
	};
	auto flush = [&](bool closed) {
		if (path.size() >= 4) {
			out.Paths.push_back(path);
			out.Closed.push_back(closed);
		}
		path.clear();
	};
	auto point = [&](float x, float y) {
		path.push_back(x);
		path.push_back(y);
		cx = x;
		cy = y;
	};

	while (*at != '\0') {
		while (*at == ' ' || *at == ',') at++;
		if (*at == '\0') break;
		if ((*at >= 'A' && *at <= 'Z')) {
			command = *at++;
			if (command == 'Z') {
				float sx = path.size() >= 2 ? path[0] : cx;
				float sy = path.size() >= 2 ? path[1] : cy;
				flush(true);
				cx = sx;
				cy = sy;
				continue;
			}
		}
		switch (command) {
			case 'M': {
				flush(false);
				float x = number();
				float y = number();
				point(x, y);
				command = 'L';
				break;
			}
			case 'L': {
				float x = number();
				float y = number();
				if (path.empty()) point(cx, cy);
				point(x, y);
				break;
			}
			case 'H': {
				float x = number();
				if (path.empty()) point(cx, cy);
				point(x, cy);
				break;
			}
			case 'V': {
				float y = number();
				if (path.empty()) point(cx, cy);
				point(cx, y);
				break;
			}
			case 'C': {
				float x1 = number();
				float y1 = number();
				float x2 = number();
				float y2 = number();
				float x3 = number();
				float y3 = number();
				float x0 = cx;
				float y0 = cy;
				if (path.empty()) point(cx, cy);
				for (int step = 1; step <= 12; step++) {
					float t = step / 12.0f;
					float u = 1.0f - t;
					point(u * u * u * x0 + 3.0f * u * u * t * x1 + 3.0f * u * t * t * x2 + t * t * t * x3,
						u * u * u * y0 + 3.0f * u * u * t * y1 + 3.0f * u * t * t * y2 + t * t * t * y3);
				}
				break;
			}
			case 'A': {
				float rx = number();
				float ry = number();
				number();
				bool large = number() != 0.0f;
				bool sweep = number() != 0.0f;
				float x2 = number();
				float y2 = number();
				float x1 = cx;
				float y1 = cy;
				if (path.empty()) point(cx, cy);
				float dx = (x1 - x2) / 2.0f;
				float dy = (y1 - y2) / 2.0f;
				float lambda = (dx * dx) / (rx * rx) + (dy * dy) / (ry * ry);
				if (lambda > 1.0f) {
					float grow = sqrtf(lambda);
					rx *= grow;
					ry *= grow;
				}
				float denominator = rx * rx * dy * dy + ry * ry * dx * dx;
				float numerator = rx * rx * ry * ry - denominator;
				float coefficient = (denominator > 0.0f) ? sqrtf(std::max(0.0f, numerator / denominator)) : 0.0f;
				if (large == sweep) coefficient = -coefficient;
				float ccx = coefficient * rx * dy / ry;
				float ccy = -coefficient * ry * dx / rx;
				float centerx = ccx + (x1 + x2) / 2.0f;
				float centery = ccy + (y1 + y2) / 2.0f;
				float start = atan2f((dy - ccy) / ry, (dx - ccx) / rx);
				float finish = atan2f((-dy - ccy) / ry, (-dx - ccx) / rx);
				float delta = finish - start;
				float const twopi = 6.2831853f;
				if (!sweep && delta > 0.0f) delta -= twopi;
				if (sweep && delta < 0.0f) delta += twopi;
				int steps = std::max(6, (int)(fabsf(delta) * 6.0f));
				for (int step = 1; step <= steps; step++) {
					float angle = start + delta * step / steps;
					point(centerx + rx * cosf(angle), centery + ry * sinf(angle));
				}
				cx = x2;
				cy = y2;
				break;
			}
			default:
				at++;
				break;
		}
	}
	flush(false);
}


/*
**	The sidebar's icons, traced from the approved icon sheet rather than redrawn: each is a
**	list of filled outlines (depth, point count, then the points in tenths of a reference
**	pixel from the centre of its cell), ended by -1. Outlines at an even depth are filled in
**	the icon's colour and those at an odd depth, the holes, in the colour behind it. The
**	outline icons are the traced shapes of their strokes, so their weight is the sheet's own.
*/
// WRENCH: cell 164 x 169 reference pixels.
short const _TraceWrench[] = {
	0, 115,
	415, -542, 402, -550, 370, -557, 302, -560, 245, -550, 188, -518, 133, -468, 107, -430, 97, -400, 88, -337, 88, -310, 97, -277, 97, -267, 92, -257, 33, -198, 5, -163, -17, -148, -33, -125, -75, -87, -95, -62, -135, -27, -150, -7, -182, 23, -188, 35, -267, 110, -280, 115, -290, 110, -335, 108, -403, 118, -418, 130, -447, 142, -475, 160, -513, 200, -518, 212, -527, 220, -528, 235, -543, 260, -555, 310, -553, 380, -543, 400, -540, 425, -530, 443, -522, 447, -512, 442, -395, 318, -377, 308, -365, 310, -353, 318, -322, 328, -313, 338, -287, 392, -290, 408, -315, 438, -328, 448, -335, 458, -363, 483, -370, 495, -402, 522, -415, 538, -417, 547, -407, 560, -363, 572, -288, 575, -277, 568, -238, 560, -202, 543, -158, 507, -125, 468, -98, 415, -93, 385, -95, 275, -65, 243, -57, 230, -42, 220, -27, 200, -17, 193, -8, 182, 3, 175, 62, 110, 140, 35, 203, -37, 223, -52, 235, -67, 268, -97, 338, -93, 370, -97, 392, -103, 452, -130, 512, -182, 518, -198, 532, -213, 542, -238, 547, -272, 555, -298, 555, -350, 545, -383, 542, -410, 532, -430, 520, -432, 463, -375, 455, -362, 380, -293, 372, -293, 365, -300, 355, -302, 325, -317, 305, -337, 295, -370, 285, -385, 287, -395, 315, -427, 323, -432, 395, -508, 413, -523, 417, -533,
	1, 99,
	318, -507, 322, -503, 320, -497, 283, -460, 265, -448, 263, -442, 238, -415, 232, -402, 232, -385, 243, -367, 247, -343, 267, -303, 272, -300, 277, -288, 295, -275, 325, -260, 362, -250, 388, -235, 410, -245, 435, -273, 452, -287, 492, -333, 503, -337, 508, -330, 503, -305, 503, -277, 500, -263, 482, -230, 438, -182, 392, -152, 360, -145, 318, -145, 282, -148, 260, -155, 247, -150, 172, -75, 138, -35, 37, 63, 10, 97, -77, 180, -110, 217, -150, 252, -155, 262, -155, 272, -142, 312, -140, 358, -157, 415, -173, 448, -188, 467, -247, 508, -290, 520, -315, 522, -320, 517, -317, 505, -265, 460, -260, 450, -237, 430, -232, 417, -237, 382, -247, 358, -262, 338, -277, 298, -305, 280, -317, 278, -328, 270, -370, 257, -398, 255, -437, 285, -470, 330, -493, 348, -500, 348, -503, 343, -502, 300, -487, 252, -458, 212, -418, 182, -395, 170, -355, 158, -303, 158, -273, 168, -257, 168, -240, 158, -228, 142, -198, 115, -167, 77, -92, 5, -83, -8, 85, -175, 92, -187, 148, -247, 150, -265, 140, -320, 142, -363, 157, -407, 180, -443, 212, -475, 245, -493, 252, -493, 273, -505,
	-1
};
// SELL: cell 164 x 169 reference pixels.
short const _TraceSell[] = {
	0, 32,
	-213, -522, -233, -505, -277, -457, -437, -298, -457, -273, -487, -250, -522, -215, -522, 228, -485, 270, -478, 272, -405, 343, -397, 358, -285, 463, -275, 482, -212, 537, -195, 540, 227, 538, 253, 518, 288, 480, 388, 385, 455, 312, 533, 237, 538, 222, 538, -177, 533, -217, 453, -302, 348, -402, 305, -450, 233, -520, 212, -523, -113, -522, -180, -525,
	1, 25,
	208, -470, 305, -377, 325, -352, 445, -237, 487, -187, 490, -57, 490, 158, 487, 207, 432, 267, 242, 458, 235, 462, 220, 480, 210, 487, -187, 487, -232, 448, -275, 400, -372, 307, -468, 207, -468, -188, -393, -270, -307, -352, -300, -363, -212, -452, -187, -472, 183, -473,
	2, 70,
	7, -273, -8, -268, -13, -252, -13, -230, -18, -223, -63, -213, -85, -202, -113, -177, -135, -135, -138, -115, -138, -73, -130, -53, -115, -32, -65, 7, -40, 12, -15, 27, -12, 42, -15, 168, -22, 173, -33, 173, -52, 168, -65, 160, -93, 127, -107, 90, -147, 90, -152, 100, -152, 115, -137, 157, -115, 187, -85, 208, -63, 218, -17, 228, -13, 233, -15, 273, -12, 287, 3, 292, 22, 292, 32, 288, 35, 283, 35, 232, 48, 225, 78, 222, 108, 207, 130, 190, 155, 158, 163, 118, 160, 60, 145, 30, 110, 0, 63, -18, 45, -18, 35, -25, 33, -160, 40, -168, 53, -170, 80, -157, 100, -132, 107, -115, 107, -102, 115, -92, 152, -92, 158, -102, 158, -127, 152, -148, 132, -180, 92, -210, 37, -223, 32, -233, 33, -253, 28, -268,
	3, 13,
	38, 32, 48, 32, 70, 40, 98, 65, 110, 85, 113, 112, 112, 127, 95, 153, 73, 170, 50, 180, 43, 180, 35, 173, 33, 50,
	3, 11,
	-33, -170, -18, -170, -13, -163, -13, -38, -18, -33, -35, -38, -68, -63, -82, -82, -85, -95, -85, -123, -70, -148,
	-1
};
// BOLT: cell 163 x 169 reference pixels.
short const _TraceBolt[] = {
	0, 67,
	115, -560, 107, -558, 97, -548, 55, -482, 40, -467, 28, -442, -18, -377, -23, -362, -50, -327, -88, -262, -110, -238, -113, -227, -138, -197, -152, -172, -163, -160, -182, -125, -190, -118, -212, -82, -230, -58, -230, -53, -252, -27, -273, 12, -283, 22, -290, 37, -302, 48, -322, 88, -322, 95, -317, 98, -68, 98, -62, 107, -75, 188, -77, 227, -87, 278, -90, 330, -100, 368, -108, 460, -122, 513, -127, 553, -123, 565, -117, 565, -110, 558, -78, 505, -55, 475, -17, 412, 67, 290, 88, 252, 97, 245, 148, 168, 168, 145, 178, 123, 227, 55, 245, 22, 258, 7, 270, -18, 307, -63, 318, -83, 322, -97, 318, -103, 82, -100, 63, -102, 58, -107, 70, -215, 80, -275, 83, -330, 100, -443, 100, -468, 108, -495,
	1, 48,
	32, -350, 37, -342, 37, -332, 32, -315, 30, -275, 15, -197, 10, -137, 0, -82, 2, -57, 13, -50, 227, -50, 230, -47, 230, -38, 192, 12, 175, 45, 160, 60, 147, 82, 143, 93, 128, 108, 90, 162, 57, 217, 30, 250, 10, 285, -20, 325, -25, 338, -38, 348, -40, 327, -32, 283, -25, 185, -15, 138, -10, 92, -3, 68, -7, 52, -195, 48, -223, 52, -230, 48, -232, 38, -210, 8, -192, -25, -183, -32, -132, -117, -122, -125, -102, -158, -53, -225, -30, -267, 8, -320, 12, -330, 23, -345,
	-1
};
// FLAG: cell 164 x 169 reference pixels.
short const _TraceFlag[] = {
	0, 29,
	248, -383, -285, -385, -297, -380, -298, 355, -297, 378, -293, 382, -257, 383, -252, 382, -247, 373, -247, 12, -242, 5, -138, 2, 233, 3, 243, -2, 232, -28, 205, -70, 188, -83, 183, -98, 153, -135, 143, -155, 122, -180, 118, -190, 128, -203, 133, -220, 172, -265, 228, -343, 235, -358, 245, -367, 250, -377,
	1, 19,
	145, -330, 142, -318, 105, -273, 70, -218, 55, -207, 52, -198, 55, -183, 95, -132, 125, -82, 133, -75, 142, -60, 138, -52, -225, -47, -245, -53, -247, -313, -245, -325, -238, -333, 43, -335, 140, -333,
	-1
};
// COG: cell 164 x 169 reference pixels.
short const _TraceCog[] = {
	0, 111,
	92, -510, -75, -508, -83, -505, -93, -478, -108, -383, -115, -378, -153, -370, -163, -358, -178, -350, -197, -352, -288, -417, -302, -417, -313, -402, -397, -322, -418, -295, -420, -285, -417, -273, -400, -255, -367, -195, -357, -183, -357, -172, -375, -122, -390, -108, -428, -97, -497, -88, -503, -85, -510, -75, -510, 80, -505, 98, -493, 107, -455, 108, -425, 120, -398, 120, -390, 123, -355, 193, -357, 208, -397, 262, -402, 273, -418, 292, -420, 308, -415, 318, -387, 345, -382, 358, -297, 433, -288, 433, -262, 417, -245, 402, -208, 380, -198, 367, -188, 367, -113, 400, -105, 410, -100, 430, -92, 505, -85, 522, -73, 528, 90, 528, 100, 525, 107, 507, 115, 428, 125, 398, 133, 392, 152, 388, 165, 378, 180, 378, 202, 368, 233, 385, 258, 407, 268, 410, 293, 428, 307, 433, 320, 428, 423, 327, 433, 307, 432, 293, 383, 227, 372, 205, 372, 195, 387, 155, 393, 147, 395, 132, 415, 122, 462, 117, 478, 108, 513, 102, 520, 95, 523, 83, 522, -73, 518, -80, 500, -90, 400, -110, 388, -127, 383, -152, 370, -178, 377, -197, 432, -278, 432, -298, 405, -328, 312, -418, 298, -417, 268, -392, 232, -368, 215, -353, 203, -348, 188, -352, 160, -370, 130, -380, 125, -387, 103, -478, 103, -497, 100, -505,
	1, 116,
	-35, -462, 53, -462, 63, -447, 65, -425, 73, -395, 75, -353, 78, -345, 87, -338, 112, -335, 130, -322, 150, -320, 172, -310, 198, -292, 213, -293, 227, -305, 298, -350, 305, -352, 313, -348, 333, -323, 363, -298, 373, -282, 373, -275, 335, -230, 308, -192, 313, -173, 320, -167, 333, -140, 350, -82, 365, -63, 412, -52, 458, -48, 468, -45, 475, -37, 472, 57, 463, 63, 438, 63, 365, 82, 353, 98, 343, 132, 310, 203, 313, 217, 372, 297, 362, 317, 320, 360, 305, 370, 295, 370, 285, 358, 267, 350, 232, 320, 213, 310, 198, 310, 152, 335, 83, 360, 77, 372, 67, 455, 60, 472, 50, 480, -42, 477, -47, 470, -47, 448, -65, 362, -75, 355, -103, 348, -132, 337, -180, 310, -195, 310, -215, 320, -228, 332, -245, 340, -285, 372, -293, 370, -355, 307, -355, 297, -345, 277, -318, 245, -310, 223, -297, 212, -295, 205, -297, 190, -308, 177, -333, 118, -338, 90, -348, 80, -403, 72, -427, 63, -453, 62, -458, 47, -458, -40, -445, -48, -413, -50, -395, -57, -350, -63, -335, -82, -328, -120, -310, -157, -297, -175, -295, -188, -298, -198, -355, -275, -357, -282, -347, -300, -332, -312, -313, -333, -288, -350, -258, -337, -245, -323, -232, -318, -197, -292, -182, -293, -162, -308, -125, -325, -70, -342, -67, -345, -58, -392, -47, -432, -47, -453,
	2, 31,
	-47, -193, -82, -178, -87, -172, -130, -150, -157, -120, -182, -78, -195, -35, -202, 15, -188, 80, -170, 118, -155, 140, -123, 172, -73, 202, 0, 215, 82, 207, 103, 192, 132, 178, 150, 163, 190, 115, 205, 80, 215, 37, 217, 10, 213, -5, 213, -38, 203, -55, 193, -90, 173, -118, 143, -152, 102, -178, 40, -200, -22, -200,
	3, 28,
	-53, -138, -7, -147, 60, -142, 108, -110, 143, -70, 152, -55, 163, -15, 162, 40, 152, 75, 133, 105, 110, 128, 87, 145, 55, 160, 33, 165, -17, 165, -42, 158, -48, 152, -72, 147, -113, 112, -125, 98, -137, 75, -147, 47, -152, 18, -152, -10, -137, -60, -102, -107, -72, -122, -65, -133,
	-1
};
// FACTORY: cell 212 x 251 reference pixels.
short const _TraceFactory[] = {
	0, 61,
	-538, -583, -545, -575, -552, -495, -558, -460, -573, -263, -580, -227, -585, -142, -590, -130, -592, -78, -598, -38, -603, 52, -610, 105, -610, 660, -600, 665, 593, 665, 625, 662, 628, 655, 628, -145, 625, -195, 535, -137, 502, -110, 490, -105, 472, -87, 455, -78, 420, -50, 360, -12, 337, 8, 330, 8, 323, 2, 322, -190, 317, -200, 240, -142, 223, -133, 210, -120, 198, -115, 152, -78, 135, -70, 92, -35, 28, 7, 18, 2, 15, -12, 15, -190, 13, -197, 8, -200, -65, -152, -133, -100, -140, -92, -215, -42, -230, -27, -253, -15, -270, 0, -283, 3, -290, -3, -292, -42, -298, -80, -312, -222, -313, -273, -323, -340, -325, -387, -345, -578, -357, -585,
	-1
};
// SHIELD: cell 208 x 251 reference pixels.
short const _TraceShield[] = {
	0, 82,
	-7, -632, -75, -608, -105, -593, -140, -583, -178, -565, -235, -547, -268, -530, -285, -527, -330, -503, -373, -492, -402, -475, -455, -460, -505, -440, -523, -427, -527, -417, -533, -285, -527, -137, -512, -20, -497, 60, -462, 180, -453, 193, -438, 235, -427, 253, -423, 267, -397, 312, -393, 325, -373, 352, -355, 388, -335, 417, -320, 430, -317, 438, -235, 528, -177, 578, -167, 582, -155, 597, -107, 628, -102, 635, -48, 662, -32, 675, 0, 688, 20, 682, 72, 655, 127, 615, 140, 610, 167, 583, 177, 580, 185, 568, 203, 558, 235, 528, 247, 512, 318, 437, 342, 407, 352, 385, 363, 375, 377, 348, 398, 317, 453, 207, 465, 177, 473, 132, 488, 98, 502, 25, 513, -12, 517, -53, 527, -105, 532, -253, 530, -410, 523, -430, 503, -440, 467, -450, 432, -468, 395, -480, 375, -493, 310, -513, 280, -528, 260, -533, 210, -557, 170, -570, 152, -582, 112, -593, 93, -603, 48, -617, 32, -625,
	1, 65,
	-7, -578, 37, -568, 125, -530, 213, -498, 225, -490, 235, -488, 297, -460, 338, -448, 377, -430, 413, -420, 445, -403, 458, -403, 475, -397, 482, -388, 483, -223, 468, -42, 450, 30, 442, 80, 415, 152, 403, 198, 392, 213, 380, 247, 368, 262, 353, 297, 330, 333, 268, 418, 230, 458, 225, 468, 133, 550, 98, 572, 57, 605, 45, 608, 23, 625, 2, 633, -17, 627, -38, 610, -77, 590, -147, 532, -170, 517, -198, 490, -283, 397, -298, 370, -343, 308, -402, 187, -405, 172, -413, 157, -418, 130, -433, 102, -438, 70, -443, 60, -443, 47, -462, -23, -473, -125, -480, -247, -478, -370, -475, -388, -470, -395, -408, -415, -308, -460, -288, -465, -168, -515, -142, -522, -85, -548, -62, -553, -53, -560,
	2, 44,
	-7, -505, -58, -483, -112, -467, -208, -423, -255, -410, -268, -402, -402, -348, -413, -330, -413, -202, -397, -25, -385, 35, -370, 83, -363, 118, -338, 180, -310, 232, -305, 248, -277, 297, -233, 358, -193, 405, -105, 488, -53, 527, -27, 540, -15, 550, 0, 555, 23, 547, 92, 502, 222, 378, 293, 270, 343, 173, 373, 87, 405, -63, 413, -143, 415, -327, 412, -342, 392, -357, 367, -363, 333, -380, 287, -395, 262, -408, 145, -452, 130, -460, 58, -483, 52, -490, 32, -498,
	-1
};
// HELMET: cell 208 x 251 reference pixels.
short const _TraceHelmet[] = {
	0, 94,
	-85, -588, -117, -577, -145, -575, -177, -563, -205, -558, -258, -535, -275, -532, -333, -502, -382, -470, -440, -418, -507, -337, -512, -320, -535, -280, -552, -233, -562, -217, -575, -147, -583, -127, -592, -63, -592, 102, -600, 135, -625, 173, -627, 193, -623, 207, -593, 237, -563, 253, -518, 270, -505, 278, -488, 282, -478, 288, -458, 288, -425, 302, -328, 310, -317, 315, -300, 333, -260, 357, -243, 377, -233, 382, -185, 423, -170, 432, -155, 447, -138, 453, -122, 468, -93, 485, -57, 493, -27, 510, 50, 585, 92, 618, 107, 637, 133, 658, 148, 660, 168, 648, 185, 627, 222, 592, 235, 575, 237, 560, 230, 548, 107, 447, 87, 420, 90, 388, 88, 333, 95, 262, 97, 147, 105, 112, 118, 100, 155, 90, 375, 87, 468, 80, 533, 80, 585, 73, 613, 62, 625, 47, 633, 27, 632, 0, 613, -38, 568, -70, 558, -83, 538, -187, 532, -208, 523, -222, 517, -250, 507, -265, 490, -307, 470, -340, 403, -427, 358, -468, 278, -522, 225, -542, 212, -550, 153, -565, 135, -573, 112, -575, 58, -587, 8, -587, -12, -590,
	1, 13,
	15, 478, 40, 460, 53, 462, 168, 560, 175, 568, 175, 575, 150, 605, 142, 605, 128, 588, 85, 550, 77, 547, 52, 520, 17, 490,
	1, 8,
	-88, 298, -80, 292, -58, 288, -53, 295, -53, 318, -63, 322, -75, 317, -87, 307,
	1, 30,
	43, 192, 38, 383, 25, 415, 2, 432, -20, 455, -30, 455, -47, 445, -73, 438, -125, 407, -147, 387, -153, 385, -178, 360, -185, 358, -198, 343, -212, 337, -235, 312, -225, 307, -168, 305, -140, 323, -113, 348, -78, 370, -73, 378, -53, 392, -27, 395, -20, 392, -10, 378, -12, 345, -3, 240, 12, 213, 35, 188,
	1, 39,
	-468, 160, -443, 43, -428, 8, -425, -8, -417, -22, -413, -38, -387, -77, -365, -97, -335, -117, -285, -138, -23, -142, 50, -138, 122, -107, 137, -95, 155, -88, 492, -90, 503, -80, 503, -72, 515, -43, 510, -37, 502, -33, 143, -35, 33, -88, 12, -88, 5, -85, -247, -87, -293, -73, -313, -63, -347, -38, -363, -17, -370, 7, -378, 22, -387, 48, -395, 100, -408, 127, -422, 167, -432, 175, -440, 175, -462, 168,
	-1
};
// TANK: cell 208 x 251 reference pixels.
short const _TraceTank[] = {
	0, 8,
	405, 543, 412, 552, 643, 552, 655, 538, 663, 512, 655, 507, 422, 507, 412, 518,
	0, 10,
	-658, 510, -658, 525, -647, 548, -637, 552, -417, 552, -410, 550, -405, 542, -412, 515, -422, 507, -655, 507,
	0, 9,
	-678, 418, -673, 450, -665, 458, -657, 460, -432, 460, -425, 452, -428, 423, -437, 415, -675, 415,
	0, 9,
	678, 417, 675, 413, 440, 415, 432, 420, 423, 453, 433, 462, 665, 460, 672, 455, 675, 447,
	0, 15,
	-383, 322, -392, 327, -387, 378, -377, 437, -370, 453, -368, 477, -365, 488, -358, 492, -353, 488, -338, 425, -338, 412, -355, 355, -362, 345, -363, 332, -370, 323,
	0, 14,
	393, 318, 380, 318, 370, 323, 360, 358, 345, 390, 338, 418, 352, 470, 363, 493, 368, 487, 368, 465, 377, 438, 388, 362, 397, 335, 397, 322,
	0, 8,
	440, 357, 445, 363, 683, 363, 693, 357, 698, 320, 695, 317, 457, 318, 452, 323,
	0, 9,
	-697, 327, -688, 360, -675, 365, -447, 365, -440, 360, -445, 327, -448, 320, -455, 317, -685, 318,
	0, 17,
	-362, 188, -325, 280, -325, 290, -317, 312, -310, 322, -295, 377, -285, 392, -265, 395, 285, 393, 297, 380, 323, 303, 328, 278, 337, 265, 338, 253, 365, 192, 360, 182, -352, 182,
	0, 9,
	-730, 192, -735, 265, -727, 270, -397, 270, -393, 267, -393, 253, -415, 190, -427, 182, -722, 183,
	0, 10,
	733, 188, 722, 180, 637, 183, 425, 183, 413, 200, 393, 257, 393, 265, 400, 270, 735, 268, 740, 263,
	0, 10,
	325, 17, 343, 47, 367, 72, 397, 118, 410, 132, 685, 132, 685, 127, 667, 107, 567, 15, 335, 13,
	0, 10,
	-338, 127, -335, 133, 345, 130, 262, 17, 45, 13, -255, 15, -265, 23, -278, 47, -305, 78, -310, 90,
	0, 8,
	-322, 18, -327, 13, -567, 15, -677, 120, -678, 130, -408, 132, -393, 117, -362, 67,
	0, 24,
	-478, -130, -475, -115, -405, -48, -385, -35, 385, -35, 393, -37, 412, -52, 477, -118, 475, -135, 448, -177, 433, -210, 418, -228, 417, -238, 405, -260, 390, -280, 363, -328, 347, -343, -347, -343, -355, -337, -370, -308, -378, -300, -390, -275, -443, -190, -450, -172,
	0, 9,
	72, -433, 70, -402, 75, -388, 243, -388, 248, -392, 250, -428, 243, -438, 90, -440, 75, -438,
	1, 18,
	-5, -287, 33, -282, 63, -267, 80, -250, 100, -220, 103, -202, 102, -160, 90, -135, 67, -105, 33, -88, 15, -83, -23, -85, -65, -107, -83, -130, -98, -163, -97, -208, -73, -252, -42, -277,
	2, 16,
	-2, -238, -15, -235, -37, -222, -50, -198, -50, -175, -45, -160, -33, -143, -5, -132, 7, -132, 32, -140, 43, -152, 55, -173, 55, -192, 45, -213, 33, -227, 23, -233,
	-1
};

float const HUD_MODE_CELL = 164.0f;		// A mode button on the sheet, in its pixels: 164 wide by 169.
float const HUD_TAB_CELL = 210.0f;		// A build tab on the sheet: 210 wide by 251.
unsigned const HUD_SHEET_FRAME = SHELL_RULE;
unsigned const HUD_SHEET_TILE = SHELL_GRID;
unsigned const HUD_SHEET_GREY = SHELL_MUTED;
short const * const _TraceModes[5] = {_TraceWrench, _TraceSell, _TraceBolt, _TraceFlag, _TraceCog};
short const * const _TraceTabs[4] = {_TraceFactory, _TraceShield, _TraceHelmet, _TraceTank};


/// <summary>
/// Fills a traced icon about a centre point, at so many design units to a sheet pixel.
/// </summary>
void Draw_Trace(ShellCanvasClass & canvas, short const * data, float cx, float cy, float scale, unsigned ink, unsigned ground, int alpha = 255)
{
	std::vector<float> points;
	while (data != nullptr && *data >= 0) {
		int depth = *data++;
		int count = *data++;
		points.resize((size_t)count * 2);
		for (int index = 0; index < count * 2; index += 2) {
			points[index] = cx + data[index] * 0.1f * scale;
			points[index + 1] = cy + data[index + 1] * 0.1f * scale;
		}
		data += count * 2;
		canvas.Polygon_Any(points.data(), count, (depth & 1) ? ground : ink, (depth & 1) ? 255 : alpha);
	}
}


/// <summary>
/// Strokes a glyph into a square of the given size.
/// </summary>
void Draw_Glyph(ShellCanvasClass & canvas, int glyph, float x, float y, float size, float thickness, unsigned rgb, int alpha = 255)
{
	if (glyph < 0 || glyph >= GLYPH_COUNT) return;
	if (!_Glyphs[glyph].IsParsed) {
		Parse_Glyph(glyph);
	}
	HudGlyphStruct const & data = _Glyphs[glyph];
	float scale = size / 48.0f;
	std::vector<float> work;
	for (size_t index = 0; index < data.Paths.size(); index++) {
		std::vector<float> const & path = data.Paths[index];
		work.resize(path.size());
		for (size_t at = 0; at + 1 < path.size(); at += 2) {
			work[at] = x + path[at] * scale;
			work[at + 1] = y + path[at + 1] * scale;
		}
		canvas.Polyline(work.data(), (int)(work.size() / 2), thickness, rgb, alpha, data.Closed[index]);

		/*
		**	Round joins and caps: a dot the width of the stroke on every corner, so that the
		**	outline icons have the soft corners of the approved set.
		*/
		float radius = thickness * 0.5f;
		for (size_t at = 0; at + 1 < work.size(); at += 2) {
			canvas.Ellipse(work[at], work[at + 1], radius, radius, rgb, alpha);
		}
	}
}


/// <summary>
/// Draws the outline icon for a button: centred, about 55% of the button's shorter side,
/// with a stroke in proportion, the same weight wherever the set is used.
/// </summary>
void Draw_Icon(ShellCanvasClass & canvas, int glyph, float x, float y, float w, float h, unsigned rgb, float share = 0.55f, int alpha = 255)
{
	float size = std::min(w, h) * share;
	float const min_stroke = std::max(2.0f, 1.0f / std::max(_Scale, 0.25f));
	Draw_Glyph(canvas, glyph, x + (w - size) / 2.0f, y + (h - size) / 2.0f, size, std::max(min_stroke, size * 0.065f), rgb, alpha);
}


/// <summary>
/// Draws one of the build tabs' solid pictograms in a 48 unit square: a factory, a heater
/// shield, a combat helmet, a tank. Details are cut back out in the tile's own colour.
/// </summary>
void Draw_Pictogram(ShellCanvasClass & canvas, int tab, float x, float y, float size, unsigned ink, unsigned ground)
{
	float const s = size / 48.0f;
	auto poly = [&](std::initializer_list<float> list, unsigned rgb) {
		std::vector<float> points(list);
		for (size_t at = 0; at + 1 < points.size(); at += 2) {
			points[at] = x + points[at] * s;
			points[at + 1] = y + points[at + 1] * s;
		}
		canvas.Polygon_Any(points.data(), (int)(points.size() / 2), rgb);
	};
	auto line = [&](std::initializer_list<float> list, float width, unsigned rgb, bool closed) {
		std::vector<float> points(list);
		for (size_t at = 0; at + 1 < points.size(); at += 2) {
			points[at] = x + points[at] * s;
			points[at + 1] = y + points[at + 1] * s;
		}
		canvas.Polyline(points.data(), (int)(points.size() / 2), width * s, rgb, 255, closed);
		for (size_t at = 0; at + 1 < points.size(); at += 2) {
			canvas.Ellipse(points[at], points[at + 1], width * s * 0.5f, width * s * 0.5f, rgb);
		}
	};
	switch (tab) {
		case 0:		// Structures: a factory with a sawtooth roof and a chimney.
			poly({4, 43, 4, 22, 14, 15, 14, 22, 24, 15, 24, 22, 31, 17, 31, 5, 38, 5, 38, 22, 44, 22, 44, 43}, ink);
			poly({20, 43, 20, 33, 28, 33, 28, 43}, ground);
			poly({8, 27, 14, 27, 14, 31, 8, 31}, ground);
			poly({34, 27, 40, 27, 40, 31, 34, 31}, ground);
			break;

		case 1:		// Defences: a heater shield with a bevel inside its edge.
			poly({7, 5, 41, 5, 41, 22, 39.5, 30, 35, 37, 24, 45, 13, 37, 8.5, 30, 7, 22}, ink);
			line({12, 10, 36, 10, 36, 22, 34.5, 28.5, 31, 33.5, 24, 39, 17, 33.5, 13.5, 28.5, 12, 22}, 2.2f, ground, true);
			break;

		case 2:		// Infantry: a combat helmet seen from the side, with its chin strap.
			poly({5, 30, 5.5, 24, 8, 18, 12, 13, 18, 9.5, 24, 8.5, 30, 9.5, 36, 13, 40, 18, 42.5, 24, 43, 30, 46, 30, 46, 34, 2, 34, 2, 30}, ink);
			line({6, 29.5, 42, 29.5}, 1.6f, ground, false);
			line({14, 34, 17, 40, 23, 43, 29, 41, 33, 34}, 2.6f, ink, false);
			break;

		case 3:		// Vehicles: a tank in profile, turret and barrel over a tracked hull.
			poly({14, 18, 31, 18, 34, 27, 11, 27}, ink);
			poly({31, 20, 46, 20, 46, 24, 32, 24}, ink);
			poly({7, 28, 41, 28, 45, 33, 41, 41, 7, 41, 3, 33}, ink);
			for (int wheel = 0; wheel < 5; wheel++) {
				canvas.Ellipse(x + (11.0f + wheel * 6.5f) * s, y + 35.5f * s, 2.6f * s, 2.6f * s, ground);
			}
			break;

		default:
			break;
	}
}


/// <summary>
/// Finds the largest size, down to a floor, at which a line of text fits a width.
/// </summary>
float Fit_Size(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float floor, float width, float tracking = 0.0f)
{
	while (size > floor && canvas.Measure(text, font, size, tracking) > width) {
		size -= 1.0f;
	}
	return(size);
}


/// <summary>
/// Reports the width of the widest digit in a font at a size, measured once.
/// </summary>
float Digit_Cell(ShellCanvasClass & canvas, ShellFontType font, float size)
{
	static std::unordered_map<int, float> _cells;
	int key = (int)font * 100000 + (int)(size * 4.0f + 0.5f);
	auto found = _cells.find(key);
	if (found != _cells.end()) {
		return(found->second);
	}
	float widest = 0.0f;
	char digit[2] = {'0', '\0'};
	for (int value = 0; value < 10; value++) {
		digit[0] = (char)('0' + value);
		widest = std::max(widest, canvas.Measure(digit, font, size));
	}
	_cells[key] = widest;
	return(widest);
}


/// <summary>
/// Measures a line of text laid out with every digit in a cell of the same width.
/// </summary>
float Number_Width(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size)
{
	float cell = Digit_Cell(canvas, font, size);
	float width = 0.0f;
	char one[2] = {'\0', '\0'};
	for (char const * at = text; *at != '\0'; at++) {
		if (*at >= '0' && *at <= '9') {
			width += cell;
		} else {
			one[0] = *at;
			width += (*at == ' ') ? cell * 0.5f : canvas.Measure(one, font, size);
		}
	}
	return(width);
}


/// <summary>
/// Draws a line of text whose digits each sit right-aligned in a cell of the same width, so
/// that nothing shifts as a number ticks in a font whose digits differ in width.
/// </summary>
/// <returns>float; The width of the line.</returns>
float Number(ShellCanvasClass & canvas, float x, float y, char const * text, ShellFontType font, float size, unsigned rgb,
	ShellAlignType align = SHELL_ALIGN_LEFT, int alpha = 255)
{
	float total = Number_Width(canvas, text, font, size);
	if (align == SHELL_ALIGN_CENTER) {
		x -= total / 2.0f;
	} else if (align == SHELL_ALIGN_RIGHT) {
		x -= total;
	}
	float cell = Digit_Cell(canvas, font, size);
	char one[2] = {'\0', '\0'};
	for (char const * at = text; *at != '\0'; at++) {
		one[0] = *at;
		if (*at >= '0' && *at <= '9') {
			canvas.Text(x + cell, y, one, font, size, rgb, SHELL_ALIGN_RIGHT, 0.0f, alpha);
			x += cell;
		} else if (*at == ' ') {
			x += cell * 0.5f;
		} else {
			x += canvas.Text(x, y, one, font, size, rgb, SHELL_ALIGN_LEFT, 0.0f, alpha);
		}
	}
	return(total);
}


/// <summary>
/// Finds the largest size, down to a floor, at which a fixed-cell number fits a width.
/// </summary>
float Fit_Number(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float floor, float width)
{
	while (size > floor && Number_Width(canvas, text, font, size) > width) {
		size -= 1.0f;
	}
	return(size);
}


/// <summary>
/// How far a line that overflows its place by the given amount is shifted left at a travelled
/// distance: it rests at its start, scrolls until its end shows, rests again, then starts over.
/// </summary>
float Marquee_Shift(float travelled, float overflow, float rest)
{
	if (overflow <= 0.0f) return(0.0f);
	float at = fmodf(travelled, overflow + 2.0f * rest) - rest;
	return(at < 0.0f ? 0.0f : (at > overflow ? overflow : at));
}


/// <summary>
/// Draws a line of text that is too wide for its place as a scrolling line, so that all of
/// it is read in turn and none of it is cut. The clip is put back to the given rectangle.
/// </summary>
void Scroll_Text(ShellCanvasClass & canvas, float x, float y, float room, float height, char const * text, ShellFontType font, float size, unsigned rgb,
	float clipx, float clipy, float clipw, float cliph, float speed = 4.0f)
{
	float shift = Marquee_Shift((timeGetTime() / 100) * speed, canvas.Measure(text, font, size) - room, 12.0f * speed);
	canvas.Set_Clip(x, y, room, height);
	canvas.Text(x - shift, y, text, font, size, rgb);
	canvas.Set_Clip(clipx, clipy, clipw, cliph);
}


/// <summary>
/// Shortens a line of text with an ellipsis until it fits a width.
/// </summary>
std::string Ellipsis(ShellCanvasClass & canvas, char const * text, ShellFontType font, float size, float width)
{
	std::string line = text;
	if (canvas.Measure(line.c_str(), font, size) <= width) {
		return(line);
	}
	while (line.size() > 1) {
		line.pop_back();
		std::string trial = line + "...";
		if (canvas.Measure(trial.c_str(), font, size) <= width) {
			return(trial);
		}
	}
	return(line);
}


inline uint16_t To_16(uint32_t pixel, bool is565)
{
	/*
	**	Never pure black. The presenter tells interface pixels from the battlefield by what
	**	a draw changed, so a pure black pixel over black shroud would not count as interface
	**	and the shroud would be laid over it. The darkest value written is one step off.
	*/
	uint16_t value;
	if (is565) {
		value = (uint16_t)(((pixel >> 8) & 0xF800) | ((pixel >> 5) & 0x07E0) | ((pixel >> 3) & 0x001F));
	} else {
		value = (uint16_t)(((pixel >> 9) & 0x7C00) | ((pixel >> 6) & 0x03E0) | ((pixel >> 3) & 0x001F));
	}
	return(value != 0 ? value : (uint16_t)0x0020);
}


/// <summary>
/// Copies a rectangle of a canvas onto a 16-bit surface.
/// </summary>
void Copy_Canvas(ShellCanvasClass const & canvas, int sx, int sy, int width, int height, Surface & surface, int dx, int dy)
{
	if (sx < 0) { width += sx; dx -= sx; sx = 0; }
	if (sy < 0) { height += sy; dy -= sy; sy = 0; }
	width = std::min(width, std::min(canvas.Get_Width() - sx, surface.Get_Width() - dx));
	height = std::min(height, std::min(canvas.Get_Height() - sy, surface.Get_Height() - dy));
	if (width <= 0 || height <= 0 || dx < 0 || dy < 0 || surface.Bytes_Per_Pixel() != 2) {
		return;
	}

	CompositeDirty_Push_Known_Lock();
	uint8_t * dest = (uint8_t *)surface.Lock();
	if (dest != nullptr) {
		bool is565 = Shell_Surface_Is_565();
		int stride = surface.Stride();
		uint32_t const * pixels = canvas.Get_Pixels();
		int pitch = canvas.Get_Width();
		for (int row = 0; row < height; row++) {
			uint32_t const * source = pixels + (size_t)(sy + row) * pitch + sx;
			uint16_t * target = (uint16_t *)(dest + (size_t)(dy + row) * stride) + dx;
			for (int column = 0; column < width; column++) {
				target[column] = To_16(source[column], is565);
			}
		}
		surface.Unlock();
	}
	CompositeDirty_Pop_Known_Lock();
}


/// <summary>
/// Copies a rectangle of the sidebar canvas to the sidebar surface and on to the visible page.
/// Only the rectangle named is marked for the presenter, so a change to one card uploads
/// one card.
/// </summary>
void Push_Rect(int x, int y, int width, int height)
{
	if (_Canvas == nullptr || SidebarSurface == NULL) return;
	x = std::max(0, x);
	y = std::max(0, y);
	width = std::min(width, _Width - x);
	height = std::min(height, _Height - y);
	if (width <= 0 || height <= 0) return;

	Copy_Canvas(*_Canvas, x, y, width, height, *SidebarSurface, x, y);
	Rect rect(x, y, width, height);
	CompositeDirty_Mark_Surface(SidebarSurface, rect);
	if (GameActive && ScenarioActive && VisibleSurface != NULL) {
		VisibleSurface->Blit_From(Rect(SidebarRect.X + x, y, width, height), *SidebarSurface, rect);
	}
}


Rect Piece_Rect(HudPieceStruct const & piece)
{
	int left = (int)floorf(piece.X * _Scale);
	int top = (int)floorf(piece.Y * _Scale);
	int right = (int)ceilf((piece.X + piece.W) * _Scale);
	int bottom = (int)ceilf((piece.Y + piece.H) * _Scale);
	return(Rect(left, top, right - left, bottom - top));
}


void Set_Piece(int index, float x, float y, float w, float h)
{
	_Pieces[index].X = x;
	_Pieces[index].Y = y;
	_Pieces[index].W = w;
	_Pieces[index].H = h;
	_Pieces[index].Key = 0;
	_Pieces[index].IsValid = false;
}


std::mutex _CameoNameLock;
std::unordered_map<void const *, std::string> _CameoNames;
size_t const HD_CAMEO_BUDGET = HUD_CAMEO_BUDGET_BYTES;

}	// namespace


void Hud_Note_Shape_Name(char const * filename, void const * shape)
{
	if (filename == nullptr || shape == nullptr) return;
	std::string const stem = Hud_Normalize_Cameo_Stem(filename);
	if (stem.empty()) return;

	std::lock_guard<std::mutex> lock(_CameoNameLock);
	_CameoNames[shape] = stem;
}


namespace {


std::string Exe_Cameo_Folder(void)
{
	char path[MAX_PATH];
	DWORD length = GetModuleFileNameA(NULL, path, MAX_PATH);
	char * slash = (length > 0 && length < MAX_PATH) ? strrchr(path, '\\') : nullptr;
	if (slash == nullptr) {
		return(std::string("Cameos\\"));
	}
	slash[1] = '\0';
	return(std::string(path) + "Cameos\\");
}


bool Load_CCFile_Bytes(char const * filename, std::vector<uint8_t> & out)
{
	out.clear();
	if (filename == nullptr || filename[0] == '\0') {
		return(false);
	}
	CCFileClass file(filename);
	if (!file.Is_Available() || !file.Open(FileClass::READ)) {
		return(false);
	}
	int const size = file.Size();
	bool ok = false;
	if (size > 0 && size <= 32 * 1024 * 1024) {
		out.resize(static_cast<size_t>(size));
		ok = (file.Read(out.data(), size) == size);
	}
	file.Close();
	if (!ok) {
		out.clear();
	}
	return(ok);
}


bool Load_Pcx_Cameo_Pixels(char const * filename, std::vector<uint32_t> & pixels, int & width, int & height)
{
	pixels.clear();
	width = 0;
	height = 0;
	if (filename == nullptr || filename[0] == '\0') {
		return(false);
	}
	CCFileClass file(filename);
	if (!file.Is_Available()) {
		return(false);
	}
	PaletteClass pal;
	Surface * pcx = Read_PCX_File(file, &pal);
	if (pcx == NULL) {
		return(false);
	}
	int const w = pcx->Get_Width();
	int const h = pcx->Get_Height();
	int const bpp = pcx->Bytes_Per_Pixel();
	int const stride = pcx->Stride();
	uint8_t const * source = static_cast<uint8_t const *>(pcx->Lock());
	bool ok = false;
	if (source != nullptr && Hud_Cameo_Dimensions_Valid(w, h) && (bpp == 1 || bpp == 2)) {
		bool const is565 = Shell_Surface_Is_565();
		pixels.resize(static_cast<size_t>(w) * static_cast<size_t>(h));
		for (int y = 0; y < h; y++) {
			uint8_t const * row = source + static_cast<size_t>(y) * stride;
			for (int x = 0; x < w; x++) {
				if (bpp == 1) {
					RGBClass const & c = pal[row[x]];
					pixels[static_cast<size_t>(y) * w + x] = 0xFF000000u
						| (static_cast<uint32_t>(c.Get_Red()) << 16)
						| (static_cast<uint32_t>(c.Get_Green()) << 8)
						| static_cast<uint32_t>(c.Get_Blue());
				} else {
					unsigned const p = reinterpret_cast<uint16_t const *>(row)[x];
					unsigned red;
					unsigned green;
					unsigned blue;
					if (is565) {
						red = (p >> 11) & 0x1F;
						green = (p >> 5) & 0x3F;
						blue = p & 0x1F;
						red = (red << 3) | (red >> 2);
						green = (green << 2) | (green >> 4);
						blue = (blue << 3) | (blue >> 2);
					} else {
						red = (p >> 10) & 0x1F;
						green = (p >> 5) & 0x1F;
						blue = p & 0x1F;
						red = (red << 3) | (red >> 2);
						green = (green << 3) | (green >> 2);
						blue = (blue << 3) | (blue >> 2);
					}
					pixels[static_cast<size_t>(y) * w + x] = 0xFF000000u | (red << 16) | (green << 8) | blue;
				}
			}
		}
		width = w;
		height = h;
		ok = true;
	}
	if (source != nullptr) {
		pcx->Unlock();
	}
	delete pcx;
	return(ok);
}


bool Build_Bitmap_Cameo_Entry(std::vector<uint32_t> const & pixels, int width, int height, int base_w, int base_h, HudCameoStruct & entry)
{
	if (!Hud_Cameo_Dimensions_Valid(width, height) || pixels.size() != static_cast<size_t>(width) * static_cast<size_t>(height)) {
		return(false);
	}
	entry.Width = base_w * _CameoScale;
	entry.Height = base_h * _CameoScale;
	entry.SourceWidth = width;
	entry.SourceHeight = height;
	entry.Normal.resize(pixels.size());
	entry.Dim.resize(pixels.size());
	for (size_t at = 0; at < pixels.size(); at++) {
		uint32_t pixel = pixels[at];
		unsigned alpha = pixel >> 24;
		unsigned red = (((pixel >> 16) & 255) * alpha + 127) / 255;
		unsigned green = (((pixel >> 8) & 255) * alpha + 127) / 255;
		unsigned blue = ((pixel & 255) * alpha + 127) / 255;
		unsigned grey = (red * 77 + green * 150 + blue * 29) >> 8;
		unsigned dim = 5 + (grey * 90) / 255;
		entry.Normal[at] = 0xFF000000u | (red << 16) | (green << 8) | blue;
		entry.Dim[at] = 0xFF000000u | (dim << 16) | ((dim + 1) << 8) | (dim + 2);
	}
	return(true);
}


bool Decode_Bitmap_For_Stem(std::string const & stem, std::vector<uint32_t> & pixels, int & width, int & height)
{
	if (stem.empty()) {
		return(false);
	}

	// 1. Cameos\<STEM>.PNG beside executable (or CCFile search paths).
	std::string const cameos_rel = "Cameos\\" + stem + ".PNG";
	std::string const cameos_disk = Exe_Cameo_Folder() + stem + ".PNG";
	if (GetFileAttributesA(cameos_disk.c_str()) != INVALID_FILE_ATTRIBUTES) {
		if (Image_Read(cameos_disk.c_str(), pixels, width, height) && Hud_Cameo_Dimensions_Valid(width, height)) {
			return(true);
		}
		DebugString("HUD cameo %s: Cameos\\%s.PNG could not be used (%dx%d).\n", stem.c_str(), stem.c_str(), width, height);
	}
	std::vector<uint8_t> bytes;
	if (Load_CCFile_Bytes(cameos_rel.c_str(), bytes) && Image_Read_Memory(bytes.data(), bytes.size(), pixels, width, height)
		&& Hud_Cameo_Dimensions_Valid(width, height)) {
		return(true);
	}

	// 2. CCFileClass("<STEM>.PNG").
	std::string const png_name = stem + ".PNG";
	if (Load_CCFile_Bytes(png_name.c_str(), bytes) && Image_Read_Memory(bytes.data(), bytes.size(), pixels, width, height)
		&& Hud_Cameo_Dimensions_Valid(width, height)) {
		return(true);
	}

	// 3. CCFileClass("<STEM>.PCX").
	std::string const pcx_name = stem + ".PCX";
	if (Load_Pcx_Cameo_Pixels(pcx_name.c_str(), pixels, width, height) && Hud_Cameo_Dimensions_Valid(width, height)) {
		return(true);
	}
	return(false);
}


bool Load_Bitmap_Cameo_By_Stem(std::string const & stem, int base_w, int base_h, HudCameoStruct & entry)
{
	std::vector<uint32_t> pixels;
	int width = 0;
	int height = 0;
	if (!Decode_Bitmap_For_Stem(stem, pixels, width, height)) {
		return(false);
	}
	return(Build_Bitmap_Cameo_Entry(pixels, width, height, base_w, base_h, entry));
}


/// <summary>
/// Makes room for one more HD cameo by dropping the least recently fetched ones across both
/// the pointer and stem caches, never evicting one fetched in the last second.
/// </summary>
void Trim_Hd_Cameos(size_t incoming)
{
	unsigned const now = Spawner_Render_Clock_Ms();
	for (;;) {
		size_t bytes = incoming;
		auto oldest_ptr = _Cameos.end();
		unsigned oldest_ptr_age = 0u;
		for (auto it = _Cameos.begin(); it != _Cameos.end(); ++it) {
			if (it->second.SourceWidth <= 0) continue;
			bytes += it->second.Normal.size() * 2 * sizeof(uint32_t);
			unsigned const age = now - it->second.Used;
			if (age >= 1000u && (oldest_ptr == _Cameos.end() || age > oldest_ptr_age)) {
				oldest_ptr = it;
				oldest_ptr_age = age;
			}
		}
		auto oldest_name = _CameosByName.end();
		unsigned oldest_name_age = 0u;
		for (auto it = _CameosByName.begin(); it != _CameosByName.end(); ++it) {
			if (it->second.SourceWidth <= 0) continue;
			bytes += it->second.Normal.size() * 2 * sizeof(uint32_t);
			unsigned const age = now - it->second.Used;
			if (age >= 1000u && (oldest_name == _CameosByName.end() || age > oldest_name_age)) {
				oldest_name = it;
				oldest_name_age = age;
			}
		}
		if (bytes <= HD_CAMEO_BUDGET || (oldest_ptr == _Cameos.end() && oldest_name == _CameosByName.end())) {
			return;
		}
		if (oldest_name != _CameosByName.end() && (oldest_ptr == _Cameos.end() || oldest_name_age >= oldest_ptr_age)) {
			_CameosByName.erase(oldest_name);
		} else {
			_Cameos.erase(oldest_ptr);
		}
	}
}


/// <summary>
/// Draws a cameo into a design-unit rectangle. An HD picture is shrunk with an area filter
/// (and never blurred when enlarged); the original keeps the canvas's usual scaling.
/// </summary>
void Draw_Cameo(ShellCanvasClass & canvas, HudCameoStruct const & cameo, bool dim, float x, float y, float width, float height)
{
	std::vector<uint32_t> const & pixels = dim ? cameo.Dim : cameo.Normal;
	if (cameo.SourceWidth > 0) {
		canvas.Draw_Pixels(pixels.data(), cameo.SourceWidth, cameo.SourceHeight, x, y, width, height, 255, true);
	} else {
		canvas.Draw_Pixels(pixels.data(), cameo.Width, cameo.Height, x, y, width, height);
	}
}


bool Rasterize_Shape_Cameo(ShapeSet const * shape, HudCameoStruct & entry)
{
	if (shape == nullptr || CameoDrawer == NULL) {
		return(false);
	}
	int const width = shape->Get_Width();
	int const height = shape->Get_Height();
	if (width <= 0 || height <= 0 || width > 256 || height > 256 || shape->Get_Count() <= 0) {
		return(false);
	}
	DSurface work(width, height);
	work.Fill(0);
	Draw_Shape(work, *CameoDrawer, shape, 0, Point2D(0, 0), Rect(0, 0, width, height), ShapeFlags_Type(SHAPE_WIN_REL));
	uint8_t const * source = (uint8_t const *)work.Lock();
	bool ok = false;
	if (source != nullptr && work.Bytes_Per_Pixel() == 2) {
		bool is565 = Shell_Surface_Is_565();
		int stride = work.Stride();
		int scale = _CameoScale;
		entry.Width = width * scale;
		entry.Height = height * scale;
		entry.Normal.resize((size_t)entry.Width * entry.Height);
		entry.Dim.resize((size_t)entry.Width * entry.Height);
		for (int y = 0; y < height; y++) {
			uint16_t const * row = (uint16_t const *)(source + (size_t)y * stride);
			for (int x = 0; x < width; x++) {
				unsigned pixel = row[x];
				unsigned red;
				unsigned green;
				unsigned blue;
				if (is565) {
					red = (pixel >> 11) & 0x1F;
					green = (pixel >> 5) & 0x3F;
					blue = pixel & 0x1F;
					red = (red << 3) | (red >> 2);
					green = (green << 2) | (green >> 4);
					blue = (blue << 3) | (blue >> 2);
				} else {
					red = (pixel >> 10) & 0x1F;
					green = (pixel >> 5) & 0x1F;
					blue = pixel & 0x1F;
					red = (red << 3) | (red >> 2);
					green = (green << 3) | (green >> 2);
					blue = (blue << 3) | (blue >> 2);
				}
				uint32_t normal = 0xFF000000u | (red << 16) | (green << 8) | blue;
				unsigned grey = (red * 77 + green * 150 + blue * 29) >> 8;
				unsigned dim = 5 + (grey * 90) / 255;
				uint32_t dimmed = 0xFF000000u | (dim << 16) | ((dim + 1) << 8) | (dim + 2);
				for (int sy = 0; sy < scale; sy++) {
					size_t base = (size_t)(y * scale + sy) * entry.Width + (size_t)x * scale;
					for (int sx = 0; sx < scale; sx++) {
						entry.Normal[base + sx] = normal;
						entry.Dim[base + sx] = dimmed;
					}
				}
			}
		}
		ok = true;
	}
	if (source != nullptr) {
		work.Unlock();
	}
	return(ok);
}


bool Stem_Has_Art(std::string const & stem)
{
	if (stem.empty()) {
		return(false);
	}
	if (GetFileAttributesA((Exe_Cameo_Folder() + stem + ".PNG").c_str()) != INVALID_FILE_ATTRIBUTES) {
		return(true);
	}
	if (CCFileClass(("Cameos\\" + stem + ".PNG").c_str()).Is_Available()) {
		return(true);
	}
	if (CCFileClass((stem + ".PNG").c_str()).Is_Available()) {
		return(true);
	}
	if (CCFileClass((stem + ".PCX").c_str()).Is_Available()) {
		return(true);
	}
	return(MixFileClass::Retrieve_Or_Loose((stem + ".SHP").c_str()) != NULL);
}


std::string Cameo_Stem_For_House(TechnoTypeClass const * obj, HouseClass const * house)
{
	if (obj == NULL) {
		return(std::string());
	}
	obj = obj->Effective_Cameo_Type();
	bool const is_nod = (house != NULL) && (house->ActLike == HOUSE_BAD || (house->Class != NULL && (house->Class->Side == SIDE_NOD || house->Class->House == HOUSE_BAD)));
	if (is_nod) {
		char buffer[64];
		if (ArtINI.Get_String(obj->Graphic_Name(), "NodCameo", "", buffer, sizeof(buffer)) > 0) {
			std::string const nod_stem = Hud_Normalize_Cameo_Stem(buffer);
			if (Stem_Has_Art(nod_stem)) {
				return(nod_stem);
			}
		}
	}
	return(Hud_Normalize_Cameo_Stem((char const *)obj->CameoFilename));
}


std::string Cameo_Stem_For_Player(TechnoTypeClass const * obj)
{
	return(Cameo_Stem_For_House(obj, PlayerPtr));
}


/// <summary>
/// Fetches a cameo as pixels at the HUD's whole-number scale, normal and dimmed.
/// Probes bitmap overrides by stem (Cameos\&lt;STEM&gt;.PNG -&gt; &lt;STEM&gt;.PNG -&gt; &lt;STEM&gt;.PCX)
/// before falling back to the SHP shape set.
/// </summary>
HudCameoStruct const * Fetch_Cameo(char const * stem, ShapeSet const * shape)
{
	std::string key = Hud_Normalize_Cameo_Stem(stem);
	if (key.empty() && shape != nullptr) {
		std::lock_guard<std::mutex> lock(_CameoNameLock);
		auto known = _CameoNames.find(shape);
		if (known != _CameoNames.end()) {
			key = known->second;
		}
	}

	if (!key.empty()) {
		auto found = _CameosByName.find(key);
		if (found != _CameosByName.end()) {
			if (found->second.SourceWidth > 0) {
				found->second.Used = Spawner_Render_Clock_Ms();
			}
			return(found->second.Width > 0 ? &found->second : nullptr);
		}

		HudCameoStruct entry;
		entry.Width = 0;
		entry.Height = 0;
		entry.SourceWidth = 0;
		entry.SourceHeight = 0;
		entry.Used = Spawner_Render_Clock_Ms();

		int const base_w = (shape != nullptr && shape->Get_Width() > 0 && shape->Get_Width() <= 256) ? shape->Get_Width() : 64;
		int const base_h = (shape != nullptr && shape->Get_Height() > 0 && shape->Get_Height() <= 256) ? shape->Get_Height() : 48;
		if (Load_Bitmap_Cameo_By_Stem(key, base_w, base_h, entry)) {
			Trim_Hd_Cameos(entry.Normal.size() * 2 * sizeof(uint32_t));
			auto kept = _CameosByName.emplace(key, std::move(entry)).first;
			return(&kept->second);
		}
		if (shape != nullptr) {
			Rasterize_Shape_Cameo(shape, entry);
		}
		auto kept = _CameosByName.emplace(key, std::move(entry)).first;
		return(kept->second.Width > 0 ? &kept->second : nullptr);
	}

	if (shape == nullptr || CameoDrawer == NULL) {
		return(nullptr);
	}
	auto found = _Cameos.find(shape);
	if (found != _Cameos.end()) {
		if (found->second.SourceWidth > 0) {
			found->second.Used = Spawner_Render_Clock_Ms();
		}
		return(found->second.Width > 0 ? &found->second : nullptr);
	}

	HudCameoStruct entry;
	entry.Width = 0;
	entry.Height = 0;
	entry.SourceWidth = 0;
	entry.SourceHeight = 0;
	entry.Used = Spawner_Render_Clock_Ms();
	Rasterize_Shape_Cameo(shape, entry);
	auto kept = _Cameos.emplace(shape, std::move(entry)).first;
	return(kept->second.Width > 0 ? &kept->second : nullptr);
}


HudCameoStruct const * Fetch_Cameo(ShapeSet const * shape)
{
	return(Fetch_Cameo(nullptr, shape));
}


/// <summary>
/// Writes cameo pixels straight into the sidebar canvas, in device pixels, clipped to a rectangle.
/// </summary>
void Blit_Cameo(std::vector<uint32_t> const & pixels, int width, int height, int dx, int dy, Rect const & clip)
{
	if (_Canvas == nullptr || pixels.empty()) return;
	_Canvas->Sync();
	uint32_t * dest = _Canvas->Get_Pixels();
	int pitch = _Canvas->Get_Width();
	int left = std::max(std::max(dx, clip.X), 0);
	int top = std::max(std::max(dy, clip.Y), 0);
	int right = std::min(std::min(dx + width, clip.X + clip.Width), _Canvas->Get_Width());
	int bottom = std::min(std::min(dy + height, clip.Y + clip.Height), _Canvas->Get_Height());
	for (int y = top; y < bottom; y++) {
		memcpy(dest + (size_t)y * pitch + left, pixels.data() + (size_t)(y - dy) * width + (left - dx), (size_t)(right - left) * sizeof(uint32_t));
	}
}


// The queues the local player's selection mirrors (buildqueue.h): the kind and the queues in ascending order. Local interface state only.
int _MirrorKind = -1;
int _MirrorQueues[BuildQueue::GROUP_MAX];
int _MirrorCount = 0;
unsigned _MirrorLeft = 0;			// The selection a click on a queue chip left the group of.
bool _MirrorLeftSet = false;


int Mirror_Kind_Of(RTTIType rtti)
{
	switch (rtti) {
		case RTTI_INFANTRY:
		case RTTI_INFANTRYTYPE:		return(BuildQueue::KIND_INFANTRY);
		case RTTI_UNIT:
		case RTTI_UNITTYPE:			return(BuildQueue::KIND_UNIT);
		default:					break;
	}
	return(-1);
}


int Mirror_Slot_Of(int kind)
{
	return((kind == BuildQueue::KIND_INFANTRY) ? BuildQueue::SLOT_INFANTRY : BuildQueue::SLOT_UNIT);
}


// Whether commands for items of this kind go to a group of queues now.
bool Mirror_Applies(RTTIType rtti)
{
	return(PlayerPtr != NULL && _MirrorCount >= 2 && Mirror_Kind_Of(rtti) == _MirrorKind);
}


// A cameo shows the group's total count and the progress of the furthest-along queue.
void Mirror_Cameo(HudCardStruct & card, TechnoTypeClass const * obj)
{
	if (!Mirror_Applies(obj->RTTI)) {
		return;
	}
	BuildQueue::Entry entries[BuildQueue::GROUP_MAX];
	for (int i = 0; i < _MirrorCount; i++) {
		FactoryClass * factory = PlayerPtr->Build_Queue_Factory(Mirror_Slot_Of(_MirrorKind), _MirrorQueues[i]);
		entries[i] = BuildQueue::Entry{0, false, 0, false, false, false};
		if (factory != NULL) {
			entries[i].Total = factory->Total(obj);
			entries[i].Producing = factory->Is_Currently_Producing(obj);
			entries[i].Stage = std::clamp(factory->Completion(), 0, (int)FactoryClass::STEP_COUNT);
			entries[i].Building = factory->Is_Building();
			entries[i].Ready = factory->Has_Completed();
			entries[i].Hold = !entries[i].Building && !entries[i].Ready;
		}
	}
	BuildQueue::Cameo const group = BuildQueue::Combine(entries, _MirrorCount);
	card.Count = group.Count;
	if (group.State != BuildQueue::CAMEO_IDLE) {
		card.Stage = group.Stage;
		if (group.State == BuildQueue::CAMEO_READY) {
			card.State = CARD_READY;
			strcpy(card.Badge, "READY");
		} else if (group.State == BuildQueue::CAMEO_HOLD) {
			card.State = CARD_HOLD;
			strcpy(card.Badge, "ON HOLD");
		} else {
			card.State = CARD_BUILDING;
			sprintf(card.Badge, "%d%%", card.Stage * 100 / FactoryClass::STEP_COUNT);
		}
	}
}


/// <summary>
/// Works out what one build item shows: its state, progress, queued count and badge.
/// This follows the old sidebar strip's own rules, so the cards agree with what a click does.
/// </summary>
void Gather_Item(HudCardStruct & card, RTTIType type, int id, FactoryClass * linked)
{
	memset(&card, 0, sizeof(card));
	card.State = CARD_EMPTY;
	card.Type = type;
	card.ID = id;
	card.Factory = linked;
	if (PlayerPtr == NULL) {
		return;
	}

	if (type == RTTI_SPECIAL) {
		if ((unsigned)id >= (unsigned)PlayerPtr->SuperWeapon.Count() || PlayerPtr->SuperWeapon[id] == NULL) {
			return;
		}
		SuperClass * super = PlayerPtr->SuperWeapon[id];
		strncpy(card.Name, SuperWeaponTypes[id]->Full_Name(), sizeof(card.Name) - 1);
		card.Cameo = Map.Column[0].Get_Special_Cameo(SuperWeaponType(id));
		strncpy(card.Stem, (char const *)SuperWeaponTypes[id]->SidebarImage, sizeof(card.Stem) - 1);
		card.Stage = std::clamp(super->Anim_Stage(), 0, (int)FactoryClass::STEP_COUNT);
		if (super->Can_Place()) {
			card.State = CARD_READY;
			strcpy(card.Badge, "READY");
		} else {
			card.State = CARD_CHARGING;
			char const * state = super->State_String();
			if (state != NULL && *state != '\0') {
				strncpy(card.Badge, state, sizeof(card.Badge) - 1);
				Upper(card.Badge);
			} else {
				sprintf(card.Badge, "%d%%", card.Stage * 100 / FactoryClass::STEP_COUNT);
			}
		}
		return;
	}

	TechnoTypeClass const * obj = Fetch_Techno_Type(type, id);
	if (obj == NULL) {
		return;
	}
	strncpy(card.Name, obj->Full_Name(), sizeof(card.Name) - 1);
	card.Cost = obj->Cost_Of(PlayerPtr);
	card.Cameo = Sidebar_Cameo_For_Player(obj);
	strncpy(card.Stem, Cameo_Stem_For_Player(obj).c_str(), sizeof(card.Stem) - 1);
	card.State = CARD_IDLE;

	if (linked != NULL) {
		card.Stage = std::clamp(linked->Completion(), 0, (int)FactoryClass::STEP_COUNT);
		if (linked->Has_Completed()) {
			card.State = CARD_READY;
			strcpy(card.Badge, "READY");
		} else if (!linked->Is_Building()) {
			card.State = CARD_HOLD;
			strcpy(card.Badge, "ON HOLD");
		} else {
			card.State = CARD_BUILDING;
			sprintf(card.Badge, "%d%%", card.Stage * 100 / FactoryClass::STEP_COUNT);
		}
	} else {
		if (PlayerPtr->Is_Threat_Node_Spent(obj)) {
			card.State = CARD_LOCK;
			strcpy(card.Badge, PlayerPtr->IsThreatNodeLost ? "LOST" : "BUILT");
		} else if (PlayerPtr->Is_Plug_Limited(obj)) {
			card.State = CARD_LOCK;
			strcpy(card.Badge, "LIMIT");
		} else if (PlayerPtr->Is_Pad_Aircraft_Full(obj) && obj->Who_Can_Build_Me(true, true, true, PlayerPtr) != NULL) {
			card.State = CARD_LOCK;
			strcpy(card.Badge, "NO PAD");
		} else if (obj->Who_Can_Build_Me(true, true, true, PlayerPtr) == NULL || PlayerPtr->Can_Build(obj, false, false) == -1) {
			card.State = CARD_LOCK;
			strcpy(card.Badge, "LOCK");
		} else if (obj->RTTI == RTTI_BUILDINGTYPE && PlayerPtr->Fetch_Factory(type, id) != NULL && PlayerPtr->Fetch_Factory(type, id)->Is_Building_Queue_Full()) {
			card.State = CARD_BUSY;
			strcpy(card.Badge, "BUSY");
		} else if ((Options.AutoAssignUpgrades && obj->RTTI == RTTI_BUILDINGTYPE && PlayerPtr->Upgrade_Slot_Missing((BuildingTypeClass const *)obj)) || PlayerPtr->Is_Upgrade_Queue_Full(obj)) {
			card.State = CARD_LOCK;
			strcpy(card.Badge, "NO SLOT");
		}
	}

	int oid = (obj->RTTI == RTTI_BUILDINGTYPE) ? id : -1;
	FactoryClass * factory = PlayerPtr->Fetch_Factory(obj->RTTI, oid);
	if (factory != NULL) {
		int total = factory->Total(obj);
		if (total > 1 || (total > 0 && !factory->Is_Currently_Producing(obj))) {
			card.Count = total;
		}
	}

	Mirror_Cameo(card, obj);

	// A wall plan shows on its card as a stock build does: its lines in the count, its clock or ON HOLD (buildplan.h).
	int lines = 0;
	int stage = 0;
	bool hold = false;
	if (obj->RTTI == RTTI_BUILDINGTYPE && BuildPlan::Cameo_State((BuildingTypeClass const *)obj, lines, stage, hold)) {
		int const total = (factory != NULL ? factory->Total(obj) : 0) + lines;
		if (total > 1) {
			card.Count = total;
		}
		if (linked == NULL && card.State == CARD_IDLE) {
			card.Stage = std::clamp(stage, 0, (int)FactoryClass::STEP_COUNT);
			if (hold) {
				card.State = CARD_HOLD;
				strcpy(card.Badge, "ON HOLD");
			} else {
				card.State = CARD_BUILDING;
				sprintf(card.Badge, "%d%%", card.Stage * 100 / FactoryClass::STEP_COUNT);
			}
		}
	}
}


unsigned long long Card_Key(HudCardStruct const & card)
{
	unsigned long long key = 1469598103934665603ULL;
	key = Hash_Add(key, (unsigned)card.State);
	key = Hash_Add(key, (unsigned)card.Type);
	key = Hash_Add(key, (unsigned)card.ID);
	key = Hash_Add(key, (unsigned)card.Stage);
	key = Hash_Add(key, (unsigned)card.Count);
	key = Hash_Add(key, (unsigned)card.Cost);
	key = Hash_Add(key, (unsigned long long)(uintptr_t)card.Cameo);
	key = Hash_Text(key, card.Stem);
	key = Hash_Text(key, card.Badge);
	key = Hash_Text(key, card.Name);
	key = Hash_Add(key, (unsigned)card.Queue);
	return(key);
}


/// <summary>
/// Is the grid-key option on? Set by the Accessibility page: SUN.INI [Accessibility] HudGridKeys, yes unless set to no.
/// </summary>
bool Grid_Keys_On(void)
{
	return(AccessOptions.HudGridKeys);
}


/// <summary>
/// Gives each place in the build grid a key, in reading order, from the letters the engine
/// does not use: not Q, W, E, R (the tabs) or Z (waypoint mode), which the main loop takes
/// whatever else is bound, and not any key the keyboard file has bound to a command. A key
/// bound to something later is dropped and the rest slide up.
/// </summary>
void Assign_Grid_Keys(void)
{
	static char const candidates[] = "ASDFGHJKLXCVNMT";		// Y U P O I are kept for the selection panel.
	static int const codes[] = {KN_A, KN_S, KN_D, KN_F, KN_G, KN_H, KN_J, KN_K, KN_L, KN_X, KN_C, KN_V, KN_N, KN_M, KN_T};
	int next = 0;
	for (int slot = 0; slot < HUD_CARDS; slot++) {
		_GridChip[slot][0] = '\0';
		_GridCode[slot] = 0;
		if (!Grid_Keys_On()) continue;
		while (next < 15 && HotkeyCommands.Is_Present(codes[next])) {
			next++;
		}
		if (next >= 15) break;
		_GridChip[slot][0] = candidates[next];
		_GridChip[slot][1] = '\0';
		_GridCode[slot] = codes[next];
		next++;
	}
}


/// <summary>
/// What the sidebar shows for the local player: 0 for a player's own sidebar, 1 for a
/// spectator watching no house, 2 for a spectator watching one (observerview.h).
/// </summary>
int Spectate_Mode(void)
{
	if (!Observer_View_Spectating()) {
		return(0);
	}
	return((Observer_View_House() != NULL) ? 2 : 1);
}


int _WatchTabs = 0;			// The watched house's tabs: bit n building on tab n, bit n + 8 something ready.


/// <summary>
/// Fills the build grid and the queue with a watched house's production, read only: what each of
/// its factories is building, with progress, and what waits behind it. The cameo buttons are
/// closed and no card carries a factory, so no click or key can act on what is shown.
/// </summary>
void Gather_Watched(HouseClass * house)
{
	for (int slot = 0; slot < HUD_CARDS; slot++) {
		memset(&_Cards[slot], 0, sizeof(_Cards[slot]));
		_GridChip[slot][0] = '\0';
		_GridCode[slot] = 0;
		SidebarClass::StripClass::SelectButton[slot % HUD_COLUMNS][slot / HUD_COLUMNS].Set_Size(0, 0);
	}
	for (int slot = 0; slot < HUD_QUEUE; slot++) {
		memset(&_Queue[slot], 0, sizeof(_Queue[slot]));
	}
	_WatchTabs = 0;
	if (house == NULL) {
		return;
	}

	static RTTIType const _kinds[4] = {RTTI_BUILDINGTYPE, RTTI_INFANTRYTYPE, RTTI_UNITTYPE, RTTI_AIRCRAFTTYPE};
	int const counts[4] = {BuildingTypes.Count(), InfantryTypes.Count(), UnitTypes.Count(), AircraftTypes.Count()};
	std::vector<HudCardStruct> working;
	std::vector<HudCardStruct> waiting;

	for (int f = 0; f < Factories.Count(); f++) {
		FactoryClass * factory = Factories[f];
		if (factory == NULL || factory->Get_House() != house) continue;
		TechnoClass const * object = factory->Get_Object();
		TechnoTypeClass const * current = (object != NULL) ? object->Techno_Type_Class() : NULL;
		for (int kind = 0; kind < 4; kind++) {
			for (int id = 0; id < counts[kind]; id++) {
				TechnoTypeClass const * type = Fetch_Techno_Type(_kinds[kind], id);
				if (type == NULL) continue;
				int total = factory->Total(type);
				if (total <= 0) continue;
				HudCardStruct card;
				memset(&card, 0, sizeof(card));
				card.Type = _kinds[kind];
				card.ID = id;
				strncpy(card.Name, type->Full_Name(), sizeof(card.Name) - 1);
				card.Cost = type->Cost_Of(house);
				card.Cameo = Sidebar_Cameo_For_House(type, house);
				strncpy(card.Stem, Cameo_Stem_For_House(type, house).c_str(), sizeof(card.Stem) - 1);
				if (type == current) {
					card.Stage = std::clamp(factory->Completion(), 0, (int)FactoryClass::STEP_COUNT);
					if (factory->Has_Completed()) {
						card.State = CARD_READY;
						strcpy(card.Badge, "READY");
					} else if (!factory->Is_Building()) {
						card.State = CARD_HOLD;
						strcpy(card.Badge, "ON HOLD");
					} else {
						card.State = CARD_BUILDING;
						sprintf(card.Badge, "%d%%", card.Stage * 100 / FactoryClass::STEP_COUNT);
					}
					card.Count = (total > 1) ? total : 0;
					working.push_back(card);
				} else {
					card.State = CARD_IDLE;
					strcpy(card.Badge, "QUEUED");
					card.Count = total;
					waiting.push_back(card);
				}
			}
		}
	}

	int const slots = std::min(_Rows * HUD_COLUMNS, HUD_CARDS);
	int filled = 0;
	int queued = 0;
	for (int pass = 0; pass < 2; pass++) {
		for (HudCardStruct const & card : (pass == 0) ? working : waiting) {
			int const tab = SidebarClass::Tab_For_Type(card.Type, card.ID);
			if (card.State == CARD_BUILDING || card.State == CARD_HOLD) _WatchTabs |= (1 << tab);
			if (card.State == CARD_READY) _WatchTabs |= (1 << (tab + 8));
			if (tab == Map.ActiveTab && filled < slots) {
				_Cards[filled++] = card;
			}
			if (queued < HUD_QUEUE) {
				_Queue[queued++] = card;
			}
		}
	}
}


/// <summary>
/// Gathers the active tab's visible cards and the production queue from the sidebar's lists.
/// </summary>
void Gather(void)
{
	_LastGather = Frame;
	int const spectate = Spectate_Mode();
	if (spectate != 0) {
		Gather_Watched((spectate == 2) ? Observer_View_House() : NULL);
		return;
	}
	Assign_Grid_Keys();
	int top = Map.Column[0].TopIndex;
	for (int slot = 0; slot < HUD_CARDS; slot++) {
		int column = -1;
		int index = -1;
		int row = slot / HUD_COLUMNS;
		int strip = slot % HUD_COLUMNS;		// The grid column; the buttons are indexed by it.
		if (row >= _Rows) {
			memset(&_Cards[slot], 0, sizeof(_Cards[slot]));
			SidebarClass::StripClass::SelectButton[strip][row].Set_Size(0, 0);
			continue;
		}
		if (Map.IsSidebarActive && Map.Tab_Item((top + row) * Map.Grid_Columns() + strip, column, index)) {
			SidebarClass::StripClass::BuildType const & build = Map.Column[column].Buildables[index];
			Gather_Item(_Cards[slot], build.BuildableType, build.BuildableID, build.Factory);
			if (build.BuildableType == RTTI_SPECIAL) {
				/*
				**	Superweapons have their own cards over the battlefield, so the grid
				**	leaves the slot empty and its button takes no clicks.
				*/
				memset(&_Cards[slot], 0, sizeof(_Cards[slot]));
				SidebarClass::StripClass::SelectButton[strip][row].Set_Size(0, 0);
				continue;
			}
		} else {
			memset(&_Cards[slot], 0, sizeof(_Cards[slot]));
		}
		if (_Cards[slot].State == CARD_EMPTY) {
			SidebarClass::StripClass::SelectButton[strip][row].Set_Size(0, 0);
		} else {
			Rect face = Piece_Rect(_Pieces[PIECE_CARD + slot]);
			SidebarClass::StripClass::SelectButton[strip][row].Set_Size(face.Width, face.Height);
		}
	}

	/*
	**	The queue: everything in production or waiting its turn, whichever tab it is on,
	**	with the items being worked on first.
	*/
	int count = 0;
	for (int slot = 0; slot < HUD_QUEUE; slot++) {
		memset(&_Queue[slot], 0, sizeof(_Queue[slot]));
	}
	if (Map.IsSidebarActive && PlayerPtr != NULL) {
		for (int pass = 0; pass < 2 && count < HUD_QUEUE; pass++) {
			for (int c = 0; c < SidebarClass::COLUMNS && count < HUD_QUEUE; c++) {
				SidebarClass::StripClass const & strip = Map.Column[c];
				for (int i = 0; i < strip.BuildableCount && count < HUD_QUEUE; i++) {
					SidebarClass::StripClass::BuildType const & build = strip.Buildables[i];
					if (build.BuildableType == RTTI_SPECIAL) continue;
					bool working = (build.Factory != NULL);
					if (working != (pass == 0)) continue;
					if (!working) {
						TechnoTypeClass const * obj = Fetch_Techno_Type(build.BuildableType, build.BuildableID);
						if (obj == NULL) continue;
						FactoryClass * factory = PlayerPtr->Fetch_Factory(obj->RTTI, (obj->RTTI == RTTI_BUILDINGTYPE) ? build.BuildableID : -1);
						if (factory == NULL || factory->Total(obj) <= 0) continue;
					}
					Gather_Item(_Queue[count], build.BuildableType, build.BuildableID, build.Factory);
					if (_Queue[count].State != CARD_EMPTY) {
						count++;
					}
				}
			}
		}
	}

	// With several build queues, the item at the head of each queue that is not selected follows.
	if (Map.IsSidebarActive && PlayerPtr != NULL && PlayerPtr->Has_Build_Queues()) {
		for (int slot = 0; slot < BuildQueue::SLOT_COUNT && count < HUD_QUEUE; slot++) {
			int const kind = BuildQueue::Kind_Of_Slot(slot);
			for (int queue = 0; queue < BuildQueue::Limit_Of(kind) && count < HUD_QUEUE; queue++) {
				if (queue == PlayerPtr->Build_Queue_Selected(kind)) continue;
				FactoryClass * factory = PlayerPtr->Build_Queue_Factory(slot, queue);
				if (factory == NULL || factory->Get_Object() == NULL) continue;
				TechnoTypeClass const * type = factory->Get_Object()->TClass;
				Gather_Item(_Queue[count], type->RTTI, type->Fetch_Heap_ID(), factory);
				int const total = factory->Total(type);
				_Queue[count].Count = (total > 1) ? total : 0;
				_Queue[count].Queue = queue + 1;
				if (_Queue[count].State != CARD_EMPTY) {
					count++;
				}
			}
		}
	}
}


void Begin_Piece(HudPieceStruct const & piece, unsigned fill)
{
	_Canvas->Set_Transform(_Scale, 0.0f, 0.0f);
	_Canvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	_Canvas->Fill(piece.X, piece.Y, piece.W, piece.H, fill);
}


void End_Piece(HudPieceStruct & piece)
{
	_Canvas->Clear_Clip();
	_Canvas->Sync();
	piece.IsValid = true;
	if (!_IsPushAll) {
		Rect rect = Piece_Rect(piece);
		Push_Rect(rect.X, rect.Y, rect.Width, rect.Height);
	}
}


/// <summary>
/// The sidebar head of a spectator: the eye and OBS in grey, and while a house is watched, its
/// name in its colour under a smaller OBS.
/// </summary>
void Paint_Brand_Spectator(HudPieceStruct & piece, char const * name, unsigned colour, HouseClass const * watched)
{
	Begin_Piece(piece, SHELL_PANEL);
	uint32_t const tint = Logo_Tint(watched);
	bool const emblem = (watched != NULL && tint != LogoColor::NO_TINT && _Canvas->Draw_Image(House_Is_Nod(watched) ? "NOD.PNG" : "GDI.PNG", piece.X, piece.Y + 4.0f, 48.0f, 48.0f, 255, tint));
	if (!emblem) {
		Draw_Glyph(*_Canvas, GLYPH_EYE, piece.X + 4.0f, piece.Y + 8.0f, 40.0f, 3.0f, HUD_OBSERVER_GREY);
	}
	if (name == nullptr || *name == '\0') {
		char const * label = "OBS";
		float const sz = Fit_Size(*_Canvas, label, SHELL_FONT_DISPLAY, 26.0f, 16.0f, piece.W - 58.0f, 0.10f);
		_Canvas->Text(piece.X + 56.0f, piece.Y + 28.0f - sz * 0.74f, label, SHELL_FONT_DISPLAY, sz, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.10f);
	} else {
		_Canvas->Text(piece.X + 56.0f, piece.Y + 4.0f, "OBS", SHELL_FONT_MONO, 16.0f, HUD_OBSERVER_GREY_TEXT, SHELL_ALIGN_LEFT, 0.14f);
		_Canvas->Fill(piece.X + 56.0f, piece.Y + 33.0f, 12.0f, 12.0f, colour);
		float const room = piece.W - 76.0f;
		float size = Fit_Size(*_Canvas, name, SHELL_FONT_DISPLAY, 22.0f, 14.0f, room);
		std::string shown = Ellipsis(*_Canvas, name, SHELL_FONT_DISPLAY, size, room);
		_Canvas->Text(piece.X + 74.0f, piece.Y + 28.0f + (22.0f - size) * 0.5f, shown.c_str(), SHELL_FONT_DISPLAY, size, colour);
	}
	End_Piece(piece);
}


/// <summary>
/// A readout with nothing to read: a spectator's credits or power while no house is watched.
/// </summary>
void Paint_Off(HudPieceStruct & piece, char const * label)
{
	Begin_Piece(piece, SHELL_PANEL);
	_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H, 2.0f, SHELL_PANEL2);
	_Canvas->Text(piece.X + 16.0f, piece.Y + 12.0f, label, SHELL_FONT_MONO, 22.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.14f);
	_Canvas->Text(piece.X + piece.W - 16.0f, piece.Y + piece.H - 48.0f, "--", SHELL_FONT_DISPLAY, 30.0f, SHELL_RULE2, SHELL_ALIGN_RIGHT);
	End_Piece(piece);
}


void Paint_Brand(HudPieceStruct & piece)
{
	Begin_Piece(piece, SHELL_PANEL);
	bool nod = Player_Is_Nod();
	if (!_Canvas->Draw_Image(nod ? "NOD.PNG" : "GDI.PNG", piece.X, piece.Y + 4.0f, 48.0f, 48.0f, 255, Logo_Tint(PlayerPtr))) {
		Draw_Glyph(*_Canvas, nod ? GLYPH_NOD : GLYPH_GDI, piece.X + 4.0f, piece.Y + 8.0f, 40.0f, 3.0f, Accent());
	}
	char const * label = nod ? "NOD" : "GDI";
	float const sz = Fit_Size(*_Canvas, label, SHELL_FONT_DISPLAY, 26.0f, 16.0f, piece.W - 58.0f, 0.10f);
	_Canvas->Text(piece.X + 56.0f, piece.Y + 28.0f - sz * 0.74f, label, SHELL_FONT_DISPLAY, sz, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.10f);
	End_Piece(piece);
}


/// <summary>
/// Draws the moon in a phase (lunar.h): the dark disc faint, the lit part as seen from the north.
/// </summary>
void Draw_Moon_Phase(float cx, float cy, float r, int phase, unsigned rgb)
{
	_Canvas->Ellipse(cx, cy, r, r, rgb, 56);
	if (Lunar::Lit(phase) < 0.02f) {
		_Canvas->Ellipse_Outline(cx, cy, r, r, 1.0f, rgb, 140);
		return;
	}
	// The lit limb is a half circle; the terminator is a half ellipse whose width follows the phase.
	int const steps = 12;
	float const e = cosf(6.2831853f * static_cast<float>(Lunar::Clamp(phase)) / static_cast<float>(Lunar::CYCLE_NIGHTS));
	float const side = Lunar::Waxing(phase) ? 1.0f : -1.0f;
	float points[(steps + 1) * 4];
	int n = 0;
	for (int i = 0; i <= steps; i++) {
		float const t = -1.5707963f + 3.1415927f * static_cast<float>(i) / static_cast<float>(steps);
		points[n++] = cx + side * r * cosf(t);
		points[n++] = cy + r * sinf(t);
	}
	for (int i = steps; i >= 0; i--) {
		float const t = -1.5707963f + 3.1415927f * static_cast<float>(i) / static_cast<float>(steps);
		points[n++] = cx + side * r * e * cosf(t);
		points[n++] = cy + r * sinf(t);
	}
	_Canvas->Polygon_Any(points, n / 2, rgb);
}


/// <summary>
/// Draws the match timer's small picture: a stopwatch, or the sun by day and the moon by night; with a moon
/// phase (lunar.h, -1 for none) the moon is drawn in it.
/// </summary>
void Draw_Clock_Glyph(float cx, float cy, int kind, unsigned ground, unsigned rgb, int moon = -1)
{
	if (kind == 2 && moon >= 0) {
		Draw_Moon_Phase(cx, cy, 7.0f, moon, rgb);
		return;
	}
	if (kind == 0) {
		_Canvas->Ellipse_Outline(cx, cy + 1.0f, 7.0f, 7.0f, 2.0f, rgb);
		_Canvas->Line(cx, cy + 1.0f, cx + 3.0f, cy - 3.0f, 2.0f, rgb);
		_Canvas->Fill(cx - 2.0f, cy - 9.0f, 4.0f, 3.0f, rgb);
	} else if (kind == 1) {
		_Canvas->Ellipse(cx, cy, 4.0f, 4.0f, SHELL_AMBER);
		for (int ray = 0; ray < 8; ray++) {
			float const angle = (float)ray * 0.7853982f;
			float const dx = cosf(angle);
			float const dy = sinf(angle);
			_Canvas->Line(cx + dx * 6.0f, cy + dy * 6.0f, cx + dx * 9.0f, cy + dy * 9.0f, 1.5f, SHELL_AMBER);
		}
	} else {
		_Canvas->Ellipse(cx, cy, 7.0f, 7.0f, rgb);
		_Canvas->Ellipse(cx + 4.0f, cy - 2.0f, 6.0f, 6.0f, ground);
	}
}


/// <summary>
/// The weather word for the clock piece in upper case; an environment event by its own name.
/// </summary>
void Weather_Label(char * text, int size, int word, int event)
{
	if (word == WeatherWord::WORD_EVENT) {
		WeatherWord::Upper(text, size, Atmosphere::Info(static_cast<Atmosphere::Kind>(event)).Name);
	} else {
		WeatherWord::Upper(text, size, WeatherWord::Label(word));
	}
}


/// <summary>
/// Draws the clock piece: the match timer or the game clock on the left, with its label and picture, and the
/// local time on the right. On the game clock the label is the weather word (ClockFace::Label). The left part is
/// the click target (ClockFace).
/// </summary>
void Paint_Clock(HudPieceStruct & piece, char const * game, char const * label, int glyph, char const * local, bool hover, bool flash, int moon)
{
	Begin_Piece(piece, SHELL_PANEL);
	float const right = piece.X + piece.W - 14.0f;
	float const width = Number(*_Canvas, right, piece.Y + 14.0f, local, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT);
	float const split = right - width - 12.0f;
	_ClockSplitX = split;
	_Canvas->Fill(split, piece.Y + 13.0f, 2.0f, 30.0f, SHELL_RULE);
	if (flash || hover) {
		_Canvas->Frame(piece.X + 2.0f, piece.Y + 2.0f, split - piece.X - 6.0f, piece.H - 4.0f, 2.0f, flash ? Accent() : SHELL_RULE2);
	}
	Draw_Clock_Glyph(piece.X + 14.0f, piece.Y + 12.0f, glyph, SHELL_PANEL, SHELL_SOFT, moon);
	float const label_room = std::max(split - piece.X - 28.0f - 8.0f, 0.0f);
	if (label != nullptr && label[0] != '\0' && label_room > 16.0f) {
		float track = 0.08f;
		float lsz = Fit_Size(*_Canvas, label, SHELL_FONT_MONO, 16.0f, 11.0f, label_room, track);
		if (_Canvas->Measure(label, SHELL_FONT_MONO, lsz, track) > label_room) {
			track = 0.02f;
			lsz = Fit_Size(*_Canvas, label, SHELL_FONT_MONO, 16.0f, 11.0f, label_room, track);
		}
		std::string shown = Ellipsis(*_Canvas, label, SHELL_FONT_MONO, lsz, label_room);
		_Canvas->Text(piece.X + 28.0f, piece.Y + 4.0f + (16.0f - lsz) * 0.45f, shown.c_str(), SHELL_FONT_MONO, lsz, hover || flash ? SHELL_WHITE : SHELL_MUTED, SHELL_ALIGN_LEFT, track);
	}
	float const room = split - piece.X - 12.0f;
	float const size = Fit_Number(*_Canvas, game, SHELL_FONT_MONO, 24.0f, 20.0f, room);
	Number(*_Canvas, split - 12.0f, piece.Y + 24.0f + (24.0f - size) * 0.6f, game, SHELL_FONT_MONO, size, SHELL_WHITE, SHELL_ALIGN_RIGHT);
	End_Piece(piece);
}


/// <summary>
/// Draws a small lightning bolt in a square of the given size.
/// </summary>
void Draw_Bolt(ShellCanvasClass & canvas, float x, float y, float size, unsigned rgb)
{
	float const s = size / 48.0f;
	float points[12] = {27, 4, 11, 27, 22, 27, 20, 44, 37, 19, 26, 19};
	for (int at = 0; at < 12; at += 2) {
		points[at] = x + points[at] * s;
		points[at + 1] = y + points[at + 1] * s;
	}
	canvas.Polygon_Any(points, 6, rgb);
}


/// <summary>
/// Measures a power figure: a bolt and "+N" for what a building makes, a bolt and "-N" for
/// what it uses, one after the other, and nothing for zero.
/// </summary>
float Power_Figure_Width(ShellCanvasClass & canvas, int plus, int minus, float size)
{
	float width = 0.0f;
	char text[24];
	if (plus > 0) {
		sprintf(text, "+%d", plus);
		width += size + 4.0f + Number_Width(canvas, text, SHELL_FONT_MONO, size);
	}
	if (minus > 0) {
		sprintf(text, "-%d", minus);
		width += (width > 0.0f ? 16.0f : 0.0f) + size + 4.0f + Number_Width(canvas, text, SHELL_FONT_MONO, size);
	}
	return(width);
}


/// <summary>
/// Draws a power figure from x, with y at the top of the line. Production is in the given
/// "make" colour, use in the "use" colour.
/// </summary>
void Draw_Power_Figure(ShellCanvasClass & canvas, float x, float y, int plus, int minus, float size, unsigned make, unsigned use)
{
	char text[24];
	if (plus > 0) {
		sprintf(text, "+%d", plus);
		Draw_Bolt(canvas, x, y + size * 0.1f, size, make);
		x += size + 4.0f;
		Number(canvas, x, y, text, SHELL_FONT_MONO, size, make, SHELL_ALIGN_LEFT);
		x += Number_Width(canvas, text, SHELL_FONT_MONO, size) + 16.0f;
	}
	if (minus > 0) {
		sprintf(text, "-%d", minus);
		Draw_Bolt(canvas, x, y + size * 0.1f, size, use);
		x += size + 4.0f;
		Number(canvas, x, y, text, SHELL_FONT_MONO, size, use, SHELL_ALIGN_LEFT);
	}
}


/// <summary>
/// The Tiberium storage gauge along the bottom of the credits box: a bar and "stored/capacity",
/// amber from 80 percent, red and the word FULL when no more fits. Nothing without storage.
/// </summary>
void Draw_Storage(HudPieceStruct & piece, int stored, int capacity)
{
	if (capacity <= 0) {
		return;
	}
	stored = std::clamp(stored, 0, capacity);
	bool const full = stored >= capacity;
	bool const high = !full && (long long)stored * 100 >= (long long)capacity * 80;
	unsigned const fill = full ? SHELL_RED : (high ? SHELL_AMBER : SHELL_SOFT);
	char text[32];
	if (full) {
		strcpy(text, "FULL");
	} else {
		sprintf(text, "%d/%d", stored, capacity);
	}
	float const plate_top = piece.Y + piece.H - 20.0f;
	_Canvas->Fill(piece.X, plate_top, piece.W, 20.0f, SHELL_BLACK);
	float const size = 16.0f;
	float const right = piece.X + piece.W - 10.0f;
	float const textw = full ? _Canvas->Measure(text, SHELL_FONT_MONO, size) : Number_Width(*_Canvas, text, SHELL_FONT_MONO, size);
	if (full) {
		_Canvas->Text(right, plate_top + 1.0f, text, SHELL_FONT_MONO, size, SHELL_RED, SHELL_ALIGN_RIGHT);
	} else {
		Number(*_Canvas, right, plate_top + 1.0f, text, SHELL_FONT_MONO, size, SHELL_SOFT, SHELL_ALIGN_RIGHT);
	}
	float const barx = piece.X + 10.0f;
	float const barw = std::max(20.0f, right - textw - 10.0f - barx);
	_Canvas->Fill(barx, plate_top + 7.0f, barw, 6.0f, SHELL_PANEL2);
	_Canvas->Fill(barx, plate_top + 7.0f, barw * (float)stored / (float)capacity, 6.0f, fill);
}


void Paint_Credits(HudPieceStruct & piece, int credits, int income, bool observer, int stored, int capacity)
{
	unsigned accent = Accent();
	Begin_Piece(piece, accent);
	char text[48];
	_Canvas->Text(piece.X + 14.0f, piece.Y + 12.0f, observer ? "OBS" : "CR", SHELL_FONT_MONO, 22.0f, SHELL_BLACK, SHELL_ALIGN_LEFT, 0.14f);
	if (!observer) {
		if (income < 0) {
			strcpy(text, "--/MIN");
		} else {
			sprintf(text, "+%d/MIN", income);
		}
		Number(*_Canvas, piece.X + piece.W - 14.0f, piece.Y + 12.0f, text, SHELL_FONT_MONO, 22.0f, SHELL_BLACK, SHELL_ALIGN_RIGHT);
	}

	/*
	**	The figure with thousands separated.
	*/
	char digits[24];
	sprintf(digits, "%d", std::max(credits, 0));
	int length = (int)strlen(digits);
	int out = 0;
	for (int index = 0; index < length; index++) {
		if (index > 0 && ((length - index) % 3) == 0) {
			text[out++] = ',';
		}
		text[out++] = digits[index];
	}
	text[out] = '\0';
	float const lift = (capacity > 0) ? 20.0f : 0.0f;
	float size = Fit_Number(*_Canvas, text, SHELL_FONT_DISPLAY, capacity > 0 ? 34.0f : 42.0f, 24.0f, piece.W - 28.0f);
	Number(*_Canvas, piece.X + piece.W - 14.0f, piece.Y + piece.H - 12.0f - lift - size * 1.15f, text, SHELL_FONT_DISPLAY, size, SHELL_BLACK, SHELL_ALIGN_RIGHT);
	Draw_Storage(piece, stored, capacity);
	End_Piece(piece);
}


void Paint_Power(HudPieceStruct & piece, int output, int drain, bool beat)
{
	/*
	**	Three states, none of them left to colour alone. Normal is green. Caution, when the
	**	drain has come within HUD_POWER_CAUTION of the output, is amber with a warning triangle.
	**	Low power (drain above output) is steady red with black ink (4.8:1), pulsing its 4 u frame.
	*/
	bool low = drain > output;
	bool caution = !low && output > 0 && (float)drain >= HUD_POWER_CAUTION * (float)output;
	unsigned fill = low ? SHELL_RED : (caution ? SHELL_AMBER : SHELL_GREEN);
	if (output <= 0 && drain <= 0) {
		fill = SHELL_PANEL2;
		low = false;
		caution = false;
	}
	unsigned ink = (fill == SHELL_PANEL2) ? SHELL_MUTED : SHELL_BLACK;
	Begin_Piece(piece, fill);
	char const * label = low ? "LOW POWER" : "PWR";
	float labelx = piece.X + 14.0f;
	if (caution) {
		float const tx = piece.X + 14.0f;
		float const ty = piece.Y + 10.0f;
		float triangle[6] = {tx + 14.0f, ty, tx + 28.0f, ty + 24.0f, tx, ty + 24.0f};
		_Canvas->Polygon_Any(triangle, 3, SHELL_BLACK);
		_Canvas->Line(tx + 14.0f, ty + 8.0f, tx + 14.0f, ty + 16.0f, 3.0f, fill);
		_Canvas->Ellipse(tx + 14.0f, ty + 20.0f, 2.0f, 2.0f, fill);
		labelx += 40.0f;
	}
	float labelsize = Fit_Size(*_Canvas, label, SHELL_FONT_MONO, 22.0f, 18.0f, piece.W - 28.0f - (labelx - piece.X - 14.0f), 0.1f);
	_Canvas->Text(labelx, piece.Y + 12.0f, label, SHELL_FONT_MONO, labelsize, ink, SHELL_ALIGN_LEFT, 0.1f);
	char text[32];
	sprintf(text, "%d/%d", output, drain);
	float size = Fit_Number(*_Canvas, text, SHELL_FONT_MONO, 26.0f, 20.0f, piece.W - 28.0f);
	Number(*_Canvas, piece.X + piece.W - 14.0f, piece.Y + piece.H - 28.0f - size * 1.15f, text, SHELL_FONT_MONO, size, ink, SHELL_ALIGN_RIGHT);

	// 20 u SHELL_BLACK foot plate matching CR's storage foot, carrying a dashed load/capacity bar without duplicate numbers.
	float const plate_top = piece.Y + piece.H - 20.0f;
	_Canvas->Fill(piece.X, plate_top, piece.W, 20.0f, SHELL_BLACK);
	{
		int const dashes = 11;
		float const dash_w = 10.0f;
		float const dash_gap = 3.0f;
		float const bar_x = piece.X + 14.0f;
		float const bar_y = plate_top + 7.0f;
		float const bar_w = dashes * dash_w + (dashes - 1) * dash_gap;
		float const load = (output <= 0) ? (drain > 0 ? 1.0f : 0.0f) : std::clamp((float)drain / (float)output, 0.0f, 1.0f);
		unsigned const bar_fill = low ? SHELL_RED : (caution ? SHELL_AMBER : SHELL_GREEN);
		float const lit_end = bar_x + bar_w * load;
		for (int i = 0; i < dashes; i++) {
			float const dx = bar_x + i * (dash_w + dash_gap);
			_Canvas->Fill(dx, bar_y, dash_w, 6.0f, SHELL_PANEL2);
			if ((output > 0 || drain > 0) && lit_end > dx) {
				_Canvas->Fill(dx, bar_y, std::min(dash_w, lit_end - dx), 6.0f, bar_fill);
			}
		}
	}
	if (low) {
		_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H, 4.0f, beat ? SHELL_WHITE : SHELL_RED);
	}
	End_Piece(piece);
}


/// <summary>
/// Reads, for the offline radar face, why the local player's radar is down. Reads only.
/// </summary>
RadarFx::Cause Radar_Down_Cause(void)
{
	if (PlayerPtr == NULL) {
		return(RadarFx::CAUSE_NONE);
	}
	bool const jammed = IonStormClass::Is_Ion_Storm_Active() || PlayerPtr->Is_Radar_Blacked_Out();
	bool has = false;
	for (int index = 0; index < Buildings.Count() && !has; index++) {
		BuildingClass const * building = Buildings[index];
		if (building != NULL && building->House == PlayerPtr && building->Class->IsRadar && !building->IsInLimbo && building->IsDown) {
			has = true;
		}
	}
	return(RadarFx::Cause_Of(jammed, has, PlayerPtr->Power < PlayerPtr->Drain));
}


void Paint_Radar_Head(HudPieceStruct & piece, bool online, bool lowpower)
{
	Begin_Piece(piece, SHELL_PANEL);
	_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H + 2.0f, 2.0f, SHELL_RULE);
	_Canvas->Text(piece.X + 12.0f, piece.Y + 6.0f, "RADAR", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	unsigned const state_ink = online ? SHELL_GREEN : (lowpower ? SHELL_RED : SHELL_MUTED);
	_Canvas->Text(piece.X + piece.W - 14.0f, piece.Y + 6.0f, online ? "ONLINE" : "OFFLINE", SHELL_FONT_MONO, 22.0f, state_ink, SHELL_ALIGN_RIGHT, 0.14f);
	End_Piece(piece);
}


/// <summary>
/// Paints the offline radar pane as dim grey static with a faint slow scan band and a few
/// glitch lines, or while the radar powers up or collapses, the static against a dark scope
/// that a bright scan line opens or closes. Presentation only: the phase comes from the render
/// clock and the noise from a local generator, never the simulation's random numbers.
/// </summary>
void Paint_Radar_Offline(HudPieceStruct & piece, unsigned phase, unsigned now, RadarFx::Look look, float open, RadarFx::Cause cause)
{
	Begin_Piece(piece, SHELL_BLACK);
	_Canvas->Sync();
	Rect area = Piece_Rect(piece);
	int left = std::max(area.X, 0);
	int top = std::max(area.Y, 0);
	int right = std::min(area.X + area.Width, _Canvas->Get_Width());
	int bottom = std::min(area.Y + area.Height, _Canvas->Get_Height());
	if (right > left && bottom > top) {
		uint32_t * dest = _Canvas->Get_Pixels();
		int pitch = _Canvas->Get_Width();
		int cell = std::max(2, (int)(2.0f * _Scale + 0.5f));
		unsigned seed = phase * 2654435761u + 12345u;
		auto next = [&seed]() -> unsigned {
			seed = seed * 1664525u + 1013904223u;
			return(seed >> 16);
		};
		int bandh = std::max(cell * 2, (int)(6.0f * _Scale));
		int band = top + (int)(((now % 3000u) * (unsigned)(bottom - top + bandh)) / 3000u) - bandh;
		int const height = bottom - top;
		int const middle = top + height / 2;
		int const sweep = top + (int)(open * (float)height);
		int const half = (int)(open * (float)height * 0.5f);
		float const amp = (look == RadarFx::LOOK_POWERUP) ? 1.0f - 0.7f * open : 1.0f;
		uint32_t const edgepixel = 0xFF000000u | SHELL_GREEN;
		bool storm = IonStormClass::Is_Ion_Storm_Active();
		int glitches = storm ? 4 : 2;
		int glitchrow[4];
		int glitchshift[4];
		for (int g = 0; g < glitches; g++) {
			glitchrow[g] = top + (int)(next() % (unsigned)(bottom - top));
			glitchshift[g] = (int)(next() % 40u) - 20;
		}
		for (int y = top; y < bottom; y += cell) {
			int rows = std::min(cell, bottom - y);
			if (look == RadarFx::LOOK_POWERUP || look == RadarFx::LOOK_COLLAPSE) {
				bool scope = false;
				bool edge = false;
				if (look == RadarFx::LOOK_POWERUP) {
					scope = (y + rows <= sweep);
					edge = !scope && y < sweep + bandh;
				} else {
					int const away = std::abs(y + rows / 2 - middle);
					scope = away + bandh < half;
					edge = !scope && away < half + bandh;
				}
				if (scope || edge) {
					int const dark = 4 + (((y - top) / cell) & 1) * 2;
					uint32_t const flat = edge ? edgepixel : (0xFF000000u | ((unsigned)(dark / 2) << 16) | ((unsigned)(dark + 5) << 8) | (unsigned)(dark + 3));
					for (int row = 0; row < rows; row++) {
						uint32_t * line = dest + (size_t)(y + row) * pitch + left;
						for (int col = 0; col < right - left; col++) {
							line[col] = flat;
						}
					}
					continue;
				}
			}
			int lift = (y + rows > band && y < band + bandh) ? 5 : 0;
			int shift = 0;
			int boost = 0;
			for (int g = 0; g < glitches; g++) {
				if (glitchrow[g] >= y && glitchrow[g] < y + cell) {
					shift = glitchshift[g];
					boost = 7;
				}
			}
			for (int x = left; x < right; x += cell) {
				unsigned local = (unsigned)(x - left + shift * cell);
				seed ^= local * 40503u;
				int grey = (int)((float)(12 + (int)(next() % 22u)) * amp) + lift + boost;
				uint32_t pixel = 0xFF000000u | ((unsigned)grey << 16) | ((unsigned)(grey + 1) << 8) | (unsigned)(grey + 3);
				int cols = std::min(cell, right - x);
				for (int row = 0; row < rows; row++) {
					uint32_t * line = dest + (size_t)(y + row) * pitch + x;
					for (int col = 0; col < cols; col++) {
						line[col] = pixel;
					}
				}
			}
		}
	}
	if (look == RadarFx::LOOK_OFFLINE) {
		bool portrait_drawn = false;
		HouseClass const * const subject = (_PaintHouse != nullptr) ? _PaintHouse : PlayerPtr;
		if (subject != NULL && !subject->IsObserver) {
			bool const nod = (_PaintHouse != nullptr) ? House_Is_Nod(_PaintHouse) : Player_Is_Nod();
			char const * const portrait = nod ? "CABAL.PNG" : "EVA.PNG";
			int iw = 0;
			int ih = 0;
			if (Shell_Image_Size(portrait, iw, ih) && iw > 0 && ih > 0) {
				float const pad_x = 16.0f;
				float const pad_top = 14.0f;
				float const banner_h = 74.0f;
				float const maxw = std::max(32.0f, piece.W - pad_x * 2.0f);
				float const maxh = std::max(32.0f, piece.H - pad_top - banner_h);
				float const scale = std::min(maxw / static_cast<float>(iw), maxh / static_cast<float>(ih));
				float const pw = static_cast<float>(iw) * scale;
				float const ph = static_cast<float>(ih) * scale;
				float const jitter = (cause == RadarFx::CAUSE_JAMMED) ? static_cast<float>(static_cast<int>((phase * 13u) % 5u) - 2) : 0.0f;
				float const px = piece.X + (piece.W - pw) * 0.5f + jitter;
				float const py = piece.Y + pad_top + (maxh - ph) * 0.5f;
				int const alpha = (cause == RadarFx::CAUSE_LOW_POWER) ? 140 : ((cause == RadarFx::CAUSE_JAMMED) ? 155 : 180);
				uint32_t const tint = (cause == RadarFx::CAUSE_LOW_POWER) ? 0xFFE69070u : 0xFFFFFFFFu;
				portrait_drawn = _Canvas->Draw_Image(portrait, px, py, pw, ph, alpha, tint);
				if (portrait_drawn) {
					float const step = 4.0f;
					for (float sy = py; sy < py + ph; sy += step) {
						_Canvas->Fill(px, sy, pw, 1.5f, SHELL_BLACK, 64);
					}
				}
			}
		}
		float const cx = piece.X + piece.W / 2.0f;
		char const * reason = RadarFx::Cause_Text(cause);
		char const * shown = (reason != nullptr && reason[0] != '\0') ? reason : "NO SIGNAL";
		unsigned const pill_ink = (cause == RadarFx::CAUSE_LOW_POWER) ? SHELL_RED : ((cause == RadarFx::CAUSE_JAMMED) ? SHELL_SOFT : SHELL_MUTED);
		float const pillh = 48.0f;
		float const textw = _Canvas->Measure(shown, SHELL_FONT_MONO, 22.0f, 0.10f);
		float const pillw = std::clamp(textw + 48.0f, 240.0f, std::max(240.0f, piece.W - 32.0f));
		float const top_y = portrait_drawn ? (piece.Y + piece.H - pillh - 12.0f) : (piece.Y + (piece.H - pillh) * 0.5f);
		_Canvas->Fill(cx - pillw * 0.5f, top_y, pillw, pillh, SHELL_BLACK, portrait_drawn ? 220 : 255);
		_Canvas->Text(cx, top_y + 10.0f, shown, SHELL_FONT_MONO, 22.0f, pill_ink, SHELL_ALIGN_CENTER, 0.10f);
	}
	End_Piece(piece);
}


void Paint_Mode(HudPieceStruct & piece, int mode, bool on, bool enabled, bool hover)
{
	/*
	**	As on the sheet: a square of the panel's own colour in a 2 u frame, the
	**	traced outline icon in white at the sheet's size relative to the square.
	*/
	Begin_Piece(piece, SHELL_PANEL);
	unsigned border = on ? Accent() : ((hover && enabled) ? SHELL_WHITE : (enabled ? SHELL_RULE2 : SHELL_RULE));
	unsigned ink = !enabled ? SHELL_MUTED : (on ? Accent_Text() : SHELL_WHITE);
	_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H, 2.0f, border);
	Draw_Trace(*_Canvas, _TraceModes[mode], piece.X + piece.W / 2.0f, piece.Y + piece.H / 2.0f, piece.W / HUD_MODE_CELL, ink, SHELL_PANEL, enabled ? 255 : HUD_DISABLED_ALPHA);
	if (on) {
		_Canvas->Fill(piece.X, piece.Y + piece.H - 6.0f, piece.W, 6.0f, Accent());
	}
	{
		char chip[8];
		bool applies = false;
		if (Mode_Chip(mode, chip, applies)) {
			float chipw = std::max(26.0f, _Canvas->Measure(chip, SHELL_FONT_MONO, 18.0f) + 10.0f);
			_Canvas->Fill(piece.X + 6.0f, piece.Y + 6.0f, chipw, 24.0f, applies ? Accent() : SHELL_PANEL2);
			_Canvas->Text(piece.X + 6.0f + chipw * 0.5f, piece.Y + 7.0f, chip, SHELL_FONT_MONO, 18.0f, applies ? SHELL_BLACK : SHELL_MUTED, SHELL_ALIGN_CENTER, 0.0f, applies ? 255 : HUD_DISABLED_ALPHA);
		}
	}
	End_Piece(piece);
}


void Paint_Tab(HudPieceStruct & piece, int tab, bool active, bool flash, bool ready, bool hover)
{
	/*
	**	As on the sheet: the traced solid pictogram in SHELL_MUTED on SHELL_GRID with a thin
	**	frame, or, for the tab in use, in black on a solid block of the side's colour.
	*/
	unsigned accent = Accent();
	unsigned ground = active ? accent : SHELL_GRID;
	Begin_Piece(piece, ground);
	unsigned ink = active ? SHELL_BLACK : (flash ? Accent_Text() : (hover ? SHELL_WHITE : SHELL_MUTED));
	if (!active) {
		_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H, 2.0f, (flash || hover) ? SHELL_WHITE : SHELL_RULE);
	}
	Draw_Trace(*_Canvas, _TraceTabs[tab], piece.X + piece.W / 2.0f, piece.Y + piece.H / 2.0f, 97.5f / HUD_TAB_CELL, ink, ground);
	if (ready) {
		_Canvas->Fill(piece.X + piece.W - 20.0f, piece.Y + 6.0f, 14.0f, 14.0f, active ? SHELL_BLACK : accent);
	}
	if (Options.ShowKeyHints) {
		std::string chip = Command_Key(Find_Command(_TabCommands[tab]));
		if (!chip.empty() && chip.size() <= 4) {
			float chipw = std::max(26.0f, _Canvas->Measure(chip.c_str(), SHELL_FONT_MONO, 18.0f) + 10.0f);
			_Canvas->Fill(piece.X + 6.0f, piece.Y + 6.0f, chipw, 24.0f, active ? SHELL_BLACK : SHELL_PANEL);
			_Canvas->Text(piece.X + 6.0f + chipw * 0.5f, piece.Y + 7.0f, chip.c_str(), SHELL_FONT_MONO, 18.0f, active ? accent : SHELL_WHITE, SHELL_ALIGN_CENTER);
		}
	}
	End_Piece(piece);
}


void Paint_Card(HudPieceStruct & piece, HudCardStruct const & card, bool hover, unsigned marquee, int pulse)
{
	if (card.State == CARD_EMPTY) {
		Begin_Piece(piece, SHELL_PANEL);
		End_Piece(piece);
		return;
	}

	unsigned accent = Accent();
	unsigned accenttext = Accent_Text();
	bool off = (card.State == CARD_LOCK || card.State == CARD_BUSY);
	Begin_Piece(piece, off ? SHELL_BLACK : SHELL_PANEL2);

	unsigned border = SHELL_RULE;
	if (card.State == CARD_READY) {
		border = accent;
	} else if (card.State == CARD_BUILDING || card.State == CARD_CHARGING) {
		border = accenttext;
	} else if (hover && !off) {
		border = SHELL_WHITE;
	}

	/*
	**	The original cameo, enlarged by a whole number so that it stays sharp.
	*/
	Rect device = Piece_Rect(piece);
	HudCameoStruct const * cameo = Fetch_Cameo(card.Stem, card.Cameo);
	float const barh = HUD_CARD_BAR;
	bool progress = (card.State == CARD_BUILDING || card.State == CARD_HOLD || card.State == CARD_CHARGING);
	int percent = 0;
	if (card.State == CARD_READY) {
		percent = 100;
	} else if (progress) {
		percent = std::clamp(card.Stage * 100 / FactoryClass::STEP_COUNT, 0, 100);
	}

	// The cameo's design-unit place comes from the whole device pixels it is blitted at, so
	// the overlays, chips and bar line up with it exactly.
	bool shrunk = (_CameoFit < 1.0f);
	float cameow = (64.0f * _CameoScale * _CameoFit) / _Scale;
	float cameoh = (48.0f * _CameoScale * _CameoFit) / _Scale;
	if (cameo != nullptr) {
		cameow = cameo->Width * _CameoFit / _Scale;
		cameoh = cameo->Height * _CameoFit / _Scale;
	}
	int dx = device.X + (int)floorf((device.Width - cameow * _Scale) * 0.5f);
	int dy = device.Y + (int)floorf(HUD_CARD_TOP * _Scale + 0.5f);
	float cameoleft = dx / _Scale;
	float cameotop = dy / _Scale;
	float cameobottom = cameotop + cameoh;
	float texttop = cameobottom + 3.0f;
	if (cameo != nullptr) {
		bool const dimmed = (off && !progress);
		if (shrunk || cameo->SourceWidth > 0) {
			Draw_Cameo(*_Canvas, *cameo, dimmed, cameoleft, cameotop, cameow, cameoh);
		} else {
			Blit_Cameo(dimmed ? cameo->Dim : cameo->Normal, cameo->Width, cameo->Height, dx, dy, device);
		}
		if (progress) {

			/*
			**	The unbuilt part of the cameo lies under a solid sheet of the player's
			**	house colour, which draws back from the bottom up as the item is built.
			*/
			float unbuilt = cameoh * (100 - percent) / 100.0f;
			if (unbuilt > 0.0f) {
				unsigned house = Accent();
				HouseClass const * owner = (_PaintHouse != nullptr) ? _PaintHouse : PlayerPtr;
				if (owner != NULL && !owner->IsObserver) {
					house = ((unsigned)std::clamp(owner->RemapColorRGB.Get_Red(), 0, 255) << 16) |
						((unsigned)std::clamp(owner->RemapColorRGB.Get_Green(), 0, 255) << 8) |
						(unsigned)std::clamp(owner->RemapColorRGB.Get_Blue(), 0, 255);
				}
				_Canvas->Sync();
				_Canvas->Fill(cameoleft, cameotop, cameow, unbuilt, house, card.State == CARD_HOLD ? 150 : 205);
			}
		}
	}
	if (progress) {
		float line = cameobottom - cameoh * percent / 100.0f;
		if (card.State == CARD_HOLD) {

			/*
			**	On hold: the unbuilt part is hatched, so that it cannot be taken for
			**	production that is merely slow.
			*/
			_Canvas->Set_Clip(piece.X + 4.0f, cameotop, piece.W - 8.0f, std::max(0.0f, line - cameotop));
			for (float offset = -cameoh; offset < piece.W; offset += 22.0f) {
				_Canvas->Line(piece.X + offset, cameobottom, piece.X + offset + cameoh, cameotop, 5.0f, SHELL_WHITE, 70);
			}
			_Canvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
		}
		_Canvas->Fill(piece.X + 4.0f, line - 2.0f, piece.W - 8.0f, 4.0f, card.State == CARD_HOLD ? SHELL_WHITE : accent);
	}

	/*
	**	The name is shown when the player has sidebar text turned on (the game's own
	**	option). It is never cut short: it is shrunk to fit, and beyond that it scrolls.
	*/
	unsigned ink = off ? SHELL_MUTED : SHELL_WHITE;
	float inner = piece.W - 16.0f;
	float size = Fit_Size(*_Canvas, card.Name, SHELL_FONT_BODY_BOLD, 20.0f, 16.0f, inner);
	float width = _Canvas->Measure(card.Name, SHELL_FONT_BODY_BOLD, size);
	if (!Map.IsCameoText) {
		// No captions: the name is in the tooltip.
	} else if (width <= inner) {
		_Canvas->Text(piece.X + piece.W / 2.0f, texttop + (22.0f - size) * 0.5f, card.Name, SHELL_FONT_BODY_BOLD, size, ink, SHELL_ALIGN_CENTER);
	} else {
		float rate = hover ? 6.0f : 3.0f;
		float shift = Marquee_Shift(marquee * rate, width - inner, 20.0f * rate);
		_Canvas->Set_Clip(piece.X + 8.0f, texttop, inner, 24.0f);
		_Canvas->Text(piece.X + 8.0f - shift, texttop + (22.0f - size) * 0.5f, card.Name, SHELL_FONT_BODY_BOLD, size, ink);
		_Canvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	}

	/*
	**	Cost on the cameo's lower left, the number queued on its lower right, each on
	**	its own dark plate so that it reads over any art. The type size follows the
	**	cameo's width (24 at 128 units), so both plates always fit side by side.
	*/
	char text[32];
	float const chipfont = std::clamp(cameow / 128.0f * 24.0f, 14.0f, 24.0f);
	float const chippad = chipfont / 3.0f;
	float const chiph = chipfont * 1.42f;
	float chiptop = cameobottom - chiph;
	if (card.Type != RTTI_SPECIAL) {
		sprintf(text, "%d", card.Cost);
		float chipw = _Canvas->Measure(text, SHELL_FONT_MONO, chipfont) + chippad * 2.0f;
		_Canvas->Fill(cameoleft, chiptop, chipw, chiph, SHELL_BLACK);
		_Canvas->Text(cameoleft + chippad, chiptop + chipfont / 12.0f, text, SHELL_FONT_MONO, chipfont, off ? SHELL_MUTED : accenttext);
	}
	if (card.Count > 0) {
		sprintf(text, "x%d", card.Count);
		float chipw = _Canvas->Measure(text, SHELL_FONT_MONO, chipfont) + chippad * 2.0f;
		_Canvas->Fill(cameoleft + cameow - chipw, chiptop, chipw, chiph, SHELL_BLACK);
		_Canvas->Text(cameoleft + cameow - chippad, chiptop + chipfont / 12.0f, text, SHELL_FONT_MONO, chipfont, SHELL_WHITE, SHELL_ALIGN_RIGHT);
	}

	/*
	**	The state, spelled out and large in the middle of the cameo: the percentage while
	**	building or charging, HOLD beside a pause mark, READY pulsing. Lesser states (LOCK,
	**	BUSY, a special's own wording) keep the small badge in the corner.
	*/
	float midx = piece.X + piece.W / 2.0f;
	float midy = cameotop + cameoh / 2.0f;
	bool wordy = (card.State == CARD_CHARGING && strchr(card.Badge, '%') == NULL);
	if (card.State == CARD_READY) {
		unsigned plate = (pulse >= 3) ? SHELL_WHITE : accent;
		float size = Fit_Size(*_Canvas, "READY", SHELL_FONT_DISPLAY, std::min(34.0f, cameoh * 0.36f), 12.0f, piece.W - 36.0f, 0.08f);
		float platew = _Canvas->Measure("READY", SHELL_FONT_DISPLAY, size, 0.08f) + 24.0f;
		float plateh = size * 1.3f + 14.0f;
		_Canvas->Fill(midx - platew / 2.0f, midy - plateh / 2.0f, platew, plateh, plate);
		_Canvas->Text(midx, midy - size * 0.66f, "READY", SHELL_FONT_DISPLAY, size, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.08f);
	} else if (progress && !wordy) {
		char big[16];
		if (card.State == CARD_HOLD) {
			strcpy(big, "HOLD");
		} else {
			sprintf(big, "%d%%", percent);
		}
		bool hold = (card.State == CARD_HOLD);
		float bigmax = std::min(40.0f, cameoh * 0.42f);
		float size = hold ? Fit_Size(*_Canvas, big, SHELL_FONT_DISPLAY, bigmax, 12.0f, piece.W - 70.0f) : Fit_Number(*_Canvas, "100%", SHELL_FONT_DISPLAY, bigmax, 12.0f, piece.W - 40.0f);
		float textw = hold ? _Canvas->Measure(big, SHELL_FONT_DISPLAY, size) : Number_Width(*_Canvas, "100%", SHELL_FONT_DISPLAY, size);
		float mark = (card.State == CARD_HOLD) ? 30.0f : 0.0f;
		float platew = textw + mark + 24.0f;
		float plateh = size * 1.3f + 12.0f;
		float left = midx - platew / 2.0f;
		_Canvas->Fill(left, midy - plateh / 2.0f, platew, plateh, SHELL_BLACK, 215);
		if (card.State == CARD_HOLD) {
			_Canvas->Fill(left + 12.0f, midy - size * 0.45f, 7.0f, size * 0.9f, SHELL_WHITE);
			_Canvas->Fill(left + 25.0f, midy - size * 0.45f, 7.0f, size * 0.9f, SHELL_WHITE);
		}
		if (hold) {
			_Canvas->Text(left + 12.0f + mark, midy - size * 0.66f, big, SHELL_FONT_DISPLAY, size, SHELL_WHITE);
		} else {
			// Right-aligned inside a plate that never changes size, so the % sign stays put.
			Number(*_Canvas, left + 12.0f + textw, midy - size * 0.66f, big, SHELL_FONT_DISPLAY, size, accenttext, SHELL_ALIGN_RIGHT);
		}
	} else if (card.Badge[0] != '\0') {
		unsigned badgeink = (card.State == CARD_CHARGING) ? accenttext : SHELL_MUTED;
		float badgesize = Fit_Size(*_Canvas, card.Badge, SHELL_FONT_MONO, chipfont, 16.0f, piece.W - 24.0f, 0.06f);
		float badgewidth = _Canvas->Measure(card.Badge, SHELL_FONT_MONO, badgesize, 0.06f) + 18.0f;
		_Canvas->Fill(piece.X + piece.W - badgewidth - 2.0f, piece.Y + 2.0f, badgewidth, badgesize * 1.3f + 6.0f, SHELL_BLACK);
		_Canvas->Text(piece.X + piece.W - 11.0f, piece.Y + 4.0f, card.Badge, SHELL_FONT_MONO, badgesize, badgeink, SHELL_ALIGN_RIGHT, 0.06f);
	}

	/*
	**	A thick bar along the bottom edge carries the same progress.
	*/
	if (percent > 0 || progress) {
		_Canvas->Fill(piece.X, piece.Y + piece.H - barh, piece.W, barh, SHELL_BLACK);
		_Canvas->Fill(piece.X, piece.Y + piece.H - barh, piece.W * percent / 100.0f, barh, card.State == CARD_HOLD ? SHELL_MUTED : ((card.State == CARD_READY && pulse >= 3) ? SHELL_WHITE : accent));
	}
	if (card.State == CARD_READY) {
		_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H, 6.0f, (pulse >= 3) ? SHELL_WHITE : accent);
	}
	_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H, 2.0f, border);
	{
		int slot = (int)(&piece - &_Pieces[PIECE_CARD]);
		if (Options.ShowKeyHints && slot >= 0 && slot < HUD_CARDS && _GridChip[slot][0] != '\0' && !off) {
			float const hint = chipfont;
			_Canvas->Fill(cameoleft + 3.0f, cameotop + 3.0f, hint, hint, SHELL_PANEL);
			_Canvas->Frame(cameoleft + 3.0f, cameotop + 3.0f, hint, hint, 2.0f, SHELL_RULE2);
			_Canvas->Text(cameoleft + 3.0f + hint / 2.0f, cameotop + 3.0f + hint * 0.08f, _GridChip[slot], SHELL_FONT_MONO, std::max(16.0f, hint * 0.78f), SHELL_WHITE, SHELL_ALIGN_CENTER);
		}
	}
	End_Piece(piece);
}


void Paint_Queue(HudPieceStruct & piece, HudCardStruct const & item, bool hover)
{
	Begin_Piece(piece, SHELL_BLACK);
	if (item.State == CARD_EMPTY) {
		_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H, 2.0f, SHELL_PANEL2);
		End_Piece(piece);
		return;
	}

	unsigned const accent = Accent();
	int const percent = (item.State == CARD_READY) ? 100 : ((item.State == CARD_BUILDING || item.State == CARD_HOLD) ? std::clamp(item.Stage * 100 / FactoryClass::STEP_COUNT, 0, 100) : 0);
	bool const progress = (item.State == CARD_BUILDING || item.State == CARD_HOLD);
	float const width = 60.0f;
	float const height = 45.0f;
	Rect const device = Piece_Rect(piece);
	int const dx = device.X + (int)floorf((device.Width - width * _Scale) * 0.5f);
	int const dy = device.Y + (int)floorf(2.0f * _Scale + 0.5f);
	float const cameoleft = dx / _Scale;
	float const cameotop = dy / _Scale;
	float const cameobottom = cameotop + height;

	HudCameoStruct const * cameo = Fetch_Cameo(item.Stem, item.Cameo);
	if (cameo != nullptr) {
		Draw_Cameo(*_Canvas, *cameo, false, cameoleft, cameotop, width, height);
		if (progress) {
			float const unbuilt = height * (100 - percent) / 100.0f;
			if (unbuilt > 0.0f) {
				unsigned house = accent;
				HouseClass const * owner = (_PaintHouse != nullptr) ? _PaintHouse : PlayerPtr;
				if (owner != NULL && !owner->IsObserver) {
					house = ((unsigned)std::clamp(owner->RemapColorRGB.Get_Red(), 0, 255) << 16) |
						((unsigned)std::clamp(owner->RemapColorRGB.Get_Green(), 0, 255) << 8) |
						(unsigned)std::clamp(owner->RemapColorRGB.Get_Blue(), 0, 255);
				}
				_Canvas->Sync();
				_Canvas->Fill(cameoleft, cameotop, width, unbuilt, house, item.State == CARD_HOLD ? 150 : 205);
			}
		}
	}
	if (progress) {
		float const line = cameobottom - height * percent / 100.0f;
		if (item.State == CARD_HOLD) {
			_Canvas->Set_Clip(cameoleft, cameotop, width, std::max(0.0f, line - cameotop));
			for (float offset = -height; offset < piece.W; offset += 22.0f) {
				_Canvas->Line(piece.X + offset, cameobottom, piece.X + offset + height, cameotop, 5.0f, SHELL_WHITE, 70);
			}
			_Canvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
		}
		_Canvas->Fill(cameoleft, line - 1.0f, width, 2.0f, item.State == CARD_HOLD ? SHELL_WHITE : accent);
	}
	char text[16];
	if (item.Count > 1) {
		sprintf(text, "%d", item.Count);
		float countw = _Canvas->Measure(text, SHELL_FONT_MONO, 20.0f) + 10.0f;
		_Canvas->Fill(piece.X + piece.W - countw - 2.0f, piece.Y + 2.0f, countw, 26.0f, SHELL_BLACK);
		Number(*_Canvas, piece.X + piece.W - 7.0f, piece.Y + 3.0f, text, SHELL_FONT_MONO, 20.0f, Accent_Text(), SHELL_ALIGN_RIGHT);
	}
	if (item.Queue > 0) {
		sprintf(text, "%d", item.Queue);
		_Canvas->Fill(piece.X + 2.0f, piece.Y + piece.H - 34.0f, 20.0f, 24.0f, SHELL_BLACK);
		Number(*_Canvas, piece.X + 12.0f, piece.Y + piece.H - 34.0f, text, SHELL_FONT_MONO, 20.0f, SHELL_WHITE, SHELL_ALIGN_CENTER);
	}
	if (item.State == CARD_HOLD) {
		_Canvas->Fill(piece.X + 2.0f, piece.Y + 2.0f, 16.0f, 22.0f, SHELL_BLACK);
		_Canvas->Fill(piece.X + 5.0f, piece.Y + 5.0f, 4.0f, 16.0f, SHELL_WHITE);
		_Canvas->Fill(piece.X + 12.0f, piece.Y + 5.0f, 4.0f, 16.0f, SHELL_WHITE);
	}
	_Canvas->Fill(piece.X, piece.Y + piece.H - 8.0f, piece.W, 8.0f, SHELL_BLACK);
	if (percent > 0) {
		_Canvas->Fill(piece.X, piece.Y + piece.H - 8.0f, piece.W * percent / 100.0f, 8.0f, item.State == CARD_HOLD ? SHELL_MUTED : accent);
	}
	_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H, 2.0f, item.State == CARD_READY ? accent : (hover ? SHELL_WHITE : SHELL_RULE));
	End_Piece(piece);
}


// The build queues a sidebar tab chooses between (buildqueue.h). The Vehicles and aircraft tab chooses
// between war factory queues only: aircraft have the one queue, which no chip selects.
int Tab_Queue_Kind(int tab)
{
	return((tab <= 1) ? BuildQueue::KIND_STRUCTURE : ((tab == 2) ? BuildQueue::KIND_INFANTRY : BuildQueue::KIND_UNIT));
}


// The queues a sidebar tab lists, as queue indices in number order: those of its kind that have a factory building.
int Tab_Queue_List(int tab, int * list)
{
	if (PlayerPtr == NULL || !PlayerPtr->Has_Build_Queues()) {
		list[0] = 0;
		return(1);
	}
	bool live[BuildQueue::MAX];
	PlayerPtr->Build_Queue_Live(Tab_Queue_Kind(tab), live);
	int count = 0;
	for (int queue = 0; queue < BuildQueue::MAX; queue++) {
		if (live[queue]) {
			list[count++] = queue;
		}
	}
	return(count);
}


int Tab_Queue_Count(int tab)
{
	int list[BuildQueue::MAX];
	return(Tab_Queue_List(tab, list));
}


int Tab_Queue_Selected(int tab)
{
	if (PlayerPtr == NULL) {
		return(0);
	}
	return(PlayerPtr->Build_Queue_Selected(Tab_Queue_Kind(tab)));
}


// Is the queue the one the tab works on?
bool Tab_Queue_Is_Active(int tab, int queue)
{
	if (PlayerPtr == NULL) {
		return(false);
	}
	return(queue == Tab_Queue_Selected(tab) || (_MirrorCount >= 2 && Tab_Queue_Kind(tab) == _MirrorKind && BuildQueue::In_Group(_MirrorQueues, _MirrorCount, queue)));
}


FactoryClass * Tab_Queue_Factory(int tab, int queue)
{
	if (PlayerPtr == NULL) {
		return(NULL);
	}
	switch (tab) {
		case 0: return(PlayerPtr->Build_Queue_Factory(BuildQueue::SLOT_BUILDING, queue));
		case 1: return(PlayerPtr->Build_Queue_Factory(BuildQueue::SLOT_DEFENSE, queue));
		case 2: return(PlayerPtr->Build_Queue_Factory(BuildQueue::SLOT_INFANTRY, queue));
		default: break;
	}
	return(PlayerPtr->Build_Queue_Factory(BuildQueue::SLOT_UNIT, queue));
}


// The factory building a tab's queue belongs to: the war factory on the Vehicles and aircraft tab.
BuildingClass * Tab_Queue_Building(int tab, int queue)
{
	if (PlayerPtr == NULL) {
		return(NULL);
	}
	return(PlayerPtr->Build_Queue_Building(Tab_Queue_Kind(tab), queue));
}


// The rows of queue tabs the sidebar reserves: enough for the tab with the most queues, none while every tab has a single queue.
int Queue_Rows_Wanted(void)
{
	if (!RuleGate::Build_Queues()) {
		return(0);
	}
	int most = 1;
	for (int tab = 0; tab < HUD_TABS; tab++) {
		most = std::max(most, Tab_Queue_Count(tab));
	}
	if (most <= 1) {
		return(0);
	}
	return(std::clamp((most + HUD_QTAB_COLS - 1) / HUD_QTAB_COLS, 1, BuildQueue::MAX / HUD_QTAB_COLS));
}


// A structure being placed is put back at once: its PLACE order would run after the queue changed and act on the new queue.
void Send_Queue_Choice(int kind, int queue)
{
	if (kind == BuildQueue::KIND_STRUCTURE && Map.PendingObjectPtr != 0) {
		Map.PendingObjectPtr = 0;
		Map.PendingObject = 0;
		Map.PendingHouse = HOUSE_NONE;
		Map.Set_Cursor_Shape(0);
	}
	OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::BUILD_QUEUE, BuildQueue::Encode(kind, queue)));
}


// Asks for a queue through the event system; the tabs show the selection once the event has run.
void Select_Tab_Queue(int tab, int queue)
{
	if (PlayerPtr == NULL || queue < 0 || queue >= BuildQueue::MAX) {
		return;
	}
	int const kind = Tab_Queue_Kind(tab);

	// A click on a chip chooses that queue alone: the group ends until the selection changes.
	if (_MirrorCount >= 2 && kind == _MirrorKind) {
		_MirrorLeft = SelectionSerial;
		_MirrorLeftSet = true;
		_MirrorCount = 0;
		_MirrorKind = -1;
	}
	if (queue != PlayerPtr->Build_Queue_Selected(kind) && PlayerPtr->Build_Queue_Is_Live(kind, queue)) {
		Send_Queue_Choice(kind, queue);
	}
}


/// <summary>
/// Works out which queues the selection mirrors: two or more own factory buildings of one kind and nothing
/// else (buildqueue.h). When a group forms, its tab opens and the selected queue is one of its own.
/// </summary>
void Mirror_Update(void)
{
	int kind = -1;
	int queues[BuildQueue::GROUP_MAX];
	int count = 0;

	if (PlayerPtr != NULL && PlayerPtr->Has_Build_Queues() && CurrentObject.Count() >= 2 && CurrentObject.Count() <= BuildQueue::LIST_MAX && !(_MirrorLeftSet && _MirrorLeft == SelectionSerial)) {
		BuildQueue::Selected selection[BuildQueue::LIST_MAX];
		bool whole = true;
		for (int i = 0; i < CurrentObject.Count() && whole; i++) {
			ObjectClass * object = CurrentObject[i];
			BuildingClass * building = (object != NULL && object->What_Am_I() == RTTI_BUILDING) ? (BuildingClass *)object : NULL;
			selection[i] = BuildQueue::Selected{-1, -1};
			if (building == NULL || building->House != PlayerPtr || building->IsInLimbo || !building->Class->Is_Factory()) {
				whole = false;
				break;
			}
			switch (building->Class->ToBuild) {
				case RTTI_BUILDINGTYPE:		selection[i].Kind = BuildQueue::KIND_STRUCTURE; break;
				case RTTI_INFANTRYTYPE:		selection[i].Kind = BuildQueue::KIND_INFANTRY; break;
				case RTTI_UNITTYPE:			selection[i].Kind = BuildQueue::KIND_UNIT; break;
				case RTTI_AIRCRAFTTYPE:		selection[i].Kind = BuildQueue::KIND_AIRCRAFT; break;
				default:					break;
			}
			selection[i].Queue = building->QueueNumber - 1;
		}
		if (whole) {
			kind = BuildQueue::Group_Of(selection, CurrentObject.Count(), queues, count);
		}
	}
	if (kind < 0) {
		count = 0;
	}

	bool changed = (kind != _MirrorKind || count != _MirrorCount);
	for (int i = 0; i < count && !changed; i++) {
		changed = (queues[i] != _MirrorQueues[i]);
	}
	if (!changed) {
		return;
	}
	_MirrorKind = kind;
	_MirrorCount = count;
	for (int i = 0; i < count; i++) {
		_MirrorQueues[i] = queues[i];
	}
	Map.SidebarClass::IsToRedraw = true;
	Map.Flag_To_Redraw();
	if (kind < 0) {
		return;
	}
	bool const busy = Map.PendingObject != 0 || Map.PendingObjectPtr != 0 || Map.IsTargettingMode != SUPER_NONE;
	if (!busy) {
		int const tab = BuildQueue::Tab_Of_Kind(kind, Map.ActiveTab);
		if (tab >= 0) {
			Map.Set_Active_Tab(tab);
		}
	}
	if (!BuildQueue::In_Group(_MirrorQueues, _MirrorCount, PlayerPtr->Build_Queue_Selected(kind))) {
		Send_Queue_Choice(kind, _MirrorQueues[0]);
	}
}


// Brings the camera to the factory building a tab's queue belongs to.
void Center_On_Queue(int tab, int queue)
{
	BuildingClass * building = Tab_Queue_Building(tab, queue);
	if (building != NULL && !building->IsInLimbo) {
		Map.Set_Tactical_Position(building->Center_Coord());
		Map.Flag_To_Redraw(GS_REDRAW_TACTICAL);
	}
}


void Paint_Queue_Tab(HudPieceStruct & piece, int number, bool shown, bool active, bool hover, int percent, bool ready)
{
	unsigned const accent = Accent();
	Begin_Piece(piece, !shown ? SHELL_PANEL : (active ? accent : SHELL_GRID));
	if (shown) {
		if (!active) {
			_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H, 2.0f, hover ? SHELL_WHITE : SHELL_RULE);
		}
		char text[8];
		sprintf(text, "%d", number);
		Number(*_Canvas, piece.X + piece.W / 2.0f, piece.Y + 3.0f, text, SHELL_FONT_MONO, 20.0f, active ? SHELL_BLACK : SHELL_WHITE, SHELL_ALIGN_CENTER);
		if (percent > 0) {
			_Canvas->Fill(piece.X + 4.0f, piece.Y + piece.H - 6.0f, (piece.W - 8.0f) * percent / 100.0f, 4.0f, active ? SHELL_BLACK : (ready ? SHELL_WHITE : accent));
		}
	}
	End_Piece(piece);
}


void Paint_Pager(HudPieceStruct & piece, int page, int pages, int hoverpart)
{
	Begin_Piece(piece, SHELL_PANEL);
	if (pages <= 1) {
		End_Piece(piece);
		return;
	}
	bool canprev = page > 1;
	bool cannext = page < pages;
	_Canvas->Frame(piece.X, piece.Y, 96.0f, piece.H, 2.0f, (hoverpart < 0 && canprev) ? SHELL_WHITE : (canprev ? SHELL_RULE2 : SHELL_RULE));
	_Canvas->Frame(piece.X + piece.W - 96.0f, piece.Y, 96.0f, piece.H, 2.0f, (hoverpart > 0 && cannext) ? SHELL_WHITE : (cannext ? SHELL_RULE2 : SHELL_RULE));
	Draw_Glyph(*_Canvas, GLYPH_UP, piece.X + 32.0f, piece.Y + (piece.H - 32.0f) / 2.0f, 32.0f, 4.0f, canprev ? SHELL_WHITE : SHELL_MUTED, canprev ? 255 : HUD_DISABLED_ALPHA);
	Draw_Glyph(*_Canvas, GLYPH_DOWN, piece.X + piece.W - 64.0f, piece.Y + (piece.H - 32.0f) / 2.0f, 32.0f, 4.0f, cannext ? SHELL_WHITE : SHELL_MUTED, cannext ? 255 : HUD_DISABLED_ALPHA);
	char text[32];
	sprintf(text, "PG %d/%d", page, pages);
	_Canvas->Text(piece.X + piece.W / 2.0f, piece.Y + 9.0f, text, SHELL_FONT_MONO, 24.0f, SHELL_SOFT, SHELL_ALIGN_CENTER);
	End_Piece(piece);
}


/*
**	A house a spectator can watch, as its list and switcher show it.
*/
struct HudWatchRowStruct
{
	char Name[48];
	unsigned Colour;
	bool IsNod;
	bool IsDefeated;
	bool IsCurrent;
};

float const HUD_WATCH_TOP = 56.0f;			// The first row of the house list, below its heading.
float const HUD_WATCH_ROW = 64.0f;
float const HUD_WATCH_PITCH = 72.0f;
float const HUD_WATCH_GAP = 6.0f;			// Between the switcher's cells.


/*
**	The house switcher's cells: the eye (the way back to no house) at the left, as tall as the
**	piece, then one cell per house. Up to eight houses sit in one row; more fill two rows of
**	half height beside the eye, so sixteen keep cells wide enough for their names.
*/
struct HouseBarLayoutStruct
{
	float CellW;
	float CellH;
	int PerRow;
};

HouseBarLayoutStruct House_Bar_Layout(HudPieceStruct const & piece, int count)
{
	HouseBarLayoutStruct layout;
	int const rows = (count > HUD_WATCH_ONE_ROW) ? 2 : 1;
	layout.PerRow = (count + rows - 1) / rows;
	int const cells = layout.PerRow + 1;
	layout.CellW = std::min(84.0f, (piece.W - HUD_WATCH_GAP * (cells - 1)) / cells);
	layout.CellH = (rows == 1) ? piece.H : (piece.H - HUD_WATCH_GAP) / 2.0f;
	return(layout);
}

// Where the switcher's cell of house `index` starts.
float House_Bar_X(HudPieceStruct const & piece, HouseBarLayoutStruct const & layout, int index)
{
	return(piece.X + (index % layout.PerRow + 1) * (layout.CellW + HUD_WATCH_GAP));
}

float House_Bar_Y(HudPieceStruct const & piece, HouseBarLayoutStruct const & layout, int index)
{
	return(piece.Y + (index / layout.PerRow) * (layout.CellH + HUD_WATCH_GAP));
}

/*
**	The house list's row pitch: 72 as always, closer only if the rows would not fit the piece
**	(sixteen rows of 72 do fit the 1624 the list has below the radar).
*/
float House_List_Pitch(HudPieceStruct const & piece, int count)
{
	float const room = piece.H - HUD_WATCH_TOP - 40.0f;
	return(count > 0 ? std::min(HUD_WATCH_PITCH, room / count) : HUD_WATCH_PITCH);
}


/// <summary>
/// The list a spectator watching no house sees where the build controls would be: one row per
/// house in its colour, the one under the pointer framed in white.
/// </summary>
void Paint_House_List(HudPieceStruct & piece, HudWatchRowStruct const * rows, int count, int hover)
{
	Begin_Piece(piece, SHELL_PANEL);
	_Canvas->Text(piece.X + 4.0f, piece.Y + 8.0f, "WATCH A HOUSE", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	_Canvas->Fill(piece.X, piece.Y + 40.0f, piece.W, 2.0f, SHELL_RULE);
	float const pitch = House_List_Pitch(piece, count);
	float const rowh = HUD_WATCH_ROW - (HUD_WATCH_PITCH - pitch);
	for (int index = 0; index < count; index++) {
		HudWatchRowStruct const & row = rows[index];
		float const x = piece.X;
		float const y = piece.Y + HUD_WATCH_TOP + index * pitch;
		_Canvas->Fill(x, y, piece.W, rowh, SHELL_PANEL2);
		_Canvas->Fill(x, y, 10.0f, rowh, row.Colour, row.IsDefeated ? 110 : 255);
		char const * side = row.IsDefeated ? "OUT" : (row.IsNod ? "NOD" : "GDI");
		float const sidew = _Canvas->Measure(side, SHELL_FONT_MONO, 18.0f, 0.14f);
		float const room = piece.W - 28.0f - sidew - 24.0f;
		float size = Fit_Size(*_Canvas, row.Name, SHELL_FONT_DISPLAY, std::min(28.0f, rowh * 0.44f), 16.0f, room);
		std::string shown = Ellipsis(*_Canvas, row.Name, SHELL_FONT_DISPLAY, size, room);
		_Canvas->Text(x + 28.0f, y + (rowh - size * 1.2f) * 0.5f, shown.c_str(), SHELL_FONT_DISPLAY, size, row.IsDefeated ? SHELL_MUTED : SHELL_WHITE);
		_Canvas->Text(x + piece.W - 16.0f, y + (rowh - 22.0f) * 0.5f, side, SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.14f);
		_Canvas->Frame(x, y, piece.W, rowh, 2.0f, (hover == index) ? SHELL_WHITE : SHELL_RULE);
	}
	float const below = piece.Y + HUD_WATCH_TOP + std::max(count, 1) * pitch + 8.0f;
	if (count == 0) {
		_Canvas->Text(piece.X + 4.0f, piece.Y + HUD_WATCH_TOP + 8.0f, "NO HOUSES", SHELL_FONT_MONO, 20.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.14f);
	} else {
		_Canvas->Text(piece.X + 4.0f, below, "OR CLICK ONE OF ITS UNITS", SHELL_FONT_MONO, 18.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.14f);
	}
	End_Piece(piece);
}


/// <summary>
/// The switcher a spectator watching a house sees in place of the mode buttons: the eye, which
/// goes back to no house, then a cell per house; the watched one is filled with its colour.
/// </summary>
/// <param name="hover">0 for the eye, 1 on for a house, -1 for none.</param>
void Paint_House_Bar(HudPieceStruct & piece, HudWatchRowStruct const * rows, int count, int hover)
{
	Begin_Piece(piece, SHELL_PANEL);
	HouseBarLayoutStruct const layout = House_Bar_Layout(piece, count);
	float const cellw = layout.CellW;
	float const cellh = layout.CellH;
	float const strip = (cellh < piece.H) ? 5.0f : 8.0f;
	float const eye = std::min(cellw, piece.H) * 0.6f;
	_Canvas->Frame(piece.X, piece.Y, cellw, piece.H, 2.0f, (hover == 0) ? SHELL_WHITE : HUD_SHEET_FRAME);
	Draw_Glyph(*_Canvas, GLYPH_EYE, piece.X + (cellw - eye) / 2.0f, piece.Y + (piece.H - eye) / 2.0f, eye, std::max(1.5f, eye * 0.065f), HUD_OBSERVER_GREY);
	for (int index = 0; index < count; index++) {
		HudWatchRowStruct const & row = rows[index];
		float const x = House_Bar_X(piece, layout, index);
		float const y = House_Bar_Y(piece, layout, index);
		char abbrev[4] = {};
		strncpy(abbrev, row.Name, 3);
		if (row.IsCurrent) {
			_Canvas->Fill(x, y, cellw, cellh, row.Colour);
		} else {
			_Canvas->Fill(x, y, cellw, cellh, SHELL_PANEL2);
			_Canvas->Fill(x, y + cellh - strip, cellw, strip, row.Colour, row.IsDefeated ? 110 : 255);
		}
		float size = Fit_Size(*_Canvas, abbrev, SHELL_FONT_MONO, std::min(20.0f, (cellh - strip) * 0.6f), 11.0f, cellw - 8.0f);
		unsigned ink = row.IsCurrent ? SHELL_BLACK : (row.IsDefeated ? SHELL_MUTED : SHELL_WHITE);
		_Canvas->Text(x + cellw / 2.0f, y + (cellh - strip - size * 1.2f) * 0.5f, abbrev, SHELL_FONT_MONO, size, ink, SHELL_ALIGN_CENTER);
		_Canvas->Frame(x, y, cellw, cellh, 2.0f, (row.IsCurrent || hover == index + 1) ? SHELL_WHITE : HUD_SHEET_FRAME);
	}
	End_Piece(piece);
}


/// <summary>
/// Fills the rows of the houses a spectator can watch, in house order, and returns how many.
/// The houses themselves go to the second list when one is given.
/// </summary>
int Watch_Rows(HudWatchRowStruct * rows, HouseClass ** houses = nullptr)
{
	HouseClass * list[HUD_WATCH_HOUSES];
	int count = Observer_View_Houses(list, HUD_WATCH_HOUSES);
	HouseClass const * current = Observer_View_House();
	for (int index = 0; index < count; index++) {
		HudWatchRowStruct & row = rows[index];
		memset(&row, 0, sizeof(row));
		strncpy(row.Name, (char const *)list[index]->IniName, sizeof(row.Name) - 1);
		Upper(row.Name);
		row.Colour = House_Accent(list[index]);
		row.IsNod = House_Is_Nod(list[index]);
		row.IsDefeated = list[index]->IsDefeated;
		row.IsCurrent = (list[index] == current);
		if (houses != nullptr) {
			houses[index] = list[index];
		}
	}
	return(count);
}


/// <summary>
/// A hash of what the house list and switcher show, so they are painted again only on a change.
/// </summary>
unsigned long long Watch_Rows_Key(HudWatchRowStruct const * rows, int count)
{
	unsigned long long key = 1469598103934665603ULL;
	for (int index = 0; index < count; index++) {
		key = Hash_Text(key, rows[index].Name);
		key = Hash_Add(key, rows[index].Colour);
		key = Hash_Add(key, (rows[index].IsNod ? 1u : 0u) | (rows[index].IsDefeated ? 2u : 0u) | (rows[index].IsCurrent ? 4u : 0u));
	}
	return(Hash_Add(key, (unsigned)count));
}


/// <summary>
/// Paints the parts of the sidebar that never change: the panel and its rules.
/// </summary>
void Paint_Base(void)
{
	_Canvas->Reset_Transform();
	_Canvas->Clear_Clip();
	_Canvas->Clear(SHELL_PANEL);
	_Canvas->Set_Transform(_Scale, 0.0f, 0.0f);
	_Canvas->Fill(0.0f, 0.0f, 2.0f, HUD_DESIGN_HEIGHT, SHELL_RULE);
	HudPieceStruct const & radar = _Pieces[PIECE_RADAR];
	_Canvas->Frame(radar.X - 2.0f, radar.Y - 2.0f, radar.W + 4.0f, radar.H + 4.0f, 2.0f, SHELL_RULE);
	_Canvas->Sync();
	for (int index = 0; index < PIECE_COUNT; index++) {
		_Pieces[index].IsValid = false;
	}
	_IsPushAll = true;
}


/// <summary>
/// Reports the income of the last minute of play, from the credits harvested, as a rolling
/// average. The harvested-credits counter (income only, never spending) is sampled once per
/// second of game time into a ring of a minute's samples; the figure is the gain over the
/// samples held, scaled to a minute, and is worked out once per sample so that it never
/// jitters between samples. Game time is the frame count, so it is right at every game speed
/// and holds still while the game is paused. Returns -1 until there are a few seconds of data,
/// which is again the case for a while after the house asked about changes.
/// </summary>
int Income_Per_Minute(HouseClass const * house)
{
	static int _shown = -1;
	if (house == NULL) {
		return(-1);
	}
	int second = Frame / TICKS_PER_SECOND;
	if (_IncomeHouse != house || (_IncomeCount > 0 && second < _IncomeFrame[(_IncomeHead + HUD_INCOME_RING - 1) % HUD_INCOME_RING])) {
		_IncomeHouse = house;
		_IncomeCount = 0;
		_IncomeHead = 0;
		_shown = -1;
	}
	int last = (_IncomeHead + HUD_INCOME_RING - 1) % HUD_INCOME_RING;
	if (_IncomeCount == 0 || second != _IncomeFrame[last]) {
		_IncomeFrame[_IncomeHead] = second;
		_IncomeValue[_IncomeHead] = house->HarvestedCredits;
		_IncomeHead = (_IncomeHead + 1) % HUD_INCOME_RING;
		_IncomeCount = std::min(_IncomeCount + 1, HUD_INCOME_RING);
		last = (_IncomeHead + HUD_INCOME_RING - 1) % HUD_INCOME_RING;
		int first = (_IncomeHead + HUD_INCOME_RING - _IncomeCount) % HUD_INCOME_RING;
		int seconds = _IncomeFrame[last] - _IncomeFrame[first];
		if (seconds < 5) {
			_shown = -1;
		} else {
			long long gained = (long long)_IncomeValue[last] - (long long)_IncomeValue[first];
			_shown = (int)(std::max(gained, 0LL) * 60 / seconds);
		}
	}
	return(_shown);
}


/// <summary>
/// Is the piece part of the sidebar in this mode (Spectate_Mode)? A spectator has no mode
/// buttons, and while no house is watched the house list stands in for the build controls.
/// </summary>
bool Piece_Shown(int index, int spectate)
{
	if (index >= PIECE_QTAB) {
		return(spectate == 0 && _QueueRow);
	}
	if (spectate == 0) {
		return(index < PIECE_HOUSELIST);
	}
	if (index >= PIECE_MODE && index < PIECE_MODE + HUD_MODES) {
		return(false);
	}
	if (spectate == 1) {
		return(index < PIECE_MODE || index == PIECE_HOUSELIST);
	}
	return(index != PIECE_HOUSELIST);
}


int Page_Count(void);

/// <summary>
/// Finds the piece under a point of the screen.
/// </summary>
int Hit_Test(Point2D const & xy, int & part)
{
	part = 0;
	if (!_IsLaidOut || xy.X < SidebarRect.X || xy.X >= SidebarRect.X + _Width || xy.Y < 0 || xy.Y >= _Height) {
		return(-1);
	}
	float x = (xy.X - SidebarRect.X) / _Scale;
	float y = xy.Y / _Scale;
	int const spectate = Spectate_Mode();
	for (int index = 0; index < PIECE_COUNT; index++) {
		HudPieceStruct const & piece = _Pieces[index];
		if (!Piece_Shown(index, spectate)) continue;
		if (x >= piece.X && x < piece.X + piece.W && y >= piece.Y && y < piece.Y + piece.H) {
			if (index == PIECE_HOUSELIST) {
				HouseClass * houses[HUD_WATCH_HOUSES];
				int const count = Observer_View_Houses(houses, HUD_WATCH_HOUSES);
				float const pitch = House_List_Pitch(piece, count);
				float const rowh = HUD_WATCH_ROW - (HUD_WATCH_PITCH - pitch);
				int const row = (int)floorf((y - piece.Y - HUD_WATCH_TOP) / pitch);
				if (y >= piece.Y + HUD_WATCH_TOP && row < count && y < piece.Y + HUD_WATCH_TOP + row * pitch + rowh) {
					part = row + 1;
				}
			} else if (index == PIECE_HOUSEBAR) {
				HouseClass * houses[HUD_WATCH_HOUSES];
				int const count = Observer_View_Houses(houses, HUD_WATCH_HOUSES);
				HouseBarLayoutStruct const layout = House_Bar_Layout(piece, count);
				int const cell = (int)floorf((x - piece.X) / (layout.CellW + HUD_WATCH_GAP));
				int const line = (int)floorf((y - piece.Y) / (layout.CellH + HUD_WATCH_GAP));
				bool const inside = x < piece.X + cell * (layout.CellW + HUD_WATCH_GAP) + layout.CellW
					&& y < piece.Y + line * (layout.CellH + HUD_WATCH_GAP) + layout.CellH;
				if (cell == 0 && x < piece.X + layout.CellW) {
					part = 1;
				} else if (cell > 0 && cell <= layout.PerRow && inside) {
					int const house = line * layout.PerRow + cell - 1;
					if (house < count) {
						part = house + 2;
					}
				}
			} else if (index == PIECE_CLOCK) {
				if (x < _ClockSplitX) {
					part = 1;
				}
			} else if (index == PIECE_PAGER) {
				if (Page_Count() <= 1) {
					return(-1);
				}
				if (x < piece.X + 96.0f) {
					part = -1;
				} else if (x >= piece.X + piece.W - 96.0f) {
					part = 1;
				}
			}
			return(index);
		}
	}
	return(-1);
}


bool Mode_Is_On(int mode)
{
	switch (mode) {
		case MODE_REPAIR:	return(Map.IsRepairMode);
		case MODE_SELL:		return(Map.IsSellMode);
		case MODE_POWER:	return(Map.IsPowerMode);
		case MODE_WAYPOINT:	return(Map.IsWaypointMode);
		default:			break;
	}
	return(false);
}


bool Mode_Is_Enabled(int mode)
{
	if (mode != MODE_OPTIONS && Observer_View_Spectating()) {
		return(false);
	}
	if (mode == MODE_REPAIR || mode == MODE_SELL || mode == MODE_POWER) {
		return(PlayerPtr != NULL && PlayerPtr->CurBuildings > 0);
	}
	if (mode == MODE_WAYPOINT) {
		return(PlayerPtr != NULL);
	}
	return(true);
}


int Page_Count(void)
{
	return(std::max(1, (Map.Tab_Row_Count() + _Rows - 1) / _Rows));
}


int Page_Number(void)
{
	return(std::min(Page_Count(), (Map.Column[0].TopIndex + _Rows - 1) / _Rows + 1));
}


/// <summary>
/// Turns the build grid by a whole page.
/// </summary>
bool Turn_Page(bool up)
{
	int rows = Map.Tab_Row_Count();
	int top = Map.Column[0].TopIndex;
	int target = up ? std::max(0, top - _Rows) : top + _Rows;
	target = std::clamp(target, 0, std::max(0, rows - _Rows));
	if (target == top) {
		return(false);
	}
	for (int c = 0; c < SidebarClass::COLUMNS; c++) {
		Map.Column[c].TopIndex = target;
		Map.Column[c].Scroller = 0;
		Map.Column[c].Slid = 0;
		Map.Column[c].IsScrolling = false;
		Map.Column[c].IsToRedraw = true;
	}
	Map.Flag_To_Redraw();
	return(true);
}


void Format_Clock(char * text, int seconds, char const * prefix)
{
	seconds = std::max(seconds, 0);
	if (seconds >= 3600) {
		sprintf(text, "%s%d:%02d:%02d", prefix, seconds / 3600, (seconds / 60) % 60, seconds % 60);
	} else {
		sprintf(text, "%s%02d:%02d", prefix, seconds / 60, seconds % 60);
	}
}


void Format_Hill_Time(char * text, int ms)
{
	int seconds = std::max(ms, 0) / 1000;
	sprintf(text, "%d:%02d", seconds / 60, seconds % 60);
}


/// <summary>
/// Makes sure a readout's picture exists at the size wanted.
/// </summary>
bool Ready_Overlay(HudOverlayClass & gadget, int width, int height)
{
	if (gadget.Image == nullptr || gadget.Image->Get_Width() < width || gadget.Image->Get_Height() < height) {
		delete gadget.Image;
		gadget.Image = new DSurface(width, height);
		_TimerKey = 0;
		_TipKey = 0;
	}
	if (_Over == nullptr) {
		_Over = new ShellCanvasClass;
	}
	return(_Over->Resize(std::max(_Over->Get_Width(), width), std::max(_Over->Get_Height(), height)));
}


/// <summary>
/// Keeps the objective time limit readout: a panel centred at the top of the battlefield
/// while a mission timer runs. It is drawn again only when the second, the colour band or
/// the pulse step changes.
/// </summary>
void Update_Timer(void)
{
	if (Scen == NULL || !Scen->MissionTimer.Is_Active() || !GameActive || Debug_Map) {
		_TimerGadget.Width = 0;
		_TimerGadget.Height = 0;
		_TimerKey = 0;
		_TimerTotal = 0;
		return;
	}

	int ticks = (int)Scen->MissionTimer;
	int seconds = ticks / TICKS_PER_SECOND;
	_TimerTotal = std::max(_TimerTotal, ticks);
	unsigned now = timeGetTime();
	bool flash = (int)(_TimerFlashUntil - now) > 0 && ((now / 150) & 1) == 0;
	int band = (seconds <= 60) ? 2 : ((seconds <= 300) ? 1 : 0);
	int pulse = (band == 2) ? (int)((now / 120) % 10) : 0;
	if (pulse > 5) pulse = 10 - pulse;

	float const boxw = 620.0f;
	float const boxh = 168.0f;
	int width = (int)ceilf(boxw * _Scale);
	int height = (int)ceilf(boxh * _Scale);
	if (!Ready_Overlay(_TimerGadget, width, height)) {
		_TimerGadget.Width = 0;
		_TimerGadget.Height = 0;
		return;
	}

	unsigned long long key = 1469598103934665603ULL;
	key = Hash_Add(key, (unsigned)seconds);
	key = Hash_Add(key, (unsigned)band);
	key = Hash_Add(key, (unsigned)pulse);
	key = Hash_Add(key, flash ? 1u : 0u);
	key = Hash_Add(key, (unsigned)width);
	if (key != _TimerKey) {
		_TimerKey = key;
		unsigned ink = (band == 2) ? SHELL_RED : ((band == 1) ? SHELL_AMBER : SHELL_WHITE);
		unsigned fill = SHELL_BLACK;
		unsigned label = SHELL_MUTED;
		if (flash) {
			fill = ink;
			ink = SHELL_BLACK;
			label = SHELL_BLACK;
		}
		int alpha = 255 - pulse * 22;
		_Over->Set_Transform(_Scale, 0.0f, 0.0f);
		_Over->Set_Clip(0.0f, 0.0f, boxw, boxh);
		_Over->Fill(0.0f, 0.0f, boxw, boxh, fill);
		_Over->Frame(0.0f, 0.0f, boxw, boxh, 2.0f, (band == 0) ? SHELL_RULE2 : ink);
		_Over->Text(boxw / 2.0f, 14.0f, "OBJECTIVE TIME LIMIT", SHELL_FONT_MONO, 24.0f, label, SHELL_ALIGN_CENTER, 0.16f);
		char text[32];
		Format_Clock(text, seconds, "");
		Number(*_Over, boxw / 2.0f, 46.0f, text, SHELL_FONT_DISPLAY, 76.0f, ink, SHELL_ALIGN_CENTER, alpha);
		float fraction = (_TimerTotal > 0) ? std::clamp((float)ticks / (float)_TimerTotal, 0.0f, 1.0f) : 0.0f;
		_Over->Fill(24.0f, boxh - 22.0f, boxw - 48.0f, 8.0f, flash ? SHELL_BLACK : SHELL_PANEL2);
		_Over->Fill(24.0f, boxh - 22.0f, (boxw - 48.0f) * fraction, 8.0f, ink);
		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, width, height, *_TimerGadget.Image, 0, 0);
	}

	_TimerGadget.X = Tactical_Screen_Rect().X + (Tactical_Screen_Rect().Width - width) / 2;
	_TimerGadget.Y = Tactical_Screen_Rect().Y + (int)(28.0f * _Scale);
	_TimerGadget.Width = width;
	_TimerGadget.Height = height;
	_TimerGadget.IsArmed = true;
}


/// <summary>
/// Names the key a command is bound to at present, or nothing if it has none.
/// </summary>
std::string Command_Key(CommandClass const * command)
{
	if (command != NULL) {
		for (int index = 0; index < HotkeyCommands.Count(); index++) {
			if (HotkeyCommands.Fetch_By_Position(index) == command) {
				char buffer[128];
				buffer[0] = '\0';
				Build_Hotkey_String((KeyNumType)HotkeyCommands.Fetch_ID_By_Position(index), buffer);
				Upper(buffer);
				return(std::string(buffer));
			}
		}
	}
	return(std::string());
}


CommandClass const * Bar_Command(int index)
{
	if (!_BarIsLooked) {
		_BarIsLooked = true;
		for (int bar = 0; bar < BAR_COUNT; bar++) {
			_BarCommands[bar] = Find_Command(_BarDefs[bar].Command);
		}
	}
	return(_BarCommands[index]);
}


// The order mode buttons (ordermode.h), which the bar shows under the Definitive rules only.
bool Bar_Is_Order_Mode(int index)
{
	return(index == BAR_ATTACKMOVE || index == BAR_HOLDGROUND || index == BAR_AGGRESSIVE || index == BAR_HOLDFIRE || index == BAR_REVERSE || index == BAR_SCOUT || index == BAR_PRONE);
}


StanceType Bar_Stance(int index)
{
	if (index == BAR_GUARD) {
		return(STANCE_GUARD);
	}
	return(index == BAR_AGGRESSIVE ? STANCE_AGGRESSIVE : (index == BAR_HOLDFIRE ? STANCE_HOLD_FIRE : STANCE_HOLD_GROUND));
}


bool Bar_Is_On(int index)
{
	switch (index) {
		case BAR_BEACON:	return(Beacon_Is_Placing());
		case BAR_TAUNT:		return(_TauntIsOn);
		case BAR_ATTACKMOVE:	return(Order_Attack_Move());
		case BAR_REVERSE:		return(Order_Reverse_Move());
		case BAR_GUARD:
			if (!Order_Modes_Available()) {
				return(false);
			}
			[[fallthrough]];
		case BAR_HOLDGROUND:
		case BAR_AGGRESSIVE:
		case BAR_HOLDFIRE: {
			int eligible = 0;
			int holding = 0;
			Order_Stance_Count(Bar_Stance(index), eligible, holding);
			return(eligible > 0 && holding == eligible);
		}
		case BAR_SCOUT: {
			int eligible = 0;
			int scouting = 0;
			Scout_Count(eligible, scouting);
			return(eligible > 0 && scouting == eligible);
		}
		case BAR_PRONE: {
			int eligible = 0;
			int holding = 0;
			Prone_Count(eligible, holding);
			return(PronePick::Lamp(eligible, holding) == PronePick::LAMP_ON);
		}
		default:			break;
	}
	return(false);
}


// Hold ground or Scout on only part of the selection: drawn with a half-length foot bar.
bool Bar_Is_Partial(int index)
{
	int eligible = 0;
	int some = 0;
	if ((index == BAR_GUARD && Order_Modes_Available()) || index == BAR_HOLDGROUND || index == BAR_AGGRESSIVE || index == BAR_HOLDFIRE) {
		Order_Stance_Count(Bar_Stance(index), eligible, some);
	} else if (index == BAR_SCOUT) {
		Scout_Count(eligible, some);
	} else if (index == BAR_PRONE) {
		Prone_Count(eligible, some);
		return(PronePick::Lamp(eligible, some) == PronePick::LAMP_HALF);
	}
	return(some > 0 && some < eligible);
}


/// <summary>
/// Does a bar button apply at the moment? Orders need a selection, chat a network game,
/// diplomacy a selection in a game with other players, and the tools a structure.
/// </summary>
bool Bar_Is_Enabled(int index)
{
	if (index == BAR_SELECTION || Bar_Command(index) == NULL || PlayerPtr == NULL) {
		return(false);
	}
	bool selected = CurrentObject.Count() > 0;
	switch (index) {
		case BAR_DIPLOMACY:
			return(selected && Session.Type != GAME_NORMAL);
		case BAR_TAUNT:
			return(Taunt_Available());
		case BAR_GUARD:
		case BAR_STOP:
		case BAR_SCATTER:
		case BAR_DEPLOY:
		case BAR_SELECTTYPE:
			return(selected);
		case BAR_ATTACKMOVE:
			for (int at = 0; at < CurrentObject.Count(); at++) {
				if (Order_Can_Attack_Move(dynamic_cast<TechnoClass const *>(CurrentObject[at]))) {
					return(Order_Modes_Available());
				}
			}
			return(false);
		case BAR_HOLDGROUND:
		case BAR_AGGRESSIVE:
		case BAR_HOLDFIRE: {
			int eligible = 0;
			int holding = 0;
			Order_Stance_Count(Bar_Stance(index), eligible, holding);
			return(eligible > 0 && Order_Modes_Available());
		}
		case BAR_REVERSE:
			for (int at = 0; at < CurrentObject.Count(); at++) {
				if (Order_Can_Reverse(dynamic_cast<TechnoClass const *>(CurrentObject[at]))) {
					return(Order_Modes_Available());
				}
			}
			return(false);
		case BAR_SCOUT: {
			int eligible = 0;
			int scouting = 0;
			Scout_Count(eligible, scouting);

			// Scouts already out can still be stopped once the map has nothing left to find.
			return(eligible > 0 && (scouting > 0 || Scout_Available()));
		}
		case BAR_PRONE: {
			int eligible = 0;
			int holding = 0;
			Prone_Count(eligible, holding);
			return(eligible > 0 && Prone_Available());
		}
		default:
			break;
	}
	return(true);
}


/// <summary>
/// Lays the command bar out across the bottom of the battlefield and paints its backdrop.
/// </summary>
void Bar_Layout(void)
{
	_BarHeight = Hud_Bottom_Height();
	_BarWidth = std::max(0, VisibleRect.Width - _Width);
	if (_BarHeight <= 0 || _BarWidth <= 0) {
		_BarHeight = 0;
		return;
	}
	if (_BarCanvas == nullptr) {
		_BarCanvas = new ShellCanvasClass;
	}
	if (!_BarCanvas->Resize(_BarWidth, _BarHeight)) {
		_BarHeight = 0;
		return;
	}
	if (_BarGadget.Image == nullptr || _BarGadget.Image->Get_Width() != _BarWidth || _BarGadget.Image->Get_Height() != _BarHeight) {
		delete _BarGadget.Image;
		_BarGadget.Image = new DSurface(_BarWidth, _BarHeight);
	}

	/*
	**	Functional groups separated by 24 u (with a 2 u SHELL_RULE2 rule centred in the gap):
	**	System | Selection + SelectType | Commands | Move modes | Segmented Stances | Toggles | flex void | Right-anchored Teams | Beacon.
	*/
	float const top = 12.0f;
	float const high = 72.0f;
	float const selw = 420.0f;
	float const groupgap = 24.0f;
	float const btngap = 8.0f;
	float const designw = floorf(_BarWidth / _Scale);
	float widths[BAR_COUNT];
	_BarHasOrders = Order_Modes_Available();
	for (int pass = 0; pass < 2; pass++) {
		_BarHasLabels = (pass == 0);
		for (int index = 0; index < BAR_COUNT; index++) {
			if (index == BAR_SELECTION) {
				widths[index] = selw;
			} else if (Bar_Is_Order_Mode(index) && !_BarHasOrders) {
				widths[index] = 0.0f;
			} else if (_BarHasLabels && index == BAR_OPTIONS) {
				widths[index] = floorf(40.0f + 40.0f + 14.0f + _BarCanvas->Measure(_BarDefs[index].Label, SHELL_FONT_BODY_BOLD, 24.0f) + 0.5f);
			} else {
				widths[index] = 72.0f;
			}
		}
		float left_needed = 24.0f
			+ widths[BAR_OPTIONS] + btngap + widths[BAR_DIPLOMACY] + btngap + widths[BAR_CHAT] + btngap + widths[BAR_TAUNT]
			+ groupgap + widths[BAR_SELECTION] + btngap + widths[BAR_SELECTTYPE] + groupgap;
		if (_BarHasOrders) {
			left_needed += (widths[BAR_STOP] + btngap + widths[BAR_SCATTER] + btngap + widths[BAR_DEPLOY])
				+ groupgap + (widths[BAR_ATTACKMOVE] + btngap + widths[BAR_REVERSE])
				+ groupgap + (widths[BAR_AGGRESSIVE] + widths[BAR_GUARD] + widths[BAR_HOLDGROUND] + widths[BAR_HOLDFIRE])
				+ groupgap + (widths[BAR_SCOUT] + btngap + widths[BAR_PRONE]);
		} else {
			left_needed += widths[BAR_GUARD] + btngap + widths[BAR_STOP] + btngap + widths[BAR_SCATTER] + btngap + widths[BAR_DEPLOY];
		}
		float const teams_min = HUD_TEAMS * 52.0f + 6.0f * (HUD_TEAMS - 1);
		float const right_needed = 24.0f + widths[BAR_BEACON] + groupgap + teams_min + 16.0f;
		if (left_needed + right_needed <= designw) {
			break;
		}
	}

	for (int index = 0; index < BAR_COUNT; index++) {
		_BarPieces[index].X = 0.0f;
		_BarPieces[index].Y = top;
		_BarPieces[index].W = 0.0f;
		_BarPieces[index].H = high;
		_BarPieces[index].IsValid = false;
	}

	std::vector<float> rules;
	float x = 24.0f;
	auto place_btn = [&](int idx, float after_gap) {
		_BarPieces[idx].X = x;
		_BarPieces[idx].Y = top;
		_BarPieces[idx].W = widths[idx];
		_BarPieces[idx].H = high;
		_BarPieces[idx].IsValid = false;
		x += widths[idx] + after_gap;
	};
	auto end_group = [&]() {
		rules.push_back(x - btngap + 11.0f);
		x = x - btngap + groupgap;
	};

	// 1. System: Options, Diplomacy, Chat, Taunt
	place_btn(BAR_OPTIONS, btngap);
	place_btn(BAR_DIPLOMACY, btngap);
	place_btn(BAR_CHAT, btngap);
	place_btn(BAR_TAUNT, btngap);
	end_group();

	// 2. Selection: SEL readout + Select Type
	place_btn(BAR_SELECTION, btngap);
	place_btn(BAR_SELECTTYPE, btngap);
	end_group();

	if (_BarHasOrders) {
		// 3. One-shot commands: Stop, Scatter, Deploy
		place_btn(BAR_STOP, btngap);
		place_btn(BAR_SCATTER, btngap);
		place_btn(BAR_DEPLOY, btngap);
		end_group();

		// 4. Armed move modes: Attack-move, Reverse
		place_btn(BAR_ATTACKMOVE, btngap);
		place_btn(BAR_REVERSE, btngap);
		end_group();

		// 5. Joined 4-cell segmented Stance control (0 u internal gap): Aggressive, Guard, Hold ground, Hold fire
		place_btn(BAR_AGGRESSIVE, 0.0f);
		place_btn(BAR_GUARD, 0.0f);
		place_btn(BAR_HOLDGROUND, 0.0f);
		place_btn(BAR_HOLDFIRE, btngap);
		end_group();

		// 6. Behaviour toggles: Scout, Prone
		place_btn(BAR_SCOUT, btngap);
		place_btn(BAR_PRONE, 0.0f);
	} else {
		// Classic orders: Guard, Stop, Scatter, Deploy
		place_btn(BAR_GUARD, btngap);
		place_btn(BAR_STOP, btngap);
		place_btn(BAR_SCATTER, btngap);
		place_btn(BAR_DEPLOY, 0.0f);
	}

	float const left_end = x;

	// Right Tools: Beacon at right edge, preceded by a 2 u group rule and right-anchored Control Groups 1..9.
	float const beacon_x = designw - 24.0f - widths[BAR_BEACON];
	_BarPieces[BAR_BEACON].X = beacon_x;
	_BarPieces[BAR_BEACON].Y = top;
	_BarPieces[BAR_BEACON].W = widths[BAR_BEACON];
	_BarPieces[BAR_BEACON].H = high;
	_BarPieces[BAR_BEACON].IsValid = false;
	rules.push_back(beacon_x - 13.0f);

	{
		float const gapw = 6.0f;
		float const right_limit = beacon_x - groupgap;
		float const room = std::max(0.0f, right_limit - (left_end + 16.0f));
		float const cell = std::clamp(floorf((room - gapw * (HUD_TEAMS - 1)) / HUD_TEAMS), 36.0f, HUD_TEAM_WIDTH);
		float const rowwidth = cell * HUD_TEAMS + gapw * (HUD_TEAMS - 1);
		float tx = std::max(left_end + 12.0f, right_limit - rowwidth);
		for (int team = 0; team < HUD_TEAMS; team++) {
			_TeamPieces[team].X = tx;
			_TeamPieces[team].Y = top;
			_TeamPieces[team].W = cell;
			_TeamPieces[team].H = high;
			_TeamPieces[team].IsValid = false;
			_TeamPieces[team].Key = 0;
			tx += cell + gapw;
		}
	}

	_BarCanvas->Reset_Transform();
	_BarCanvas->Clear_Clip();
	_BarCanvas->Clear(SHELL_PANEL);
	_BarCanvas->Set_Transform(_Scale, 0.0f, 0.0f);
	_BarCanvas->Fill(0.0f, 0.0f, designw, 2.0f, SHELL_RULE);
	for (float rx : rules) {
		_BarCanvas->Fill(rx, 24.0f, 2.0f, 48.0f, SHELL_RULE2);
	}
	_BarCanvas->Sync();
	Copy_Canvas(*_BarCanvas, 0, 0, _BarWidth, _BarHeight, *_BarGadget.Image, 0, 0);
}


void Bar_End_Piece(HudPieceStruct & piece)
{
	_BarCanvas->Clear_Clip();
	_BarCanvas->Sync();
	piece.IsValid = true;
	Rect rect = Piece_Rect(piece);
	Copy_Canvas(*_BarCanvas, rect.X, rect.Y, rect.Width, rect.Height, *_BarGadget.Image, rect.X, rect.Y);
}


// Half-second steps of the taunt wait still to run, 0 to 10; the button redraws only when it changes.
unsigned Bar_Cooldown_Steps(int index)
{
	if (index != BAR_TAUNT || !Bar_Is_Enabled(index)) {
		return(0);
	}
	return((Taunt_Cooldown_Ms() + 499) / 500);
}


void Paint_Bar_Button(int index, bool on, bool enabled, bool hover, bool partial = false)
{
	HudPieceStruct & piece = _BarPieces[index];
	if (piece.W <= 0.0f) {
		piece.IsValid = true;
		return;
	}
	bool const labelled = _BarHasLabels && index == BAR_OPTIONS;
	bool const segmented = _BarHasOrders && (index == BAR_AGGRESSIVE || index == BAR_GUARD || index == BAR_HOLDGROUND || index == BAR_HOLDFIRE);
	int const ink_alpha = enabled ? 255 : HUD_DISABLED_ALPHA;
	unsigned const ink = !enabled ? SHELL_MUTED : (on ? Accent_Text() : SHELL_WHITE);
	_BarCanvas->Set_Transform(_Scale, 0.0f, 0.0f);
	_BarCanvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	_BarCanvas->Fill(piece.X, piece.Y, piece.W, piece.H, on ? SHELL_PANEL2 : SHELL_PANEL);
	if (_BarDefs[index].Glyph == GLYPH_GEAR) {
		Draw_Trace(*_BarCanvas, _TraceCog, labelled ? piece.X + 40.0f : piece.X + piece.W / 2.0f, piece.Y + piece.H / 2.0f, 66.0f / HUD_MODE_CELL, ink, on ? SHELL_PANEL2 : SHELL_PANEL, ink_alpha);
	} else {
		Draw_Icon(*_BarCanvas, _BarDefs[index].Glyph, piece.X, piece.Y, piece.W, piece.H, ink, 0.6f, ink_alpha);
	}
	if (labelled) {
		_BarCanvas->Text(piece.X + 74.0f, piece.Y + 19.0f, _BarDefs[index].Label, SHELL_FONT_BODY_BOLD, 24.0f, ink, SHELL_ALIGN_LEFT, 0.0f, ink_alpha);
	}
	if (on) {
		_BarCanvas->Fill(piece.X, piece.Y + piece.H - 6.0f, piece.W, 6.0f, Accent());
	} else if (partial && enabled) {
		// Indeterminate dashed foot across the full width (6 u on / 6 u off), never a 50%-length progress bar.
		for (float dx = 0.0f; dx < piece.W; dx += 12.0f) {
			_BarCanvas->Fill(piece.X + dx, piece.Y + piece.H - 6.0f, std::min(6.0f, piece.W - dx), 6.0f, Accent());
		}
	}
	unsigned wait = Bar_Cooldown_Steps(index);
	if (wait > 0) {
		float room = piece.W - 16.0f;
		_BarCanvas->Fill(piece.X + 8.0f, piece.Y + piece.H - 18.0f, room, 6.0f, SHELL_RULE);
		_BarCanvas->Fill(piece.X + 8.0f, piece.Y + piece.H - 18.0f, room * (float)std::min(wait, 10u) / 10.0f, 6.0f, Accent());
	}
	{
		std::string chip = Options.ShowKeyHints ? Command_Key(Bar_Command(index)) : std::string();
		if (!chip.empty() && chip.size() <= 3) {
			float chipw = _BarCanvas->Measure(chip.c_str(), SHELL_FONT_MONO, 16.0f) + 10.0f;
			_BarCanvas->Fill(piece.X + piece.W - chipw - 4.0f, piece.Y + 4.0f, chipw, 22.0f, SHELL_PANEL2);
			_BarCanvas->Text(piece.X + piece.W - chipw / 2.0f - 4.0f, piece.Y + 5.0f, chip.c_str(), SHELL_FONT_MONO, 16.0f, enabled ? Accent_Text() : SHELL_MUTED, SHELL_ALIGN_CENTER, 0.0f, ink_alpha);
		}
	}
	if (segmented) {
		unsigned const outer = enabled ? SHELL_RULE2 : SHELL_RULE;
		_BarCanvas->Fill(piece.X, piece.Y, piece.W, 2.0f, outer);
		_BarCanvas->Fill(piece.X, piece.Y + piece.H - 2.0f, piece.W, 2.0f, outer);
		if (index == BAR_AGGRESSIVE) {
			_BarCanvas->Fill(piece.X, piece.Y, 2.0f, piece.H, outer);
		} else {
			_BarCanvas->Fill(piece.X, piece.Y + 2.0f, 2.0f, piece.H - 4.0f, SHELL_RULE);
		}
		if (index == BAR_HOLDFIRE) {
			_BarCanvas->Fill(piece.X + piece.W - 2.0f, piece.Y, 2.0f, piece.H, outer);
		}
		if (on || (hover && enabled)) {
			_BarCanvas->Frame(piece.X, piece.Y, piece.W, piece.H, 2.0f, on ? Accent() : SHELL_WHITE);
		}
	} else {
		unsigned const border = on ? Accent() : ((hover && enabled) ? SHELL_WHITE : (enabled ? SHELL_RULE2 : SHELL_RULE));
		_BarCanvas->Frame(piece.X, piece.Y, piece.W, piece.H, 2.0f, border);
	}
	Bar_End_Piece(piece);
}


/// <summary>
/// Paints the selection readout (D9): a 96 x 72 u cameo well of the primary selected type on the
/// left with a 4 u accent edge, followed by the unit name, health bar/percentage, power figure and count.
/// </summary>
void Paint_Bar_Selection(void)
{
	HudPieceStruct & piece = _BarPieces[BAR_SELECTION];
	_BarCanvas->Set_Transform(_Scale, 0.0f, 0.0f);
	_BarCanvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	_BarCanvas->Fill(piece.X, piece.Y, piece.W, piece.H, SHELL_PANEL2);
	bool const any = _SelCount > 0;
	float const wellw = 96.0f;
	_BarCanvas->Fill(piece.X, piece.Y, wellw, piece.H, any ? SHELL_BLACK : SHELL_PANEL);
	if (any) {
		HudCameoStruct const * cameo = (_SelType != NULL) ? Fetch_Cameo(Cameo_Stem_For_Player(_SelType).c_str(), Sidebar_Cameo_For_Player(_SelType)) : nullptr;
		if (cameo != nullptr) {
			Draw_Cameo(*_BarCanvas, *cameo, false, piece.X, piece.Y, wellw, piece.H);
		} else {
			_BarCanvas->Text(piece.X + wellw * 0.5f, piece.Y + 22.0f, "SEL", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.12f);
		}
		_BarCanvas->Fill(piece.X, piece.Y, 4.0f, piece.H, Accent());
	} else {
		_BarCanvas->Text(piece.X + wellw * 0.5f, piece.Y + 22.0f, "SEL", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.12f, HUD_DISABLED_ALPHA);
	}
	_BarCanvas->Fill(piece.X + wellw, piece.Y, 2.0f, piece.H, SHELL_RULE);
	_SelIsScrolling = false;
	if (!any) {
		float size = Fit_Size(*_BarCanvas, "NOTHING SELECTED", SHELL_FONT_MONO, 22.0f, 18.0f, piece.W - wellw - 28.0f, 0.1f);
		_BarCanvas->Text(piece.X + wellw + 16.0f, piece.Y + 22.0f, "NOTHING SELECTED", SHELL_FONT_MONO, size, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);
	} else {
		char text[32];
		float const left = piece.X + wellw + 12.0f;
		float countw = Number_Width(*_BarCanvas, "x000", SHELL_FONT_DISPLAY, 26.0f);
		float right = piece.X + piece.W - 12.0f - countw - 12.0f;
		sprintf(text, "x%d", _SelCount);
		Number(*_BarCanvas, piece.X + piece.W - 12.0f, piece.Y + 19.0f, text, SHELL_FONT_DISPLAY, 26.0f, Accent_Text(), SHELL_ALIGN_RIGHT);
		_BarCanvas->Fill(right + 6.0f, piece.Y + 10.0f, 2.0f, piece.H - 20.0f, SHELL_RULE);

		float room = right - left;
		float size = Fit_Size(*_BarCanvas, _SelName, SHELL_FONT_BODY_BOLD, 24.0f, 16.0f, room);
		float namew = _BarCanvas->Measure(_SelName, SHELL_FONT_BODY_BOLD, size);
		float nametop = piece.Y + 6.0f + (24.0f - size) * 0.5f;
		if (namew <= room) {
			_BarCanvas->Text(left, nametop, _SelName, SHELL_FONT_BODY_BOLD, size, SHELL_WHITE);
		} else {
			_SelIsScrolling = true;
			float span = namew + 60.0f;
			float shift = fmodf((timeGetTime() / 120) * 4.0f, span);
			_BarCanvas->Set_Clip(left, piece.Y + 2.0f, room, 38.0f);
			_BarCanvas->Text(left - shift, nametop, _SelName, SHELL_FONT_BODY_BOLD, size, SHELL_WHITE);
			_BarCanvas->Text(left - shift + span, nametop, _SelName, SHELL_FONT_BODY_BOLD, size, SHELL_WHITE);
			_BarCanvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
		}

		float percentw = Number_Width(*_BarCanvas, "100%", SHELL_FONT_MONO, 20.0f);
		float powerw = Power_Figure_Width(*_BarCanvas, _SelPlus, _SelMinus, 20.0f);
		float barw = std::max(20.0f, room - percentw - 12.0f - (powerw > 0.0f ? powerw + 14.0f : 0.0f));
		if (powerw > 0.0f) {
			Draw_Power_Figure(*_BarCanvas, right - percentw - 12.0f - powerw, piece.Y + 39.0f, _SelPlus, _SelMinus, 20.0f, SHELL_GREEN, SHELL_RED);
		}
		unsigned health = Health_Ink(_SelHealth);
		_BarCanvas->Fill(left, piece.Y + 47.0f, barw, 12.0f, SHELL_BLACK);
		_BarCanvas->Fill(left, piece.Y + 47.0f, barw * _SelHealth / 100.0f, 12.0f, health);
		sprintf(text, "%d%%", _SelHealth);
		Number(*_BarCanvas, right, piece.Y + 39.0f, text, SHELL_FONT_MONO, 20.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
	}
	_BarCanvas->Frame(piece.X, piece.Y, piece.W, piece.H, 2.0f, SHELL_RULE);
	Bar_End_Piece(piece);
}


/// <summary>
/// The colour for a health figure, at the engine's own condition thresholds: green above
/// ConditionYellow, amber down to ConditionRed, red below.
/// </summary>
unsigned Health_Ink(int percent)
{
	int yellow = (Rule != NULL) ? (int)(Rule->ConditionYellow * 100.0 + 0.5) : 50;
	int red = (Rule != NULL) ? (int)(Rule->ConditionRed * 100.0 + 0.5) : 25;
	return((percent > yellow) ? SHELL_GREEN : ((percent > red) ? SHELL_AMBER : SHELL_RED));
}


/// <summary>
/// Finds one of the engine's numbered team commands.
/// </summary>
CommandClass const * Team_Command(char const * kind, int team)
{
	char name[48];
	sprintf(name, "Team%s_%d", kind, team + 1);
	return(Find_Command(name));
}


/// <summary>
/// Reads the player's control groups from the objects that carry their numbers: how many are
/// in each, their average health, the commonest type, and whether the group is what is
/// selected. A group whose health has fallen since the last look is taken to be under attack.
/// </summary>
void Gather_Teams(void)
{
	int counts[HUD_TEAMS] = {};
	int selected[HUD_TEAMS] = {};
	double health[HUD_TEAMS] = {};
	double worst[HUD_TEAMS] = {1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0};
	TechnoTypeClass const * types[HUD_TEAMS][12] = {};
	int typecounts[HUD_TEAMS][12] = {};
	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass * object = Technos[index];
		if (object == NULL || object->IsInLimbo || object->Group < 0 || object->Group >= HUD_TEAMS || object->House == NULL || !object->House->Is_Player_Control()) {
			continue;
		}
		int team = object->Group;
		counts[team]++;
		health[team] += object->Get_Health_Ratio();
		worst[team] = std::min(worst[team], object->Get_Health_Ratio());
		if (object->IsSelected) {
			selected[team]++;
		}
		TechnoTypeClass const * type = static_cast<TechnoTypeClass const *>(object->Class_Of());
		for (int slot = 0; slot < 12; slot++) {
			if (types[team][slot] == type || types[team][slot] == NULL) {
				types[team][slot] = type;
				typecounts[team][slot]++;
				break;
			}
		}
	}
	unsigned now = timeGetTime();
	for (int team = 0; team < HUD_TEAMS; team++) {
		HudTeamStruct & entry = _Teams[team];
		int percent = (counts[team] > 0) ? std::clamp((int)(health[team] * 100.0 / counts[team] + 0.5), 0, 100) : 0;
		if (counts[team] > 0 && entry.Count > 0 && (percent < entry.Health || counts[team] < entry.Count)) {
			entry.FlashUntil = now + 2500;
		}
		entry.Count = counts[team];
		entry.Health = percent;
		entry.Worst = (counts[team] > 0) ? std::clamp((int)(worst[team] * 100.0 + 0.5), 0, 100) : 0;
		entry.IsSelected = counts[team] > 0 && selected[team] == counts[team] && CurrentObject.Count() == counts[team];
		entry.Type = NULL;
		int best = 0;
		for (int slot = 0; slot < 12; slot++) {
			if (typecounts[team][slot] > best) {
				best = typecounts[team][slot];
				entry.Type = types[team][slot];
			}
		}
	}
}


/// <summary>
/// Paints one team tab: its number, how many it holds, the cameo of its commonest type, and
/// a thin health bar that flashes while the team is under attack.
/// </summary>
void Paint_Team(int team, bool hover, bool flash)
{
	HudPieceStruct & piece = _TeamPieces[team];
	HudTeamStruct const & entry = _Teams[team];
	_BarCanvas->Set_Transform(_Scale, 0.0f, 0.0f);
	_BarCanvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	if (entry.Count <= 0) {
		/*
		**	An empty slot: a ghost frame and its single digit centred (no duplicate key-chip digit).
		*/
		_BarCanvas->Fill(piece.X, piece.Y, piece.W, piece.H, SHELL_PANEL);
		char label[8];
		sprintf(label, "%d", team + 1);
		Number(*_BarCanvas, piece.X + piece.W * 0.5f, piece.Y + (piece.H - 26.0f) * 0.5f, label, SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, HUD_DISABLED_ALPHA);
		_BarCanvas->Frame(piece.X, piece.Y, piece.W, piece.H, 2.0f, hover ? SHELL_MUTED : SHELL_RULE);
		Bar_End_Piece(piece);
		return;
	}
	unsigned accent = Accent();
	_BarCanvas->Fill(piece.X, piece.Y, piece.W, piece.H, SHELL_PANEL2);
	char text[16];
	if (piece.W >= 86.0f) {
		float const numw = 20.0f;
		_BarCanvas->Fill(piece.X, piece.Y, numw, piece.H - 8.0f, entry.IsSelected ? accent : SHELL_BLACK);
		sprintf(text, "%d", team + 1);
		Number(*_BarCanvas, piece.X + numw * 0.5f, piece.Y + 20.0f, text, SHELL_FONT_MONO, 22.0f, entry.IsSelected ? SHELL_BLACK : SHELL_WHITE, SHELL_ALIGN_CENTER);

		HudCameoStruct const * cameo = (entry.Type != NULL) ? Fetch_Cameo(Cameo_Stem_For_Player(entry.Type).c_str(), Sidebar_Cameo_For_Player(entry.Type)) : nullptr;
		if (cameo != nullptr) {
			Draw_Cameo(*_BarCanvas, *cameo, false, piece.X + 22.0f, piece.Y + 8.0f, 64.0f, 48.0f);
		}
		sprintf(text, "x%d", entry.Count);
		float const chipw = _BarCanvas->Measure(text, SHELL_FONT_MONO, 16.0f) + 10.0f;
		_BarCanvas->Fill(piece.X + piece.W - chipw - 2.0f, piece.Y + piece.H - 30.0f, chipw, 20.0f, SHELL_BLACK, 215);
		_BarCanvas->Text(piece.X + piece.W - 7.0f, piece.Y + piece.H - 30.0f, text, SHELL_FONT_MONO, 16.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
	} else {
		sprintf(text, "%d", team + 1);
		Number(*_BarCanvas, piece.X + piece.W * 0.5f, piece.Y + 6.0f, text, SHELL_FONT_MONO, 22.0f, entry.IsSelected ? Accent_Text() : SHELL_WHITE, SHELL_ALIGN_CENTER);
		sprintf(text, "x%d", entry.Count);
		float const size = Fit_Size(*_BarCanvas, text, SHELL_FONT_MONO, 18.0f, 16.0f, piece.W - 6.0f);
		_BarCanvas->Text(piece.X + piece.W * 0.5f, piece.Y + 34.0f, text, SHELL_FONT_MONO, size, SHELL_SOFT, SHELL_ALIGN_CENTER);
	}

	// The bar's length is the team's average; its colour is its worst-off member's state.
	unsigned health = Health_Ink(entry.Worst);
	_BarCanvas->Fill(piece.X, piece.Y + piece.H - 8.0f, piece.W, 8.0f, SHELL_BLACK);
	_BarCanvas->Fill(piece.X, piece.Y + piece.H - 8.0f, piece.W * entry.Health / 100.0f, 8.0f, flash ? SHELL_WHITE : health);
	_BarCanvas->Frame(piece.X, piece.Y, piece.W, piece.H, 2.0f, flash ? SHELL_RED : (entry.IsSelected ? accent : (hover ? SHELL_WHITE : SHELL_RULE)));
	Bar_End_Piece(piece);
}


/// <summary>
/// Says why a greyed bar button cannot be used at the moment.
/// </summary>
char const * Bar_Reason(int bar)
{
	bool selected = CurrentObject.Count() > 0;
	switch (bar) {
		case BAR_DIPLOMACY:
			if (Session.Type == GAME_NORMAL) return("There is no diplomacy in the campaign.");
			return("Select a unit or structure of the side to ally with first.");
		case BAR_GUARD:
		case BAR_STOP:
		case BAR_SCATTER:
		case BAR_DEPLOY:
			return("Select units first.");
		case BAR_ATTACKMOVE:
			return("Select armed ground units or infantry first. Engineers, medics, unarmed vehicles and aircraft do not attack-move.");
		case BAR_HOLDGROUND:
		case BAR_AGGRESSIVE:
		case BAR_HOLDFIRE:
			return("Select armed ground units or infantry first. Engineers, unarmed vehicles and aircraft take no stance.");
		case BAR_REVERSE:
			return("Select armed vehicles or mechs first. Infantry, hover, tunnelling and unarmed vehicles, harvesters, trains and aircraft cannot reverse.");
		case BAR_SCOUT:
			if (Order_Modes_Available() && !Scout_Available()) return("This map is shown whole and has no fog: there is nothing to scout.");
			return("Select units first. Harvesters, weed eaters, MCVs and units inside something do not scout.");
		case BAR_PRONE:
			return("Select infantry first. Civilians, cyborgs and jumpjet infantry do not go prone.");
		case BAR_SELECTTYPE:
			return("Select a unit first; this then selects every unit of its type.");
		case BAR_BEACON:
			return("Beacons are not available in this game.");
		case BAR_TAUNT:
			return("Taunts are for skirmish and network games, and not for observers.");
		default:
			break;
	}
	return(selected ? "Not available." : "Select units first.");
}


/// <summary>
/// Brings the command bar up to date. Like the sidebar's pieces, a button is drawn again
/// only when what it shows changes; the bar's picture is then copied onto the composite by
/// its gadget, through the interface path.
/// </summary>
void Update_Bar(void)
{
	_BarGadget.Width = 0;
	_BarGadget.Height = 0;
	if (_BarHeight <= 0 || _BarCanvas == nullptr || _BarGadget.Image == nullptr || CompositeSurface == NULL || Debug_Map) {
		return;
	}

	// A match on other rules than the last shows or hides the order mode buttons.
	if (_BarHasOrders != Order_Modes_Available()) {
		Bar_Layout();
		if (_BarHeight <= 0) {
			return;
		}
	}

	/*
	**	The selection is looked at a few times a second.
	*/
	if (Frame - _SelFrame >= 4 || Frame < _SelFrame) {
		_SelFrame = Frame;
		_SelCount = CurrentObject.Count();
		_SelName[0] = '\0';
		_SelType = NULL;
		double health = 0.0;
		bool mixed = false;
		ObjectTypeClass const * first = NULL;
		TechnoTypeClass const * sel_types[16] = {};
		int sel_counts[16] = {};
		for (int index = 0; index < _SelCount; index++) {
			ObjectClass const * object = CurrentObject[index];
			if (object == NULL) continue;
			ObjectTypeClass const * type = object->Class_Of();
			if (index == 0) {
				first = type;
			} else if (type != first) {
				mixed = true;
			}
			if (object->Is_Techno()) {
				TechnoTypeClass const * ttype = static_cast<TechnoTypeClass const *>(type);
				for (int slot = 0; slot < 16; slot++) {
					if (sel_types[slot] == ttype || sel_types[slot] == NULL) {
						sel_types[slot] = ttype;
						sel_counts[slot]++;
						break;
					}
				}
			}
			health += object->Get_Health_Ratio();
		}
		int best_sel = 0;
		for (int slot = 0; slot < 16; slot++) {
			if (sel_counts[slot] > best_sel) {
				best_sel = sel_counts[slot];
				_SelType = sel_types[slot];
			}
		}
		_SelPlus = 0;
		_SelMinus = 0;
		if (_SelCount > 0 && !mixed && first != NULL && first->Fetch_RTTI() == RTTI_BUILDINGTYPE) {
			BuildingTypeClass const * kind = (BuildingTypeClass const *)first;
			_SelPlus = std::max(kind->Power, 0);
			_SelMinus = std::max(kind->Drain, 0);
		}
		if (_SelCount > 0) {
			_SelHealth = std::clamp((int)(health * 100.0 / _SelCount + 0.5), 0, 100);
			if (mixed || first == NULL) {
				strcpy(_SelName, "Mixed group");
			} else {
				strncpy(_SelName, first->Full_Name(), sizeof(_SelName) - 1);
				_SelName[sizeof(_SelName) - 1] = '\0';
			}
			int eligible = 0;
			int scouting = 0;
			Scout_Count(eligible, scouting);
			if (scouting > 0 && scouting == _SelCount) {
				strncat(_SelName, " (scouting)", sizeof(_SelName) - strlen(_SelName) - 1);
			}
		} else {
			_SelHealth = 0;
		}
	}

	unsigned long long const seed = 1469598103934665603ULL;
	for (int index = 0; index < BAR_COUNT; index++) {
		HudPieceStruct & piece = _BarPieces[index];
		unsigned long long key;
		if (index == BAR_SELECTION) {
			key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Text(Hash_Add(seed, Accent()), _SelName), (unsigned)_SelCount), (unsigned)_SelHealth), (unsigned)_SelPlus), (unsigned)_SelMinus), (unsigned long long)(uintptr_t)_SelType);
			if (_SelIsScrolling) {
				key = Hash_Add(key, timeGetTime() / 120);
			}
			if (!piece.IsValid || key != piece.Key) {
				piece.Key = key;
				Paint_Bar_Selection();
			}
			continue;
		}
		if (piece.W <= 0.0f) {
			piece.IsValid = true;
			continue;
		}
		bool on = Bar_Is_On(index);
		bool enabled = Bar_Is_Enabled(index);
		bool hover = (_Hover == PIECE_COUNT + index);
		bool partial = Bar_Is_Partial(index);
		key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(seed, on ? 1u : 0u), enabled ? 1u : 0u), hover ? 1u : 0u), Accent()), partial ? 1u : 0u);
		key = Hash_Text(key, Options.ShowKeyHints ? Command_Key(Bar_Command(index)).c_str() : "");
		key = Hash_Add(key, Bar_Cooldown_Steps(index));
		if (!piece.IsValid || key != piece.Key) {
			piece.Key = key;
			Paint_Bar_Button(index, on, enabled, hover, partial);
		}
	}

	/*
	**	Team tabs: looked at every few frames, drawn again only when one changes.
	*/
	if (Frame - _TeamFrame >= 6 || Frame < _TeamFrame) {
		_TeamFrame = Frame;
		Gather_Teams();
	}
	unsigned now = timeGetTime();
	for (int team = 0; team < HUD_TEAMS; team++) {
		HudPieceStruct & piece = _TeamPieces[team];
		HudTeamStruct const & entry = _Teams[team];
		bool hover = (_Hover == PIECE_COUNT + BAR_COUNT + team);
		bool flash = entry.Count > 0 && (int)(entry.FlashUntil - now) > 0 && ((now / 200) & 1) == 0;
		unsigned long long key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(seed, (unsigned)entry.Count), (unsigned)entry.Health), (unsigned long long)(uintptr_t)entry.Type), Accent()), (unsigned)Health_Ink(entry.Worst));
		if (entry.Count > 0 && entry.Type != NULL && Fetch_Cameo(Cameo_Stem_For_Player(entry.Type).c_str(), Sidebar_Cameo_For_Player(entry.Type)) == nullptr) {
			key = Hash_Add(key, now / 100);		// A team shown by name may be scrolling it.
		}
		key = Hash_Add(Hash_Add(Hash_Add(key, entry.IsSelected ? 1u : 0u), hover ? 1u : 0u), flash ? 1u : 0u);
		if (!piece.IsValid || key != piece.Key) {
			piece.Key = key;
			Paint_Team(team, hover, flash);
		}
	}

	_BarGadget.X = 0;
	_BarGadget.Y = CompositeSurface->Get_Height() - _BarHeight;
	_BarGadget.Width = std::min(_BarWidth, CompositeSurface->Get_Width());
	_BarGadget.Height = _BarHeight;
	_BarGadget.IsArmed = true;
}


/// <summary>
/// Finds the bar button under a point of the screen.
/// </summary>
/// <returns>Returns with the button, -1 for the bar's own ground, or -2 if the point is off the bar.</returns>
int Bar_Hit(Point2D const & xy)
{
	if (_BarHeight <= 0 || _BarGadget.Width <= 0 || xy.X < 0 || xy.X >= _BarGadget.Width || xy.Y < _BarGadget.Y || xy.Y >= _BarGadget.Y + _BarHeight) {
		return(-2);
	}
	float x = xy.X / _Scale;
	float y = (xy.Y - _BarGadget.Y) / _Scale;
	for (int index = 0; index < BAR_COUNT; index++) {
		HudPieceStruct const & piece = _BarPieces[index];
		if (x >= piece.X && x < piece.X + piece.W && y >= piece.Y && y < piece.Y + piece.H) {
			return(index);
		}
	}
	for (int team = 0; team < HUD_TEAMS; team++) {
		HudPieceStruct const & piece = _TeamPieces[team];
		if (x >= piece.X && x < piece.X + piece.W && y >= piece.Y && y < piece.Y + piece.H) {
			return(BAR_COUNT + team);
		}
	}
	return(-1);
}


/// <summary>
/// Keeps the score card: a panel over the battlefield listing every side of a skirmish or
/// network game, toggled with Tab. The game runs on underneath. The picture is drawn again
/// at most twice a second.
/// </summary>
void Wrap_Text(ShellCanvasClass & canvas, std::string const & text, ShellFontType font, float size, float width, std::vector<std::string> & out);
std::string Upper_Name(HouseClass const * house);

char const * Horde_Difficulty_Upper(int difficulty)
{
	static char const * const names[4] = {"EASY", "NORMAL", "HARD", "BRUTAL"};
	return(names[std::clamp(difficulty, 0, 3)]);
}

// The arena tracker's label: the arena overlay's title in capitals (DISC ARENA).
std::string Arena_Label(void)
{
	std::string label = GameModes::Arena_Title();
	for (char & letter : label) {
		letter = (char)std::toupper((unsigned char)letter);
	}
	return(label);
}

/// <summary>
/// The fuller game mode readouts the trackers at the top of the battlefield leave out, one line
/// each, for the score card: what a Horde level brings and the yards lost, Orbital Drop's zones
/// and bays, and every team's score in Disc Arena and under a time limit.
/// </summary>
void Mode_Score_Notes(std::vector<std::string> & notes)
{
	char text[96];
	auto table = [&](char const * head, ArenaRowType const * rows, int shown) {
		std::string line = head;
		for (int at = 0; at < shown; at++) {
			HouseClass const * house = (rows[at].House >= 0 && rows[at].House < Houses.Count()) ? Houses[rows[at].House] : NULL;
			if (house == NULL) continue;
			line += (at == 0) ? "  " : "  /  ";
			line += Upper_Name(house);
			if (rows[at].Members > 1) {
				sprintf(text, " +%d", rows[at].Members - 1);
				line += text;
			}
			sprintf(text, " %d", rows[at].Score);
			line += text;
		}
		notes.push_back(line);
	};

	HordeStatusType horde{};
	if (Horde::Status(horde)) {
		sprintf(text, "HORDE  %s%s  TECH LEVEL %d", Horde_Difficulty_Upper(horde.Difficulty), horde.Versus ? "  VERSUS" : "", horde.TechLevel);
		std::string line = text;
		if (horde.Tags != 0 && horde.TagLevel > 0) {
			line += (horde.TagLevel == horde.Level && horde.Phase == HORDE_PHASE_LEVEL) ? "  /  THIS LEVEL:" : "  /  NEXT LEVEL:";
			if (horde.Tags & HORDE_TAG_WALL_BREAKERS) line += " WALL BREAKERS";
			if (horde.Tags & HORDE_TAG_FLYERS) line += " FLYERS";
			if (horde.Tags & HORDE_TAG_ELITES) {
				line += " ELITES";
			} else if (horde.Tags & HORDE_TAG_VETERANS) {
				line += " VETERANS";
			}
			if (horde.Tags & HORDE_TAG_AIRDROP) line += " AIR DROP";
			if (horde.Tags & HORDE_TAG_VEHICLES) line += " VEHICLES";
			if (horde.Tags & HORDE_TAG_AIR_RAIDS) line += " AIR RAIDS";
		}
		std::string lost;
		for (int at = 0; at < horde.PlayerCount; at++) {
			if (!horde.PlayerYard[at] && horde.PlayerHouse[at] >= 0 && horde.PlayerHouse[at] < Houses.Count()) {
				lost += (lost.empty() ? "" : ", ") + Upper_Name(Houses[horde.PlayerHouse[at]]);
			}
		}
		if (!lost.empty()) {
			line += "  /  NO YARD: " + lost;
		}
		notes.push_back(line);
	}

	if (GameModes::Is_Drop_Active()) {
		std::string line = "DROP ZONES";
		int const zones = GameModes::Drop_Zone_Count();
		for (int zone = 0; zone < zones; zone++) {
			int const holder = GameModes::Drop_Zone_Holder(zone);
			HouseClass const * house = (holder >= 0 && holder < Houses.Count()) ? Houses[holder] : NULL;
			sprintf(text, "%s%c ", zone == 0 ? "  " : "  /  ", 'A' + zone);
			line += text;
			line += GameModes::Drop_Zone_Contested(zone) ? std::string("CONTESTED") : (house != NULL ? Upper_Name(house) : std::string("OPEN"));
		}
		notes.push_back(line);
		DropStatusType drop{};
		if (!PlayerPtr->IsObserver && GameModes::Drop_Status(PlayerPtr, drop)) {
			sprintf(text, "YOUR BAYS %d  /  LANDING ZONE %s", drop.Bays, drop.NoBay ? "HELD ZONE" : (drop.Forward ? "FORWARD" : "BAY APRON"));
			line = text;
			std::string const setkey = Command_Key(Find_Command("SetDropZone"));
			if (!setkey.empty()) {
				line += "  /  SET IT [" + setkey + "]";
			}
			notes.push_back(line);
		}
	}

	ArenaStatusType arena{};
	if (GameModes::Arena_Status(PlayerPtr, arena)) {
		ArenaRowType rows[HUD_SCORE_TEAMS];
		table(Arena_Label().c_str(), rows, GameModes::Arena_Table(rows, HUD_SCORE_TEAMS));
	}
	TimedStatusType timed{};
	if (GameModes::Timed_Status(timed)) {
		ArenaRowType rows[HUD_SCORE_TEAMS];
		sprintf(text, "TIME LIMIT %d MIN", timed.LimitMinutes);
		table(text, rows, GameModes::Timed_Table(rows, HUD_SCORE_TEAMS));
	}
}


void Update_Score(void)
{
	Net_Latency_Update(timeGetTime());
	_ScoreGadget.Width = 0;
	_ScoreGadget.Height = 0;
	if (!_ScoreIsOn || !GameActive || Debug_Map || PlayerPtr == NULL || Session.Type == GAME_NORMAL || CompositeSurface == NULL) {
		_ScoreAt = 0;
		return;
	}

	int rows[16];
	int count = 0;
	for (int index = 0; index < Houses.Count() && count < 16; index++) {
		HouseClass const * house = Houses[index];
		if (house == NULL || house->Class == NULL || !house->Class->IsMultiplay || house->IsObserver || Horde::Is_Horde(house)) continue;
		rows[count++] = index;
	}
	if (count == 0) {
		return;
	}

	bool const ping = Net_Latency_Active();
	float const pingx = 1672.0f;
	float const boxw = ping ? 2200.0f : 1640.0f;
	float const headh = 72.0f;
	float const rowh = 58.0f;
	float const noteh = 34.0f;
	std::vector<std::string> notes;
	if (Ready_Overlay(_ScoreGadget, 1, 1)) {
		std::vector<std::string> lines;
		Mode_Score_Notes(lines);
		Net_Latency_Footer(lines);
		_Over->Set_Transform(_Scale, 0.0f, 0.0f);
		for (std::string const & line : lines) {
			Wrap_Text(*_Over, line, SHELL_FONT_MONO, 22.0f, boxw - 56.0f, notes);
		}
	}
	float boxh = headh + 52.0f + rowh * count + 20.0f + (notes.empty() ? 0.0f : noteh * notes.size() + 16.0f);
	int width = (int)ceilf(boxw * _Scale);
	int height = (int)ceilf(boxh * _Scale);
	if (width > Tactical_Screen_Rect().Width || height > Tactical_Screen_Rect().Height || !Ready_Overlay(_ScoreGadget, width, height)) {
		return;
	}

	unsigned now = timeGetTime();
	if (_ScoreAt == 0 || now - _ScoreAt >= (_ScoreIsScrolling ? 110u : 500u)) {
		_ScoreAt = now;
		_ScoreIsScrolling = false;
		unsigned accent = Accent();
		_Over->Set_Transform(_Scale, 0.0f, 0.0f);
		_Over->Set_Clip(0.0f, 0.0f, boxw, boxh);
		_Over->Fill(0.0f, 0.0f, boxw, boxh, SHELL_PANEL);
		_Over->Fill(0.0f, 0.0f, boxw, headh, accent);
		_Over->Text(28.0f, 18.0f, "SCORE CARD", SHELL_FONT_DISPLAY, 30.0f, SHELL_BLACK, SHELL_ALIGN_LEFT, 0.1f);
		char clock[32];
		Format_Clock(clock, (Scen != NULL) ? (int)(Scen->ElapsedTimer.Value() / TIMER_SECOND) : 0, "T+");
		_Over->Text(boxw - 28.0f, 22.0f, clock, SHELL_FONT_MONO, 26.0f, SHELL_BLACK, SHELL_ALIGN_RIGHT);

		bool const hill = GameModes::Is_Hill_Active();
		bool const horde = !hill && Horde::Is_Active();
		int const columns = hill ? 7 : (horde ? 8 : 6);
		char const * const heads[8] = {"KILLS", "LOSSES", "UNITS", "STRUCT", "CREDITS", "ARMY", hill ? "HILL" : "LEVEL", "HORDE KILLS"};
		float const colx6[6] = {760.0f, 920.0f, 1080.0f, 1240.0f, 1420.0f, 1612.0f};
		float const colx7[7] = {740.0f, 880.0f, 1020.0f, 1160.0f, 1320.0f, 1470.0f, 1612.0f};
		float const colx8[8] = {700.0f, 820.0f, 930.0f, 1040.0f, 1170.0f, 1290.0f, 1400.0f, 1612.0f};
		float const * const colx = hill ? colx7 : (horde ? colx8 : colx6);
		float const namew = horde ? 480.0f : 560.0f;
		float y = headh + 14.0f;
		_Over->Text(76.0f, y, "SIDE", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		for (int column = 0; column < columns; column++) {
			_Over->Text(colx[column], y, heads[column], SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.1f);
		}
		if (ping) {
			_Over->Text(pingx, y, Net_Latency_Header().c_str(), SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);
		}
		y = headh + 52.0f;
		bool seeall = PlayerPtr->IsObserver || PlayerPtr->IsDefeated;
		for (int row = 0; row < count; row++) {
			HouseClass * house = Houses[rows[row]];
			bool mine = (house == PlayerPtr);
			bool open = seeall || mine || PlayerPtr->Is_Ally(house);
			unsigned ink = house->IsDefeated ? SHELL_MUTED : SHELL_WHITE;
			if (mine) {
				_Over->Fill(0.0f, y, boxw, rowh, SHELL_PANEL2);
			}
			_Over->Fill(0.0f, y, boxw, 2.0f, SHELL_RULE);
			unsigned colour = ((unsigned)std::clamp(house->RemapColorRGB.Get_Red(), 0, 255) << 16) |
				((unsigned)std::clamp(house->RemapColorRGB.Get_Green(), 0, 255) << 8) |
				(unsigned)std::clamp(house->RemapColorRGB.Get_Blue(), 0, 255);
			_Over->Fill(28.0f, y + 14.0f, 30.0f, 30.0f, colour);
			char text[96];
			strncpy(text, (char const *)house->IniName, sizeof(text) - 1);
			text[sizeof(text) - 1] = '\0';
			if (text[0] == '\0') strcpy(text, "--------");
			if (!house->IsHuman) {
				// The level and style the seat plays, so a Random style shows what it drew.
				size_t const at = strlen(text);
				snprintf(text + at, sizeof(text) - at, "  %s %s", Computer_Level_Name(Computer_Level(house->Difficulty)), AIPersonality::Of(house).Name);
				for (char * letter = text + at; *letter != '\0'; letter++) *letter = (char)toupper((unsigned char)*letter);
			}
			if (house->IsDefeated && strlen(text) < 70) strcat(text, "  (DEFEATED)");
			float namesize = Fit_Size(*_Over, text, SHELL_FONT_BODY_BOLD, 28.0f, 18.0f, namew);
			if (_Over->Measure(text, SHELL_FONT_BODY_BOLD, namesize) <= namew) {
				_Over->Text(76.0f, y + 10.0f, text, SHELL_FONT_BODY_BOLD, namesize, ink);
			} else {
				Scroll_Text(*_Over, 76.0f, y + 10.0f, namew, rowh - 12.0f, text, SHELL_FONT_BODY_BOLD, namesize, ink, 0.0f, 0.0f, boxw, boxh);
				_ScoreIsScrolling = true;
			}

			int kills = 0;
			for (int h = 0; h < (int)ARRAY_SIZE(house->UnitsKilled); h++) {
				kills += house->UnitsKilled[h] + house->BuildingsKilled[h];
			}
			int values[6] = {kills, house->UnitsLost + house->BuildingsLost, house->CurUnits + house->CurInfantry + house->CurAircraft,
				house->CurBuildings, house->Available_Money(), Shell_Score_Army(rows[row])};
			for (int column = 0; column < 6; column++) {
				// Kills and losses are public, as on the old score list; a rival's live strength is not.
				if ((column >= 2 && !open) || values[column] < 0) {
					strcpy(text, "-");
				} else {
					sprintf(text, "%d", values[column]);
				}
				_Over->Text(colx[column], y + 13.0f, text, SHELL_FONT_MONO, 26.0f, ink, SHELL_ALIGN_RIGHT);
			}
			if (ping) {
				NetLatencyRowType latency;
				Net_Latency_Row(house, latency);
				if (!latency.HasValue) {
					_Over->Text(pingx + 88.0f, y + 13.0f, "-", SHELL_FONT_MONO, 26.0f, SHELL_MUTED, SHELL_ALIGN_LEFT);
				} else if (latency.IsLocal) {
					_Over->Text(pingx, y + 13.0f, latency.Value.c_str(), SHELL_FONT_MONO, 26.0f, SHELL_SOFT, SHELL_ALIGN_LEFT);
				} else {
					unsigned const band = latency.Band == LatencyView::Quality::Good ? SHELL_GREEN : (latency.Band == LatencyView::Quality::Fair ? SHELL_AMBER : SHELL_RED);
					Net_Latency_Draw_Meter(*_Over, pingx, y + 9.0f, latency.Band, band);
					_Over->Text(pingx + 88.0f, y + 13.0f, latency.Value.c_str(), SHELL_FONT_MONO, 26.0f, ink, SHELL_ALIGN_LEFT);
					_Over->Text(pingx + 240.0f, y + 17.0f, latency.Peak.c_str(), SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT);
					if (!latency.Loss.empty()) {
						_Over->Text(boxw - 28.0f, y + 15.0f, latency.Loss.c_str(), SHELL_FONT_MONO, 22.0f, latency.LossLevel >= 2 ? SHELL_RED : SHELL_AMBER, SHELL_ALIGN_RIGHT);
					}
				}
			}
			if (hill) {
				// Hold time is public, like the hill ring on the ground.
				Format_Hill_Time(text, GameModes::Hill_Hold_Ms(house));
				_Over->Text(colx[6], y + 13.0f, text, SHELL_FONT_MONO, 26.0f, ink, SHELL_ALIGN_RIGHT);
			}
			int reached = 0;
			int hordekills = 0;
			if (horde && Horde::Player_Record(house, reached, hordekills)) {
				sprintf(text, "%d", reached);
				_Over->Text(colx[6], y + 13.0f, text, SHELL_FONT_MONO, 26.0f, ink, SHELL_ALIGN_RIGHT);
				sprintf(text, "%d", hordekills);
				_Over->Text(colx[7], y + 13.0f, text, SHELL_FONT_MONO, 26.0f, ink, SHELL_ALIGN_RIGHT);
			}
			y += rowh;
		}
		if (!notes.empty()) {
			_Over->Fill(0.0f, y, boxw, 2.0f, SHELL_RULE2);
			y += 16.0f;
			for (std::string const & note : notes) {
				_Over->Text(28.0f, y, note.c_str(), SHELL_FONT_MONO, 22.0f, SHELL_SOFT, SHELL_ALIGN_LEFT);
				y += noteh;
			}
		}
		_Over->Frame(0.0f, 0.0f, boxw, boxh, 2.0f, SHELL_RULE2);
		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, width, height, *_ScoreGadget.Image, 0, 0);
	}

	_ScoreGadget.X = Tactical_Screen_Rect().X + (Tactical_Screen_Rect().Width - width) / 2;
	_ScoreGadget.Y = Tactical_Screen_Rect().Y + std::max(0, (Tactical_Screen_Rect().Height - height) / 3);
	_ScoreGadget.Width = width;
	_ScoreGadget.Height = height;
	_ScoreGadget.IsArmed = true;
}


HudOverlayClass _WatchGadget;
unsigned long long _WatchKey = 0;
std::unordered_map<int, int> _WatchState;		// Per (house, weapon): 1 charging or held, 2 ready.
bool _WatchSeeded = false;
DSurface * _WatchImage = nullptr;

struct HudWatchStruct {
	int House;
	int ID;
	int State;		// 0 charging, 1 ready, 2 held, 3 offline.
	int Seconds;
};

unsigned Watch_Colour(HouseClass const * house)
{
	return(((unsigned)std::clamp(house->RemapColorRGB.Get_Red(), 0, 255) << 16) |
		((unsigned)std::clamp(house->RemapColorRGB.Get_Green(), 0, 255) << 8) |
		(unsigned)std::clamp(house->RemapColorRGB.Get_Blue(), 0, 255));
}

/// <summary>
/// Draws the superweapon watch for every house but the local player's (observers and defeated
/// players see all). Support powers and types with ShowInAlertList=no are left out. A weapon turning ready is announced only to an
/// observer or a defeated player; a player in the match hears nothing of an opponent's.
/// Reads simulation state only.
/// </summary>
void Update_Watch(void)
{
	_WatchGadget.Width = 0;
	_WatchGadget.Height = 0;
	if (!GameActive || !ScenarioActive || Debug_Map || PlayerPtr == NULL || CompositeSurface == NULL || !_IsLaidOut) {
		_WatchKey = 0;
		_WatchSeeded = false;
		_WatchState.clear();
		return;
	}

	bool seeall = PlayerPtr->IsObserver || PlayerPtr->IsDefeated;
	std::vector<HudWatchStruct> rows;
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * house = Houses[index];
		if (house == NULL || house->Class == NULL || house->IsObserver || house->IsDefeated || (house == PlayerPtr && !seeall)) continue;
		bool lowpower = (house->Drain != 0 && house->Power < house->Drain);
		for (int id = 0; id < house->SuperWeapon.Count(); id++) {
			SuperClass * super = house->SuperWeapon[id];
			if (super == NULL || !super->Is_Present() || (super->Class != NULL && !super->Class->Shows_In_Alert_List())) continue;
			HudWatchStruct row;
			row.House = index;
			row.ID = id;
			row.Seconds = std::max(0, (int)(super->Control.Value() / TICKS_PER_SECOND));
			char const * mood = super->State_String();
			if (super->Is_Charge_Draining()) {
				row.State = 4;
			} else if (super->Can_Place()) {
				row.State = 1;
			} else if (mood != NULL && strcmp(mood, Fetch_String(TXT_HOLD)) == 0) {
				row.State = lowpower ? 3 : 2;
			} else {
				row.State = 0;
			}
			rows.push_back(row);
		}
	}

	// The first pass after a load or a new scenario only records, so weapons already ready stay quiet.
	unsigned now = timeGetTime();
	for (HudWatchStruct const & row : rows) {
		int slot = row.House * 64 + row.ID;
		int was = _WatchState.count(slot) ? _WatchState[slot] : 0;
		int is = (row.State == 1) ? 2 : (row.State == 4 ? 3 : 1);
		_WatchState[slot] = is;
		HouseClass * house = Houses[row.House];
		bool const is_ally = !PlayerPtr->IsObserver && PlayerPtr->Is_Ally(house) && house->Is_Ally(PlayerPtr);
		if (_WatchSeeded && was == 1 && is == 2 && house != PlayerPtr && seeall && !is_ally) {
			char text[128];
			sprintf(text, "%s %s READY", (char const *)house->IniName, SuperWeaponTypes[row.ID]->Full_Name());
			Session.Messages.Add_Message(NULL, 0, text, house->Scheme, TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW), int(Rule->MessageDelay * TICKS_PER_MINUTE));
			Map.Flag_To_Redraw(GS_REDRAW_ALL);
			VoxType ready = VOX_NONE;
			switch (SuperWeaponTypes[row.ID]->Type) {
				case SUPER_ION_CANNON:		ready = VOX_ENEMY_ION_READY; break;
				case SUPER_MULTI_MISSILE:	ready = VOX_ENEMY_CLUSTER_READY; break;
				case SUPER_CHEM_MISSILE:	ready = VOX_ENEMY_CHEM_READY; break;
				case SUPER_EM_PULSE:		ready = VOX_ENEMY_EMP_READY; break;
				case SUPER_FIRESTORM:		ready = VOX_ENEMY_FIRESTORM_READY; break;
				default:					break;
			}
			Speak(Extended_Voice_Or(ready, VOX_INCOMING_TRANSMISSION), true);
		}
	}
	_WatchSeeded = true;

	if (rows.empty()) {
		_WatchKey = 0;
		return;
	}
	std::stable_sort(rows.begin(), rows.end(), [](HudWatchStruct const & a, HudWatchStruct const & b) {
		int const pa = (a.State == 1) ? 0 : (a.State == 4 ? 1 : 2);
		int const pb = (b.State == 1) ? 0 : (b.State == 4 ? 1 : 2);
		if (pa != pb) return(pa < pb);
		if (pa == 0) return(false);
		return(a.Seconds < b.Seconds);
	});

	int const maxrows = 8;
	int shown = std::min((int)rows.size(), maxrows);
	int more = (int)rows.size() - shown;
	float const boxw = 440.0f;
	float const rowh = 40.0f;
	float boxh = rowh * shown + (more > 0 ? 32.0f : 0.0f) + 6.0f;
	int width = (int)ceilf(boxw * _Scale);
	int height = (int)ceilf(boxh * _Scale);
	if (width + (int)(32.0f * _Scale) > Tactical_Screen_Rect().Width || height > Tactical_Screen_Rect().Height || !Ready_Overlay(_WatchGadget, width, height)) {
		return;
	}

	unsigned long long key = 1469598103934665603ULL;
	key = Hash_Add(key, (unsigned)shown);
	key = Hash_Add(key, (unsigned)more);
	key = Hash_Add(key, (unsigned)width);
	key = Hash_Add(key, Accent());
	for (int at = 0; at < shown; at++) {
		key = Hash_Add(key, (unsigned)rows[at].House);
		key = Hash_Add(key, (unsigned)rows[at].ID);
		key = Hash_Add(key, (unsigned)rows[at].State);
		key = Hash_Add(key, (unsigned)rows[at].Seconds);
	}
	bool flash = false;
	if (!rows.empty() && rows[0].State == 1) {
		flash = ((now / 400) & 1) == 0;
		key = Hash_Add(key, flash ? 1u : 0u);
	}
	if (_WatchGadget.Image != _WatchImage) {
		_WatchImage = _WatchGadget.Image;
		_WatchKey = 0;
	}
	{
		if (key != _WatchKey) {
			_WatchKey = key;
			unsigned accent = Accent();
			_Over->Set_Transform(_Scale, 0.0f, 0.0f);
			_Over->Set_Clip(0.0f, 0.0f, boxw, boxh);
			_Over->Fill(0.0f, 0.0f, boxw, boxh, SHELL_PANEL);
			float y = 0.0f;
			for (int at = 0; at < shown; at++) {
				HudWatchStruct const & row = rows[at];
				HouseClass * house = Houses[row.House];
				bool ally = (house != PlayerPtr && PlayerPtr->Is_Ally(house));
				bool ready = (row.State == 1);
				_Over->Fill(0.0f, y, boxw, 2.0f, SHELL_RULE);
				if (ready) {
					_Over->Fill(0.0f, y + 2.0f, boxw, rowh - 2.0f, flash ? SHELL_PANEL2 : SHELL_PANEL);
				}
				if (ally) {
					_Over->Fill(0.0f, y + 2.0f, 4.0f, rowh - 2.0f, accent);
				}
				_Over->Fill(14.0f, y + 11.0f, 20.0f, 20.0f, Watch_Colour(house));
				char const * label = SuperWeaponTypes[row.ID]->Full_Name();
				float size = Fit_Size(*_Over, label, SHELL_FONT_BODY_BOLD, 20.0f, 13.0f, 260.0f);
				_Over->Text(44.0f, y + 9.0f, label, SHELL_FONT_BODY_BOLD, size, SHELL_WHITE);
				char value[32];
				unsigned ink = SHELL_WHITE;
				if (ready) {
					strcpy(value, "READY");
					ink = SHELL_GREEN;
				} else if (row.State == 4) {
					char clock[16];
					Format_Clock(clock, row.Seconds, "");
					snprintf(value, sizeof(value), "ACTIVE %s", clock);
					ink = SHELL_AMBER;
				} else if (row.State == 3) {
					strcpy(value, "OFFLINE");
					ink = SHELL_RED;
				} else if (row.State == 2) {
					strcpy(value, "ON HOLD");
					ink = SHELL_AMBER;
				} else if (house->SuperWeapon[row.ID]->Class->UseChargeDrain) {
					strcpy(value, "CHARGING");
					ink = SHELL_MUTED;
				} else {
					Format_Clock(value, row.Seconds, "");
				}
				float const vsize = Fit_Size(*_Over, value, SHELL_FONT_MONO, 22.0f, 16.0f, 136.0f);
				_Over->Text(boxw - 14.0f, y + 8.0f + (22.0f - vsize) * 0.5f, value, SHELL_FONT_MONO, vsize, ink, SHELL_ALIGN_RIGHT);
				y += rowh;
			}
			if (more > 0) {
				char text[32];
				sprintf(text, "+%d MORE", more);
				_Over->Text(14.0f, y + 6.0f, text, SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);
			}
			_Over->Frame(0.0f, 0.0f, boxw, boxh, 2.0f, SHELL_RULE2);
			_Over->Clear_Clip();
			_Over->Sync();
			Copy_Canvas(*_Over, 0, 0, width, height, *_WatchGadget.Image, 0, 0);
		}
	}

	_WatchGadget.X = Tactical_Screen_Rect().X + Tactical_Screen_Rect().Width - width - (int)(16.0f * _Scale);
	_WatchGadget.Y = Tactical_Screen_Rect().Y + (int)(28.0f * _Scale);
	_WatchGadget.Width = width;
	_WatchGadget.Height = height;
	_WatchGadget.IsArmed = true;
}


// King of the Hill tracker state; it is local to this client and never reaches the simulation.
HudOverlayClass _HillGadget;
unsigned long long _HillKey = 0;
DSurface * _HillImage = nullptr;
bool _HillSeeded = false;
int _HillLastHolder = -1;
bool _HillLastContested = false;
bool _HillLastDecided = false;
int _HillLastRemain = -1;
std::string _HillBanner;
unsigned _HillBannerUntil = 0;
unsigned _HillFlashUntil = 0;

struct HudHillStruct {
	int House;
	int Ms;
};

std::string Upper_Name(HouseClass const * house)
{
	std::string name((char const *)house->IniName);
	for (char & letter : name) letter = (char)toupper((unsigned char)letter);
	return(name);
}

void Hill_Callout(char const * text, unsigned now)
{
	_HillBanner = text;
	_HillBannerUntil = now + 2500;
	_HillFlashUntil = now + 900;
}

// Orbital Drop readout state; local to this client like the hill tracker's.
unsigned long long _DropKey = 0;
DSurface * _DropImage = nullptr;
int _DropLastShort = -1;		// Was the readout showing "needs credits" last pass? -1 before the first.
int _DropLastStranded = -1;		// Was the player without a bay or a zone last pass? -1 before the first.

struct HudStripPart {
	std::string Text;
	unsigned Ink;
	bool Keep = false;		// Stays in the strip while a banner shows.
};

/// <summary>
/// The top of a mode tracker strip: the top edge of the battlefield, or below the mission timer
/// or whatever gadget is given when one is showing.
/// </summary>
int Strip_Top(HudOverlayClass const * above)
{
	int top = Tactical_Screen_Rect().Y + (int)(8.0f * _Scale);
	if (_TimerGadget.Width > 0) {
		top = std::max(top, _TimerGadget.Y + _TimerGadget.Height + (int)(8.0f * _Scale));
	}
	if (above != nullptr && above->Width > 0) {
		top = std::max(top, above->Y + above->Height + (int)(6.0f * _Scale));
	}
	return(top);
}

/// <summary>
/// Paints a mode tracker as one compact row centred at the given top of the battlefield: the
/// mode's label on the accent, then the readouts that matter at a glance. While a banner shows
/// it takes the place of every readout after the first. A progress fraction from 0 to 1 draws a
/// thin bar along the foot. Returns false when the strip cannot be drawn.
/// </summary>
bool Paint_Strip(HudOverlayClass & gadget, unsigned long long & lastkey, DSurface *& lastimage, char const * label,
	std::vector<HudStripPart> const & parts, float progress, unsigned progressink, std::string const & banner, bool flash, int top)
{
	if (!Ready_Overlay(gadget, 1, 1)) {
		return(false);
	}
	float const h = 40.0f;
	float const pad = 14.0f;
	float const gap = 26.0f;
	float const labelsize = 18.0f;
	float const maxw = std::max(200.0f, Tactical_Screen_Rect().Width / _Scale - 32.0f);
	_Over->Set_Transform(_Scale, 0.0f, 0.0f);

	std::vector<HudStripPart> shown;
	for (size_t at = 0; at < parts.size(); at++) {
		if (!parts[at].Text.empty() && (banner.empty() || shown.empty() || parts[at].Keep)) {
			shown.push_back(parts[at]);
		}
	}
	float const labelw = _Over->Measure(label, SHELL_FONT_DISPLAY, labelsize, 0.1f) + pad * 2.0f;
	float size = 20.0f;
	float boxw = 0.0f;
	for (;;) {
		boxw = labelw + pad;
		for (HudStripPart const & part : shown) {
			boxw += _Over->Measure(part.Text.c_str(), SHELL_FONT_MONO, size, 0.08f) + gap;
		}
		if (!banner.empty()) {
			boxw += _Over->Measure(banner.c_str(), SHELL_FONT_DISPLAY, size, 0.08f) + pad * 2.0f;
		} else {
			boxw += pad - gap;
		}
		if (boxw <= maxw || size <= 14.0f) break;
		size -= 1.0f;
	}
	boxw = std::min(std::max(boxw, labelw + 120.0f), maxw);
	int const width = (int)ceilf(boxw * _Scale);
	int const height = (int)ceilf(h * _Scale);
	if (width > Tactical_Screen_Rect().Width || !Ready_Overlay(gadget, width, height)) {
		return(false);
	}

	unsigned long long key = 1469598103934665603ULL;
	key = Hash_Add(key, (unsigned)width);
	key = Hash_Add(key, Accent());
	key = Hash_Text(key, label);
	for (HudStripPart const & part : shown) {
		key = Hash_Add(Hash_Text(key, part.Text.c_str()), part.Ink);
	}
	key = Hash_Text(key, banner.c_str());
	key = Hash_Add(key, progress >= 0.0f ? (unsigned)(progress * 1000.0f) + 1u : 0u);
	key = Hash_Add(key, progressink);
	key = Hash_Add(key, flash ? 1u : 0u);
	if (gadget.Image != lastimage) {
		lastimage = gadget.Image;
		lastkey = 0;
	}
	if (key != lastkey) {
		lastkey = key;
		unsigned const accent = Accent();
		_Over->Set_Clip(0.0f, 0.0f, boxw, h);
		_Over->Fill(0.0f, 0.0f, boxw, h, SHELL_PANEL);
		_Over->Fill(0.0f, 0.0f, labelw, h, accent);
		_Over->Text(pad, (h - labelsize * 1.35f) / 2.0f, label, SHELL_FONT_DISPLAY, labelsize, SHELL_BLACK, SHELL_ALIGN_LEFT, 0.1f);
		float x = labelw + pad;
		float const texty = (h - size * 1.35f) / 2.0f;
		for (size_t at = 0; at < shown.size(); at++) {
			if (at > 0) {
				_Over->Fill(x - gap / 2.0f - 1.0f, 10.0f, 2.0f, h - 20.0f, SHELL_RULE2);
			}
			x += _Over->Text(x, texty, shown[at].Text.c_str(), SHELL_FONT_MONO, size, shown[at].Ink, SHELL_ALIGN_LEFT, 0.08f) + gap;
		}
		if (!banner.empty()) {
			float const bx = x - gap + pad;
			_Over->Fill(bx, 0.0f, boxw - bx, h, accent);
			float const room = boxw - bx - pad * 2.0f;
			if (_Over->Measure(banner.c_str(), SHELL_FONT_DISPLAY, size, 0.08f) <= room) {
				_Over->Text(bx + pad, texty, banner.c_str(), SHELL_FONT_DISPLAY, size, SHELL_BLACK, SHELL_ALIGN_LEFT, 0.08f);
			} else {
				_Over->Text(bx + pad, texty, Ellipsis(*_Over, banner.c_str(), SHELL_FONT_DISPLAY, size, room).c_str(), SHELL_FONT_DISPLAY, size, SHELL_BLACK, SHELL_ALIGN_LEFT, 0.08f);
			}
		}
		if (progress >= 0.0f) {
			_Over->Fill(labelw, h - 5.0f, boxw - labelw, 5.0f, SHELL_BLACK);
			_Over->Fill(labelw, h - 5.0f, (boxw - labelw) * std::clamp(progress, 0.0f, 1.0f), 5.0f, progressink);
		}
		_Over->Frame(0.0f, 0.0f, boxw, h, 2.0f, flash ? SHELL_WHITE : SHELL_RULE2);
		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, width, height, *gadget.Image, 0, 0);
	}

	gadget.X = Tactical_Screen_Rect().X + (Tactical_Screen_Rect().Width - width) / 2;
	gadget.Y = top;
	gadget.Width = width;
	gadget.Height = height;
	gadget.IsArmed = true;
	return(true);
}

/// <summary>
/// Orbital Drop has no hill, so its strip takes the hill tracker's place and gadget at the top
/// edge of the battlefield: the local player's next wave, its countdown or what holds it back,
/// its cost and the drop zones held. Zone holders, bays and the landing zone key are on the
/// score card. Returns false outside a dropship match.
/// </summary>
bool Update_Drop(void)
{
	if (!GameActive || !ScenarioActive || Debug_Map || PlayerPtr == NULL || CompositeSurface == NULL || !_IsLaidOut || !GameModes::Is_Drop_Active()) {
		_DropKey = 0;
		_DropLastShort = -1;
		_DropLastStranded = -1;
		return(false);
	}
	_HillKey = 0;

	DropStatusType status{};
	bool const playing = !PlayerPtr->IsObserver && GameModes::Drop_Status(PlayerPtr, status);

	// The same test as the "NEEDS CREDITS" readout below; the first pass only records.
	int const short_of_credits = (playing && !status.Prematch && status.Waiting && !status.NoBay && !status.Hold && (status.Loaded || status.Auto)) ? 1 : 0;
	if (_DropLastShort == 0 && short_of_credits == 1) {
		Speak(VOX_DROP_WAVE_DELAYED);
	}
	_DropLastShort = short_of_credits;
	int const stranded = (playing && !status.Prematch && status.NoBay && status.ZonesHeld == 0) ? 1 : 0;
	if (_DropLastStranded == 0 && stranded == 1) {
		Speak(VOX_DROP_NO_BAY_NO_ZONE);
	}
	_DropLastStranded = stranded;
	int const zones = GameModes::Drop_Zone_Count();

	unsigned now = timeGetTime();
	bool const due_soon = playing && !status.Waiting && status.SecondsLeft <= 10;
	bool const blink = due_soon && ((now / 400) & 1) == 0;
	char text[96];
	std::vector<HudStripPart> parts;
	if (playing) {
		sprintf(text, "WAVE %d", status.NextWave);
		parts.push_back({text, SHELL_WHITE});
		unsigned ink = SHELL_WHITE;
		if (status.Prematch) {
			strcpy(text, status.Ready ? "WAITING FOR PLAYERS" : "PRE-LAUNCH - BUY WAVE 1");
			ink = SHELL_AMBER;
		} else if (status.Waiting && status.NoBay) {
			strcpy(text, "NO BAY - HOLD A ZONE");
			ink = SHELL_RED;
		} else if (status.Hold) {
			strcpy(text, "HOLDING AT BAY");
			ink = SHELL_AMBER;
		} else if (status.Waiting && !status.Loaded && !status.Auto) {
			strcpy(text, "BAY EMPTY");
			ink = SHELL_AMBER;
		} else if (status.Waiting) {
			strcpy(text, "NEEDS CREDITS");
			ink = SHELL_AMBER;
		} else if (status.SecondsLeft <= 0) {
			strcpy(text, "LAUNCHING");
			ink = SHELL_GREEN;
		} else {
			sprintf(text, "NEXT DROP %d:%02d", status.SecondsLeft / 60, status.SecondsLeft % 60);
			ink = blink ? SHELL_AMBER : SHELL_WHITE;
		}
		parts.push_back({text, ink});
		if (status.Loaded) {
			sprintf(text, status.Cost > 0 ? "PAID +%d CR" : "PAID", status.Cost);
		} else {
			sprintf(text, "%d CR", status.Cost);
		}
		parts.push_back({text, SHELL_MUTED});
		sprintf(text, "ZONES %d/%d", status.ZonesHeld, zones);
		parts.push_back({text, status.Bays > 0 ? SHELL_WHITE : SHELL_RED});
	} else {
		int contested = 0;
		for (int zone = 0; zone < zones; zone++) {
			if (GameModes::Drop_Zone_Contested(zone)) contested++;
		}
		sprintf(text, "%d DROP ZONES", zones);
		parts.push_back({text, SHELL_WHITE});
		if (contested > 0) {
			sprintf(text, "%d CONTESTED", contested);
			parts.push_back({text, SHELL_AMBER});
		}
	}
	Paint_Strip(_HillGadget, _DropKey, _DropImage, "ORBITAL DROP", parts, -1.0f, 0, std::string(), false, Strip_Top(nullptr));
	return(true);
}

// Disc Arena tracker state; local to this client like the hill tracker's.
unsigned long long _ArenaKey = 0;
DSurface * _ArenaImage = nullptr;
int _ArenaLastSeconds = -1;

/// <summary>
/// Adds a team table's at-a-glance readouts to a strip: the winner once decided, else the local
/// player's team score and the leader's, each in its team colour. Observers get the leader only.
/// </summary>
void Strip_Scores(std::vector<HudStripPart> & parts, ArenaRowType const * rows, int shown, bool decided, int winner)
{
	char text[96];
	if (decided) {
		HouseClass const * house = (winner >= 0 && winner < Houses.Count()) ? Houses[winner] : NULL;
		if (house != NULL) {
			parts.push_back({Upper_Name(house) + " WINS", SHELL_GREEN});
		}
		return;
	}
	int mine = -1;
	for (int at = 0; at < shown && !PlayerPtr->IsObserver; at++) {
		HouseClass const * house = (rows[at].House >= 0 && rows[at].House < Houses.Count()) ? Houses[rows[at].House] : NULL;
		if (house != NULL && (house == PlayerPtr || (PlayerPtr->Is_Ally(house) && house->Is_Ally(PlayerPtr)))) {
			mine = at;
			break;
		}
	}
	if (mine >= 0) {
		sprintf(text, "YOU %d", rows[mine].Score);
		parts.push_back({text, Watch_Colour(Houses[rows[mine].House])});
	}
	if (shown > 0 && mine != 0) {
		HouseClass const * house = (rows[0].House >= 0 && rows[0].House < Houses.Count()) ? Houses[rows[0].House] : NULL;
		if (house != NULL) {
			sprintf(text, "LEAD %d", rows[0].Score);
			parts.push_back({text, Watch_Colour(house)});
		}
	} else if (mine == 0 && shown > 1) {
		sprintf(text, "NEXT %d", rows[1].Score);
		parts.push_back({text, SHELL_MUTED});
	}
}

/// <summary>
/// Disc Arena has no hill, so its strip takes the hill tracker's place and gadget: the time
/// left, sudden death or the winner, the local player's next drop and squad, and the player's
/// and the leader's scores. Every team's score is on the score card. Returns false outside a
/// Disc Arena match.
/// </summary>
bool Update_Arena(void)
{
	ArenaStatusType status{};
	if (!GameActive || !ScenarioActive || Debug_Map || PlayerPtr == NULL || CompositeSurface == NULL || !_IsLaidOut
		|| !GameModes::Arena_Status(PlayerPtr, status)) {
		_ArenaKey = 0;
		_ArenaLastSeconds = -1;
		return(false);
	}
	_HillKey = 0;

	ArenaRowType rows[HUD_SCORE_TEAMS];
	int const shown = GameModes::Arena_Table(rows, HUD_SCORE_TEAMS);
	bool const playing = status.NextDropSeconds >= 0;

	// Spoken marks for the time left; the first pass after a load only records.
	if (_ArenaLastSeconds > 0 && !status.Decided) {
		if (_ArenaLastSeconds > 60 && status.SecondsLeft <= 60) Speak(VOX_TIME_1, true);
		if (_ArenaLastSeconds > 10 && status.SecondsLeft <= 10) Speak(VOX_TIME_10_SEC, true);
	}
	_ArenaLastSeconds = status.SecondsLeft;

	unsigned now = timeGetTime();
	bool const blink = !status.Decided && (status.SuddenDeath || status.SecondsLeft <= 60) && ((now / 400) & 1) == 0;
	char text[96];
	std::vector<HudStripPart> parts;
	if (status.Decided) {
		strcpy(text, "FINAL");
	} else if (status.SuddenDeath) {
		strcpy(text, "SUDDEN DEATH");
	} else {
		sprintf(text, "%d:%02d", status.SecondsLeft / 60, status.SecondsLeft % 60);
	}
	parts.push_back({text, blink ? SHELL_RED : SHELL_WHITE});
	if (playing && !status.Decided) {
		if (status.NextDropSeconds <= 0) {
			strcpy(text, "DROP INBOUND");
		} else {
			sprintf(text, "DROP %d:%02d", status.NextDropSeconds / 60, status.NextDropSeconds % 60);
		}
		parts.push_back({text, status.NextDropSeconds <= 5 ? SHELL_GREEN : SHELL_WHITE});
		sprintf(text, "SQUAD %d/%d", status.Alive, status.Cap);
		parts.push_back({text, status.Alive > 0 ? SHELL_MUTED : SHELL_AMBER});
	}
	Strip_Scores(parts, rows, shown, status.Decided, status.Winner);
	Paint_Strip(_HillGadget, _ArenaKey, _ArenaImage, Arena_Label().c_str(), parts, -1.0f, 0, std::string(), false, Strip_Top(nullptr));
	return(true);
}

// Horde Defence tracker state; local to this client like the hill tracker's.
unsigned long long _HordeKey = 0;
DSurface * _HordeImage = nullptr;
HudClickClass _HordeVoteGadget;				// Under the tracker between levels: the vote to raise the difficulty.
unsigned long long _HordeVoteKey = 0;
DSurface * _HordeVoteImage = nullptr;

bool Horde_Vote_Click(unsigned flags)
{
	if ((flags & GadgetClass::LEFTPRESS) != 0 && !Horde::Request_Vote()) {
		Sound_Effect(Rule->ScoldSound);
	}
	return((flags & (GadgetClass::LEFTPRESS|GadgetClass::LEFTRELEASE|GadgetClass::RIGHTPRESS|GadgetClass::RIGHTRELEASE)) != 0);
}
int const HORDE_BANNER_MS = 3000;
std::vector<std::string> _HordeBanners;		// Waiting their turn under the tracker.
std::string _HordeBanner;					// Showing now.
unsigned _HordeBannerUntil = 0;
bool _HordeSeeded = false;
int _HordeLastPhase = 0;
int _HordeLastLevel = 0;
int _HordeLastTech = 0;
int _HordeLastPlayers = 0;
int _HordeLastHouse[HORDE_STATUS_PLAYERS] = {};
bool _HordeLastYard[HORDE_STATUS_PLAYERS] = {};
int const HORDE_ARROWS = 6;
HudOverlayClass _HordeArrows[HORDE_ARROWS];
unsigned long long _HordeArrowKey[HORDE_ARROWS] = {};
DSurface * _HordeArrowImage[HORDE_ARROWS] = {};

/// <summary>
/// Queues a banner for each change since the last pass: a level starting or cleared, a tech step,
/// a player's last Construction Yard lost. The first pass after a load or a new match only records.
/// </summary>
void Horde_Banners_AI(HordeStatusType const & status, unsigned now)
{
	char text[96];
	auto queue = [&](void) {
		if (_HordeBanners.size() < 8) _HordeBanners.push_back(text);
	};
	if (_HordeSeeded) {
		if (_HordeLastPhase == HORDE_PHASE_LEVEL && (status.Phase == HORDE_PHASE_REST || status.Phase == HORDE_PHASE_WON)) {
			if (status.Phase == HORDE_PHASE_REST && status.Pay > 0) {
				snprintf(text, sizeof(text), "LEVEL %d CLEARED  +%d CR", status.Level, status.Pay);
			} else {
				snprintf(text, sizeof(text), "LEVEL %d CLEARED", status.Level);
			}
			queue();
		}
		if (_HordeLastTech > 0 && status.TechLevel > _HordeLastTech) {
			snprintf(text, sizeof(text), "TECH LEVEL %d", status.TechLevel);
			queue();
		}
		if (status.Phase == HORDE_PHASE_LEVEL && (_HordeLastPhase != HORDE_PHASE_LEVEL || status.Level != _HordeLastLevel)) {
			snprintf(text, sizeof(text), "LEVEL %d  -  %d SOLDIERS", status.Level, status.LevelTotal);
			queue();
		}
		for (int at = 0; at < status.PlayerCount; at++) {
			for (int was = 0; was < _HordeLastPlayers; was++) {
				if (_HordeLastHouse[was] == status.PlayerHouse[at] && _HordeLastYard[was] && !status.PlayerYard[at]) {
					snprintf(text, sizeof(text), "YARD LOST  -  %s", Upper_Name(Houses[status.PlayerHouse[at]]).c_str());
					queue();
				}
			}
		}
	}
	_HordeSeeded = true;
	_HordeLastPhase = status.Phase;
	_HordeLastLevel = status.Level;
	_HordeLastTech = status.TechLevel;
	_HordeLastPlayers = status.PlayerCount;
	for (int at = 0; at < status.PlayerCount; at++) {
		_HordeLastHouse[at] = status.PlayerHouse[at];
		_HordeLastYard[at] = status.PlayerYard[at];
	}

	if (!_HordeBanner.empty() && (int)(now - _HordeBannerUntil) >= 0) {
		_HordeBanner.clear();
	}
	if (_HordeBanner.empty() && !_HordeBanners.empty()) {
		_HordeBanner = _HordeBanners.front();
		_HordeBanners.erase(_HordeBanners.begin());
		_HordeBannerUntil = now + HORDE_BANNER_MS;
	}
}

void Horde_Banners_Reset(void)
{
	_HordeSeeded = false;
	_HordeBanners.clear();
	_HordeBanner.clear();
}

/// <summary>
/// Horde Defence has no hill, so its strip takes the hill tracker's place and gadget: the level
/// reached out of the last, the enemies left with the level's progress along the foot or the
/// time to the next level, and in a rest who is ready and the Send Now key. The queued banners
/// show in it in turn. What a level brings, the tech level and the players' yards are on the
/// score card. Returns false outside a Horde Defence match.
/// </summary>
bool Update_Horde(void)
{
	HordeStatusType status{};
	if (!GameActive || !ScenarioActive || Debug_Map || PlayerPtr == NULL || CompositeSurface == NULL || !_IsLaidOut
		|| !Horde::Status(status)) {
		_HordeKey = 0;
		_HordeVoteGadget.Width = 0;
		_HordeVoteGadget.Height = 0;
		Horde_Banners_Reset();
		return(false);
	}
	_HillKey = 0;
	unsigned const now = timeGetTime();
	Horde_Banners_AI(status, now);

	char text[96];
	std::vector<HudStripPart> parts;
	if (status.Cap > 0) {
		sprintf(text, "LEVEL %d/%d", status.Level, status.Cap);
	} else {
		sprintf(text, "LEVEL %d  ENDLESS", status.Level);
	}
	parts.push_back({text, SHELL_WHITE});
	unsigned ink = SHELL_WHITE;
	if (status.Phase == HORDE_PHASE_WON) {
		strcpy(text, (status.Versus && (status.Cap <= 0 || status.Level < status.Cap)) ? "LAST TEAM STANDING" : "EVERY LEVEL CLEARED");
		ink = SHELL_GREEN;
	} else if (status.Phase == HORDE_PHASE_LOST) {
		strcpy(text, "EVERY YARD LOST");
		ink = SHELL_RED;
	} else if (status.SecondsToNext >= 0) {
		sprintf(text, "NEXT LEVEL %d:%02d", status.SecondsToNext / 60, status.SecondsToNext % 60);
		ink = status.SecondsToNext <= 10 ? SHELL_AMBER : SHELL_WHITE;
	} else {
		sprintf(text, "ENEMIES LEFT %d", status.EnemiesLeft);
	}
	parts.push_back({text, ink});
	if (status.SecondsToNext < 0 && status.Inbound > 0) {
		sprintf(text, "%d INBOUND", status.Inbound);
		parts.push_back({text, SHELL_MUTED});
	}
	if (status.Phase == HORDE_PHASE_REST && status.ReadyOf > 0) {
		sprintf(text, "READY %d/%d", status.Ready, status.ReadyOf);
		parts.push_back({text, status.Ready > 0 ? SHELL_GREEN : SHELL_MUTED});
	}
	if (status.Phase == HORDE_PHASE_REST && status.CanSend) {
		std::string const sendkey = Command_Key(Find_Command("HordeSendNow"));
		if (status.LocalReady) {
			parts.push_back({"SENT", SHELL_MUTED});
		} else if (!sendkey.empty()) {
			parts.push_back({"SEND NOW [" + sendkey + "]", SHELL_AMBER, true});
		} else {
			parts.push_back({"SEND NOW - BIND A KEY", SHELL_AMBER, true});
		}
	}
	float progress = -1.0f;
	if (status.Phase == HORDE_PHASE_LEVEL && status.LevelTotal > 0) {
		progress = std::clamp((float)status.LevelDone / (float)status.LevelTotal, 0.0f, 1.0f);
	}
	Paint_Strip(_HillGadget, _HordeKey, _HordeImage, "HORDE", parts, progress, Accent(), _HordeBanner, false, Strip_Top(nullptr));

	// The vote to raise the difficulty, a button of its own under the tracker between levels.
	bool const voting = (status.Phase == HORDE_PHASE_REST || status.Phase == HORDE_PHASE_BUILDUP) && status.VoteOf > 0
		&& (status.CanVote || status.VoteYes > 0);
	if (voting) {
		std::vector<HudStripPart> vote;
		int const next = std::min(status.Difficulty + 1, 3);
		sprintf(text, "RAISE TO %s", Horde_Difficulty_Upper(next));
		vote.push_back({text, SHELL_WHITE});
		if (status.VoteOf > 1) {
			sprintf(text, "%d/%d", status.VoteYes, status.VoteOf);
			vote.push_back({text, status.VoteYes > 0 ? SHELL_GREEN : SHELL_MUTED});
		}
		std::string const votekey = Command_Key(Find_Command("HordeVoteHarder"));
		if (status.LocalVoted) {
			vote.push_back({"VOTED", SHELL_MUTED});
		} else if (status.CanVote) {
			vote.push_back({votekey.empty() ? std::string("CLICK") : "CLICK OR [" + votekey + "]", SHELL_AMBER});
		}
		Paint_Strip(_HordeVoteGadget, _HordeVoteKey, _HordeVoteImage, "DIFFICULTY", vote, -1.0f, 0, std::string(), false,
			Strip_Top(&_HillGadget));
	} else {
		_HordeVoteGadget.Width = 0;
		_HordeVoteGadget.Height = 0;
	}
	return(true);
}

// Musical Chairs tracker state; local to this client like the hill tracker's.
unsigned long long _ChairsKey = 0;
DSurface * _ChairsImage = nullptr;
int _ChairsLastSwaps = -1;
std::string _ChairsBanner;
unsigned _ChairsBannerUntil = 0;

/// <summary>
/// Musical Chairs has no hill, so its strip takes the hill tracker's place and gadget: the players
/// left and, for three seconds after a swap, whose holdings the local player took. Nothing shows
/// when the next swap comes. Returns false outside a Musical Chairs match.
/// </summary>
bool Update_Chairs(void)
{
	MusicalChairsStatusType status{};
	if (!GameActive || !ScenarioActive || Debug_Map || PlayerPtr == NULL || CompositeSurface == NULL || !_IsLaidOut
		|| !MusicalChairs::Status(PlayerPtr, status)) {
		_ChairsKey = 0;
		_ChairsLastSwaps = -1;
		_ChairsBanner.clear();
		return(false);
	}
	_HillKey = 0;
	unsigned const now = timeGetTime();
	if (_ChairsLastSwaps >= 0 && status.Swaps > _ChairsLastSwaps && !PlayerPtr->IsObserver && !PlayerPtr->IsDefeated) {
		HouseClass const * from = (status.Received >= 0 && status.Received < Houses.Count()) ? Houses[status.Received] : NULL;
		_ChairsBanner = from != NULL ? "SWAPPED  -  " + Upper_Name(from) + "'S HOLDINGS" : std::string("SWAPPED");
		_ChairsBannerUntil = now + 3000;
		Sound_Effect(Rule->CloakSound);
	}
	_ChairsLastSwaps = status.Swaps;
	if (!_ChairsBanner.empty() && (int)(now - _ChairsBannerUntil) >= 0) {
		_ChairsBanner.clear();
	}

	char text[48];
	std::vector<HudStripPart> parts;
	sprintf(text, "%d LEFT", status.Left);
	parts.push_back({text, SHELL_WHITE});
	if (PlayerPtr->IsDefeated && !PlayerPtr->IsObserver) {
		parts.push_back({"OUT", SHELL_RED});
	}
	Paint_Strip(_HillGadget, _ChairsKey, _ChairsImage, "MUSICAL CHAIRS", parts, -1.0f, 0, _ChairsBanner, false, Strip_Top(nullptr));
	return(true);
}

// Tacitus Fragments tracker state; local to this client like the hill tracker's.
unsigned long long _TacitusKey = 0;
DSurface * _TacitusImage = nullptr;

/// <summary>
/// Tacitus Fragments has no hill, so its strip takes the hill tracker's place and gadget: the
/// local player's team's tech level, its stored and carried fragments and the most any other
/// team stores; a decoding countdown shows as the banner. Returns false outside a match of it.
/// </summary>
bool Update_Tacitus(void)
{
	TacitusStatusType status{};
	if (!GameActive || !ScenarioActive || Debug_Map || PlayerPtr == NULL || CompositeSurface == NULL || !_IsLaidOut
		|| !Tacitus::Status(Observer_View_House() != NULL ? Observer_View_House() : PlayerPtr, status)) {
		_TacitusKey = 0;
		return(false);
	}
	_HillKey = 0;
	char text[48];
	std::vector<HudStripPart> parts;
	if (PlayerPtr->IsObserver && Observer_View_House() == NULL) {
		// A spectator watching nobody has no team: only the leading count.
		sprintf(text, "LEAD %d/%d", status.LeaderStored, status.Total);
		parts.push_back({text, SHELL_WHITE});
	} else {
		sprintf(text, "T%d", status.Level);
		parts.push_back({text, SHELL_WHITE, true});
		sprintf(text, "%d/%d STORED", status.Stored, status.Total);
		parts.push_back({text, SHELL_WHITE});
		if (status.Carried > 0) {
			sprintf(text, "%d CARRIED", status.Carried);
			parts.push_back({text, SHELL_WHITE});
		}
		sprintf(text, "RIVAL %d", status.LeaderStored);
		parts.push_back({text, status.LeaderStored > status.Stored ? SHELL_RED : SHELL_WHITE});
	}
	std::string banner;
	bool flash = false;
	if (status.DecodeSeconds >= 0 && !status.Decided) {
		sprintf(text, "%s %d:%02d", status.DecodeOwn ? "DECODING" : "ENEMY DECODING", status.DecodeSeconds / 60, status.DecodeSeconds % 60);
		banner = text;
		flash = !status.DecodeOwn && status.DecodeSeconds <= 10;
	}
	Paint_Strip(_HillGadget, _TacitusKey, _TacitusImage, "TACITUS", parts, -1.0f, 0, banner, flash, Strip_Top(nullptr));
	return(true);
}

// Sole Survivor zone readout state; local to this client like the hill tracker's.
unsigned long long _ZoneKey = 0;
DSurface * _ZoneImage = nullptr;

// Opening truce (Siege) readout state; local to this client like the hill tracker's.
unsigned long long _TruceKey = 0;
DSurface * _TruceImage = nullptr;

/// <summary>
/// Sole Survivor with the shrinking zone has no hill, so its strip takes the hill tracker's place and
/// gadget: the phase, the time until the next shrink or until it stops and, when a unit of the local
/// player's team is outside, the least time left before it is destroyed. An observer or a player with
/// nothing left sees the least time over every team. Returns false outside a match with the zone.
/// </summary>
bool Update_Zone(void)
{
	ZoneMode::StatusType status;
	if (!GameActive || !ScenarioActive || Debug_Map || PlayerPtr == NULL || CompositeSurface == NULL || !_IsLaidOut
		|| !ZoneMode::Status(status)) {
		_ZoneKey = 0;
		return(false);
	}
	_HillKey = 0;
	char text[48];
	std::vector<HudStripPart> parts;
	sprintf(text, "ZONE %d/%d", status.Phase, status.Phases);
	parts.push_back({text, SHELL_WHITE, true});
	if (status.Stage == ShrinkZone::STAGE_DONE) {
		parts.push_back({"CLOSED", SHELL_RED});
	} else if (status.Decided) {
		parts.push_back({"HELD", SHELL_WHITE});
	} else if (status.Stage == ShrinkZone::STAGE_WAIT) {
		sprintf(text, "%s IN %d:%02d", status.Collapse ? "COLLAPSE" : "SHRINK", status.SecondsLeft / 60, status.SecondsLeft % 60);
		parts.push_back({text, status.SecondsLeft <= 10 ? SHELL_RED : SHELL_WHITE});
	} else {
		sprintf(text, "%s %d:%02d", status.Collapse ? "COLLAPSING" : "SHRINKING", status.SecondsLeft / 60, status.SecondsLeft % 60);
		parts.push_back({text, SHELL_RED});
	}
	bool const watching = PlayerPtr->IsObserver || PlayerPtr->IsDefeated;
	int const shortest = watching ? status.AnyShortest : status.OwnShortest;
	std::string banner;
	bool flash = false;
	if (shortest > 0 && !status.Decided) {
		sprintf(text, watching ? "EXPOSED  -  %d:%02d" : "OUTSIDE  -  %d:%02d", shortest / 60, shortest % 60);
		banner = text;
		flash = shortest <= 10;
	}
	Paint_Strip(_HillGadget, _ZoneKey, _ZoneImage, "SAFE ZONE", parts, -1.0f, 0, banner, flash, Strip_Top(nullptr));
	return(true);
}

/// <summary>
/// Opening truce strip (e.g. Siege): takes the hill tracker's place while the ceasefire runs
/// and briefly displays "WEAPONS FREE" when it expires. Returns false once hidden or outside a truce mode.
/// </summary>
bool Update_Truce(void)
{
	TruceStatusType status{};
	if (!GameActive || !ScenarioActive || Debug_Map || PlayerPtr == NULL || CompositeSurface == NULL || !_IsLaidOut
		|| !GameModes::Truce_Status(status) || (!status.Active && status.OverSeconds >= 8)) {
		_TruceKey = 0;
		return(false);
	}
	_HillKey = 0;

	char const * const label = (_stricmp(GameModes::Active().ID, "Siege") == 0) ? "SIEGE" : "TRUCE";
	unsigned const now = timeGetTime();
	std::vector<HudStripPart> parts;
	float progress = -1.0f;
	unsigned bar_col = 0;
	bool flash = false;
	if (status.Active) {
		parts.push_back({"CEASEFIRE", status.SecondsLeft <= 60 ? SHELL_AMBER : SHELL_WHITE});
		char text[32];
		sprintf(text, "%d:%02d", status.SecondsLeft / 60, status.SecondsLeft % 60);
		unsigned ink = SHELL_WHITE;
		if (status.SecondsLeft <= 10) {
			ink = ((now / 400) & 1) == 0 ? SHELL_RED : SHELL_WHITE;
		} else if (status.SecondsLeft <= 60) {
			ink = SHELL_AMBER;
		}
		parts.push_back({text, ink});
		progress = std::clamp((float)status.SecondsLeft / (float)std::max(status.TotalSeconds, 1), 0.0f, 1.0f);
		bar_col = status.SecondsLeft <= 60 ? SHELL_RED : SHELL_AMBER;
	} else {
		parts.push_back({"WEAPONS FREE", SHELL_RED});
		flash = status.OverSeconds < 3 && ((now / 150) & 1) == 0;
	}
	Paint_Strip(_HillGadget, _TruceKey, _TruceImage, label, parts, progress, bar_col, std::string(), flash, Strip_Top(nullptr));
	return(true);
}

/// <summary>
/// Keeps the King of the Hill strip at the top edge of the battlefield (or the strip of the mode
/// that has no hill): who holds the hill, the local player's time held and the leader's against
/// the time to win, the leader's progress along the foot, and the callouts in turn. Every
/// side's time held is on the score card.
/// </summary>
void Update_Hill(void)
{
	_HillGadget.Width = 0;
	_HillGadget.Height = 0;
	if (Update_Arena()) {
		return;
	}
	if (Update_Horde()) {
		return;
	}
	if (Update_Chairs()) {
		return;
	}
	if (Update_Tacitus()) {
		return;
	}
	if (Update_Zone()) {
		return;
	}
	if (Update_Drop()) {
		return;
	}
	if (!GameModes::Is_Hill_Active() && Update_Truce()) {
		return;
	}
	_TruceKey = 0;
	if (!GameActive || !ScenarioActive || Debug_Map || PlayerPtr == NULL || CompositeSurface == NULL || !_IsLaidOut || !GameModes::Is_Hill_Active()) {
		_HillKey = 0;
		_HillSeeded = false;
		_HillLastHolder = -1;
		_HillLastContested = false;
		_HillLastDecided = false;
		_HillLastRemain = -1;
		_HillBannerUntil = 0;
		return;
	}

	int const target = GameModes::Hill_Target_Ms();
	std::vector<HudHillStruct> rows;
	int best = 0;
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass const * house = Houses[index];
		if (house == NULL || house->Class == NULL || !house->Class->IsMultiplay || house->IsObserver || house->Class->IsMultiplayPassive) continue;
		int ms = GameModes::Hill_Hold_Ms(house);
		if (house->IsDefeated && ms <= 0) continue;
		rows.push_back({index, ms});
		best = std::max(best, ms);
	}
	if (rows.empty() || target <= 0) {
		return;
	}
	std::stable_sort(rows.begin(), rows.end(), [](HudHillStruct const & a, HudHillStruct const & b) {
		return(a.Ms > b.Ms);
	});

	// The first pass after a load or a new match only records, so it calls nothing out.
	unsigned now = timeGetTime();
	int holder = GameModes::Hill_Holder();
	bool contested = GameModes::Hill_Contested();
	bool decided = GameModes::Hill_Decided();
	int remain = target - best;
	if (_HillSeeded) {
		char text[96];
		if (decided && !_HillLastDecided && holder >= 0 && Houses[holder] != NULL) {
			sprintf(text, "%s WINS THE HILL", Upper_Name(Houses[holder]).c_str());
			Hill_Callout(text, now);
		} else if (!decided && contested && !_HillLastContested) {
			Hill_Callout("HILL CONTESTED", now);
			Speak(VOX_KOTH_HILL_CONTESTED);
		} else if (!decided && holder != _HillLastHolder) {
			if (holder >= 0 && Houses[holder] != NULL) {
				sprintf(text, "%s TAKES THE HILL", Upper_Name(Houses[holder]).c_str());
				Hill_Callout(text, now);
				if (!PlayerPtr->IsObserver) {
					Speak(PlayerPtr->Is_Ally(Houses[holder]) ? VOX_KOTH_HILL_CAPTURED : VOX_KOTH_HILL_ENEMY);
				}
			} else if (!contested && _HillLastHolder >= 0) {
				Hill_Callout("HILL ABANDONED", now);
				HouseClass const * last = (_HillLastHolder < Houses.Count()) ? Houses[_HillLastHolder] : NULL;
				if (!PlayerPtr->IsObserver && last != NULL && PlayerPtr->Is_Ally(last)) {
					Speak(VOX_KOTH_HILL_LOST);
				}
			}
		}
		if (!decided && _HillLastRemain > remain && !rows.empty()) {
			static int const marks[7] = {300, 240, 180, 120, 60, 30, 10};
			static VoxType const voices[7] = {VOX_TIME_5, VOX_TIME_4, VOX_TIME_3, VOX_TIME_2, VOX_TIME_1, VOX_TIME_30_SEC, VOX_TIME_10_SEC};
			for (int at = 0; at < 7; at++) {
				int mark = marks[at] * 1000;
				if (mark < target && _HillLastRemain > mark && remain <= mark) {
					sprintf(text, "%s: %d:%02d LEFT", Upper_Name(Houses[rows[0].House]).c_str(), marks[at] / 60, marks[at] % 60);
					Hill_Callout(text, now);
					if (voices[at] != VOX_NONE) {
						Speak(voices[at], true);
					}
				}
			}
		}
	}
	_HillSeeded = true;
	_HillLastHolder = holder;
	_HillLastContested = contested;
	_HillLastDecided = decided;
	_HillLastRemain = remain;

	bool const banner = (int)(_HillBannerUntil - now) > 0;
	bool const flash = (int)(_HillFlashUntil - now) > 0 && ((now / 150) & 1) == 0;
	int pulse = (int)((now / 200) % 8);
	if (pulse > 4) pulse = 8 - pulse;

	char text[96];
	char clock[32];
	char total[32];
	Format_Hill_Time(total, target);
	std::vector<HudStripPart> parts;
	HouseClass const * holding = (holder >= 0 && holder < Houses.Count()) ? Houses[holder] : NULL;
	if (decided && holding != NULL) {
		parts.push_back({Upper_Name(holding) + " WINS", SHELL_GREEN});
	} else if (contested) {
		parts.push_back({"CONTESTED - PAUSED", (pulse >= 2) ? SHELL_RED : SHELL_AMBER});
	} else if (holding != NULL && GameModes::Hill_Occupied()) {
		parts.push_back({Upper_Name(holding) + " HOLDING", Watch_Colour(holding)});
	} else {
		parts.push_back({"VACANT", SHELL_MUTED});
	}
	int mine = -1;
	for (int at = 0; at < (int)rows.size() && !PlayerPtr->IsObserver; at++) {
		if (Houses[rows[at].House] == PlayerPtr) {
			mine = at;
			break;
		}
	}
	if (mine >= 0) {
		Format_Hill_Time(clock, rows[mine].Ms);
		sprintf(text, "YOU %s/%s", clock, total);
		parts.push_back({text, Watch_Colour(PlayerPtr)});
	}
	if (mine != 0) {
		Format_Hill_Time(clock, rows[0].Ms);
		sprintf(text, "LEAD %s/%s", clock, total);
		parts.push_back({text, Watch_Colour(Houses[rows[0].House])});
	}
	float const progress = std::clamp((float)rows[0].Ms / (float)target, 0.0f, 1.0f);
	Paint_Strip(_HillGadget, _HillKey, _HillImage, "HILL", parts, progress, Watch_Colour(Houses[rows[0].House]), banner ? _HillBanner : std::string(), flash, Strip_Top(nullptr));
}


// Time limit tracker state; local to this client like the hill tracker's.
HudOverlayClass _TimedGadget;
unsigned long long _TimedKey = 0;
DSurface * _TimedImage = nullptr;

/// <summary>
/// Keeps the time limit strip: the time left, sudden death or the winner, and the local
/// player's and the leader's scores. It sits at the top edge of the battlefield, below the
/// mission timer and the mode's own strip. Every team's score is on the score card. Observers
/// see it too.
/// </summary>
void Update_Timed(void)
{
	_TimedGadget.Width = 0;
	_TimedGadget.Height = 0;
	TimedStatusType status{};
	if (!GameActive || !ScenarioActive || Debug_Map || PlayerPtr == NULL || CompositeSurface == NULL || !_IsLaidOut
		|| !GameModes::Timed_Status(status)) {
		_TimedKey = 0;
		return;
	}

	ArenaRowType rows[HUD_SCORE_TEAMS];
	int const shown = GameModes::Timed_Table(rows, HUD_SCORE_TEAMS);
	unsigned now = timeGetTime();
	bool const blink = !status.Decided && (status.SuddenDeath || status.SecondsLeft <= 60) && ((now / 400) & 1) == 0;
	char text[96];
	std::vector<HudStripPart> parts;
	if (status.Decided) {
		strcpy(text, "FINAL");
	} else if (status.SuddenDeath) {
		strcpy(text, "SUDDEN DEATH");
	} else {
		sprintf(text, "%d:%02d", status.SecondsLeft / 60, status.SecondsLeft % 60);
	}
	parts.push_back({text, blink ? SHELL_RED : SHELL_WHITE});
	Strip_Scores(parts, rows, shown, status.Decided, status.Winner);
	Paint_Strip(_TimedGadget, _TimedKey, _TimedImage, "TIME LIMIT", parts, -1.0f, 0, std::string(), false, Strip_Top(&_HillGadget));
}


/*
 * Orbital Drop's dropship bay (gamemode.h): the panel where the local player buys the units
 * their next dropship waves carry. Before the first wave it opens by itself in the middle of
 * the battlefield (the pre-match bay); in the match it is a drawer at the left edge, opened
 * with its tab or the DropshipBay key, that never pauses the game. Every purchase and switch
 * goes out as a DROP_MANIFEST event; nothing here changes the match.
 */
float const HUD_BAY_W = 1180.0f;
float const HUD_BAY_TAB_W = 380.0f;
float const HUD_BAY_TAB_H = 64.0f;
int const HUD_BAY_COLUMNS = 6;
int const HUD_BAY_SLOTS = 8;

enum HudBayHitType {
	BAY_HIT_NONE = -1,
	BAY_HIT_TAB = 0,
	BAY_HIT_CLOSE,
	BAY_HIT_HOLD,
	BAY_HIT_AUTO,
	BAY_HIT_LZ,
	BAY_HIT_REPEAT,
	BAY_HIT_CLEAR,
	BAY_HIT_LAUNCH,
	BAY_HIT_SHIP = 100,			// + ship
	BAY_HIT_SLOT = 200,			// + ship * HUD_BAY_SLOTS + slot
	BAY_HIT_PRESET = 300,		// + preset
	BAY_HIT_CARGO = 400			// + catalog index
};

struct HudBayHitStruct
{
	float X;
	float Y;
	float W;
	float H;
	int ID;
};

struct HudBayArtStruct
{
	bool Tried = false;
	int Width = 0;
	int Height = 0;
	std::vector<uint32_t> Pixels;
};

HudClickClass _BayGadget;			// The panel, or its tab while the drawer is shut.
unsigned long long _BayKey = 0;
DSurface * _BayImage = nullptr;
bool _BayIsOpen = false;			// The drawer is open (in the match).
bool _BayFocus = false;				// The panel takes the keys it uses until the map is clicked.
bool _BayWasPrematch = false;
bool _BayReadySent = false;
int _BayShip = 0;					// The ship purchases go into.
int _BayCursor = 0;					// The catalog entry the keys move over.
int _BayScroll = 0;					// First catalog row shown.
int _BayRows = 1;					// Catalog rows that fit.
int _BayCount = 0;					// Catalog entries.
Rect _BayBox(0, 0, 0, 0);
std::vector<HudBayHitStruct> _BayHits;
HudBayArtStruct _BayArt[3];


std::vector<unsigned char> Bay_Read(char const * name)
{
	std::vector<unsigned char> data;
	CCFileClass file(name);
	if (file.Is_Available()) {
		int size = file.Size();
		if (size > 0 && size < 4 * 1024 * 1024) {
			data.resize((size_t)size);
			if (file.Read(data.data(), size) != size) {
				data.clear();
			}
		}
	}
	return(data);
}


/// <summary>
/// The original game's bay gantry picture for one, two or three ships (DROP0001 to DROP0003.SHP
/// through DROPSHIP.PAL, both in LOCAL.MIX and CACHE.MIX), as pixels; nullptr when the art is
/// missing or unreadable. Read once.
/// </summary>
HudBayArtStruct const * Bay_Art(int ships)
{
	int const index = std::clamp(ships, 1, 3) - 1;
	HudBayArtStruct & art = _BayArt[index];
	if (art.Tried) {
		return(art.Width > 0 ? &art : nullptr);
	}
	art.Tried = true;
	static char const * const names[3] = {"DROP0001.SHP", "DROP0002.SHP", "DROP0003.SHP"};
	std::vector<unsigned char> shape = Bay_Read(names[index]);
	std::vector<unsigned char> palette = Bay_Read("DROPSHIP.PAL");
	ShapeSet const * set = (shape.size() > sizeof(ShapeSet)) ? (ShapeSet const *)shape.data() : nullptr;
	if (set != nullptr && palette.size() >= 768 && set->Get_Count() > 0 && set->Get_Width() > 0 && set->Get_Width() <= 1024 && set->Get_Height() > 0 && set->Get_Height() <= 1024
		&& shape.size() >= sizeof(ShapeSet) + 24 * (size_t)set->Get_Count()) {	// A frame record is 24 bytes.
		int const width = set->Get_Width();
		int const height = set->Get_Height();
		Rect const rect = set->Get_Rect(0);
		unsigned char const * data = (unsigned char const *)set->Get_Data(0);
		size_t const size = shape.size();
		size_t at = data != nullptr ? (size_t)(data - shape.data()) : size;
		bool ok = data != nullptr && at < size && rect.X >= 0 && rect.Y >= 0 && rect.Width > 0 && rect.Height > 0 && rect.X + rect.Width <= width && rect.Y + rect.Height <= height;
		std::vector<unsigned char> pixels((size_t)width * height, 0);
		if (ok && !set->Is_RLE_Compressed(0)) {
			ok = at + (size_t)rect.Width * rect.Height <= size;
			for (int y = 0; ok && y < rect.Height; y++) {
				std::memcpy(&pixels[(size_t)(rect.Y + y) * width + rect.X], &shape[at + (size_t)y * rect.Width], (size_t)rect.Width);
			}
		} else if (ok) {
			// Each row: its length in bytes, then pixels where a zero is followed by a count of transparent ones.
			for (int y = 0; ok && y < rect.Height; y++) {
				if (at + 2 > size) {
					ok = false;
					break;
				}
				size_t const end = at + (shape[at] | (shape[at + 1] << 8));
				if (end <= at + 1 || end > size) {
					ok = false;
					break;
				}
				size_t p = at + 2;
				int x = 0;
				while (p < end && x < rect.Width) {
					unsigned char const value = shape[p++];
					if (value == 0) {
						x += (p < end) ? shape[p++] : rect.Width;
					} else {
						pixels[(size_t)(rect.Y + y) * width + rect.X + x++] = value;
					}
				}
				at = end;
			}
		}
		if (ok) {
			art.Width = width;
			art.Height = height;
			art.Pixels.resize(pixels.size());
			for (size_t pixel = 0; pixel < pixels.size(); pixel++) {
				unsigned char const * rgb = &palette[pixels[pixel] * 3];
				unsigned red = ((rgb[0] & 0x3F) << 2) | ((rgb[0] & 0x3F) >> 4);
				unsigned green = ((rgb[1] & 0x3F) << 2) | ((rgb[1] & 0x3F) >> 4);
				unsigned blue = ((rgb[2] & 0x3F) << 2) | ((rgb[2] & 0x3F) >> 4);
				art.Pixels[pixel] = 0xFF000000u | (red << 16) | (green << 8) | blue;
			}
		}
	}
	if (art.Width == 0) {
		DebugString("HUD: dropship bay art %s is not available; the bay panel draws without it\n", names[index]);
	}
	return(art.Width > 0 ? &art : nullptr);
}


// A size at which the text fits the width, however small that has to be, so it is never cut.
float Bay_Fit(char const * text, ShellFontType font, float size, float width)
{
	float const measured = _Over->Measure(text, font, size);
	return((measured <= width || measured <= 0.0f) ? size : size * width / measured);
}


void Bay_Text(float x, float y, float width, char const * text, ShellFontType font, float size, unsigned ink, ShellAlignType align = SHELL_ALIGN_LEFT)
{
	float const fitted = Bay_Fit(text, font, size, width);
	_Over->Text(x, y + (size - fitted) * 0.6f, text, font, fitted, ink, align);
}


void Bay_Credits(char * text, int credits, char const * suffix)
{
	char digits[24];
	sprintf(digits, "%d", std::abs(credits));
	std::string grouped;
	int const length = (int)strlen(digits);
	for (int index = 0; index < length; index++) {
		if (index > 0 && (length - index) % 3 == 0) grouped.push_back(',');
		grouped.push_back(digits[index]);
	}
	sprintf(text, "%s%s%s", credits < 0 ? "-" : "", grouped.c_str(), suffix);
}


// The orbital station still in the Shell folder that the bay's picture box shows.
char const * const HUD_BAY_PHOTO = "GDSS_PHILADELPHIA.PNG";
int _BayPhotoState = 0;				// 0 not looked for yet, 1 found, -1 missing.
int _BayPhotoW = 0;
int _BayPhotoH = 0;
unsigned _BayPicKey = 0;			// What the picture box last drew; a still moment draws nothing.
std::vector<uint16_t> _BayScanRows;
int _BayScanHeight = 0;
int _BayScanScreen = 0;


unsigned Bay_Noise(unsigned value)
{
	value ^= value >> 16;
	value *= 0x7FEB352Du;
	value ^= value >> 15;
	value *= 0x846CA68Bu;
	value ^= value >> 16;
	return(value);
}


bool Bay_Photo_Ready(void)
{
	if (_BayPhotoState == 0) {
		int width = 0;
		int height = 0;
		bool const found = Shell_Image_Size(HUD_BAY_PHOTO, width, height) && width >= 64 && height >= 64;
		_BayPhotoState = found ? 1 : -1;
		_BayPhotoW = width;
		_BayPhotoH = height;
		if (!found) {
			DebugString("HUD: Shell\\%s is not available; the bay panel shows the original bay art\n", HUD_BAY_PHOTO);
		}
	}
	return(_BayPhotoState > 0);
}


/// <summary>
/// Draws the bay's picture box (design units x, y, w, h; the panel is panelw by panelh) into the
/// overlay canvas: the GDSS Philadelphia still drifting slowly behind faint scanlines and a rare
/// line of static, or the original bay art when the still is missing, with the station caption
/// and link tag on top and the landing zone readout below. Unless force is set it draws nothing
/// while the picture has not moved since it was last drawn.
/// </summary>
/// <returns>bool; Was the box drawn? drawn then holds its device rectangle.</returns>
bool Bay_Picture(float x, float y, float w, float h, float panelw, float panelh, DropStatusType const & status, bool force, Rect & drawn)
{
	bool const photo = Bay_Photo_Ready();
	float const s = _Scale;
	int const bx = (int)floorf(x * s);
	int const by = (int)floorf(y * s);
	int const bw = (int)ceilf((x + w) * s) - bx;
	int const bh = (int)ceilf((y + h) * s) - by;
	unsigned const ms = timeGetTime();
	unsigned const tick = ms / 100;
	int picw = 0;
	int pich = 0;
	int shiftx = 0;
	int shifty = 0;
	unsigned burst = 0;
	if (photo) {
		// The still is a little larger than the box and the view drifts over it, never settling.
		pich = (int)(bh * 1.12f + 0.5f);
		picw = (int)((long long)pich * _BayPhotoW / _BayPhotoH);
		if (picw < bw + bw / 8) {
			picw = bw + bw / 8;
			pich = (int)((long long)picw * _BayPhotoH / _BayPhotoW);
		}
		float const turn = 6.2831853f;
		shiftx = (int)((picw - bw) * (0.5f - 0.5f * cosf(turn * (ms % 52000u) / 52000.0f)) + 0.5f);
		shifty = (int)((pich - bh) * (0.5f - 0.5f * cosf(turn * (ms % 34000u) / 34000.0f + 1.0f)) + 0.5f);
		// Once in about eight seconds the picture breaks up for three tenths of a second.
		unsigned const at = tick % 80;
		unsigned const start = Bay_Noise((tick / 80) * 7919u + 1u) % 70u;
		if (at >= start && at < start + 3) {
			burst = Bay_Noise(tick * 31u + 5u) | 1u;
		}
	}
	bool const blink = photo && ((tick / 5) & 1) != 0;
	unsigned const key = ((unsigned)shiftx * 73856093u) ^ ((unsigned)shifty * 19349663u) ^ burst ^ (blink ? 0x9E3779B9u : 0u);
	if (!force && key == _BayPicKey) {
		return(false);
	}
	_BayPicKey = key;
	drawn = Rect(bx, by, bw, bh);

	unsigned const accenttext = Accent_Text();
	char text[64];
	_Over->Set_Clip(x, y, w, h);
	_Over->Fill(x, y, w, h, SHELL_GRID);
	if (photo) {
		_Over->Draw_Image(HUD_BAY_PHOTO, (float)(bx - shiftx) / s, (float)(by - shifty) / s, (float)picw / s, (float)pich / s);
		_Over->Sync();
		int const pitch = _Over->Get_Width();
		int const x0 = std::max(bx, 0);
		int const x1 = std::min(bx + bw, pitch);
		int const y0 = std::max(by, 0);
		int const y1 = std::min(by + bh, _Over->Get_Height());
		uint32_t * pixels = _Over->Get_Pixels();
		if (Options.MenuScanlines && x1 > x0) {
			int const screen = (CompositeSurface != NULL) ? CompositeSurface->Get_Height() : 0;
			if (_BayScanHeight != bh || _BayScanScreen != screen) {
				_BayScanHeight = bh;
				_BayScanScreen = screen;
				Shell_Scanline_Rows(_BayScanRows, bh, screen);
			}
			for (int row = y0; row < y1; row++) {
				unsigned const scale = _BayScanRows[(size_t)(row - by)];
				if (scale >= 256) continue;
				uint32_t * line = pixels + (size_t)row * pitch;
				for (int column = x0; column < x1; column++) {
					uint32_t const pixel = line[column];
					uint32_t const rb = (((pixel & 0x00FF00FFu) * scale) >> 8) & 0x00FF00FFu;
					uint32_t const g = (((pixel & 0x0000FF00u) * scale) >> 8) & 0x0000FF00u;
					line[column] = 0xFF000000u | rb | g;
				}
			}
		}
		if (burst != 0 && x1 > x0 + 32) {
			int const band = std::max(2, (int)(2.5f * s + 0.5f));
			for (int streak = 0; streak < 2; streak++) {
				unsigned const seed = Bay_Noise(burst + (unsigned)streak * 977u);
				int const top = by + (int)(seed % (unsigned)std::max(1, bh - band));
				int const offset = (int)(((int)((seed >> 8) % 25u) - 12) * std::max(s, 0.5f));
				for (int row = std::max(top, y0); row < std::min(top + band, y1); row++) {
					uint32_t * line = pixels + (size_t)row * pitch;
					if (offset > 0) {
						memmove(line + x0 + offset, line + x0, (size_t)(x1 - x0 - offset) * sizeof(uint32_t));
					} else if (offset < 0) {
						memmove(line + x0, line + x0 - offset, (size_t)(x1 - x0 + offset) * sizeof(uint32_t));
					}
					for (int column = x0; column < x1; column++) {
						unsigned const noise = Bay_Noise(seed + (unsigned)row * 131u + (unsigned)column * 7u);
						unsigned const grey = 140u + (noise & 0x7Fu);
						uint32_t const pixel = line[column];
						unsigned const r = ((((pixel >> 16) & 0xFF) * 120u) + grey * 136u) >> 8;
						unsigned const g = ((((pixel >> 8) & 0xFF) * 120u) + grey * 136u) >> 8;
						unsigned const b = (((pixel & 0xFF) * 120u) + grey * 140u) >> 8;
						line[column] = 0xFF000000u | (r << 16) | (g << 8) | std::min(b, 255u);
					}
				}
			}
		}

		// The station's name and the state of the link to it.
		_Over->Fill(x, y, w, 36.0f, SHELL_BLACK, 175);
		bool const degraded = status.NoBay || status.Hold;
		unsigned const linkink = degraded ? SHELL_AMBER : SHELL_GREEN;
		if (blink || degraded) {
			_Over->Ellipse(x + 20.0f, y + 18.0f, 5.0f, 5.0f, linkink);
		} else {
			_Over->Ellipse_Outline(x + 20.0f, y + 18.0f, 4.0f, 4.0f, 1.5f, linkink);
		}
		char const * tag = status.NoBay ? "NO BAY" : (status.Hold ? "WAVE HELD" : "LINK OK");
		float const tagw = _Over->Measure(tag, SHELL_FONT_MONO, 16.0f);
		_Over->Text(x + w - 12.0f, y + 9.0f, tag, SHELL_FONT_MONO, 16.0f, linkink, SHELL_ALIGN_RIGHT);
		Bay_Text(x + 36.0f, y + 5.0f, w - 36.0f - tagw - 28.0f, "GDSS PHILADELPHIA", SHELL_FONT_MONO, 20.0f, SHELL_WHITE);
	} else {
		HudBayArtStruct const * art = Bay_Art(status.Ships);
		if (art != nullptr) {
			float scale = std::min(w / art->Width, h / art->Height);
			float const aw = art->Width * scale;
			float const ah = art->Height * scale;
			_Over->Draw_Pixels(art->Pixels.data(), art->Width, art->Height, x + (w - aw) / 2.0f, y + (h - ah) / 2.0f, aw, ah);
		} else {
			Bay_Text(x + w / 2.0f, y + h / 2.0f - 16.0f, w - 24.0f, "BAY GANTRY", SHELL_FONT_DISPLAY, 28.0f, SHELL_RULE2, SHELL_ALIGN_CENTER);
		}
	}

	// The landing zone the next wave comes down on, and how many ships fly it.
	_Over->Fill(x, y + h - 36.0f, w, 36.0f, SHELL_BLACK, 200);
	sprintf(text, "%d SHIP%s", status.Ships, status.Ships == 1 ? "" : "S");
	float const shipsw = _Over->Measure(text, SHELL_FONT_MONO, 20.0f);
	_Over->Text(x + w - 12.0f, y + h - 31.0f, text, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT);
	sprintf(text, "LZ %s", status.NoBay ? "HELD ZONE" : (status.Forward ? "FORWARD" : "BAY APRON"));
	Bay_Text(x + 12.0f, y + h - 31.0f, w - 24.0f - shipsw - 16.0f, text, SHELL_FONT_MONO, 20.0f, status.Forward ? accenttext : SHELL_SOFT);
	_Over->Frame(x, y, w, h, 2.0f, SHELL_RULE2);
	_Over->Set_Clip(0.0f, 0.0f, panelw, panelh);
	return(true);
}


void Bay_Hit_Add(float x, float y, float w, float h, int id)
{
	_BayHits.push_back({x, y, w, h, id});
}


int Bay_Hit(Point2D const & xy)
{
	if (_BayBox.Width <= 0 || xy.X < _BayBox.X || xy.Y < _BayBox.Y || xy.X >= _BayBox.X + _BayBox.Width || xy.Y >= _BayBox.Y + _BayBox.Height) {
		return(-2);
	}
	float const x = (xy.X - _BayBox.X) / _Scale;
	float const y = (xy.Y - _BayBox.Y) / _Scale;
	for (HudBayHitStruct const & hit : _BayHits) {
		if (x >= hit.X && x < hit.X + hit.W && y >= hit.Y && y < hit.Y + hit.H) {
			return(hit.ID);
		}
	}
	return(BAY_HIT_NONE);
}


void Bay_Send(int op, int ship, int arg, TechnoTypeClass const * type)
{
	if (PlayerPtr == NULL || Session.Play) {
		return;
	}
	OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::DROP_MANIFEST, GameModes::Drop_Event_Value(op, ship, arg, type)));
}


char const * Bay_Refusal(int reason)
{
	switch (reason) {
		case DROP_REFUSE_TIER: return("NOT YET: A LATER WAVE CARRIES IT");
		case DROP_REFUSE_TECH: return("ABOVE THE MATCH'S TECH LEVEL");
		case DROP_REFUSE_SEATS: return("ALL EIGHT SEATS TAKEN");
		case DROP_REFUSE_WEIGHT: return("TOO HEAVY FOR WHAT IS LEFT OF THIS SHIP");
		case DROP_REFUSE_LIMIT: return("YOU HAVE AS MANY AS YOU MAY");
		case DROP_REFUSE_MONEY: return("NOT ENOUGH CREDITS");
		case DROP_REFUSE_LOCKED: return("MANIFEST LOCKED: THE WAVE IS ABOUT TO LAUNCH");
		default: return("");
	}
}


/// <summary>
/// Does what a click on a part of the bay panel does. A refused purchase scolds at once; an
/// accepted one goes out as an event and shows when every machine has carried it out.
/// </summary>
void Bay_Act(int hit, bool right)
{
	if (PlayerPtr == NULL) {
		return;
	}
	DropStatusType status{};
	if (!GameModes::Drop_Status(PlayerPtr, status)) {
		return;
	}
	bool ok = true;
	if (hit == BAY_HIT_TAB) {
		_BayIsOpen = true;
		_BayFocus = true;
	} else if (hit == BAY_HIT_CLOSE) {
		_BayIsOpen = false;
		_BayFocus = false;
	} else if (hit == BAY_HIT_HOLD) {
		Bay_Send(DROP_OP_HOLD, 0, 0, nullptr);
	} else if (hit == BAY_HIT_AUTO) {
		Bay_Send(DROP_OP_AUTO, 0, 0, nullptr);
	} else if (hit == BAY_HIT_LZ) {
		Drop_LZ_Toggle_Placement();
		_BayFocus = false;
	} else if (hit == BAY_HIT_REPEAT) {
		DropBayShipType last{};
		bool any = false;
		for (int ship = 0; ship < 2; ship++) {
			any = (GameModes::Drop_Last_Ship(PlayerPtr, ship, last) && last.Count > 0) || any;
		}
		ok = any && !status.Locked;
		if (ok) Bay_Send(DROP_OP_REPEAT, 3, 0, nullptr);
	} else if (hit == BAY_HIT_CLEAR) {
		ok = !status.Locked;
		if (ok) Bay_Send(DROP_OP_CLEAR, right ? 3 : _BayShip, 0, nullptr);
	} else if (hit == BAY_HIT_LAUNCH) {
		if (status.Prematch) {
			ok = !status.Ready && !_BayReadySent;
			if (ok) {
				Bay_Send(DROP_OP_READY, 0, 0, nullptr);
				_BayReadySent = true;
			}
		} else {
			_BayIsOpen = false;
			_BayFocus = false;
		}
	} else if (hit >= BAY_HIT_SHIP && hit < BAY_HIT_SHIP + 2) {
		_BayShip = hit - BAY_HIT_SHIP;
	} else if (hit >= BAY_HIT_SLOT && hit < BAY_HIT_SLOT + 2 * HUD_BAY_SLOTS) {
		int const ship = (hit - BAY_HIT_SLOT) / HUD_BAY_SLOTS;
		int const slot = (hit - BAY_HIT_SLOT) % HUD_BAY_SLOTS;
		DropBayShipType cargo{};
		_BayShip = ship;
		ok = GameModes::Drop_Bay_Ship(PlayerPtr, ship, cargo) && slot < cargo.Count && !status.Locked;
		if (ok) Bay_Send(DROP_OP_REMOVE, ship, slot, nullptr);
		else if (slot >= cargo.Count) return;
	} else if (hit >= BAY_HIT_PRESET && hit < BAY_HIT_PRESET + 16) {
		ok = !status.Locked;
		if (ok) Bay_Send(DROP_OP_PRESET, _BayShip, hit - BAY_HIT_PRESET, nullptr);
	} else if (hit >= BAY_HIT_CARGO && hit < BAY_HIT_CARGO + _BayCount) {
		DropCargoInfoType entry{};
		_BayCursor = hit - BAY_HIT_CARGO;
		ok = GameModes::Drop_Catalog_Entry(_BayCursor, entry) && GameModes::Drop_Can_Load(PlayerPtr, _BayShip, entry.Type) == DROP_REFUSE_NONE;
		if (ok) Bay_Send(DROP_OP_ADD, _BayShip, 0, entry.Type);
	} else {
		return;
	}
	Sound_Effect(ok ? Rule->GenericClick : Rule->ScoldSound);
	_BayKey = 0;
}


/// <summary>
/// The bay panel's click handler: every click on the panel is taken (the map beneath never
/// sees it) and gives the panel the keys.
/// </summary>
bool Bay_Click(unsigned flags)
{
	if (_BayBox.Width <= 0 || Keyboard == NULL || _TauntIsOn) {
		return(false);
	}
	if ((flags & (GadgetClass::LEFTPRESS|GadgetClass::RIGHTPRESS)) == 0) {
		return((flags & (GadgetClass::LEFTRELEASE|GadgetClass::RIGHTRELEASE)) != 0);
	}
	int const hit = Bay_Hit(Point2D(Keyboard->MouseQX, Keyboard->MouseQY));
	if (hit == -2) {
		return(false);
	}
	_BayFocus = true;
	Bay_Act(hit, (flags & GadgetClass::RIGHTPRESS) != 0);
	_BayKey = 0;
	return(true);
}


/// <summary>
/// The keys of a bay panel that has the focus: arrows move over the catalog, Enter or Space
/// loads, Tab picks the other ship, Delete or Backspace unloads the last seat, 1 to 7 load a
/// preset, H holds, A switches the standard waves, R repeats the last wave, C empties the ship,
/// G launches the first wave, Escape shuts the drawer. False for a key it leaves to the game.
/// </summary>
bool Bay_Keyboard(KeyNumType input)
{
	if (_BayBox.Width <= 0 || !_BayFocus || PlayerPtr == NULL || input == KN_NONE || (input & KN_RLSE_BIT) != 0 || _LogIsOn || _TauntIsOn || Session.Messages.Is_Edit()) {
		return(false);
	}
	KeyNumType const plain = KeyNumType(input & ~KN_RLSE_BIT);
	if (plain == KN_LMOUSE || plain == KN_RMOUSE || (input & (KN_CTRL_BIT|KN_ALT_BIT)) != 0 || !(_BayWasPrematch || _BayIsOpen)) {
		return(false);
	}
	int const code = (int)(input & 0xFF);
	int const count = std::max(1, _BayCount);
	switch (code) {
		case KN_ESC & 0xFF:
			if (_BayWasPrematch) return(false);
			_BayIsOpen = false;
			_BayFocus = false;
			break;
		case KN_LEFT & 0xFF:
			_BayCursor = (_BayCursor + count - 1) % count;
			break;
		case KN_RIGHT & 0xFF:
			_BayCursor = (_BayCursor + 1) % count;
			break;
		case KN_UP & 0xFF:
			_BayCursor = (_BayCursor >= HUD_BAY_COLUMNS) ? _BayCursor - HUD_BAY_COLUMNS : _BayCursor;
			break;
		case KN_DOWN & 0xFF:
			_BayCursor = std::min(count - 1, _BayCursor + HUD_BAY_COLUMNS);
			break;
		case KN_RETURN & 0xFF:
		case KN_SPACE & 0xFF:
			Bay_Act(BAY_HIT_CARGO + _BayCursor, false);
			break;
		case KN_TAB & 0xFF:
			_BayShip = 1 - _BayShip;
			break;
		case KN_DELETE & 0xFF:
		case KN_BACKSPACE & 0xFF: {
			DropBayShipType cargo{};
			if (GameModes::Drop_Bay_Ship(PlayerPtr, _BayShip, cargo) && cargo.Count > 0) {
				Bay_Act(BAY_HIT_SLOT + _BayShip * HUD_BAY_SLOTS + cargo.Count - 1, false);
			} else {
				Sound_Effect(Rule->ScoldSound);
			}
			break;
		}
		case KN_H & 0xFF:
			Bay_Act(BAY_HIT_HOLD, false);
			break;
		case KN_A & 0xFF:
			Bay_Act(BAY_HIT_AUTO, false);
			break;
		case KN_R & 0xFF:
			Bay_Act(BAY_HIT_REPEAT, false);
			break;
		case KN_C & 0xFF:
			Bay_Act(BAY_HIT_CLEAR, false);
			break;
		case KN_G & 0xFF:
			if (!_BayWasPrematch) return(false);
			Bay_Act(BAY_HIT_LAUNCH, false);
			break;
		default:
			if (code >= (KN_1 & 0xFF) && code <= (KN_9 & 0xFF) && code - (KN_1 & 0xFF) < GameModes::Drop_Preset_Count()) {
				Bay_Act(BAY_HIT_PRESET + code - (KN_1 & 0xFF), false);
				break;
			}
			return(false);
	}
	// Keep the cursor's row in view.
	int const row = _BayCursor / HUD_BAY_COLUMNS;
	if (row < _BayScroll) _BayScroll = row;
	if (row >= _BayScroll + _BayRows) _BayScroll = row - _BayRows + 1;
	_BayKey = 0;
	return(true);
}


/// <summary>
/// Draws one button of the bay panel: a frame, or a filled block while it is on, its label
/// and its key.
/// </summary>
void Bay_Button(float x, float y, float w, float h, char const * label, char const * key, bool on, bool enabled, bool hover, int id)
{
	unsigned const accent = Accent();
	unsigned ink = !enabled ? SHELL_RULE2 : (on ? SHELL_BLACK : SHELL_WHITE);
	_Over->Fill(x, y, w, h, on && enabled ? accent : SHELL_PANEL2);
	_Over->Frame(x, y, w, h, 2.0f, hover && enabled ? accent : SHELL_RULE2);
	float keyw = 0.0f;
	if (key != nullptr && key[0] != '\0') {
		keyw = _Over->Measure(key, SHELL_FONT_MONO, 18.0f) + 16.0f;
		_Over->Frame(x + w - keyw - 8.0f, y + (h - 30.0f) / 2.0f, keyw, 30.0f, 2.0f, on && enabled ? SHELL_BLACK : SHELL_RULE2);
		_Over->Text(x + w - 8.0f - keyw / 2.0f, y + (h - 30.0f) / 2.0f + 4.0f, key, SHELL_FONT_MONO, 18.0f, on && enabled ? SHELL_BLACK : SHELL_MUTED, SHELL_ALIGN_CENTER);
		keyw += 8.0f;
	}
	Bay_Text(x + 12.0f, y + (h - 22.0f * 1.3f) / 2.0f, w - 24.0f - keyw, label, SHELL_FONT_BODY_BOLD, 22.0f, ink);
	Bay_Hit_Add(x, y, w, h, id);
}


/// <summary>
/// The bay drawer's tab while it is shut: a button at the left edge of the battlefield that
/// opens it, showing how much cargo is bought.
/// </summary>
void Bay_Tab(DropStatusType const & status)
{
	int width = (int)ceilf(HUD_BAY_TAB_W * _Scale);
	int height = (int)ceilf(HUD_BAY_TAB_H * _Scale);
	if (width > Tactical_Screen_Rect().Width || height > Tactical_Screen_Rect().Height || !Ready_Overlay(_BayGadget, width, height)) {
		return;
	}
	std::string const key = Command_Key(Find_Command("DropshipBay"));
	DropBayShipType cargo[2]{};
	GameModes::Drop_Bay_Ship(PlayerPtr, 0, cargo[0]);
	GameModes::Drop_Bay_Ship(PlayerPtr, 1, cargo[1]);
	int const x = Tactical_Screen_Rect().X + (int)(16.0f * _Scale);
	int const y = Tactical_Screen_Rect().Y + (int)(Tactical_Screen_Rect().Height * 0.32f);
	_BayBox = Rect(x, y, width, height);
	_BayHits.push_back({0.0f, 0.0f, HUD_BAY_TAB_W, HUD_BAY_TAB_H, BAY_HIT_TAB});
	bool const hover = Bay_Hit(Hud_Pointer()) != -2;

	unsigned long long hash = 1469598103934665603ULL;
	hash = Hash_Add(hash, 0x7AB);
	hash = Hash_Add(hash, (unsigned)width);
	hash = Hash_Add(hash, Accent());
	hash = Hash_Add(hash, (unsigned)(cargo[0].Tons * 64 + cargo[1].Tons));
	hash = Hash_Add(hash, (hover ? 1u : 0u) | (status.Hold ? 2u : 0u) | (status.Locked ? 4u : 0u));
	hash = Hash_Add(hash, (unsigned)status.SecondsLeft);
	hash = Hash_Text(hash, key.c_str());
	if (_BayGadget.Image != _BayImage) {
		_BayImage = _BayGadget.Image;
		_BayKey = 0;
	}
	if (hash != _BayKey) {
		_BayKey = hash;
		unsigned const accent = Accent();
		float const w = HUD_BAY_TAB_W;
		float const h = HUD_BAY_TAB_H;
		_Over->Set_Transform(_Scale, 0.0f, 0.0f);
		_Over->Set_Clip(0.0f, 0.0f, w, h);
		_Over->Fill(0.0f, 0.0f, w, h, hover ? SHELL_PANEL2 : SHELL_PANEL);
		_Over->Fill(0.0f, 0.0f, 8.0f, h, accent);
		float right = w - 12.0f;
		if (!key.empty()) {
			float const chipw = _Over->Measure(key.c_str(), SHELL_FONT_MONO, 20.0f) + 18.0f;
			_Over->Frame(right - chipw, 15.0f, chipw, 34.0f, 2.0f, SHELL_RULE2);
			_Over->Text(right - chipw / 2.0f, 20.0f, key.c_str(), SHELL_FONT_MONO, 20.0f, SHELL_WHITE, SHELL_ALIGN_CENTER);
			right -= chipw + 10.0f;
		}
		char tons[48];
		if (status.Hold) {
			strcpy(tons, "HOLD");
		} else if (status.Locked) {
			strcpy(tons, "LOCKED");
		} else if (cargo[0].Count + cargo[1].Count > 0) {
			sprintf(tons, "%dT", cargo[0].Tons + cargo[1].Tons);
		} else {
			strcpy(tons, status.Auto ? "STD" : "EMPTY");
		}
		float const tonsw = _Over->Measure(tons, SHELL_FONT_MONO, 20.0f);
		_Over->Text(right, 20.0f, tons, SHELL_FONT_MONO, 20.0f, status.Hold || status.Locked ? SHELL_AMBER : Accent_Text(), SHELL_ALIGN_RIGHT);
		right -= tonsw + 12.0f;
		Bay_Text(22.0f, 16.0f, right - 22.0f, "DROPSHIP BAY", SHELL_FONT_DISPLAY, 26.0f, SHELL_WHITE);
		_Over->Frame(0.0f, 0.0f, w, h, 2.0f, hover ? accent : SHELL_RULE2);
		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, width, height, *_BayGadget.Image, 0, 0);
	}
	_BayGadget.X = x;
	_BayGadget.Y = y;
	_BayGadget.Width = width;
	_BayGadget.Height = height;
	_BayGadget.IsArmed = true;
}


/// <summary>
/// The open bay: the gantry picture with the wave's ships, the switches and presets, a card per
/// ship with its seats, the catalog of units with their weight, price and when they may fly, a
/// line about whatever the mouse or the keys are on, and the launch or close button. Laid out
/// in design units, drawn again only when something it shows changes.
/// </summary>
void Bay_Panel(DropStatusType const & status)
{
	bool const prematch = status.Prematch;
	float const W = HUD_BAY_W;
	float const pad = 24.0f;
	float const maxh = Tactical_Screen_Rect().Height / _Scale - 32.0f;
	_BayCount = GameModes::Drop_Catalog_Count();
	_BayCursor = std::clamp(_BayCursor, 0, std::max(0, _BayCount - 1));
	_BayShip = std::clamp(_BayShip, 0, 1);
	int const presets = std::min(GameModes::Drop_Preset_Count(), 8);

	// Layout, in design units from the panel's top left.
	float const headh = 64.0f;
	float const stateh = 52.0f;
	float const bodyy = headh + stateh + 16.0f;
	float const artw = 416.0f;
	float const arth = 260.0f;
	float const colx = pad + artw + pad;
	float const colw = W - pad - colx;
	float const btnw = (colw - 24.0f) / 3.0f;
	float const btnh = 56.0f;
	float const presety = bodyy + 2.0f * (btnh + 12.0f) + 4.0f;
	float const chipw = (colw - 30.0f) / 4.0f;
	float const chiph = 44.0f;
	int const chiprows = (presets + 3) / 4;
	float const bodyb = std::max(bodyy + arth, presety + 28.0f + chiprows * (chiph + 10.0f) - 10.0f);
	float const shipy = bodyb + 16.0f;
	float const shiph = 156.0f;
	float const slotw = (W - 2.0f * pad - 7.0f * 8.0f) / 8.0f;
	float const sloth = 104.0f;
	float const caty = shipy + 2.0f * (shiph + 12.0f) + 4.0f;
	float const cellw = (W - 2.0f * pad - (HUD_BAY_COLUMNS - 1) * 10.0f) / HUD_BAY_COLUMNS;
	float const cellh = 156.0f;
	float const infoh = 52.0f;
	float const footh = 80.0f;
	int const allrows = std::max(1, (_BayCount + HUD_BAY_COLUMNS - 1) / HUD_BAY_COLUMNS);
	int const fitrows = (int)((maxh - caty - 40.0f - infoh - footh - 16.0f + 10.0f) / (cellh + 10.0f));
	_BayRows = std::clamp(fitrows, 1, allrows);
	_BayScroll = std::clamp(_BayScroll, 0, allrows - _BayRows);
	float const gridy = caty + 40.0f;
	float const infoy = gridy + _BayRows * (cellh + 10.0f) - 10.0f + 8.0f;
	float const footy = infoy + infoh + 8.0f;
	float const H = footy + footh;

	int width = (int)ceilf(W * _Scale);
	int height = (int)ceilf(H * _Scale);
	if (width > Tactical_Screen_Rect().Width || height > Tactical_Screen_Rect().Height || !Ready_Overlay(_BayGadget, width, height)) {
		return;
	}
	int const x = prematch ? Tactical_Screen_Rect().X + (Tactical_Screen_Rect().Width - width) / 2 : Tactical_Screen_Rect().X + (int)(16.0f * _Scale);
	int const y = Tactical_Screen_Rect().Y + (Tactical_Screen_Rect().Height - height) / 2;
	_BayBox = Rect(x, y, width, height);

	// Hit areas first, so the hover is known before anything is drawn.
	_BayHits.clear();
	if (!prematch) Bay_Hit_Add(W - headh, 0.0f, headh, headh, BAY_HIT_CLOSE);
	static int const buttons[5] = {BAY_HIT_HOLD, BAY_HIT_AUTO, BAY_HIT_LZ, BAY_HIT_REPEAT, BAY_HIT_CLEAR};
	for (int index = 0; index < 5; index++) {
		Bay_Hit_Add(colx + (index % 3) * (btnw + 12.0f), bodyy + (index / 3) * (btnh + 12.0f), btnw, btnh, buttons[index]);
	}
	for (int preset = 0; preset < presets; preset++) {
		Bay_Hit_Add(colx + (preset % 4) * (chipw + 10.0f), presety + 28.0f + (preset / 4) * (chiph + 10.0f), chipw, chiph, BAY_HIT_PRESET + preset);
	}
	for (int ship = 0; ship < 2; ship++) {
		float const top = shipy + ship * (shiph + 12.0f);
		for (int slot = 0; slot < HUD_BAY_SLOTS; slot++) {
			Bay_Hit_Add(pad + slot * (slotw + 8.0f), top + 44.0f, slotw, sloth, BAY_HIT_SLOT + ship * HUD_BAY_SLOTS + slot);
		}
		Bay_Hit_Add(pad, top, W - 2.0f * pad, shiph, BAY_HIT_SHIP + ship);
	}
	for (int row = 0; row < _BayRows; row++) {
		for (int column = 0; column < HUD_BAY_COLUMNS; column++) {
			int const index = (_BayScroll + row) * HUD_BAY_COLUMNS + column;
			if (index >= _BayCount) break;
			Bay_Hit_Add(pad + column * (cellw + 10.0f), gridy + row * (cellh + 10.0f), cellw, cellh, BAY_HIT_CARGO + index);
		}
	}
	float const launchw = 400.0f;
	Bay_Hit_Add(W - pad - launchw, footy + 12.0f, launchw, footh - 24.0f, BAY_HIT_LAUNCH);

	Point2D const mouse = Hud_Pointer();
	int const hover = Bay_Hit(mouse);

	// What it shows, for the redraw key.
	DropBayShipType cargo[2]{};
	DropBayShipType last[2]{};
	bool anylast = false;
	for (int ship = 0; ship < 2; ship++) {
		GameModes::Drop_Bay_Ship(PlayerPtr, ship, cargo[ship]);
		GameModes::Drop_Last_Ship(PlayerPtr, ship, last[ship]);
		anylast = anylast || last[ship].Count > 0;
	}
	std::vector<DropCargoInfoType> entries((size_t)_BayCount);
	std::vector<int> refuse((size_t)_BayCount);
	for (int index = 0; index < _BayCount; index++) {
		GameModes::Drop_Catalog_Entry(index, entries[index]);
		refuse[index] = GameModes::Drop_Can_Load(PlayerPtr, _BayShip, entries[index].Type);
	}
	int const money = PlayerPtr->Available_Money();
	std::string const setkey = Command_Key(Find_Command("SetDropZone"));
	std::string const baykey = Command_Key(Find_Command("DropshipBay"));
	bool const placing = Drop_LZ_Is_Placing();
	bool const launched = status.Ready || _BayReadySent;
	int const lockleft = status.Locked ? status.SecondsLeft : -1;

	unsigned long long hash = 1469598103934665603ULL;
	hash = Hash_Add(hash, (unsigned)width);
	hash = Hash_Add(hash, (unsigned)height);
	hash = Hash_Add(hash, Accent());
	hash = Hash_Add(hash, (unsigned)(hover + 3));
	hash = Hash_Add(hash, (unsigned)(_BayShip | (_BayCursor << 2) | (_BayScroll << 10) | (_BayFocus ? 1 << 20 : 0)));
	hash = Hash_Add(hash, (unsigned)money);
	hash = Hash_Add(hash, (unsigned)(status.NextWave * 1000 + status.SecondsLeft));
	hash = Hash_Add(hash, (unsigned)(status.PrematchSecondsLeft + 1));
	hash = Hash_Add(hash, (unsigned)(status.Ships | status.Tier << 4 | status.Bays << 8 | status.ZonesHeld << 16));
	hash = Hash_Add(hash, (status.Hold ? 1u : 0u) | (status.Auto ? 2u : 0u) | (status.Locked ? 4u : 0u) | (status.Waiting ? 8u : 0u) | (status.NoBay ? 16u : 0u)
		| (status.Forward ? 32u : 0u) | (launched ? 64u : 0u) | (placing ? 128u : 0u) | (anylast ? 256u : 0u) | (prematch ? 512u : 0u));
	for (int ship = 0; ship < 2; ship++) {
		for (int slot = 0; slot < cargo[ship].Count; slot++) {
			hash = Hash_Add(hash, (unsigned long long)(uintptr_t)cargo[ship].Types[slot]);
		}
		hash = Hash_Add(hash, (unsigned)(cargo[ship].Count + ship * 16));
	}
	for (int index = 0; index < _BayCount; index++) {
		hash = Hash_Add(hash, (unsigned)refuse[index]);
	}
	hash = Hash_Text(hash, setkey.c_str());
	hash = Hash_Text(hash, baykey.c_str());
	if (_BayGadget.Image != _BayImage) {
		_BayImage = _BayGadget.Image;
		_BayKey = 0;
	}

	if (hash != _BayKey) {
		_BayKey = hash;
		unsigned const accent = Accent();
		unsigned const accenttext = Accent_Text();
		char text[160];
		char value[48];
		_Over->Set_Transform(_Scale, 0.0f, 0.0f);
		_Over->Set_Clip(0.0f, 0.0f, W, H);
		_Over->Fill(0.0f, 0.0f, W, H, SHELL_PANEL);

		// Title band.
		_Over->Fill(0.0f, 0.0f, W, headh, accent);
		Draw_Glyph(*_Over, GLYPH_GDI, 16.0f, 10.0f, 44.0f, 4.0f, SHELL_BLACK);
		float const titlew = _Over->Measure("DROPSHIP BAY", SHELL_FONT_DISPLAY, 34.0f);
		_Over->Text(72.0f, 12.0f, "DROPSHIP BAY", SHELL_FONT_DISPLAY, 34.0f, SHELL_BLACK, SHELL_ALIGN_LEFT, 0.06f);
		sprintf(text, "WAVE %d " SHELL_DOT " TIER %d " SHELL_DOT " %d SHIP%s " SHELL_DOT " %dT EACH", status.NextWave, status.Tier, status.Ships, status.Ships == 1 ? "" : "S", status.Capacity);
		float const headright = prematch ? W - pad : W - headh - 12.0f;
		float const headroom = headright - (72.0f + titlew + 32.0f);
		Bay_Text(headright, 18.0f, headroom, text, SHELL_FONT_MONO, 24.0f, SHELL_BLACK, SHELL_ALIGN_RIGHT);
		if (!prematch) {
			bool const over = hover == BAY_HIT_CLOSE;
			_Over->Fill(W - headh, 0.0f, headh, headh, over ? SHELL_BLACK : accent);
			unsigned const cross = over ? accent : SHELL_BLACK;
			_Over->Line(W - headh + 20.0f, 20.0f, W - 20.0f, headh - 20.0f, 4.0f, cross);
			_Over->Line(W - 20.0f, 20.0f, W - headh + 20.0f, headh - 20.0f, 4.0f, cross);
		}

		// State band: what the wave is waiting for, and the credits.
		_Over->Fill(0.0f, headh, W, stateh, SHELL_PANEL2);
		unsigned ink = SHELL_WHITE;
		if (prematch && !launched) {
			if (status.PrematchSecondsLeft >= 0) {
				sprintf(text, "PRE-LAUNCH " SHELL_DOT " BUY YOUR FIRST WAVE " SHELL_DOT " AUTO LAUNCH %d:%02d", status.PrematchSecondsLeft / 60, status.PrematchSecondsLeft % 60);
			} else {
				strcpy(text, "PRE-LAUNCH " SHELL_DOT " BUY YOUR FIRST WAVE, THEN LAUNCH");
			}
			ink = accenttext;
		} else if (prematch) {
			if (status.PrematchSecondsLeft >= 0) {
				sprintf(text, "LAUNCHED " SHELL_DOT " WAITING FOR THE OTHER PLAYERS %d:%02d", status.PrematchSecondsLeft / 60, status.PrematchSecondsLeft % 60);
			} else {
				strcpy(text, "LAUNCHED " SHELL_DOT " WAITING FOR THE OTHER PLAYERS");
			}
			ink = SHELL_GREEN;
		} else if (status.Waiting && status.NoBay) {
			strcpy(text, "NO BAY " SHELL_DOT " HOLD A DROP ZONE TO LAND LIGHT WAVES");
			ink = SHELL_RED;
		} else if (status.Hold) {
			strcpy(text, status.SecondsLeft <= 0 ? "WAVE READY " SHELL_DOT " HOLDING AT THE BAY" : "HOLDING " SHELL_DOT " THE WAVE WAITS AT THE BAY");
			ink = SHELL_AMBER;
		} else if (status.Waiting && !status.Loaded && !status.Auto) {
			strcpy(text, "BAY EMPTY " SHELL_DOT " LOAD UNITS TO LAUNCH");
			ink = SHELL_AMBER;
		} else if (status.Waiting) {
			strcpy(text, "WAVE READY " SHELL_DOT " NEEDS CREDITS");
			ink = SHELL_AMBER;
		} else if (lockleft >= 0) {
			sprintf(text, "MANIFEST LOCKED " SHELL_DOT " LAUNCH IN 0:%02d", lockleft);
			ink = SHELL_AMBER;
		} else if (status.SecondsLeft <= 0) {
			strcpy(text, "LAUNCHING");
			ink = SHELL_GREEN;
		} else {
			sprintf(text, "NEXT DROP %d:%02d " SHELL_DOT " %s", status.SecondsLeft / 60, status.SecondsLeft % 60, status.Loaded ? "YOUR CARGO FLIES" : (status.Auto ? "STANDARD MANIFEST FLIES" : "BAY EMPTY: NOTHING FLIES"));
		}
		Bay_Credits(value, money, " CR");
		float const valuew = _Over->Measure(value, SHELL_FONT_MONO, 26.0f);
		_Over->Text(W - pad, headh + 11.0f, value, SHELL_FONT_MONO, 26.0f, accenttext, SHELL_ALIGN_RIGHT);
		Bay_Text(pad, headh + 13.0f, W - 2.0f * pad - valuew - 24.0f, text, SHELL_FONT_MONO, 24.0f, ink);

		// The picture box: the orbital station, with the landing zone readout.
		Rect picture;
		Bay_Picture(pad, bodyy, artw, arth, W, H, status, true, picture);

		// Switches.
		static char const * const labels[5] = {"HOLD WAVE", "STANDARD WAVES", "SET LANDING ZONE", "REPEAT LAST", "EMPTY THIS SHIP"};
		char const * keys[5] = {"H", "A", setkey.c_str(), "R", "C"};
		bool const states[5] = {status.Hold, status.Auto, placing || status.Forward, false, false};
		bool const enabled[5] = {true, true, true, anylast && !status.Locked, cargo[_BayShip].Count > 0 && !status.Locked};
		for (int index = 0; index < 5; index++) {
			Bay_Button(colx + (index % 3) * (btnw + 12.0f), bodyy + (index / 3) * (btnh + 12.0f), btnw, btnh, labels[index], keys[index], states[index], enabled[index], hover == buttons[index], buttons[index]);
		}

		// Presets.
		sprintf(text, "PRESETS INTO SHIP %d " SHELL_DOT " KEYS 1-%d", _BayShip + 1, presets);
		Bay_Text(colx, presety, colw, text, SHELL_FONT_MONO, 18.0f, SHELL_MUTED);
		for (int preset = 0; preset < presets; preset++) {
			float const px = colx + (preset % 4) * (chipw + 10.0f);
			float const py = presety + 28.0f + (preset / 4) * (chiph + 10.0f);
			bool const over = hover == BAY_HIT_PRESET + preset;
			_Over->Fill(px, py, chipw, chiph, over ? SHELL_PANEL2 : SHELL_PANEL);
			_Over->Frame(px, py, chipw, chiph, 2.0f, over ? accent : SHELL_RULE);
			sprintf(text, "%d %s", preset + 1, GameModes::Drop_Preset_Name(preset));
			Bay_Text(px + 10.0f, py + 10.0f, chipw - 20.0f, text, SHELL_FONT_MONO, 18.0f, status.Locked ? SHELL_RULE2 : SHELL_SOFT);
		}

		// One card per ship.
		for (int ship = 0; ship < 2; ship++) {
			float const top = shipy + ship * (shiph + 12.0f);
			bool const chosen = ship == _BayShip;
			bool const flies = ship < status.Ships || (status.Ships == 1 && cargo[0].Count == 0 && ship == 1);
			_Over->Fill(pad, top, W - 2.0f * pad, shiph, SHELL_PANEL);
			sprintf(text, "SHIP %d", ship + 1);
			_Over->Text(pad + 14.0f, top + 8.0f, text, SHELL_FONT_DISPLAY, 24.0f, chosen ? accenttext : SHELL_WHITE, SHELL_ALIGN_LEFT, 0.06f);
			// A pip per ton of the ship's capacity.
			float const pipx = pad + 140.0f;
			int const pips = std::clamp(status.Capacity, 1, 16);
			for (int pip = 0; pip < pips; pip++) {
				_Over->Fill(pipx + pip * 20.0f, top + 14.0f, 14.0f, 16.0f, pip < cargo[ship].Tons ? accent : SHELL_RULE);
			}
			Bay_Credits(value, cargo[ship].Cost, " CR");
			sprintf(text, "%d/%dT " SHELL_DOT " %d/8 SEATS " SHELL_DOT " %s", cargo[ship].Tons, status.Capacity, cargo[ship].Count, value);
			float const statex = pipx + pips * 20.0f + 16.0f;
			char const * flight = cargo[ship].Count == 0 ? (status.Auto && !status.Loaded && ship < status.Ships ? "EMPTY: STANDARD CARGO" : "EMPTY")
				: (flies ? "FLIES NEXT WAVE" : "WAITS FOR A SECOND SHIP");
			float const flightw = std::min(_Over->Measure(flight, SHELL_FONT_MONO, 18.0f), 300.0f);
			Bay_Text(statex, top + 12.0f, W - pad - 14.0f - flightw - 16.0f - statex, text, SHELL_FONT_MONO, 20.0f, SHELL_SOFT);
			Bay_Text(W - pad - 14.0f, top + 13.0f, 300.0f, flight, SHELL_FONT_MONO, 18.0f, flies ? SHELL_MUTED : SHELL_AMBER, SHELL_ALIGN_RIGHT);
			for (int slot = 0; slot < HUD_BAY_SLOTS; slot++) {
				float const sx = pad + slot * (slotw + 8.0f);
				float const sy = top + 44.0f;
				bool const filled = slot < cargo[ship].Count;
				bool const over = filled && hover == BAY_HIT_SLOT + ship * HUD_BAY_SLOTS + slot;
				_Over->Fill(sx, sy, slotw, sloth, SHELL_PANEL2);
				if (filled) {
					HudCameoStruct const * cameo = Fetch_Cameo(Cameo_Stem_For_Player(cargo[ship].Types[slot]).c_str(), Sidebar_Cameo_For_Player(cargo[ship].Types[slot]));
					if (cameo != nullptr) {
						float const ch = sloth - 12.0f;
						float const cw = std::min(slotw - 12.0f, ch * cameo->Width / std::max(1, cameo->Height));
						Draw_Cameo(*_Over, *cameo, false, sx + (slotw - cw) / 2.0f, sy + 6.0f, cw, ch);
					}
				} else {
					sprintf(text, "%d", slot + 1);
					_Over->Text(sx + slotw / 2.0f, sy + sloth / 2.0f - 14.0f, text, SHELL_FONT_MONO, 22.0f, SHELL_RULE2, SHELL_ALIGN_CENTER);
				}
				_Over->Frame(sx, sy, slotw, sloth, over ? 3.0f : 2.0f, over ? SHELL_RED : SHELL_RULE);
			}
			_Over->Frame(pad, top, W - 2.0f * pad, shiph, chosen ? 3.0f : 2.0f, chosen ? accent : SHELL_RULE2);
		}

		// The catalog.
		sprintf(text, "CARGO " SHELL_DOT " CLICK OR ENTER LOADS SHIP %d " SHELL_DOT " CLICK A SEAT TO UNLOAD IT", _BayShip + 1);
		Bay_Text(pad, caty + 6.0f, W - 2.0f * pad, text, SHELL_FONT_MONO, 20.0f, SHELL_MUTED);
		for (int row = 0; row < _BayRows; row++) {
			for (int column = 0; column < HUD_BAY_COLUMNS; column++) {
				int const index = (_BayScroll + row) * HUD_BAY_COLUMNS + column;
				if (index >= _BayCount) break;
				DropCargoInfoType const & entry = entries[index];
				int const why = refuse[index];
				float const cx = pad + column * (cellw + 10.0f);
				float const cy = gridy + row * (cellh + 10.0f);
				bool const over = hover == BAY_HIT_CARGO + index;
				bool const cursor = _BayFocus && index == _BayCursor;
				bool const usable = why == DROP_REFUSE_NONE;
				bool const later = why == DROP_REFUSE_TIER || why == DROP_REFUSE_TECH || why == DROP_REFUSE_LIMIT;
				_Over->Fill(cx, cy, cellw, cellh, over ? SHELL_PANEL2 : SHELL_PANEL);
				HudCameoStruct const * cameo = Fetch_Cameo(Cameo_Stem_For_Player(entry.Type).c_str(), Sidebar_Cameo_For_Player(entry.Type));
				float const ch = 96.0f;
				if (cameo != nullptr) {
					float const cw = std::min(cellw - 16.0f, ch * cameo->Width / std::max(1, cameo->Height));
					Draw_Cameo(*_Over, *cameo, later, cx + (cellw - cw) / 2.0f, cy + 8.0f, cw, ch);
				} else {
					strcpy(text, entry.Type->Full_Name());
					Upper(text);
					Bay_Text(cx + cellw / 2.0f, cy + 40.0f, cellw - 16.0f, text, SHELL_FONT_BODY_BOLD, 20.0f, later ? SHELL_RULE2 : SHELL_WHITE, SHELL_ALIGN_CENTER);
				}
				if (why == DROP_REFUSE_TIER) {
					sprintf(text, "WAVE %d", entry.Tier);
				} else if (why == DROP_REFUSE_TECH) {
					strcpy(text, "TECH");
				} else if (why == DROP_REFUSE_LIMIT) {
					strcpy(text, "LIMIT");
				} else {
					text[0] = '\0';
				}
				if (text[0] != '\0') {
					float const tagw = _Over->Measure(text, SHELL_FONT_MONO, 18.0f) + 14.0f;
					_Over->Fill(cx + cellw - tagw - 6.0f, cy + 6.0f, tagw, 28.0f, why == DROP_REFUSE_TIER ? accent : SHELL_RED);
					_Over->Text(cx + cellw - 6.0f - tagw / 2.0f, cy + 9.0f, text, SHELL_FONT_MONO, 18.0f, SHELL_BLACK, SHELL_ALIGN_CENTER);
				}
				Bay_Credits(value, entry.Type->Cost_Of(PlayerPtr), "");
				Bay_Text(cx + 10.0f, cy + ch + 20.0f, cellw * 0.6f - 10.0f, value, SHELL_FONT_MONO, 22.0f, why == DROP_REFUSE_MONEY ? SHELL_RED : (later ? SHELL_RULE2 : SHELL_WHITE));
				sprintf(text, "%dT", entry.Tons);
				Bay_Text(cx + cellw - 10.0f, cy + ch + 20.0f, cellw * 0.4f - 10.0f, text, SHELL_FONT_MONO, 22.0f, (why == DROP_REFUSE_WEIGHT || why == DROP_REFUSE_SEATS) ? SHELL_RED : accenttext, SHELL_ALIGN_RIGHT);
				_Over->Frame(cx, cy, cellw, cellh, (over || cursor) ? 3.0f : 2.0f, (over || cursor) ? (usable ? accent : SHELL_RED) : SHELL_RULE);
			}
		}
		if (allrows > _BayRows) {
			float const trackh = _BayRows * (cellh + 10.0f) - 10.0f;
			float const thumbh = std::max(24.0f, trackh * _BayRows / allrows);
			float const thumby = gridy + (trackh - thumbh) * _BayScroll / std::max(1, allrows - _BayRows);
			_Over->Fill(W - 10.0f, thumby, 5.0f, thumbh, SHELL_MUTED);
		}

		// The line about what the mouse, or else the keys, are on.
		_Over->Fill(pad, infoy, W - 2.0f * pad, infoh, SHELL_PANEL2);
		int const subject = hover >= 0 ? hover : (_BayFocus ? BAY_HIT_CARGO + _BayCursor : -1);
		text[0] = '\0';
		unsigned infoink = SHELL_SOFT;
		if (subject >= BAY_HIT_CARGO && subject < BAY_HIT_CARGO + _BayCount) {
			DropCargoInfoType const & entry = entries[subject - BAY_HIT_CARGO];
			int const why = refuse[subject - BAY_HIT_CARGO];
			char name[64];
			snprintf(name, sizeof(name), "%s", entry.Type->Full_Name());
			Upper(name);
			Bay_Credits(value, entry.Type->Cost_Of(PlayerPtr), " CR");
			char limit[24] = "";
			if (entry.MaxAlive > 0) sprintf(limit, " " SHELL_DOT " %d AT A TIME", entry.MaxAlive);
			snprintf(text, sizeof(text), "%s " SHELL_DOT " %d TONS " SHELL_DOT " %s " SHELL_DOT " FROM WAVE %d%s%s%s", name, entry.Tons, value, entry.Tier, limit,
				why == DROP_REFUSE_NONE ? "" : " " SHELL_DOT " ", Bay_Refusal(why));
			infoink = why == DROP_REFUSE_NONE ? SHELL_WHITE : SHELL_AMBER;
		} else if (subject >= BAY_HIT_SLOT && subject < BAY_HIT_SLOT + 2 * HUD_BAY_SLOTS) {
			int const ship = (subject - BAY_HIT_SLOT) / HUD_BAY_SLOTS;
			int const slot = (subject - BAY_HIT_SLOT) % HUD_BAY_SLOTS;
			if (slot < cargo[ship].Count) {
				char name[64];
				snprintf(name, sizeof(name), "%s", cargo[ship].Types[slot]->Full_Name());
				Upper(name);
				snprintf(text, sizeof(text), "CLICK TO UNLOAD %s FROM SHIP %d FOR A FULL REFUND", name, ship + 1);
			}
		} else if (subject >= BAY_HIT_PRESET && subject < BAY_HIT_PRESET + presets) {
			snprintf(text, sizeof(text), "EMPTY SHIP %d AND LOAD %s (WHAT FITS, IS ALLOWED AND IS AFFORDABLE)", _BayShip + 1, GameModes::Drop_Preset_Name(subject - BAY_HIT_PRESET));
		} else if (subject == BAY_HIT_HOLD) {
			strcpy(text, "KEEP THE WAVE AT THE BAY WHEN IT IS DUE, TO SAVE UP FOR A BIGGER ONE");
		} else if (subject == BAY_HIT_AUTO) {
			strcpy(text, "WITH AN EMPTY BAY, SEND THE WAVE'S STANDARD CARGO, PAID ON LAUNCH");
		} else if (subject == BAY_HIT_LZ) {
			strcpy(text, "THEN CLICK EXPLORED OPEN GROUND, 6 CELLS FROM ENEMY BAYS; CLICK YOUR BAY TO RESET");
		} else if (subject == BAY_HIT_REPEAT) {
			strcpy(text, "BUY AGAIN WHAT YOUR SHIPS FLEW LAST WAVE");
		} else if (subject == BAY_HIT_CLEAR) {
			sprintf(text, "UNLOAD SHIP %d FOR A FULL REFUND (RIGHT-CLICK: BOTH SHIPS)", _BayShip + 1);
		} else if (subject >= BAY_HIT_SHIP && subject < BAY_HIT_SHIP + 2) {
			sprintf(text, "LOAD INTO SHIP %d (TAB SWITCHES SHIPS)", subject - BAY_HIT_SHIP + 1);
		} else if (subject == BAY_HIT_LAUNCH) {
			strcpy(text, prematch ? "LAUNCH YOUR FIRST WAVE (UNBOUGHT, THE STANDARD CARGO FLIES IF SWITCHED ON)" : "CLOSE THE BAY; THE WAVES KEEP COMING");
		}
		if (text[0] == '\0') {
			strcpy(text, _BayFocus ? "ARROWS MOVE " SHELL_DOT " ENTER LOADS " SHELL_DOT " TAB SHIP " SHELL_DOT " DEL UNLOADS " SHELL_DOT " CLICK THE MAP TO GIVE THE KEYS BACK"
				: "CLICK THE BAY TO USE ITS KEYS");
			infoink = SHELL_MUTED;
		}
		Bay_Text(pad + 14.0f, infoy + 14.0f, W - 2.0f * pad - 28.0f, text, SHELL_FONT_MONO, 20.0f, infoink);

		// Footer: totals and the launch or close button.
		Bay_Credits(value, cargo[0].Cost + cargo[1].Cost, " CR");
		sprintf(text, "BOUGHT %s " SHELL_DOT " %dT ABOARD", value, cargo[0].Tons + cargo[1].Tons);
		Bay_Text(pad, footy + 26.0f, W - 3.0f * pad - launchw, text, SHELL_FONT_MONO, 22.0f, SHELL_SOFT);
		{
			float const bx = W - pad - launchw;
			float const by = footy + 12.0f;
			float const bh = footh - 24.0f;
			bool const over = hover == BAY_HIT_LAUNCH;
			bool const can = !prematch || !launched;
			unsigned fill = SHELL_PANEL2;
			if (prematch) {
				fill = can ? (over ? SHELL_WHITE : SHELL_GREEN) : SHELL_PANEL2;
			} else if (over) {
				fill = SHELL_PANEL2;
			}
			_Over->Fill(bx, by, launchw, bh, fill);
			_Over->Frame(bx, by, launchw, bh, 2.0f, prematch && can ? SHELL_GREEN : (over ? accent : SHELL_RULE2));
			if (prematch) {
				strcpy(text, launched ? "LAUNCHED" : "LAUNCH WAVE 1  [G]");
			} else if (!baykey.empty()) {
				snprintf(text, sizeof(text), "CLOSE  [%s]", baykey.c_str());
			} else {
				strcpy(text, "CLOSE");
			}
			Bay_Text(bx + launchw / 2.0f, by + (bh - 28.0f * 1.3f) / 2.0f, launchw - 24.0f, text, SHELL_FONT_DISPLAY, 28.0f, prematch && can ? SHELL_BLACK : SHELL_WHITE, SHELL_ALIGN_CENTER);
		}

		_Over->Frame(0.0f, 0.0f, W, H, 3.0f, _BayFocus ? accent : SHELL_RULE2);
		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, width, height, *_BayGadget.Image, 0, 0);
	} else if (Bay_Photo_Ready()) {
		// Only the picture box moves while the rest of the panel stands still.
		Rect picture;
		_Over->Set_Transform(_Scale, 0.0f, 0.0f);
		if (Bay_Picture(pad, bodyy, artw, arth, W, H, status, false, picture)) {
			_Over->Clear_Clip();
			_Over->Sync();
			Copy_Canvas(*_Over, picture.X, picture.Y, picture.Width, picture.Height, *_BayGadget.Image, picture.X, picture.Y);
		}
	}

	_BayGadget.X = x;
	_BayGadget.Y = y;
	_BayGadget.Width = width;
	_BayGadget.Height = height;
	_BayGadget.IsArmed = true;
}


/// <summary>
/// Keeps the dropship bay: the pre-match bay until the first wave launches, then the drawer
/// or its tab. Nothing in a match that is not Orbital Drop, for observers, or in a playback.
/// </summary>
void Update_Bay(void)
{
	_BayGadget.Width = 0;
	_BayGadget.Height = 0;
	_BayBox = Rect(0, 0, 0, 0);
	_BayHits.clear();
	DropStatusType status{};
	bool const live = GameActive && ScenarioActive && !Debug_Map && PlayerPtr != NULL && !PlayerPtr->IsObserver && !PlayerPtr->IsDefeated && CompositeSurface != NULL
		&& _IsLaidOut && !Session.Play && GameModes::Is_Drop_Active() && GameModes::Drop_Status(PlayerPtr, status);
	if (!live) {
		_BayIsOpen = false;
		_BayFocus = false;
		_BayWasPrematch = false;
		_BayReadySent = false;
		_BayKey = 0;
		return;
	}
	if (_BayWasPrematch && !status.Prematch) {
		_BayIsOpen = false;
		_BayFocus = false;
	}
	if (status.Prematch && !_BayWasPrematch) {
		_BayFocus = true;
		_BayShip = 0;
		_BayCursor = 0;
		_BayScroll = 0;
	}
	_BayWasPrematch = status.Prematch;
	if (!status.Prematch || status.Ready) {
		_BayReadySent = false;
	}
	if (status.Prematch || _BayIsOpen) {
		Bay_Panel(status);
		// A pre-match bay that stays undrawable (no room for it) must not hold the first wave back.
		static int undrawn = 0;
		undrawn = (status.Prematch && _BayBox.Width <= 0) ? undrawn + 1 : 0;
		if (undrawn >= 120 && !status.Ready && !_BayReadySent) {
			Bay_Send(DROP_OP_READY, 0, 0, nullptr);
			_BayReadySent = true;
		}
	} else {
		_BayFocus = false;
		Bay_Tab(status);
	}
}


/// <summary>
/// Keeps the end-of-game banner, dressed like the debrief's: a win is a block of the side's
/// colour with black text and the black emblem; a loss is a dark block with the text in
/// the side's colour and the ordinary emblem. It is drawn once.
/// </summary>
void Update_Banner(void)
{
	_BannerGadget.Width = 0;
	_BannerGadget.Height = 0;
	if (!_BannerIsOn || !GameActive || Debug_Map || CompositeSurface == NULL) {
		return;
	}
	float const boxw = 1700.0f;
	float const boxh = 300.0f;
	int width = (int)ceilf(boxw * _Scale);
	int height = (int)ceilf(boxh * _Scale);
	if (width > Tactical_Screen_Rect().Width || height > Tactical_Screen_Rect().Height || !Ready_Overlay(_BannerGadget, width, height)) {
		return;
	}
	if (!_BannerIsDrawn) {
		_BannerIsDrawn = true;
		HouseClass const * resulthouse = (_BannerIsResult && _BannerWinner >= 0 && _BannerWinner < Houses.Count()) ? Houses[_BannerWinner] : NULL;
		bool nod = _BannerIsResult ? House_Is_Nod(resulthouse) : Player_Is_Nod();
		unsigned accent = _BannerIsResult ? (resulthouse != NULL ? Accent_For(resulthouse) : SHELL_SOFT) : Accent();
		_Over->Set_Transform(_Scale, 0.0f, 0.0f);
		_Over->Set_Clip(0.0f, 0.0f, boxw, boxh);
		_Over->Fill(0.0f, 0.0f, boxw, boxh, _BannerIsWon ? accent : SHELL_PANEL2);
		if (!_BannerIsWon) {
			_Over->Frame(0.0f, 0.0f, boxw, boxh, 2.0f, SHELL_RULE);
			_Over->Fill(0.0f, 0.0f, 12.0f, boxh, accent);
		}
		char const * emblem = _BannerIsWon ? (nod ? "NOD_BLACK.PNG" : "GDI_BLACK.PNG") : (nod ? "NOD.PNG" : "GDI.PNG");
		int logow = 0;
		int logoh = 0;
		float logo = 0.0f;
		if (!Shell_Image_Size(emblem, logow, logoh) || logow <= 0) {
			emblem = nod ? "NOD.PNG" : "GDI.PNG";
		}
		if ((resulthouse != NULL || !_BannerIsResult) && Shell_Image_Size(emblem, logow, logoh) && logow > 0 && logoh > 0) {
			float box = boxh - 64.0f;
			float scale = std::min(box / logow, box / logoh);
			logo = logow * scale + 40.0f;
			// The black emblem of a win stays black; the coloured one takes the colour of the house it speaks for.
			uint32_t const tint = _BannerIsWon ? LogoColor::NO_TINT : Logo_Tint(_BannerIsResult ? resulthouse : PlayerPtr);
			_Over->Draw_Image(emblem, boxw - 40.0f - logow * scale, (boxh - logoh * scale) / 2.0f, logow * scale, logoh * scale, _BannerIsWon ? 255 : 150, tint);
		}
		float room = boxw - 96.0f - logo;
		_Over->Text(48.0f, 40.0f, _BannerIsResult ? "BATTLE CONTROL  -  MATCH RESULT" : (nod ? "CABAL  -  BATTLE CONTROL" : "EVA  -  BATTLE CONTROL"), SHELL_FONT_MONO, 24.0f, _BannerIsWon ? SHELL_BLACK : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.16f);
		char text[96];
		strncpy(text, _BannerText, sizeof(text) - 1);
		text[sizeof(text) - 1] = '\0';
		Upper(text);
		float size = Fit_Size(*_Over, text, SHELL_FONT_DISPLAY, 88.0f, 28.0f, room, 0.06f);
		_Over->Text(48.0f, 100.0f + (88.0f - size) * 0.6f, text, SHELL_FONT_DISPLAY, size, _BannerIsWon ? SHELL_BLACK : (_BannerIsResult ? SHELL_WHITE : Accent_Text()), SHELL_ALIGN_LEFT, 0.06f);
		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, width, height, *_BannerGadget.Image, 0, 0);
	}
	_BannerGadget.X = Tactical_Screen_Rect().X + (Tactical_Screen_Rect().Width - width) / 2;
	_BannerGadget.Y = Tactical_Screen_Rect().Y + (Tactical_Screen_Rect().Height - height) * 2 / 5;
	_BannerGadget.Width = width;
	_BannerGadget.Height = height;
	_BannerGadget.IsArmed = true;
}


/// <summary>
/// Makes sure the shared scratch canvas exists and can measure text. A canvas that has never
/// been sized measures every string as nothing, which once cut a label down to its first letter.
/// </summary>
bool Over_Ready(void)
{
	if (_Over == nullptr) {
		_Over = new ShellCanvasClass;
	}
	if (_Over->Get_Width() <= 0 || _Over->Get_Height() <= 0) {
		return(_Over->Resize(256, 128));
	}
	return(true);
}


/// <summary>
/// Breaks a line of text into as many lines as it needs to fit a width.
/// </summary>
void Wrap_Text(ShellCanvasClass & canvas, std::string const & text, ShellFontType font, float size, float width, std::vector<std::string> & out)
{
	std::string line;
	size_t at = 0;
	while (at <= text.size()) {
		size_t space = text.find(' ', at);
		std::string word = text.substr(at, space == std::string::npos ? std::string::npos : space - at);
		std::string trial = line.empty() ? word : line + " " + word;
		if (!line.empty() && canvas.Measure(trial.c_str(), font, size) > width) {
			out.push_back(line);
			line = word;
		} else {
			line = trial;
		}
		if (space == std::string::npos) break;
		at = space + 1;
	}
	out.push_back(line);
}


/// <summary>
/// Keeps the message log panel: a scrolling list, newest at the bottom, of every message
/// and chat line of the game with the game time it came at. The game runs on underneath.
/// It is drawn again only when the log, the scroll position or the colours change.
/// </summary>
void Update_Log(void)
{
	_LogGadget.Width = 0;
	_LogGadget.Height = 0;
	_LogClick.Width = 0;
	_LogClick.Height = 0;
	_LogBox = Rect(0, 0, 0, 0);
	if (!_LogIsOn || !GameActive || Debug_Map || CompositeSurface == NULL) {
		_LogKey = 0;
		return;
	}
	float boxw = std::min(1500.0f, Tactical_Screen_Rect().Width / _Scale - 80.0f);
	float boxh = std::min(900.0f, Tactical_Screen_Rect().Height / _Scale - 160.0f);
	if (boxw < 400.0f || boxh < 240.0f) {
		return;
	}
	int width = (int)ceilf(boxw * _Scale);
	int height = (int)ceilf(boxh * _Scale);
	if (!Ready_Overlay(_LogGadget, width, height)) {
		return;
	}

	bool network = (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET);
	bool canspeak = !Session.Play;
	bool caret = ((timeGetTime() / 500) & 1) == 0;
	unsigned long long key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(1469598103934665603ULL, (unsigned)_Log.size()), (unsigned)_LogScroll), Accent()), (unsigned)width);
	key = Hash_Text(key, _LogEdit.c_str());
	key = Hash_Add(key, (unsigned)(_LogScope + (caret ? 2 : 0) + (Options.ShowKeyHints ? 4 : 0) + (network ? 8 : 0) + (canspeak ? 16 : 0)));
	if (key != _LogKey) {
		_LogKey = key;
		float const entryh = 76.0f;
		float const headh = 64.0f;
		float const rowh = 36.0f;
		float const size = 24.0f;
		float const textx = 180.0f;
		struct RowStruct { std::string Time; std::string Text; };
		std::vector<RowStruct> rows;
		std::vector<std::string> lines;
		for (HudLogStruct const & entry : _Log) {
			lines.clear();
			Wrap_Text(*_Over, entry.Text, SHELL_FONT_BODY, size, boxw - textx - 28.0f, lines);
			char clock[24];
			Format_Clock(clock, entry.Seconds, "T+");
			for (size_t index = 0; index < lines.size(); index++) {
				rows.push_back({index == 0 ? std::string(clock) : std::string(), lines[index]});
			}
		}
		_LogRows = (int)rows.size();
		_LogVisible = std::max(1, (int)((boxh - headh - entryh - 16.0f) / rowh));
		_LogScroll = std::clamp(_LogScroll, 0, std::max(0, _LogRows - _LogVisible));
		int first = std::max(0, _LogRows - _LogVisible - _LogScroll);

		_Over->Set_Transform(_Scale, 0.0f, 0.0f);
		_Over->Set_Clip(0.0f, 0.0f, boxw, boxh);
		_Over->Fill(0.0f, 0.0f, boxw, boxh, SHELL_PANEL);
		_Over->Fill(0.0f, 0.0f, boxw, headh, Accent());
		_Over->Text(24.0f, 14.0f, "CHAT", SHELL_FONT_DISPLAY, 28.0f, SHELL_BLACK, SHELL_ALIGN_LEFT, 0.1f);
		if (Options.ShowKeyHints) {
			char const * hint = "WHEEL / PGUP / PGDN SCROLL  -  ENTER SENDS  -  ESC CLOSES";
			float hintsize = Fit_Size(*_Over, hint, SHELL_FONT_MONO, 20.0f, 10.0f, boxw - 220.0f, 0.06f);
			_Over->Text(boxw - 24.0f, 20.0f, hint, SHELL_FONT_MONO, hintsize, SHELL_BLACK, SHELL_ALIGN_RIGHT, 0.06f);
		}
		if (rows.empty()) {
			_Over->Text(24.0f, headh + 16.0f, "NOTHING HAS BEEN SAID YET", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);
		}
		for (int row = 0; row < _LogVisible && first + row < _LogRows; row++) {
			RowStruct const & entry = rows[(size_t)(first + row)];
			float y = headh + 10.0f + row * rowh;
			if (!entry.Time.empty()) {
				Number(*_Over, 24.0f, y + 2.0f, entry.Time.c_str(), SHELL_FONT_MONO, 20.0f, SHELL_MUTED);
			}
			_Over->Text(textx, y, entry.Text.c_str(), SHELL_FONT_BODY, size, SHELL_WHITE);
		}
		if (_LogRows > _LogVisible) {
			float track = boxh - headh - entryh - 16.0f;
			float thumb = std::max(24.0f, track * _LogVisible / _LogRows);
			float at = (track - thumb) * first / std::max(1, _LogRows - _LogVisible);
			_Over->Fill(boxw - 10.0f, headh + 8.0f, 4.0f, track, SHELL_RULE);
			_Over->Fill(boxw - 10.0f, headh + 8.0f + at, 4.0f, thumb, SHELL_WHITE);
		}

		/*
		**	The entry line: always has focus. A line longer than the box shows its tail.
		*/
		float entryy = boxh - entryh;
		_Over->Fill(0.0f, entryy, boxw, 2.0f, SHELL_RULE2);
		float baseline = entryy + 22.0f;
		if (!canspeak) {
			_Over->Text(24.0f, baseline, "READ ONLY", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);
		} else {
			char const * who = "SAY";
			if (network) {
				who = PlayerPtr->IsObserver ? "TO OBSERVERS" : (_LogScope == 1 ? "TO TEAM" : "TO ALL");
			}
			float whosize = Fit_Size(*_Over, who, SHELL_FONT_MONO, 20.0f, 10.0f, textx - 36.0f, 0.1f);
			_Over->Text(24.0f, baseline + 2.0f, who, SHELL_FONT_MONO, whosize, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);
			std::string shown = _LogEdit;
			float room = boxw - textx - 40.0f;
			while (shown.size() > 1 && _Over->Measure(shown.c_str(), SHELL_FONT_BODY, size) > room) {
				shown.erase(shown.begin());
			}
			if (shown.empty()) {
				_Over->Text(textx, baseline, "TYPE A MESSAGE", SHELL_FONT_BODY, size, SHELL_MUTED);
			} else {
				_Over->Text(textx, baseline, shown.c_str(), SHELL_FONT_BODY, size, SHELL_WHITE);
			}
			if (caret) {
				float cx = textx + (shown.empty() ? 0.0f : _Over->Measure(shown.c_str(), SHELL_FONT_BODY, size)) + 2.0f;
				_Over->Fill(cx, baseline + 2.0f, 2.0f, size, Accent());
			}
		}
		_Over->Frame(0.0f, 0.0f, boxw, boxh, 2.0f, SHELL_RULE2);
		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, width, height, *_LogGadget.Image, 0, 0);
	}
	_LogGadget.X = Tactical_Screen_Rect().X + (Tactical_Screen_Rect().Width - width) / 2;
	_LogGadget.Y = Tactical_Screen_Rect().Y + (Tactical_Screen_Rect().Height - height) / 2;
	_LogGadget.Width = width;
	_LogGadget.Height = height;
	_LogGadget.IsArmed = true;
	_LogBox = Rect(_LogGadget.X, _LogGadget.Y, width, height);
	_LogClick.X = 0;
	_LogClick.Y = 0;
	_LogClick.Width = CompositeSurface->Get_Width();
	_LogClick.Height = CompositeSurface->Get_Height();
}


/// <summary>
/// The chat panel's click handler: a click inside the panel is kept from the map, a click
/// outside it closes the panel.
/// </summary>
bool Log_Click(unsigned flags)
{
	if (!_LogIsOn || Keyboard == NULL) {
		return(false);
	}
	if ((flags & (GadgetClass::LEFTPRESS|GadgetClass::RIGHTPRESS)) != 0) {
		int x = Keyboard->MouseQX;
		int y = Keyboard->MouseQY;
		if (_LogBox.Width <= 0 || x < _LogBox.X || x >= _LogBox.X + _LogBox.Width || y < _LogBox.Y || y >= _LogBox.Y + _LogBox.Height) {
			_LogIsOn = false;
		}
	}
	return(true);
}


/// <summary>
/// What a buildable type or support power is and does, for the body of its build tooltip: the
/// active ruleset's line in BUILDTIP.INI, else the file's shared line, else a line made from the
/// rules (class, primary weapon, armour) when a type is given. Empty when none can be made.
/// </summary>
std::string Build_Description(char const * id, TechnoTypeClass const * type)
{
	static CCINIClass * _ini = nullptr;
	static bool _tried = false;
	if (!_tried) {
		_tried = true;
		CCFileClass file("BUILDTIP.INI");
		if (file.Is_Available()) {
			_ini = new CCINIClass;
			if (!_ini->Load(file, false)) {
				delete _ini;
				_ini = nullptr;
			}
		}
	}
	char line[512];
	line[0] = '\0';
	if (_ini != nullptr && id != NULL && *id != '\0') {
		if (_ini->Get_String(Rulesets::ID(Rulesets::Active()), id, "", line, sizeof(line)) <= 0) {
			_ini->Get_String("Types", id, "", line, sizeof(line));
		}
	}
	if (line[0] != '\0' || type == NULL) {
		return(line);
	}

	std::string made;
	if (type->RTTI == RTTI_BUILDINGTYPE) {
		made = "Structure.";
	} else {
		switch (type->Category) {
			case CATEGORY_SOLDIER:
			case CATEGORY_VIP:			made = "Infantry."; break;
			case CATEGORY_RECON:		made = "Scout vehicle."; break;
			case CATEGORY_AFV:
			case CATEGORY_IFV:			made = "Armoured vehicle."; break;
			case CATEGORY_ARTY:			made = "Long-range artillery."; break;
			case CATEGORY_TRANSPORT:	made = "Transport."; break;
			case CATEGORY_AIRSUPPORT:	made = "Aircraft."; break;
			case CATEGORY_AIRTRANSPORT:	made = "Transport aircraft."; break;
			default:					made = (type->RTTI == RTTI_AIRCRAFTTYPE) ? "Aircraft." : "Support unit."; break;
		}
	}
	WeaponDataStruct const * weapon = type->Get_Weapon(0);
	if (weapon != NULL && weapon->Weapon != NULL && weapon->Weapon->Name() != NULL) {
		made += std::string(" Weapon: ") + weapon->Weapon->Name() + ".";
	} else if (type->RTTI != RTTI_BUILDINGTYPE) {
		made += " Unarmed.";
	}
	if (type->Armor >= 0 && type->Armor < ARMOR_COUNT) {
		made += std::string(" Armour: ") + ArmorName[type->Armor] + ".";
	}
	return(made);
}


/// <summary>
/// Composes the tooltip for the piece under the mouse.
/// </summary>
/// <returns>bool; Is there anything to say about the piece?</returns>
bool Tip_Content(int piece, int part, std::string & title, std::string & key, std::string & stats, std::string & body)
{
	char text[160];
	_TipPlus = 0;
	_TipMinus = 0;
	if (piece >= PIECE_COUNT + HUD_SUPER_HIT) {
		int index = piece - PIECE_COUNT - HUD_SUPER_HIT;
		if (index < 0 || index >= _SuperCount) {
			return(false);
		}
		HudSuperStruct const & entry = _Supers[index];
		title = entry.Name;
		char cmdname[24];
		sprintf(cmdname, "Superweapon%d", index + 1);
		key = (index < 4) ? Command_Key(Find_Command(cmdname)) : std::string();
		if (entry.State == HSUP_HOLD) {
			stats = "ON HOLD";
		} else if (entry.State == HSUP_ACTIVE) {
			char clock[16];
			Format_Clock(clock, entry.Seconds, "");
			stats = std::string("ACTIVE  ") + clock;
		} else if (entry.State == HSUP_FUNDS) {
			stats = "INSUFFICIENT FUNDS";
		} else if (entry.State == HSUP_READY) {
			stats = "READY";
		} else if (entry.State == HSUP_OFFLINE) {
			bool const storm = PlayerPtr != NULL && (unsigned)entry.ID < (unsigned)PlayerPtr->SuperWeapon.Count() && PlayerPtr->SuperWeapon[entry.ID] != NULL && PlayerPtr->SuperWeapon[entry.ID]->Is_Ready() && PlayerPtr->SuperWeapon[entry.ID]->Is_Storm_Bound();
			stats = storm ? "ION STORM" : "OFFLINE";
		} else {
			char clock[16];
			Format_Clock(clock, entry.Seconds, "");
			stats = std::string("CHARGING ") + clock;
		}
		if (entry.Cost > 0) {
			sprintf(text, "  -  COST %d", entry.Cost);
			stats += text;
		}
		if ((unsigned)entry.ID < (unsigned)SuperWeaponTypes.Count()) {
			body = Build_Description(SuperWeaponTypes[entry.ID]->Name(), NULL);
		}
		return(true);
	}
	if (piece >= PIECE_COUNT) {
		int bar = piece - PIECE_COUNT;
		if (bar >= BAR_COUNT && bar < BAR_COUNT + HUD_TEAMS) {
			int team = bar - BAR_COUNT;
			if (_Teams[team].Count <= 0) {
				sprintf(text, "Group %d", team + 1);
				title = text;
				std::string assign = Command_Key(Team_Command("Create", team));
				if (assign.empty()) {
					sprintf(text, "CTRL+%d", team + 1);
					assign = text;
				}
				stats = "EMPTY";
				body = "Select units and press " + assign + " to assign them to this group.";
				return(true);
			}
			sprintf(text, "Team %d", team + 1);
			title = text;
			key = Command_Key(Team_Command("Select", team));
			sprintf(text, "%d %s  -  HEALTH %d%%", _Teams[team].Count, _Teams[team].Count == 1 ? "UNIT" : "UNITS", _Teams[team].Health);
			stats = text;
			std::string assign = Command_Key(Team_Command("Create", team));
			std::string center = Command_Key(Team_Command("Center", team));
			body = "Click to select the team; double-click to select it and centre the view on it.";
			if (!assign.empty()) {
				body += " " + assign + " assigns the selection to this team.";
			}
			if (!center.empty()) {
				body += " " + center + " centres the view on it.";
			}
			return(true);
		}
		if (bar >= BAR_COUNT || bar == BAR_SELECTION) {
			return(false);
		}
		CommandClass const * command = Bar_Command(bar);
		title = _BarDefs[bar].Label;
		key = Command_Key(command);
		if (!Bar_Is_Enabled(bar)) {
			body = (command == NULL) ? "Not available." : Bar_Reason(bar);
		} else if (command != NULL && command->Get_Description() != NULL) {
			body = command->Get_Description();
		}
		if ((bar == BAR_ATTACKMOVE || bar == BAR_REVERSE) && Bar_Is_On(bar)) {
			stats = "CLICK THE MAP";
		}
		if (((bar == BAR_GUARD && Order_Modes_Available()) || bar == BAR_HOLDGROUND || bar == BAR_AGGRESSIVE || bar == BAR_HOLDFIRE) && Bar_Is_Enabled(bar)) {
			int eligible = 0;
			int holding = 0;
			Order_Stance_Count(Bar_Stance(bar), eligible, holding);
			sprintf(text, "%d OF %d %s", holding, eligible, bar == BAR_GUARD ? "GUARD" : (bar == BAR_AGGRESSIVE ? "AGGRESSIVE" : (bar == BAR_HOLDFIRE ? "HOLDING FIRE" : "HOLDING")));
			stats = text;
		}
		if (bar == BAR_SCOUT && Bar_Is_Enabled(bar)) {
			int eligible = 0;
			int scouting = 0;
			Scout_Count(eligible, scouting);
			sprintf(text, "%d OF %d SCOUTING", scouting, eligible);
			stats = text;
		}
		if (bar == BAR_PRONE && Bar_Is_Enabled(bar)) {
			int eligible = 0;
			int holding = 0;
			Prone_Count(eligible, holding);
			sprintf(text, "%d OF %d PRONE", holding, eligible);
			stats = text;
		}
		if (bar == BAR_TAUNT && Bar_Is_Enabled(bar)) {
			body += Player_Is_Nod() ? " The voice is CABAL." : " The voice is EVA.";
		}
		if (bar == BAR_CHAT) {
			std::string chatkey = Command_Key(Find_Command("ChatToAll"));
			if (!chatkey.empty()) {
				body += " " + chatkey + " types a line to everyone without opening it.";
			}
		}
		return(true);
	}
	if (piece >= PIECE_CARD && piece < PIECE_CARD + HUD_CARDS + HUD_QUEUE) {
		HudCardStruct const & card = (piece < PIECE_QUEUE) ? _Cards[piece - PIECE_CARD] : _Queue[piece - PIECE_QUEUE];
		if (card.State == CARD_EMPTY) {
			return(false);
		}
		title = card.Name;
		if (Observer_View_Spectating()) {
			stats = card.Badge;		// A watched house's production: what it is, and how far along.
			return(true);
		}
		if (card.Type == RTTI_SPECIAL) {
			stats = (card.State == CARD_READY) ? "READY" : card.Badge;
			if ((unsigned)card.ID < (unsigned)SuperWeaponTypes.Count()) {
				body = Build_Description(SuperWeaponTypes[card.ID]->Name(), NULL);
			}
			return(true);
		}
		TechnoTypeClass const * obj = Fetch_Techno_Type(card.Type, card.ID);
		int build_time = (obj != NULL) ? obj->Time_To_Build() : 0;
		if (obj != NULL && obj->RTTI == RTTI_BUILDINGTYPE) {
			// A wall or pavement cell takes its share of the purchase's time (TechnoClass::Time_To_Build_For).
			build_time = WallCost::Cell_Build_Time(build_time, ((BuildingTypeClass const *)obj)->Cells_Priced(PlayerPtr), FactoryClass::STEP_COUNT);
		}
		int seconds = build_time / TICKS_PER_SECOND;
		char clock[24];
		Format_Clock(clock, seconds, "");
		sprintf(text, "%d CR  -  BUILD %s", card.Cost, clock);
		stats = text;
		if (obj != NULL && obj->RTTI == RTTI_BUILDINGTYPE) {
			BuildingTypeClass const * kind = (BuildingTypeClass const *)obj;
			_TipPlus = std::max(kind->Power, 0);
			_TipMinus = std::max(kind->Drain, 0);
		}
		// What the type is and does; the card itself shows its state and the clicks are the sidebar's own.
		body = (obj != NULL) ? Build_Description(obj->Name(), obj) : std::string();
		if (piece < PIECE_QUEUE && card.State == CARD_BUSY) {
			body += " The structure queue for this tab is full.";
		} else if (piece < PIECE_QUEUE && card.State == CARD_LOCK) {
			if (strcmp(card.Badge, "NO SLOT") == 0) {
				body += " No building of yours has a free slot for it.";
			} else if (strcmp(card.Badge, "NO PAD") == 0) {
				bool const is_htol = HouseClass::Is_Airstrip_Aircraft(obj);
				body += is_htol
					? " One aircraft per airstrip: every airstrip of yours has an aircraft, built or ordered. Build another airstrip."
					: " One aircraft per helipad: every helipad of yours has an aircraft, built or ordered. Build another helipad.";
			} else {
				body += " No working factory, or the limit is reached.";
			}
		} else if (piece < PIECE_QUEUE && PlayerPtr != NULL && obj != NULL && PlayerPtr->Is_Pad_Aircraft_Full(obj)) {
			bool const is_htol = HouseClass::Is_Airstrip_Aircraft(obj);
			body += is_htol
				? " One aircraft per airstrip: no more can be ordered until you build another airstrip."
				: " One aircraft per helipad: no more can be ordered until you build another helipad.";
		}
		return(true);
	}
	if (piece >= PIECE_QTAB && piece < PIECE_COUNT) {
		int const qtab = std::clamp(Map.ActiveTab, 0, HUD_TABS - 1);
		int list[BuildQueue::MAX];
		int const qcount = Tab_Queue_List(qtab, list);
		int const ordinal = piece - PIECE_QTAB;
		if (qcount <= 1 || ordinal >= qcount) {
			return(false);
		}
		title = "Build queue";
		sprintf(text, "QUEUE %d OF %d", BuildQueue::Number_Of(list[ordinal]), qcount);
		stats = text;
		body = "Each production building of this kind builds its own queue, and shows the queue's number. New orders, holds, cancels and placing go to the queue chosen here. Double-click to go to its building. Aircraft always use their one queue.";
		return(true);
	}
	if (piece >= PIECE_TAB && piece < PIECE_TAB + HUD_TABS) {
		title = _TabNames[piece - PIECE_TAB];
		key = Command_Key(Find_Command(_TabCommands[piece - PIECE_TAB]));
		return(true);
	}
	if (piece >= PIECE_MODE && piece < PIECE_MODE + HUD_MODES) {
		int mode = piece - PIECE_MODE;
		title = _ModeNames[mode];
		key = Command_Key(Find_Command(_ModeCommands[mode]));
		if (key.empty() && mode <= 2) {
			static char const * const selcmds[3] = {"RepairObject", "SellObject", "PowerObject"};
			key = Command_Key(Find_Command(selcmds[mode]));
		}
		body = _ModeHelp[mode];
		if (!Mode_Is_Enabled(mode)) {
			body = "Needs a structure.";
		}
		return(true);
	}
	if (piece == PIECE_HOUSELIST || piece == PIECE_HOUSEBAR) {
		HouseClass * houses[HUD_WATCH_HOUSES];
		int const count = Observer_View_Houses(houses, HUD_WATCH_HOUSES);
		int const index = (piece == PIECE_HOUSELIST) ? part - 1 : part - 2;
		if (piece == PIECE_HOUSEBAR && part == 1) {
			title = "All houses";
			key = "ESC";
			return(true);
		}
		if (part <= 0 || index < 0 || index >= count) {
			return(false);
		}
		title = (char const *)houses[index]->IniName;
		stats = houses[index]->IsDefeated ? "DEFEATED" : "WATCH";
		return(true);
	}
	HouseClass const * readout = Observer_View_Spectating() ? Observer_View_House() : PlayerPtr;
	switch (piece) {
		case PIECE_CREDITS:
			title = "Credits";
			if (readout == NULL) {
				body = "Pick a house to see its funds.";
				return(true);
			}
			body = "Funds available, and the income from harvesting over the last minute of play.";
			return(true);
		case PIECE_POWER:
			title = "Power";
			if (readout != NULL) {
				sprintf(text, "OUTPUT %d  -  DRAIN %d", readout->Power, readout->Drain);
				stats = text;
			}
			body = "Low power slows production and shuts down defences and radar.";
			return(true);
		case PIECE_CLOCK:
			if (part == 1) {
				int const mode = ClockFace::Clamp(AccessOptions.HudClock);
				title = (mode == ClockFace::MODE_TIME_OF_DAY) ? "Game clock" : "Match time";
				// The weather is the game clock's: its forecast (and, on the match face, the weather itself) is told here.
				WeatherWord::Readout sky;
				if (IonStormClass::Weather_Readout(sky) && sky.Now != WeatherWord::WORD_NONE) {
					if (mode != ClockFace::MODE_TIME_OF_DAY) {
						char now_word[40];
						Weather_Label(now_word, sizeof(now_word), sky.Now, sky.Event);
						stats = now_word;
					}
					if (sky.Next != WeatherWord::WORD_NONE) {
						char eta[32];
						WeatherWord::Format_Eta(eta, sizeof(eta), sky.NextSeconds);
						char next[40];
						WeatherWord::Upper(next, sizeof(next), WeatherWord::Name(sky.Next));
						WeatherWord::Upper(eta, sizeof(eta), eta);
						sprintf(text, "NEXT: %s %s", next, eta);
						stats += (stats.empty() ? "" : "  -  ");
						stats += text;
					}
				}
				int moon = 0;
				if (IonStormClass::Moon_Phase(moon)) {
					char phase[32];
					WeatherWord::Upper(phase, sizeof(phase), Lunar::Name(moon));
					sprintf(text, "MOON: %s", phase);
					stats += (stats.empty() ? "" : "  -  ");
					stats += text;
				}
				body = (mode == ClockFace::MODE_TIME_OF_DAY)
					? "The time of day and the weather in the game world. The clock stops while the game is paused. Click to show the match time."
					: "Time since the match began, which stops while a single player or skirmish game is paused. Click to show the game clock.";
				return(true);
			}
			title = "Local time";
			body = "The time of day on this computer.";
			return(true);
		case PIECE_PAGER:
			if (part == 0) return(false);
			title = (part < 0) ? "Previous page" : "Next page";
			return(true);
		default:
			break;
	}
	return(false);
}


/// <summary>
/// Strokes a superweapon's glyph in a 48 unit square, in the outline style of the bar's icons:
/// the ion cannon's beam coming down, the drop pods' burst, a missile, a swirl for the
/// chronosphere kind, an EMP burst, and a targeting ring for anything else.
/// </summary>
void Draw_Super_Glyph(ShellCanvasClass & canvas, int kind, float x, float y, float size, unsigned rgb)
{
	float const s = size / 48.0f;
	float const thick = std::max(2.0f, size * 0.07f);
	auto line = [&](std::initializer_list<float> list, bool closed) {
		std::vector<float> points(list);
		for (size_t at = 0; at + 1 < points.size(); at += 2) {
			points[at] = x + points[at] * s;
			points[at + 1] = y + points[at + 1] * s;
		}
		canvas.Polyline(points.data(), (int)(points.size() / 2), thick, rgb, 255, closed);
		for (size_t at = 0; at + 1 < points.size(); at += 2) {
			canvas.Ellipse(points[at], points[at + 1], thick * 0.5f, thick * 0.5f, rgb);
		}
	};
	switch (kind) {
		case SKIND_ION:
			line({24, 5, 24, 29}, false);
			line({15, 20, 24, 29, 33, 20}, false);
			line({11, 35, 37, 35}, false);
			line({17, 41, 31, 41}, false);
			break;
		case SKIND_PODS:
			line({24, 4, 29, 19, 44, 24, 29, 29, 24, 44, 19, 29, 4, 24, 19, 19}, true);
			break;
		case SKIND_MISSILE:
			line({24, 4, 31, 16, 31, 32, 17, 32, 17, 16}, true);
			line({17, 26, 10, 36, 17, 34}, false);
			line({31, 26, 38, 36, 31, 34}, false);
			line({20, 38, 24, 45, 28, 38}, false);
			break;
		case SKIND_SWIRL: {
			std::vector<float> points;
			for (int step = 0; step <= 40; step++) {
				float angle = step * 0.30f;
				float radius = 3.0f + step * 0.43f;
				points.push_back(24.0f + cosf(angle) * radius);
				points.push_back(24.0f + sinf(angle) * radius);
			}
			for (size_t at = 0; at + 1 < points.size(); at += 2) {
				points[at] = x + points[at] * s;
				points[at + 1] = y + points[at + 1] * s;
			}
			canvas.Polyline(points.data(), (int)(points.size() / 2), thick, rgb, 255, false);
			break;
		}
		case SKIND_EMP:
			canvas.Ellipse_Outline(x + 24.0f * s, y + 24.0f * s, 19.0f * s, 19.0f * s, thick, rgb);
			line({27, 10, 19, 26, 26, 26, 21, 39}, false);
			break;
		default:
			canvas.Ellipse_Outline(x + 24.0f * s, y + 24.0f * s, 15.0f * s, 15.0f * s, thick, rgb);
			canvas.Ellipse_Outline(x + 24.0f * s, y + 24.0f * s, 5.0f * s, 5.0f * s, thick, rgb);
			line({24, 3, 24, 11}, false);
			line({24, 37, 24, 45}, false);
			line({3, 24, 11, 24}, false);
			line({37, 24, 45, 24}, false);
			break;
	}
}


/// <summary>
/// Picks a glyph for a superweapon from its rules name.
/// </summary>
int Super_Kind(SuperClass const * super)
{
	char name[64];
	name[0] = '\0';
	if (super != NULL && super->Class != NULL && super->Class->Name() != NULL) {
		strncpy(name, super->Class->Name(), sizeof(name) - 1);
		name[sizeof(name) - 1] = '\0';
		_strlwr(name);
	}
	if (strstr(name, "pod") || strstr(name, "drop") || strstr(name, "reinforc")) return(SKIND_PODS);
	if (strstr(name, "missile") || strstr(name, "nuke") || strstr(name, "hunter") || strstr(name, "seeker") || strstr(name, "rocket")) return(SKIND_MISSILE);
	if (strstr(name, "chrono") || strstr(name, "teleport") || strstr(name, "psi") || strstr(name, "gravit")) return(SKIND_SWIRL);
	if (strstr(name, "emp")) return(SKIND_EMP);
	if (strstr(name, "ion")) return(SKIND_ION);
	return(SKIND_GENERIC);
}


// Writes one debug log line whenever the player's set of weapons, the number of buttons shown
// or where they stand changes: which support powers the house holds and whether they got a button.
void Super_Log(int shown, HudOverlayClass const * gadget)
{
	// Called every frame: a cheap signature first, so the text is built only when something changed.
	static unsigned long long seen = 0;
	unsigned long long sig = 1469598103934665603ULL;
	sig = Hash_Add(sig, (unsigned)shown);
	for (int id : _SuperOrder) {
		sig = Hash_Add(sig, (unsigned)id);
	}
	if (gadget != nullptr) {
		sig = Hash_Add(sig, (unsigned)gadget->X);
		sig = Hash_Add(sig, (unsigned)gadget->Y);
		sig = Hash_Add(sig, (unsigned)gadget->Width);
		sig = Hash_Add(sig, (unsigned)gadget->Height);
	}
	if (sig == seen) {
		return;
	}
	seen = sig;
	static std::string last;
	std::string line;
	char part[96];
	int support = 0;
	for (int id : _SuperOrder) {
		bool sp = SuperWeaponTypes[id]->IsSupportPower;
		support += sp ? 1 : 0;
		sprintf(part, " %s%s", SuperWeaponTypes[id]->Name(), sp ? "(support)" : "");
		line += part;
	}
	sprintf(part, "; %d support; %d shown", support, shown);
	line += part;
	if (gadget != nullptr) {
		sprintf(part, " at %d,%d %dx%d (view %d,%d %dx%d)", gadget->X, gadget->Y, gadget->Width, gadget->Height, TacticalRect.X, TacticalRect.Y, TacticalRect.Width, TacticalRect.Height);
		line += part;
	} else if (shown > 0) {
		line += " but not placed";
	}
	if (line != last) {
		last = line;
		DebugString("HUD super weapon buttons:%s\n", line.c_str());
	}
}


// A support power's level as small pips at the lower right corner (x, y) of its button: filled for
// each level reached above the first, hollow for those still to come.
void Draw_Super_Pips(ShellCanvasClass & canvas, float x, float y, int level, int levels, unsigned rgb)
{
	float const pip = 10.0f;
	float const gap = 4.0f;
	float const pad = 4.0f;
	float const platew = levels * pip + (levels - 1) * gap + pad * 2.0f;
	float const plateh = pip + pad * 2.0f;
	canvas.Fill(x, y, platew, plateh, SHELL_BLACK, 215);
	for (int index = 0; index < levels; index++) {
		float const px = x + pad + index * (pip + gap);
		float const py = y + pad;
		if (index < level) {
			canvas.Fill(px, py, pip, pip, rgb);
		} else {
			canvas.Frame(px, py, pip, pip, 2.0f, SHELL_MUTED);
		}
	}
}


// Posts a short message when one of the player's support powers reaches a new level.
void Super_Level_Notice(int id, int level)
{
	auto found = _SuperLevel.find(id);
	bool const rose = found != _SuperLevel.end() && level > found->second;
	_SuperLevel[id] = level;
	if (rose && PlayerPtr != NULL) {
		char text[96];
		snprintf(text, sizeof(text), "%s: level %d", SuperWeaponTypes[id]->Full_Name(), level + 1);
		Session.Messages.Add_Message(NULL, 0, text, PlayerPtr->Scheme, TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW),
			int(Rule->MessageDelay * TICKS_PER_MINUTE));
	}
}


/// <summary>
/// Keeps the super weapon and support power buttons: a compact button for each one the player
/// owns, over the battlefield just above the command bar at the left. Each shows the weapon's
/// logo alone; the part still to charge is shaded clockwise from the top, a paused weapon is
/// dimmed with an amber (on hold) or red (no power) edge, a ready one has the accent edge and
/// flashes for four seconds. A weapon that costs credits shows the cost at the lower left, and a
/// support power with levels shows them as pips at the lower right.
/// The name and the state are in the tooltip. Drawn again only when a charge step, the state,
/// the flash step, the cost or the hover changes.
/// </summary>
void Update_Super(void)
{
	_SuperCount = 0;
	_SuperGadget.Width = 0;
	_SuperGadget.Height = 0;
	if (!GameActive || !ScenarioActive || Debug_Map || PlayerPtr == NULL || CompositeSurface == NULL || !_IsLaidOut) {
		_SuperKey = 0;
		return;
	}

	/*
	**	Weapons are numbered in the order they appear; one that goes is dropped from the list.
	*/
	unsigned now = timeGetTime();
	for (size_t at = 0; at < _SuperOrder.size();) {
		int id = _SuperOrder[at];
		if ((unsigned)id >= (unsigned)PlayerPtr->SuperWeapon.Count() || PlayerPtr->SuperWeapon[id] == NULL || !PlayerPtr->SuperWeapon[id]->Is_Present()) {
			_SuperOrder.erase(_SuperOrder.begin() + at);
			_SuperWasReady.erase(id);
		} else {
			at++;
		}
	}
	for (int id = 0; id < PlayerPtr->SuperWeapon.Count(); id++) {
		SuperClass * super = PlayerPtr->SuperWeapon[id];
		if (super != NULL && super->Is_Present() && std::find(_SuperOrder.begin(), _SuperOrder.end(), id) == _SuperOrder.end()) {
			_SuperOrder.push_back(id);
		}
	}

	int count = 0;
	for (size_t at = 0; at < _SuperOrder.size() && count < HUD_SUPER_MAX; at++) {
		int id = _SuperOrder[at];
		SuperClass * super = PlayerPtr->SuperWeapon[id];
		HudSuperStruct & entry = _Supers[count];
		entry.ID = id;
		entry.Kind = Super_Kind(super);
		entry.Stage = std::clamp(super->Anim_Stage(), 0, (int)FactoryClass::STEP_COUNT);
		entry.Seconds = std::max(0, (int)(super->Control.Value() / TICKS_PER_SECOND));
		strncpy(entry.Name, SuperWeaponTypes[id]->Full_Name(), sizeof(entry.Name) - 1);
		entry.Name[sizeof(entry.Name) - 1] = '\0';
		entry.Cameo = Map.Column[0].Get_Special_Cameo(SuperWeaponType(id));
		strncpy(entry.Stem, (char const *)SuperWeaponTypes[id]->SidebarImage, sizeof(entry.Stem) - 1);
		entry.Stem[sizeof(entry.Stem) - 1] = '\0';
		entry.Cost = std::max(0, SuperWeaponTypes[id]->Cost);
		entry.Short = super->Is_Unaffordable();
		entry.Level = SuperWeaponTypes[id]->Upgrade_Level(PlayerPtr);
		entry.Levels = (SuperWeaponTypes[id]->IsSupportPower && RuleGate::Support_Power_Upgrades()) ? SuperWeaponTypes[id]->UpgradeCount : 0;
		Super_Level_Notice(id, entry.Level);
		char const * mood = super->State_String();
		bool suspended = (mood != NULL && strcmp(mood, Fetch_String(TXT_HOLD)) == 0);		// The engine's own on-hold report.
		entry.Reason = HSUP_REASON_NONE;
		if (super->Is_Charge_Draining()) {
			entry.State = HSUP_ACTIVE;
		} else {
			SuperMoodInput mood_input = {};
			mood_input.Can_Place = super->Can_Place();
			mood_input.Ready = super->Is_Ready();
			mood_input.Storm_Bound = super->Is_Storm_Bound();
			mood_input.Cost = entry.Cost;
			mood_input.Money = super->House != NULL ? super->House->Available_Money() : 0;
			SuperMoodType const owed = Super_Mood(mood_input);
			if (Super_Flash_Starts(_SuperWasReady[id], owed)) {
				_SuperReadyAt[id] = now;
			}
			if (owed == SUPER_MOOD_READY) {
				entry.State = HSUP_READY;
			} else if (owed == SUPER_MOOD_FUNDS) {
				entry.State = HSUP_FUNDS;
			} else if (owed == SUPER_MOOD_STORM) {
				entry.State = HSUP_OFFLINE;		// Held by an ion storm (super.cpp) until it passes.
				entry.Reason = HSUP_REASON_ION_STORM;
			} else if (suspended) {
				bool lowpower = (PlayerPtr->Drain != 0 && PlayerPtr->Power < PlayerPtr->Drain);
				entry.State = lowpower ? HSUP_OFFLINE : HSUP_HOLD;
				if (lowpower) {
					entry.Reason = HSUP_REASON_LOW_POWER;
				}
			} else {
				entry.State = HSUP_CHARGING;
			}
		}
		count++;
	}
	if (count == 0) {
		_SuperKey = 0;
		Super_Log(0, nullptr);
		return;
	}

	// Option B (D1 + D2): 128 x 124 u compact footprint (24 u header H at y 0..24, 128 x 96 cameo C at y 24..120, 4 u linear charge foot F at y 120..124, 4 u READY/ACTIVE frame).
	float const cw = 128.0f;
	float const ch = 124.0f;
	float const hh = 24.0f;
	float const gap = 8.0f;
	int room = (int)((Tactical_Screen_Rect().Width - 32.0f * _Scale) / ((cw + gap) * _Scale));
	count = std::min(count, std::max(room, 0));
	if (count <= 0) {
		Super_Log(0, nullptr);
		return;
	}
	float boxw = count * cw + (count - 1) * gap;
	int width = (int)ceilf(boxw * _Scale);
	int height = (int)ceilf(ch * _Scale);
	if (!Ready_Overlay(_SuperGadget, width, height)) {
		return;
	}
	if (_SuperGadget.Image != _SuperImage) {
		_SuperImage = _SuperGadget.Image;
		_SuperKey = 0;
	}

	unsigned accent = Accent();
	unsigned long long key = 1469598103934665603ULL;
	key = Hash_Add(key, (unsigned)count);
	key = Hash_Add(key, accent);
	key = Hash_Add(key, (unsigned)width);
	bool flashes[HUD_SUPER_MAX];
	std::string chips[HUD_SUPER_MAX];
	_Over->Set_Transform(_Scale, 0.0f, 0.0f);
	for (int index = 0; index < count; index++) {
		HudSuperStruct const & entry = _Supers[index];
		bool flash = entry.State == HSUP_READY && (int)(_SuperReadyAt[entry.ID] + 4000 - now) > 0 && ((now / 180) & 1) == 0;
		flashes[index] = flash;
		bool hover = (_Hover == PIECE_COUNT + HUD_SUPER_HIT + index);
		chips[index].clear();
		if (index < 4 && Options.ShowKeyHints) {
			char cmdname[24];
			sprintf(cmdname, "Superweapon%d", index + 1);
			chips[index] = Command_Key(Find_Command(cmdname));
			size_t at = chips[index].find("SHIFT+");
			if (at != std::string::npos) chips[index].replace(at, 6, "SH+");
		}
		key = Hash_Add(key, (unsigned)entry.ID);
		key = Hash_Add(key, (unsigned)entry.State);
		key = Hash_Add(key, (unsigned)entry.Reason);
		key = Hash_Add(key, (unsigned)entry.Stage);
		if (entry.State == HSUP_CHARGING || entry.State == HSUP_HOLD || entry.State == HSUP_ACTIVE) {
			key = Hash_Add(key, (unsigned)std::min(entry.Seconds, 5999));
		}
		key = Hash_Add(key, (unsigned)entry.Kind);
		key = Hash_Add(key, (unsigned)entry.Cost);
		key = Hash_Add(key, entry.Short ? 1u : 0u);
		key = Hash_Add(key, (unsigned)(entry.Level * 16 + entry.Levels));
		key = Hash_Add(key, (unsigned long long)(uintptr_t)entry.Cameo);
		key = Hash_Text(key, entry.Stem);
		key = Hash_Add(key, flash ? 1u : 0u);
		key = Hash_Add(key, hover ? 1u : 0u);
		key = Hash_Text(key, chips[index].c_str());
	}

	if (key != _SuperKey) {
		_SuperKey = key;
		unsigned const text = Accent_Text();
		_Over->Set_Clip(0.0f, 0.0f, boxw, ch);
		_Over->Fill(0.0f, 0.0f, boxw, ch, SHELL_PANEL);
		for (int index = 0; index < count; index++) {
			HudSuperStruct const & entry = _Supers[index];
			bool const hover = (_Hover == PIECE_COUNT + HUD_SUPER_HIT + index);
			bool const flash = flashes[index];
			float const x = index * (cw + gap);
			bool const ready = entry.State == HSUP_READY;
			bool const active = entry.State == HSUP_ACTIVE;
			bool const offline = entry.State == HSUP_OFFLINE;
			bool const hold = entry.State == HSUP_HOLD;
			bool const funds = entry.State == HSUP_FUNDS;
			bool const dimmed = hold || offline || funds;
			_Over->Fill(x, 0.0f, cw, ch, SHELL_PANEL);

			// H (0, 0, 128 x 24): dedicated state / countdown header above the cameo (no art covered).
			unsigned const head_fill = flash ? SHELL_WHITE : (ready ? accent : (active ? SHELL_AMBER : SHELL_PANEL2));
			_Over->Fill(x, 0.0f, cw, hh, head_fill);

			// C (0, 24, 128 x 96): full unobstructed integer 128 x 96 cameo, zero radial pie wipe, key chip moved to header.
			float const cy = hh;
			float const cameo_h = 96.0f;
			HudCameoStruct const * cameo = Fetch_Cameo(entry.Stem, entry.Cameo);
			if (cameo != nullptr) {
				float drawh = cameo_h;
				float draww = drawh * cameo->Width / std::max(1, cameo->Height);
				if (draww > cw) {
					draww = cw;
					drawh = draww * cameo->Height / std::max(1, cameo->Width);
				}
				Draw_Cameo(*_Over, *cameo, dimmed, x + (cw - draww) * 0.5f, cy + (cameo_h - drawh) * 0.5f, draww, drawh);
			} else {
				float const glyph = 64.0f;
				Draw_Super_Glyph(*_Over, entry.Kind, x + (cw - glyph) * 0.5f, cy + (cameo_h - glyph) * 0.5f, glyph, offline ? SHELL_RED : (active ? SHELL_AMBER : (ready ? text : SHELL_WHITE)));
			}

			// On-hold 45-degree hatch strictly clipped to C (y 24..120).
			if (hold) {
				_Over->Set_Clip(x, cy, cw, cameo_h);
				for (float offset = -cameo_h; offset < cw; offset += 22.0f) {
					_Over->Line(x + offset, cy + cameo_h, x + offset + cameo_h, cy, 5.0f, SHELL_WHITE, 70);
				}
				_Over->Set_Clip(0.0f, 0.0f, boxw, ch);
			}

			// Cost chip on C lower-left (x 2, y 94, h 26, Plex Mono 18) and support level pips on C lower-right (right x 126, bottom y 118).
			if (entry.Cost > 0) {
				char cost[16];
				sprintf(cost, "%d", entry.Cost);
				float const size = 18.0f;
				float const chipw = _Over->Measure(cost, SHELL_FONT_MONO, size) + 10.0f;
				float const chiph = 26.0f;
				_Over->Fill(x + 2.0f, 94.0f, chipw, chiph, SHELL_BLACK, 215);
				_Over->Text(x + 7.0f, 96.0f, cost, SHELL_FONT_MONO, size, (entry.Short || funds) ? SHELL_RED : text);
			}
			if (entry.Levels > 0) {
				float const platew = entry.Levels * 10.0f + (entry.Levels - 1) * 4.0f + 8.0f;
				float const plateh = 18.0f;
				Draw_Super_Pips(*_Over, x + 126.0f - platew, 118.0f - plateh, entry.Level, entry.Levels, ready ? text : SHELL_WHITE);
			}

			// F (0, 120, 128 x 4): linear charge / active drain foot.
			float const foot_y = cy + cameo_h;
			float const fraction = (ready || funds) ? 1.0f : std::clamp((float)entry.Stage / (float)FactoryClass::STEP_COUNT, 0.0f, 1.0f);
			_Over->Fill(x, foot_y, cw, 4.0f, SHELL_BLACK);
			float const barw = cw * fraction;
			if (hold) {
				for (float dx = 0.0f; dx < barw; dx += 14.0f) {
					_Over->Fill(x + dx, foot_y, std::min(8.0f, barw - dx), 4.0f, SHELL_MUTED);
				}
			} else if (barw > 0.0f) {
				unsigned const foot_ink = flash ? SHELL_WHITE : (ready ? accent : (active ? SHELL_AMBER : (offline ? SHELL_RED : (funds ? SHELL_MUTED : accent))));
				_Over->Fill(x, foot_y, barw, 4.0f, foot_ink);
			}

			// Outer frame: 4 u on READY / flash / ACTIVE (D2), 2 u otherwise — drawn before header text so 4 u top stroke never clips header glyphs.
			float const edge_w = (ready || active) ? 4.0f : 2.0f;
			unsigned const edge = flash ? SHELL_WHITE : (ready ? accent : (active ? SHELL_AMBER : (hover ? SHELL_WHITE : (offline ? SHELL_RED : (hold ? SHELL_AMBER : (funds ? SHELL_MUTED : SHELL_RULE))))));
			_Over->Frame(x, 0.0f, cw, ch, edge_w, edge);

			if (ready) {
				float const sz = Fit_Size(*_Over, "READY", SHELL_FONT_DISPLAY, 15.0f, 11.0f, cw - 12.0f, 0.08f);
				_Over->Text(x + cw * 0.5f, hh * 0.5f - sz * 0.72f, "READY", SHELL_FONT_DISPLAY, sz, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.08f);
			} else if (active) {
				int const clamped_s = std::clamp(entry.Seconds, 0, 99 * 60 + 59);
				char timer[16];
				sprintf(timer, "%02d:%02d", clamped_s / 60, clamped_s % 60);
				Number(*_Over, x + 6.0f, 2.0f, timer, SHELL_FONT_MONO, 18.0f, SHELL_BLACK, SHELL_ALIGN_LEFT);
				float const badge_max = cw - 72.0f;
				float const badge_sz = Fit_Size(*_Over, "ACTIVE", SHELL_FONT_MONO, 15.0f, 11.0f, badge_max, 0.04f);
				_Over->Text(x + 122.0f, 2.0f + (18.0f - badge_sz) * 0.5f, "ACTIVE", SHELL_FONT_MONO, badge_sz, SHELL_BLACK, SHELL_ALIGN_RIGHT, 0.04f);
			} else if (offline) {
				bool const storm = (entry.Reason == HSUP_REASON_ION_STORM);
				char const * word = storm ? "ION STORM" : "LOW POWER";
				unsigned const word_ink = storm ? SHELL_SOFT : SHELL_RED;
				float track = 0.04f;
				float wsize = Fit_Size(*_Over, word, SHELL_FONT_MONO, 18.0f, 16.0f, cw - 8.0f, track);
				if (_Over->Measure(word, SHELL_FONT_MONO, wsize, track) > cw - 8.0f) track = 0.0f;
				_Over->Text(x + cw * 0.5f, 2.0f, word, SHELL_FONT_MONO, wsize, word_ink, SHELL_ALIGN_CENTER, track);
			} else if (hold) {
				_Over->Fill(x + 6.0f, 7.0f, 4.0f, 12.0f, SHELL_AMBER);
				_Over->Fill(x + 13.0f, 7.0f, 4.0f, 12.0f, SHELL_AMBER);
				float track = 0.04f;
				float wsize = Fit_Size(*_Over, "ON HOLD", SHELL_FONT_MONO, 18.0f, 16.0f, cw - 26.0f, track);
				if (_Over->Measure("ON HOLD", SHELL_FONT_MONO, wsize, track) > cw - 26.0f) track = 0.0f;
				_Over->Text(x + 22.0f, 2.0f, "ON HOLD", SHELL_FONT_MONO, wsize, SHELL_AMBER, SHELL_ALIGN_LEFT, track);
			} else if (funds) {
				float track = 0.04f;
				float wsize = Fit_Size(*_Over, "NO FUNDS", SHELL_FONT_MONO, 18.0f, 16.0f, cw - 8.0f, track);
				if (_Over->Measure("NO FUNDS", SHELL_FONT_MONO, wsize, track) > cw - 8.0f) track = 0.0f;
				_Over->Text(x + cw * 0.5f, 2.0f, "NO FUNDS", SHELL_FONT_MONO, wsize, SHELL_SOFT, SHELL_ALIGN_CENTER, track);
			} else {
				int const clamped_s = std::clamp(entry.Seconds, 0, 99 * 60 + 59);
				char timer[16];
				sprintf(timer, "%02d:%02d", clamped_s / 60, clamped_s % 60);
				Number(*_Over, x + 6.0f, 2.0f, timer, SHELL_FONT_MONO, 18.0f, SHELL_WHITE, SHELL_ALIGN_LEFT);
				char slot_txt[16];
				char const * right_slot = !chips[index].empty() ? chips[index].c_str() : (snprintf(slot_txt, sizeof(slot_txt), "%d", index + 1), slot_txt);
				float const slot_max = cw - 72.0f;
				float const slot_sz = Fit_Size(*_Over, right_slot, SHELL_FONT_MONO, 16.0f, 11.0f, slot_max);
				std::string const slot_shown = Ellipsis(*_Over, right_slot, SHELL_FONT_MONO, slot_sz, slot_max);
				_Over->Text(x + 122.0f, 2.0f + (18.0f - slot_sz) * 0.5f, slot_shown.c_str(), SHELL_FONT_MONO, slot_sz, SHELL_MUTED, SHELL_ALIGN_RIGHT);
			}
		}
		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, width, height, *_SuperGadget.Image, 0, 0);
	}

	int bottom = (_BarGadget.Width > 0) ? _BarGadget.Y : CompositeSurface->Get_Height();
	int left = Tactical_Screen_Rect().X + (int)(16.0f * _Scale);
	int top = bottom - height - (int)(12.0f * _Scale);
	if (top < Tactical_Screen_Rect().Y || left + width > CompositeSurface->Get_Width()) {
		Super_Log(count, nullptr);
		return;
	}
	_SuperGadget.X = left;
	_SuperGadget.Y = top;
	_SuperGadget.Width = width;
	_SuperGadget.Height = height;
	_SuperGadget.IsArmed = true;
	for (int index = 0; index < count; index++) {
		_SuperRects[index] = Rect(left + (int)(index * (cw + gap) * _Scale), top, (int)(cw * _Scale), height);
	}
	Super_Log(count, &_SuperGadget);
	_SuperCount = count;
}


/// <summary>
/// Finds the superweapon card under a point of the screen, or -1.
/// </summary>
int Super_Hit(Point2D const & xy)
{
	for (int index = 0; index < _SuperCount; index++) {
		Rect const & rect = _SuperRects[index];
		if (xy.X >= rect.X && xy.X < rect.X + rect.Width && xy.Y >= rect.Y && xy.Y < rect.Y + rect.Height) {
			return(index);
		}
	}
	return(-1);
}


/// <summary>
/// The superweapon cards' own click handler, run from the button list ahead of the tactical
/// map so that nothing under a card ever sees the click. A left press only notes the card;
/// the weapon is armed when the click is let go (see Hud_Input). A right press cancels
/// targeting. Both buttons' presses and releases over a card are taken.
/// </summary>
bool Super_Click(unsigned flags)
{
	if (_SuperCount <= 0 || Keyboard == NULL) {
		return(false);
	}
	bool pressed = (flags & (GadgetClass::LEFTPRESS|GadgetClass::LEFTRELEASE|GadgetClass::RIGHTPRESS|GadgetClass::RIGHTRELEASE)) != 0;
	Point2D xy = pressed ? Point2D(Keyboard->MouseQX, Keyboard->MouseQY) : Hud_Pointer();
	int index = Super_Hit(xy);
	if (index < 0) {
		return(false);
	}
	if (flags & GadgetClass::LEFTPRESS) {
		_SuperPressed = index;
	}
	if (flags & GadgetClass::RIGHTPRESS) {
		SidebarClass::StripClass::SelectClass::Item_Action(RTTI_SPECIAL, _Supers[index].ID, NULL, GadgetClass::RIGHTPRESS);
	}
	return(true);
}


/// <summary>
/// Looks at the selection and lists what it can be told to do. Run a few times a second.
/// </summary>
void Gather_Cmds(void)
{
	static char const * const names[CMD_COUNT] = {"Stop", "Guard", "Scatter", "Deploy", "Harvest", "Repair", "Sell", "Primary", "Power"};
	static int const glyphs[CMD_COUNT] = {GLYPH_STOP, GLYPH_GUARD, GLYPH_SCATTER, GLYPH_DEPLOY, GLYPH_TANK, GLYPH_REPAIR, GLYPH_SELL, GLYPH_BARRACKS, GLYPH_POWER};
	static char const * const globals[CMD_COUNT] = {"StopObject", "GuardObject", "ScatterObject", "DeployObject", "HarvestObject", "RepairObject", "SellObject", "PrimaryObject", "PowerObject"};

	_CmdCount = 0;
	_CmdShownCount = 0;
	bool units = false;
	bool harvest = false;
	bool buildings = false;
	bool factory = false;
	bool repair = false;
	bool sell = false;
	bool power = false;
	bool poweron = false;
	for (int index = 0; PlayerPtr != NULL && index < CurrentObject.Count(); index++) {
		ObjectClass * object = CurrentObject[index];
		if (object == NULL) continue;
		RTTIType kind = (RTTIType)object->What_Am_I();
		if (kind != RTTI_BUILDING && kind != RTTI_UNIT && kind != RTTI_INFANTRY && kind != RTTI_AIRCRAFT) continue;
		TechnoClass * techno = (TechnoClass *)object;
		if (techno->House == NULL || !techno->House->Is_Player_Control()) continue;
		if (kind == RTTI_BUILDING) {
			BuildingClass * building = (BuildingClass *)techno;
			buildings = true;
			if (building->Class->Is_Factory() && !PlayerPtr->Has_Build_Queues()) factory = true;
			if (building->Can_Repair()) repair = true;
			if (building->Can_Demolish()) sell = true;
			if (building->Class->IsCanTogglePower) {
				power = true;
				if (building->IsOn) poweron = true;
			}
		} else {
			units = true;
			if (kind == RTTI_UNIT && ((UnitClass *)techno)->Class->IsToHarvest) harvest = true;
		}
	}
	bool wanted[CMD_COUNT] = {units, units, units, units, harvest, buildings, buildings, factory, power};
	bool enabled[CMD_COUNT] = {true, true, true, true, true, repair, sell, factory, power};
	for (int id = 0; id < CMD_COUNT; id++) {
		if (!wanted[id]) continue;
		HudCmdStruct & cmd = _Cmds[_CmdCount++];
		cmd.ID = id;
		cmd.Glyph = glyphs[id];
		strcpy(cmd.Label, names[id]);
		cmd.Key[0] = '\0';
		cmd.Code = 0;
		cmd.Enabled = enabled[id];
		cmd.On = (id == CMD_POWER) ? !poweron : false;
		if (globals[id] != NULL) {
			std::string key = Command_Key(Find_Command(globals[id]));
			strncpy(cmd.Key, key.c_str(), sizeof(cmd.Key) - 1);
			cmd.Key[sizeof(cmd.Key) - 1] = '\0';
		}
		if (id == CMD_HARVEST || id == CMD_PRIMARY) {
			_CmdShown[_CmdShownCount++] = _CmdCount - 1;
		}
	}
}


/// <summary>
/// Carries out one panel command on the current selection.
/// </summary>
void Run_Cmd(int id)
{
	if (PlayerPtr == NULL) return;
	static char const * const globals[CMD_COUNT] = {"StopObject", "GuardObject", "ScatterObject", "DeployObject", NULL, NULL, NULL, NULL, NULL};
	if (globals[id] != NULL) {
		CommandClass const * command = Find_Command(globals[id]);
		if (command != NULL) command->Execute();
		return;
	}
	bool primarydone = false;
	for (int index = 0; index < CurrentObject.Count(); index++) {
		ObjectClass * object = CurrentObject[index];
		if (object == NULL) continue;
		RTTIType kind = (RTTIType)object->What_Am_I();
		if (kind != RTTI_BUILDING && kind != RTTI_UNIT) continue;
		TechnoClass * techno = (TechnoClass *)object;
		if (techno->House == NULL || !techno->House->Is_Player_Control()) continue;
		if (kind == RTTI_UNIT) {
			if (id == CMD_HARVEST && ((UnitClass *)techno)->Class->IsToHarvest) {
				techno->Player_Assign_Mission(MISSION_HARVEST);
			}
			continue;
		}
		BuildingClass * building = (BuildingClass *)techno;
		switch (id) {
			case CMD_REPAIR:
				if (building->Can_Repair()) OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::REPAIR, TargetClass(building)));
				break;
			case CMD_SELL:
				if (building->Can_Demolish()) OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::SELL, TargetClass(building)));
				break;
			case CMD_PRIMARY:
				if (!primarydone && building->Class->Is_Factory() && !PlayerPtr->Has_Build_Queues()) {
					OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::PRIMARY, TargetClass(building)));
					primarydone = true;
				}
				break;
			case CMD_POWER:
				if (building->Class->IsCanTogglePower) {
					OutList.push_back(EventClass(PlayerPtr->HeapID, building->IsOn ? EventClass::POWEROFF : EventClass::POWERON, TargetClass(building)));
				}
				break;
			default:
				break;
		}
	}
}


/// <summary>
/// Finds the panel button under a point of the screen, or -1.
/// </summary>
int Cmd_Hit(Point2D const & xy)
{
	for (int index = 0; index < _CmdShownCount; index++) {
		Rect const & rect = _CmdRects[index];
		if (xy.X >= rect.X && xy.X < rect.X + rect.Width && xy.Y >= rect.Y && xy.Y < rect.Y + rect.Height) {
			return(_CmdShown[index]);
		}
	}
	return(-1);
}


/// <summary>
/// The panel's click handler, run ahead of the tactical map: a left click on an available
/// button runs it; every press and release over the panel is taken.
/// </summary>
bool Cmd_Click(unsigned flags)
{
	if (_CmdShownCount <= 0 || Keyboard == NULL) {
		return(false);
	}
	bool pressed = (flags & (GadgetClass::LEFTPRESS|GadgetClass::LEFTRELEASE|GadgetClass::RIGHTPRESS|GadgetClass::RIGHTRELEASE)) != 0;
	if (!pressed) {
		return(false);
	}
	int index = Cmd_Hit(Point2D(Keyboard->MouseQX, Keyboard->MouseQY));
	if (index < 0) {
		return(false);
	}
	if (flags & GadgetClass::LEFTPRESS) {
		if (_Cmds[index].Enabled) {
			Run_Cmd(_Cmds[index].ID);
		} else {
			Sound_Effect(Rule->ScoldSound);
		}
	}
	return(true);
}


/// <summary>
/// Keeps the selection command panel: a row of square buttons, each with its icon, name and
/// key chip, greyed when the selection cannot do it now. Drawn again only when something it
/// shows changes.
/// </summary>
void Update_Cmds(void)
{
	_CmdGadget.Width = 0;
	_CmdGadget.Height = 0;
	_CmdCount = 0;
	_CmdShownCount = 0;
	if (!GameActive || !ScenarioActive || Debug_Map || PlayerPtr == NULL || CompositeSurface == NULL || !_IsLaidOut || _TauntIsOn || _LogIsOn) {
		_CmdKey = 0;
		return;
	}
	Gather_Cmds();		// A short list, cheap to rebuild; the picture is redrawn only when it changes.
	int shown = _CmdShownCount;
	_CmdShownCount = 0;		// Taken by the clicks only once the panel is really drawn.
	if (shown <= 0) {
		return;
	}
	float const bw = 112.0f;
	float const bh = 116.0f;
	float const gap = 8.0f;
	float boxw = shown * bw + (shown - 1) * gap;
	int width = (int)ceilf(boxw * _Scale);
	int height = (int)ceilf(bh * _Scale);
	if (width > Tactical_Screen_Rect().Width / 2 || !Ready_Overlay(_CmdGadget, width, height)) {
		return;
	}
	if (_CmdGadget.Image != _CmdImage) {
		_CmdImage = _CmdGadget.Image;
		_CmdKey = 0;
	}
	int bottom = (_BarGadget.Width > 0) ? _BarGadget.Y : CompositeSurface->Get_Height();
	int left = Tactical_Screen_Rect().X + Tactical_Screen_Rect().Width - width - (int)(16.0f * _Scale);
	int top = bottom - height - (int)(12.0f * _Scale);
	if (top < Tactical_Screen_Rect().Y || left < Tactical_Screen_Rect().X) {
		return;
	}
	Point2D mouse = Hud_Pointer();
	unsigned accent = Accent();
	unsigned long long key = 1469598103934665603ULL;
	key = Hash_Add(Hash_Add(key, accent), (unsigned)width);
	int hover = -1;
	for (int index = 0; index < shown; index++) {
		int x = left + (int)(index * (bw + gap) * _Scale);
		if (mouse.X >= x && mouse.X < x + (int)(bw * _Scale) && mouse.Y >= top && mouse.Y < top + height) hover = index;
	}
	for (int index = 0; index < shown; index++) {
		HudCmdStruct const & cmd = _Cmds[_CmdShown[index]];
		key = Hash_Add(Hash_Add(Hash_Add(key, (unsigned)cmd.ID), cmd.Enabled ? 1u : 0u), cmd.On ? 1u : 0u);
		key = Hash_Add(key, (hover == index) ? 1u : 0u);
		key = Hash_Text(key, cmd.Key);
	}
	key = Hash_Add(key, Options.ShowKeyHints ? 1u : 0u);
	if (key != _CmdKey) {
		_CmdKey = key;
		_Over->Set_Transform(_Scale, 0.0f, 0.0f);
		_Over->Set_Clip(0.0f, 0.0f, boxw, bh);
		_Over->Fill(0.0f, 0.0f, boxw, bh, SHELL_PANEL);
		for (int index = 0; index < shown; index++) {
			HudCmdStruct const & cmd = _Cmds[_CmdShown[index]];
			float x = index * (bw + gap);
			bool over = (hover == index) && cmd.Enabled;
			unsigned ink = !cmd.Enabled ? SHELL_RULE2 : (cmd.On ? Accent_Text() : SHELL_WHITE);
			_Over->Fill(x, 0.0f, bw, bh, cmd.On ? SHELL_PANEL2 : SHELL_PANEL);
			Draw_Icon(*_Over, cmd.Glyph, x, 6.0f, bw, bh - 34.0f, ink, 0.62f);
			float size = Fit_Size(*_Over, cmd.Label, SHELL_FONT_BODY_BOLD, 22.0f, 14.0f, bw - 12.0f);
			_Over->Text(x + bw / 2.0f, bh - 32.0f, cmd.Label, SHELL_FONT_BODY_BOLD, size, ink, SHELL_ALIGN_CENTER);
			if (Options.ShowKeyHints && cmd.Key[0] != '\0') {
				float chipw = _Over->Measure(cmd.Key, SHELL_FONT_MONO, 18.0f) + 12.0f;
				_Over->Fill(x + bw - chipw - 5.0f, 5.0f, chipw, 26.0f, SHELL_PANEL2);
				_Over->Text(x + bw - chipw / 2.0f - 5.0f, 7.0f, cmd.Key, SHELL_FONT_MONO, 18.0f, cmd.Enabled ? SHELL_WHITE : SHELL_RULE2, SHELL_ALIGN_CENTER);
			}
			_Over->Frame(x, 0.0f, bw, bh, 2.0f, over ? SHELL_WHITE : (cmd.On ? accent : SHELL_RULE));
		}
		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, width, height, *_CmdGadget.Image, 0, 0);
	}
	_CmdGadget.X = left;
	_CmdGadget.Y = top;
	_CmdGadget.Width = width;
	_CmdGadget.Height = height;
	_CmdGadget.IsArmed = true;
	_CmdShownCount = shown;
	for (int index = 0; index < shown; index++) {
		_CmdRects[index] = Rect(left + (int)(index * (bw + gap) * _Scale), top, (int)(bw * _Scale), height);
	}
}


/// <summary>
/// The taunt menu's panel: where it is on the screen, and how it is laid out.
/// </summary>
float const HUD_TAUNT_W = 1100.0f;
float const HUD_TAUNT_HEAD = 76.0f;
float const HUD_TAUNT_ROW = 64.0f;
HudClickClass _TauntGadget;					// Takes every click while the menu is open.
HudOverlayClass _TauntView;					// Carries the panel's picture.
unsigned long long _TauntKey = 0;
DSurface * _TauntImage = nullptr;
Rect _TauntBox(0, 0, 0, 0);
int const HUD_TAUNT_MUTE = 1000;			// The row number Taunt_Row gives the mute row.
int _TauntCount = 0;						// How many taunts the side has.
int _TauntVisible = 0;						// How many rows fit the panel.
int _TauntScroll = 0;						// The first taunt shown.


/// <summary>
/// Which row of the taunt menu a point is over: 0 to 7 a taunt, 8 the mute row, -1 the panel
/// itself, -2 outside it.
/// </summary>
int Taunt_Row(Point2D const & xy)
{
	if (_TauntBox.Width <= 0 || xy.X < _TauntBox.X || xy.X >= _TauntBox.X + _TauntBox.Width || xy.Y < _TauntBox.Y || xy.Y >= _TauntBox.Y + _TauntBox.Height) {
		return(-2);
	}
	float y = (xy.Y - _TauntBox.Y) / _Scale - HUD_TAUNT_HEAD;
	if (y < 0.0f) return(-1);
	int row = (int)(y / HUD_TAUNT_ROW);
	if (row < _TauntVisible) {
		return(_TauntScroll + row < _TauntCount ? _TauntScroll + row : -1);
	}
	return(row == std::max(_TauntVisible, 1) ? HUD_TAUNT_MUTE : -1);
}


/// <summary>
/// The taunt menu's click handler. Everything is taken while the menu is open: a click on a
/// taunt sends it, the mute row flips the setting, and a click outside the panel or a right
/// click closes it.
/// </summary>
bool Taunt_Click(unsigned flags)
{
	if (!_TauntIsOn || Keyboard == NULL) {
		return(false);
	}
	bool pressed = (flags & (GadgetClass::LEFTPRESS|GadgetClass::LEFTRELEASE|GadgetClass::RIGHTPRESS|GadgetClass::RIGHTRELEASE)) != 0;
	if (!pressed) {
		return(false);
	}
	if (flags & GadgetClass::RIGHTPRESS) {
		_TauntIsOn = false;
	} else if (flags & GadgetClass::LEFTPRESS) {
		int row = Taunt_Row(Point2D(Keyboard->MouseQX, Keyboard->MouseQY));
		if (row == -2) {
			_TauntIsOn = false;
		} else if (row >= 0 && row < _TauntCount) {
			if (Taunt_Cooldown_Ms() == 0) {
				Taunt_Send(row);
				_TauntIsOn = false;
			} else {
				Sound_Effect(Rule->ScoldSound);
			}
		} else if (row == HUD_TAUNT_MUTE) {
			Taunt_Set_Muted(!Taunt_Is_Muted());
		}
	}
	return(true);
}


/// <summary>
/// Opens or closes the taunt menu.
/// </summary>
void Taunt_Toggle(void)
{
	if (!Hud_Active() || !Taunt_Available()) {
		_TauntIsOn = false;
		return;
	}
	_TauntIsOn = !_TauntIsOn;
	_TauntScroll = 0;
	_TauntKey = 0;
	_LogIsOn = false;
}


/// <summary>
/// Keeps the taunt menu: a panel over the battlefield listing the taunts of the player's side
/// (EVA for GDI, CABAL for Nod) with their numbers, voice categories, words and keys, greyed
/// with a countdown while a taunt was sent too lately, and a row to mute other players'
/// taunts. A list taller than the panel scrolls with the wheel. It is drawn again only when
/// something it shows changes.
/// </summary>
void Update_Taunt(void)
{
	_TauntGadget.Width = 0;
	_TauntGadget.Height = 0;
	_TauntView.Width = 0;
	_TauntView.Height = 0;
	_TauntBox = Rect(0, 0, 0, 0);
	if (_TauntIsOn && (!Taunt_Available() || !GameActive || Debug_Map || CompositeSurface == NULL)) {
		_TauntIsOn = false;
	}
	if (!_TauntIsOn) {
		_TauntKey = 0;
		return;
	}
	bool nod = Player_Is_Nod();
	_TauntCount = Taunt_Count(nod);
	float const maxh = Tactical_Screen_Rect().Height / _Scale - 40.0f;
	int fit = (int)((maxh - HUD_TAUNT_HEAD - HUD_TAUNT_ROW - 20.0f) / HUD_TAUNT_ROW);
	_TauntVisible = std::max(0, std::min(_TauntCount, fit));
	_TauntScroll = std::clamp(_TauntScroll, 0, std::max(0, _TauntCount - _TauntVisible));
	float const boxh = HUD_TAUNT_HEAD + HUD_TAUNT_ROW * (std::max(_TauntVisible, 1) + 1) + 20.0f;
	int width = (int)ceilf(HUD_TAUNT_W * _Scale);
	int height = (int)ceilf(boxh * _Scale);
	if (width > Tactical_Screen_Rect().Width || height > Tactical_Screen_Rect().Height || !Ready_Overlay(_TauntView, width, height)) {
		return;
	}
	if (_TauntView.Image != _TauntImage) {
		_TauntImage = _TauntView.Image;
		_TauntKey = 0;
	}
	int x = Tactical_Screen_Rect().X + (Tactical_Screen_Rect().Width - width) / 2;
	int y = Tactical_Screen_Rect().Y + (Tactical_Screen_Rect().Height - height) / 2;
	_TauntBox = Rect(x, y, width, height);

	unsigned wait = Taunt_Cooldown_Ms();
	bool muted = Taunt_Is_Muted();
	Point2D mouse = Hud_Pointer();
	int hover = Taunt_Row(mouse);

	struct TauntRowStruct {
		char Text[100];
		char Category[16];
		std::string Key;
	};
	std::vector<TauntRowStruct> rows(_TauntVisible);
	unsigned long long hash = 1469598103934665603ULL;
	hash = Hash_Add(hash, (unsigned)width);
	hash = Hash_Add(hash, Accent());
	hash = Hash_Add(hash, (unsigned)((wait + 999) / 1000));
	hash = Hash_Add(hash, muted ? 1u : 0u);
	hash = Hash_Add(hash, (unsigned)(hover + 3));
	hash = Hash_Add(hash, (unsigned)(_TauntScroll * 64 + _TauntCount));
	_Over->Set_Transform(_Scale, 0.0f, 0.0f);
	bool scrolls = false;
	float const textroom = HUD_TAUNT_W - 24.0f - 64.0f - 150.0f - 190.0f;
	for (int row = 0; row < _TauntVisible; row++) {
		int index = _TauntScroll + row;
		Taunt_Text(index, rows[row].Text, sizeof(rows[row].Text));
		Taunt_Category(index, rows[row].Category, sizeof(rows[row].Category));
		Upper(rows[row].Category);
		if (index < TAUNT_COUNT) {
			char name[16];
			sprintf(name, "Taunt%d", index + 1);
			rows[row].Key = Command_Key(Find_Command(name));
		}
		hash = Hash_Text(hash, rows[row].Text);
		hash = Hash_Text(hash, rows[row].Category);
		hash = Hash_Text(hash, rows[row].Key.c_str());
		if (_Over->Measure(rows[row].Text, SHELL_FONT_BODY, 26.0f) > textroom) {
			scrolls = true;
		}
	}
	if (scrolls) {
		hash = Hash_Add(hash, timeGetTime() / 100);
	}
	if (hash != _TauntKey) {
		_TauntKey = hash;
		unsigned accent = Accent();
		float const boxw = HUD_TAUNT_W;
		_Over->Set_Clip(0.0f, 0.0f, boxw, boxh);
		_Over->Fill(0.0f, 0.0f, boxw, boxh, SHELL_PANEL);
		_Over->Fill(0.0f, 0.0f, boxw, HUD_TAUNT_HEAD, accent);
		Draw_Glyph(*_Over, nod ? GLYPH_NOD : GLYPH_GDI, 18.0f, 14.0f, 48.0f, 4.0f, SHELL_BLACK);
		_Over->Text(82.0f, 20.0f, nod ? "CABAL" : "EVA", SHELL_FONT_DISPLAY, 38.0f, SHELL_BLACK, SHELL_ALIGN_LEFT, 0.08f);
		char state[48];
		if (_TauntCount <= 0) {
			strcpy(state, "NO VOICE DATA");
		} else if (wait > 0) {
			sprintf(state, "NEXT IN %u S", (wait + 999) / 1000);
		} else if (_TauntCount > _TauntVisible) {
			strcpy(state, "CLICK OR PRESS A NUMBER  -  WHEEL SCROLLS");
		} else {
			strcpy(state, "CLICK OR PRESS A NUMBER");
		}
		_Over->Text(boxw - 24.0f, 24.0f, state, SHELL_FONT_MONO, 24.0f, SHELL_BLACK, SHELL_ALIGN_RIGHT, 0.06f);
		if (_TauntCount <= 0) {
			_Over->Text(boxw / 2.0f, HUD_TAUNT_HEAD + 16.0f, "No taunt voice data installed", SHELL_FONT_BODY_BOLD, 28.0f, SHELL_MUTED, SHELL_ALIGN_CENTER);
		}
		for (int row = 0; row < _TauntVisible; row++) {
			int index = _TauntScroll + row;
			float top = HUD_TAUNT_HEAD + row * HUD_TAUNT_ROW;
			if (hover == index && wait == 0) {
				_Over->Fill(0.0f, top, boxw, HUD_TAUNT_ROW, SHELL_PANEL2);
			}
			_Over->Fill(14.0f, top + HUD_TAUNT_ROW - 2.0f, boxw - 28.0f, 2.0f, SHELL_RULE);
			unsigned ink = wait > 0 ? SHELL_RULE2 : SHELL_WHITE;
			char number[8];
			sprintf(number, "%d", index + 1);
			_Over->Fill(24.0f, top + 12.0f, 40.0f, 40.0f, wait > 0 ? SHELL_PANEL2 : accent);
			_Over->Text(44.0f, top + 14.0f, number, SHELL_FONT_MONO, index + 1 >= 10 ? 22.0f : 28.0f, wait > 0 ? SHELL_MUTED : SHELL_BLACK, SHELL_ALIGN_CENTER);
			// The voice category chip.
			float catw = 130.0f;
			_Over->Frame(80.0f, top + 14.0f, catw, 36.0f, 2.0f, wait > 0 ? SHELL_RULE : SHELL_MUTED);
			float catsize = Fit_Size(*_Over, rows[row].Category, SHELL_FONT_MONO, 20.0f, 12.0f, catw - 12.0f);
			_Over->Text(80.0f + catw / 2.0f, top + 18.0f, rows[row].Category, SHELL_FONT_MONO, catsize, wait > 0 ? SHELL_RULE2 : Accent_Text(), SHELL_ALIGN_CENTER);
			float textx = 80.0f + catw + 16.0f;
			float size = 26.0f;
			float top2 = top + (HUD_TAUNT_ROW - size * 1.35f) / 2.0f;
			if (_Over->Measure(rows[row].Text, SHELL_FONT_BODY, size) <= textroom) {
				_Over->Text(textx, top2, rows[row].Text, SHELL_FONT_BODY, size, ink);
			} else {
				Scroll_Text(*_Over, textx, top2, textroom, size * 1.5f, rows[row].Text, SHELL_FONT_BODY, size, ink, 0.0f, 0.0f, boxw, boxh);
			}
			if (!rows[row].Key.empty()) {
				float chipw = _Over->Measure(rows[row].Key.c_str(), SHELL_FONT_MONO, 22.0f) + 20.0f;
				_Over->Frame(boxw - 24.0f - chipw, top + 14.0f, chipw, 36.0f, 2.0f, SHELL_RULE2);
				_Over->Text(boxw - 24.0f - chipw / 2.0f, top + 18.0f, rows[row].Key.c_str(), SHELL_FONT_MONO, 22.0f, ink, SHELL_ALIGN_CENTER);
			}
		}
		if (_TauntCount > _TauntVisible && _TauntVisible > 0) {
			// A scroll thumb down the right edge.
			float trackh = _TauntVisible * HUD_TAUNT_ROW;
			float thumbh = std::max(24.0f, trackh * _TauntVisible / _TauntCount);
			float thumby = HUD_TAUNT_HEAD + (trackh - thumbh) * _TauntScroll / std::max(1, _TauntCount - _TauntVisible);
			_Over->Fill(boxw - 8.0f, thumby, 5.0f, thumbh, SHELL_MUTED);
		}
		float mutetop = HUD_TAUNT_HEAD + std::max(_TauntVisible, 1) * HUD_TAUNT_ROW;
		if (hover == HUD_TAUNT_MUTE) {
			_Over->Fill(0.0f, mutetop, boxw, HUD_TAUNT_ROW, SHELL_PANEL2);
		}
		float msize = 26.0f;
		_Over->Text(24.0f, mutetop + (HUD_TAUNT_ROW - msize * 1.35f) / 2.0f, "Mute taunts from other players", SHELL_FONT_BODY_BOLD, msize, SHELL_WHITE);
		_Over->Frame(boxw - 24.0f - 110.0f, mutetop + 12.0f, 110.0f, 40.0f, 2.0f, muted ? SHELL_RED : SHELL_GREEN);
		_Over->Text(boxw - 24.0f - 55.0f, mutetop + 16.0f, muted ? "MUTED" : "ON", SHELL_FONT_MONO, 24.0f, muted ? SHELL_RED : SHELL_GREEN, SHELL_ALIGN_CENTER);
		_Over->Frame(0.0f, 0.0f, boxw, boxh, 3.0f, accent);
		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, width, height, *_TauntView.Image, 0, 0);
	}

	_TauntView.X = x;
	_TauntView.Y = y;
	_TauntView.Width = width;
	_TauntView.Height = height;
	_TauntView.IsArmed = true;
	_TauntGadget.X = 0;
	_TauntGadget.Y = 0;
	_TauntGadget.Width = CompositeSurface->Get_Width();
	_TauntGadget.Height = CompositeSurface->Get_Height();
}


// The achievement unlock notice; local to this client like the other readouts.
HudOverlayClass _AchGadget;
std::vector<std::string> _AchQueue;
std::string _AchShown;
unsigned _AchUntil = 0;			// The notice in view stays until then,
unsigned _AchNext = 0;			// and the next one may come up from then.
unsigned long long _AchKey = 0;
DSurface * _AchImage = nullptr;
unsigned const ACH_TOAST_MS = 4500;
unsigned const ACH_TOAST_GAP_MS = 400;

/// <summary>
/// Shows each achievement the local player earns as a notice at the top centre of the
/// battlefield, one after another, below whichever of the mission timer, the hill or drop
/// readout and the superweapon watch would otherwise share its place. Reads no game state
/// beyond where those readouts are.
/// </summary>
void Update_Achievement_Toast(void)
{
	_AchGadget.Width = 0;
	_AchGadget.Height = 0;
	if (!GameActive || !ScenarioActive || Debug_Map || PlayerPtr == NULL || CompositeSurface == NULL || !_IsLaidOut) {
		// What a match left unshown is on its score screen; the next match starts clear.
		if (!ScenarioActive) {
			_AchQueue.clear();
			_AchShown.clear();
		}
		_AchKey = 0;
		return;
	}

	for (std::string const & id : Achievements_Take_Unlocked()) {
		_AchQueue.push_back(id);
	}
	unsigned const now = timeGetTime();
	std::vector<std::string> const earned = Achievements_Match_Earned();
	// Cheats taking back what the match earned take the notice in view with them.
	bool const revoked = !_AchShown.empty() && std::find(earned.begin(), earned.end(), _AchShown) == earned.end();
	if (!_AchShown.empty() && ((int)(now - _AchUntil) >= 0 || revoked)) {
		_AchShown.clear();
		_AchNext = now + ACH_TOAST_GAP_MS;
	}
	if (_AchShown.empty()) {
		// Only what this match earned; anything older left in the queue is dropped.
		while (!_AchQueue.empty() && std::find(earned.begin(), earned.end(), _AchQueue.front()) == earned.end()) {
			_AchQueue.erase(_AchQueue.begin());
		}
		if (_AchQueue.empty() || (int)(now - _AchNext) < 0) {
			return;
		}
		_AchShown = _AchQueue.front();
		_AchQueue.erase(_AchQueue.begin());
		_AchUntil = now + ACH_TOAST_MS;
		_AchKey = 0;
		VocType notify = VocClass::From_Name("Notify");
		Sound_Effect(notify != VOC_NONE ? notify : Rule->GenericClick, 0.5f);
		// Only the first notice of a run that follows on gap after gap is spoken.
		if (now - _AchNext > 1000u) {
			Speak(VOX_ACHIEVEMENT_UNLOCKED);
		}
	}

	int index = -1;
	for (int at = 0; at < Achievements_Count(); at++) {
		if (Achievements_Def(at)->Id == _AchShown) index = at;
	}
	AchievementDefType const * def = Achievements_Def(index);
	if (def == NULL) {
		_AchShown.clear();
		return;
	}

	float const boxw = 760.0f;
	float const boxh = 140.0f;
	int width = (int)ceilf(boxw * _Scale);
	int height = (int)ceilf(boxh * _Scale);
	if (width > Tactical_Screen_Rect().Width || height > Tactical_Screen_Rect().Height || !Ready_Overlay(_AchGadget, width, height)) {
		return;
	}

	int const waiting = (int)_AchQueue.size();
	unsigned long long key = 1469598103934665603ULL;
	key = Hash_Text(key, _AchShown.c_str());
	key = Hash_Add(key, (unsigned)waiting);
	key = Hash_Add(key, (unsigned)width);
	if (_AchGadget.Image != _AchImage) {
		_AchImage = _AchGadget.Image;
		_AchKey = 0;
	}
	if (key != _AchKey) {
		_AchKey = key;
		unsigned const metal = def->Tier == ACH_TIER_SINGLE ? SHELL_SOFT : Shell_Rank_Color(def->Tier == ACH_TIER_GOLD ? SHELL_RANK_GOLD : (def->Tier == ACH_TIER_SILVER ? SHELL_RANK_SILVER : SHELL_RANK_BRONZE));
		_Over->Set_Transform(_Scale, 0.0f, 0.0f);
		_Over->Set_Clip(0.0f, 0.0f, boxw, boxh);
		_Over->Fill(0.0f, 0.0f, boxw, boxh, SHELL_PANEL);
		_Over->Fill(0.0f, 0.0f, 8.0f, boxh, metal);
		Shell_Draw_Achievement_Badge(*_Over, index, 32.0f + 50.0f, boxh / 2.0f, 50.0f);
		float const tx = 32.0f + 100.0f + 28.0f;
		float const tw = boxw - tx - 24.0f;
		_Over->Text(tx, 16.0f, "ACHIEVEMENT UNLOCKED", SHELL_FONT_MONO, 20.0f, metal, SHELL_ALIGN_LEFT, 0.14f);
		if (waiting > 0) {
			char more[16];
			sprintf(more, "+%d", waiting);
			_Over->Text(boxw - 24.0f, 16.0f, more, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.1f);
		}
		float size = 34.0f;
		std::string name = Shell_Achievement_Fit(*_Over, def->Name.c_str(), SHELL_FONT_DISPLAY, size, 22.0f, tw);
		_Over->Text(tx, 44.0f + (34.0f - size) * 0.5f, name.c_str(), SHELL_FONT_DISPLAY, size, SHELL_WHITE);
		size = 20.0f;
		std::string line = Shell_Achievement_Fit(*_Over, def->Description.c_str(), SHELL_FONT_BODY, size, 15.0f, tw);
		_Over->Text(tx, 96.0f + (20.0f - size) * 0.5f, line.c_str(), SHELL_FONT_BODY, size, SHELL_SOFT);
		_Over->Frame(0.0f, 0.0f, boxw, boxh, 2.0f, SHELL_RULE2);
		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, width, height, *_AchGadget.Image, 0, 0);
	}

	// Centred, and below every top readout it would otherwise overlap.
	int const x = Tactical_Screen_Rect().X + (Tactical_Screen_Rect().Width - width) / 2;
	int y = Tactical_Screen_Rect().Y + (int)(28.0f * _Scale);
	HudOverlayClass const * above[] = {&_TimerGadget, &_HillGadget, &_TimedGadget, &_WatchGadget, &_HordeVoteGadget};
	for (HudOverlayClass const * gadget : above) {
		if (gadget->Width > 0 && gadget->X < x + width && gadget->X + gadget->Width > x) {
			y = std::max(y, gadget->Y + gadget->Height + (int)(12.0f * _Scale));
		}
	}
	if (y + height > Tactical_Screen_Rect().Y + Tactical_Screen_Rect().Height) {
		return;
	}
	_AchGadget.X = x;
	_AchGadget.Y = y;
	_AchGadget.Width = width;
	_AchGadget.Height = height;
	_AchGadget.IsArmed = true;
}


/// <summary>
/// While spawn segments are warned or letting soldiers in, a chip in the horde's colour at the
/// tactical view's edge points at each one that lies off the view. It keeps clear of the top
/// readouts placed this frame. Render only; the pulse runs on the wall clock.
/// </summary>
void Update_Horde_Arrows(void)
{
	for (HudOverlayClass & gadget : _HordeArrows) {
		gadget.Width = 0;
		gadget.Height = 0;
	}
	HordeStatusType state{};
	HordeStatusType const * status = &state;
	if (!GameActive || !ScenarioActive || Debug_Map || PlayerPtr == NULL || CompositeSurface == NULL || !_IsLaidOut || TacticalMap == NULL
		|| !Horde::Status(state) || !status->ShowEntries || status->EntryCount <= 0) {
		return;
	}
	HouseClass const * horde = NULL;
	for (int index = 0; index < Houses.Count() && horde == NULL; index++) {
		if (Horde::Is_Horde(Houses[index])) horde = Houses[index];
	}
	if (horde == NULL) {
		return;
	}

	float const chip = 44.0f;
	int const size = (int)ceilf(chip * _Scale);
	int const margin = (int)(16.0f * _Scale);
	// Chip corners stay inside the view, below the message lines at its top left and above the command bar.
	int const left = margin;
	int const top = (int)(120.0f * _Scale);
	int const right = Tactical_Screen_Rect().Width - margin - size;
	int bottom = Tactical_Screen_Rect().Height - margin - size;
	if (_BarGadget.Width > 0 && _BarGadget.Y < Tactical_Screen_Rect().Y + Tactical_Screen_Rect().Height) {
		bottom = std::min(bottom, _BarGadget.Y - Tactical_Screen_Rect().Y - margin - size);
	}
	if (right <= left || bottom <= top) {
		return;
	}
	std::vector<Rect> keepout;
	HudOverlayClass const * above[] = {&_TimerGadget, &_HillGadget, &_TimedGadget, &_WatchGadget, &_AchGadget, &_HordeVoteGadget};
	int striptop = Tactical_Screen_Rect().Y + margin;
	for (HudOverlayClass const * gadget : above) {
		if (gadget->Width > 0) {
			keepout.push_back(Rect(gadget->X, gadget->Y, gadget->Width, gadget->Height));
			if (gadget != &_WatchGadget) striptop = std::max(striptop, gadget->Y + gadget->Height + margin);
		}
	}
	// The message strip at the top left may be pushed below the top centre readouts.
	if (_MsgWidth > 0 && _MsgHeight > 0) {
		keepout.push_back(Rect(Tactical_Screen_Rect().X, Tactical_Screen_Rect().Y, margin * 2 + _MsgWidth, striptop + _MsgHeight - Tactical_Screen_Rect().Y));
	}
	// The super weapon cards and the selection command panel sit above the bar, bottom left and right.
	for (HudClickClass const * gadget : {&_SuperGadget, &_CmdGadget}) {
		if (gadget->Width > 0 && gadget->Height > 0) keepout.push_back(Rect(gadget->X, gadget->Y, gadget->Width, gadget->Height));
	}
	auto blocked = [&](int x, int y) -> Rect const * {
		for (Rect const & area : keepout) {
			if (area.X < x + size && area.X + area.Width > x && area.Y < y + size && area.Y + area.Height > y) {
				return(&area);
			}
		}
		return(nullptr);
	};

	unsigned const now = timeGetTime();
	int const pulse = (int)((now / 120) % 8) < 4 ? (int)((now / 120) % 4) : 3 - (int)((now / 120) % 4);
	unsigned const colour = Watch_Colour(horde);
	float const midx = (left + right) / 2.0f + size / 2.0f;
	float const midy = (top + bottom) / 2.0f + size / 2.0f;
	float const halfw = (right - left) / 2.0f;
	float const halfh = (bottom - top) / 2.0f;
	int shown = 0;
	for (int at = 0; at < status->EntryCount && shown < HORDE_ARROWS; at++) {
		Coord where = Cell(status->EntryX[at], status->EntryY[at]).As_Coord();
		where.Z = Map.Get_Height_GL(where);
		Point2D pixel;
		TacticalMap->Coord_To_Pixel(where, pixel);
		pixel = Observer_Zoom_View_To_Screen(pixel + TacticalRect.Top_Left()) - Tactical_Screen_Rect().Top_Left();	// Screen pixels under a zoomed observer view.
		if (pixel.X >= 0 && pixel.Y >= 0 && pixel.X < Tactical_Screen_Rect().Width && pixel.Y < Tactical_Screen_Rect().Height) {
			continue;
		}
		float const dx = pixel.X - midx;
		float const dy = pixel.Y - midy;
		if (fabsf(dx) < 1.0f && fabsf(dy) < 1.0f) {
			continue;
		}
		float const reach = std::min(fabsf(dx) > 0.5f ? halfw / fabsf(dx) : 1e9f, fabsf(dy) > 0.5f ? halfh / fabsf(dy) : 1e9f);
		bool const side = fabsf(dx) * halfh > fabsf(dy) * halfw;	// On the left or right edge rather than the top or bottom.
		int x = (int)(midx + dx * reach - size / 2.0f);
		int y = (int)(midy + dy * reach - size / 2.0f);
		x = std::clamp(x, left, right);
		y = std::clamp(y, top, bottom);
		// Slide along the edge past a readout in the way; give up if that does not clear it.
		if (Rect const * area = blocked(Tactical_Screen_Rect().X + x, Tactical_Screen_Rect().Y + y)) {
			if (side) {
				bool const low = area->Y + area->Height / 2 > Tactical_Screen_Rect().Y + Tactical_Screen_Rect().Height / 2;
				y = std::clamp(low ? area->Y - Tactical_Screen_Rect().Y - margin - size : area->Y + area->Height - Tactical_Screen_Rect().Y + margin, top, bottom);
			} else {
				int const before = area->X - Tactical_Screen_Rect().X - margin - size;
				int const after = area->X + area->Width - Tactical_Screen_Rect().X + margin;
				x = std::clamp(abs(before - x) <= abs(after - x) ? before : after, left, right);
			}
			if (blocked(Tactical_Screen_Rect().X + x, Tactical_Screen_Rect().Y + y) != nullptr) {
				continue;
			}
		}

		HudOverlayClass & gadget = _HordeArrows[shown];
		if (!Ready_Overlay(gadget, size, size)) {
			break;
		}
		float const angle = atan2f(dy, dx);
		int const degrees = ((int)lroundf(angle * 57.29578f) + 360) % 360;
		unsigned long long key = 1469598103934665603ULL;
		key = Hash_Add(key, (unsigned)size);
		key = Hash_Add(key, colour);
		key = Hash_Add(key, (unsigned)degrees);
		key = Hash_Add(key, (unsigned)pulse);
		if (gadget.Image != _HordeArrowImage[shown]) {
			_HordeArrowImage[shown] = gadget.Image;
			_HordeArrowKey[shown] = 0;
		}
		if (key != _HordeArrowKey[shown]) {
			_HordeArrowKey[shown] = key;
			float const c = chip / 2.0f;
			float const ux = cosf(degrees / 57.29578f);
			float const uy = sinf(degrees / 57.29578f);
			float const tri[6] = {c + ux * 15.0f, c + uy * 15.0f, c - ux * 9.0f - uy * 12.0f, c - uy * 9.0f + ux * 12.0f, c - ux * 9.0f + uy * 12.0f, c - uy * 9.0f - ux * 12.0f};
			_Over->Set_Transform(_Scale, 0.0f, 0.0f);
			_Over->Set_Clip(0.0f, 0.0f, chip, chip);
			_Over->Fill(0.0f, 0.0f, chip, chip, SHELL_PANEL);
			_Over->Polygon_Any(tri, 3, colour, 150 + pulse * 35);
			_Over->Frame(0.0f, 0.0f, chip, chip, 2.0f, colour, 150 + pulse * 35);
			_Over->Clear_Clip();
			_Over->Sync();
			Copy_Canvas(*_Over, 0, 0, size, size, *gadget.Image, 0, 0);
		}
		gadget.X = Tactical_Screen_Rect().X + x;
		gadget.Y = Tactical_Screen_Rect().Y + y;
		gadget.Width = size;
		gadget.Height = size;
		gadget.IsArmed = true;
		keepout.push_back(Rect(gadget.X, gadget.Y, size, size));
		shown++;
	}
}


/// <summary>
/// Carries the announcer caption strip. The strip blends its own pixels (the player's plate
/// setting), so unlike the other readouts it has no picture of its own.
/// </summary>
class HudCaptionClass : public HudOverlayClass
{
	public:
		HudCaptionClass(void) : HudOverlayClass(0), Block(nullptr) {}

		virtual int Draw_Me(int forced = false) override
		{
			if (IsArmed && Block != nullptr && Block->Is_Valid() && Width > 0 && Height > 0 && CompositeSurface != NULL) {
				IsArmed = false;
				Caption_Block_Blit(*CompositeSurface, *Block, X, Y);
			}
			return(GadgetClass::Draw_Me(forced));
		}

		CaptionBlockType const * Block;
};

HudCaptionClass _SayGadget;
CaptionBlockType _SayBlock;
unsigned _SaySerial = 0;
int _SayWidth = 0;
int _SayFont = 0;
int _SaySpeakers = -1;

/// <summary>
/// Shows the lines the announcer and the mission voices have just spoken as text, bottom centre
/// of the battlefield, when Announcer captions is on. It sits above the superweapon cards and the
/// command buttons if it would meet them. Reads no game state.
/// </summary>
void Update_Say_Caption(void)
{
	_SayGadget.Width = 0;
	_SayGadget.Height = 0;
	if (!ScenarioActive) {
		Speech_Caption_Clear();
	}
	if (!AccessOptions.AnnouncerCaptions || !GameActive || !ScenarioActive || Debug_Map || CompositeSurface == NULL || !_IsLaidOut || Spawner_Frame_Checksum()) {
		return;
	}

	unsigned serial = 0;
	CaptionCueType const * cue = Speech_Caption_Current(serial);
	if (cue == nullptr) {
		return;
	}
	int const width = std::max(64, Tactical_Screen_Rect().Width * 70 / 100);
	int const font = Caption_Font_Px(CompositeSurface->Get_Height());
	if (serial != _SaySerial || width != _SayWidth || font != _SayFont || AccessOptions.CaptionSpeakers != _SaySpeakers) {
		_SaySerial = serial;
		_SayWidth = width;
		_SayFont = font;
		_SaySpeakers = AccessOptions.CaptionSpeakers;
		// When the lines on show wrap past the strip, the oldest go, so the newest is never the one cut.
		CaptionCueType shown = *cue;
		while (shown.Lines.size() > 1 && Caption_Cue_Line_Count(shown, width, font) > 4) {
			shown.Lines.erase(shown.Lines.begin());
		}
		Caption_Block_Build(_SayBlock, shown, width, font, 4);
	}
	if (!_SayBlock.Is_Valid()) {
		return;
	}

	int const x = Tactical_Screen_Rect().X + (Tactical_Screen_Rect().Width - _SayBlock.Width) / 2;
	int bottom = (_BarGadget.Width > 0) ? _BarGadget.Y : CompositeSurface->Get_Height();
	bottom = std::min(bottom, Tactical_Screen_Rect().Y + Tactical_Screen_Rect().Height);
	int y = bottom - _SayBlock.Height - (int)(16.0f * _Scale);
	HudOverlayClass const * below[] = {&_SuperGadget, &_CmdGadget};
	for (HudOverlayClass const * gadget : below) {
		if (gadget->Width > 0 && gadget->X < x + _SayBlock.Width && gadget->X + gadget->Width > x && gadget->Y < y + _SayBlock.Height && gadget->Y + gadget->Height > y) {
			y = gadget->Y - _SayBlock.Height - (int)(8.0f * _Scale);
		}
	}
	if (y < Tactical_Screen_Rect().Y) {
		return;
	}
	_SayGadget.Block = &_SayBlock;
	_SayGadget.X = x;
	_SayGadget.Y = y;
	_SayGadget.Width = _SayBlock.Width;
	_SayGadget.Height = _SayBlock.Height;
	_SayGadget.IsArmed = true;
}


/// <summary>
/// Keeps the HUD's tooltip: a panel beside the sidebar for the piece the mouse rests on.
/// It is drawn again only when the piece or what it says changes.
/// </summary>
void Update_Tip(void)
{
	_TipGadget.Width = 0;
	_TipGadget.Height = 0;
	std::string title;
	std::string key;
	std::string stats;
	std::string body;

	// With nothing under the mouse, a carried pavement brush explains itself here (paveplan.h).
	bool const explainer = _Hover < 0 && GameActive && !Debug_Map && PavePlan::Explainer(title, stats, body);
	if (explainer) {
		_TipPlus = 0;
		_TipMinus = 0;
	} else if (_Hover < 0 || (timeGetTime() - _HoverSince) < HUD_TIP_DELAY || !GameActive || Debug_Map) {
		_TipKey = 0;
		return;
	} else if (!Tip_Content(_Hover, _HoverPart, title, key, stats, body)) {
		_TipKey = 0;
		return;
	}

	float const pad = 18.0f;
	if (!Ready_Overlay(_TipGadget, (int)ceilf(460.0f * _Scale), 1)) {
		return;
	}

	/*
	**	Break the body into lines that fit the panel. A body too long for the usual panel
	**	gets a wider one, and the panel grows to hold every line.
	*/
	std::vector<std::string> lines;
	auto wrap = [&](float room) {
		lines.clear();
		std::string line;
		size_t at = 0;
		while (at < body.size()) {
			size_t space = body.find(' ', at);
			std::string word = body.substr(at, space == std::string::npos ? std::string::npos : space - at);
			std::string trial = line.empty() ? word : line + " " + word;
			if (!line.empty() && _Over->Measure(trial.c_str(), SHELL_FONT_BODY, 26.0f) > room) {
				lines.push_back(line);
				line = word;
			} else {
				line = trial;
			}
			if (space == std::string::npos) break;
			at = space + 1;
		}
		if (!line.empty()) lines.push_back(line);
	};
	_Over->Set_Transform(_Scale, 0.0f, 0.0f);
	float boxw = 460.0f;
	wrap(boxw - pad * 2.0f);
	if (lines.size() > 2) {
		boxw = 560.0f;
		wrap(boxw - pad * 2.0f);
	}
	if (lines.size() > 7) {
		boxw = 680.0f;
		wrap(boxw - pad * 2.0f);
	}

	float const headh = 60.0f;
	float boxh = headh + (stats.empty() ? 0.0f : 44.0f) + ((_TipPlus > 0 || _TipMinus > 0) ? 44.0f : 0.0f) + lines.size() * 34.0f + ((stats.empty() && lines.empty()) ? 0.0f : 28.0f);
	float const maxh = std::max(360.0f, (CompositeSurface != NULL ? CompositeSurface->Get_Height() : _Height) / _Scale - 320.0f);
	boxh = std::min(boxh, maxh);
	int width = (int)ceilf(boxw * _Scale);
	int height = (int)ceilf(boxh * _Scale);
	if (!Ready_Overlay(_TipGadget, width, height)) {
		return;
	}

	unsigned long long hash = 1469598103934665603ULL;
	hash = Hash_Add(hash, (unsigned)_Hover);
	if (_Over->Measure(title.c_str(), SHELL_FONT_BODY_BOLD, 20.0f) > boxw - pad * 2.0f - 120.0f) {
		hash = Hash_Add(hash, timeGetTime() / 100);		// A title too long for the panel scrolls.
	}
	hash = Hash_Text(hash, title.c_str());
	hash = Hash_Text(hash, key.c_str());
	hash = Hash_Text(hash, stats.c_str());
	hash = Hash_Text(hash, body.c_str());
	hash = Hash_Add(Hash_Add(hash, (unsigned)_TipPlus), (unsigned)_TipMinus);
	hash = Hash_Add(hash, Accent());
	hash = Hash_Add(hash, (unsigned)width);
	if (hash != _TipKey) {
		_TipKey = hash;
		_Over->Set_Transform(_Scale, 0.0f, 0.0f);
		_Over->Set_Clip(0.0f, 0.0f, boxw, boxh);
		_Over->Fill(0.0f, 0.0f, boxw, boxh, SHELL_WHITE);
		_Over->Fill(0.0f, 0.0f, boxw, headh, Accent());
		float keywidth = 0.0f;
		if (!key.empty()) {
			keywidth = _Over->Measure(key.c_str(), SHELL_FONT_MONO, 26.0f) + 28.0f;
			_Over->Frame(boxw - pad - keywidth, 12.0f, keywidth, 36.0f, 2.0f, SHELL_BLACK);
			_Over->Text(boxw - pad - keywidth / 2.0f, 14.0f, key.c_str(), SHELL_FONT_MONO, 26.0f, SHELL_BLACK, SHELL_ALIGN_CENTER);
			keywidth += 14.0f;
		}
		float titlewidth = boxw - pad * 2.0f - keywidth;
		float size = Fit_Size(*_Over, title.c_str(), SHELL_FONT_BODY_BOLD, 30.0f, 20.0f, titlewidth);
		if (_Over->Measure(title.c_str(), SHELL_FONT_BODY_BOLD, size) <= titlewidth) {
			_Over->Text(pad, (headh - size * 1.35f) / 2.0f, title.c_str(), SHELL_FONT_BODY_BOLD, size, SHELL_BLACK);
		} else {
			Scroll_Text(*_Over, pad, (headh - size * 1.35f) / 2.0f, titlewidth, size * 1.5f, title.c_str(), SHELL_FONT_BODY_BOLD, size, SHELL_BLACK, 0.0f, 0.0f, boxw, boxh);
		}
		float y = headh + 12.0f;
		if (!stats.empty()) {
			float statsize = Fit_Size(*_Over, stats.c_str(), SHELL_FONT_MONO, 24.0f, 16.0f, boxw - pad * 2.0f);
			_Over->Text(pad, y, stats.c_str(), SHELL_FONT_MONO, statsize, SHELL_BLACK);
			y += 44.0f;
		}
		if (_TipPlus > 0 || _TipMinus > 0) {
			Draw_Power_Figure(*_Over, pad, y, _TipPlus, _TipMinus, 26.0f, 0x1E7A34, 0xB02A25);
			y += 44.0f;
		}
		for (std::string const & line : lines) {
			_Over->Text(pad, y, line.c_str(), SHELL_FONT_BODY, 26.0f, SHELL_BLACK);
			y += 34.0f;
		}
		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, width, height, *_TipGadget.Image, 0, 0);
	}

	int x;
	int y;
	if (explainer) {
		// Beside the sidebar at the top of the battlefield, clear of the cursor.
		x = SidebarRect.X - width - (int)(24.0f * _Scale);
		y = Tactical_Screen_Rect().Y + (int)(96.0f * _Scale);
	} else if (_Hover >= PIECE_COUNT + HUD_SUPER_HIT) {
		// A superweapon card's tooltip sits above the card.
		int over = _Hover - PIECE_COUNT - HUD_SUPER_HIT;
		if (over < 0 || over >= _SuperCount) {
			return;
		}
		x = std::clamp(_SuperRects[over].X, 0, std::max(0, CompositeSurface != NULL ? CompositeSurface->Get_Width() - width : 0));
		y = _SuperRects[over].Y - height - (int)(12.0f * _Scale);
	} else if (_Hover >= PIECE_COUNT) {
		// A bar button's tooltip sits above the bar.
		int over = _Hover - PIECE_COUNT;
		Rect anchor = Piece_Rect((over >= BAR_COUNT && over < BAR_COUNT + HUD_TEAMS) ? _TeamPieces[over - BAR_COUNT] : _BarPieces[std::min(over, (int)BAR_COUNT - 1)]);
		x = std::clamp(anchor.X, 0, std::max(0, CompositeSurface != NULL ? CompositeSurface->Get_Width() - width : 0));
		y = _BarGadget.Y - height - (int)(12.0f * _Scale);
	} else {
		Rect anchor = Piece_Rect(_Pieces[_Hover]);
		x = SidebarRect.X - width - (int)(24.0f * _Scale);
		y = std::clamp(anchor.Y, 0, std::max(0, _Height - height));
	}
	if (CompositeSurface == NULL || x < 0 || y < 0 || x + width > CompositeSurface->Get_Width() || y + height > CompositeSurface->Get_Height()) {
		return;
	}
	_TipGadget.X = x;
	_TipGadget.Y = y;
	_TipGadget.Width = width;
	_TipGadget.Height = height;
	_TipGadget.IsArmed = true;
}


/// <summary>
/// Is this a game the transmission may pause? Only solo play: a network game's simulation
/// must keep step with the other players.
/// </summary>
bool Tx_Pauses(void)
{
	return((Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH) && Spawner_Benchmark_Frames() <= 0);
}


/// <summary>
/// Puts the transmission away: the game's volume goes back up and the window is withdrawn.
/// </summary>
void Tx_Close(void)
{
	if (_TxVolume >= 0) {
		Audio.Set_Volume_All(_TxVolume);
		_TxVolume = -1;
	}
	_TxIsSpoken = false;
	_TxEndHolding = false;
	_TxMovie = nullptr;
	_TxGadget.Width = 0;
	_TxGadget.Height = 0;
	_TxGadget.IsArmed = false;
}


/// <summary>
/// Drops the movie at the head of the queue.
/// </summary>
void Tx_Drop(VQHandle * handle)
{
	Movie_Destroy(handle);
	IngameVQ.Delete(handle);
	delete handle;
	_TxMovie = nullptr;
}


/// <summary>
/// Dresses the transmission window for a movie: the frame, the header in the side's colour
/// and voice, and an empty playback bar. This is the only time the canvas draws; after it
/// only the movie's rectangle and the bar change.
/// </summary>
bool Tx_Dress(VQHandle * handle)
{
	int moview = handle->InitialRect.Width;
	int movieh = handle->InitialRect.Height;
	if (moview <= 0 || movieh <= 0 || CompositeSurface == NULL) {
		return(false);
	}

	/*
	**	The largest whole-number enlargement that leaves the window comfortably inside
	**	the battlefield (for classic 140x110 clips), or proportional fit for larger HD clips.
	*/
	int pad = std::max(2, (int)(20.0f * _Scale));
	int head = std::max(8, (int)(76.0f * _Scale));
	int foot = std::max(6, (int)(44.0f * _Scale));
	int barh = std::max(2, (int)(8.0f * _Scale));
	int row = Tx_Pauses() ? std::max(12, (int)(88.0f * _Scale)) : 0;		// REPLAY and RESUME, in solo play.
	int cap = 0;		// The caption strip under the picture, when this movie has a caption file.
	if (AccessOptions.CutsceneCaptions && handle->VQA != NULL && Caption_Track_For_Movie(handle->VQA->Get_Filename()) != nullptr) {
		cap = Caption_Block_Height(Caption_Font_Px(CompositeSurface->Get_Height()), 2);
	}
	int dispw = moview;
	int disph = movieh;
	int zoom = 1;
	if (moview <= 320 && movieh <= 240) {
		int const max_zoom = std::clamp((int)std::lround(2.0f * _Scale), 1, 4);
		zoom = std::min((Tactical_Screen_Rect().Width * 6 / 10) / moview, (Tactical_Screen_Rect().Height * 6 / 10) / movieh);
		zoom = std::clamp(zoom, 1, max_zoom);
		dispw = moview * zoom;
		disph = movieh * zoom;
	} else {
		Rect const & view = Tactical_Screen_Rect();
		int const outer = Tx_Pauses() ? std::max(4, (int)(20.0f * _Scale)) : 0;
		int availw = std::min(CompositeSurface->Get_Width() - pad * 2 - outer * 2, std::max(64, view.Width * 6 / 10));
		int availh = std::min(CompositeSurface->Get_Height() - head - cap - foot - row - outer * 2, std::max(64, view.Height * 6 / 10));
		double fit = std::min(1.0, std::min((double)availw / (double)moview, (double)availh / (double)movieh));
		dispw = std::max(32, (int)(moview * fit + 0.5));
		disph = std::max(32, (int)(movieh * fit + 0.5));
		zoom = 0;
	}
	int width = dispw + pad * 2;
	int height = head + disph + cap + foot + row;
	if (cap > 0 && height > CompositeSurface->Get_Height()) {
		height -= cap;
		cap = 0;
	}
	if (width > CompositeSurface->Get_Width() || height > CompositeSurface->Get_Height()) {
		return(false);
	}
	if (!Ready_Overlay(_TxGadget, width, height)) {
		return(false);
	}

	bool nod = Player_Is_Nod();
	unsigned accent = Accent();
	float dw = width / _Scale;
	float dh = height / _Scale;
	float headh = head / _Scale;
	_Over->Set_Transform(_Scale, 0.0f, 0.0f);
	_Over->Set_Clip(0.0f, 0.0f, dw, dh);
	_Over->Fill(0.0f, 0.0f, dw, dh, SHELL_PANEL);
	_Over->Fill(0.0f, 0.0f, dw, headh, SHELL_PANEL2);
	char const * voice = nod ? "CABAL" : "EVA";
	float voicew = _Over->Measure(voice, SHELL_FONT_DISPLAY, 30.0f, 0.1f) + 40.0f;
	if (voicew + 60.0f < dw) {
		_Over->Fill(0.0f, 0.0f, voicew, headh, accent);
		_Over->Text(voicew / 2.0f, (headh - 40.0f) / 2.0f, voice, SHELL_FONT_DISPLAY, 30.0f, SHELL_BLACK, SHELL_ALIGN_CENTER, 0.1f);
	} else {
		voicew = 0.0f;
	}
	char const * hint = "ESC TO SKIP";
	float hintw = _Over->Measure(hint, SHELL_FONT_MONO, 20.0f, 0.1f);
	float room = dw - voicew - 40.0f;
	char const * title = "INCOMING TRANSMISSION";
	float titlesize = Fit_Size(*_Over, title, SHELL_FONT_MONO, 28.0f, 12.0f, room, 0.16f);
	float titlew = _Over->Measure(title, SHELL_FONT_MONO, titlesize, 0.16f);
	if (titlew <= room) {
		_Over->Text(voicew + 20.0f, (headh - titlesize * 1.35f) / 2.0f, title, SHELL_FONT_MONO, titlesize, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.16f);
	}
	if (titlew + hintw + 60.0f <= room) {
		_Over->Text(dw - 20.0f, (headh - 27.0f) / 2.0f, hint, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.1f);
	}
	_Over->Fill(pad / _Scale, headh, dispw / _Scale, disph / _Scale, SHELL_BLACK);
	_Over->Frame(0.0f, 0.0f, dw, dh, 2.0f, accent);
	_Over->Clear_Clip();
	_Over->Sync();
	Copy_Canvas(*_Over, 0, 0, width, height, *_TxGadget.Image, 0, 0);

	_TxZoom = zoom;
	_TxSrcWidth = moview;
	_TxSrcHeight = movieh;
	_TxMovieRect = Rect(pad, head, dispw, disph);
	_TxCapRect = cap > 0 ? Rect(pad, head + disph, dispw, cap) : Rect(0, 0, 0, 0);
	_TxCapFollow.Reset();
	_TxCapBlock = CaptionBlockType();
	_TxBarRect = Rect(pad, head + disph + cap + (foot - barh) / 2, dispw, barh);
	_TxGadget.Image->Fill_Rect(_TxMovieRect, 0x0020);
	_TxGadget.Image->Fill_Rect(_TxBarRect, DSurface::Build_Hicolor_Pixel(0x2A, 0x2E, 0x34));
	_TxGadget.X = Tactical_Screen_Rect().X + (Tactical_Screen_Rect().Width - width) / 2;
	_TxGadget.Y = Tactical_Screen_Rect().Y + (Tactical_Screen_Rect().Height - height) / 2;
	_TxGadget.X = std::clamp(_TxGadget.X, 0, CompositeSurface->Get_Width() - width);
	_TxGadget.Y = std::clamp(_TxGadget.Y, 0, CompositeSurface->Get_Height() - height);
	_TxGadget.Width = width;
	_TxGadget.Height = height;
	_TxWindow = Rect(_TxGadget.X, _TxGadget.Y, width, height);
	_TxRowRect = Rect(pad, head + disph + cap + foot, dispw, std::max(0, row - pad / 2));
	_TxHasWindow = true;
	return(true);
}


/// <summary>
/// Draws the window's button row into its picture: REPLAY and RESUME once the transmission
/// has ended, or nothing while it plays.
/// </summary>
/// <param name="show">Are the buttons showing?</param>
/// <param name="hover">The button under the mouse: 0 REPLAY, 1 RESUME, or -1.</param>
void Tx_Buttons(bool show, int hover)
{
	DSurface * image = _TxGadget.Image;
	int width = _TxRowRect.Width;
	int height = _TxRowRect.Height;
	if (image == nullptr || _Over == nullptr || width <= 0 || height <= 0 || width > _Over->Get_Width() || height > _Over->Get_Height()) {
		return;
	}

	float dw = width / _Scale;
	float dh = height / _Scale;
	_Over->Set_Transform(_Scale, 0.0f, 0.0f);
	_Over->Set_Clip(0.0f, 0.0f, dw, dh);
	_Over->Fill(0.0f, 0.0f, dw, dh, SHELL_PANEL);
	_TxButton[0] = Rect(0, 0, 0, 0);
	_TxButton[1] = Rect(0, 0, 0, 0);
	if (show) {
		float const gap = 16.0f;
		float buttonw = std::min(320.0f, (dw - gap) / 2.0f);
		float buttonh = dh - 8.0f;
		float top = 4.0f;
		unsigned accent = Accent();
		char const * const labels[2] = {"REPLAY  [R]", "RESUME  [ENTER]"};
		for (int index = 0; index < 2; index++) {
			float x = dw - buttonw * (2 - index) - gap * (1 - index);
			bool primary = (index == 1);
			bool lit = (hover == index);
			unsigned ink = SHELL_WHITE;
			if (primary) {
				_Over->Fill(x, top, buttonw, buttonh, lit ? SHELL_WHITE : accent);
				ink = SHELL_BLACK;
			} else {
				_Over->Fill(x, top, buttonw, buttonh, lit ? SHELL_PANEL2 : SHELL_PANEL);
				_Over->Frame(x, top, buttonw, buttonh, 2.0f, lit ? SHELL_WHITE : SHELL_RULE2);
			}
			float size = Fit_Size(*_Over, labels[index], SHELL_FONT_MONO, 26.0f, 10.0f, buttonw - 24.0f, 0.1f);
			_Over->Text(x + buttonw / 2.0f, top + (buttonh - size * 1.35f) / 2.0f, labels[index], SHELL_FONT_MONO, size, ink, SHELL_ALIGN_CENTER, 0.1f);
			_TxButton[index] = Rect(_TxRowRect.X + (int)(x * _Scale), _TxRowRect.Y + (int)(top * _Scale), (int)(buttonw * _Scale), (int)(buttonh * _Scale));
		}
	}
	_Over->Clear_Clip();
	_Over->Sync();
	Copy_Canvas(*_Over, 0, 0, width, height, *image, _TxRowRect.X, _TxRowRect.Y);
}


/// <summary>
/// Finds the end-of-transmission button at a point of the screen.
/// </summary>
int Tx_Button_At(int x, int y)
{
	for (int index = 0; index < 2; index++) {
		Rect const & button = _TxButton[index];
		int left = _TxWindow.X + button.X;
		int top = _TxWindow.Y + button.Y;
		if (button.Width > 0 && x >= left && x < left + button.Width && y >= top && y < top + button.Height) {
			return(index);
		}
	}
	return(-1);
}


/// <summary>
/// Shows the transmission window while the scenario is paused.
/// The paused game screen is rendered as usual and the window's gadget draws the picture
/// over it, so the window goes through the same interface path as the HUD's other readouts
/// and is never under the shroud, the fog or the weather.
/// </summary>
void Tx_Show(void)
{
	if (_TxGadget.Image == nullptr || CompositeSurface == NULL || !_TxWindow.Is_Valid()) {
		return;
	}
	_TxGadget.X = _TxWindow.X;
	_TxGadget.Y = _TxWindow.Y;
	_TxGadget.Width = _TxWindow.Width;
	_TxGadget.Height = _TxWindow.Height;
	_TxGadget.IsArmed = true;
	Map.Render();
}


/// <summary>
/// Draws the caption for the movie's frame into the window's strip. The strip is redrawn only
/// when the cue changes.
/// </summary>
void Tx_Caption(VQHandle * handle)
{
	DSurface * image = _TxGadget.Image;
	if (_TxCapRect.Width <= 0 || image == nullptr || handle == NULL || handle->VQA == NULL || image->Bytes_Per_Pixel() != 2) {
		return;
	}
	if (!Caption_Follow(_TxCapFollow, *handle->VQA)) {
		return;
	}

	image->Fill_Rect(_TxCapRect, DSurface::Build_Hicolor_Pixel(0x0A, 0x0C, 0x0E));
	if (_TxCapFollow.Track == nullptr || _TxCapFollow.Cue < 0) {
		return;
	}
	int font = Caption_Font_Px(CompositeSurface->Get_Height());
	if (Caption_Block_Build(_TxCapBlock, (*_TxCapFollow.Track)[_TxCapFollow.Cue], _TxCapRect.Width, font, 2)) {
		int x = _TxCapRect.X + (_TxCapRect.Width - _TxCapBlock.Width) / 2;
		int y = _TxCapRect.Y + (_TxCapRect.Height - _TxCapBlock.Height) / 2;
		Caption_Block_Blit(*image, _TxCapBlock, x, y);
	}
}


/// <summary>
/// Loads and caches the player's high-res faction emblem PNG (Shell\GDI.PNG or Shell\NOD.PNG)
/// as straight-alpha ARGB32 pixels (with optional house-colour tint) for 3D spinning playback
/// in the end-of-transmission PiP window.
/// </summary>
void Tx_Load_End_Logo(void)
{
	int const side = Player_Is_Nod() ? 1 : 0;
	uint32_t const tint = Logo_Tint(PlayerPtr);
	if (_TxLogo.Side == side && _TxLogo.Tint == tint && !_TxLogo.Pixels.empty()) {
		return;
	}
	_TxLogo.Side = side;
	_TxLogo.Tint = tint;
	_TxLogo.Width = 0;
	_TxLogo.Height = 0;
	_TxLogo.Pixels.clear();
	_TxLogo.EdgeRow.clear();

	if (!Shell_Load_Image_ARGB(side ? "NOD.PNG" : "GDI.PNG", 256, _TxLogo.Width, _TxLogo.Height, _TxLogo.Pixels, tint)) {
		return;
	}
	int const w = _TxLogo.Width;
	int const h = _TxLogo.Height;
	_TxLogo.EdgeRow.assign((size_t)h, 0u);
	for (int y = 0; y < h; y++) {
		unsigned max_a = 0u;
		uint64_t sum_r = 0u, sum_g = 0u, sum_b = 0u, sum_w = 0u;
		uint32_t const * row = _TxLogo.Pixels.data() + (size_t)y * (size_t)w;
		for (int x = 0; x < w; x++) {
			unsigned const a = (row[x] >> 24) & 0xFFu;
			if (a > max_a) max_a = a;
			if (a >= 32u) {
				sum_r += (uint64_t)((row[x] >> 16) & 0xFFu) * a;
				sum_g += (uint64_t)((row[x] >> 8) & 0xFFu) * a;
				sum_b += (uint64_t)(row[x] & 0xFFu) * a;
				sum_w += a;
			}
		}
		if (sum_w > 0u) {
			unsigned const r = (unsigned)std::min<uint64_t>(255u, sum_r / sum_w);
			unsigned const g = (unsigned)std::min<uint64_t>(255u, sum_g / sum_w);
			unsigned const b = (unsigned)std::min<uint64_t>(255u, sum_b / sum_w);
			_TxLogo.EdgeRow[(size_t)y] = (max_a << 24) | (r << 16) | (g << 8) | b;
		}
	}
}


/// <summary>
/// Draws the end-of-transmission screen into _TxMovieRect on _TxGadget.Image: dark CRT background,
/// faction-colored perspective wireframe grid, the player's faction PNG emblem spinning in 3D
/// around the vertical Y-axis with metallic rim extrusion and sweeping specular sheen,
/// and CRT scanlines when Options.MenuScanlines is enabled.
/// </summary>
void Tx_Draw_End_Logo(unsigned now)
{
	DSurface * image = _TxGadget.Image;
	int const outw = _TxMovieRect.Width;
	int const outh = _TxMovieRect.Height;
	if (image == nullptr || _Over == nullptr || outw <= 0 || outh <= 0 || image->Bytes_Per_Pixel() != 2) {
		return;
	}
	if (outw > _Over->Get_Width() || outh > _Over->Get_Height()) {
		return;
	}

	Tx_Load_End_Logo();
	unsigned const grid_col = Accent();
	float const fw = (float)outw;
	float const fh = (float)outh;
	float const cx = fw * 0.5f;
	float const cy = fh * 0.5f;
	float const line_w = std::max(1.0f, _Scale * 0.8f);

	_Over->Set_Transform(1.0f, 0.0f, 0.0f);
	_Over->Set_Clip(0.0f, 0.0f, fw, fh);
	_Over->Fill(0.0f, 0.0f, fw, fh, 0x050709);

	// Subtle background technical grid.
	float const bg_step = std::max(24.0f, fh / 10.0f);
	for (float gx = fmodf(cx, bg_step); gx < fw; gx += bg_step) {
		_Over->Line(gx, 0.0f, gx, fh, line_w, grid_col, 24);
	}
	for (float gy = fmodf(cy, bg_step); gy < fh; gy += bg_step) {
		_Over->Line(0.0f, gy, fw, gy, line_w, grid_col, 24);
	}

	// Perspective wireframe floor & ceiling planes converging toward center horizon.
	int const rays = 12;
	for (int i = -rays; i <= rays; i++) {
		float const t = (float)i / (float)rays;
		float const far_x = cx + t * fw * 0.22f;
		float const near_x = cx + t * fw * 1.15f;
		_Over->Line(far_x, cy, near_x, fh, line_w, grid_col, 68);
		_Over->Line(far_x, cy, near_x, 0.0f, line_w, grid_col, 48);
	}
	int const depths = 7;
	for (int d = 1; d <= depths; d++) {
		float const f = (float)d / (float)depths;
		float const q = f * f;
		int const a_floor = 40 + (int)(60.0f * f);
		int const a_ceil = 28 + (int)(44.0f * f);
		_Over->Line(0.0f, cy + q * (fh - cy), fw, cy + q * (fh - cy), line_w, grid_col, a_floor);
		_Over->Line(0.0f, cy - q * cy, fw, cy - q * cy, line_w, grid_col, a_ceil);
	}
	// Horizon accent line and corner reticle ticks.
	_Over->Line(0.0f, cy, fw, cy, std::max(1.0f, line_w * 1.4f), grid_col, 115);
	float const m = std::max(10.0f, std::min(fw, fh) * 0.04f);
	float const tick = std::max(16.0f, std::min(fw, fh) * 0.07f);
	float const tw = std::max(1.5f, line_w * 1.6f);
	_Over->Line(m, m, m + tick, m, tw, grid_col, 150);
	_Over->Line(m, m, m, m + tick, tw, grid_col, 150);
	_Over->Line(fw - m - tick, m, fw - m, m, tw, grid_col, 150);
	_Over->Line(fw - m, m, fw - m, m + tick, tw, grid_col, 150);
	_Over->Line(m, fh - m, m + tick, fh - m, tw, grid_col, 150);
	_Over->Line(m, fh - m - tick, m, fh - m, tw, grid_col, 150);
	_Over->Line(fw - m - tick, fh - m, fw - m, fh - m, tw, grid_col, 150);
	_Over->Line(fw - m, fh - m - tick, fw - m, fh - m, tw, grid_col, 150);

	// Fallback static vector glyph when the Shell PNG is unavailable.
	if (_TxLogo.Pixels.empty()) {
		float const sz = std::min(fw, fh) * 0.45f;
		bool const nod = Player_Is_Nod();
		if (!_Over->Draw_Image(nod ? "NOD.PNG" : "GDI.PNG", cx - sz * 0.5f, cy - sz * 0.5f, sz, sz, 255, Logo_Tint(PlayerPtr))) {
			Draw_Glyph(*_Over, nod ? GLYPH_NOD : GLYPH_GDI, cx - sz * 0.4f, cy - sz * 0.4f, sz * 0.8f, std::max(2.0f, 3.0f * _Scale), grid_col);
		}
	}

	_Over->Clear_Clip();
	_Over->Sync();
	Copy_Canvas(*_Over, 0, 0, outw, outh, *image, _TxMovieRect.X, _TxMovieRect.Y);

	uint8_t * dest = (uint8_t *)image->Lock();
	if (dest != nullptr) {
		int const deststride = image->Stride();
		bool const is565 = Shell_Surface_Is_565();

		// Composite the faction PNG spinning in 3D around the vertical Y-axis with solid metallic rim
		// extrusion and sweeping specular sheen (transparent over the perspective wireframe grid).
		if (!_TxLogo.Pixels.empty() && _TxLogo.Width > 0 && _TxLogo.Height > 0) {
			uint32_t const * src_px = _TxLogo.Pixels.data();
			int const sw = _TxLogo.Width;
			int const sh = _TxLogo.Height;

			float const elapsed_s = (float)(now - _TxEndedAt) * 0.001f;
			float const theta = elapsed_s * 2.5132741f;	// Full 360-degree turn every 2.5 seconds.
			float const cos_t = cosf(theta);
			float const sin_t = sinf(theta);
			float const abs_cos = fabsf(cos_t);
			float const face_sign = (cos_t >= 0.0f) ? 1.0f : -1.0f;

			float draw_h = fh * 0.54f;
			float draw_w = draw_h * (float)sw / (float)sh;
			if (draw_w > fw * 0.72f) {
				draw_w = fw * 0.72f;
				draw_h = draw_w * (float)sh / (float)sw;
			}
			float const half_w = std::max(8.0f, draw_w * 0.5f);
			float const half_h = std::max(8.0f, draw_h * 0.5f);
			float const inv_hw = 1.0f / half_w;
			float const inv_hh = 1.0f / half_h;
			float const cam_d = 3.2f;
			float const inv_d = 1.0f / cam_d;
			float const half_thick = 0.070f;

			// Directional metallic lighting + sweeping specular sheen matching the turning angle.
			float const n_x = face_sign * sin_t;
			float const n_z = face_sign * cos_t;
			float const ndotl = std::max(0.0f, n_x * 0.44f + n_z * 0.86f);
			float const ndoth = std::max(0.0f, n_x * 0.233f + n_z * 0.963f);
			float const face_diff = 0.64f + 0.48f * ndotl;
			float const base_spec = powf(ndoth, 5.0f) * 0.34f;
			float const sweep_u = -face_sign * sin_t * 1.05f;

			// Warm tinted sheen highlight (derived from faction/house accent blended toward white).
			float const sheen_r = 145.0f + 0.43f * (float)((grid_col >> 16) & 0xFFu);
			float const sheen_g = 142.0f + 0.43f * (float)((grid_col >> 8) & 0xFFu);
			float const sheen_b = 132.0f + 0.43f * (float)(grid_col & 0xFFu);

			auto sample_png = [&](float u, float v, float & r_out, float & g_out, float & b_out, float & a_out) -> bool {
				if (u < -1.0f || u > 1.0f || v < -1.0f || v > 1.0f) {
					return(false);
				}
				float const fx = (u * 0.5f + 0.5f) * (float)(sw - 1);
				float const fy = (v * 0.5f + 0.5f) * (float)(sh - 1);
				int const sx0 = std::clamp((int)floorf(fx), 0, sw - 1);
				int const sy0 = std::clamp((int)floorf(fy), 0, sh - 1);
				int const sx1 = std::min(sx0 + 1, sw - 1);
				int const sy1 = std::min(sy0 + 1, sh - 1);
				float const wx = fx - (float)sx0;
				float const wy = fy - (float)sy0;
				uint32_t const c00 = src_px[(size_t)sy0 * sw + sx0];
				uint32_t const c10 = src_px[(size_t)sy0 * sw + sx1];
				uint32_t const c01 = src_px[(size_t)sy1 * sw + sx0];
				uint32_t const c11 = src_px[(size_t)sy1 * sw + sx1];
				float const w00 = (1.0f - wx) * (1.0f - wy);
				float const w10 = wx * (1.0f - wy);
				float const w01 = (1.0f - wx) * wy;
				float const w11 = wx * wy;
				float const a00 = ((c00 >> 24) & 0xFFu) * w00;
				float const a10 = ((c10 >> 24) & 0xFFu) * w10;
				float const a01 = ((c01 >> 24) & 0xFFu) * w01;
				float const a11 = ((c11 >> 24) & 0xFFu) * w11;
				float const sa = a00 + a10 + a01 + a11;
				if (sa < 2.0f) {
					return(false);
				}
				float const inv_a = 1.0f / sa;
				r_out = (((c00 >> 16) & 0xFFu) * a00 + ((c10 >> 16) & 0xFFu) * a10 + ((c01 >> 16) & 0xFFu) * a01 + ((c11 >> 16) & 0xFFu) * a11) * inv_a;
				g_out = (((c00 >> 8) & 0xFFu) * a00 + ((c10 >> 8) & 0xFFu) * a10 + ((c01 >> 8) & 0xFFu) * a01 + ((c11 >> 8) & 0xFFu) * a11) * inv_a;
				b_out = ((c00 & 0xFFu) * a00 + (c10 & 0xFFu) * a10 + (c01 & 0xFFu) * a01 + (c11 & 0xFFu) * a11) * inv_a;
				a_out = sa * (1.0f / 255.0f);
				return(true);
			};

			auto blend_pixel = [&](uint16_t & dst_px, float sr, float sg, float sb, float sa_norm) {
				unsigned const a = (unsigned)std::clamp((int)(sa_norm * 255.0f + 0.5f), 0, 255);
				if (a == 0u) return;
				unsigned const dp = dst_px;
				unsigned dr, dg, db;
				if (is565) {
					dr = (dp >> 11) & 0x1Fu; dg = (dp >> 5) & 0x3Fu; db = dp & 0x1Fu;
					dr = (dr << 3) | (dr >> 2); dg = (dg << 2) | (dg >> 4); db = (db << 3) | (db >> 2);
				} else {
					dr = (dp >> 10) & 0x1Fu; dg = (dp >> 5) & 0x1Fu; db = dp & 0x1Fu;
					dr = (dr << 3) | (dr >> 2); dg = (dg << 3) | (dg >> 2); db = (db << 3) | (db >> 2);
				}
				unsigned const or_ = ((unsigned)std::clamp((int)(sr + 0.5f), 0, 255) * a + dr * (255u - a)) / 255u;
				unsigned const og_ = ((unsigned)std::clamp((int)(sg + 0.5f), 0, 255) * a + dg * (255u - a)) / 255u;
				unsigned const ob_ = ((unsigned)std::clamp((int)(sb + 0.5f), 0, 255) * a + db * (255u - a)) / 255u;
				uint16_t const packed = is565
					? (uint16_t)(((or_ >> 3) << 11) | ((og_ >> 2) << 5) | (ob_ >> 3))
					: (uint16_t)(((or_ >> 3) << 10) | ((og_ >> 3) << 5) | (ob_ >> 3));
				dst_px = packed != 0 ? packed : (uint16_t)0x0020;
			};

			// Compute tight screen-space bounding box of the rotating 3D emblem.
			float const max_persp = 1.0f / (1.0f - (1.0f + half_thick) * inv_d);
			float const reach_x = (abs_cos + half_thick * fabsf(sin_t)) * max_persp;
			int const px0 = std::clamp((int)floorf(cx - half_w * reach_x) - 2, 0, outw - 1);
			int const px1 = std::clamp((int)ceilf(cx + half_w * reach_x) + 2, 0, outw - 1);
			int const py0 = std::clamp((int)floorf(cy - half_h * max_persp) - 2, 0, outh - 1);
			int const py1 = std::clamp((int)ceilf(cy + half_h * max_persp) + 2, 0, outh - 1);

			if (abs_cos < 0.045f && _TxLogo.EdgeRow.size() == (size_t)sh) {
				// Edge-on metallic machined rim pass: solid and flicker-free right through 90 / 270 degrees.
				float const rim_hw = half_thick * 1.12f;
				for (int py = py0; py <= py1; py++) {
					float const ny = ((float)py + 0.5f - cy) * inv_hh;
					if (ny < -1.0f || ny > 1.0f) continue;
					float const fy = (ny * 0.5f + 0.5f) * (float)(sh - 1);
					int const sy0 = std::clamp((int)floorf(fy), 0, sh - 1);
					int const sy1 = std::min(sy0 + 1, sh - 1);
					float const wy = fy - (float)sy0;
					uint32_t const e0 = _TxLogo.EdgeRow[(size_t)sy0];
					uint32_t const e1 = _TxLogo.EdgeRow[(size_t)sy1];
					float const a0 = ((e0 >> 24) & 0xFFu) * (1.0f - wy);
					float const a1 = ((e1 >> 24) & 0xFFu) * wy;
					float const ea = a0 + a1;
					if (ea < 4.0f) continue;
					float const inv_ea = 1.0f / ea;
					float const er = (((e0 >> 16) & 0xFFu) * a0 + ((e1 >> 16) & 0xFFu) * a1) * inv_ea;
					float const eg = (((e0 >> 8) & 0xFFu) * a0 + ((e1 >> 8) & 0xFFu) * a1) * inv_ea;
					float const eb = ((e0 & 0xFFu) * a0 + (e1 & 0xFFu) * a1) * inv_ea;
					uint16_t * row = (uint16_t *)(dest + (size_t)(_TxMovieRect.Y + py) * deststride) + _TxMovieRect.X;
					for (int px = px0; px <= px1; px++) {
						float const nx = ((float)px + 0.5f - cx) * inv_hw;
						float const ax = fabsf(nx);
						if (ax > rim_hw) continue;
						float const edge_aa = std::clamp((rim_hw - ax) * half_w * 1.4f, 0.0f, 1.0f);
						float const cyl = 0.58f + 0.42f * cosf((nx / rim_hw) * 1.35f);
						float const glint = expf(-powf((nx / rim_hw) - 0.15f, 2.0f) * 5.0f) * 0.42f;
						float const sr = er * cyl + sheen_r * glint;
						float const sg = eg * cyl + sheen_g * glint;
						float const sb = eb * cyl + sheen_b * glint;
						blend_pixel(row[px], sr, sg, sb, (ea * (1.0f / 255.0f)) * edge_aa);
					}
				}
			} else {
				// Front-to-back 3D perspective slice marching: slice 0 is the front lit face,
				// slices 1..8 form the machined metallic extruded rim bevel.
				static int const NUM_SLICES = 9;
				float slice_dz[NUM_SLICES];
				float slice_shade[NUM_SLICES];
				float const side_boost = 0.24f * (1.0f - abs_cos) * (1.0f - abs_cos);
				for (int s = 0; s < NUM_SLICES; s++) {
					float const frac = (float)s / (float)(NUM_SLICES - 1);
					slice_dz[s] = face_sign * half_thick * (1.0f - 2.0f * frac);
					slice_shade[s] = 0.60f - 0.18f * frac + side_boost;
				}
				for (int py = py0; py <= py1; py++) {
					float const ny = ((float)py + 0.5f - cy) * inv_hh;
					uint16_t * row = (uint16_t *)(dest + (size_t)(_TxMovieRect.Y + py) * deststride) + _TxMovieRect.X;
					for (int px = px0; px <= px1; px++) {
						float const nx = ((float)px + 0.5f - cx) * inv_hw;
						float const denom = cos_t - nx * sin_t * inv_d;
						if (fabsf(denom) < 1.0e-4f) continue;
						float const inv_denom = 1.0f / denom;

						float acc_r = 0.0f, acc_g = 0.0f, acc_b = 0.0f;
						float rem_a = 1.0f;
						for (int s = 0; s < NUM_SLICES && rem_a > 0.015f; s++) {
							float const dz = slice_dz[s];
							float const u = (nx * (1.0f - dz * cos_t * inv_d) - dz * sin_t) * inv_denom;
							if (u < -1.0f || u > 1.0f) continue;
							float const persp = 1.0f - (-u * sin_t + dz * cos_t) * inv_d;
							if (persp <= 0.1f) continue;
							float const v = ny * persp;
							float tr = 0.0f, tg = 0.0f, tb = 0.0f, ta = 0.0f;
							if (!sample_png(u, v, tr, tg, tb, ta)) continue;

							float sr, sg, sb;
							if (s == 0) {
								float const du = u - sweep_u;
								float const dv = v + 0.15f;
								float const glint = expf(-(du * du * 4.8f + dv * dv * 0.65f));
								float const spec = base_spec + glint * abs_cos * 0.42f;
								sr = tr * face_diff + sheen_r * spec;
								sg = tg * face_diff + sheen_g * spec;
								sb = tb * face_diff + sheen_b * spec;
							} else {
								float const k = slice_shade[s];
								sr = tr * k + sheen_r * (side_boost * 0.45f);
								sg = tg * k + sheen_g * (side_boost * 0.45f);
								sb = tb * k + sheen_b * (side_boost * 0.45f);
							}
							float const w = rem_a * ta;
							acc_r += sr * w;
							acc_g += sg * w;
							acc_b += sb * w;
							rem_a *= (1.0f - ta);
						}
						float const total_a = 1.0f - rem_a;
						if (total_a > 0.01f) {
							float const inv_ta = 1.0f / total_a;
							blend_pixel(row[px], acc_r * inv_ta, acc_g * inv_ta, acc_b * inv_ta, total_a);
						}
					}
				}
			}
		}

		// CRT scanlines when enabled, plus pure-black guard matching Tx_Frame.
		int const screen = (CompositeSurface != NULL) ? CompositeSurface->Get_Height() : 0;
		if (Options.MenuScanlines && (_TxScanRows.size() != (size_t)outh || _TxScanScreen != screen)) {
			_TxScanScreen = screen;
			Shell_Scanline_Rows(_TxScanRows, outh, screen);
		}
		for (int y = 0; y < outh; y++) {
			unsigned const scale = Options.MenuScanlines ? _TxScanRows[(size_t)y] : 256u;
			uint16_t * row = (uint16_t *)(dest + (size_t)(_TxMovieRect.Y + y) * deststride) + _TxMovieRect.X;
			if (scale < 256u) {
				for (int x = 0; x < outw; x++) {
					unsigned const pixel = row[x];
					if (is565) {
						unsigned const r = ((pixel >> 11) & 0x1Fu) * scale >> 8;
						unsigned const g = ((pixel >> 5) & 0x3Fu) * scale >> 8;
						unsigned const b = (pixel & 0x1Fu) * scale >> 8;
						row[x] = (uint16_t)((r << 11) | (g << 5) | b);
					} else {
						unsigned const r = ((pixel >> 10) & 0x1Fu) * scale >> 8;
						unsigned const g = ((pixel >> 5) & 0x1Fu) * scale >> 8;
						unsigned const b = (pixel & 0x1Fu) * scale >> 8;
						row[x] = (uint16_t)((r << 10) | (g << 5) | b);
					}
					if (row[x] == 0) row[x] = 0x0020;
				}
			} else {
				for (int x = 0; x < outw; x++) {
					if (row[x] == 0) row[x] = 0x0020;
				}
			}
		}
		image->Unlock();
	}

	if (_TxBarRect.Width > 0 && _TxBarRect.Height > 0) {
		image->Fill_Rect(_TxBarRect, DSurface::Build_Hicolor_Pixel((grid_col >> 16) & 0xFF, (grid_col >> 8) & 0xFF, grid_col & 0xFF));
	}
	if (_TxCapRect.Width > 0 && _TxCapRect.Height > 0) {
		image->Fill_Rect(_TxCapRect, DSurface::Build_Hicolor_Pixel(0x0A, 0x0C, 0x0E));
	}
}


/// <summary>
/// Takes the frame the movie has just decoded into the window, enlarged by a whole number
/// with no filtering, and moves the playback bar on.
/// </summary>
void Tx_Frame(VQHandle * handle)
{
	DSurface * image = _TxGadget.Image;
	if (image == nullptr || _TxWork == nullptr || image->Bytes_Per_Pixel() != 2 || _TxWork->Bytes_Per_Pixel() != 2) {
		return;
	}
	int zoom = _TxZoom;
	int outw = _TxMovieRect.Width;
	int outh = _TxMovieRect.Height;
	if (zoom > 0) {
		int width = std::min(outw / zoom, _TxWork->Get_Width());
		int height = std::min(outh / zoom, _TxWork->Get_Height());
		outw = width * zoom;
		outh = height * zoom;
		uint8_t const * source = (uint8_t const *)_TxWork->Lock();
		if (source == nullptr) {
			return;
		}
		uint8_t * dest = (uint8_t *)image->Lock();
		if (dest != nullptr) {
			int sourcestride = _TxWork->Stride();
			int deststride = image->Stride();
			for (int y = 0; y < height; y++) {
				uint16_t const * from = (uint16_t const *)(source + (size_t)y * sourcestride);
				uint16_t * first = (uint16_t *)(dest + (size_t)(_TxMovieRect.Y + y * zoom) * deststride) + _TxMovieRect.X;
				uint16_t * to = first;
				for (int x = 0; x < width; x++) {
					uint16_t pixel = from[x] != 0 ? from[x] : (uint16_t)0x0020;		// Not pure black; see To_16.
					for (int repeat = 0; repeat < zoom; repeat++) {
						*to++ = pixel;
					}
				}
				for (int repeat = 1; repeat < zoom; repeat++) {
					memcpy((uint8_t *)first + (size_t)repeat * deststride, first, (size_t)width * zoom * sizeof(uint16_t));
				}
			}
			image->Unlock();
		}
		_TxWork->Unlock();
	} else {
		Video_Scale_Smooth(*image, _TxMovieRect, *_TxWork, Rect(0, 0, _TxSrcWidth, _TxSrcHeight));
	}

	uint8_t * dest = (uint8_t *)image->Lock();
	if (dest != nullptr) {
		int deststride = image->Stride();
		int screen = (CompositeSurface != NULL) ? CompositeSurface->Get_Height() : 0;
		if (Options.MenuScanlines && (_TxScanRows.size() != (size_t)outh || _TxScanScreen != screen)) {
			_TxScanScreen = screen;
			Shell_Scanline_Rows(_TxScanRows, outh, screen);
		}
		bool is565 = Shell_Surface_Is_565();
		for (int y = 0; y < outh; y++) {
			unsigned scale = Options.MenuScanlines ? _TxScanRows[(size_t)y] : 256u;
			uint16_t * row = (uint16_t *)(dest + (size_t)(_TxMovieRect.Y + y) * deststride) + _TxMovieRect.X;
			if (scale < 256u) {
				for (int x = 0; x < outw; x++) {
					unsigned pixel = row[x];
					if (is565) {
						unsigned r = ((pixel >> 11) & 0x1F) * scale >> 8;
						unsigned g = ((pixel >> 5) & 0x3F) * scale >> 8;
						unsigned b = (pixel & 0x1F) * scale >> 8;
						row[x] = (uint16_t)((r << 11) | (g << 5) | b);
					} else {
						unsigned r = ((pixel >> 10) & 0x1F) * scale >> 8;
						unsigned g = ((pixel >> 5) & 0x1F) * scale >> 8;
						unsigned b = (pixel & 0x1F) * scale >> 8;
						row[x] = (uint16_t)((r << 10) | (g << 5) | b);
					}
					if (row[x] == 0) row[x] = 0x0020;		// Not pure black; see To_16.
				}
			} else if (zoom == 0) {
				for (int x = 0; x < outw; x++) {
					if (row[x] == 0) row[x] = 0x0020;		// Not pure black; see To_16.
				}
			}
		}
		image->Unlock();
	}

	int total = handle->VQA->Get_Total_Frames();
	int current = handle->VQA->Get_Current_Frame();
	if (total > 0) {
		int filled = std::clamp(_TxBarRect.Width * current / total, 0, _TxBarRect.Width);
		unsigned accent = Accent();
		image->Fill_Rect(Rect(_TxBarRect.X, _TxBarRect.Y, filled, _TxBarRect.Height),
			DSurface::Build_Hicolor_Pixel((accent >> 16) & 0xFF, (accent >> 8) & 0xFF, accent & 0xFF));
	}
	Tx_Caption(handle);
}


/// <summary>
/// Moves the transmission on: announces it, dresses the window for the movie at the head
/// of the queue, advances that movie when a frame is due, and goes on to the next movie
/// when it ends.
/// </summary>
/// <param name="fresh">Set when the window picture has changed.</param>
/// <param name="dressed">Set when the whole window was drawn anew, not just the movie.</param>
/// <returns>bool; Is a transmission still in progress?</returns>
bool Tx_Step(bool & fresh, bool & dressed)
{
	fresh = false;
	dressed = false;
	if (IngameVQ.Count() == 0) {
		Tx_Close();
		return(false);
	}

	VQHandle * handle = IngameVQ[0];
	unsigned now = timeGetTime();
	if (handle == NULL || handle->VQA == NULL || !handle->IsInitialized || handle->DrawSurface != _TxWork) {
		if (handle != NULL) {
			Tx_Drop(handle);
		} else {
			IngameVQ.Delete(handle);
		}
		return(true);
	}

	if (!_TxIsSpoken) {
		_TxIsSpoken = true;
		_TxSpokenAt = now;
		Speak(VOX_INCOMING_TRANSMISSION, true);
	}
	if (_TxMovie != handle) {
		if (!Tx_Dress(handle)) {
			Tx_Drop(handle);
			return(true);
		}
		_TxMovie = handle;
		_TxLastFrame = now;
		fresh = true;
		dressed = true;
	}

	/*
	**	The movie waits for the announcement to finish, then plays over a quietened game,
	**	as it always has.
	*/
	if (_TxVolume < 0) {
		if (Is_Speaking() && now - _TxSpokenAt < 4000) {
			return(true);
		}
		_TxVolume = Audio.Adjust_Volume_All(50);
		_TxLastFrame = now;
	}

	bool finished = false;
	if (handle->VQA->Is_Paused()) {
		_TxLastFrame = now;
	} else if (Movie_Advance_Frame(handle, finished)) {
		Tx_Frame(handle);
		_TxLastFrame = now;
		fresh = true;
	} else if (!finished && GameInFocus && now - _TxLastFrame > 1500) {
		finished = true;		// A movie can rest on its last frame without saying it is over.
	}

	if (finished) {
		Tx_Drop(handle);
		if (IngameVQ.Count() == 0) {
			Tx_Close();
			Speak(VOX_TRANSMISSION_ENDED, true);
			return(false);
		}
	}
	return(true);
}


/// <summary>
/// Cuts the transmission short, along with anything queued behind it.
/// </summary>
void Tx_Skip(void)
{
	Stop_Ingame_Movie();
	_TxHasWindow = false;
	Tx_Close();
}


/// <summary>
/// Dims the battlefield behind the transmission. This runs from the window's gadget each
/// time the paused game screen is rendered, after the battlefield and before the window.
/// It is left alone while the GPU draws the world, where the composite holds a key colour
/// rather than the picture.
/// </summary>
void Tx_Dim(void)
{
	// Zoomed, the halved pixels in the tiles the gadgets name would be lifted as interface: patches
	// of unmagnified world. The battlefield is left undimmed instead (CPU path only).
	if (CompositeSurface == NULL || CompositeSurface->Bytes_Per_Pixel() != 2 || Video_Gpu_World_Active() || Camera_Zoom() > 1.0f) {
		return;
	}
	Rect area = Intersect(TacticalRect, CompositeSurface->Get_Rect());
	if (!area.Is_Valid()) {
		return;
	}
	CompositeDirty_Push_Known_Lock();
	uint8_t * base = (uint8_t *)CompositeSurface->Lock();
	if (base != nullptr) {
		int stride = CompositeSurface->Stride();
		uint16_t mask = DSurface::Get_Halfbright_Mask();
		for (int y = 0; y < area.Height; y++) {
			uint16_t * row = (uint16_t *)(base + (size_t)(area.Y + y) * stride) + area.X;
			for (int x = 0; x < area.Width; x++) {
				row[x] = (uint16_t)((row[x] >> 1) & mask);
			}
		}
		CompositeSurface->Unlock();
	}
	CompositeDirty_Pop_Known_Lock();
	CompositeDirty_Mark_Surface(CompositeSurface, area);
}

}	// namespace


/// <summary>
/// Finds a command by its unique name.
/// </summary>
CommandClass const * Find_Command(char const * name)
{
	if (name == NULL) {
		return(NULL);
	}
	for (int index = 0; index < AllCommands.Count(); index++) {
		CommandClass const * command = AllCommands[index];
		if (command != NULL && _stricmp(command->Get_Unique_Name(), name) == 0) {
			return(command);
		}
	}
	return(NULL);
}


bool Hud_Card_Badge(int rtti, int id, FactoryClass * linked, char * badge, int size)
{
	if (badge == NULL || size <= 0) {
		return(false);
	}
	HudCardStruct card;
	Gather_Item(card, (RTTIType)rtti, id, linked);
	strncpy(badge, card.Badge, size - 1);
	badge[size - 1] = '\0';
	return(card.State == CARD_LOCK);
}


/// <summary>
/// Puts a transmission away without waiting for its movie to end: its window closes and the
/// volume it ducked goes back up. The match teardown calls this.
/// </summary>
void Hud_Transmission_Reset(void)
{
	Tx_Close();
}


/// <summary>
/// Opens the sidebar tab of the player's factory building when it is the one thing selected.
/// This is local to the player's screen: the tab opens without an event, and with the build queue rule
/// on the building's queue is chosen through the existing event. It runs for the old sidebar too.
/// </summary>
void Hud_Follow_Factory_Selection(void)
{
	static unsigned seen = 0;

	Mirror_Update();

	if (!BuildQueue::Selection_Is_New(seen, SelectionSerial)) {
		return;
	}
	seen = SelectionSerial;

	BuildingClass * building = NULL;
	if (PlayerPtr != NULL && CurrentObject.Count() == 1 && CurrentObject[0] != NULL && CurrentObject[0]->What_Am_I() == RTTI_BUILDING) {
		building = (BuildingClass *)CurrentObject[0];
		if (building->House != PlayerPtr || building->IsInLimbo || !building->Class->Is_Factory()) {
			building = NULL;
		}
	}
	bool const busy = Map.PendingObject != 0 || Map.PendingObjectPtr != 0 || Map.IsTargettingMode != SUPER_NONE;
	if (PlayerPtr == NULL || !BuildQueue::May_Follow(PlayerPtr->IsObserver, busy, CurrentObject.Count(), building != NULL)) {
		return;
	}

	int kind = -1;
	switch (building->Class->ToBuild) {
		case RTTI_BUILDINGTYPE:		kind = BuildQueue::KIND_STRUCTURE; break;
		case RTTI_INFANTRYTYPE:		kind = BuildQueue::KIND_INFANTRY; break;
		case RTTI_UNITTYPE:			kind = BuildQueue::KIND_UNIT; break;
		case RTTI_AIRCRAFTTYPE:		kind = BuildQueue::KIND_AIRCRAFT; break;
		default:					return;
	}
	int const tab = BuildQueue::Tab_Of_Kind(kind, Map.ActiveTab);
	if (tab < 0) {
		return;
	}
	Map.Set_Active_Tab(tab);

	if (PlayerPtr->Has_Build_Queues() && BuildQueue::Per_Factory(kind)) {
		for (int queue = 0; queue < BuildQueue::MAX; queue++) {
			if (PlayerPtr->Build_Queue_Building(kind, queue) == building) {
				if (queue != PlayerPtr->Build_Queue_Selected(kind)) {
					Send_Queue_Choice(kind, queue);
				}
				break;
			}
		}
	}
}


/// <summary>
/// Sends a production command for the local player to every queue of the mirror group, when one stands and
/// the item belongs to its kind. Each queue is chosen by the existing queue event, takes the command (or
/// refuses it as it would alone) and the selection is put back, all in ascending queue number in the same
/// frame. Returns false when no group applies and the caller sends the command itself.
/// </summary>
bool Hud_Mirror_Send(int command, int otype_value, int oid, int copies, bool all)
{
	RTTIType const otype = (RTTIType)otype_value;
	if (!Mirror_Applies(otype)) {
		return(false);
	}
	TechnoTypeClass const * type = Fetch_Techno_Type(otype, oid);
	if (type == NULL) {
		return(false);
	}
	int const kind = _MirrorKind;
	int repeats[BuildQueue::GROUP_MAX];
	for (int i = 0; i < _MirrorCount; i++) {
		FactoryClass * factory = PlayerPtr->Build_Queue_Factory(Mirror_Slot_Of(kind), _MirrorQueues[i]);
		int const total = (factory != NULL) ? factory->Total(type) : 0;
		bool const current = (factory != NULL && factory->Get_Object() != NULL && factory->Get_Object()->TClass == type);
		bool const building = (current && factory->Is_Building());
		bool const completed = (current && factory->Has_Completed());
		repeats[i] = BuildQueue::Repeat_For(command, copies, all, total, building, completed);
	}

	// The choice back must not undo a group queue choice from Mirror_Update that is still in flight.
	int active = PlayerPtr->Build_Queue_Selected(kind);
	if (!BuildQueue::In_Group(_MirrorQueues, _MirrorCount, active)) {
		active = _MirrorQueues[0];
	}
	BuildQueue::Step steps[BuildQueue::STEPS_MAX];
	int const count = BuildQueue::Plan(_MirrorQueues, repeats, _MirrorCount, active, steps);
	for (int i = 0; i < count; i++) {
		if (steps[i].Select) {
			OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::BUILD_QUEUE, BuildQueue::Encode(kind, steps[i].Queue)));
			continue;
		}
		for (int copy = 0; copy < steps[i].Repeat; copy++) {
			switch (command) {
				case BuildQueue::COMMAND_PRODUCE:	OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::PRODUCE, otype, oid)); break;
				case BuildQueue::COMMAND_SUSPEND:	OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::SUSPEND, otype, oid)); break;
				case BuildQueue::COMMAND_ABANDON:	OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::ABANDON, otype, oid)); break;
				default:							OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::PLACE, otype, CELL_NONE)); break;
			}
		}
	}
	return(true);
}


/// <summary>
/// Finds the factory of a group queue that holds the item, for a hold or cancel when the selected queue does not.
/// </summary>
FactoryClass * Hud_Mirror_Holder(int otype_value, int oid)
{
	RTTIType const otype = (RTTIType)otype_value;
	TechnoTypeClass const * type = Fetch_Techno_Type(otype, oid);
	if (type == NULL || !Mirror_Applies(otype)) {
		return(NULL);
	}
	for (int i = 0; i < _MirrorCount; i++) {
		FactoryClass * factory = PlayerPtr->Build_Queue_Factory(Mirror_Slot_Of(_MirrorKind), _MirrorQueues[i]);
		if (factory != NULL && factory->Total(type) > 0) {
			return(factory);
		}
	}
	return(NULL);
}


/// <summary>
/// Determines whether the v2 HUD is in use.
/// Whether the v2 canvas can draw is settled once, the first time it is asked. The old
/// sidebar is kept only when it cannot, or when the display is too short to lay the HUD out.
/// </summary>
bool Hud_Active(void)
{
	if (!_Decided) {
		_Decided = true;
		_Active = Shell_Graphics_Startup();
		DebugString("HUD: v2 HUD %s (display %dx%d)\n", _Active ? "available" : "cannot draw, old sidebar kept", VisibleRect.Width, VisibleRect.Height);
	}
	return(_Active && VisibleRect.Height >= HUD_MIN_HEIGHT);
}


int Hud_Side_Width(void)
{
	if (!Hud_Active()) {
		return(SidebarClass::SIDE_WIDTH);
	}
	int width = (int)floorf(HUD_DESIGN_WIDTH * VisibleRect.Height / HUD_DESIGN_HEIGHT + 0.5f);
	return((width + 1) & ~1);
}


int Hud_Top_Height(void)
{
	return(Hud_Active() ? 0 : 16);
}


int Hud_Bottom_Height(void)
{
	return(Hud_Active() ? (int)floorf(96.0f * VisibleRect.Height / HUD_DESIGN_HEIGHT + 0.5f) : 0);
}


bool Hud_Banner(bool won, int text_id)
{
	if (!Hud_Active()) {
		return(false);
	}
	strncpy(_BannerText, Fetch_String(text_id), sizeof(_BannerText) - 1);
	_BannerText[sizeof(_BannerText) - 1] = '\0';
	_BannerIsWon = won;
	_BannerIsResult = false;
	_BannerIsOn = true;
	_BannerIsDrawn = false;
	return(true);
}


bool Hud_Banner_Result(char const * text, int winner)
{
	if (!Hud_Active()) {
		return(false);
	}
	strncpy(_BannerText, text, sizeof(_BannerText) - 1);
	_BannerText[sizeof(_BannerText) - 1] = '\0';
	_BannerIsWon = (winner >= 0);
	_BannerIsResult = true;
	_BannerWinner = winner;
	_BannerIsOn = true;
	_BannerIsDrawn = false;
	return(true);
}


int Hud_Rows(void)
{
	return(_Rows);
}


int Hud_Max_Rows(void)
{
	return(HUD_MAX_ROWS);
}


/// <summary>
/// Lays the build grid out again, as the cards' height depends on whether the sidebar shows captions.
/// </summary>
void Hud_Cameo_Text_Changed(void)
{
	if (_IsLaidOut) {
		Hud_Layout();
	}
}


/// <summary>
/// Lays the HUD out for the sidebar surface in hand.
/// This sizes the canvas, places every piece, and moves the sidebar's cameo buttons, its
/// background gadget and the radar pane to match. It is called whenever the sidebar is
/// repositioned, before the radar positions its own button.
/// </summary>
void Hud_Layout(void)
{
	if (!Hud_Active() || SidebarSurface == NULL) {
		return;
	}

	int width = SidebarSurface->Get_Width();
	int height = SidebarSurface->Get_Height();
	if (_Canvas == nullptr) {
		_Canvas = new ShellCanvasClass;
	}
	if (!_Canvas->Resize(width, height)) {
		return;
	}
	if (width != _Width || height != _Height) {
		_Cameos.clear();
		_CameosByName.clear();
	}
	_Width = width;
	_Height = height;
	_Scale = height / HUD_DESIGN_HEIGHT;

	float const left = 16.0f;
	float const inner = HUD_DESIGN_WIDTH - 32.0f;
	Set_Piece(PIECE_BRAND, left, 12.0f, 164.0f, 56.0f);
	Set_Piece(PIECE_CLOCK, 184.0f, 12.0f, 240.0f, 56.0f);
	Set_Piece(PIECE_CREDITS, left, 76.0f, 232.0f, 112.0f);
	Set_Piece(PIECE_POWER, 256.0f, 76.0f, 168.0f, 112.0f);
	Set_Piece(PIECE_RADARHEAD, left, 200.0f, inner, 36.0f);
	Set_Piece(PIECE_RADAR, left + 2.0f, 238.0f, inner - 4.0f, 270.0f);
	/*
	**	Mode buttons keep the approved 76 x 78 shape and align directly on the 4 build tab centres (64, 168, 272, 376).
	*/
	float const modew = 76.0f;
	float const modeh = 78.0f;
	float const modetop = 520.0f;
	float const tabw = 96.0f;
	float const tabh = 115.0f;
	float const tabgap = 8.0f;
	float const tabtop = 606.0f;
	for (int index = 0; index < HUD_MODES; index++) {
		float const tab_cx = left + index * (tabw + tabgap) + tabw * 0.5f;
		Set_Piece(PIECE_MODE + index, floorf(tab_cx - modew * 0.5f), modetop, modew, modeh);
	}
	for (int index = 0; index < HUD_TABS; index++) {
		Set_Piece(PIECE_TAB + index, left + index * (tabw + tabgap), tabtop, tabw, tabh);
	}
	_QueueRow = RuleGate::Build_Queues();
	_QueueRows = Queue_Rows_Wanted();
	float const qtabh = 30.0f;
	float const qtabw = 63.0f;
	for (int index = 0; index < BuildQueue::MAX; index++) {
		if (index < _QueueRows * HUD_QTAB_COLS) {
			Set_Piece(PIECE_QTAB + index, left + (index % HUD_QTAB_COLS) * (qtabw + 6.0f), 727.0f + (index / HUD_QTAB_COLS) * (qtabh + 6.0f), qtabw, qtabh);
		} else {
			Set_Piece(PIECE_QTAB + index, 0.0f, 0.0f, 0.0f, 0.0f);
		}
	}
	float const gridtop = 729.0f + _QueueRows * (qtabh + 6.0f);
	float const gridbottom = 2008.0f;
	// Cards are as tall as the cameo plus the foot (and caption), rounded to whole design units.
	float const cardw = 132.0f;
	float const fitratio = (cardw - 4.0f) * _Scale / 64.0f;
	_CameoScale = std::max(1, (int)floorf(fitratio + 0.015f));
	_CameoFit = (fitratio >= 0.985f) ? 1.0f : fitratio;
	float const cardh = floorf(HUD_CARD_TOP + (48.0f * _CameoScale * _CameoFit) / _Scale + (Map.IsCameoText ? HUD_CARD_CAPTION : 0.0f) + HUD_CARD_BAR + 0.5f);
	float const avail = gridbottom - gridtop;
	int rows = std::clamp((int)floorf((avail + HUD_CARD_GAP) / (cardh + HUD_CARD_GAP)), 1, HUD_MAX_ROWS);
	float pitch = cardh + HUD_CARD_GAP;
	if (rows > 1) {
		float spare = (avail - rows * cardh - (rows - 1) * HUD_CARD_GAP) / (rows - 1);
		pitch += floorf(std::min(spare, HUD_CARD_GAP));		// Whole-unit pitch; any remainder goes below the last row.
	}
	if (rows != _Rows) {
		_Rows = rows;
		Map.IsTabListDirty = true;		// Re-clamps the scroll position to the new page size.
	}
	for (int index = 0; index < HUD_CARDS; index++) {
		int row = index / HUD_COLUMNS;
		if (row < _Rows) {
			Set_Piece(PIECE_CARD + index, left + (index % HUD_COLUMNS) * (cardw + HUD_CARD_GAP), gridtop + row * pitch, cardw, cardh);
		} else {
			Set_Piece(PIECE_CARD + index, 0.0f, 0.0f, 0.0f, 0.0f);
		}
	}
	float const queuew = 63.0f;
	for (int index = 0; index < HUD_QUEUE; index++) {
		Set_Piece(PIECE_QUEUE + index, left + index * (queuew + 6.0f), 2020.0f, queuew, 64.0f);
	}
	Set_Piece(PIECE_PAGER, left, 2096.0f, inner, 48.0f);
	Set_Piece(PIECE_HOUSELIST, left, modetop, inner, 2096.0f + 48.0f - modetop);
	Set_Piece(PIECE_HOUSEBAR, left, modetop, inner, modeh);
	_IsLaidOut = true;

	/*
	**	The radar pane, for the radar's own drawing and clicks.
	*/
	Rect radar = Piece_Rect(_Pieces[PIECE_RADAR]);
	Map.RadX = radar.X;
	Map.RadY = radar.Y;
	Map.RadWidth = radar.Width;
	Map.RadHeight = radar.Height;
	Map.RadOffX = 0;
	Map.RadOffY = 0;
	Map.RadIWidth = radar.Width;
	Map.RadIHeight = radar.Height;
	Map.RadPWidth = radar.Width;
	Map.RadPHeight = radar.Height;

	/*
	**	The cameo buttons take the cards' places, so a click on a card runs the sidebar's
	**	own build, place, hold and cancel logic.
	*/
	for (int column = 0; column < HUD_COLUMNS; column++) {
		for (int row = 0; row < HUD_MAX_ROWS; row++) {
			Rect card = Piece_Rect(_Pieces[PIECE_CARD + row * HUD_COLUMNS + column]);
			SidebarClass::StripClass::SelectClass & button = SidebarClass::StripClass::SelectButton[column][row];
			button.Set_Position(SidebarRect.X + card.X, card.Y);
			if (Observer_View_Spectating()) {
				button.Set_Size(0, 0);		// A spectator's cards are read only.
			} else {
				button.Set_Size(card.Width, card.Height);
			}
		}
	}
	int below = radar.Y + radar.Height + 2;
	SidebarClass::Background.Set_Position(SidebarRect.X, below);
	SidebarClass::Background.Set_Size(width, height - below);

	Paint_Base();
	Bar_Layout();
}


void Hud_Activate(bool on)
{
	if (!Hud_Active()) {
		return;
	}
	_SuperGadget.Handler = Super_Click;
	_TauntGadget.Handler = Taunt_Click;
	_LogClick.Handler = Log_Click;
	_CmdGadget.Handler = Cmd_Click;
	_BayGadget.Handler = Bay_Click;
	_HordeVoteGadget.Handler = Horde_Vote_Click;
	std::vector<HudOverlayClass *> gadgets = {&_BarGadget, &_TimerGadget, &_ScoreGadget, &_BannerGadget, &_SuperGadget, &_CmdGadget, &_LogGadget, &_LogClick, &_TauntView, &_TauntGadget, &_TxGadget, &_WatchGadget, &_HillGadget, &_TimedGadget, &_BayGadget, &_AchGadget, &_SayGadget, &_HordeVoteGadget, &_TipGadget};
	for (HudOverlayClass & arrow : _HordeArrows) {
		gadgets.push_back(&arrow);
	}
	for (HudOverlayClass * gadget : gadgets) {
		if (on) {
			/*
			**	The sidebar only switches on after its buttons were removed or the
			**	button list was started afresh, so the gadget is never still linked here.
			*/
			gadget->Zap();
			if (gadget->IsFirst) {
				Map.Add_First_Button(*gadget);
			} else {
				Map.Add_A_Button(*gadget);
			}
			gadget->IsListed = true;
		} else if (!on && gadget->IsListed) {
			Map.Remove_A_Button(*gadget);
			gadget->IsListed = false;
		}
	}
}


/// <summary>
/// Opens or closes the message log panel; the ChatLog command calls this.
/// </summary>
void Hud_Log_Toggle(void)
{
	if (!Hud_Active() || !GameActive || !ScenarioActive) {
		return;
	}
	if (!_LogIsOn && Session.Messages.Is_Edit()) {
		return;
	}
	_LogIsOn = !_LogIsOn;
	_LogScroll = 0;
	_LogKey = 0;
	_TauntIsOn = false;
}


/// <summary>
/// Opens the chat panel if it is shut; the chat hotkeys call this where there is no inline line to type in.
/// </summary>
void Hud_Chat_Open(void)
{
	if (!_LogIsOn) {
		Hud_Log_Toggle();
	}
}


/// <summary>
/// Opens or closes the taunt menu; the TauntMenu command calls this.
/// </summary>
void Hud_Taunt_Toggle(void)
{
	Taunt_Toggle();
}


void Hud_Drop_Bay_Toggle(void)
{
	if (!Hud_Active() || !GameActive || !ScenarioActive || PlayerPtr == NULL || PlayerPtr->IsObserver || !GameModes::Is_Drop_Active()) {
		return;
	}
	DropStatusType status{};
	if (!GameModes::Drop_Status(PlayerPtr, status) || status.Prematch) {
		return;
	}
	_BayIsOpen = !_BayIsOpen;
	_BayFocus = _BayIsOpen;
	_BayKey = 0;
}


/// <summary>
/// Does for the Nth superweapon (counted as the cards are, from one) what a click on its card
/// does: starts targeting, or cancels it if that weapon is already being aimed.
/// </summary>
void Hud_Super_Activate(int number)
{
	if (!GameActive || !ScenarioActive || PlayerPtr == NULL || number < 1) {
		return;
	}
	std::vector<int> order = _SuperOrder;
	if (order.empty()) {
		for (int id = 0; id < PlayerPtr->SuperWeapon.Count(); id++) {
			if (PlayerPtr->SuperWeapon[id] != NULL && PlayerPtr->SuperWeapon[id]->Is_Present()) {
				order.push_back(id);
			}
		}
	}
	if (number > (int)order.size() || number > HUD_SUPER_MAX) {
		return;
	}
	int id = order[number - 1];
	if ((unsigned)id >= (unsigned)PlayerPtr->SuperWeapon.Count() || PlayerPtr->SuperWeapon[id] == NULL) {
		return;
	}
	if (Map.IsTargettingMode == id) {
		Map.IsTargettingMode = SUPER_NONE;
		return;
	}
	SidebarClass::StripClass::SelectClass::Item_Action(RTTI_SPECIAL, id, NULL, GadgetClass::LEFTPRESS);
}


void Hud_Invalidate(void)
{
	for (int index = 0; index < PIECE_COUNT; index++) {
		_Pieces[index].IsValid = false;
	}
	_Cameos.clear();
	_CameosByName.clear();
	_IsPushAll = true;
	_TimerKey = 0;
	_HillKey = 0;
	_TruceKey = 0;
	_HillSeeded = false;
	_HillBannerUntil = 0;
	Horde_Banners_Reset();
	_BayKey = 0;
	_BayIsOpen = false;
	_BayFocus = false;
	_WatchKey = 0;
	_WatchSeeded = false;
	_WatchState.clear();
	_TipKey = 0;
	_LastGather = -1000;
	for (int index = 0; index < BAR_COUNT; index++) {
		_BarPieces[index].IsValid = false;
	}
	_BannerIsOn = false;
	_BannerIsResult = false;
	_BannerIsDrawn = false;
	_TxEndHolding = false;
	_TxLogo.Side = -1;
	_TxLogo.Tint = 0u;
	_TxLogo.Pixels.clear();
	_TxLogo.EdgeRow.clear();
	_ScoreIsOn = false;
	_Log.clear();
	_SuperKey = 0;
	_SuperPressed = -1;
	_TauntIsOn = false;
	_TauntKey = 0;
	_CmdKey = 0;
	_CmdCount = 0;
	_CmdShownCount = 0;
	_SuperOrder.clear();
	_SuperReadyAt.clear();
	_SuperWasReady.clear();
	_SuperLevel.clear();
	_SuperCount = 0;
	_LogIsOn = false;
	_LogScroll = 0;
	_LogKey = 0;
	_LogEdit.clear();
	_LogScope = 0;
}


/// <summary>
/// Sends the line typed in the chat panel: over the network as the chat hotkeys do, and in a
/// game with nobody else to hear it, straight to the log as the player's own message.
/// </summary>
void Log_Send(bool network)
{
	if (_LogEdit.empty() || PlayerPtr == NULL) {
		return;
	}
	if (network) {
		ChatScopeType scope = ChatScopeType::Everyone;
		if (PlayerPtr->IsObserver) {
			scope = ChatScopeType::Observers;
		} else if (_LogScope == 1 && !Session.ObiWan) {
			scope = ChatScopeType::Allies;
		}
		Session.MessageScope = scope;
		Session.MessageTarget = -1;
		Session.MessageAddress = IPXAddressClass();
		Chat_Send(_LogEdit.c_str());
	} else {
		Chat_Show(PlayerPtr, ChatScopeType::Everyone, NULL, _LogEdit.c_str());
		Chat_Speech_Own(_LogEdit.c_str());
	}
	_LogEdit.clear();
	_LogScroll = 0;
}


/// <summary>
/// Handles the mouse over the HUD.
/// The cameo cards are the sidebar's own select buttons, and the radar is the radar's own
/// button, so this routine only tracks what the mouse is over and takes the clicks on the
/// tabs, the mode buttons, the pager and the queue.
/// </summary>
void Hud_Input(KeyNumType & input, Point2D const & xy)
{
	if (!Hud_Active() || !_IsLaidOut) {
		return;
	}
	/*
	**	Escape skips a transmission that is playing over a running (network) game.
	*/
	if (!_TxIsModal && _TxGadget.Width > 0 && (input & 0xFF) == KN_ESC && (input & KN_RLSE_BIT) == 0) {
		Tx_Skip();
		Speak(VOX_TRANSMISSION_ABORTED, true);
		input = KN_NONE;
	}

	// Orbital Drop's bay panel: its keys while it has the focus, the wheel over it, and a
	// click anywhere else (the panel's own gadget takes the clicks on it) gives the keys back.
	if (_BayBox.Width > 0) {
		bool const over = Bay_Hit(xy) != -2;
		KeyNumType const button = KeyNumType(input & ~KN_RLSE_BIT);
		if ((button == KN_LMOUSE || button == KN_RMOUSE) && (input & KN_RLSE_BIT) == 0 && !over) {
			_BayFocus = false;
			_BayKey = 0;
		}
		if (over) {
			Map.Override_Mouse_Shape(MOUSE_NORMAL, false);
			int const wheel = Game_Window_Take_Wheel();
			int const allrows = std::max(1, (_BayCount + HUD_BAY_COLUMNS - 1) / HUD_BAY_COLUMNS);
			if (wheel != 0 && allrows > _BayRows) {
				_BayScroll = std::clamp(_BayScroll + ((wheel > 0) ? -1 : 1), 0, allrows - _BayRows);
				_BayKey = 0;
			}
		}
		if (!(Scen != NULL && Scen->IsInputLocked) && Bay_Keyboard(input)) {
			input = KN_NONE;
		}
	}

	/*
	**	A superweapon card is acted on when its click is let go, one frame after the map has
	**	seen the release, so the click that chose the card can never also be the one that
	**	fires the weapon.
	*/
	if (_SuperPressed >= 0 && Keyboard != NULL && !Keyboard->Down(KN_LMOUSE)) {
		int pressed = _SuperPressed;
		_SuperPressed = -1;
		if (pressed < _SuperCount && Super_Hit(xy) == pressed) {
			SidebarClass::StripClass::SelectClass::Item_Action(RTTI_SPECIAL, _Supers[pressed].ID, NULL, GadgetClass::LEFTPRESS);
		}
	}

	/*
	**	The taunt menu: 1 to 8 send that taunt, Escape closes it.
	*/
	if (_TauntIsOn) {
		bool pressed = (input != KN_NONE) && (input & KN_RLSE_BIT) == 0;
		int code = (int)(input & 0xFF);
		if (!Taunt_Available()) {
			_TauntIsOn = false;
		} else if (pressed && code == KN_ESC) {
			_TauntIsOn = false;
			input = KN_NONE;
		} else if (pressed && (input & (KN_SHIFT_BIT|KN_CTRL_BIT|KN_ALT_BIT)) == 0 && ((code >= KN_1 && code <= KN_9) || code == KN_0)) {
			// 1 to 9 pick taunts 1 to 9 and 0 the tenth; the rest are clicked.
			int pick = (code == KN_0) ? 9 : code - KN_1;
			if (pick < _TauntCount && Taunt_Cooldown_Ms() == 0) {
				Taunt_Send(pick);
				_TauntIsOn = false;
			}
			input = KN_NONE;
		}
		if (_TauntIsOn) {
			int wheel = Game_Window_Take_Wheel();
			if (wheel != 0) {
				_TauntScroll = std::clamp(_TauntScroll + ((wheel > 0) ? -1 : 1), 0, std::max(0, _TauntCount - _TauntVisible));
				_TauntKey = 0;
			}
		}
	}

	/*
	**	Grid keys: a free letter chosen for each place in the build grid acts as a left-click
	**	on that card (Shift as the engine's Shift-click). Not while typing, with Ctrl or Alt
	**	held, or while a panel is open.
	*/
	if (!(Scen != NULL && Scen->IsInputLocked) && input != KN_NONE && (input & KN_RLSE_BIT) == 0 && Map.IsSidebarActive && Grid_Keys_On() && !Observer_View_Spectating() && !_LogIsOn && !_TauntIsOn && !Session.Messages.Is_Edit() && (input & (KN_CTRL_BIT|KN_ALT_BIT)) == 0) {
		int code = (int)(input & 0xFF);
		if (!HotkeyCommands.Is_Present((int)input)) {
			for (int slot = 0; slot < HUD_CARDS; slot++) {
				if (_GridCode[slot] != 0 && _GridCode[slot] == code && _Cards[slot].State != CARD_EMPTY) {
					HudCardStruct const & card = _Cards[slot];
					SidebarClass::StripClass::SelectClass::Item_Action(card.Type, card.ID, card.Factory, GadgetClass::LEFTPRESS);
					_LastGather = -1000;
					input = KN_NONE;
					break;
				}
			}
		}
	}

	/*
	**	Tab shows or hides the score card in a skirmish or network game, in place of the
	**	old list of names in the radar.
	*/
	/*
	**	The ChatLog command opens and closes the chat panel (Hud_Log_Toggle). While it is open it takes every key: the wheel and Page Up and Down scroll
	**	it, Escape closes it and the rest go to its entry line. The game is not paused.
	*/
	{
		bool pressed = (input != KN_NONE) && (input & KN_RLSE_BIT) == 0;
		int code = (int)(input & 0xFF);
		bool plainkey = (input & (KN_SHIFT_BIT|KN_CTRL_BIT|KN_ALT_BIT)) == 0;
		if (_LogIsOn) {
			int wheel = Game_Window_Take_Wheel();
			if (wheel != 0) {
				_LogScroll += (wheel > 0) ? 3 : -3;
			}
			bool mouse = (input & ~KN_RLSE_BIT) == KN_LMOUSE || (input & ~KN_RLSE_BIT) == KN_RMOUSE;
			if (pressed && plainkey && (code == KN_PGUP || code == KN_PGDN)) {
				_LogScroll += (code == KN_PGUP) ? _LogVisible - 1 : -(_LogVisible - 1);
			} else if (pressed && code == KN_ESC) {
				_LogIsOn = false;
			} else if (pressed && (input & (KN_CTRL_BIT|KN_ALT_BIT)) != 0 && HotkeyCommands.Is_Present((int)input) && HotkeyCommands[(int)input] == Find_Command("ChatLog")) {
				_LogIsOn = false;
			} else if (pressed && !mouse && !Session.Play) {
				bool network = (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET);
				KeyASCIIType ascii = (KeyASCIIType)(Keyboard->To_ASCII(input) & 0x00ff);
				if (code == (KN_RETURN & 0xFF)) {
					Log_Send(network);
				} else if (code == (KN_BACKSPACE & 0xFF)) {
					if (!_LogEdit.empty()) {
						_LogEdit.pop_back();
					}
				} else if (code == (KN_TAB & 0xFF)) {
					if (network && !PlayerPtr->IsObserver && !Session.ObiWan) {
						_LogScope = 1 - _LogScope;
					}
				} else if ((input & (KN_CTRL_BIT|KN_ALT_BIT)) == 0 && ascii >= ' ' && ascii <= 127 && !(input & KN_BUTTON) && (!(input & WWKEY_VK_BIT) || (ascii >= '0' && ascii <= '9'))) {
					if (_LogEdit.size() < 100) {
						_LogEdit.push_back((char)ascii);
					}
				}
			}
			if (!mouse) {
				input = KN_NONE;
			}
			_LogScroll = std::clamp(_LogScroll, 0, std::max(0, _LogRows - _LogVisible));
		}
	}

	// Escape takes a spectator back from a watched house to none.
	if (Spectate_Mode() == 2 && !_LogIsOn && !_TauntIsOn && !Session.Messages.Is_Edit() && (input & 0xFF) == KN_ESC && (input & (KN_RLSE_BIT|KN_SHIFT_BIT|KN_CTRL_BIT|KN_ALT_BIT)) == 0) {
		Observer_View_Watch(NULL);
		input = KN_NONE;
	}

	int part = 0;
	Point2D const pointer = Spawner_Frame_Checksum() ? Hud_Pointer() : xy;
	int bar = Bar_Hit(pointer);
	int super = Super_Hit(pointer);
	int hit = (super >= 0) ? PIECE_COUNT + HUD_SUPER_HIT + super : ((bar >= 0) ? PIECE_COUNT + bar : ((bar == -2 && Map.IsSidebarActive) ? Hit_Test(pointer, part) : -1));
	if (bar != -2 || super >= 0) {
		Map.Override_Mouse_Shape(MOUSE_NORMAL, false);
	}
	if (hit != _Hover || part != _HoverPart) {
		_Hover = hit;
		_HoverPart = part;
		_HoverSince = timeGetTime();
		Map.Flag_To_Redraw();
	}

	/*
	**	Above the radar no gadget covers the sidebar, so the pointer is put back to
	**	normal here.
	*/
	if (xy.X >= SidebarRect.X && xy.X < SidebarRect.X + _Width && xy.Y < Map.RadY) {
		Map.Override_Mouse_Shape(MOUSE_NORMAL, false);
	}

	KeyNumType plain = KeyNumType(input & ~KN_RLSE_BIT);
	if (plain != KN_LMOUSE && plain != KN_RMOUSE) {
		return;
	}

	/*
	**	A superweapon card does what its sidebar cameo does: a left press starts targeting
	**	(the map click then fires, a right-click cancels) and a right press cancels.
	*/
	if (super >= 0) {
		input = KN_NONE;		// The card's own gadget has dealt with the click.
		return;
	}
	bool press = (input & KN_RLSE_BIT) == 0;
	bool leftbutton = (plain == KN_LMOUSE);

	/*
	**	A click on the command bar runs the button's command, the one its hotkey runs.
	*/
	if (bar != -2) {
		if (bar >= BAR_COUNT && bar < BAR_COUNT + HUD_TEAMS) {

			/*
			**	A team tab: a click selects the team, as its number key does; a second
			**	click soon after selects it and centres the view on it.
			*/
			if (press && leftbutton && _Teams[bar - BAR_COUNT].Count > 0) {
				int team = bar - BAR_COUNT;
				unsigned when = timeGetTime();
				bool twice = (_TeamClick == team && when - _TeamClickAt < 450);
				CommandClass const * command = Team_Command(twice ? "Center" : "Select", team);
				if (command == NULL) {
					command = Team_Command("Select", team);
				}
				if (command != NULL) {
					command->Execute();
				}
				_TeamClick = twice ? -1 : team;
				_TeamClickAt = when;
				_TeamFrame = -1000;
			}
			input = KN_NONE;
			return;
		}
		if (bar >= 0 && bar != BAR_SELECTION && press && leftbutton) {
			CommandClass const * command = Bar_Command(bar);
			if (command != NULL && Bar_Is_Enabled(bar)) {
				command->Execute();
			} else {
				Sound_Effect(Rule->ScoldSound);
			}
		}
		input = KN_NONE;
		return;
	}
	if (hit < 0) {
		return;
	}

	bool const spectating = Observer_View_Spectating();
	if (hit == PIECE_HOUSELIST || hit == PIECE_HOUSEBAR) {

		/*
		**	A spectator's houses: a row or cell watches that house, the switcher's eye goes
		**	back to none. Choosing what to look at is all a click here does.
		*/
		if (press && leftbutton && part > 0) {
			HouseClass * houses[HUD_WATCH_HOUSES];
			int const count = Observer_View_Houses(houses, HUD_WATCH_HOUSES);
			int const index = (hit == PIECE_HOUSELIST) ? part - 1 : part - 2;
			if (index < 0) {
				Observer_View_Watch(NULL);
			} else if (index < count) {
				Observer_View_Watch(houses[index]);
			}
		}
		input = KN_NONE;
	} else if (hit == PIECE_CLOCK) {
		if (press && leftbutton && part == 1) {
			AccessOptions.HudClock = ClockFace::Next(AccessOptions.HudClock);
			_ClockFlashUntil = timeGetTime() + 220;
			Options.Save_Settings();
		}
		input = KN_NONE;
	} else if (hit >= PIECE_QTAB && hit < PIECE_COUNT) {
		if (press && leftbutton && !spectating) {
			int const qtab = std::clamp(Map.ActiveTab, 0, HUD_TABS - 1);
			int list[BuildQueue::MAX];
			int const ordinal = hit - PIECE_QTAB;
			if (ordinal < Tab_Queue_List(qtab, list)) {

				/*
				**	One click selects the queue; a second soon after on the same tab brings the
				**	camera to the factory building it belongs to.
				*/
				static int _QueueClick = -1;
				static unsigned _QueueClickAt = 0;
				unsigned const when = timeGetTime();
				bool const twice = (_QueueClick == hit && when - _QueueClickAt < 450);
				Select_Tab_Queue(qtab, list[ordinal]);
				if (twice) {
					Center_On_Queue(qtab, list[ordinal]);
				}
				_QueueClick = twice ? -1 : hit;
				_QueueClickAt = when;
			}
		}
		input = KN_NONE;
	} else if (hit >= PIECE_TAB && hit < PIECE_TAB + HUD_TABS) {
		if (press && leftbutton) {
			Map.Set_Active_Tab(hit - PIECE_TAB);
			if (spectating) {
				_LastGather = -1000;
			}
		}
		input = KN_NONE;
	} else if (hit >= PIECE_MODE && hit < PIECE_MODE + HUD_MODES) {
		int mode = hit - PIECE_MODE;
		if (press && leftbutton) {
			if (!Mode_Is_Enabled(mode)) {
				Sound_Effect(Rule->ScoldSound);
			} else {
				switch (mode) {
					case MODE_REPAIR:
						Map.Repair_Mode_Control(-1);
						break;
					case MODE_SELL:
						Map.Sell_Mode_Control(-1);
						break;
					case MODE_POWER:
						Map.Power_Mode_Control(-1);
						break;
					case MODE_WAYPOINT:
						Map.Waypoint_Mode_Control(-1);		// The engine's own waypoint mode, as the classic sidebar button.
						break;
					case MODE_OPTIONS:
						Queue_Options();
						break;
				}
			}
		}
		input = KN_NONE;
	} else if (hit == PIECE_PAGER) {
		if (press && leftbutton && part != 0 && !spectating) {
			if (!Turn_Page(part < 0)) {
				Sound_Effect(Rule->ScoldSound);
			}
		}
		input = KN_NONE;
	} else if (hit >= PIECE_QUEUE && hit < PIECE_QUEUE + HUD_QUEUE) {
		HudCardStruct const & item = _Queue[hit - PIECE_QUEUE];
		if (press && item.State != CARD_EMPTY) {
			if (item.Queue > 0) {
				// A queue that is not selected: either button shows it, as hold and cancel act on the selected queue only.
				int const tab = SidebarClass::Tab_For_Type(item.Type, item.ID);
				Map.Set_Active_Tab(tab);
				if (!spectating && PlayerPtr != NULL) {
					Send_Queue_Choice(Tab_Queue_Kind(tab), item.Queue - 1);
				}
			} else if (leftbutton) {
				Map.Set_Active_Tab(SidebarClass::Tab_For_Type(item.Type, item.ID));
			} else if (!spectating) {
				/*
				**	The factory is looked up afresh: the one noted when the queue was last
				**	gathered may have gone since.
				*/
				for (int c = 0; c < SidebarClass::COLUMNS; c++) {
					SidebarClass::StripClass const & strip = Map.Column[c];
					for (int i = 0; i < strip.BuildableCount; i++) {
						SidebarClass::StripClass::BuildType const & build = strip.Buildables[i];
						if (build.BuildableType == item.Type && build.BuildableID == item.ID) {
							SidebarClass::StripClass::SelectClass::Item_Action(build.BuildableType, build.BuildableID, build.Factory, GadgetClass::RIGHTPRESS);
							c = SidebarClass::COLUMNS;
							break;
						}
					}
				}
			}
			_LastGather = -1000;
		}
		input = KN_NONE;
	}
}


/// <summary>
/// Brings the HUD up to date.
/// Every piece carries a key made from what it shows; a piece is rasterised again only
/// when its key changes, and only its rectangle is copied to the sidebar surface. On a
/// frame where nothing changed this costs a few dozen comparisons and no drawing.
/// </summary>
/// <param name="complete">Must the whole sidebar surface be refreshed from the cache?</param>
/// <param name="listchanged">Has the sidebar flagged its build lists, tabs or strips as changed?</param>
void Hud_Draw(bool complete, bool listchanged)
{
	FrameProf::Scope prof_hud(FrameProf::S_Hud);
	if (!Hud_Active() || !_IsLaidOut || _Canvas == nullptr || SidebarSurface == NULL) {
		return;
	}
	if (SidebarSurface->Get_Width() != _Width || SidebarSurface->Get_Height() != _Height || _QueueRow != RuleGate::Build_Queues() || _QueueRows != Queue_Rows_Wanted()) {
		Hud_Layout();
	}

	bool movie = Map.Is_Playing_Movie();
	if (_WasMovie && !movie) {
		complete = true;
	}
	_WasMovie = movie;
	if (complete) {
		_IsPushAll = true;
	}

	bool online = Map.Is_Radar_Active();
	unsigned now = timeGetTime();
	unsigned const radarnow = Spawner_Render_Clock_Ms();
	float radaropen = 0.0f;
	RadarFx::Look const radarlook = _RadarTimeline.Update(online, radarnow, AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED, radaropen);
	bool const radarowned = (radarlook == RadarFx::LOOK_ONLINE);
	if (_RadarTimeline.Take_Finished()) {
		Map.Request_Full_Redraw();
	}
	unsigned long long key;
	unsigned long long const seed = 1469598103934665603ULL;
	unsigned accent = Accent();

	/*
	**	A spectator's sidebar (observerview.h) shows other pieces than a player's, and other
	**	pieces again once a house is watched: a change of either starts the panel afresh.
	*/
	int const spectate = Spectate_Mode();
	HouseClass * const watched = (spectate == 2) ? Observer_View_House() : NULL;
	unsigned const sideaccent = (watched != NULL) ? Accent_For(watched) : accent;
	{
		static unsigned long long _shown = 0;
		unsigned long long const shown = Hash_Add(Hash_Add(seed, (unsigned)spectate), (unsigned long long)(uintptr_t)watched);
		if (shown != _shown) {
			_shown = shown;
			Paint_Base();
			_LastGather = -1000;
		}
	}
	char watchname[48] = {};
	if (watched != NULL) {
		strncpy(watchname, (char const *)watched->IniName, sizeof(watchname) - 1);
		Upper(watchname);
	}

	/*
	**	Brand, clocks, credits, power, radar state.
	*/
	unsigned const watchcolour = (watched != NULL) ? House_Accent(watched) : sideaccent;
	key = Hash_Text(Hash_Add(Hash_Add(Hash_Add(seed, accent), (unsigned)spectate), watchcolour), watchname);
	key = Hash_Add(key, Logo_Tint(spectate != 0 ? (HouseClass const *)watched : PlayerPtr));
	if (!_Pieces[PIECE_BRAND].IsValid || key != _Pieces[PIECE_BRAND].Key) {
		_Pieces[PIECE_BRAND].Key = key;
		if (spectate != 0) {
			Paint_Brand_Spectator(_Pieces[PIECE_BRAND], watchname, watchcolour, watched);
		} else {
			Paint_Brand(_Pieces[PIECE_BRAND]);
		}
	}

	/*
	**	The clock piece shows the match timer or the game clock, whichever the player last clicked to.
	**	Both are read, never written: the match timer from the scenario's elapsed timer, the game clock
	**	from the day and night cycle's phase at the current frame.
	*/
	int const clockmode = ClockFace::Clamp(AccessOptions.HudClock);
	int gameseconds = 0;
	int daymins = ClockFace::NO_TIME;
	if (clockmode == ClockFace::MODE_TIME_OF_DAY) {
		int phase = 0;
		bool running = false;
		if (IonStormClass::Clock_Phase(phase, running)) {
			daymins = ClockFace::Minutes_From_Phase(phase);
		}
	} else {
		gameseconds = (Scen != NULL) ? (int)(Scen->ElapsedTimer.Value() / TIMER_SECOND) : 0;
	}
	SYSTEMTIME local;
	GetLocalTime(&local);
	bool const clockhover = (_Hover == PIECE_CLOCK && _HoverPart == 1);
	bool const clockflash = (int)(_ClockFlashUntil - now) > 0;
	WeatherWord::Readout sky;
	IonStormClass::Weather_Readout(sky, false);
	int moon = -1;
	if (clockmode == ClockFace::MODE_TIME_OF_DAY && daymins >= 0 && !ClockFace::Is_Daytime(daymins)) {
		IonStormClass::Moon_Phase(moon);
	}
	key = Hash_Add(Hash_Add(Hash_Add(seed, (unsigned)gameseconds), local.wHour), local.wMinute);
	key = Hash_Add(Hash_Add(key, (unsigned)(clockmode + 1) * 4096u + (unsigned)(daymins + 1)), (clockhover ? 1u : 0u) + (clockflash ? 2u : 0u));
	key = Hash_Add(Hash_Add(key, (unsigned)sky.Now * 256u + (unsigned)sky.Event), (unsigned)(moon + 1));
	if (!_Pieces[PIECE_CLOCK].IsValid || key != _Pieces[PIECE_CLOCK].Key) {
		_Pieces[PIECE_CLOCK].Key = key;
		char game[32];
		char clock[16];
		int glyph = 0;
		if (clockmode == ClockFace::MODE_TIME_OF_DAY) {
			ClockFace::Format_Time_Of_Day(game, daymins);
			glyph = (daymins >= 0 && !ClockFace::Is_Daytime(daymins)) ? 2 : 1;
		} else {
			Format_Clock(game, gameseconds, "T+");
		}
		sprintf(clock, "%02d:%02d", local.wHour, local.wMinute);
		char weather[40];
		Weather_Label(weather, sizeof(weather), sky.Now, sky.Event);
		Paint_Clock(_Pieces[PIECE_CLOCK], game, ClockFace::Label(clockmode, weather), glyph, clock, clockhover, clockflash, moon);
	}

	if (spectate == 0) {
		bool observer = (PlayerPtr != NULL && PlayerPtr->IsObserver);
		int credits = Map.Credits.Current;
		int income = Income_Per_Minute(PlayerPtr);
		int stored = (PlayerPtr != NULL) ? PlayerPtr->Tiberium.Get_Total_Amount() : 0;
		int capacity = (PlayerPtr != NULL) ? PlayerPtr->Capacity : 0;
		key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(seed, (unsigned)credits), (unsigned)income), observer ? 1u : 0u), accent), (unsigned)stored), (unsigned)capacity);
		if (!_Pieces[PIECE_CREDITS].IsValid || (key != _Pieces[PIECE_CREDITS].Key && (complete || (Frame & 1) == 0 || credits == Map.Credits.Credits))) {
			_Pieces[PIECE_CREDITS].Key = key;
			Paint_Credits(_Pieces[PIECE_CREDITS], credits, income, observer, stored, capacity);
		}
	} else if (watched != NULL) {
		int credits = watched->Available_Money();
		int income = Income_Per_Minute(watched);
		int stored = watched->Tiberium.Get_Total_Amount();
		int capacity = watched->Capacity;
		key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(seed, (unsigned)credits), (unsigned)income), sideaccent), (unsigned)stored), (unsigned)capacity);
		if (!_Pieces[PIECE_CREDITS].IsValid || key != _Pieces[PIECE_CREDITS].Key) {
			_Pieces[PIECE_CREDITS].Key = key;
			_PaintHouse = watched;
			Paint_Credits(_Pieces[PIECE_CREDITS], credits, income, false, stored, capacity);
			_PaintHouse = nullptr;
		}
	} else if (!_Pieces[PIECE_CREDITS].IsValid) {
		Paint_Off(_Pieces[PIECE_CREDITS], "CR");
	}

	if (spectate != 1) {
		HouseClass const * powered = (watched != NULL) ? watched : PlayerPtr;
		int output = (powered != NULL) ? powered->Power : 0;
		int drain = (powered != NULL) ? powered->Drain : 0;
		bool powerbeat = (drain > output) && ((now / 600) & 1) == 0;
		key = Hash_Add(Hash_Add(Hash_Add(seed, (unsigned)output), (unsigned)drain), powerbeat ? 1u : 0u);
		if (!_Pieces[PIECE_POWER].IsValid || key != _Pieces[PIECE_POWER].Key) {
			_Pieces[PIECE_POWER].Key = key;
			Paint_Power(_Pieces[PIECE_POWER], output, drain, powerbeat);
		}
	} else if (!_Pieces[PIECE_POWER].IsValid) {
		Paint_Off(_Pieces[PIECE_POWER], "PWR");
	}

	bool const radar_lowpower = !online && (spectate != 1) && (Radar_Down_Cause() == RadarFx::CAUSE_LOW_POWER);
	key = Hash_Add(Hash_Add(seed, online ? 1u : 0u), radar_lowpower ? 1u : 0u);
	if (!_Pieces[PIECE_RADARHEAD].IsValid || key != _Pieces[PIECE_RADARHEAD].Key) {
		_Pieces[PIECE_RADARHEAD].Key = key;
		Paint_Radar_Head(_Pieces[PIECE_RADARHEAD], online, radar_lowpower);
	}

	/*
	**	The radar pane belongs to the radar while it is on; while it is off the HUD
	**	shows its own "no signal" face there, over whatever the radar cleared.
	*/
	if (!radarowned) {
		bool wasvalid = _Pieces[PIECE_RADAR].IsValid;
		static unsigned noisephase = 0;
		bool const moving = (radarlook != RadarFx::LOOK_OFFLINE);
		unsigned phase = radarnow / (moving ? 50u : 140u);
		if (!wasvalid || phase != noisephase || moving || Map.LastDrawRect.Is_Valid()) {
			noisephase = phase;
			_PaintHouse = watched;
			Paint_Radar_Offline(_Pieces[PIECE_RADAR], phase, radarnow, radarlook, radaropen, moving ? RadarFx::CAUSE_NONE : Radar_Down_Cause());
			_PaintHouse = nullptr;
		}
		Map.LastDrawRect = RECT_NONE;
	} else {
		_Pieces[PIECE_RADAR].IsValid = false;
	}

	/*
	**	A spectator's houses: the list while none is watched, the switcher while one is.
	*/
	if (spectate != 0) {
		HudWatchRowStruct rows[HUD_WATCH_HOUSES];
		int const count = Watch_Rows(rows);
		int const index = (spectate == 1) ? PIECE_HOUSELIST : PIECE_HOUSEBAR;
		HudPieceStruct & piece = _Pieces[index];
		int const hover = (_Hover == index) ? _HoverPart - 1 : -1;
		key = Hash_Add(Watch_Rows_Key(rows, count), (unsigned)(hover + 2));
		if (!piece.IsValid || key != piece.Key) {
			piece.Key = key;
			if (spectate == 1) {
				Paint_House_List(piece, rows, count, hover);
			} else {
				Paint_House_Bar(piece, rows, count, hover);
			}
		}
	}

	/*
	**	Mode buttons.
	*/
	for (int mode = 0; mode < HUD_MODES && spectate == 0; mode++) {
		HudPieceStruct & piece = _Pieces[PIECE_MODE + mode];
		bool on = Mode_Is_On(mode);
		bool enabled = Mode_Is_Enabled(mode);
		bool hover = (_Hover == PIECE_MODE + mode);
		key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(seed, on ? 1u : 0u), enabled ? 1u : 0u), hover ? 1u : 0u), accent);
		if (Options.ShowKeyHints) {
			char chip[8];
			bool applies = false;
			if (Mode_Chip(mode, chip, applies)) {
				key = Hash_Text(Hash_Add(key, applies ? 2u : 1u), chip);
			}
		}
		if (!piece.IsValid || key != piece.Key) {
			piece.Key = key;
			Paint_Mode(piece, mode, on, enabled, hover);
		}
	}

	/*
	**	Tabs.
	*/
	int tabstate = Map.IsSidebarActive ? Map.Tab_State() : 0;
	Map.LastTabState = tabstate;
	if (spectate == 2) {
		tabstate = _WatchTabs;
	}
	for (int tab = 0; tab < HUD_TABS && spectate != 1; tab++) {
		HudPieceStruct & piece = _Pieces[PIECE_TAB + tab];
		bool active = (Map.ActiveTab == tab);
		bool flash = (tabstate & (1 << tab)) != 0;
		bool ready = (tabstate & (1 << (tab + 8))) != 0;
		bool hover = (_Hover == PIECE_TAB + tab);
		key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(seed, active ? 1u : 0u), flash ? 1u : 0u), ready ? 1u : 0u), hover ? 1u : 0u), sideaccent);
		key = Hash_Add(key, Options.ShowKeyHints ? 1u : 0u);
		if (Options.ShowKeyHints) {
			key = Hash_Text(key, Command_Key(Find_Command(_TabCommands[tab])).c_str());
		}
		if (!piece.IsValid || key != piece.Key) {
			piece.Key = key;
			_PaintHouse = watched;
			Paint_Tab(piece, tab, active, flash, ready, hover);
			_PaintHouse = nullptr;
		}
	}

	// Build queue tabs, one for each queue of the tab in use, labelled with the queue's number; none while it has a single queue.
	if (_QueueRow && spectate == 0) {
		int const qtab = std::clamp(Map.ActiveTab, 0, HUD_TABS - 1);
		int list[BuildQueue::MAX];
		int const qcount = Tab_Queue_List(qtab, list);
		for (int slot = 0; slot < _QueueRows * HUD_QTAB_COLS; slot++) {
			HudPieceStruct & piece = _Pieces[PIECE_QTAB + slot];
			bool const shown = (qcount > 1 && slot < qcount);
			int const queue = shown ? list[slot] : -1;
			bool const active = shown && Tab_Queue_Is_Active(qtab, queue);
			bool const hover = (_Hover == PIECE_QTAB + slot);
			FactoryClass * factory = shown ? Tab_Queue_Factory(qtab, queue) : NULL;
			bool const ready = (factory != NULL && factory->Get_Object() != NULL && factory->Has_Completed());
			int const percent = (factory != NULL && factory->Get_Object() != NULL) ? factory->Completion() * 100 / FactoryClass::STEP_COUNT : 0;
			key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(seed, shown ? 1u : 0u), active ? 1u : 0u), hover ? 1u : 0u), (unsigned)percent), ready ? 1u : 0u);
			key = Hash_Add(Hash_Add(key, sideaccent), (unsigned)(queue + 1));
			if (!piece.IsValid || key != piece.Key) {
				piece.Key = key;
				Paint_Queue_Tab(piece, BuildQueue::Number_Of(queue), shown, active, hover, percent, ready);
			}
		}
	}

	/*
	**	Cards and queue. What they show is gathered when the sidebar says something
	**	changed, and a few times a second besides, since power and prerequisites change
	**	what can be built without the sidebar being told.
	*/
	if (listchanged || complete || Frame - _LastGather >= 6 || Frame < _LastGather) {
		Gather();
	}
	unsigned marquee = now / 60;
	_PaintHouse = watched;		// A watched house's production is shown in its colour; nothing on it is clickable.
	for (int slot = 0; slot < _Rows * HUD_COLUMNS && spectate != 1; slot++) {
		HudPieceStruct & piece = _Pieces[PIECE_CARD + slot];
		bool hover = (_Hover == PIECE_CARD + slot) && spectate == 0;
		key = Hash_Add(Hash_Add(Hash_Add(Card_Key(_Cards[slot]), hover ? 1u : 0u), sideaccent), Map.IsCameoText ? 1u : 0u);
		key = Hash_Add(key, Options.ShowKeyHints ? (unsigned)_GridChip[slot][0] : 0u);
		if (Map.IsCameoText && _Cards[slot].State != CARD_EMPTY && strlen(_Cards[slot].Name) > 8 && _Canvas->Measure(_Cards[slot].Name, SHELL_FONT_BODY_BOLD, 16.0f) > _Pieces[PIECE_CARD + slot].W - 16.0f) {
			key = Hash_Add(key, hover ? marquee : marquee / 2);		// A name too long even at its smallest scrolls.
		}
		int pulse = 0;
		if (_Cards[slot].State == CARD_READY) {
			pulse = (int)((now / 180) % 6);		// A ready card pulses; only it is redrawn for that.
			key = Hash_Add(key, (unsigned)(pulse >= 3));
		}
		if (!piece.IsValid || key != piece.Key) {
			piece.Key = key;
			Paint_Card(piece, _Cards[slot], hover, marquee, pulse);
		}
	}
	for (int slot = 0; slot < HUD_QUEUE && spectate != 1; slot++) {
		HudPieceStruct & piece = _Pieces[PIECE_QUEUE + slot];
		bool hover = (_Hover == PIECE_QUEUE + slot);
		key = Hash_Add(Hash_Add(Card_Key(_Queue[slot]), hover ? 1u : 0u), sideaccent);
		if (!piece.IsValid || key != piece.Key) {
			piece.Key = key;
			Paint_Queue(piece, _Queue[slot], hover);
		}
	}
	_PaintHouse = nullptr;

	if (spectate != 1) {
		int page = (spectate == 0) ? Page_Number() : 1;
		int pages = (spectate == 0) ? Page_Count() : 1;
		int pagerhover = (spectate == 0 && _Hover == PIECE_PAGER) ? _HoverPart : 0;
		key = Hash_Add(Hash_Add(Hash_Add(seed, (unsigned)page), (unsigned)pages), (unsigned)(pagerhover + 2));
		if (!_Pieces[PIECE_PAGER].IsValid || key != _Pieces[PIECE_PAGER].Key) {
			_Pieces[PIECE_PAGER].Key = key;
			Paint_Pager(_Pieces[PIECE_PAGER], page, pages, pagerhover);
		}
	}

	/*
	**	A full refresh copies the cached canvas over, around the radar pane while the
	**	radar owns it.
	*/
	if (_IsPushAll) {
		_IsPushAll = false;
		if (radarowned) {
			Rect radar = Piece_Rect(_Pieces[PIECE_RADAR]);
			Push_Rect(0, 0, _Width, radar.Y);
			Push_Rect(0, radar.Y, radar.X, radar.Height);
			Push_Rect(radar.X + radar.Width, radar.Y, _Width - radar.X - radar.Width, radar.Height);
			Push_Rect(0, radar.Y + radar.Height, _Width, _Height - radar.Y - radar.Height);
		} else {
			Push_Rect(0, 0, _Width, _Height);
		}
	}

	/*
	**	Whatever the radar drew this frame goes to the visible page too.
	*/
	if (radarowned && (complete || Map.LastDrawRect.Is_Valid()) && GameActive && ScenarioActive && VisibleSurface != NULL) {
		Rect rect = complete ? Piece_Rect(_Pieces[PIECE_RADAR]) : Map.LastDrawRect;
		VisibleSurface->Blit_From(Rect(rect.X + SidebarRect.X, rect.Y, rect.Width, rect.Height), *SidebarSurface, rect);
	}

	FrameProf::Mark prof_updates;
	Update_Bar();
	Update_Super();
	Update_Cmds();
	Update_Timer();
	Update_Score();
	Update_Watch();
	Update_Hill();
	Update_Timed();
	Update_Achievement_Toast();
	Update_Horde_Arrows();
	Update_Say_Caption();
	Update_Bay();
	Update_Banner();
	Update_Log();
	Update_Taunt();
	Update_Tip();
	prof_updates.Stop(FrameProf::S_Hud_Update);

	/*
	**	In a network game the transmission plays over the running game: the window is a
	**	cached picture copied onto the composite, and only the movie inside it changes.
	**	When the transmission finishes, hold the spinning house emblem on grid ~1500 ms before closing.
	*/
	if (!_TxIsModal && !Tx_Pauses()) {
		if (IngameVQ.Count() > 0 || _TxMovie != nullptr) {
			_TxEndHolding = false;
			bool fresh = false;
			bool dressed = false;
			if (Tx_Step(fresh, dressed)) {
				if (_TxGadget.Width > 0) {
					_TxGadget.IsArmed = true;
				}
			} else if (_TxHasWindow) {
				_TxEndHolding = true;
				_TxEndedAt = now;
				_TxEndLastDraw = now;
				Tx_Draw_End_Logo(now);
				_TxGadget.X = _TxWindow.X;
				_TxGadget.Y = _TxWindow.Y;
				_TxGadget.Width = _TxWindow.Width;
				_TxGadget.Height = _TxWindow.Height;
				_TxGadget.IsArmed = true;
			}
		} else if (_TxEndHolding) {
			if (now - _TxEndedAt >= 1500u) {
				_TxEndHolding = false;
				_TxHasWindow = false;
				Tx_Close();
			} else {
				if (now - _TxEndLastDraw >= 20u) {
					_TxEndLastDraw = now;
					Tx_Draw_End_Logo(now);
				}
				_TxGadget.X = _TxWindow.X;
				_TxGadget.Y = _TxWindow.Y;
				_TxGadget.Width = _TxWindow.Width;
				_TxGadget.Height = _TxWindow.Height;
				_TxGadget.IsArmed = true;
			}
		}
	}
}


void Hud_Timer_Flash(void)
{
	_TimerFlashUntil = timeGetTime() + 900;
}


void Hud_Radar_Backdrop(void)
{
	if (SidebarSurface != NULL) {
		SidebarSurface->Fill_Rect(Rect(Map.RadX, Map.RadY, Map.RadWidth, Map.RadHeight), DSurface::Build_Hicolor_Pixel(5, 6, 7));
	}
}


/// <summary>
/// Takes an in-game movie for the transmission window.
/// The movie was opened to draw on the sidebar; it is pointed at an off-screen surface of
/// the HUD's instead, so nothing of it reaches the radar or the sidebar.
/// </summary>
/// <returns>bool; Was the movie taken? If not, it cannot be shown and should be discarded.</returns>
bool Hud_Transmission_Attach(VQHandle * handle)
{
	if (!Hud_Active() || handle == NULL || handle->VQA == NULL) {
		return(false);
	}
	int width = handle->VQA->Get_VQA_Width();
	int height = handle->VQA->Get_VQA_Height();
	if (width <= 0 || height <= 0) {
		return(false);
	}

	/*
	**	Queued movies share the surface, so it only changes size while nothing is queued.
	*/
	if (_TxWork == nullptr || _TxWork->Get_Width() < width || _TxWork->Get_Height() < height) {
		if (_TxWork != nullptr && IngameVQ.Count() > 0) {
			return(false);
		}
		delete _TxWork;
		_TxWork = new DSurface(std::max(width, 640), std::max(height, 480));
	}
	if (_TxWork->Bytes_Per_Pixel() <= 0) {
		return(false);
	}

	/*
	**	The movies of a transmission are remembered by name, so that it can be replayed.
	**	A movie queued while nothing else is starts a new transmission.
	*/
	if (!_TxIsReplay) {
		if (IngameVQ.Count() == 0 && !_TxIsModal) {
			_TxNames.clear();
		}
		_TxNames.push_back(handle->VQA->Get_Filename());
	}

	handle->DrawSurface = _TxWork;
	handle->VQA->Set_Draw_Buffer(NULL, _TxWork->Stride() / _TxWork->Bytes_Per_Pixel(), _TxWork->Get_Height());
	handle->InitialRect = Rect(0, 0, width, height);
	handle->StretchRect = handle->InitialRect;
	return(true);
}


/// <summary>
/// Plays the queued in-game movies as a transmission, in solo play.
/// This is called from the game loop between frames, beside the in-game menus, and pauses
/// the scenario the same way they do (Pause_Scenario and Resume_Scenario), so neither the
/// simulation, the game clock nor the mission timer moves while the transmission is up.
/// Escape skips to the end. At the end the window stays on its last frame, still paused,
/// with REPLAY (R) and RESUME (Enter or Escape) buttons; only RESUME lets the game go on.
/// A network game is never paused; there the transmission plays over the running game from
/// Hud_Draw instead, and closes by itself.
/// </summary>
void Hud_Transmission_Run(void)
{
	if (!Hud_Active() || Debug_Map || IngameVQ.Count() == 0 || !Tx_Pauses() || !GameActive) {
		return;
	}
	if (PlayerWins || PlayerLoses || CompositeSurface == NULL || !_IsLaidOut) {
		return;
	}

	Pause_Scenario();
	Pause_Ingame_Movie(false);		// The pause stopped the movie as well; it is what is to play.
	Keyboard->Clear();
	_TxIsModal = true;
	_TxGadget.IsDimming = true;
	_TxHasWindow = false;

	bool ended = false;
	int hover = -1;
	unsigned shown = timeGetTime();
	while (GameActive) {
		if (OwnerDraw::Dialog_Message_Handler()) {
			break;
		}

		/*
		**	Keys and clicks. While it plays, Escape alone skips to the end. At the end,
		**	Enter or Escape resumes, R replays, and the buttons take clicks.
		*/
		bool skip = false;
		int choice = -1;
		while (Keyboard->Check() != KN_NONE) {
			int key = Keyboard->Get();
			if (key & KN_RLSE_BIT) {
				continue;
			}
			int code = key & 0xFF;
			if (!ended) {
				if (code == KN_ESC) {
					skip = true;
				}
			} else if (code == KN_ESC || code == KN_RETURN) {
				choice = 1;
			} else if (code == KN_R) {
				choice = 0;
			} else if (code == KN_LMOUSE) {
				int button = Tx_Button_At(Keyboard->MouseQX, Keyboard->MouseQY);
				if (button >= 0) {
					choice = button;
				}
			}
		}

		if (!ended) {
			bool fresh = false;
			bool dressed = false;
			bool playing = true;
			if (skip) {
				Tx_Skip();
				Speak(VOX_TRANSMISSION_ABORTED, true);
				playing = false;
			} else {
				playing = Tx_Step(fresh, dressed);
			}
			if (fresh && _TxHasWindow) {

				Tx_Show();
			}
			if (!playing) {

				/*
				**	Over. With no window to hold (nothing could be shown) the game simply
				**	goes on; otherwise the window waits on its last frame for the player.
				*/
				if (!_TxHasWindow || _TxRowRect.Height <= 0) {
					break;
				}
				ended = true;
				_TxEndedAt = timeGetTime();
				hover = Tx_Button_At(Get_Mouse_X(), Get_Mouse_Y());
				Tx_Buttons(true, hover);
				Tx_Draw_End_Logo(_TxEndedAt);
				Tx_Show();
				shown = _TxEndedAt;
				Keyboard->Clear();
			} else if (!fresh) {
				Sleep(1);
			}
			continue;
		}

		if (choice == 1) {
			break;
		}
		if (choice == 0) {

			/*
			**	Replay: the same movies are opened again, in order, without the
			**	announcement.
			*/
			_TxIsReplay = true;
			for (std::string const & name : _TxNames) {
				Play_Ingame_Movie(name.c_str());
			}
			_TxIsReplay = false;
			if (IngameVQ.Count() > 0) {
				Pause_Ingame_Movie(false);
				_TxIsSpoken = true;
				_TxSpokenAt = 0;
				ended = false;
				Keyboard->Clear();
				continue;
			}
		}

		unsigned const now = timeGetTime();
		int over = Tx_Button_At(Get_Mouse_X(), Get_Mouse_Y());
		bool const hover_changed = (over != hover);
		bool const anim_due = (now - shown >= 20u);
		if (hover_changed || anim_due) {
			if (hover_changed) {
				hover = over;
				Tx_Buttons(true, hover);
			}
			Tx_Draw_End_Logo(now);
			Tx_Show();
			shown = now;
		}
		Sleep(8);
	}

	_TxIsModal = false;
	_TxGadget.IsDimming = false;
	Tx_Skip();
	Keyboard->Clear();
	Resume_Scenario();
	Map.Flag_To_Redraw(GS_REDRAW_ALL);
}


/// <summary>
/// Is a force-move latched on screen? The engine treats it exactly as it treats the force-move
/// key being held. Nothing latches it at present: the command bar's old move toggle could never
/// be clicked and is gone; a sticky modifier key is meant to plug in here.
/// </summary>
bool Hud_Force_Move(void)
{
	return(false);
}


/// <summary>
/// Is a queued move latched on screen? The engine treats it exactly as its queue-move key being
/// held. Nothing latches it at present (see Hud_Force_Move).
/// </summary>
bool Hud_Queue_Move(void)
{
	return(false);
}


/// <summary>
/// Draws the game's message list in the v2 style: objectives, game messages, chat and the
/// chat entry line, each on a dark strip with a rule in the side's colour.
/// The list itself, its timing and its sounds are the engine's; this only replaces how the
/// lines look. A line of the form "Name: text" has its name set apart: an objective's as a
/// small caption, a player's in the colour the engine gave the line. A long line wraps
/// rather than being cut. The picture is drawn again only when the lines change, and is
/// copied onto the composite inside the caller's interface scope.
/// </summary>
/// <param name="x">Left edge of the list on the composite.</param>
/// <param name="y">Top edge of the list on the composite.</param>
/// <param name="edit">The text being typed, or NULL when the player is not typing.</param>
void Hud_Messages(int x, int y, HudMessageStruct const * lines, int count, char const * edit)
{
	if (count <= 0 && edit == NULL) {
		// Other readouts keep clear of the strip by its size, so an empty list has none.
		_MsgWidth = 0;
		_MsgHeight = 0;
		_MsgKey = 0;
		return;
	}
	if (!Hud_Active() || !_IsLaidOut || CompositeSurface == NULL) {
		return;
	}
	if (!Over_Ready()) {
		return;
	}

	unsigned now = Spawner_Render_Clock_Ms();
	bool caret = ((now / 400) & 1) == 0;
	unsigned long long key = 1469598103934665603ULL;
	for (int index = 0; index < count; index++) {
		key = Hash_Text(key, lines[index].Text);
		key = Hash_Add(key, (unsigned)lines[index].Color);
		int fade = (lines[index].Remaining >= 0 && lines[index].Remaining < 48) ? lines[index].Remaining / 12 : 4;
		key = Hash_Add(key, (unsigned)fade);
	}
	if (edit != NULL) {
		key = Hash_Add(Hash_Text(key, edit), caret ? 7u : 3u);
	}
	key = Hash_Add(Hash_Add(key, Accent()), (unsigned)Tactical_Screen_Rect().Width);

	if (key != _MsgKey || _MsgImage == nullptr) {
		_MsgKey = key;
		float const size = 28.0f;
		float const rowh = 44.0f;
		float const pad = 22.0f;
		float maxw = std::min(1700.0f, (Tactical_Screen_Rect().Width / _Scale) * 0.6f);

		/*
		**	Break every message into its styled name and its wrapped lines.
		*/
		struct RowStruct { std::string Head; std::string Text; unsigned HeadInk; bool IsCaption; int Alpha; bool IsFirst; bool IsEdit; };
		std::vector<RowStruct> rows;
		unsigned accenttext = Accent_Text();
		for (int index = 0; index < count + (edit != NULL ? 1 : 0); index++) {
			bool editing = (index == count);
			std::string text = editing ? edit : (lines[index].Text != NULL ? lines[index].Text : "");
			std::string head;
			unsigned headink = SHELL_WHITE;
			bool caption = false;
			int alpha = 255;
			if (editing) {
				/*
				**	The entry line's own prompt ("To All:", "Beacon 2 label:") becomes its
				**	caption, so whoever is asking, and for what, is always shown.
				*/
				head = "MESSAGE";
				size_t colon = text.find(':');
				if (colon != std::string::npos && colon > 0 && colon < 28) {
					head = text.substr(0, colon);
					text = text.substr(colon + 1);
					while (!text.empty() && text[0] == ' ') text.erase(0, 1);
					for (char & letter : head) {
						if (letter >= 'a' && letter <= 'z') letter = (char)(letter - 'a' + 'A');
					}
				}
				caption = true;
				headink = accenttext;
			} else {
				if (lines[index].Remaining >= 0 && lines[index].Remaining < 48) {
					alpha = 60 + (lines[index].Remaining / 12) * 48;
				}
				size_t colon = text.find(':');
				if (colon != std::string::npos && colon > 0 && colon < 28) {
					head = text.substr(0, colon);
					text = text.substr(colon + 1);
					while (!text.empty() && text[0] == ' ') text.erase(0, 1);
					if (_strnicmp(head.c_str(), "Objective", 9) == 0 || _strnicmp(head.c_str(), "Mission", 7) == 0) {
						caption = true;
						headink = accenttext;
						for (char & letter : head) {
							if (letter >= 'a' && letter <= 'z') letter = (char)(letter - 'a' + 'A');
						}
					} else {
						/*
						**	A player's name, in the brightest colour of the scheme the
						**	engine gave the line.
						*/
						int scheme = lines[index].Color;
						if (scheme >= 0 && scheme < ColorSchemes.Count() && ColorSchemes[scheme] != NULL) {
							int best = 0;
							int red = 255;
							int green = 255;
							int blue = 255;
							for (int entry = 0; entry < 16; entry++) {
								RGBClass const & rgb = ColorSchemes[scheme]->Palette[entry];
								int peak = std::max(rgb.Get_Red(), std::max(rgb.Get_Green(), rgb.Get_Blue()));
								if (peak > best) {
									best = peak;
									red = rgb.Get_Red();
									green = rgb.Get_Green();
									blue = rgb.Get_Blue();
								}
							}
							if (best > 0) {
								headink = ((unsigned)(red * 235 / best) << 16) | ((unsigned)(green * 235 / best) << 8) | (unsigned)(blue * 235 / best);
							}
						}
						head += ":";
					}
				}
			}
			if (editing && caret) {
				text += "_";
			}

			float headw = head.empty() ? 0.0f : (caption ? _Over->Measure(head.c_str(), SHELL_FONT_MONO, 20.0f, 0.14f) : _Over->Measure(head.c_str(), SHELL_FONT_BODY_BOLD, size)) + 18.0f;
			float room = std::max(200.0f, maxw - pad * 2.0f - headw);
			std::string line;
			size_t at = 0;
			bool first = true;
			while (at <= text.size()) {
				size_t space = text.find(' ', at);
				std::string word = text.substr(at, space == std::string::npos ? std::string::npos : space - at);
				std::string trial = line.empty() ? word : line + " " + word;
				if (!line.empty() && _Over->Measure(trial.c_str(), SHELL_FONT_BODY, size) > room) {
					rows.push_back({first ? head : std::string(), line, headink, caption, alpha, first, editing});
					first = false;
					line = word;
				} else {
					line = trial;
				}
				if (space == std::string::npos) break;
				at = space + 1;
			}
			rows.push_back({first ? head : std::string(), line, headink, caption, alpha, first, editing});
		}

		/*
		**	The strip is as wide as its longest line needs.
		*/
		float widest = 0.0f;
		std::vector<float> indents(rows.size(), 0.0f);
		float indent = 0.0f;
		for (size_t index = 0; index < rows.size(); index++) {
			RowStruct const & row = rows[index];
			if (row.IsFirst) {
				indent = row.Head.empty() ? 0.0f : (row.IsCaption ? _Over->Measure(row.Head.c_str(), SHELL_FONT_MONO, 20.0f, 0.14f) : _Over->Measure(row.Head.c_str(), SHELL_FONT_BODY_BOLD, size)) + 18.0f;
			}
			indents[index] = indent;
			widest = std::max(widest, indent + _Over->Measure(row.Text.c_str(), SHELL_FONT_BODY, size));
		}
		float boxw = std::min(maxw, widest + pad * 2.0f + 8.0f);
		/*
		**	Every row has its own place below the last, so nothing lies over anything else.
		**	If there are more rows than the upper part of the battlefield can hold, the
		**	oldest go, but never the line being typed.
		*/
		size_t maxrows = (size_t)std::max(3.0f, (Tactical_Screen_Rect().Height / _Scale) * 0.4f / rowh);
		while (rows.size() > maxrows) {
			rows.erase(rows.begin());
			indents.erase(indents.begin());
		}
		float boxh = rowh * rows.size();
		_MsgWidth = (int)ceilf(boxw * _Scale);
		_MsgHeight = (int)ceilf(boxh * _Scale);
		if (_MsgWidth <= 0 || _MsgHeight <= 0 || !_Over->Resize(std::max(_Over->Get_Width(), _MsgWidth), std::max(_Over->Get_Height(), _MsgHeight))) {
			_MsgKey = 0;
			return;
		}
		if (_MsgImage == nullptr || _MsgImage->Get_Width() < _MsgWidth || _MsgImage->Get_Height() < _MsgHeight) {
			delete _MsgImage;
			_MsgImage = new DSurface(_MsgWidth, _MsgHeight);
			_TimerKey = 0;
			_TipKey = 0;
		}
		_Over->Set_Transform(_Scale, 0.0f, 0.0f);
		_Over->Set_Clip(0.0f, 0.0f, boxw, boxh);
		_Over->Fill(0.0f, 0.0f, boxw, boxh, SHELL_PANEL);
		for (size_t index = 0; index < rows.size(); index++) {
			RowStruct const & row = rows[index];
			float top = rowh * index;
			if (row.IsEdit) {
				_Over->Fill(0.0f, top, boxw, rowh, SHELL_PANEL2);
			}
			_Over->Fill(0.0f, top, 5.0f, rowh, Accent());
			if (row.IsFirst && index > 0) {
				_Over->Fill(5.0f, top, boxw - 5.0f, 1.0f, SHELL_RULE);
			}
			if (!row.Head.empty()) {
				if (row.IsCaption) {
					_Over->Text(pad, top + 10.0f, row.Head.c_str(), SHELL_FONT_MONO, 20.0f, row.HeadInk, SHELL_ALIGN_LEFT, 0.14f, row.Alpha);
				} else {
					_Over->Text(pad, top + 4.0f, row.Head.c_str(), SHELL_FONT_BODY_BOLD, size, row.HeadInk, SHELL_ALIGN_LEFT, 0.0f, row.Alpha);
				}
			}
			_Over->Text(pad + indents[index], top + 4.0f, row.Text.c_str(), SHELL_FONT_BODY, size, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.0f, row.Alpha);
		}
		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, _MsgWidth, _MsgHeight, *_MsgImage, 0, 0);
	}

	int left = x + (int)(16.0f * _Scale);
	int top = y + (int)(16.0f * _Scale);

	/*
	**	Clear of the objective time limit panel: if the strip would reach it, the strip
	**	starts below it.
	*/
	if (_TimerGadget.Width > 0 && left + _MsgWidth > _TimerGadget.X - 8) {
		top = std::max(top, _TimerGadget.Y + _TimerGadget.Height + (int)(12.0f * _Scale));
	}
	if (_HillGadget.Width > 0 && left + _MsgWidth > _HillGadget.X - 8) {
		top = std::max(top, _HillGadget.Y + _HillGadget.Height + (int)(12.0f * _Scale));
	}
	if (_TimedGadget.Width > 0 && left + _MsgWidth > _TimedGadget.X - 8) {
		top = std::max(top, _TimedGadget.Y + _TimedGadget.Height + (int)(12.0f * _Scale));
	}
	if (_AchGadget.Width > 0 && left + _MsgWidth > _AchGadget.X - 8) {
		top = std::max(top, _AchGadget.Y + _AchGadget.Height + (int)(12.0f * _Scale));
	}
	int width = std::min(_MsgWidth, CompositeSurface->Get_Width() - left);
	int height = std::min(_MsgHeight, CompositeSurface->Get_Height() - top);
	if (_MsgImage == nullptr || width <= 0 || height <= 0 || left < 0 || top < 0) {
		return;
	}
	Video_Ui_Scope_Rect(left, top, width, height);
	CompositeSurface->Blit_From(Rect(left, top, width, height), *_MsgImage, Rect(0, 0, width, height));
}


/// <summary>
/// Draws the label under the pointer (the name of what is hovered on the battlefield) in the
/// v2 face on a near-black plate, sized for the display. The picture is kept until the text
/// changes. It is copied onto the composite inside the caller's interface scope.
/// </summary>
/// <returns>bool; Was the label drawn? If not, the caller draws its own.</returns>
bool Hud_Label(char const * text, int x, int y)
{
	if (!Hud_Active() || !_IsLaidOut || CompositeSurface == NULL || text == NULL || *text == '\0') {
		return(false);
	}
	if (!Over_Ready()) {
		return(false);
	}
	if (_LabelImage == nullptr || _LabelText != text) {
		/*
		**	Small, and sized from the measured text, so the whole name always shows.
		*/
		float const size = Fit_Size(*_Over, text, SHELL_FONT_BODY_BOLD, 17.0f, 10.0f, std::max(60.0f, Tactical_Screen_Rect().Width / _Scale - 48.0f));
		float boxw = _Over->Measure(text, SHELL_FONT_BODY_BOLD, size) + 24.0f;
		float boxh = 30.0f;
		if (boxw <= 24.0f) {
			return(false);
		}
		int width = (int)ceilf(boxw * _Scale);
		int height = (int)ceilf(boxh * _Scale);
		if (width <= 0 || height <= 0 || !_Over->Resize(std::max(_Over->Get_Width(), width), std::max(_Over->Get_Height(), height))) {
			return(false);
		}
		if (_LabelImage == nullptr || _LabelImage->Get_Width() < width || _LabelImage->Get_Height() < height) {
			delete _LabelImage;
			_LabelImage = new DSurface(width, height);
			_TimerKey = 0;
			_TipKey = 0;
			_MsgKey = 0;
		}
		_Over->Set_Transform(_Scale, 0.0f, 0.0f);
		_Over->Set_Clip(0.0f, 0.0f, boxw, boxh);
		_Over->Fill(0.0f, 0.0f, boxw, boxh, SHELL_BLACK);
		_Over->Frame(0.0f, 0.0f, boxw, boxh, 2.0f, SHELL_RULE2);
		_Over->Fill(0.0f, 0.0f, 4.0f, boxh, Accent());
		_Over->Text(14.0f, 3.0f, text, SHELL_FONT_BODY_BOLD, size, SHELL_WHITE);
		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, width, height, *_LabelImage, 0, 0);
		_LabelText = text;
		_LabelWidth = width;
		_LabelHeight = height;
	}
	// Moved inside the battlefield rather than cut by its edge.
	int left = std::clamp(x, Tactical_Screen_Rect().X, std::max(Tactical_Screen_Rect().X, Tactical_Screen_Rect().X + Tactical_Screen_Rect().Width - _LabelWidth));
	int top = std::clamp(y, Tactical_Screen_Rect().Y, std::max(Tactical_Screen_Rect().Y, Tactical_Screen_Rect().Y + Tactical_Screen_Rect().Height - _LabelHeight));
	if (_LabelWidth > CompositeSurface->Get_Width() || _LabelHeight > CompositeSurface->Get_Height()) {
		return(false);
	}
	Video_Ui_Scope_Rect(left, top, _LabelWidth, _LabelHeight);
	CompositeSurface->Blit_From(Rect(left, top, _LabelWidth, _LabelHeight), *_LabelImage, Rect(0, 0, _LabelWidth, _LabelHeight));
	return(true);
}


/// <summary>
/// Notes a message in the game's log as the message list takes it, with the game time, so
/// that the player can read it back later. Presentation only.
/// </summary>
void Hud_Log_Message(char const * text, int color)
{
	if (text == NULL || *text == '\0' || !Hud_Active()) {
		return;
	}
	if (_Log.size() >= 500) {
		_Log.erase(_Log.begin(), _Log.begin() + 100);
	}
	_Log.push_back({text, color, (Scen != NULL) ? (int)(Scen->ElapsedTimer.Value() / TIMER_SECOND) : 0});
}


void Hud_Run_Selection_Action(int action)
{
	if (_LogIsOn || _TauntIsOn || Session.Messages.Is_Edit() || PlayerPtr == NULL || PlayerPtr->IsObserver) {
		return;
	}
	if (action < CMD_HARVEST || action >= CMD_COUNT) {
		return;
	}
	for (int index = 0; index < _CmdCount; index++) {
		if (_Cmds[index].ID == action) {
			if (_Cmds[index].Enabled) {
				Run_Cmd(action);
			}
			return;
		}
	}
	Run_Cmd(action);
}


void Hud_Scoreboard_Toggle(void)
{
	if (_LogIsOn || _TauntIsOn || Session.Messages.Is_Edit()) {
		return;
	}
	if (Hud_Active() && Session.Type != GAME_NORMAL) {
		_ScoreIsOn = !_ScoreIsOn;
		_ScoreAt = 0;
	} else {
		Map.Zoom_Mode_Control();
	}
}
