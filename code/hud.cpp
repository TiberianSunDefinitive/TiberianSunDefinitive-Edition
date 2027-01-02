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
#include "profile.h"
#include "roadtraffic.h"
#include "viewdiag.h"

#include "_bench.h"
#include "_convert.h"
#include "accessoptions.h"
#include "barfit.h"
#include "clockface.h"
#include "lunar.h"
#include "weatherword.h"
#include "weatherwind.h"
#include "atmosphere.h"
#include "aipersonality.h"
#include "computerlevel.h"
#include "_map.h"
#include "_rect.h"
#include "_rtti.h"
#include "_rules.h"
#include "_surface.h"
#include "_uicontrol.h"
#include "_xmouse.h"
#include "aircraft.h"
#include "airctype.h"
#include "artfile.h"
#include "beacon.h"
#include "sidebarhover.h"
#include "uicontrol.h"
#include "buildplan.h"
#include "builtype.h"
#include "ccfile.h"
#include "chat.h"
#include "chatspeech.h"
#include "bench.h"
#include "captions.h"
#include "building.h"
#include "compositedirty.h"
#include "gpupost.h"
#include "gpusprite.h"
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
#include "foot.h"
#include "formtext.h"
#include "_command.h"
#include "command.h"
#include "gadget.h"
#include "gamewindow.h"
#include "globals.h"
#include "liveplay.h"
#include "liveplayground.h"
#include "liveplayobjects.h"
#include "liveplayview.h"
#include "mapsession.h"
#include "goptions.h"
#include "house.h"
#include "foundrylogic.h"
#include "vidscale.h"
#include "logocolor.h"
#include "hudcardname.h"
#include "hudanimcameo.h"
#include "hudunitstatus.h"
#include "healertriage.h"
#include "infantry.h"
#include "hudhead.h"
#include "hudicons.h"
#include "hudskin.h"
#include "hudmotion.h"
#include "hudsuperpack.h"
#include "shellskin.h"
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
#include "cmdstats.h"
#include "observerbattle.h"
#include "observercamera.h"
#include "observercompare.h"
#include "observerview.h"
#include "observerzoom.h"
#include "ownrdraw.h"
#include "passengerroster.h"
#include "buildlevelplan.h"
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
#include "shellholo.h"
#include "spatialaudio.h"
#include "achievements.h"
#include "announceduckgame.h"
#include "shellachieve.h"
#include "shellmissions.h"
#include "sidebar.h"
#include "spawner.h"
#include "startdelivery.h"
#include "speechcaptions.h"
#include "stimer.h"
#include "super.h"
#include "supercost.h"
#include "supertimer.h"
#include "unit.h"
#include "unitindlogic.h"
#include "unittype.h"
#include "veteranlogic.h"
#include "taunt.h"
#include "tauntline.h"
#include "teamfunds.h"
#include "radialmenu.h"
#include "hudicon.h"
#include "quickreply.h"
#include "overlayhost.h"
#include "win.h"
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
#include "vqoption.h"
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
#include <unordered_set>
#include <utility>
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
float const HUD_CARD_CAPTION_SMALL = 34.0f;	// The name line on a small display, where the names are drawn larger.
int const HUD_SMALL_LINES = 900;	// Displays with fewer lines than this are small.
int const HUD_QUEUE = 6;
int const HUD_MODES = 4;		// Repair, Sell, Power, Move. The fifth defined, Options, is in the command bar.
int const HUD_MODES_DEFINED = 5;
int const HUD_BUILD_TABS = 4;
int const HUD_TABS = 6;			// Four build tabs plus the map editor's Ground and Features tabs (shown only while held).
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
int const HUD_DISABLED_ALPHA = HudSkin::DISABLED_ALPHA;	// The muted grey at this alpha keeps about 3:1 on the panel (hudskin.h).
unsigned const HUD_OBSERVER_GREY = 0xA7ACB3;		// A spectator's own accent: no house colour.
unsigned const HUD_OBSERVER_GREY_TEXT = 0xCACDD2;
int const HUD_WATCH_HOUSES = MAX_PLAYERS;	// Houses a spectator's list and switcher show: every player.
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
	PIECE_HOUSELIST,		// A spectator watching no house: the houses to pick from or the comparison, in place of the build controls.
	PIECE_HOUSEBAR,			// A spectator: everybody and each house, in place of the mode buttons.
	PIECE_ACTIVITY,
	PIECE_TEAMS,			// A spectator's comparison: by player or by team.
	PIECE_SIDES,			// The map editor's row of sides above its units (liveplayview.h).
	PIECE_SEARCH,			// The map editor's sidebar search field.
	PIECE_VIEW_TOGGLE,		// The map editor's pictures/list view switch beside search.
	PIECE_EDITOR_GRID,		// The map editor's grid area container (used in list view and search results).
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
	CARD_CHARGING,
	CARD_HELD				// The unit the map editor has in hand.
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
	char SubId[24];			// Look-alike internal ID shown only when a tab has entries sharing name and picture.
	int SearchIndex;		// Index into LivePlay search results when searching, else -1.
	bool GroupBreak;		// True on the first row of a new group in List view (subtle top divider, no heading).
	int Queue;			// 1 + the build queue a queue strip card comes from when that queue is not selected, else 0.
	int Rank;			// Veterancy rank overlay: 0 none, 1 veteran, 2 elite.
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
	mutable std::vector<uint32_t> Gray;
};


/*
**	The icons of the accepted set (hudicons.h, generated from the owner's set), in the table's order.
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
	GLYPH_TAB_STRUCTURES,	// The build tabs' pictograms.
	GLYPH_TAB_DEFENCES,
	GLYPH_TAB_INFANTRY,
	GLYPH_TAB_VEHICLES,
	GLYPH_WX_CLEAR,			// The head's weather icons (weather_set.json), in the order of WeatherWord::Word.
	GLYPH_WX_OVERCAST,
	GLYPH_WX_LIGHT_RAIN,
	GLYPH_WX_HEAVY_RAIN,
	GLYPH_WX_SNOW,
	GLYPH_WX_HEAVY_SNOW,
	GLYPH_WX_THUNDERSTORM,
	GLYPH_WX_ION_STORM,
	GLYPH_WX_DUST_STORM,
	GLYPH_WX_BLIZZARD,
	GLYPH_WX_FOG,
	GLYPH_WX_SPORES,
	GLYPH_WX_EVENT,			// Any atmosphere event.

	GLYPH_COUNT
};
static_assert(GLYPH_COUNT == HUD_ICON_COUNT, "hudicons.h is generated in the order of HudGlyphType");
static_assert(GLYPH_WX_CLEAR == HUD_ICON_WEATHER_FIRST, "the weather icons follow the build tabs in hudicons.h");

char const * const _ModeNames[HUD_MODES_DEFINED] = {"Repair", "Sell", "Power toggle", "Waypoint mode", "Options"};
char const * const _ModeHelp[HUD_MODES_DEFINED] = {
	"Click a damaged structure to repair it.",
	"Click a structure to sell it for a refund.",
	"Click a structure to switch its power off or on.",
	"Click here, then click the map to lay a waypoint path. Left-click places a point, right-click or Escape cancels. A plain stepped move is an ordinary move order with the queue-move key held.",
	"Open the game menu.",
};
int const _ModeGlyph[HUD_MODES_DEFINED] = {GLYPH_REPAIR, GLYPH_SELL, GLYPH_POWER, GLYPH_WAY, GLYPH_GEAR};

// The map editor's tools, which take the places of the mode buttons while time is held.
LivePlay::Action const _ToolActions[HUD_MODES] = {LivePlay::Action::MOVE, LivePlay::Action::COPY, LivePlay::Action::REMOVE, LivePlay::Action::UNDO};
char const * const _ToolNames[HUD_MODES] = {"MOVE", "COPY", "REMOVE", "UNDO"};

char const * const _TabNames[HUD_TABS] = {"Structures", "Defences", "Infantry", "Vehicles and aircraft", "Ground", "Features"};
char const * const _TabCommands[HUD_TABS] = {"SidebarTab1", "SidebarTab2", "SidebarTab3", "SidebarTab4", NULL, NULL};
int const _TabGlyph[HUD_TABS] = {GLYPH_TAB_STRUCTURES, GLYPH_TAB_DEFENCES, GLYPH_TAB_INFANTRY, GLYPH_TAB_VEHICLES, GLYPH_TAB_STRUCTURES, GLYPH_TAB_STRUCTURES};


/// <summary>
/// The gadget that copies one of the HUD's battlefield readouts onto the composite.
/// It sits in the game screen's button list so that the screen names its rectangle as
/// interface (kept out of the weather grade) and draws it with the other buttons. It takes
/// no input at all.
/// </summary>
void Tx_Dim(void);
void Emit_Hud_Popup_Plate(int x, int y, int width, int height);
void Emit_Hud_Popup_Disc(float cx, float cy, float radius, float hole, bool half);


bool Hud_Instant(void)
{
	return(AccessOptions.ReduceFlashes != ACCESS_FLASHES_FULL || Spawner_Frame_Checksum());
}


class HudOverlayClass : public GadgetClass
{
	public:
		HudOverlayClass(unsigned flags = 0) :
			GadgetClass(0, 0, 0, 0, flags),
			Image(nullptr),
			IsArmed(false),
			IsListed(false),
			IsDimming(false),
			IsFirst(false),
			UsePopupPlate(false),
			IsKeyed(false),
			SkipBlit(false),
			PlateX(0.0f),
			PlateY(0.0f),
			PlateRadius(0.0f),
			PlateHole(0.0f),
			PlateHalf(false),
			EdgeCount(0),
			EdgeColor(0)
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
				bool const plate = UsePopupPlate && AccessOptions.HudPopupBackground < 100;
				bool const keyed = plate || PlateRadius > 0.0f || IsKeyed;
				if (plate && PlateRadius > 0.0f) {
					Emit_Hud_Popup_Disc(X + PlateX, Y + PlateY, PlateRadius, PlateHole, PlateHalf);
				} else if (plate) {
					Emit_Hud_Popup_Plate(X, Y, Width, Height);
				}
				if (!SkipBlit) {
					Rect const source = Source.Is_Valid() ? Source : Rect(0, 0, Width, Height);
					CompositeSurface->Blit_From(Rect(X, Y, Width, Height), *Image, source, keyed);
					for (int edge = 0; edge < EdgeCount; edge++) {
						CompositeSurface->Fill_Rect(Edges[edge], EdgeColor);
					}
				}
			}
			return(GadgetClass::Draw_Me(forced));
		}

		// Does it take mouse presses (a panel), rather than only show a picture (a readout)?
		bool Takes_Clicks(void) const {return(!IsDisabled && Flags != 0);}

		void Present(Rect const & area, int width, int height)
		{
			X = area.X;
			Y = area.Y;
			Width = area.Width;
			Height = area.Height;
			Source = HudMotion::Sample_Area(area, width, height);
			IsArmed = true;
		}

		Rect Source{0, 0, 0, 0};

		DSurface * Image;
		bool IsArmed;
		bool IsListed;
		bool IsDimming;				// Is the battlefield dimmed behind the picture?
		bool IsFirst;				// Does it go ahead of the tactical map in the button list, so that it gets the clicks?
		bool UsePopupPlate;			// Draw semi-transparent backdrop behind foreground elements when HudPopupBackground < 100.
		bool IsKeyed;				// Always blitted keyed, so that the picture's gaps show the battlefield.
		bool SkipBlit;				// Drawn via GPU BGRA8 overlay (keeps gadget active for hit-testing).
		float PlateX;				// With PlateRadius above 0 the plate is a disc of that radius centred here (relative to X, Y),
		float PlateY;				// and the picture is always blitted keyed.
		float PlateRadius;
		float PlateHole;			// The disc's open middle, 0 for none.
		bool PlateHalf;				// Only the half above the centre.
		static int const EDGE_MAX = 5;
		Rect Edges[EDGE_MAX];		// Solid bars drawn after the picture, on the screen: the arch's outline along the command bar.
		int EdgeCount;
		int EdgeColor;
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
bool _LaidHouseColour = false;	// The HUD colours option the HUD was laid out (and so painted) with: a change repaints it all.
bool _HeadSpectator = false;	// Was the head laid out for a spectator (OBS and the watched house) or for a player (the clock alone)?
bool _LaidPalette = false;		// Was the sidebar laid out for the map editor (liveplayview.h) or for building?
bool _LaidGround = false;		// Was the map editor sidebar laid out for the Ground tab?
bool _LaidFeatures = false;		// Was the map editor sidebar laid out for the Features tab?
int _LaidSides = 0;				// How many sides (or ground/feature kinds) the editor's row was laid out for.
bool _LaidEditorGrid = false;	// True while the editor sidebar is painted via PIECE_EDITOR_GRID (list view or search results).
int _EditorSlots = 0;			// Number of active item slots in _Cards for the current editor page.
float _EditorGridTop = 732.0f;
float _EditorCardH = 124.0f;
float _EditorCardPitch = 130.0f;
bool _EditorArtPending = false;
float _SearchScrollX = 0.0f;
std::uint64_t _SearchBlinkRev = 0;
unsigned _SearchBlinkAt = 0;
unsigned _SearchClickAt = 0;
int _SearchClickX = 0;
int _SearchClickY = 0;

struct EditorLookAlikeCacheStruct
{
	int HouseId = -1;
	int Theater = -1;
	size_t Count = 0;
	std::unordered_set<std::uint64_t> Ids;
};
EditorLookAlikeCacheStruct _EditorLookAlikes[4];

ShellCanvasClass * _Canvas = nullptr;
ShellCanvasClass * _Over = nullptr;
ShellCanvasClass * _PopupCanvas = nullptr;
ShellCanvasClass * _SuperCanvas = nullptr;
ShellCanvasClass * _CameoOvCanvas = nullptr;
std::unordered_set<std::string> _AnimCameoMissing;
unsigned _AnimCameoGpuGen = 0;
int const HUD_CAMEO_SLOT_QUEUE = HUD_CARDS;
int const HUD_CAMEO_SLOT_SEL = HUD_CARDS + HUD_QUEUE;
static_assert(HUD_CAMEO_SLOT_SEL + 1 <= GPUSHELL_HUD_CAMEO_SLOTS, "HUD cameo GPU slot table too small");
HudPieceStruct _Pieces[PIECE_COUNT];
RadarFx::Timeline _RadarTimeline;
HudCardStruct _Cards[HUD_CARDS];
HudCardStruct _Queue[HUD_QUEUE];
std::unordered_map<ShapeSet const *, HudCameoStruct> _Cameos;
std::unordered_map<std::string, HudCameoStruct> _CameosByName;

int _Hover = -1;
bool _QueueRow = false;			// The layout has a row of build queue tabs (RuleGate::Build_Queues).
int _QueueRows = 0;				// How many rows of build queue tabs the layout reserves; the tabs wrap, three to a row.
int const HUD_QTAB_COLS = 3;		// The queue tabs stand on the card columns, each in the place of its queue's number.
bool _StripPaged = false;		// The layout has the grid's pager, which leaves the production strip one row.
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
	BAR_GIVE,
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
	{"Give credits", "GiveCredits", -1},			// Drawn from the arch's icons (Paint_Bar_Button).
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
bool _BarDirty = true;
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
bool _SelNodCameo = false;					// Resolved Nod cameo flag for the selected object(s) matching _SelType.
int _SelRank = 0;							// Shared veterancy rank of selected objects matching _SelType.
HudUnitStatus::BadgeList _SelStatus;		// Active unit status badges for the selected infantry/vehicles.
bool _SelRepairing = false;					// Any selected building is currently repairing.
char _GridChip[HUD_CARDS][12];		// The key chip of each card in the grid, empty for none.
int _GridCode[HUD_CARDS];
int _TipPlus = 0;
int _TipMinus = 0;
int _SelFrame = -1000;
bool _SelIsScrolling = false;		// The selection's name is too long even at its smallest, and scrolls.
bool _BarHasOrders = false;			// Were the order mode buttons laid out (Definitive rules)?
bool Wheel_Taunt_Is_Open(void);			// The arch is open on the Taunts or the Chat button, which is then lit.
bool Wheel_Chat_Is_Open(void);
bool Wheel_Give_Is_Open(void);
Rect Bar_Button_Rect(int index);
bool Give_Available(void);
bool Quick_Chat_Available(void);
float const HUD_POWER_CAUTION = 0.9f;		// Drain at or above this share of the output turns the power box to caution.

/*
**	The player's control groups, 1 to 9, as tabs in the command bar. They are read from the
**	objects' own group numbers a few times a second; nothing about them is kept in the game.
*/
int const HUD_TEAMS = 9;
int const HUD_CAMEO_SLOT_TEAM = HUD_CAMEO_SLOT_SEL + 1;
static_assert(HUD_CAMEO_SLOT_TEAM + HUD_TEAMS <= GPUSHELL_HUD_CAMEO_SLOTS, "HUD cameo GPU slot table too small");
float const HUD_TEAM_WIDTH = 88.0f;
struct HudTeamStruct
{
	int Count;
	int Health;							// Average health, as a percentage.
	int Worst;							// The health of its worst-off member, as a percentage.
	TechnoTypeClass const * Type;		// The most numerous type in the team.
	bool NodCameo;						// Resolved Nod cameo flag for the team's representative type.
	int Rank;							// Shared veterancy rank of team members matching Type.
	bool IsSelected;
	unsigned FlashUntil;				// The team is under attack until then.
};
HudTeamStruct _Teams[HUD_TEAMS];
HudPieceStruct _TeamPieces[HUD_TEAMS];
int _TeamFrame = -1000;
int _TeamClick = -1;
unsigned _TeamClickAt = 0;

/*
**	The map editor's bottom bar (while LivePlay::Palette_Shown()): shares the bar's place, plates
**	and height, with Options gear, selection/tool/cell well, and data-driven option buttons or
**	working unit order buttons.
*/
int const BAR_EDITOR_OPT_BASE = BAR_COUNT + HUD_TEAMS + 64;
int const HUD_EDITOR_OPT_MAX = 24;
static_assert(BAR_EDITOR_OPT_BASE + HUD_EDITOR_OPT_MAX < 1000, "editor option hits must stay below HUD_SUPER_HIT");
static_assert(LAND_CLEAR == 0 && LAND_ROAD == 1 && LAND_WATER == 2 && LAND_ROCK == 3
	&& LAND_WALL == 4 && LAND_TIBERIUM == 5 && LAND_BEACH == 6 && LAND_ROUGH == 7
	&& LAND_ICE == 8 && LAND_RAILROAD == 9 && LAND_TUNNEL == 10 && LAND_WEEDS == 11,
	"LivePlay::Ground_Kind_Name must match LandType order");
bool _BarIsEditor = false;
LivePlay::BarOption _EditorOpts[HUD_EDITOR_OPT_MAX];
HudPieceStruct _EditorOptPieces[HUD_EDITOR_OPT_MAX];
int _EditorOptCount = 0;
bool _EditorBarShowWords = true;
unsigned long long _EditorBarLayoutKey = 0;
int _EditorCellX = -1;
int _EditorCellY = -1;

bool _ScoreIsOn = false;
unsigned _ScoreAt = 0;
int _ScoreWidth = 0;
int _ScoreHeight = 0;
bool _ScoreIsScrolling = false;		// A side's name on the score card is too long and scrolls.
bool _BannerIsOn = false;
bool _BannerIsWon = false;
bool _BannerIsDrawn = false;
bool _BannerIsResult = false;		// A spectator's result: named winners, no victory or defeat.
int _BannerWinner = -1;			// Heap ID of the house whose colour and emblem the result takes.
char _BannerText[96];
unsigned _BannerSince = 0;			// When the banner came up, in milliseconds.
unsigned const HUD_BANNER_MS = 5000;	// How long a beaten player who watches on has it.

HudOverlayClass _TimerGadget;
HudOverlayClass _TipGadget;
unsigned long long _TimerKey = 0;
unsigned long long _TipKey = 0;
unsigned _TimerFlashUntil = 0;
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
HudMotion::Motion _LogMotion;
HudMotion::Motion _ScoreMotion;
HudMotion::Motion _BayMotion;
HudClickClass _SuperGadget;
HudClickClass _CmdGadget;			// The selection command panel.

/*
**	The selection commands: what the current selection can be told to do. Stop, Guard,
**	Scatter and Deploy are the command bar's buttons, and Repair, Sell and Power the
**	sidebar's, so they get no button of their own; the context keys of the last three act
**	only while such a selection is current and show as chips on those sidebar buttons. Harvest
**	works by its key and by a click on Tiberium. The panel, a row of buttons above the bar at
**	the right, holds only Primary, and only while the selection can do it.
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
**	The superweapon cards: a block of cards at the centre of the battlefield's left edge, one
**	for each superweapon the local player owns, in the order they were gained (hudsuperpack.h).
*/
int const HUD_SUPER_MAX = HudSuperPack::MAX;
int const HUD_SUPER_HIT = 1000;		// Added to PIECE_COUNT to name a card as the thing the mouse is over.
int const HUD_SUPER_TARGET = HUD_SUPER_MAX;		// Super_Hit's answer for the reveal button.
int const HUD_ROSTER_HIT = 2000;	// Added to PIECE_COUNT to name a passenger roster card under the mouse.

struct HudRosterCardStruct
{
	TargetClass Host;
	TargetClass Passenger;
	TechnoTypeClass const * Type;
	bool NodCameo;
	int TypeKey;
	int HealthPercent;
	int Rank;
	bool CanEject;
	PassengerRoster::HostKind HostKind;
	char Name[48];
	char HostName[48];
};

HudClickClass _RosterGadget;
HudRosterCardStruct _RosterCards[PassengerRoster::MAX_CARDS];
Rect _RosterRects[PassengerRoster::MAX_CARDS];
int _RosterShownCount = 0;
int _RosterTotalPassengers = 0;
int _RosterTotalCapacity = 0;
int _RosterHostCount = 0;
PassengerRoster::HostKind _RosterLeadKind = PassengerRoster::HOST_NONE;
unsigned long long _RosterKey = 0;
DSurface * _RosterImage = nullptr;

int const HUD_SQUAD_HIT = 3000;		// Added to PIECE_COUNT to name a #squad selected-unit tile under the mouse.
int const HUD_EDIT_HIT = 4000;		// Added to PIECE_COUNT to name a button of the map editor's bar (LivePlay::Action).
int const HUD_SQUAD_MAX = 14;
HudClickClass _SquadGadget;
ObjectClass * _SquadUnits[HUD_SQUAD_MAX] = {};
Rect _SquadRects[HUD_SQUAD_MAX];
int _SquadShownCount = 0;
unsigned long long _SquadKey = 0;
int const HUD_CAMEO_SLOT_SQUAD = HUD_CAMEO_SLOT_TEAM + HUD_TEAMS;
static_assert(HUD_CAMEO_SLOT_SQUAD + HUD_SQUAD_MAX <= GPUSHELL_HUD_CAMEO_SLOTS, "HUD cameo GPU slot table too small");
DSurface * _SquadImage = nullptr;

std::unordered_map<std::string, bool> _StemArtCache;
std::unordered_map<uint64_t, std::string> _CameoStemCache;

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
int _SuperDemo = 0;									// The capture demo shows this many weapons that the house does not own.
int _SuperCount = 0;
std::vector<int> _SuperOrder;						// Superweapon ids in the order the player gained them.
std::unordered_map<int, unsigned> _SuperReadyAt;	// When each last became ready, for the flash.
std::unordered_map<int, bool> _SuperWasReady;		// Has the ready flash already run for this charge?
std::unordered_map<int, int> _SuperLevel;			// Level last shown per weapon, for the level notice.
HudSuperPack::Place _SuperPlaces[HUD_SUPER_MAX];	// Shown or hidden, grid slot and key number of each card.
std::unordered_map<int, HudSuperPack::Slide> _SuperSlides;	// Each weapon's card motion.
bool _SuperOpen = false;							// Are the hidden cards revealed?
Rect _SuperTarget;									// The reveal button on the screen; empty when not drawn.
unsigned long long _SuperKey = 0;
DSurface * _SuperImage = nullptr;
unsigned _SuperGpuGen = 0;
int _SuperGpuX = -1;
int _SuperGpuY = -1;
int _SuperGpuW = 0;
int _SuperGpuH = 0;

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
int const TX_MIN_DESIGN_WIDTH = 880;	// The transmission window's least width: voice box, title and Escape hint at full size.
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
	std::vector<float> Prefix;		// Row-wise premultiplied RGBA prefix sums: (Width + 1) * 4 floats per row.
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
/// Should the HUD take its accent from the player's house colour, rather than the side's scheme?
/// Set by the Interface page's HUD colours row: SUN.INI [Accessibility] HudColours=Side (the default) or House.
/// </summary>
bool Accent_Is_House(void)
{
	return(AccessOptions.HudHouseColour);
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
/// The HUD's accent colour. By default it follows the side (HudSkin::Side_Accent: GDI amber, the Nod red base); with
/// the option set to House it is the house colour (House_Accent). An observer's is grey. The emblems are never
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
	return(HudSkin::Side_Accent(House_Is_Nod(house)).Block);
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
	if (_PaintHouse != nullptr && !Observer_View_Spectating()) {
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
		return(HudSkin::Side_Accent(House_Is_Nod(_PaintHouse)).Hi);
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
	return(HudSkin::Side_Accent(Player_Is_Nod()).Hi);
}


/// <summary>
/// Is what is being painted drawn in the Nod side scheme (the option at Side, a Nod house that is not an observer)?
/// Then its frames take the hot orange and its grids and outlines the line orange; otherwise both are the accent.
/// </summary>
bool Accent_Nod_Scheme(void)
{
	if (Accent_Is_House()) {
		return(false);
	}
	HouseClass const * house = _PaintHouse;
	if (house == nullptr) {
		if (Observer_View_Spectating()) {
			return(false);
		}
		house = PlayerPtr;
	}
	return(house != nullptr && !house->IsObserver && House_Is_Nod(house));
}


/// <summary>
/// The accent of a frame that marks what is on, selected, ready or hovered: in the Nod side scheme the hot orange
/// (as the holotable's focused borders), otherwise the accent.
/// </summary>
unsigned Accent_Edge(void)
{
	return(Accent_Nod_Scheme() ? HudSkin::Side_Accent(true).Hi : Accent());
}


/// <summary>
/// The accent of grids and outlines: in the Nod side scheme the line orange (as the holotable's lines), otherwise
/// the accent.
/// </summary>
unsigned Accent_Line(void)
{
	return(Accent_Nod_Scheme() ? HudSkin::Side_Accent(true).Line : Accent());
}


unsigned Hud_Hover_Outline_Color(void)
{
	return(SidebarHover::Resolve_Outline_Rgb24(UIControls.ActiveColors, SHELL_WHITE));
}


/// <summary>
/// The skin of the HUD's canvases (hudskin.h): the holotable palette of the player's side, opaque. Built once.
/// </summary>
ShellSkin::SkinType const * Hud_Skin(void)
{
	static ShellSkin::SkinType skins[3];
	static bool built = false;
	if (!built) {
		built = true;
		for (int nod = 0; nod < 2; nod++) {
			HoloPaletteType const & pal = Holo_Palette(nod != 0);
			HudSkin::SchemeType scheme;
			scheme.Page = pal.Page;
			scheme.Panel = pal.Panel;
			scheme.Panel2 = pal.Panel2;
			scheme.RowHover = pal.RowHover;
			scheme.Rule = pal.Rule;
			scheme.Rule2 = pal.Rule2;
			scheme.Muted = pal.Muted;
			scheme.Soft = pal.Soft;
			scheme.White = pal.White;
			scheme.Gdi = pal.Gdi;
			scheme.Red = pal.Red;
			scheme.Green = pal.Green;
			scheme.Signal = pal.Signal;
			scheme.WashInk = pal.WashInk;
			scheme.WashAlpha = pal.WashAlpha;
			skins[nod] = HudSkin::Build(scheme);
		}
		// Neutral achromatic grey palette for observers (no GDI teal or Nod crimson tint).
		HoloPaletteType const & base = Holo_Palette(false);
		HudSkin::SchemeType obs;
		obs.Page = 0x060708;
		obs.Panel = 0x0B0D10;
		obs.Panel2 = 0x15181D;
		obs.RowHover = 0x1E232A;
		obs.Rule = 0x2B3037;
		obs.Rule2 = 0x3D444E;
		obs.Muted = 0x8F98A3;
		obs.Soft = 0xC4CAD1;
		obs.White = 0xECEEF0;
		obs.Gdi = HUD_OBSERVER_GREY;
		obs.Red = base.Red;
		obs.Green = base.Green;
		obs.Signal = HUD_OBSERVER_GREY_TEXT;
		obs.WashInk = HUD_OBSERVER_GREY;
		skins[2] = HudSkin::Build(obs);
	}
	return(&skins[Observer_View_Spectating() ? 2 : (Player_Is_Nod() ? 1 : 0)]);
}


// A house colour belongs to the current player and must stay out of the shared side skins.
ShellFocusPaletteType Hud_Focus_Palette(void)
{
	ShellFocusPaletteType focus;
	if (Accent_Is_House() && PlayerPtr != nullptr && !Observer_View_Spectating()) {
		focus.Holo = true;
		focus.Signal = Accent_Text();
		focus.WashInk = Accent();
		focus.WashAlpha = Hud_Skin()->WashAlpha;
	}
	return(focus);
}


void Upper(char * text)
{
	for (; *text != '\0'; text++) {
		if (*text >= 'a' && *text <= 'z') {
			*text = (char)(*text - 'a' + 'A');
		}
	}
}


float const HUD_TAB_ICON = 46.0f;		// Larger sculpted pillow-embossed category tab silhouette inside 95u tabs.
unsigned const HUD_SHEET_TILE = SHELL_GRID;
unsigned const HUD_SHEET_GREY = SHELL_MUTED;

// Slot indices in HUD_ICONS_CLASSIC*.PNG (1024x768, 8x6 grid, 128x128 cells; baked from MenuStudio/FieldHUD).
enum HudStudioIcon {
	SICON_REPAIR = 0,
	SICON_SELL,
	SICON_POWER,
	SICON_WAY,
	SICON_TAB_STRUCTURES,
	SICON_TAB_DEFENCES,
	SICON_TAB_INFANTRY,
	SICON_TAB_VEHICLES,
	SICON_SILO,
	SICON_GEAR,
	SICON_FLAGS,
	SICON_GIVE,
	SICON_CHAT,
	SICON_TAUNT,
	SICON_BEACON,
	SICON_GROUP,
	SICON_STOP,
	SICON_SCATTER,
	SICON_DEPLOY,
	SICON_ATTACKMOVE,
	SICON_REVERSE,
	SICON_AGGRESSIVE,
	SICON_GUARD,
	SICON_HOLDGROUND,
	SICON_HOLDFIRE,
	SICON_SCOUT,
	SICON_PRONE,
	SICON_TANK,
	SICON_WX_CLEAR,
	SICON_WX_OVERCAST,
	SICON_WX_LIGHT_RAIN,
	SICON_WX_HEAVY_RAIN,
	SICON_WX_SNOW,
	SICON_WX_HEAVY_SNOW,
	SICON_WX_THUNDERSTORM,
	SICON_WX_ION_STORM,
	SICON_WX_DUST_STORM,
	SICON_WX_BLIZZARD,
	SICON_WX_FOG,
	SICON_WX_SPORES,
	SICON_WX_EVENT,
	SICON_MOON,
	SICON_STATUS_ATTACK,
	SICON_STATUS_PRONE,
	SICON_STATUS_MOVE,
	SICON_STATUS_HOLDGROUND,
	SICON_STATUS_HEAL,
	SICON_STATUS_HARVEST,
	SICON_COUNT
};
static_assert(SICON_STATUS_ATTACK == HudUnitStatus::ICON_SLOT_BASE, "status icon slot base mismatch");
static_assert(SICON_COUNT == 48, "HUD_ICONS_CLASSIC.PNG is an 8x6 (48-slot) atlas");

int Studio_Icon_For_Glyph(int glyph)
{
	switch (glyph) {
		case GLYPH_REPAIR: return SICON_REPAIR;
		case GLYPH_SELL: return SICON_SELL;
		case GLYPH_POWER: return SICON_POWER;
		case GLYPH_WAY: return SICON_WAY;
		case GLYPH_GEAR: return SICON_GEAR;
		case GLYPH_BARRACKS: return SICON_TAB_STRUCTURES;
		case GLYPH_TANK: return SICON_TANK;
		case GLYPH_FLAGS: return SICON_FLAGS;
		case GLYPH_CHAT: return SICON_CHAT;
		case GLYPH_GUARD: return SICON_GUARD;
		case GLYPH_STOP: return SICON_STOP;
		case GLYPH_SCATTER: return SICON_SCATTER;
		case GLYPH_DEPLOY: return SICON_DEPLOY;
		case GLYPH_GROUP: return SICON_GROUP;
		case GLYPH_BEACON: return SICON_BEACON;
		case GLYPH_TAUNT: return SICON_TAUNT;
		case GLYPH_ATTACKMOVE: return SICON_ATTACKMOVE;
		case GLYPH_HOLDGROUND: return SICON_HOLDGROUND;
		case GLYPH_REVERSE: return SICON_REVERSE;
		case GLYPH_SCOUT: return SICON_SCOUT;
		case GLYPH_PRONE: return SICON_PRONE;
		case GLYPH_AGGRESSIVE: return SICON_AGGRESSIVE;
		case GLYPH_HOLDFIRE: return SICON_HOLDFIRE;
		case GLYPH_TAB_STRUCTURES: return SICON_TAB_STRUCTURES;
		case GLYPH_TAB_DEFENCES: return SICON_TAB_DEFENCES;
		case GLYPH_TAB_INFANTRY: return SICON_TAB_INFANTRY;
		case GLYPH_TAB_VEHICLES: return SICON_TAB_VEHICLES;
		case GLYPH_WX_CLEAR: return SICON_WX_CLEAR;
		case GLYPH_WX_OVERCAST: return SICON_WX_OVERCAST;
		case GLYPH_WX_LIGHT_RAIN: return SICON_WX_LIGHT_RAIN;
		case GLYPH_WX_HEAVY_RAIN: return SICON_WX_HEAVY_RAIN;
		case GLYPH_WX_SNOW: return SICON_WX_SNOW;
		case GLYPH_WX_HEAVY_SNOW: return SICON_WX_HEAVY_SNOW;
		case GLYPH_WX_THUNDERSTORM: return SICON_WX_THUNDERSTORM;
		case GLYPH_WX_ION_STORM: return SICON_WX_ION_STORM;
		case GLYPH_WX_DUST_STORM: return SICON_WX_DUST_STORM;
		case GLYPH_WX_BLIZZARD: return SICON_WX_BLIZZARD;
		case GLYPH_WX_FOG: return SICON_WX_FOG;
		case GLYPH_WX_SPORES: return SICON_WX_SPORES;
		case GLYPH_WX_EVENT: return SICON_WX_EVENT;
		default: return -1;
	}
}

bool Draw_Studio_Icon(ShellCanvasClass & canvas, int slot, float x, float y, float size, bool active, bool tool_style, int alpha = 255, uint32_t tint = 0xFFFFFFFFu, bool shadow = true)
{
	if (slot < 0 || slot >= SICON_COUNT || size <= 0.0f) return(false);
	float const sx = (float)((slot % 8) * 128);
	float const sy = (float)((slot / 8) * 128);
	char const * const sheet = (active || tint != 0xFFFFFFFFu)
		? "HUD_ICONS_CLASSIC.PNG"
		: (tool_style ? "HUD_ICONS_CLASSIC_TOOL.PNG" : "HUD_ICONS_CLASSIC_GRAY.PNG");
	if (shadow) {
		canvas.Draw_Image_Slice_Mask("HUD_ICONS_CLASSIC.PNG", sx, sy, 128.0f, 128.0f, x, y + std::max(1.0f, size * 0.045f), size, size, 0x000000u, (alpha * 145) / 255);
	}
	if (tint != 0xFFFFFFFFu) {
		return(canvas.Draw_Image_Slice_Mask(sheet, sx, sy, 128.0f, 128.0f, x, y, size, size, tint & 0xFFFFFFu, alpha));
	}
	return(canvas.Draw_Image_Slice(sheet, sx, sy, 128.0f, 128.0f, x, y, size, size, alpha));
}

bool Draw_Field_Glyph_Mask(ShellCanvasClass & canvas, int slot, float x, float y, float size, unsigned rgb, int alpha = 255)
{
	if (slot < 0 || size <= 0.0f) return(false);
	float const sx = (float)((slot % 8) * 128);
	float const sy = (float)((slot / 8) * 128);
	return(canvas.Draw_Image_Slice_Mask("HUD_ICONS_FIELD.PNG", sx, sy, 128.0f, 128.0f, x, y, size, size, rgb & 0xFFFFFFu, alpha));
}


/// <summary>
/// Fills one icon of the set (hudicons.h) into a square of the given size: each element in paint order, a
/// cut-out in the colour behind the icon. A dimmed icon is dimmed as a whole: the ink is mixed into the ground
/// and every element painted opaque, so that where two solids overlap the icon is no brighter.
/// </summary>
void Draw_Glyph(ShellCanvasClass & canvas, int glyph, float x, float y, float size, unsigned rgb, unsigned ground, int alpha = 255)
{
	if (glyph < 0 || glyph >= GLYPH_COUNT) return;
	ShellSkin::SkinType const * const skin = canvas.Get_Skin();
	unsigned ink = rgb;
	unsigned back = ground;
	if (skin != nullptr) {
		int ignore = 255;
		skin->Map(ShellSkin::FILL, ink, ignore);
		ignore = 255;
		skin->Map(ShellSkin::FILL, back, ignore);
	}
	if (alpha < 255) {
		int const a = std::clamp(alpha, 0, 255);
		auto mix = [a](unsigned from, unsigned to, int shift) -> unsigned {
			int const f = (int)((from >> shift) & 0xFF);
			int const t = (int)((to >> shift) & 0xFF);
			return((unsigned)((t * a + f * (255 - a) + 127) / 255) << shift);
		};
		ink = mix(back, ink, 16) | mix(back, ink, 8) | mix(back, ink, 0);
	}
	canvas.Set_Skin(nullptr);
	HudIconEntry const & icon = HudIcons[glyph];
	float const scale = size / 48.0f;
	float work[64];
	for (int index = 0; index < icon.Count; index++) {
		HudIconElement const & element = HudIconElements[icon.First + index];
		float const * at = HudIconPoints + element.Start * 2;
		unsigned const colour = element.Cut ? back : ink;
		if (element.Kind == HUD_ICON_CIRCLE) {
			canvas.Ellipse(x + at[0] * scale, y + at[1] * scale, at[2] * scale, at[2] * scale, colour);
			continue;
		}
		int const count = std::min((int)element.Count, 32);
		for (int point = 0; point < count; point++) {
			work[point * 2] = x + at[point * 2] * scale;
			work[point * 2 + 1] = y + at[point * 2 + 1] * scale;
		}
		canvas.Polygon_Any(work, count, colour);
	}
	canvas.Set_Skin(skin);
}


/// <summary>
/// Draws the icon for a button: centred, at a share of the button's shorter side, the same weight
/// wherever the set is used. Ground is the button's fill behind the icon, for the cut-outs.
/// </summary>
void Draw_Icon(ShellCanvasClass & canvas, int glyph, float x, float y, float w, float h, unsigned rgb, unsigned ground, float share = 0.55f, int alpha = 255)
{
	float size = std::min(w, h) * share;
	Draw_Glyph(canvas, glyph, x + (w - size) / 2.0f, y + (h - size) / 2.0f, size, rgb, ground, alpha);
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


// The title under a cameo (hudcardname.h) at the one size its layout has.
std::string Cameo_Title(ShellCanvasClass & canvas, char const * name, ShellFontType font, float size, float room)
{
	return(HudCardName::Title(name, [&](char const * text) {return(canvas.Measure(text, font, size) <= room);}));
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


// Convert a ColorScheme index to a readable house-colored ink for dark HUD panels.
unsigned Scheme_Text_Ink(int scheme)
{
	if (scheme < 0 || scheme >= ColorSchemes.Count() || ColorSchemes[scheme] == NULL) {
		return(SHELL_WHITE);
	}
	RGBClass rgb(ColorSchemes[scheme]->HSV);
	int red = rgb.Get_Red();
	int green = rgb.Get_Green();
	int blue = rgb.Get_Blue();
	int best = std::max(red, std::max(green, blue));
	if (best <= 0) {
		// Palette[16..31] holds the scheme's remapped ramp; 0..15 is unremapped UNIT.PAL.
		for (int entry = 16; entry < 32; entry++) {
			RGBClass const & p = ColorSchemes[scheme]->Palette[entry];
			int const peak = std::max(p.Get_Red(), std::max(p.Get_Green(), p.Get_Blue()));
			if (peak > best) {
				best = peak;
				red = p.Get_Red();
				green = p.Get_Green();
				blue = p.Get_Blue();
			}
		}
	}
	if (best <= 0) {
		return(SHELL_WHITE);
	}
	red = red * 235 / best;
	green = green * 235 / best;
	blue = blue * 235 / best;
	int const luma = (red * 299 + green * 587 + blue * 114) / 1000;
	if (luma < 112) {
		int const num = 112 - luma;
		int const den = std::max(1, 240 - luma);
		red = std::min(255, red + (245 - red) * num / den);
		green = std::min(255, green + (248 - green) * num / den);
		blue = std::min(255, blue + (250 - blue) * num / den);
	}
	return(((unsigned)red << 16) | ((unsigned)green << 8) | (unsigned)blue);
}


bool Popup_Ready(int width, int height)
{
	if (_PopupCanvas == nullptr) {
		_PopupCanvas = new ShellCanvasClass;
	}
	_PopupCanvas->Set_Skin(Hud_Skin());
	return(_PopupCanvas->Resize(std::max(_PopupCanvas->Get_Width(), width), std::max(_PopupCanvas->Get_Height(), height), true));
}


bool Super_Ready(int width, int height)
{
	if (_SuperCanvas == nullptr) {
		_SuperCanvas = new ShellCanvasClass;
	}
	_SuperCanvas->Set_Skin(Hud_Skin());
	return(_SuperCanvas->Resize(std::max(_SuperCanvas->Get_Width(), width), std::max(_SuperCanvas->Get_Height(), height), true));
}


// Copy an alpha-transparent foreground canvas onto a 16-bit surface, leaving alpha < 80 at 0x0000 for keyed blits.
void Copy_Alpha_Keyed_Canvas(ShellCanvasClass const & canvas, int width, int height, Surface & surface, int opacity_pct)
{
	width = std::min(width, std::min(canvas.Get_Width(), surface.Get_Width()));
	height = std::min(height, std::min(canvas.Get_Height(), surface.Get_Height()));
	if (width <= 0 || height <= 0 || surface.Bytes_Per_Pixel() != 2) {
		return;
	}
	opacity_pct = std::clamp(opacity_pct, 0, 100);
	unsigned const panel = (Hud_Skin() != nullptr) ? Hud_Skin()->PopupFill : SHELL_PANEL;
	unsigned const bg_r = ((panel >> 16) & 0xFFu) * (unsigned)opacity_pct / 100u;
	unsigned const bg_g = ((panel >> 8) & 0xFFu) * (unsigned)opacity_pct / 100u;
	unsigned const bg_b = (panel & 0xFFu) * (unsigned)opacity_pct / 100u;

	CompositeDirty_Push_Known_Lock();
	uint8_t * dest = (uint8_t *)surface.Lock();
	if (dest != nullptr) {
		bool const is565 = Shell_Surface_Is_565();
		int const stride = surface.Stride();
		uint32_t const * pixels = canvas.Get_Pixels();
		int const pitch = canvas.Get_Width();
		for (int row = 0; row < height; row++) {
			uint32_t const * source = pixels + (size_t)row * pitch;
			uint16_t * target = (uint16_t *)(dest + (size_t)row * stride);
			for (int column = 0; column < width; column++) {
				uint32_t const px = source[column];
				unsigned const a = (px >> 24) & 0xFFu;
				if (a < 80u) {
					target[column] = 0;
					continue;
				}
				unsigned const fg_r = std::min(255u, (((px >> 16) & 0xFFu) * 255u + a / 2u) / a);
				unsigned const fg_g = std::min(255u, (((px >> 8) & 0xFFu) * 255u + a / 2u) / a);
				unsigned const fg_b = std::min(255u, ((px & 0xFFu) * 255u + a / 2u) / a);
				unsigned const inv = 255u - a;
				unsigned const r = (fg_r * a + bg_r * inv + 127u) / 255u;
				unsigned const g = (fg_g * a + bg_g * inv + 127u) / 255u;
				unsigned const b = (fg_b * a + bg_b * inv + 127u) / 255u;
				uint16_t packed = To_16((r << 16) | (g << 8) | b, is565);
				if (packed == 0 || (is565 && packed == GPU_WORLD_OVERLAY_KEY)) {
					packed = is565 ? (uint16_t)0x0821 : (uint16_t)0x0020;
				}
				target[column] = packed;
			}
		}
		surface.Unlock();
	}
	CompositeDirty_Pop_Known_Lock();
}


void Emit_Hud_Popup_Plate(int x, int y, int width, int height)
{
	int const opacity = std::clamp(AccessOptions.HudPopupBackground, 0, 100);
	if (opacity <= 0 || CompositeSurface == NULL || width <= 0 || height <= 0) {
		return;
	}
	unsigned const panel = (Hud_Skin() != nullptr) ? Hud_Skin()->PopupFill : SHELL_PANEL;
	RGBClass const rgb((unsigned char)((panel >> 16) & 0xFFu), (unsigned char)((panel >> 8) & 0xFFu), (unsigned char)(panel & 0xFFu));
	Rect const box = Intersect(Rect(x, y, width, height), CompositeSurface->Get_Rect());
	if (!box.Is_Valid()) {
		return;
	}
	if (!GpuSprite_Skip_Cpu) {
		CompositeSurface->Fill_Rect_Trans(box, rgb, (unsigned)opacity);
		return;
	}
	Rect const & full = Tactical_Screen_Rect();
	Rect const inside = Intersect(box, full);
	if (inside.Is_Valid()) {
		// Map screen-space box through active observer camera zoom into world-target coords so the GPU plate aligns at any zoom.
		float zx = 0.0f, zy = 0.0f, zw = 0.0f, zh = 0.0f;
		Camera_Zoom_Shown(zx, zy, zw, zh);
		float const sx = (full.Width > 0 && zw > 0.0f) ? (zw / (float)full.Width) : 1.0f;
		float const sy = (full.Height > 0 && zh > 0.0f) ? (zh / (float)full.Height) : 1.0f;
		float const vx0 = (zx - (float)TacticalRect.X) + (float)(inside.X - full.X) * sx;
		float const vy0 = (zy - (float)TacticalRect.Y) + (float)(inside.Y - full.Y) * sy;
		float const vx1 = (zx - (float)TacticalRect.X) + (float)(inside.X + inside.Width - full.X) * sx;
		float const vy1 = (zy - (float)TacticalRect.Y) + (float)(inside.Y + inside.Height - full.Y) * sy;
		GpuPost_Add_Overlay_Rect(vx0, vy0, vx1, vy1,
			rgb.Get_Red() / 255.0f, rgb.Get_Green() / 255.0f, rgb.Get_Blue() / 255.0f, (float)opacity / 100.0f);
	}
}


/// <summary>
/// The round form of Emit_Hud_Popup_Plate, for the wheels: a disc, a ring (hole above 0) or the upper half of one, of
/// the popup plate colour and opacity; on the CPU one row of the chord at a time, on the GPU a strip of quads mapped
/// like the rectangle.
/// </summary>
void Emit_Hud_Popup_Disc(float cx, float cy, float radius, float hole, bool half)
{
	int const opacity = std::clamp(AccessOptions.HudPopupBackground, 0, 100);
	if (opacity <= 0 || CompositeSurface == NULL || radius <= 0.0f) {
		return;
	}
	unsigned const panel = (Hud_Skin() != nullptr) ? Hud_Skin()->PopupFill : SHELL_PANEL;
	RGBClass const rgb((unsigned char)((panel >> 16) & 0xFFu), (unsigned char)((panel >> 8) & 0xFFu), (unsigned char)(panel & 0xFFu));
	if (!GpuSprite_Skip_Cpu) {
		Rect const clip = CompositeSurface->Get_Rect();
		int const top = (int)floorf(cy - radius);
		int const bottom = (int)ceilf(half ? cy : cy + radius);
		auto span = [&](float from, float to, int y) {
			int const x0 = (int)floorf(from + 0.5f);
			int const x1 = (int)floorf(to + 0.5f);
			Rect const row = Intersect(Rect(x0, y, x1 - x0, 1), clip);
			if (row.Is_Valid()) {
				CompositeSurface->Fill_Rect_Trans(row, rgb, (unsigned)opacity);
			}
		};
		for (int y = top; y < bottom; y++) {
			float const dy = (y + 0.5f) - cy;
			float const room = radius * radius - dy * dy;
			if (room <= 0.0f) {
				continue;
			}
			float const reach = sqrtf(room);
			float const open = hole * hole - dy * dy;
			if (open > 0.0f) {
				float const gap = sqrtf(open);
				span(cx - reach, cx - gap, y);
				span(cx + gap, cx + reach, y);
			} else {
				span(cx - reach, cx + reach, y);
			}
		}
		return;
	}
	Rect const & full = Tactical_Screen_Rect();
	float zx = 0.0f, zy = 0.0f, zw = 0.0f, zh = 0.0f;
	Camera_Zoom_Shown(zx, zy, zw, zh);
	float const sx = (full.Width > 0 && zw > 0.0f) ? (zw / (float)full.Width) : 1.0f;
	float const sy = (full.Height > 0 && zh > 0.0f) ? (zh / (float)full.Height) : 1.0f;
	auto view_x = [&](float x) {return((zx - (float)TacticalRect.X) + (x - full.X) * sx);};
	auto view_y = [&](float y) {return((zy - (float)TacticalRect.Y) + (y - full.Y) * sy);};
	float const r = rgb.Get_Red() / 255.0f;
	float const g = rgb.Get_Green() / 255.0f;
	float const b = rgb.Get_Blue() / 255.0f;
	float const a = (float)opacity / 100.0f;
	int const segments = half ? 24 : 48;
	float const first = half ? -90.0f : 0.0f;
	float const step = 7.5f;
	float px, py, qx, qy;
	RadialMenu::Point_At(cx, cy, radius, first, px, py);
	RadialMenu::Point_At(cx, cy, hole, first, qx, qy);
	for (int segment = 1; segment <= segments; segment++) {
		float nx, ny, mx, my;
		RadialMenu::Point_At(cx, cy, radius, first + segment * step, nx, ny);
		RadialMenu::Point_At(cx, cy, hole, first + segment * step, mx, my);
		GpuPost_Add_Overlay_Quad(view_x(qx), view_y(qy), view_x(px), view_y(py), view_x(nx), view_y(ny), view_x(mx), view_y(my), r, g, b, a);
		px = nx;
		py = ny;
		qx = mx;
		qy = my;
	}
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


bool Load_Disk_Bytes(std::string const & path, std::vector<uint8_t> & out)
{
	out.clear();
	if (path.empty()) return(false);
	HANDLE h = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
	if (h == INVALID_HANDLE_VALUE) return(false);
	LARGE_INTEGER fsize{};
	bool ok = false;
	if (GetFileSizeEx(h, &fsize) && fsize.QuadPart > 0 && fsize.QuadPart <= 16 * 1024 * 1024) {
		out.resize(static_cast<size_t>(fsize.QuadPart));
		DWORD got = 0;
		ok = (ReadFile(h, out.data(), static_cast<DWORD>(out.size()), &got, NULL) != 0 && got == out.size());
	}
	CloseHandle(h);
	if (!ok) out.clear();
	return(ok);
}


bool Ensure_Cameo_Overlay_Canvas(int width, int height)
{
	if (width <= 0 || height <= 0) return(false);
	if (_CameoOvCanvas == nullptr) {
		_CameoOvCanvas = new ShellCanvasClass;
	}
	_CameoOvCanvas->Set_Skin(Hud_Skin());
	return(_CameoOvCanvas->Resize(std::max(_CameoOvCanvas->Get_Width(), width), std::max(_CameoOvCanvas->Get_Height(), height), true));
}


std::string Lookup_Cameo_Stem(char const * explicit_stem, ShapeSet const * shape)
{
	std::string stem = Hud_Normalize_Cameo_Stem(explicit_stem);
	if (!stem.empty()) return(stem);
	if (shape == nullptr) return(std::string());
	std::lock_guard<std::mutex> lock(_CameoNameLock);
	auto it = _CameoNames.find(shape);
	return(it != _CameoNames.end() ? it->second : std::string());
}


bool Ensure_Anim_Cameo_Loaded(std::string const & stem)
{
	if (stem.empty() || !GpuShell_Ready()) return(false);
	if (_AnimCameoMissing.find(stem) != _AnimCameoMissing.end()) return(false);
	if (GpuShell_Has_Cameo_Dds(stem.c_str())) return(true);

	std::vector<uint8_t> bytes;
	std::string const disk = Exe_Cameo_Folder() + stem + "_ANIM.DDS";
	if (GetFileAttributesA(disk.c_str()) != INVALID_FILE_ATTRIBUTES && Load_Disk_Bytes(disk, bytes)) {
		if (GpuShell_Upload_Cameo_Dds(stem.c_str(), bytes.data(), bytes.size())) {
			return(true);
		}
		DebugString("HUD anim cameo %s: Cameos\\%s_ANIM.DDS invalid or unsupported.\n", stem.c_str(), stem.c_str());
	}
	std::string const rel = HudAnimCameo::Sheet_Filename_Rel(stem);
	if (Load_CCFile_Bytes(rel.c_str(), bytes) && GpuShell_Upload_Cameo_Dds(stem.c_str(), bytes.data(), bytes.size())) {
		return(true);
	}
	std::string const bare = stem + "_ANIM.DDS";
	if (Load_CCFile_Bytes(bare.c_str(), bytes) && GpuShell_Upload_Cameo_Dds(stem.c_str(), bytes.data(), bytes.size())) {
		return(true);
	}
	_AnimCameoMissing.insert(stem);
	return(false);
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
	entry.Width = width;
	entry.Height = height;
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
	// A stem comes from a type: it is a bare name, with no drive or folder.
	if (*ArtFileClass::Art_Name(stem.c_str()) == '\0') {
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


int Production_Cameo_Rank(TechnoTypeClass const * type, HouseClass const * house, FactoryClass * factory = nullptr)
{
	if (type == NULL || house == NULL) {
		return(0);
	}
	if (factory != NULL && factory->Has_Completed() && factory->Get_Object() != NULL) {
		return(VeteranLogic::Cameo_Rank_Of(factory->Get_Object()->Veterancy.Experience));
	}
	return(VeteranLogic::Production_Cameo_Rank(type->RTTI == RTTI_BUILDINGTYPE, type->IsTrainable, house->Granted_Veterancy_Rank()));
}


/// <summary>
/// Draws a faceted two-tone metallic veterancy rank mark (FieldHUD/selection.js:24-31:
/// folded brass chevron for veteran, 5-point star with hub glints for elite) over a cameo.
/// </summary>
void Draw_Cameo_Rank(ShellCanvasClass & canvas, int rank, float x, float y, float width, float height, bool align_right = false, bool dim = false)
{
	if (rank <= 0 || width <= 0.0f || height <= 0.0f) {
		return;
	}
	float const size = std::clamp(height * 0.28f, 18.0f, 34.0f);
	float const inset = std::clamp(size * 0.14f, 2.5f, 5.0f);
	float const bx = align_right ? (x + width - size - inset) : (x + inset);
	float const by = y + inset;
	float const cx = bx + size * 0.5f;
	float const cy = by + size * 0.5f;
	float const u = size / 22.0f;
	float const outline = std::max(1.8f, 3.0f * u);
	int const outline_alpha = dim ? 180 : 255;
	int const mark_alpha = dim ? 185 : 255;
	unsigned const edge_col = 0x090904u;

	if (rank >= 2) {
		static float const star_pts[20] = {
			 0.0f, -9.0f,  2.6f, -3.0f,  9.0f, -2.5f,  4.1f,  1.9f,  5.5f,  8.0f,
			 0.0f,  4.7f, -5.5f,  8.0f, -4.1f,  1.9f, -9.0f, -2.5f, -2.6f, -3.0f
		};
		float star[20];
		for (int i = 0; i < 10; ++i) {
			star[i * 2] = cx + star_pts[i * 2] * u;
			star[i * 2 + 1] = cy + star_pts[i * 2 + 1] * u;
		}
		canvas.Polyline(star, 10, outline, edge_col, outline_alpha, true, true);
		canvas.Polygon_Any(star, 10, 0xEA941Au, mark_alpha);
		static float const glint_tris[5][4] = {
			{  0.0f, -9.0f,  2.6f, -3.0f },
			{  9.0f, -2.5f,  4.1f,  1.9f },
			{  5.5f,  8.0f,  0.0f,  4.7f },
			{ -5.5f,  8.0f, -4.1f,  1.9f },
			{ -9.0f, -2.5f, -2.6f, -3.0f },
		};
		for (int i = 0; i < 5; ++i) {
			float const tri[6] = {
				cx, cy,
				cx + glint_tris[i][0] * u, cy + glint_tris[i][1] * u,
				cx + glint_tris[i][2] * u, cy + glint_tris[i][3] * u
			};
			canvas.Polygon_Any(tri, 3, 0xFFF1A6u, mark_alpha);
		}
		return;
	}

	float const chev[12] = {
		cx - 9.0f * u, cy + 1.0f * u,
		cx,            cy - 6.0f * u,
		cx + 9.0f * u, cy + 1.0f * u,
		cx + 9.0f * u, cy + 7.0f * u,
		cx,            cy,
		cx - 9.0f * u, cy + 7.0f * u,
	};
	canvas.Polyline(chev, 6, outline, edge_col, outline_alpha, true, true);
	canvas.Polygon_Any(chev, 6, 0xAD8742u, mark_alpha);
	float const glint_l[8] = {
		cx - 9.0f * u, cy + 1.0f * u,
		cx,            cy - 6.0f * u,
		cx,            cy,
		cx - 9.0f * u, cy + 7.0f * u,
	};
	float const glint_r[8] = {
		cx,            cy - 6.0f * u,
		cx + 9.0f * u, cy + 1.0f * u,
		cx + 9.0f * u, cy + 3.0f * u,
		cx,            cy - 4.0f * u,
	};
	canvas.Polygon_Any(glint_l, 4, 0xFFE091u, mark_alpha);
	canvas.Polygon_Any(glint_r, 4, 0xFFE091u, mark_alpha);
}


/// <summary>
/// Read-only query classifying a selected infantryman, vehicle, or aircraft into its active
/// FieldHUD status icon bitmask (attacking, prone, moving, holding ground, healing, harvesting).
/// </summary>
uint8_t Unit_Status_Mask(ObjectClass const * obj)
{
	if (obj == NULL || !obj->IsActive || obj->IsInLimbo || !obj->Is_Techno()) {
		return(HudUnitStatus::BIT_NONE);
	}
	RTTIType const rtti = (RTTIType)obj->What_Am_I();
	if (rtti != RTTI_INFANTRY && rtti != RTTI_UNIT && rtti != RTTI_AIRCRAFT) {
		return(HudUnitStatus::BIT_NONE);
	}
	TechnoClass const * techno = static_cast<TechnoClass const *>(obj);
	HudUnitStatus::UnitFacts f;
	f.IsInfantry = (rtti == RTTI_INFANTRY);
	f.IsVehicle = (rtti == RTTI_UNIT);
	f.IsAircraft = (rtti == RTTI_AIRCRAFT);
	f.Mission = techno->CurrentMission;
	f.HasTarCom = (techno->TarCom != NULL);
	f.TarComIsAlly = (f.HasTarCom && techno->House != NULL && techno->House->Is_Ally(techno->TarCom));
	f.IsHealer = (techno->Heal_Kind() != HealerTriage::KIND_NONE || techno->Is_Tiberium_Healer());
	f.IsDamaged = (techno->Strength > 0 && techno->TClass != NULL && techno->Strength < (int)techno->TClass->MaxStrength);
	f.IsYellowOrWorse = (Rule != NULL && techno->HealthRatio <= Rule->ConditionYellow);
	f.TechHealIndicator = Tech_Heal_Indicator(techno);
	if (techno->TClass != NULL) {
		f.SelfHealing = (techno->TClass->IsSelfHealing || techno->Has_Ability(ABILITY_SELF_HEAL));
		if (f.IsDamaged && (techno->TClass->IsTiberiumHeal || techno->Has_Ability(ABILITY_TIBERIUM_HEAL))) {
			Cell const cell = techno->Get_Coord().As_Cell();
			if (Map.Is_Valid(cell)) {
				f.TiberiumHealing = (Map[cell].Land_Type() == LAND_TIBERIUM);
			}
		}
	}
	if (techno->In_Radio_Contact()) {
		TechnoClass const * radio = techno->Contact_With_Whom();
		if (radio != NULL && radio->RTTI == RTTI_BUILDING) {
			BuildingClass const * bldg = static_cast<BuildingClass const *>(radio);
			if (bldg->Class != NULL && bldg->Class->IsCanUnitRepair && bldg->IsOn
				&& techno->House != NULL && techno->House->Is_Ally(bldg->House)) {
				f.DockedAtRepairBay = true;
			}
		}
	}
	if (techno->Is_Foot()) {
		FootClass const * foot = static_cast<FootClass const *>(techno);
		f.IsHoldingGround = (foot->Stance == STANCE_HOLD_GROUND || techno->CurrentMission == MISSION_STICKY || foot->On_Sticky_Post());
		f.HasNavCom = (foot->NavCom != NULL);
		f.LocoMoving = (foot->Locomotion != NULL && foot->Locomotion->Is_Moving_Now());
		f.HasThrottle = (foot->Speed > 0.0);
	}
	if (rtti == RTTI_INFANTRY) {
		InfantryClass const * inf = static_cast<InfantryClass const *>(techno);
		f.IsProne = inf->IsProne;
		f.IsHoldingProne = inf->IsHoldingProne;
	} else if (rtti == RTTI_UNIT) {
		UnitClass const * unit = static_cast<UnitClass const *>(techno);
		f.IsHarvester = (unit->Class != NULL && (unit->Class->IsToHarvest || unit->Class->IsToVeinHarvest));
		f.IsHarvestingFlag = unit->IsHarvesting;
		f.IsDumping = unit->IsDumping;
	}
	return(HudUnitStatus::Classify(f));
}


/// <summary>
/// Draws up to two sculpted FieldHUD unit status badges right-to-left anchored at (right_x, bottom_y).
/// </summary>
void Draw_Status_Badges(ShellCanvasClass & canvas, HudUnitStatus::BadgeList const & badges, float right_x, float bottom_y, float badge_size, float gap = 3.0f, float border_w = 1.35f)
{
	if (badges.Count <= 0 || badge_size <= 0.0f) {
		return;
	}
	float const pad = std::max(2.0f, badge_size * 0.11f);
	float const icon_sz = std::max(4.0f, badge_size - pad * 2.0f);
	for (int i = 0; i < badges.Count; ++i) {
		HudUnitStatus::StatusKind const kind = badges.Kinds[i];
		int const slot = HudUnitStatus::Studio_Slot(kind);
		if (slot < 0) continue;
		float const bx = right_x - badge_size - i * (badge_size + gap);
		float const by = bottom_y - badge_size;
		canvas.Fill(bx, by, badge_size, badge_size, 0x07090Cu, 232);
		canvas.Fill(bx + border_w, by + border_w, badge_size - border_w * 2.0f, 1.5f, 0xFFFFFFu, 36);
		if (!Draw_Studio_Icon(canvas, slot, bx + pad, by + pad, icon_sz, true, false, 255, 0xFFFFFFFFu, true)
			&& kind == HudUnitStatus::STATUS_HEALING) {
			Draw_Glyph(canvas, GLYPH_REPAIR, bx + pad, by + pad, icon_sz, HudUnitStatus::Accent_Rgb(kind), 0x07090Cu);
		}
		canvas.Frame(bx, by, badge_size, badge_size, border_w, HudUnitStatus::Accent_Rgb(kind), 225);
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
	if (*ArtFileClass::Art_Name(stem.c_str()) == '\0') {
		return(false);
	}
	auto it = _StemArtCache.find(stem);
	if (it != _StemArtCache.end()) {
		return(it->second);
	}
	bool found = false;
	if (GetFileAttributesA((Exe_Cameo_Folder() + stem + ".PNG").c_str()) != INVALID_FILE_ATTRIBUTES) {
		found = true;
	} else if (CCFileClass(("Cameos\\" + stem + ".PNG").c_str()).Is_Available()) {
		found = true;
	} else if (CCFileClass((stem + ".PNG").c_str()).Is_Available()) {
		found = true;
	} else if (CCFileClass((stem + ".PCX").c_str()).Is_Available()) {
		found = true;
	} else {
		found = (MixFileClass::Retrieve_Or_Loose((stem + ".SHP").c_str()) != NULL);
	}
	_StemArtCache.emplace(stem, found);
	return(found);
}


std::string Cameo_Stem_Resolved(TechnoTypeClass const * obj, bool is_nod)
{
	if (obj == NULL) {
		return(std::string());
	}
	obj = obj->Effective_Cameo_Type();
	uint64_t const cache_key = (static_cast<uint64_t>(reinterpret_cast<uintptr_t>(obj)) << 1) | (is_nod ? 1ull : 0ull);
	auto it = _CameoStemCache.find(cache_key);
	if (it != _CameoStemCache.end()) {
		return(it->second);
	}
	std::string result;
	if (is_nod) {
		char buffer[64];
		if (ArtINI.Get_String(obj->Graphic_Name(), "NodCameo", "", buffer, sizeof(buffer)) > 0) {
			std::string const nod_stem = Hud_Normalize_Cameo_Stem(buffer);
			if (Stem_Has_Art(nod_stem)) {
				result = nod_stem;
			}
		}
	}
	if (result.empty()) {
		result = Hud_Normalize_Cameo_Stem((char const *)obj->CameoFilename);
	}
	_CameoStemCache.emplace(cache_key, result);
	return(result);
}


std::string Cameo_Stem_For_House(TechnoTypeClass const * obj, HouseClass const * house)
{
	if (obj == NULL) {
		return(std::string());
	}
	obj = obj->Effective_Cameo_Type();
	return(Cameo_Stem_Resolved(obj, ProductionFaction::Nod_Cameo(*obj, house)));
}


std::string Cameo_Stem_For_Look(TechnoTypeClass const * obj, HousesType act_like, HouseClass const * house)
{
	if (obj == NULL) {
		return(std::string());
	}
	obj = obj->Effective_Cameo_Type();
	return(Cameo_Stem_Resolved(obj, ProductionFaction::Nod_Cameo_For_Look(*obj, act_like, house)));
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


bool Is_Placeholder_Cameo_Stem(std::string const & stem)
{
	return(stem.empty() || _stricmp(stem.c_str(), "XXICON") == 0);
}


bool Resolve_Editor_Techno_Key(TechnoTypeClass const * type, HouseClass const * house, bool force_sprite,
	std::string & out_stem, ShapeSet const * & out_shape, bool & out_needs_render)
{
	out_stem.clear();
	out_shape = nullptr;
	out_needs_render = false;
	if (type == NULL) return(false);

	if (!force_sprite) {
		std::string stem = Cameo_Stem_For_House(type, house);
		ShapeSet const * const shape = Sidebar_Cameo_For_House(type, house);
		ShapeSet const * const xxicon = static_cast<ShapeSet const *>(MixFileClass::Retrieve_Or_Loose("XXICON.SHP"));
		bool const real_stem = !Is_Placeholder_Cameo_Stem(stem);
		bool const has_real = (real_stem && Stem_Has_Art(stem))
			|| (shape != nullptr && shape != xxicon && (real_stem || stem.empty()));
		if (has_real) {
			out_stem = std::move(stem);
			out_shape = (shape != xxicon) ? shape : nullptr;
			return(true);
		}

		TechnoTypeClass const * const eff = type->Effective_Cameo_Type();
		char const * const probes[2] = {eff->Graphic_Name(), eff->Name()};
		for (char const * base : probes) {
			if (base == nullptr || base[0] == '\0') continue;
			std::string const cand = Hud_Normalize_Cameo_Stem((std::string(base) + "ICON").c_str());
			if (!Is_Placeholder_Cameo_Stem(cand) && Stem_Has_Art(cand)) {
				out_stem = cand;
				out_shape = nullptr;
				return(true);
			}
		}
	}

	int const theater = (Scen != NULL) ? int(Scen->Theater) : 0;
	int const scheme_key = (type->IsRemappable && house != NULL) ? house->Scheme : -1;
	char key[64];
	snprintf(key, sizeof(key), "OBJ_%d_%d_%d_%d", theater, int(type->RTTI), type->Fetch_Heap_ID(), scheme_key);
	out_stem = key;
	out_shape = nullptr;
	out_needs_render = true;
	return(true);
}


void Resolve_Editor_Techno_Cameo(TechnoTypeClass const * type, HouseClass const * house,
	std::string & out_stem, ShapeSet const * & out_shape, bool force_sprite = false)
{
	bool needs_render = false;
	if (!Resolve_Editor_Techno_Key(type, house, force_sprite, out_stem, out_shape, needs_render)) return;
	if (needs_render && _CameosByName.find(out_stem) == _CameosByName.end()) {
		HudCameoStruct entry{};
		entry.Used = Spawner_Render_Clock_Ms();
		std::vector<uint32_t> pixels;
		if (LivePlay::Objects::Render_Techno_Fallback_Art(type, house, 128, 96, pixels)) {
			Build_Bitmap_Cameo_Entry(pixels, 128, 96, 64, 48, entry);
		}
		_CameosByName.emplace(out_stem, std::move(entry));
	}
}


std::uint64_t Editor_Techno_Int_Key(TechnoTypeClass const * type)
{
	return((static_cast<std::uint64_t>(static_cast<unsigned>(type->RTTI)) << 32)
		| static_cast<std::uint32_t>(type->Fetch_Heap_ID()));
}


int Editor_Tab_For_Techno(TechnoTypeClass const * type)
{
	if (type == NULL) return(-1);
	if (type->RTTI == RTTI_BUILDINGTYPE) {
		return(SidebarClass::Is_Defense_Building(type->Fetch_Heap_ID()) ? LivePlay::DEFENCES_TAB : LivePlay::STRUCTURES_TAB);
	}
	if (type->RTTI == RTTI_INFANTRYTYPE) return(LivePlay::INFANTRY_TAB);
	if (type->RTTI == RTTI_UNITTYPE || type->RTTI == RTTI_AIRCRAFTTYPE) return(LivePlay::VEHICLE_TAB);
	return(-1);
}


std::string Normal_Techno_Picture_Key(TechnoTypeClass const * type, HouseClass const * house)
{
	if (type == NULL) return(std::string());
	std::string const stem = Cameo_Stem_For_House(type, house);
	ShapeSet const * const shape = Sidebar_Cameo_For_House(type, house);
	ShapeSet const * const xxicon = static_cast<ShapeSet const *>(MixFileClass::Retrieve_Or_Loose("XXICON.SHP"));
	bool const real_stem = !Is_Placeholder_Cameo_Stem(stem);
	if (real_stem && Stem_Has_Art(stem)) {
		return("STEM:" + stem);
	}
	if (shape != nullptr && shape != xxicon && (real_stem || stem.empty())) {
		char buf[32];
		snprintf(buf, sizeof(buf), "SHP:%llX", (unsigned long long)(uintptr_t)shape);
		return(buf);
	}
	TechnoTypeClass const * const eff = type->Effective_Cameo_Type();
	char const * const probes[2] = {eff->Graphic_Name(), eff->Name()};
	for (char const * base : probes) {
		if (base == nullptr || base[0] == '\0') continue;
		std::string const cand = Hud_Normalize_Cameo_Stem((std::string(base) + "ICON").c_str());
		if (!Is_Placeholder_Cameo_Stem(cand) && Stem_Has_Art(cand)) {
			return("STEM:" + cand);
		}
	}
	if (void const * const img = type->Get_Image_Data()) {
		char buf[32];
		snprintf(buf, sizeof(buf), "IMG:%llX", (unsigned long long)(uintptr_t)img);
		return(buf);
	}
	if (type->Voxel.VoxLib != nullptr) {
		char buf[32];
		snprintf(buf, sizeof(buf), "VXL:%llX", (unsigned long long)(uintptr_t)type->Voxel.VoxLib);
		return(buf);
	}
	if (type->IsVoxel && type->Graphic_Name()[0] != '\0') {
		return(std::string("TSM:") + type->Graphic_Name());
	}
	return(std::string());
}


bool Is_Editor_Look_Alike(int tab, TechnoTypeClass const * type, HouseClass const * house)
{
	if (tab < 0 || tab >= 4 || type == NULL) return(false);
	int const house_id = (house != NULL) ? int(house->HeapID) : -1;
	int const theater = (Scen != NULL) ? int(Scen->Theater) : 0;
	EditorLookAlikeCacheStruct & cache = _EditorLookAlikes[tab];
	if (cache.HouseId != house_id || cache.Theater != theater || cache.Count == 0) {
		std::vector<TechnoTypeClass const *> const entries = LivePlay::Tab_Techno_Entries(tab);
		std::unordered_map<std::string, int> name_counts;
		name_counts.reserve(entries.size());
		for (TechnoTypeClass const * t : entries) {
			if (t && t->Full_Name() && t->Full_Name()[0]) {
				++name_counts[LivePlay::Lower_Ascii_Copy(t->Full_Name())];
			}
		}
		std::vector<LivePlay::LookAlikeKey> keys;
		keys.reserve(entries.size());
		for (TechnoTypeClass const * t : entries) {
			char const * const fn = (t && t->Full_Name()) ? t->Full_Name() : "";
			std::string pic;
			if (fn[0] && name_counts[LivePlay::Lower_Ascii_Copy(fn)] > 1) {
				pic = Normal_Techno_Picture_Key(t, house);
			}
			keys.push_back({fn, std::move(pic)});
		}
		std::vector<bool> const flags = LivePlay::Find_Look_Alikes(keys);
		cache.Ids.clear();
		for (size_t i = 0; i < entries.size(); ++i) {
			if (flags[i] && entries[i] != nullptr) {
				cache.Ids.insert(Editor_Techno_Int_Key(entries[i]));
			}
		}
		cache.HouseId = house_id;
		cache.Theater = theater;
		cache.Count = entries.size();
	}
	return(cache.Ids.find(Editor_Techno_Int_Key(type)) != cache.Ids.end());
}


// Resolves and caches a Ground, Feature, or Techno thumbnail under a per-frame budget so tab opens never stall.
bool Ensure_Editor_Ground_Art(LivePlay::Ground::CardInfo const & info, int theater, char * out_stem, size_t stem_size, int & art_budget)
{
	snprintf(out_stem, stem_size, "GRND_%d_%d_%d_%d_%d", theater, int(info.Kind), info.ChoiceId, info.Tile, info.Overlay);
	if (_CameosByName.find(out_stem) != _CameosByName.end()) return(true);
	if (art_budget <= 0) {
		out_stem[0] = '\0';
		_EditorArtPending = true;
		return(false);
	}
	--art_budget;
	HudCameoStruct entry{};
	entry.Used = Spawner_Render_Clock_Ms();
	std::vector<uint32_t> pixels;
	if (LivePlay::Ground::Render_Card_Art(info, 128, 96, pixels)) {
		Build_Bitmap_Cameo_Entry(pixels, 128, 96, 64, 48, entry);
	}
	_CameosByName.emplace(out_stem, std::move(entry));
	return(true);
}


bool Ensure_Editor_Feature_Art(LivePlay::Objects::CardInfo const & info, int theater, char * out_stem, size_t stem_size, int & art_budget)
{
	snprintf(out_stem, stem_size, "FEAT_%d_%d_%d", theater, int(info.Kind), info.ChoiceId);
	if (_CameosByName.find(out_stem) != _CameosByName.end()) return(true);
	if (art_budget <= 0) {
		out_stem[0] = '\0';
		_EditorArtPending = true;
		return(false);
	}
	--art_budget;
	HudCameoStruct entry{};
	entry.Used = Spawner_Render_Clock_Ms();
	std::vector<uint32_t> pixels;
	if (LivePlay::Objects::Render_Card_Art(info, 128, 96, pixels)) {
		Build_Bitmap_Cameo_Entry(pixels, 128, 96, 64, 48, entry);
	}
	_CameosByName.emplace(out_stem, std::move(entry));
	return(true);
}


bool Ensure_Editor_Techno_Art(TechnoTypeClass const * type, HouseClass const * house, bool force_sprite,
	char * out_stem, size_t stem_size, ShapeSet const * & out_shape, int & art_budget)
{
	out_stem[0] = '\0';
	out_shape = nullptr;
	std::string ed_stem;
	ShapeSet const * ed_shape = nullptr;
	bool needs_render = false;
	if (!Resolve_Editor_Techno_Key(type, house, force_sprite, ed_stem, ed_shape, needs_render)) return(false);

	bool cached = false;
	if (!ed_stem.empty()) {
		cached = (_CameosByName.find(ed_stem) != _CameosByName.end());
	} else if (ed_shape != nullptr) {
		cached = (_Cameos.find(ed_shape) != _Cameos.end());
	} else {
		cached = true;
	}
	if (!cached) {
		if (art_budget <= 0) {
			_EditorArtPending = true;
			return(false);
		}
		--art_budget;
		if (needs_render) {
			HudCameoStruct entry{};
			entry.Used = Spawner_Render_Clock_Ms();
			std::vector<uint32_t> pixels;
			if (LivePlay::Objects::Render_Techno_Fallback_Art(type, house, 128, 96, pixels)) {
				Build_Bitmap_Cameo_Entry(pixels, 128, 96, 64, 48, entry);
			}
			_CameosByName.emplace(ed_stem, std::move(entry));
		} else {
			(void)Fetch_Cameo(ed_stem.c_str(), ed_shape);
		}
	}
	strncpy(out_stem, ed_stem.c_str(), stem_size - 1);
	out_shape = ed_shape;
	return(true);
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
void Gather_Item(HudCardStruct & card, RTTIType type, int id, FactoryClass * linked, HousesType act_like = HOUSE_NONE)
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
		strncpy(card.Stem, SuperWeaponTypes[id]->Sidebar_Image_For_House(PlayerPtr), sizeof(card.Stem) - 1);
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
	if (act_like != HOUSE_NONE) {
		card.Cameo = Sidebar_Cameo_For_Look(obj, act_like, PlayerPtr);
		strncpy(card.Stem, Cameo_Stem_For_Look(obj, act_like, PlayerPtr).c_str(), sizeof(card.Stem) - 1);
	} else {
		card.Cameo = Sidebar_Cameo_For_Player(obj);
		strncpy(card.Stem, Cameo_Stem_For_Player(obj).c_str(), sizeof(card.Stem) - 1);
	}
	card.Rank = Production_Cameo_Rank(obj, PlayerPtr, linked);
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
	key = Hash_Text(key, card.SubId);
	key = Hash_Add(key, (unsigned)(card.SearchIndex + 2));
	key = Hash_Add(key, card.GroupBreak ? 1u : 0u);
	key = Hash_Add(key, (unsigned)card.Queue);
	key = Hash_Add(key, (unsigned)card.Rank);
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


bool Comparing_Houses();


// 0 is player mode, 1 shares the roster and comparison surface, 2 watches one house.
int Spectate_Mode(void)
{
	if (!Observer_View_Spectating()) {
		return(0);
	}
	return(!Comparing_Houses() && Observer_View_House() != nullptr ? 2 : 1);
}


int _WatchPage = 0;
int _WatchPages = 1;
int _WatchCategory = -1;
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
		HousesType const factory_origin = ProductionFaction::Factory_Origin(*factory);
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
				bool const is_nod = factory_origin != HOUSE_NONE
					? ProductionFaction::Nod_Cameo_For_Look(*type->Effective_Cameo_Type(), factory_origin, house)
					: (type == current && object != NULL
						? ProductionFaction::Nod_Cameo_For_Object(*object)
						: ProductionFaction::Nod_Cameo(*type->Effective_Cameo_Type(), house));
				card.Cameo = Sidebar_Cameo_Resolved(type, is_nod);
				strncpy(card.Stem, Cameo_Stem_Resolved(type, is_nod).c_str(), sizeof(card.Stem) - 1);
				card.Rank = Production_Cameo_Rank(type, house, (type == current) ? factory : nullptr);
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
	if (_WatchCategory != Map.ActiveTab) {
		_WatchCategory = Map.ActiveTab;
		_WatchPage = 0;
	}
	int total = 0;
	for (auto list : {&working, &waiting}) {
		for (auto const & card : *list) {
			if (SidebarClass::Tab_For_Type(card.Type, card.ID) == Map.ActiveTab) ++total;
		}
	}
	_WatchPages = std::max(1, (total + slots - 1) / std::max(1, slots));
	_WatchPage = std::min(_WatchPage, _WatchPages - 1);
	int skip = _WatchPage * slots;
	int filled = 0;
	int queued = 0;
	for (int pass = 0; pass < 2; pass++) {
		for (HudCardStruct const & card : (pass == 0) ? working : waiting) {
			int const tab = SidebarClass::Tab_For_Type(card.Type, card.ID);
			if (card.State == CARD_BUILDING || card.State == CARD_HOLD) _WatchTabs |= (1 << tab);
			if (card.State == CARD_READY) _WatchTabs |= (1 << (tab + 8));
			if (tab == Map.ActiveTab && skip-- <= 0 && filled < slots) {
				_Cards[filled++] = card;
			}
			if (queued < HUD_QUEUE) {
				_Queue[queued++] = card;
			}
		}
	}
}


void Set_Piece(int index, float x, float y, float w, float h);

/// <summary>
/// Fills the build grid with the units the map editor offers, in the colour of the side they are for. Nothing is
/// queued, and the cameo buttons are closed: a click is the editor's.
/// </summary>
void Gather_Palette(void)
{
	using M = LivePlay::SidebarCatalogMetrics;
	Assign_Grid_Keys();
	_EditorArtPending = false;
	int art_budget = 6;		// Spread uncached card thumbnail rendering/decoding across frames so tab opens stay responsive.

	float const gridtop = _EditorGridTop;
	float const avail_h = std::max(160.0f, M::GRID_BOTTOM - gridtop);
	LivePlay::Search_Layout_Fit(avail_h);
	bool const search_active = LivePlay::Search_Active();
	bool const list_view = LivePlay::Palette_List_View();
	int const theater = (Scen != NULL) ? int(Scen->Theater) : 0;

	for (int slot = 0; slot < HUD_CARDS; slot++) {
		memset(&_Cards[slot], 0, sizeof(_Cards[slot]));
		_Cards[slot].SearchIndex = -1;
		SidebarClass::StripClass::SelectButton[slot % HUD_COLUMNS][slot / HUD_COLUMNS].Set_Size(0, 0);
	}
	for (int slot = 0; slot < HUD_QUEUE; slot++) {
		memset(&_Queue[slot], 0, sizeof(_Queue[slot]));
	}

	auto fill_techno_card = [&](HudCardStruct & card, int tab, TechnoTypeClass const * type, int side, bool allow_group_break) {
		if (type == NULL || side < 0 || side >= Houses.Count() || Houses[side] == NULL) return;
		card.State = !LivePlay::Can(LivePlay::Action::CARD) ? CARD_LOCK : (LivePlay::Palette_In_Hand(type) ? CARD_HELD : CARD_IDLE);
		card.Type = type->RTTI;
		card.ID = type->Fetch_Heap_ID();
		card.Cost = type->Cost_Of(Houses[side]);
		card.GroupBreak = allow_group_break;
		bool const look_alike = Is_Editor_Look_Alike(tab, type, Houses[side]);
		ShapeSet const * ed_shape = nullptr;
		Ensure_Editor_Techno_Art(type, Houses[side], look_alike, card.Stem, sizeof(card.Stem), ed_shape, art_budget);
		card.Cameo = ed_shape;
		strncpy(card.Name, type->Full_Name(), sizeof(card.Name) - 1);
		if (look_alike && type->Name() != nullptr) {
			strncpy(card.SubId, type->Name(), sizeof(card.SubId) - 1);
		}
		if (card.State == CARD_HELD) strcpy(card.Badge, "PLACING");
	};

	if (search_active) {
		std::vector<LivePlay::SearchItemSlot> const & items = LivePlay::Search_Page_Items();
		_EditorSlots = std::min((int)items.size(), HUD_CARDS);
		bool const can_edit_ground = LivePlay::Can_Edit_Map_Text();
		int const side = LivePlay::Palette_Side();
		for (int slot = 0; slot < HUD_CARDS; slot++) {
			if (slot >= _EditorSlots) {
				Set_Piece(PIECE_CARD + slot, 0.0f, 0.0f, 0.0f, 0.0f);
				continue;
			}
			LivePlay::SearchItemSlot const & it = items[size_t(slot)];
			if (list_view) {
				Set_Piece(PIECE_CARD + slot, M::LEFT, gridtop + it.Y, M::INNER, it.H);
			} else {
				Set_Piece(PIECE_CARD + slot, M::LEFT + it.Col * (M::CARD_W + M::CARD_COL_GAP), gridtop + it.Y, M::CARD_W, it.H);
			}
			HudCardStruct & card = _Cards[slot];
			card.SearchIndex = it.ItemIndex;
			int const tab = LivePlay::Search_Item_Tab(it.ItemIndex);
			if (tab == LivePlay::GROUND_TAB) {
				LivePlay::Ground::CardInfo info;
				if (!LivePlay::Search_Item_Ground(it.ItemIndex, can_edit_ground, info, list_view)) continue;
				card.State = !info.Enabled ? CARD_LOCK : (info.Active ? CARD_HELD : CARD_IDLE);
				card.Type = RTTI_NONE;
				card.ID = slot;
				Ensure_Editor_Ground_Art(info, theater, card.Stem, sizeof(card.Stem), art_budget);
				strncpy(card.Name, info.Name.c_str(), sizeof(card.Name) - 1);
				if (card.State == CARD_HELD) strcpy(card.Badge, "PLACING");
			} else if (tab == LivePlay::FEATURES_TAB) {
				LivePlay::Objects::CardInfo info;
				if (!LivePlay::Search_Item_Feature(it.ItemIndex, can_edit_ground, info)) continue;
				card.State = !info.Enabled ? CARD_LOCK : (info.Active ? CARD_HELD : CARD_IDLE);
				card.Type = RTTI_NONE;
				card.ID = slot;
				Ensure_Editor_Feature_Art(info, theater, card.Stem, sizeof(card.Stem), art_budget);
				strncpy(card.Name, info.Name.c_str(), sizeof(card.Name) - 1);
				if (card.State == CARD_HELD) strcpy(card.Badge, "PLACING");
			} else {
				TechnoTypeClass const * const type = LivePlay::Search_Item_Techno(it.ItemIndex);
				fill_techno_card(card, tab, type, side, false);
			}
		}
		return;
	}

	int places = 0;
	if (list_view) {
		int const list_rows = std::clamp((int)floorf((avail_h + M::LIST_ROW_GAP) / (M::LIST_ROW_H + M::LIST_ROW_GAP)), 1, HUD_CARDS);
		places = list_rows;
		for (int slot = 0; slot < HUD_CARDS; slot++) {
			if (slot < list_rows) {
				Set_Piece(PIECE_CARD + slot, M::LEFT, gridtop + slot * (M::LIST_ROW_H + M::LIST_ROW_GAP), M::INNER, M::LIST_ROW_H);
			} else {
				Set_Piece(PIECE_CARD + slot, 0.0f, 0.0f, 0.0f, 0.0f);
			}
		}
	} else {
		places = std::min(_Rows * HUD_COLUMNS, HUD_CARDS);
		for (int slot = 0; slot < HUD_CARDS; slot++) {
			int const row = slot / HUD_COLUMNS;
			if (row < _Rows) {
				Set_Piece(PIECE_CARD + slot, M::LEFT + (slot % HUD_COLUMNS) * (M::CARD_W + M::CARD_COL_GAP), gridtop + row * _EditorCardPitch, M::CARD_W, _EditorCardH);
			} else {
				Set_Piece(PIECE_CARD + slot, 0.0f, 0.0f, 0.0f, 0.0f);
			}
		}
	}
	_EditorSlots = places;
	LivePlay::Palette_Fit(places);

	if (LivePlay::Palette_Tab() == LivePlay::GROUND_TAB) {
		bool const can_edit = LivePlay::Can(LivePlay::Action::CARD);
		for (int slot = 0; slot < places; slot++) {
			HudCardStruct & card = _Cards[slot];
			LivePlay::Ground::CardInfo info;
			if (!LivePlay::Ground::Card_At(slot, can_edit, info, list_view)) continue;
			card.State = !info.Enabled ? CARD_LOCK : (info.Active ? CARD_HELD : CARD_IDLE);
			card.Type = RTTI_NONE;
			card.ID = slot;
			Ensure_Editor_Ground_Art(info, theater, card.Stem, sizeof(card.Stem), art_budget);
			strncpy(card.Name, info.Name.c_str(), sizeof(card.Name) - 1);
			if (card.State == CARD_HELD) strcpy(card.Badge, "PLACING");
		}
		return;
	}
	if (LivePlay::Palette_Tab() == LivePlay::FEATURES_TAB) {
		bool const can_edit = LivePlay::Can(LivePlay::Action::CARD);
		for (int slot = 0; slot < places; slot++) {
			HudCardStruct & card = _Cards[slot];
			LivePlay::Objects::CardInfo info;
			if (!LivePlay::Objects::Card_At(slot, can_edit, info)) continue;
			card.State = !info.Enabled ? CARD_LOCK : (info.Active ? CARD_HELD : CARD_IDLE);
			card.Type = RTTI_NONE;
			card.ID = slot;
			Ensure_Editor_Feature_Art(info, theater, card.Stem, sizeof(card.Stem), art_budget);
			strncpy(card.Name, info.Name.c_str(), sizeof(card.Name) - 1);
			if (card.State == CARD_HELD) strcpy(card.Badge, "PLACING");
		}
		return;
	}
	int const side = LivePlay::Palette_Side();
	int const tab = LivePlay::Palette_Tab();
	for (int slot = 0; slot < places; slot++) {
		TechnoTypeClass const * type = (side >= 0) ? LivePlay::Palette_Type(slot) : NULL;
		if (type == NULL) continue;
		bool const gbreak = list_view && slot > 0 && LivePlay::Palette_List_Group_Break(slot);
		fill_techno_card(_Cards[slot], tab, type, side, gbreak);
	}
}


/// <summary>
/// Gathers the active tab's visible cards and the production queue from the sidebar's lists.
/// </summary>
void Gather(void)
{
	_LastGather = Frame;
	if (_LaidPalette) {
		Gather_Palette();
		return;
	}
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

			// With several build queues, the item at the head of each queue that is not selected is work
			// in progress too, and comes before the types still waiting.
			if (pass == 0 && PlayerPtr->Has_Build_Queues()) {
				for (int slot = 0; slot < BuildQueue::SLOT_COUNT && count < HUD_QUEUE; slot++) {
					int const kind = BuildQueue::Kind_Of_Slot(slot);
					for (int queue = 0; queue < BuildQueue::Limit_Of(kind) && count < HUD_QUEUE; queue++) {
						if (queue == PlayerPtr->Build_Queue_Selected(kind)) continue;
						FactoryClass * factory = PlayerPtr->Build_Queue_Factory(slot, queue);
						if (factory == NULL || factory->Get_Object() == NULL) continue;
						TechnoClass const * prod = factory->Get_Object();
						TechnoTypeClass const * type = prod->TClass;
						BuildingClass const * b = PlayerPtr->Build_Queue_Building(kind, queue);
						HousesType const queue_origin = b != NULL ? ProductionFaction::Producer_Origin(*b) : prod->ActLike;
						Gather_Item(_Queue[count], type->RTTI, type->Fetch_Heap_ID(), factory, queue_origin);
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
/// The last word of a computer's name, for the places too narrow for a commander's title: titles repeat from one
/// commander to the next. The whole name when it has one word or the last is shorter than three letters.
/// </summary>
char const * Commander_Surname(char const * name)
{
	char const * const last = strrchr(name, ' ');
	return((last != nullptr && strlen(last + 1) >= 3) ? last + 1 : name);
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
		// Crownless local clock face (MenuStudio FieldHUD).
		_Canvas->Ellipse_Outline(cx, cy, 7.2f, 7.2f, 1.8f, rgb);
		_Canvas->Line(cx, cy, cx, cy - 4.2f, 1.6f, rgb);
		_Canvas->Line(cx, cy, cx + 3.2f, cy + 1.5f, 1.6f, rgb);
	} else if (kind == 1) {
		if (!Draw_Studio_Icon(*_Canvas, SICON_WX_CLEAR, cx - 10.5f, cy - 10.5f, 21.0f, true, false, 255, 0xFFFFFFFFu, false)) {
			_Canvas->Ellipse(cx, cy, 4.0f, 4.0f, SHELL_AMBER);
			for (int ray = 0; ray < 8; ray++) {
				float const angle = (float)ray * 0.7853982f;
				float const dx = cosf(angle);
				float const dy = sinf(angle);
				_Canvas->Line(cx + dx * 6.0f, cy + dy * 6.0f, cx + dx * 9.0f, cy + dy * 9.0f, 1.5f, SHELL_AMBER);
			}
		}
	} else {
		if (!Draw_Studio_Icon(*_Canvas, SICON_MOON, cx - 9.0f, cy - 9.0f, 18.0f, true, false, 255, 0xFFFFFFFFu, false)) {
			_Canvas->Ellipse(cx, cy, 7.0f, 7.0f, rgb);
			_Canvas->Ellipse(cx + 4.0f, cy - 2.0f, 6.0f, 6.0f, ground);
		}
	}
}


/// <summary>
/// The wind's direction on the screen in eighths of a turn from straight up; map north points to the upper right.
/// </summary>
int Wind_Screen_Direction()
{
	return (IonStormClass::Sim_Wind_Direction() + 1) & 7;
}


char const * Wind_Label(int direction)
{
	static constexpr char const * names[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
	return names[direction];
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


enum FieldHudProfile {
	FHUD_GDI,
	FHUD_NOD,
	FHUD_NEUTRAL
};

struct FieldHudTokens {
	char const * Atlas;
	unsigned Accent;
	unsigned Lit;
	unsigned Active;
	unsigned Dial;
	unsigned Edge;
	unsigned Drawer;
	unsigned House;
	unsigned CasingTint;
	unsigned InstTop;
	unsigned InstBot;
	int CasingAlpha;
	unsigned CreditsInk;
	unsigned Dim;
};

FieldHudProfile Field_Hud_Profile(HouseClass const * house)
{
	if (Observer_View_Spectating() || (house != NULL && house->IsObserver)) {
		return(FHUD_NEUTRAL);
	}
	if (House_Is_Nod(house)) {
		return(FHUD_NOD);
	}
	return(FHUD_GDI);
}

FieldHudTokens const & Field_Hud_Tokens(FieldHudProfile profile)
{
	static FieldHudTokens const _tokens[3] = {
		// GDI (FieldHUD/hud.css [data-side=gdi])
		{"HUD_PANEL_GDI.PNG", 0xFFD185u, 0xB9EAFFu, 0x1F8FFFu, 0xE9C483u, 0x89704Au, 0x242828u, 0xFFBD39u, 0x776347u, 0x192226u, 0x0B1012u, 65, 0xFFF0CEu, 0xCAD3D2u},
		// Nod (FieldHUD/hud.css [data-side=nod])
		{"HUD_PANEL_NOD.PNG", 0xF1BE7Cu, 0xFFD0B5u, 0xD53524u, 0xE8AF75u, 0x675F54u, 0x1E1E21u, 0xF3AC52u, 0x1B1A1Eu, 0x202124u, 0x0E0E0Fu, 105, 0xFFE2C4u, 0xC5BDAEu},
		// Neutral / Observer (FieldHUD/hud.css [data-side=neutral])
		{"HUD_PANEL_NEUTRAL.PNG", 0xFFDA8Du, 0xFFE3A7u, 0xF6B04Cu, 0xADE5CAu, 0x457B51u, 0x15211Cu, 0x6BDE88u, 0x24402Au, 0x091C15u, 0x070F0Cu, 80, 0xFFF0CEu, 0xA8B6AEu},
	};
	return(_tokens[std::clamp((int)profile, 0, 2)]);
}

HouseClass const * Field_Hud_House(void)
{
	if (_PaintHouse != nullptr) return(_PaintHouse);
	if (Spectate_Mode() == 2 && Observer_View_House() != NULL) return(Observer_View_House());
	return(PlayerPtr);
}

FieldHudProfile _LastBaseProfile = FHUD_GDI;
bool _HudClockElapsed = false;

void Build_Chamfer_Poly(float x, float y, float w, float h, float c, float out[16])
{
	out[0] = x + c;     out[1] = y;
	out[2] = x + w - c; out[3] = y;
	out[4] = x + w;     out[5] = y + c;
	out[6] = x + w;     out[7] = y + h - c;
	out[8] = x + w - c; out[9] = y + h;
	out[10] = x + c;    out[11] = y + h;
	out[12] = x;        out[13] = y + h - c;
	out[14] = x;        out[15] = y + c;
}

// Exact port of FieldHUD/segments.js: curved LED arc chevron cells that never clip on fractional widths.
void Draw_Segment_Track(ShellCanvasClass & canvas, float x, float y, float w, float h, int count, float ratio, float green_ratio, unsigned lit_rgb, unsigned green_rgb, unsigned empty_rgb)
{
	if (count <= 0 || w <= 0.0f || h <= 0.0f) return;
	ratio = std::clamp(ratio, 0.0f, 1.0f);
	green_ratio = std::clamp(green_ratio, 0.0f, ratio);
	int const filled = (ratio <= 0.0f) ? 0 : ((ratio >= 1.0f) ? count : std::clamp((int)floorf(ratio * count + 0.5f), 1, count - 1));
	int const green = (green_ratio <= 0.0f) ? 0 : ((green_ratio >= ratio) ? filled : (int)floorf(filled * green_ratio / ratio + 0.5f));
	float const sx = w / (9.0f * (float)count);
	float const sy = h / 16.0f;
	for (int i = 0; i < count; i++) {
		// Exact MenuStudio FieldHUD/segments.js Bezier chevron:
		// M bx,0 H bx+3.9 q 7.8,8 0,16 H bx q 7.2,-8 0,-16 Z
		float const bx = 9.0f * (float)i;
		float const q0x = bx + 3.9f, q0y = 0.0f;
		float const qcx = bx + 11.7f, qcy = 8.0f;
		float const q1x = bx + 3.9f, q1y = 16.0f;
		float const lcx = bx + 7.2f, lcy = 8.0f;
		float pts[20];
		pts[0] = x + bx * sx;
		pts[1] = y;
		pts[2] = x + q0x * sx;
		pts[3] = y;
		for (int s = 1; s <= 4; s++) {
			float const t = s * 0.25f;
			float const u = 1.0f - t;
			float const px = u * u * q0x + 2.0f * u * t * qcx + t * t * q1x;
			float const py = u * u * q0y + 2.0f * u * t * qcy + t * t * q1y;
			pts[2 + s * 2] = x + px * sx;
			pts[3 + s * 2] = y + py * sy;
		}
		pts[12] = x + bx * sx;
		pts[13] = y + 16.0f * sy;
		for (int s = 1; s <= 3; s++) {
			float const t = s * 0.25f;
			float const u = 1.0f - t;
			float const px = u * u * bx + 2.0f * u * t * lcx + t * t * bx;
			float const py = u * u * 16.0f + 2.0f * u * t * lcy + t * t * 0.0f;
			pts[12 + s * 2] = x + px * sx;
			pts[13 + s * 2] = y + py * sy;
		}
		unsigned const rgb = (i < green) ? green_rgb : ((i < filled) ? lit_rgb : empty_rgb);
		canvas.Polygon_Any(pts, 10, rgb);
	}
}

void Draw_Panel_Sill(ShellCanvasClass & canvas, char const * atlas, float x, float y, float w, float h)
{
	if (w <= 0.0f || h <= 0.0f) return;
	float const tile = 440.0f;
	for (float cx = 0.0f; cx < w; cx += tile) {
		float const dw = std::min(tile, w - cx);
		float const sw = dw / tile * 804.0f;
		canvas.Draw_Image_Slice(atlas, 0.0f, 3000.0f, sw, 36.0f, x + cx, y, dw, h);
	}
}

void Draw_Instrument_Well(ShellCanvasClass & canvas, FieldHudTokens const & tk, float x, float y, float w, float h, float chamfer = 0.0f)
{
	canvas.Fill(x, y, w, h, 0x0A0B0Au, 255);
	canvas.Tile_Image("HUD_METAL_GRAIN.PNG", x, y, w, h, 384.0f, 384.0f, 255);
	canvas.Fill_Linear_Gradient(x, y, w, h, tk.InstTop, 224, tk.InstBot, 238, true, 1.0f);
	// Subtle top glass specular band.
	canvas.Fill_Linear_Gradient(x, y, w, std::max(1.0f, h * 0.42f), 0xEBF3FFu, 18, 0xEBF3FFu, 0, true, 1.0f);
	// Bevel groove shadow (top/left dark, bottom warm brass hairline).
	canvas.Fill(x, y, w, 2.0f, 0x020303u, 220);
	canvas.Fill(x, y, 1.5f, h, 0x030403u, 200);
	canvas.Fill(x + w - 1.5f, y, 1.5f, h, 0x0B0E0Du, 200);
	canvas.Fill(x, y + h - 1.0f, w, 1.0f, 0xC7BFA5u, 74);
	if (chamfer > 0.0f) {
		float tri[6];
		tri[0] = x; tri[1] = y; tri[2] = x + chamfer; tri[3] = y; tri[4] = x; tri[5] = y + chamfer;
		canvas.Polygon_Any(tri, 3, 0x0A0B0Au);
		tri[0] = x + w; tri[1] = y; tri[2] = x + w - chamfer; tri[3] = y; tri[4] = x + w; tri[5] = y + chamfer;
		canvas.Polygon_Any(tri, 3, 0x0A0B0Au);
		tri[0] = x; tri[1] = y + h; tri[2] = x + chamfer; tri[3] = y + h; tri[4] = x; tri[5] = y + h - chamfer;
		canvas.Polygon_Any(tri, 3, 0x0A0B0Au);
		tri[0] = x + w; tri[1] = y + h; tri[2] = x + w - chamfer; tri[3] = y + h; tri[4] = x + w; tri[5] = y + h - chamfer;
		canvas.Polygon_Any(tri, 3, 0x0A0B0Au);
	}
}


void Clip_Funds_Piece(HudPieceStruct const & piece, FieldHudProfile profile)
{
	_Canvas->Set_Transform(_Scale, 0.0f, 0.0f);
	if (profile == FHUD_NOD) {
		// Exact HUD_PANEL_NOD.PNG top #funds 45-deg bezel opening (x=30.8..409.2, y=17.5..139.5, cut=16.0u).
		_Canvas->Set_Octagon_Clip_Intersect(30.8f, 17.5f, 378.4f, 122.0f, 16.0f, piece.X, piece.Y, piece.W, piece.H);
	} else {
		_Canvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	}
}


/// <summary>
/// The sidebar head of a spectator: the eye and OBS in grey, or the watched house's emblem and its name in its
/// colour.
/// </summary>
void Paint_Brand_Spectator(HudPieceStruct & piece, char const * name, char const * play, unsigned colour, HouseClass const * watched)
{
	FieldHudProfile const profile = Field_Hud_Profile(Field_Hud_House());
	FieldHudTokens const & tk = Field_Hud_Tokens(profile);
	bool const nod = (profile == FHUD_NOD);
	Clip_Funds_Piece(piece, profile);
	Draw_Instrument_Well(*_Canvas, tk, piece.X, piece.Y, piece.W, piece.H, 0.0f);
	float const icon_sz = std::min(34.0f, piece.H - 8.0f);
	float const icon_x = piece.X + (nod ? 16.0f : 8.0f);
	float const icon_y = piece.Y + (piece.H - icon_sz) * 0.5f;
	uint32_t const tint = Logo_Tint(watched);
	bool const emblem = (watched != NULL && tint != LogoColor::NO_TINT && _Canvas->Draw_Image(House_Is_Nod(watched) ? "NOD.PNG" : "GDI.PNG", icon_x, icon_y, icon_sz, icon_sz, 255, tint));
	if (!emblem) {
		Draw_Glyph(*_Canvas, GLYPH_EYE, icon_x, icon_y, icon_sz, HUD_OBSERVER_GREY, tk.InstTop);
	}
	float const text_x = icon_x + icon_sz + 10.0f;
	if (name == nullptr || *name == '\0') {
		char const * label = "OBS";
		float const sz = Fit_Size(*_Canvas, label, SHELL_FONT_DISPLAY, 22.0f, 14.0f, piece.W - (text_x - piece.X) - 8.0f, 0.10f);
		_Canvas->Text(text_x, piece.Y + (piece.H - sz) * 0.5f - 1.0f, label, SHELL_FONT_DISPLAY, sz, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.10f);
	} else {
		float const room = piece.W - (text_x - piece.X) - 24.0f;
		_Canvas->Fill(text_x, piece.Y + (piece.H - 10.0f) * 0.5f, 10.0f, 10.0f, colour);
		if (*play != '\0' && _Canvas->Measure(name, SHELL_FONT_DISPLAY, 14.0f) > room) {
			name = Commander_Surname(name);
		}
		float size = Fit_Size(*_Canvas, name, SHELL_FONT_DISPLAY, 18.0f, 11.0f, room);
		std::string shown = Ellipsis(*_Canvas, name, SHELL_FONT_DISPLAY, size, room);
		_Canvas->Text(text_x + 16.0f, piece.Y + (piece.H - size) * 0.5f - 1.0f, shown.c_str(), SHELL_FONT_DISPLAY, size, colour);
	}
	End_Piece(piece);
}


/// <summary>
/// A spectator's credits and power rows while no house is watched: how many players are still in the match.
/// </summary>
void Paint_Alive(HudPieceStruct & piece, int alive, int count)
{
	FieldHudProfile const profile = Field_Hud_Profile(Field_Hud_House());
	FieldHudTokens const & tk = Field_Hud_Tokens(profile);
	Clip_Funds_Piece(piece, profile);
	Draw_Instrument_Well(*_Canvas, tk, piece.X, piece.Y, piece.W, piece.H, 0.0f);
	std::string const text = std::to_string(alive) + " / " + std::to_string(count) + " ALIVE";
	_Canvas->Text(piece.X + piece.W * 0.5f, piece.Y + (piece.H - 30.0f) * 0.5f, text.c_str(), SHELL_FONT_HUD_NUM, 30.0f, SHELL_WHITE, SHELL_ALIGN_CENTER);
	End_Piece(piece);
}

void Draw_Keycap_Slice(ShellCanvasClass & canvas, char const * atlas, int slot, float x, float y, float w, float h, bool tab_cap, int alpha = 255)
{
	int const idx = ((slot % 4) + 4) % 4;
	float const sx = (float)((18 + idx * 58) * 3);
	float const sw = 58.0f * 3.0f;
	float const sy = tab_cap ? 2850.0f : 2724.0f;
	float const sh = tab_cap ? 132.0f : 108.0f;
	canvas.Draw_Image_Slice(atlas, sx, sy, sw, sh, x, y, w, h, alpha);
}

void Draw_Cameo_Grayscale(ShellCanvasClass & canvas, HudCameoStruct const & cameo, float x, float y, float width, float height)
{
	int const sw = (cameo.SourceWidth > 0) ? cameo.SourceWidth : cameo.Width;
	int const sh = (cameo.SourceWidth > 0) ? cameo.SourceHeight : cameo.Height;
	if (cameo.Gray.size() != cameo.Normal.size()) {
		cameo.Gray.resize(cameo.Normal.size());
		for (size_t i = 0; i < cameo.Normal.size(); i++) {
			uint32_t const px = cameo.Normal[i];
			unsigned const r = (px >> 16) & 0xFFu;
			unsigned const g = (px >> 8) & 0xFFu;
			unsigned const b = px & 0xFFu;
			unsigned const l = std::min(255u, (r * 77u + g * 150u + b * 29u) >> 8);
			cameo.Gray[i] = 0xFF000000u | (l << 16) | (l << 8) | l;
		}
	}
	canvas.Draw_Pixels(cameo.Gray.data(), sw, sh, x, y, width, height, 255, cameo.SourceWidth > 0);
}

// Stationary FieldHUD divided rotor disc (projector.mjs geometry: two opposing circular cutouts).
void Draw_Split_Rotor(ShellCanvasClass & canvas, float cx, float cy, float radius, unsigned glass_rgb, unsigned ring_rgb, int alpha)
{
	canvas.Ellipse_Outline(cx, cy, radius, radius, 2.0f, ring_rgb, alpha);
	canvas.Ellipse_Outline(cx, cy, radius * 0.78f, radius * 0.78f, 1.5f, glass_rgb, alpha);
	canvas.Pie(cx, cy, radius * 0.96f, radius * 0.96f, -15.0f, 65.0f, glass_rgb, alpha / 3);
	canvas.Pie(cx, cy, radius * 0.96f, radius * 0.96f, 165.0f, 65.0f, glass_rgb, alpha / 3);
	canvas.Arc(cx, cy, radius * 1.05f, radius * 1.05f, -35.0f, 70.0f, 3.0f, ring_rgb, (alpha * 3) / 4);
	canvas.Arc(cx, cy, radius * 1.05f, radius * 1.05f, 145.0f, 70.0f, 3.0f, ring_rgb, (alpha * 3) / 4);
	canvas.Line(cx - radius * 1.18f, cy, cx + radius * 1.18f, cy, 1.5f, ring_rgb, alpha / 2);
	canvas.Line(cx, cy - radius * 1.18f, cx, cy + radius * 1.18f, 1.5f, ring_rgb, alpha / 2);
}

// Exact port of FieldHUD/badge.js: correlated analog luminance noise + rolling horizontal sync bar.
void Draw_Radar_Receiver_Noise(ShellCanvasClass & canvas, Rect const & area, unsigned phase, unsigned now, bool jammed, float octagon_cut = 0.0f)
{
	(void)octagon_cut;
	canvas.Sync();
	int const left = std::max(area.X, 0);
	int const top = std::max(std::max(area.Y, 0), canvas.Get_Clip_Top());
	int const right = std::min(area.X + area.Width, canvas.Get_Width());
	int const bottom = std::min(std::min(area.Y + area.Height, canvas.Get_Height()), canvas.Get_Clip_Bottom());
	if (right <= left || bottom <= top) return;
	uint32_t * dest = canvas.Get_Pixels();
	int const pitch = canvas.Get_Width();
	int const w = right - left;
	int const h = bottom - top;
	unsigned seed = 95546u ^ (phase * 2654435761u);
	auto rand01 = [&seed]() -> float {
		seed = seed * 1664525u + 1013904223u;
		return((float)seed / 4294967296.0f);
	};
	float const seconds = (float)now * 0.001f;
	float const flutter = jammed ? (0.21f * sinf(2.6f * seconds) - 0.19f * sinf(4.36f * seconds)) : (0.09f * sinf(3.7f * seconds));
	float const roll = fmodf((float)now * (jammed ? 0.109f : 0.058f) + (float)h * 0.64f, (float)(h + 70)) - 35.0f;
	int const step = std::max(1, (int)(1.5f * _Scale + 0.5f));
	for (int ry = 0; ry < h; ry += step) {
		float const d = (float)ry - roll;
		float const band = 1.0f / (1.0f + d * d * 0.006f);
		bool const dropout = rand01() < ((jammed ? 0.044f : 0.019f) + band * 0.11f);
		float const streak = dropout ? (rand01() * 0.56f + 0.18f) : 0.0f;
		float const noise = std::clamp((jammed ? 0.32f : 0.255f) + band * 0.25f + streak - 0.13f * flutter, 0.05f, 0.90f);
		float const gain = (((ry / step) & 1) ? 0.86f : 1.0f) * (rand01() * 0.22f + 0.89f);
		float trail = 0.0f;
		int const rows = std::min(step, h - ry);
		for (int rx = 0; rx < w; rx += step) {
			float const sample = rand01() - 0.5f;
			trail = sample * 0.52f + trail * 0.48f;
			float const lvl = std::clamp((104.0f + sample * 209.0f + trail * 132.0f + streak * 55.0f) * gain, 0.0f, 255.0f);
			unsigned const a = (unsigned)std::clamp((int)(noise * (115.0f + fabsf(sample) * 232.0f)), 0, 220);
			unsigned const keep = 255u - a;
			unsigned const lvli = (unsigned)lvl;
			int const cols = std::min(step, w - rx);
			for (int r = 0; r < rows; r++) {
				int const row = top + ry + r;
				int c0 = left + rx;
				int c1 = c0 + cols;
				canvas.Clip_Row_Span(row, c0, c1);
				if (c0 >= c1) continue;
				uint32_t * line = dest + (size_t)row * pitch + c0;
				for (int c = c0; c < c1; c++, line++) {
					uint32_t const px = *line;
					unsigned const nr = std::min(255u, (lvli * a + ((px >> 16) & 0xFFu) * keep) / 255u);
					unsigned const ng = std::min(255u, (lvli * a + ((px >> 8) & 0xFFu) * keep) / 255u);
					unsigned const nb = std::min(255u, (lvli * a + (px & 0xFFu) * keep) / 255u);
					*line = 0xFF000000u | (nr << 16) | (ng << 8) | nb;
				}
			}
		}
	}
}

void Draw_Silo_Hex_Icon(ShellCanvasClass & canvas, float cx, float cy, float radius, unsigned rgb)
{
	auto hex = [&](float hx, float hy, float r) {
		float pts[12];
		for (int i = 0; i < 6; ++i) {
			float const ang = (float)i * 1.04719755f - 1.57079633f;
			pts[i * 2] = hx + cosf(ang) * r;
			pts[i * 2 + 1] = hy + sinf(ang) * r;
		}
		canvas.Polygon_Any(pts, 6, rgb, 240);
	};
	hex(cx, cy - radius * 0.92f, radius);
	hex(cx - radius * 0.96f, cy + radius * 0.72f, radius);
	hex(cx + radius * 0.96f, cy + radius * 0.72f, radius);
}

unsigned Blend_Rgb(unsigned a, unsigned b, float t)
{
	t = std::clamp(t, 0.0f, 1.0f);
	int const ar = (int)((a >> 16) & 0xFFu), ag = (int)((a >> 8) & 0xFFu), ab = (int)(a & 0xFFu);
	int const br = (int)((b >> 16) & 0xFFu), bg = (int)((b >> 8) & 0xFFu), bb = (int)(b & 0xFFu);
	int const r = std::clamp((int)std::lround(ar + (br - ar) * t), 0, 255);
	int const g = std::clamp((int)std::lround(ag + (bg - ag) * t), 0, 255);
	int const bl = std::clamp((int)std::lround(ab + (bb - ab) * t), 0, 255);
	return(((unsigned)r << 16) | ((unsigned)g << 8) | (unsigned)bl);
}

// Draws a sub-region of the unified #funds glass well (x=30..410, y=16..141) with seamless gradient & grain.
void Draw_Funds_Well_Slice(ShellCanvasClass & canvas, FieldHudTokens const & tk, float x, float y, float w, float h)
{
	float const fy = 16.0f, fh = 125.0f;
	unsigned const c0 = Blend_Rgb(tk.InstTop, tk.InstBot, (y - fy) / fh);
	unsigned const c1 = Blend_Rgb(tk.InstTop, tk.InstBot, (y + h - fy) / fh);
	canvas.Fill(x, y, w, h, 0x0A0B0Au, 255);
	canvas.Tile_Image("HUD_METAL_GRAIN.PNG", x, y, w, h, 384.0f, 384.0f, 255);
	canvas.Fill_Linear_Gradient(x, y, w, h, c0, 226, c1, 238, true, 1.0f);
	// Continuous top glass specular band across full #funds height (42% of 125u = 52.5u).
	float const spec_end = fy + fh * 0.42f;
	if (y < spec_end) {
		float const sy0 = std::max(y, fy);
		float const sy1 = std::min(y + h, spec_end);
		int const a0 = (int)std::lround(18.0f * (1.0f - (sy0 - fy) / (fh * 0.42f)));
		int const a1 = (int)std::lround(18.0f * (1.0f - (sy1 - fy) / (fh * 0.42f)));
		canvas.Fill_Linear_Gradient(x, sy0, w, std::max(1.0f, sy1 - sy0), 0xEBF3FFu, a0, 0xEBF3FFu, a1, true, 1.0f);
	}
	// Outer perimeter bevel shadow/hairline only (never double-bevel internal rows!).
	if (y <= fy + 0.5f) canvas.Fill(x, y, w, 2.0f, 0x020303u, 220);
	if (x <= 30.5f) canvas.Fill(x, y, 1.5f, h, 0x030403u, 200);
	if (x + w >= 409.5f) canvas.Fill(x + w - 1.5f, y, 1.5f, h, 0x0B0E0Du, 200);
	if (y + h >= fy + fh - 0.5f) canvas.Fill(x, y + h - 1.0f, w, 1.0f, 0xC7BFA5u, 74);
}

void Paint_Clock(HudPieceStruct & piece, char const * match, char const * world, int sky, char const * weather, char const * local, int moon, int wxicon, int wind, int next_wxicon, int next_eta_s, bool next_ion, bool cur_ion)
{
	FieldHudProfile const profile = Field_Hud_Profile(Field_Hud_House());
	FieldHudTokens const & tk = Field_Hud_Tokens(profile);
	bool const nod = (profile == FHUD_NOD);
	Clip_Funds_Piece(piece, profile);
	float const midy = piece.Y + piece.H * 0.5f;
	_ClockSplitX = piece.X;		// Whole clock piece toggles Local <-> Elapsed.
	// Seamless continuation of unified #funds glass well (eliminates x=270 seam!).
	Draw_Funds_Well_Slice(*_Canvas, tk, piece.X, piece.Y, piece.W, piece.H);
	float const right = piece.X + piece.W - (nod ? 18.0f : 12.0f);
	char const * shown_clock = _HudClockElapsed ? match : local;
	float const csize = _HudClockElapsed ? 18.0f : 22.0f;
	float const numw = Number(*_Canvas, right, midy - csize * 0.56f, shown_clock, SHELL_FONT_HUD_NUM, csize, tk.CreditsInk, SHELL_ALIGN_RIGHT);
	Draw_Clock_Glyph(right - numw - 15.0f, midy, 0, tk.InstTop, tk.Dial);
	End_Piece(piece);

	// Weather strip directly BELOW the radar bezel (FieldHUD/weather.js & hud.css).
	auto & strip = _Pieces[PIECE_RADARHEAD];
	Begin_Piece(strip, 0x0A0B0Au);
	Draw_Instrument_Well(*_Canvas, tk, strip.X, strip.Y, strip.W, strip.H, 0.0f);
	float const sy = strip.Y + strip.H * 0.5f;
	float cursor = strip.X + 8.0f;
	if (wxicon >= 0 && wxicon < GLYPH_COUNT) {
		int const sicon = Studio_Icon_For_Glyph(wxicon);
		if (sicon < 0 || !Draw_Studio_Icon(*_Canvas, sicon, cursor, sy - 17.0f, 34.0f, true, false, 255, cur_ion ? (0xFF000000u | tk.Accent) : 0xFFFFFFFFu)) {
			Draw_Glyph(*_Canvas, wxicon, cursor, sy - 14.0f, 28.0f, cur_ion ? tk.Accent : SHELL_WHITE, tk.InstBot);
		}
		cursor += 38.0f;
	}
	if (next_wxicon >= 0 && next_wxicon < GLYPH_COUNT && next_eta_s > 0) {
		unsigned const fcol = next_ion ? tk.Accent : tk.Dim;
		float const chev[6] = {cursor, sy - 5.0f, cursor + 5.5f, sy, cursor, sy + 5.0f};
		_Canvas->Polyline(chev, 3, 2.0f, fcol);
		cursor += 10.0f;
		int const nsicon = Studio_Icon_For_Glyph(next_wxicon);
		if (nsicon < 0 || !Draw_Studio_Icon(*_Canvas, nsicon, cursor, sy - 13.0f, 26.0f, true, false, 255, next_ion ? (0xFF000000u | tk.Accent) : 0xFFFFFFFFu)) {
			Draw_Glyph(*_Canvas, next_wxicon, cursor, sy - 12.0f, 24.0f, fcol, tk.InstBot);
		}
		cursor += 30.0f;
		char eta[16];
		snprintf(eta, sizeof(eta), "%02d:%02d", std::min(next_eta_s / 60, 99), std::max(0, next_eta_s % 60));
		cursor += Number(*_Canvas, cursor, sy - 10.0f, eta, SHELL_FONT_HUD_NUM, 19.0f, fcol, SHELL_ALIGN_LEFT) + 6.0f;
	} else if (*weather) {
		auto word = Ellipsis(*_Canvas, weather, SHELL_FONT_HUD_LABEL, 18.0f, std::max(0.0f, strip.W * 0.36f));
		cursor += _Canvas->Text(cursor, sy - 10.0f, word.c_str(), SHELL_FONT_HUD_LABEL, 18.0f, cur_ion ? tk.Accent : tk.Dim, SHELL_ALIGN_LEFT) + 6.0f;
	}

	// Right-aligned world clock + sun/moon icon (Oxanium SemiBold clock, Barlow Semi Condensed SemiBold heading).
	float wright = strip.X + strip.W - 10.0f;
	if (*world) {
		float const worldw = Number(*_Canvas, wright, sy - 10.0f, world, SHELL_FONT_HUD_NUM, 19.0f, tk.Dial, SHELL_ALIGN_RIGHT);
		Draw_Clock_Glyph(wright - worldw - 15.0f, sy, sky, tk.InstBot, tk.Dial, moon);
		wright -= worldw + 32.0f;
	}
	// Wind compass pointing TOWARD wind with filled chevron dart (hud.template.html:120-123).
	if (wind >= 0 && wright - cursor > 54.0f) {
		static char const * const _headings[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
		char const * const hlabel = _headings[wind & 7];
		float const lw = _Canvas->Measure(hlabel, SHELL_FONT_HUD_LABEL, 18.0f);
		_Canvas->Text(wright, sy - 10.0f, hlabel, SHELL_FONT_HUD_LABEL, 18.0f, tk.Dim, SHELL_ALIGN_RIGHT);
		float const cx = wright - lw - 14.0f;
		float const angle = (wind & 7) * 0.78539816f;
		float const cs = cosf(angle), sn = sinf(angle);
		_Canvas->Ellipse_Outline(cx, sy, 9.5f, 9.5f, 1.4f, tk.Dim, 195);
		// Dart polygon: (0,-16), (9,12), (0,7), (-9,12) scaled to r=7.5u.
		float const s = 0.44f;
		float const raw[8] = {0.0f, -15.0f, 9.0f, 11.0f, 0.0f, 6.0f, -9.0f, 11.0f};
		float dart[8];
		for (int i = 0; i < 4; i++) {
			float const px = raw[i * 2] * s, py = raw[i * 2 + 1] * s;
			dart[i * 2] = cx + px * cs - py * sn;
			dart[i * 2 + 1] = sy + px * sn + py * cs;
		}
		_Canvas->Polygon_Any(dart, 4, tk.Dim, 240);
	}
	End_Piece(strip);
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
		width += size + 4.0f + Number_Width(canvas, text, SHELL_FONT_HUD_NUM, size);
	}
	if (minus > 0) {
		sprintf(text, "-%d", minus);
		width += (width > 0.0f ? 16.0f : 0.0f) + size + 4.0f + Number_Width(canvas, text, SHELL_FONT_HUD_NUM, size);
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
		Number(canvas, x, y, text, SHELL_FONT_HUD_NUM, size, make, SHELL_ALIGN_LEFT);
		x += Number_Width(canvas, text, SHELL_FONT_HUD_NUM, size) + 16.0f;
	}
	if (minus > 0) {
		sprintf(text, "-%d", minus);
		Draw_Bolt(canvas, x, y + size * 0.1f, size, use);
		x += size + 4.0f;
		Number(canvas, x, y, text, SHELL_FONT_HUD_NUM, size, use, SHELL_ALIGN_LEFT);
	}
}


struct StorageBlock
{
	int Stored;
	int Capacity;
};

std::vector<StorageBlock> _StorageBlocks;

unsigned long long Storage_Key(HouseClass const * house, unsigned long long key)
{
	_StorageBlocks.clear();
	if (!house || house->Capacity <= 0) return key;
	for (int i = 0; i < Buildings.Count(); ++i) {
		auto b = Buildings[i];
		if (!b || b->House != house || !b->IsDown || b->IsInLimbo || b->Class->Capacity <= 0) continue;
		int value = b->Storage.Get_Total_Amount();
		_StorageBlocks.push_back({value, b->Class->Capacity});
		key = Hash_Add(Hash_Add(key, value), b->Class->Capacity);
	}
	return key;
}

void Draw_Storage(HudPieceStruct & piece, int stored, int capacity)
{
	if (capacity <= 0) return;
	float x = piece.X + piece.W - 92, y = piece.Y + 4;
	_Canvas->Fill(x, y, 84, 72, SHELL_BLACK);
	_Canvas->Fill(x - 112, y + 52, 100, 20, SHELL_BLACK);
	std::string label = stored >= capacity ? "FULL" : std::to_string(stored) + "/" + std::to_string(capacity);
	auto colour = [](int load, int cap) {
		return load >= cap ? SHELL_RED : 5LL * load >= 4LL * cap ? SHELL_AMBER : SHELL_SOFT;
	};
	_Canvas->Text(x - 62, y + 1 + 52, label.c_str(), SHELL_FONT_HUD_LABEL, Fit_Size(*_Canvas, label.c_str(), SHELL_FONT_HUD_LABEL, 16, 10, 96), colour(stored, capacity), SHELL_ALIGN_CENTER);
	int group = 1;
	int count = (int)_StorageBlocks.size();
	while (count > group * 9) group *= 2;
	for (int i = 0; i < count; i += group) {
		int load = 0, cap = 0;
		for (int j = i; j < std::min(count, i + group); ++j) {
			load += _StorageBlocks[j].Stored;
			cap += _StorageBlocks[j].Capacity;
		}
		float bx = x + 8 + (i / group % 3) * 24;
		float by = y + 52 - (i / group / 3) * 17;
		float height = 14 * std::clamp(float(load) / cap, 0.0f, 1.0f);
		_Canvas->Fill(bx, by, 20, 14, SHELL_PANEL2);
		if (height > 0) _Canvas->Fill(bx, by + 14 - height, 20, height, colour(load, cap));
	}
	if (group > 1) _Canvas->Text(x + 42, y, ("x" + std::to_string(group)).c_str(), SHELL_FONT_HUD_LABEL, 14, SHELL_SOFT, SHELL_ALIGN_CENTER);
}


void Paint_Credits(HudPieceStruct & piece, int credits, int income, bool observer, int stored, int capacity, int green_stored, int blue_stored, int net_flow, unsigned now)
{
	FieldHudProfile const profile = Field_Hud_Profile(Field_Hud_House());
	FieldHudTokens const & tk = Field_Hud_Tokens(profile);
	bool const nod = (profile == FHUD_NOD);
	bool const low_cash = !observer && credits < 100;
	Clip_Funds_Piece(piece, profile);
	Draw_Funds_Well_Slice(*_Canvas, tk, piece.X, piece.Y, piece.W, piece.H);

	// Fix spectator watched-house negative silo height (piece.H=46u vs player 88u).
	bool const compact = (piece.H <= 54.0f);
	float const acct_h = compact ? std::max(24.0f, floorf(piece.H * 0.54f)) : 51.0f;
	float const gauge_y = piece.Y + acct_h;
	float const gauge_h = std::max(0.0f, piece.H - acct_h);

	if (low_cash) {
		_Canvas->Fill(piece.X, piece.Y, piece.W, acct_h, 0xFF5140u, 52);
	}

	// Formatted credits readout in Oxanium (tabular figures, leaving clean room for PIECE_CLOCK on right).
	char digits[24];
	char text[48];
	sprintf(digits, "%d", std::max(credits, 0));
	int const length = (int)strlen(digits);
	int out = 0;
	for (int index = 0; index < length; index++) {
		if (index > 0 && ((length - index) % 3) == 0) {
			text[out++] = ',';
		}
		text[out++] = digits[index];
	}
	text[out] = '\0';
	float const csize = Fit_Number(*_Canvas, text, SHELL_FONT_HUD_NUM, compact ? 22.0f : 34.0f, 15.0f, compact ? 180.0f : 152.0f);
	float const cw = Number(*_Canvas, piece.X + (nod ? 18.0f : 12.0f), piece.Y + (acct_h - csize) * 0.5f - 1.0f, text, SHELL_FONT_HUD_NUM, csize, low_cash ? 0xFF6553u : tk.CreditsInk, SHELL_ALIGN_LEFT);

	// Compact net cashflow (harvest - spend / min) beside credits (green +N / orange -N).
	if (!observer) {
		char flow[24];
		unsigned fcol = tk.Dim;
		if (net_flow != 0 || income >= 0) {
			int const shown = (income >= 0) ? net_flow : 0;
			sprintf(flow, "%s%d", shown > 0 ? "+" : "", shown);
			fcol = shown > 0 ? 0x9CDE8Bu : (shown < 0 ? 0xFFA16Du : tk.Dim);
		} else {
			strcpy(flow, "0");
		}
		float const fx = piece.X + (nod ? 26.0f : 20.0f) + cw;
		float const max_fx = (compact ? (piece.X + piece.W - (nod ? 18.0f : 14.0f)) : (piece.X + 258.0f)) - fx;
		if (max_fx > 22.0f) {
			float const fsize = compact ? 14.0f : 17.0f;
			_Canvas->Text(fx, piece.Y + (acct_h - fsize) * 0.5f + 0.5f, flow, SHELL_FONT_HUD_LABEL, fsize, fcol, SHELL_ALIGN_LEFT);
		}
	}

	// Bottom row: 20-segment curved LED Silo Storage arc meter (split Green vs Blue Tiberium).
	if (gauge_h >= 12.0f) {
		bool const full = (capacity > 0 && stored >= capacity);
		bool const high = (capacity > 0 && stored * 5 >= capacity * 4);
		bool const invert = full && (AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL) && ((now % 1650u) < 792u);
		unsigned const gauge_bg = invert ? 0xFF5140u : (full ? 0x230403u : 0x030605u);
		_Canvas->Fill(piece.X + 2.0f, gauge_y, piece.W - 4.0f, gauge_h - 1.0f, gauge_bg, full ? 245 : 175);
		_Canvas->Fill(piece.X + 2.0f, gauge_y, piece.W - 4.0f, 1.0f, 0x9EB5A6u, 48);

		unsigned const icon_col = invert ? 0x170301u : (full ? 0xFF6553u : (high ? 0xFFBB4Fu : 0x71F473u));
		float const sy = gauge_y + gauge_h * 0.5f;
		float const isz = std::min(20.0f, gauge_h - 4.0f);
		float const icon_x = piece.X + (nod ? 16.0f : 10.0f);
		if (!Draw_Studio_Icon(*_Canvas, SICON_SILO, icon_x, sy - isz * 0.5f, isz, true, false, 255, 0xFF000000u | icon_col, false)) {
			Draw_Silo_Hex_Icon(*_Canvas, icon_x + 10.0f, sy, 4.4f, icon_col);
		}

		float const track_x = piece.X + (nod ? 46.0f : 40.0f);
		float const track_w = piece.W - (nod ? 130.0f : 118.0f);
		float const ratio = (capacity > 0) ? std::clamp((float)stored / (float)capacity, 0.0f, 1.0f) : 0.0f;
		float const gratio = (capacity > 0 && stored > 0) ? std::clamp((float)green_stored / (float)capacity, 0.0f, ratio) : 0.0f;
		(void)blue_stored;
		// Keep both mineral colors visible at 80% warning; only spare-capacity readout turns amber (FieldHUD Design.md:54).
		unsigned const g_rgb = invert ? 0x22763Du : 0x71F473u;
		unsigned const b_rgb = invert ? 0x144A90u : 0x49B4FFu;
		float const th = std::min(14.0f, gauge_h - 6.0f);
		Draw_Segment_Track(*_Canvas, track_x, sy - th * 0.5f, track_w, th, 36, ratio, gratio, b_rgb, g_rgb, 0x34403Eu);

		char readout[24];
		if (capacity <= 0 || full) {
			strcpy(readout, "0");
		} else {
			snprintf(readout, sizeof(readout), "+%d", std::max(0, capacity - stored));
		}
		float const rsize = compact ? 14.0f : 17.0f;
		Number(*_Canvas, piece.X + piece.W - (nod ? 18.0f : 12.0f), sy - rsize * 0.53f, readout, SHELL_FONT_HUD_NUM, rsize, invert ? 0x170301u : (full ? 0xFF6553u : (high ? 0xFFBB4Fu : tk.Dial)), SHELL_ALIGN_RIGHT);
	}
	End_Piece(piece);
}


void Paint_Power(HudPieceStruct & piece, int output, int drain, unsigned now)
{
	FieldHudProfile const profile = Field_Hud_Profile(Field_Hud_House());
	FieldHudTokens const & tk = Field_Hud_Tokens(profile);
	bool const nod = (profile == FHUD_NOD);
	bool const low = (drain > output);
	bool const caution = (!low && output > 0 && drain * 10 >= output * 9);
	bool const invert = low && (AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL) && ((now % 1650u) < 792u);
	Clip_Funds_Piece(piece, profile);
	Draw_Funds_Well_Slice(*_Canvas, tk, piece.X, piece.Y, piece.W, piece.H);
	unsigned const bg = invert ? 0xFF5140u : (low ? 0x230403u : 0x030605u);
	_Canvas->Fill(piece.X + 2.0f, piece.Y + 1.0f, piece.W - 4.0f, piece.H - 3.0f, bg, low ? 245 : 175);
	_Canvas->Fill(piece.X + 2.0f, piece.Y, piece.W - 4.0f, 1.0f, 0x9EB5A6u, 48);

	float const sy = piece.Y + (nod ? (piece.H - 2.0f) : piece.H) * 0.5f;
	unsigned const ink = invert ? 0x170301u : (low ? 0xFF6553u : (output == 0 ? tk.Dim : (caution ? 0xFFBB4Fu : 0x71F473u)));
	float const icon_x = piece.X + (nod ? 16.0f : 9.0f);
	if (!Draw_Field_Glyph_Mask(*_Canvas, 2, icon_x, sy - 11.0f, 22.0f, ink, 255)
		&& !Draw_Studio_Icon(*_Canvas, SICON_POWER, icon_x, sy - 11.0f, 22.0f, true, false, 255, 0xFF000000u | ink, false)) {
		Draw_Glyph(*_Canvas, GLYPH_POWER, icon_x, sy - 11.0f, 22.0f, ink, bg);
	}

	float const track_x = piece.X + (nod ? 46.0f : 40.0f);
	float const track_w = piece.W - (nod ? 130.0f : 118.0f);
	float const ratio = low ? 1.0f : ((output > 0) ? std::clamp((float)drain / (float)output, 0.0f, 1.0f) : 0.0f);
	unsigned const seg_col = invert ? 0x230403u : (low ? 0xFF6553u : (caution ? 0xFFBB4Fu : 0x71F473u));
	Draw_Segment_Track(*_Canvas, track_x, sy - 7.0f, track_w, 14.0f, 36, ratio, 0.0f, seg_col, seg_col, 0x34403Eu);

	int const delta = output - drain;
	char text[24];
	if (output == 0 && drain == 0) {
		strcpy(text, "0");
	} else {
		snprintf(text, sizeof(text), "%s%d", delta >= 0 ? "+" : "", delta);
	}
	Number(*_Canvas, piece.X + piece.W - (nod ? 18.0f : 12.0f), sy - 9.0f, text, SHELL_FONT_HUD_NUM, 17.0f, ink, SHELL_ALIGN_RIGHT);
	End_Piece(piece);
}


/// <summary>
/// Reads, for the offline radar face, why the local player's radar is down. Reads only.
/// </summary>
bool House_Has_Radar_Building(HouseClass const * house)
{
	if (house == NULL) {
		return(false);
	}
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (building != NULL && building->House == house && building->Class->IsRadar && !building->IsInLimbo && building->IsDown) {
			return(true);
		}
	}
	return(false);
}

int _TrialRadarCause = -1;

RadarFx::Cause Radar_Down_Cause(void)
{
	if (_TrialRadarCause >= 0 && _TrialRadarCause <= (int)RadarFx::CAUSE_JAMMED) {
		return(static_cast<RadarFx::Cause>(_TrialRadarCause));
	}
	if (PlayerPtr == NULL) {
		return(RadarFx::CAUSE_NONE);
	}
	bool const jammed = IonStormClass::Is_Ion_Storm_Active() || PlayerPtr->Is_Radar_Blacked_Out();
	bool const has = House_Has_Radar_Building(PlayerPtr);
	return(RadarFx::Cause_Of(jammed, has, PlayerPtr->Power < PlayerPtr->Drain));
}


/// <summary>
/// Paints the offline radar pane as dim grey static with a faint slow scan band and a few
/// glitch lines, or while the radar powers up or collapses, the static against a dark scope
/// that a bright scan line opens or closes. Presentation only: the phase comes from the render
/// clock and the noise from a local generator, never the simulation's random numbers.
/// </summary>
void Draw_Transmission_Ground(ShellCanvasClass & canvas, float x, float y, float fw, float fh, float, float elapsed_s, unsigned grid_col, bool clip_to_brackets = false);


/// <summary>
/// The size of the faction emblem on a face of fw by fh, for a picture of sw by sh: 58% of the face's height, no wider
/// than 72% of its width, in the picture's own proportions. The transmission window's end screen and the offline radar
/// face both use it.
/// </summary>
void End_Logo_Fit(float fw, float fh, int sw, int sh, float & draw_w, float & draw_h)
{
	draw_h = fh * 0.58f;
	draw_w = draw_h * (float)sw / (float)sh;
	if (draw_w > fw * 0.72f) {
		draw_w = fw * 0.72f;
		draw_h = draw_w * (float)sh / (float)sw;
	}
}


/// <summary>
/// The colour of the offline radar face's grid and corner ticks (queue/w2/hudrefresh-2530-r5.md H10): the colour the
/// emblem's Logo_Tint is built from, so the grid matches the emblem over it. That is the house's remap colour, or an
/// observer's grey. With the House logos setting off (the emblem untinted) it stays the accent's line colour. Call it
/// with _PaintHouse set as for the face's paint.
/// </summary>
unsigned Radar_Grid_Colour(HouseClass const * house)
{
	if (Logo_Tint(house) == LogoColor::NO_TINT) {
		return(Accent_Line());
	}
	if (house->IsObserver) {
		return(0x808080u);
	}
	return(((unsigned)std::clamp(house->RemapColorRGB.Get_Red(), 0, 255) << 16) | ((unsigned)std::clamp(house->RemapColorRGB.Get_Green(), 0, 255) << 8) | (unsigned)std::clamp(house->RemapColorRGB.Get_Blue(), 0, 255));
}


/// <summary>
/// The emblem and grid the offline radar face shows for a house: its side's PNG, its Logo_Tint and the grid colour.
/// The key changes with anything that changes the drawing, so the face repaints at once on a change of side or colour.
/// Call it with _PaintHouse set as for the face's paint.
/// </summary>
unsigned long long Radar_Emblem_Key(HouseClass const * house)
{
	uint32_t const tint = Logo_Tint(house);
	unsigned long long const emblem = (tint & 0xFFFFFFu) | ((tint == LogoColor::NO_TINT) ? 0x01000000u : 0u) | (House_Is_Nod(house) ? 0x02000000u : 0u);
	unsigned long long remap = 0x808080ull;
	if (house != NULL && !house->IsObserver) {
		unsigned const hr = (unsigned)std::clamp(house->RemapColorRGB.Get_Red(), 0, 255);
		unsigned const hg = (unsigned)std::clamp(house->RemapColorRGB.Get_Green(), 0, 255);
		unsigned const hb = (unsigned)std::clamp(house->RemapColorRGB.Get_Blue(), 0, 255);
		remap = ((unsigned long long)hr << 16) | ((unsigned long long)hg << 8) | (unsigned long long)hb;
	}
	return(emblem | (remap << 32) | ((unsigned long long)(Radar_Grid_Colour(house) & 0xFFu) << 56));
}


/// <summary>
/// Draws the radar house's emblem on the radar pane in units (the piece's transform): the side's PNG in Logo_Tint,
/// else the vector glyph in that tint (the grid colour when the House logos setting is off). On the face's horizon,
/// sized as on the end screen but never lower than 6 units above the caption box at capy. Returns false when nothing
/// was drawn.
/// </summary>
bool Draw_Radar_Emblem(HudPieceStruct const & piece, HouseClass const * house, float capy, unsigned grid_col)
{
	bool const obs = Observer_View_Spectating() || (house != NULL && house->IsObserver);
	bool const nod = House_Is_Nod(house);
	char const * const emblem = nod ? "NOD.PNG" : "GDI.PNG";
	float const cx = piece.X + piece.W / 2.0f;
	float const cy = piece.Y + piece.H * 0.5f;
	float const room = 2.0f * std::min(piece.H * 0.5f, capy - 6.0f - cy);
	if (room <= 0.0f) {
		return(false);
	}
	if (obs) {
		float const sz = std::min(std::min(piece.W, piece.H) * 0.45f, room / 0.8f);
		Draw_Glyph(*_Canvas, GLYPH_EYE, cx - sz * 0.4f, cy - sz * 0.4f, sz * 0.8f, HUD_OBSERVER_GREY, 0x050709);
		return(true);
	}
	uint32_t const tint = Logo_Tint(house);
	int sw = 0;
	int sh = 0;
	if (Shell_Image_Size(emblem, sw, sh) && sw > 0 && sh > 0) {
		float w = 0.0f;
		float h = 0.0f;
		End_Logo_Fit(piece.W, piece.H, sw, sh, w, h);
		if (h > room) {
			w *= room / h;
			h = room;
		}
		if (_Canvas->Draw_Image(emblem, cx - w * 0.5f, cy - h * 0.5f, w, h, 255, tint)) {
			return(true);
		}
	}
	float const sz = std::min(std::min(piece.W, piece.H) * 0.45f, room / 0.8f);
	Draw_Glyph(*_Canvas, nod ? GLYPH_NOD : GLYPH_GDI, cx - sz * 0.4f, cy - sz * 0.4f, sz * 0.8f, (tint != LogoColor::NO_TINT) ? (unsigned)(tint & 0xFFFFFFu) : grid_col, 0x050709);
	return(true);
}


void Paint_Radar_Offline(HudPieceStruct & piece, unsigned phase, unsigned now, RadarFx::Look look, float open, RadarFx::Cause cause)
{
	FieldHudProfile const offline_profile = Field_Hud_Profile((_PaintHouse != nullptr) ? _PaintHouse : PlayerPtr);
	bool const nod_oct = (offline_profile == FHUD_NOD);
	_Canvas->Set_Transform(_Scale, 0.0f, 0.0f);
	if (nod_oct) {
		// Exact HUD_PANEL_NOD.PNG Cycles-baked 45-deg octagonal bezel opening (x=30.8..409.2, y=168.3..495.5, cut=35.6u).
		_Canvas->Set_Octagon_Clip(30.8f, 168.3f, 378.4f, 327.2f, 35.6f);
	} else {
		_Canvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	}
	_Canvas->Fill(piece.X, piece.Y, piece.W, piece.H, (look == RadarFx::LOOK_OFFLINE) ? (nod_oct ? 0x060303u : 0x040605u) : SHELL_BLACK);

	// The radar's house (a spectator's watched house, else the player; an observer's emblem and grid are grey), and
	// the caption box's top, which the emblem keeps clear of in every look.
	HouseClass const * const house = (_PaintHouse != nullptr) ? _PaintHouse : PlayerPtr;
	float const caph = 30.0f;
	float const capy = piece.Y + piece.H - caph - 14.0f;
	unsigned const grid_col = Radar_Grid_Colour(house);

	/*
	**	While the pane powers up or collapses the emblem goes through the static with the face (-r5.md H11): drawn first
	**	in its place and colour, then taken into the static cells below (glitch shift, fade), wiped by the scope.
	*/
	bool const animated = (look == RadarFx::LOOK_POWERUP || look == RadarFx::LOOK_COLLAPSE);
	bool const under = animated && Draw_Radar_Emblem(piece, house, capy, grid_col);
	_Canvas->Sync();
	Rect area = Piece_Rect(piece);
	int left = std::max(area.X, 0);
	int top = std::max(std::max(area.Y, 0), _Canvas->Get_Clip_Top());
	int right = std::min(area.X + area.Width, _Canvas->Get_Width());
	int bottom = std::min(std::min(area.Y + area.Height, _Canvas->Get_Height()), _Canvas->Get_Clip_Bottom());
	if (right > left && bottom > top && look != RadarFx::LOOK_OFFLINE) {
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
		uint32_t const edgepixel = 0xFF000000u | HudSkin::Map(_Canvas->Get_Skin(), SHELL_GREEN);
		uint32_t const groundpixel = 0xFF000000u | HudSkin::Map(_Canvas->Get_Skin(), SHELL_BLACK);
		static std::vector<uint32_t> underline;
		if (under && underline.size() < (size_t)(right - left)) {
			underline.resize((size_t)(right - left));
		}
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
						int c0 = left, c1 = right;
						_Canvas->Clip_Row_Span(y + row, c0, c1);
						if (c0 >= c1) continue;
						uint32_t * line = dest + (size_t)(y + row) * pitch + c0;
						for (int col = c0; col < c1; col++, line++) {
							*line = flat;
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
			if (under) {
				// The emblem's line under this row of cells, kept before the cells overwrite it (the glitch shift reads
				// across the row).
				uint32_t const * source = dest + (size_t)y * pitch + left;
				std::copy(source, source + (right - left), underline.begin());
			}
			for (int x = left; x < right; x += cell) {
				unsigned local = (unsigned)(x - left + shift * cell);
				seed ^= local * 40503u;
				int grey = (int)((float)(12 + (int)(next() % 22u)) * amp) + lift + boost;
				uint32_t pixel = 0xFF000000u | ((unsigned)grey << 16) | ((unsigned)(grey + 1) << 8) | (unsigned)(grey + 3);
				if (under) {
					// The emblem in the static: what it adds over the ground, one sample a cell, shifted with the
					// glitch and faded as the static fades.
					int const sx = x - left + shift * cell;
					uint32_t const e = (sx >= 0 && sx < right - left) ? underline[(size_t)sx] : groundpixel;
					if ((e & 0xFFFFFFu) != (groundpixel & 0xFFFFFFu)) {
						uint32_t mixed = 0xFF000000u;
						for (int bit = 16; bit >= 0; bit -= 8) {
							int const add = std::max(0, (int)((e >> bit) & 255u) - (int)((groundpixel >> bit) & 255u));
							int const base = (int)((pixel >> bit) & 255u);
							mixed |= (uint32_t)std::min(255, base + (int)((float)add * amp)) << bit;
						}
						pixel = mixed;
					}
				}
				int cols = std::min(cell, right - x);
				for (int row = 0; row < rows; row++) {
					int c0 = x, c1 = x + cols;
					_Canvas->Clip_Row_Span(y + row, c0, c1);
					if (c0 >= c1) continue;
					uint32_t * line = dest + (size_t)(y + row) * pitch + c0;
					for (int col = c0; col < c1; col++, line++) {
						*line = pixel;
					}
				}
			}
		}
	}
	if (look == RadarFx::LOOK_OFFLINE) {
		FieldHudProfile const profile = Field_Hud_Profile(house);
		float const cx = piece.X + piece.W * 0.5f;
		float const cy = piece.Y + piece.H * 0.5f;
		// Exact MenuStudio/FieldHUD scaling (hud.css --diameter:123em at S=440/268=1.64179).
		float const dia = 202.0f;
		float const recv_u = dia * 3.31f / 240.0f;
		float const grat_u = dia * 288.0f / 123.0f / 288.0f;
		float const surr_u = dia * 160.0f / 123.0f / 160.0f;
		bool const animate = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL);
		// Exact FieldHUD/check.mjs rule: no analog interference without a radar receiver installed.
		bool const has_receiver = (_TrialRadarCause >= 0) ? (_TrialRadarCause != (int)RadarFx::CAUSE_NO_RADAR) : House_Has_Radar_Building(house);
		bool const outage = has_receiver && (cause == RadarFx::CAUSE_LOW_POWER);
		bool const jammed = has_receiver && (cause == RadarFx::CAUSE_JAMMED);
		float const pulse_dim = (outage && animate) ? (0.38f + 0.62f * (0.5f + 0.5f * cosf((float)(now % 2800u) / 2800.0f * 6.2831853f))) : 1.0f;

		unsigned house_rgb = (profile == FHUD_NOD) ? 0xEB3420u : 0xFFBD39u;
		if (house != NULL && !house->IsObserver) {
			unsigned const hr = (unsigned)std::clamp(house->RemapColorRGB.Get_Red(), 0, 255);
			unsigned const hg = (unsigned)std::clamp(house->RemapColorRGB.Get_Green(), 0, 255);
			unsigned const hb = (unsigned)std::clamp(house->RemapColorRGB.Get_Blue(), 0, 255);
			if ((hr | hg | hb) != 0u) {
				house_rgb = (hr << 16) | (hg << 8) | hb;
			}
		}
		unsigned const rim_rgb = Blend_Rgb(house_rgb, 0xFFF4DCu, 0.52f);
		unsigned const radial_rgb = Blend_Rgb(0x040404u, house_rgb, (profile == FHUD_NOD) ? 0.18f : 0.16f);

		static ShellCanvasClass _RadarPlate;
		static FieldHudProfile _RadarPlateProfile = FHUD_NEUTRAL;
		static unsigned _RadarPlateHouse = 0;
		static int _RadarPlatePulse = -1;
		static int _RadarPlateW = 0;
		static int _RadarPlateH = 0;
		static std::vector<uint32_t> _RadarGround;		// The canvas before and after the plate was drawn on it.
		static std::vector<uint32_t> _RadarFace;
		static std::vector<uint32_t> _RadarGlass;		// The face under its scanlines and shading, without the emblem.
		static bool _RadarSpins = false;				// The turning emblem is there; its stand-in may reach farther.
		static int _RadarGroundAt = -1;
		static void const * _RadarGroundSkin = nullptr;
		int const plate_w = std::max(1, (int)std::ceil(piece.W * _Scale));
		int const plate_h = std::max(1, (int)std::ceil(piece.H * _Scale));
		int const pulse_q = (int)std::lround(pulse_dim * 64.0f);
		if (_RadarPlateProfile != profile || _RadarPlateHouse != house_rgb || _RadarPlatePulse != pulse_q || _RadarPlateW != plate_w || _RadarPlateH != plate_h) {
			_RadarPlateProfile = profile;
			_RadarPlateHouse = house_rgb;
			_RadarPlatePulse = pulse_q;
			_RadarPlateW = plate_w;
			_RadarPlateH = plate_h;
			_RadarPlate.Resize(plate_w, plate_h, false);
			_RadarPlate.Clear_Clip();
			_RadarPlate.Set_Transform(_Scale, -piece.X * _Scale, -piece.Y * _Scale);
			if (profile == FHUD_NOD) {
				// Nod receiver: clipped cleanly inside the baked octagonal bezel, oversized 3.31*d split-disc rotor + inlay + CCW scorpion.
				_RadarPlate.Fill(piece.X, piece.Y, piece.W, piece.H, 0x060303u);
				_RadarPlate.Tile_Image("HUD_METAL_GRAIN.PNG", piece.X, piece.Y, piece.W, piece.H, 384.0f, 384.0f, 115);
				_RadarPlate.Fill_Radial_Gradient(cx, cy, piece.W * 0.72f, piece.H * 0.72f, radial_rgb, 0, 140, 0.64f, 220);
				_RadarPlate.Fill_Radial_Gradient(cx, cy, piece.W * 0.35f, piece.H * 0.35f, 0x070202u, 220, 80, 0.60f, 0);
				unsigned const nod_amber = Field_Hud_Tokens(FHUD_NOD).House; // #F3AC52 amber markings & outer inlay edge retained across house colors
				_RadarPlate.Draw_Radar_Receiver_Svg(cx, cy, recv_u, nod_amber, house_rgb, 0.59f * pulse_dim);
				_RadarPlate.Draw_Radar_Surround_Svg(cx, cy, surr_u, house_rgb, nod_amber);
			} else if (profile == FHUD_NEUTRAL) {
				// Observer / Neutral receiver: green phosphor radial + exact 20x20 graticule + 4-arc concave rotor + bullseye, NO emblem.
				_RadarPlate.Fill(piece.X, piece.Y, piece.W, piece.H, 0x020505u);
				_RadarPlate.Tile_Image("HUD_METAL_GRAIN.PNG", piece.X, piece.Y, piece.W, piece.H, 384.0f, 384.0f, 110);
				_RadarPlate.Fill_Radial_Gradient(cx, cy, piece.W * 0.68f, piece.H * 0.68f, 0x11351Eu, 240, 165, 0.45f, 0);
				_RadarPlate.Draw_Radar_Graticule_Svg(cx, cy, grat_u, 0x6BDE88u, 0xFFDA8Du, pulse_dim);
				// Scuffed phosphor glass sheen.
				_RadarPlate.Tile_Image("HUD_METAL_GRAIN.PNG", piece.X, piece.Y, piece.W, piece.H, 384.0f, 384.0f, 34);
			} else {
				// GDI receiver: house-tinted radial + exact .projection perspective grid + faint .receiver + flush-corner well + inlay + CW eagle.
				_RadarPlate.Fill(piece.X, piece.Y, piece.W, piece.H, 0x050504u);
				_RadarPlate.Fill_Radial_Gradient(cx, cy, piece.W * 0.72f, piece.H * 0.72f, radial_rgb, 255, 140, 0.60f, 0);
				_RadarPlate.Draw_Gdi_Projection_Grid(piece.X, piece.Y, piece.W, piece.H, house_rgb, 0.52f * pulse_dim);
				_RadarPlate.Draw_Radar_Receiver_Svg(cx, cy, recv_u, house_rgb, house_rgb, 0.12f * pulse_dim);
				float const well_sz = dia * 288.0f / 123.0f;	// 473u -> corner shrouds extend past the 380x330 opening seamlessly.
				_RadarPlate.Draw_Image("HUD_RADAR_WELL.PNG", cx - well_sz * 0.5f, cy - well_sz * 0.5f, well_sz, well_sz, 255);
				_RadarPlate.Draw_Radar_Surround_Svg(cx, cy, surr_u, house_rgb, rim_rgb);
			}
			_RadarPlate.Sync();
			_RadarGround.clear();
		}
		// The plate lies the same under every step of the emblem: over the same ground, what came of drawing it is laid back.
		int const face_x = std::max(area.X - 1, 0);
		int const face_y = std::max(area.Y - 1, 0);
		int const face_w = std::min(area.X + area.Width + 1, _Canvas->Get_Width()) - face_x;
		int const face_h = std::min(area.Y + area.Height + 1, _Canvas->Get_Height()) - face_y;
		size_t const face_size = (face_w > 0 && face_h > 0) ? (size_t)face_w * face_h : 0u;
		auto const canvas_row = [&](int row) { return(_Canvas->Get_Pixels() + (size_t)(face_y + row) * _Canvas->Get_Width() + face_x); };
		bool laid = face_size != 0u && _RadarGround.size() == face_size && _RadarGroundAt == face_x + face_y * 65536 && _RadarGroundSkin == _Canvas->Get_Skin();
		for (int row = 0; laid && row < face_h; row++) {
			laid = memcmp(canvas_row(row), &_RadarGround[(size_t)row * face_w], (size_t)face_w * sizeof(uint32_t)) == 0;
		}

		// Faint CRT scanlines + recessed glass vignette.
		auto const scanlines = [&](int first, int last, float x, float width) {
			int line = 0;
			for (float sy = piece.Y; sy < piece.Y + piece.H && line < last; sy += 3.0f, line++) {
				if (line >= first) {
					_Canvas->Fill(x, sy + 2.0f, width, 1.0f, 0x000000u, 22);
				}
			}
		};
		auto const glass = [&](void) {
			_Canvas->Sync();
			scanlines(0, INT_MAX, piece.X, piece.W);
			_Canvas->Fill_Linear_Gradient(piece.X, piece.Y, piece.W, 24.0f, 0x020304u, 150, 0x020304u, 0, true, 1.0f);
			_Canvas->Fill_Linear_Gradient(piece.X, piece.Y + piece.H - 22.0f, piece.W, 22.0f, 0x020304u, 0, 0x020304u, 140, true, 1.0f);
		};

		/*
		**	The emblem turns in the middle of it, clear of the shading at the edges: the glass is laid back too, and only
		**	from the scanline above the emblem to the one below it is it drawn anew.
		*/
		float const seal_sz = dia * 1.1f;	// 222u matching .seal width: calc(var(--diameter)*1.1)
		float const room = 4.0f;
		int const line_top = (int)floorf((piece.H * 0.5f - seal_sz * 0.5f - room) / 3.0f);
		int const line_bottom = (int)ceilf((piece.H * 0.5f + seal_sz * 0.5f + room) / 3.0f);
		auto const line_row = [&](int line) {
			float sy = piece.Y;
			for (int at = 0; at < line; at++) {
				sy += 3.0f;
			}
			return((int)floorf((sy + 2.0f) * _Scale + 0.5f) - face_y);
		};
		int const seal_left = (int)((cx - seal_sz * 0.5f - room) * _Scale) - face_x;
		int const seal_right = (int)((cx + seal_sz * 0.5f + room) * _Scale) - face_x;
		bool const is_clear = profile != FHUD_NEUTRAL && !outage && !jammed && seal_left > 0 && seal_right < face_w
			&& line_top * 3.0f > 25.0f && (line_bottom + 1) * 3.0f < piece.H - 23.0f;
		bool const is_glazed = laid && is_clear && _RadarSpins && _RadarGlass.size() == face_size;
		if (laid) {
			std::vector<uint32_t> const & face = is_glazed ? _RadarGlass : _RadarFace;
			for (int row = 0; row < face_h; row++) {
				memcpy(canvas_row(row), &face[(size_t)row * face_w], (size_t)face_w * sizeof(uint32_t));
			}
			if (is_glazed) {
				for (int row = line_row(line_top); row < line_row(line_bottom); row++) {
					memcpy(canvas_row(row) + seal_left, &_RadarFace[(size_t)row * face_w + seal_left], (size_t)(seal_right - seal_left) * sizeof(uint32_t));
				}
			}
		} else {
			_RadarGround.resize(face_size);
			_RadarFace.resize(face_size);
			_RadarGroundAt = face_x + face_y * 65536;
			_RadarGroundSkin = _Canvas->Get_Skin();
			for (int row = 0; row < face_h && face_size != 0u; row++) {
				memcpy(&_RadarGround[(size_t)row * face_w], canvas_row(row), (size_t)face_w * sizeof(uint32_t));
			}
			_Canvas->Draw_Pixels(_RadarPlate.Get_Pixels(), plate_w, plate_h, piece.X, piece.Y, piece.W, piece.H, 255, false, false);
			_Canvas->Sync();
			for (int row = 0; row < face_h && face_size != 0u; row++) {
				memcpy(&_RadarFace[(size_t)row * face_w], canvas_row(row), (size_t)face_w * sizeof(uint32_t));
			}
			_RadarGlass.clear();
			if (is_clear && face_size != 0u) {
				_RadarGlass.resize(face_size);
				glass();
				_Canvas->Sync();
				for (int row = 0; row < face_h; row++) {
					memcpy(&_RadarGlass[(size_t)row * face_w], canvas_row(row), (size_t)face_w * sizeof(uint32_t));
					memcpy(canvas_row(row), &_RadarFace[(size_t)row * face_w], (size_t)face_w * sizeof(uint32_t));
				}
			}
		}

		// Live 3D field-worn spinning medallion for GDI / Nod (Neutral/Observer has NO emblem).
		if (profile != FHUD_NEUTRAL) {
			bool const nod = (profile == FHUD_NOD);
			if (!outage && !jammed && Shell_Draw_Spin_Emblem(*_Canvas, nod, cx - seal_sz * 0.5f, cy - seal_sz * 0.5f, seal_sz, (double)now * 0.001, animate, 255)) {
				_RadarSpins = true;
			} else {
				_RadarSpins = false;
				int const step = animate ? (int)((now / 33u) % 120u) : 0;
				int const frame = nod ? ((120 - step) % 120) : step;
				char const * const sheet = nod ? "EMBLEM_NOD_SPIN.PNG" : "EMBLEM_GDI_SPIN.PNG";
				float const sx = (float)((frame % 10) * 192);
				float const sy = (float)((frame / 10) * 192);
				if (!_Canvas->Draw_Image_Slice(sheet, sx, sy, 192.0f, 192.0f, cx - seal_sz * 0.5f, cy - seal_sz * 0.5f, seal_sz, seal_sz, 255)) {
					Draw_Radar_Emblem(piece, house, capy, grid_col);
				}
			}
		}

		// Analog receiver interference ONLY on Low Power outage or Ion Storm jamming (clean standby stays crisp).
		if (outage || jammed) {
			Draw_Radar_Receiver_Noise(*_Canvas, area, phase, now, jammed, 0.0f);
		}

		if (is_glazed) {
			_Canvas->Sync();
			scanlines(line_top, line_bottom, ((float)(face_x + seal_left)) / _Scale, (float)(seal_right - seal_left) / _Scale);
		} else {
			glass();
		}
		(void)cause;
		(void)grid_col;
	}
	End_Piece(piece);
}


/// <summary>
/// Draws the vector sign of one of the map editor's sidebar tools (0 Move, 1 Copy, 2 Remove, 3 Undo).
/// </summary>
void Draw_Tool_Sign(ShellCanvasClass & canvas, int tool, float left, float top_base, float size, unsigned ink, int alpha)
{
	float const unit = size / 24.0f;
	for (int pass = 0; pass < 2; pass++) {
		float const top = top_base + (pass == 0 ? 1.5f : 0.0f);
		unsigned const rgb = (pass == 0) ? 0x000000u : ink;
		auto stroke = [&](std::initializer_list<float> points, bool closed = false) {
			std::vector<float> xy(points);
			for (size_t at = 0; at < xy.size(); at++) {
				xy[at] = xy[at] * unit + ((at & 1) ? top : left);
			}
			canvas.Polyline(xy.data(), (int)xy.size() / 2, 2.3f * unit, rgb, alpha, closed, true);
		};
		switch (tool) {
			case 0:		// Move: a cross of arrows.
				stroke({12, 2, 12, 22});
				stroke({2, 12, 22, 12});
				stroke({9, 5, 12, 2, 15, 5});
				stroke({9, 19, 12, 22, 15, 19});
				stroke({5, 9, 2, 12, 5, 15});
				stroke({19, 9, 22, 12, 19, 15});
				break;
			case 1:		// Copy: a sheet before another.
				stroke({3, 8, 16, 8, 16, 21, 3, 21}, true);
				stroke({8, 4, 8, 3, 21, 3, 21, 16, 20, 16});
				break;
			case 2:		// Remove.
				stroke({5, 5, 19, 19});
				stroke({19, 5, 5, 19});
				break;
			default:	// Undo: an arrow that turns back.
				stroke({8, 4, 3, 9, 8, 14});
				stroke({3, 9, 15, 9});
				canvas.Arc(left + 15.0f * unit, top + 14.5f * unit, 5.5f * unit, 5.5f * unit, -90.0f, 180.0f, 2.3f * unit, rgb, alpha);
				stroke({15, 20, 9, 20});
				break;
		}
	}
}


/// <summary>
/// Draws the sign and the name of one of the map editor's tools on a mode button.
/// </summary>
void Draw_Tool_Face(ShellCanvasClass & canvas, int tool, float x, float y, float w, unsigned ink, int alpha)
{
	float const size = 27.0f;
	Draw_Tool_Sign(canvas, tool, x + (w - size) * 0.5f, y + 5.0f, size, ink, alpha);
	canvas.Text(x + w * 0.5f, y + 33.0f, _ToolNames[tool], SHELL_FONT_HUD_LABEL, 18.0f, ink, SHELL_ALIGN_CENTER, 0.04f, alpha);
}


/// <summary>
/// Draws the sign of an editor bottom-bar option in the same stroke style as Draw_Tool_Sign.
/// </summary>
void Draw_Bar_Option_Sign(ShellCanvasClass & canvas, LivePlay::BarSign sign, float left, float top_base, float size, unsigned ink, int alpha)
{
	if (sign == LivePlay::BarSign::NONE) return;
	float const unit = size / 24.0f;
	for (int pass = 0; pass < 2; pass++) {
		float const top = top_base + (pass == 0 ? 1.5f : 0.0f);
		unsigned const rgb = (pass == 0) ? 0x000000u : ink;
		auto stroke = [&](std::initializer_list<float> points, bool closed = false) {
			std::vector<float> xy(points);
			for (size_t at = 0; at < xy.size(); at++) {
				xy[at] = xy[at] * unit + ((at & 1) ? top : left);
			}
			canvas.Polyline(xy.data(), (int)xy.size() / 2, 2.2f * unit, rgb, alpha, closed, true);
		};
		auto fill_poly = [&](std::initializer_list<float> points, int fa) {
			std::vector<float> xy(points);
			for (size_t at = 0; at < xy.size(); at++) {
				xy[at] = xy[at] * unit + ((at & 1) ? top : left);
			}
			canvas.Polygon_Any(xy.data(), (int)xy.size() / 2, rgb, fa);
		};
		switch (sign) {
			case LivePlay::BarSign::FILL:		// Filled diamond inside an isometric border.
				stroke({12, 3, 22, 12, 12, 21, 2, 12}, true);
				fill_poly({12, 7, 17, 12, 12, 17, 7, 12}, pass == 0 ? (alpha * 110) / 255 : (alpha * 220) / 255);
				break;
			case LivePlay::BarSign::PIECE:		// Tile-set grid with one highlighted piece.
				stroke({3, 3, 10, 3, 10, 10, 3, 10}, true);
				stroke({14, 3, 21, 3, 21, 10, 14, 10}, true);
				stroke({3, 14, 10, 14, 10, 21, 3, 21}, true);
				fill_poly({14, 14, 21, 14, 21, 21, 14, 21}, pass == 0 ? (alpha * 110) / 255 : (alpha * 220) / 255);
				break;
			case LivePlay::BarSign::FLIP:		// Divider line with opposing left/right arrows.
				stroke({12, 3, 12, 21});
				stroke({3, 12, 9, 12});
				stroke({6, 8, 3, 12, 6, 16});
				stroke({15, 12, 21, 12});
				stroke({18, 8, 21, 12, 18, 16});
				break;
			case LivePlay::BarSign::VARIANT:	// Two opposing cycle arcs.
				canvas.Arc(left + 12.0f * unit, top + 12.0f * unit, 7.5f * unit, 7.5f * unit, -150.0f, 130.0f, 2.2f * unit, rgb, alpha);
				stroke({16, 4, 19, 7, 15, 9});
				canvas.Arc(left + 12.0f * unit, top + 12.0f * unit, 7.5f * unit, 7.5f * unit, 30.0f, 130.0f, 2.2f * unit, rgb, alpha);
				stroke({8, 20, 5, 17, 9, 15});
				break;
			case LivePlay::BarSign::FORM:		// Ramp profile with form step chevron.
				stroke({2, 19, 8, 19, 16, 8, 22, 8});
				stroke({7, 6, 11, 6, 11, 10});
				break;
			case LivePlay::BarSign::HUTS:		// Small repair hut silhouette.
				stroke({3, 12, 12, 4, 21, 12});
				stroke({6, 12, 6, 20, 18, 20, 18, 12});
				stroke({10, 20, 10, 15, 14, 15, 14, 20});
				break;
			case LivePlay::BarSign::BOTH_WAYS:	// Double-headed arrow.
				stroke({3, 12, 21, 12});
				stroke({8, 7, 3, 12, 8, 17});
				stroke({16, 7, 21, 12, 16, 17});
				break;
			case LivePlay::BarSign::ONE_WAY:	// One-way arrow from a stop bar.
				stroke({4, 7, 4, 17});
				stroke({4, 12, 20, 12});
				stroke({15, 7, 20, 12, 15, 17});
				break;
			case LivePlay::BarSign::RAISE:		// Upward arrow above ground line.
				stroke({4, 20, 20, 20});
				stroke({12, 16, 12, 4});
				stroke({7, 9, 12, 4, 17, 9});
				break;
			case LivePlay::BarSign::LOWER:		// Downward arrow toward ground line.
				stroke({4, 20, 20, 20});
				stroke({12, 4, 12, 16});
				stroke({7, 11, 12, 16, 17, 11});
				break;
			case LivePlay::BarSign::SIDE:		// Flag / pennant on mast.
				stroke({6, 20, 6, 4});
				stroke({6, 5, 19, 8.5f, 6, 13});
				fill_poly({6, 5, 19, 8.5f, 6, 13}, pass == 0 ? (alpha * 90) / 255 : (alpha * 190) / 255);
				break;
			case LivePlay::BarSign::FACING:		// Compass ring with directional needle.
				canvas.Arc(left + 12.0f * unit, top + 12.0f * unit, 8.0f * unit, 8.0f * unit, 0.0f, 360.0f, 1.9f * unit, rgb, alpha);
				stroke({9, 15, 16, 8});
				stroke({11.5f, 8, 16, 8, 16, 12.5f});
				break;
			case LivePlay::BarSign::HEALTH:		// Medical / strength cross.
				stroke({12, 4, 12, 20});
				stroke({4, 12, 20, 12});
				fill_poly({10, 5, 14, 5, 14, 10, 19, 10, 19, 14, 14, 14, 14, 19, 10, 19, 10, 14, 5, 14, 5, 10, 10, 10},
					pass == 0 ? (alpha * 85) / 255 : (alpha * 180) / 255);
				break;
			case LivePlay::BarSign::RANK:		// Double veterancy chevrons.
				stroke({5, 11, 12, 5, 19, 11});
				stroke({5, 18, 12, 12, 19, 18});
				break;
			case LivePlay::BarSign::MORE:		// Three horizontal dots for full properties page.
				fill_poly({4, 10, 8, 10, 8, 14, 4, 14}, alpha);
				fill_poly({10, 10, 14, 10, 14, 14, 10, 14}, alpha);
				fill_poly({16, 10, 20, 10, 20, 14, 16, 14}, alpha);
				break;
			case LivePlay::BarSign::DENSITY:	// Tiberium crystal cluster.
				fill_poly({12, 4, 15, 9, 12, 14, 9, 9}, alpha);
				fill_poly({6, 11, 9, 15, 6, 19, 3, 15}, pass == 0 ? (alpha * 110) / 255 : (alpha * 220) / 255);
				fill_poly({18, 11, 21, 15, 18, 19, 15, 15}, pass == 0 ? (alpha * 110) / 255 : (alpha * 220) / 255);
				break;
			case LivePlay::BarSign::BASE_PLAN:	// Blueprint corner brackets with inner cross.
				stroke({4, 9, 4, 4, 9, 4});
				stroke({15, 4, 20, 4, 20, 9});
				stroke({20, 15, 20, 20, 15, 20});
				stroke({9, 20, 4, 20, 4, 15});
				stroke({9, 12, 15, 12});
				stroke({12, 9, 12, 15});
				break;
			default:
				break;
		}
	}
}


void Paint_Mode(HudPieceStruct & piece, int mode, bool on, bool enabled, bool hover)
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	Begin_Piece(piece, 0x040506u);
	// Defined closed socket moat with subtle bottom catch-light and inter-socket dividers.
	_Canvas->Fill(piece.X + 1.0f, piece.Y + piece.H - 1.5f, piece.W - 2.0f, 1.5f, 0x9AA3A0u, 38);
	_Canvas->Fill(piece.X, piece.Y, 1.0f, piece.H, 0x010203u, 220);
	_Canvas->Fill(piece.X + piece.W - 1.0f, piece.Y, 1.0f, piece.H, 0x010203u, 220);

	// Recessed socket + Cycles-baked short-travel keycap slice (centered vertically in the trough).
	float const inset_top = on ? 4.5f : 3.0f;
	float const inset_bot = on ? 1.5f : 3.0f;
	float const kx = piece.X + 2.5f;
	float const ky = piece.Y + inset_top;
	float const kw = piece.W - 5.0f;
	float const kh = std::max(8.0f, piece.H - inset_top - inset_bot);
	Draw_Keycap_Slice(*_Canvas, tk.Atlas, mode, kx, ky, kw, kh, false, enabled ? 255 : 165);
	if (!on) {
		// Normalize dark atlas slices so all four keycaps show crisp satin-metal form at rest.
		_Canvas->Fill_Linear_Gradient(kx, ky, kw, 18.0f, 0xDCE6EAu, 28, 0xDCE6EAu, 0, true, 1.0f);
		_Canvas->Fill_Linear_Gradient(kx, ky + kh - 14.0f, kw, 14.0f, 0x000000u, 0, 0x000000u, 80, true, 1.0f);
	}
	if (hover && enabled) {
		_Canvas->Fill(kx, ky, kw, kh, 0xFFFFFFu, 28);
	}
	if (on) {
		_Canvas->Fill(kx, ky, kw, kh, tk.Active, 64);
		_Canvas->Fill_Linear_Gradient(kx, ky, kw, 10.0f, 0x000000u, 175, 0x000000u, 0, true, 1.0f);
	}
	// Machined inner perimeter bevel + crisp outer socket border.
	float const hi_pts[6] = {kx + 1.2f, ky + kh - 1.5f, kx + 1.2f, ky + 1.2f, kx + kw - 1.2f, ky + 1.2f};
	_Canvas->Polyline(hi_pts, 3, 1.3f, on ? tk.Lit : (hover ? 0xF0F4F6u : 0xB8C4C8u), on ? 95 : (hover ? 185 : 128));
	float const lo_pts[6] = {kx + kw - 1.2f, ky + 1.5f, kx + kw - 1.2f, ky + kh - 1.2f, kx + 1.5f, ky + kh - 1.2f};
	_Canvas->Polyline(lo_pts, 3, 1.3f, 0x040607u, 220);
	_Canvas->Frame(kx, ky, kw, kh, 1.0f, on ? tk.Active : 0x020304u, 235);

	// Bottom horizontal light line indicator (replaces left vertical LED pill).
	float const lx = kx + 12.0f;
	float const lw = std::max(12.0f, kw - 24.0f);
	float const ly = ky + kh - 5.5f;
	if (on) {
		_Canvas->Fill_Linear_Gradient(lx - 4.0f, ly - 15.0f, lw + 8.0f, 17.0f, tk.Active, 0, tk.Active, 98, true, 1.0f);
		_Canvas->Fill(lx - 2.0f, ly - 1.5f, lw + 4.0f, 5.5f, tk.Active, 135);
		_Canvas->Fill(lx, ly, lw, 2.5f, tk.Lit);
	} else {
		_Canvas->Fill(lx, ly, lw, 2.5f, 0x07090Au, 235);
		_Canvas->Fill(lx, ly + 2.5f, lw, 1.0f, 0x9AA6AAu, enabled ? 76 : 30);
	}
	unsigned ink = !enabled ? 0x6E7673u : (on ? tk.Lit : 0xDCDFD8u);
	int const ia = enabled ? ((on || hover) ? 255 : 242) : HUD_DISABLED_ALPHA;
	if (_LaidPalette) {
		Draw_Tool_Face(*_Canvas, mode, kx, ky, kw, ink, ia);
		End_Piece(piece);
		return;
	}
	int const sicon = (mode == MODE_WAYPOINT) ? SICON_WAY : Studio_Icon_For_Glyph(_ModeGlyph[mode]);
	float const isz = std::min(kw - 10.0f, kh - 10.0f) * 0.78f;
	float const ix = kx + (kw - isz) * 0.5f;
	float const iy = ky + (kh - 5.5f - isz) * 0.5f;
	bool drew_icon = false;
	if (sicon >= 0 && sicon < SICON_COUNT) {
		float const sx = (float)((sicon % 8) * 128);
		float const sy = (float)((sicon / 8) * 128);
		_Canvas->Draw_Image_Slice_Mask("HUD_ICONS_CLASSIC.PNG", sx, sy, 128.0f, 128.0f, ix - 0.8f, iy - 0.8f, isz, isz, 0x000000u, (ia * 95) / 255);
		_Canvas->Draw_Image_Slice_Mask("HUD_ICONS_CLASSIC.PNG", sx, sy, 128.0f, 128.0f, ix, iy + 2.0f, isz, isz, 0x000000u, (ia * 220) / 255);
		drew_icon = Draw_Studio_Icon(*_Canvas, sicon, ix, iy, isz, true, false, ia, 0xFFFFFFFFu, false);
	}
	if (!drew_icon) {
		Draw_Icon(*_Canvas, _ModeGlyph[mode], kx, ky, kw, kh - 5.5f, ink, on ? tk.InstTop : 0x202323u, 0.52f, ia);
	}
	{
		char chip[8];
		bool applies = false;
		if (Mode_Chip(mode, chip, applies)) {
			float chipw = std::max(26.0f, _Canvas->Measure(chip, SHELL_FONT_HUD_NUM, 16.0f) + 10.0f);
			_Canvas->Fill(kx + kw - chipw - 4.0f, ky + 4.0f, chipw, 22.0f, applies ? tk.Accent : 0x0A0C0Eu, applies ? 235 : 185);
			_Canvas->Text(kx + kw - 4.0f - chipw * 0.5f, ky + 5.5f, chip, SHELL_FONT_HUD_NUM, 16.0f, applies ? 0x050607u : tk.Dim, SHELL_ALIGN_CENTER, 0.0f, applies ? 255 : HUD_DISABLED_ALPHA);
		}
	}
	End_Piece(piece);
}


// Sculpted satin-pewter (unselected) and lit-up (selected) pillow tab silhouettes.
// Rendered from 4x-supersampled analytical Euclidean SDFs + continuous C2 dome heightfields.
void Pillow_Blur_Box(std::vector<float> const & src, std::vector<float> & tmp, std::vector<float> & dst, int w, int h, int radius)
{
	size_t const n = (size_t)w * h;
	if (radius <= 0) {
		dst = src;
		return;
	}
	tmp.resize(n);
	dst.resize(n);
	float const inv = 1.0f / (float)(radius * 2 + 1);
	for (int y = 0; y < h; y++) {
		float const * row = src.data() + (size_t)y * w;
		float * out = tmp.data() + (size_t)y * w;
		float sum = row[0] * (radius + 1);
		for (int i = 1; i <= radius; i++) {
			sum += row[std::min(i, w - 1)];
		}
		for (int x = 0; x < w; x++) {
			out[x] = sum * inv;
			int const x_add = std::min(x + radius + 1, w - 1);
			int const x_sub = std::max(x - radius, 0);
			sum += row[x_add] - row[x_sub];
		}
	}
	for (int x = 0; x < w; x++) {
		float sum = tmp[x] * (radius + 1);
		for (int i = 1; i <= radius; i++) {
			sum += tmp[(size_t)std::min(i, h - 1) * w + x];
		}
		for (int y = 0; y < h; y++) {
			dst[(size_t)y * w + x] = sum * inv;
			int const y_add = std::min(y + radius + 1, h - 1);
			int const y_sub = std::max(y - radius, 0);
			sum += tmp[(size_t)y_add * w + x] - tmp[(size_t)y_sub * w + x];
		}
	}
}

void Pillow_Blur_Smooth(std::vector<float> const & src, std::vector<float> & dst, int w, int h, int radius)
{
	size_t const n = (size_t)w * h;
	std::vector<float> tmp(n);
	std::vector<float> mid(n);
	dst.resize(n);
	Pillow_Blur_Box(src, tmp, mid, w, h, radius);
	Pillow_Blur_Box(mid, tmp, dst, w, h, radius);
	Pillow_Blur_Box(dst, tmp, mid, w, h, radius);
	dst.swap(mid);
}

float Pillow_Sd_Poly(float px, float py, float const * pts, int count)
{
	float d = (px - pts[0]) * (px - pts[0]) + (py - pts[1]) * (py - pts[1]);
	float s = 1.0f;
	for (int i = 0, j = count - 1; i < count; j = i++) {
		float const ex = pts[j * 2] - pts[i * 2];
		float const ey = pts[j * 2 + 1] - pts[i * 2 + 1];
		float const wx = px - pts[i * 2];
		float const wy = py - pts[i * 2 + 1];
		float const denom = ex * ex + ey * ey;
		float const t = denom > 1e-8f ? std::clamp((wx * ex + wy * ey) / denom, 0.0f, 1.0f) : 0.0f;
		float const bx = wx - ex * t;
		float const by = wy - ey * t;
		d = std::min(d, bx * bx + by * by);
		bool const c0 = (py >= pts[i * 2 + 1]);
		bool const c1 = (py < pts[j * 2 + 1]);
		bool const c2 = (ex * wy > ey * wx);
		if ((c0 && c1 && c2) || (!c0 && !c1 && !c2)) {
			s = -s;
		}
	}
	return s * std::sqrt(d);
}

float Pillow_Sd_Round_Box(float px, float py, float cx, float cy, float hx, float hy, float r)
{
	float const qx = std::fabs(px - cx) - (hx - r);
	float const qy = std::fabs(py - cy) - (hy - r);
	float const ox = std::max(qx, 0.0f);
	float const oy = std::max(qy, 0.0f);
	return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
}

float Pillow_Sd_Capsule(float px, float py, float ax, float ay, float bx, float by, float r)
{
	float const pax = px - ax, pay = py - ay;
	float const bax = bx - ax, bay = by - ay;
	float const denom = bax * bax + bay * bay;
	float const h = denom > 1e-8f ? std::clamp((pax * bax + pay * bay) / denom, 0.0f, 1.0f) : 0.0f;
	float const dx = pax - bax * h, dy = pay - bay * h;
	return std::sqrt(dx * dx + dy * dy) - r;
}

float Pillow_Sdf_Smooth_Union(float a, float b, float k)
{
	if (k <= 0.0f) return std::min(a, b);
	float const h = std::max(k - std::fabs(a - b), 0.0f) / k;
	return std::min(a, b) - h * h * k * 0.25f;
}

float Pillow_Tab_Sdf(int tab, float x, float y)
{
	switch (tab) {
		case 0: {
			// Exact s-TAB_STRUCTURES sawtooth factory (stock-icons.svg:81-83) with open bay & two square windows.
			static float const factory[] = {
				 3.0f, 41.0f,  3.0f, 23.0f, 15.0f, 15.0f, 15.0f, 23.0f, 27.0f, 15.0f,
				27.0f, 23.0f, 33.0f, 19.0f, 34.0f,  6.0f, 41.0f,  6.0f, 43.0f, 41.0f
			};
			float const d_body = Pillow_Sd_Poly(x, y, factory, 10) - 0.3f;
			float const d_bay = Pillow_Sd_Round_Box(x, y, 23.0f, 35.5f, 5.0f, 5.5f, 0.25f);
			float const d_wl = Pillow_Sd_Round_Box(x, y, 10.5f, 30.5f, 2.5f, 2.5f, 0.2f);
			float const d_wr = Pillow_Sd_Round_Box(x, y, 35.5f, 30.5f, 2.5f, 2.5f, 0.2f);
			return std::max(d_body, -std::min(d_bay, std::min(d_wl, d_wr)));
		}
		case 1: {
			// Smooth heraldic crest shield silhouette.
			static std::vector<float> shield;
			if (shield.empty()) {
				shield.push_back(24.0f); shield.push_back(6.0f);
				for (int i = 1; i <= 8; i++) {
					float const t = i / 8.0f;
					shield.push_back(24.0f + 14.5f * t);
					shield.push_back(6.0f + 3.6f * t * t);
				}
				shield.push_back(38.5f); shield.push_back(19.5f);
				for (int i = 1; i <= 12; i++) {
					float const t = i / 12.0f;
					float const u = 1.0f - t;
					shield.push_back(u * u * 38.5f + 2.0f * u * t * 38.0f + t * t * 24.0f);
					shield.push_back(u * u * 19.5f + 2.0f * u * t * 33.8f + t * t * 42.2f);
				}
				for (int i = 1; i <= 11; i++) {
					float const t = i / 12.0f;
					float const u = 1.0f - t;
					shield.push_back(u * u * 24.0f + 2.0f * u * t * 10.0f + t * t * 9.5f);
					shield.push_back(u * u * 42.2f + 2.0f * u * t * 33.8f + t * t * 19.5f);
				}
				shield.push_back(9.5f); shield.push_back(9.6f);
				for (int i = 1; i < 8; i++) {
					float const t = i / 8.0f;
					float const s = 1.0f - t;
					shield.push_back(24.0f - 14.5f * s);
					shield.push_back(6.0f + 3.6f * s * s);
				}
			}
			return Pillow_Sd_Poly(x, y, shield.data(), (int)(shield.size() / 2)) - 0.35f;
		}
		case 2: {
			// Sculpted standing soldier silhouette using rounded torso and capsule limbs.
			float const dx = x - 24.0f, dy = y - 10.6f;
			float const d_head = std::sqrt(dx * dx + dy * dy) - 4.65f;
			float const d_torso = Pillow_Sd_Round_Box(x, y, 24.0f, 22.8f, 5.7f, 6.3f, 2.3f);
			float const d_shld = Pillow_Sd_Capsule(x, y, 15.6f, 19.2f, 32.4f, 19.2f, 2.15f);
			float const d_arm_l = Pillow_Sd_Capsule(x, y, 13.7f, 19.9f, 13.4f, 28.9f, 2.05f);
			float const d_arm_r = Pillow_Sd_Capsule(x, y, 34.3f, 19.9f, 34.6f, 28.9f, 2.05f);
			float const d_leg_l = Pillow_Sd_Capsule(x, y, 20.5f, 28.8f, 20.3f, 39.8f, 2.35f);
			float const d_leg_r = Pillow_Sd_Capsule(x, y, 27.5f, 28.8f, 27.7f, 39.8f, 2.35f);
			float d = Pillow_Sdf_Smooth_Union(d_torso, d_shld, 1.1f);
			d = Pillow_Sdf_Smooth_Union(d, std::min(d_arm_l, d_arm_r), 0.75f);
			d = Pillow_Sdf_Smooth_Union(d, std::min(d_leg_l, d_leg_r), 0.9f);
			return std::min(d, d_head);
		}
		case 4: {
			// Sculpted terrain ridge and foreground terrace silhouette for the Ground tab.
			static float const ridge[] = {
				4.5f, 38.0f, 15.0f, 17.5f, 22.0f, 25.5f, 30.5f, 12.5f, 43.5f, 38.0f
			};
			float const d_ridge = Pillow_Sd_Poly(x, y, ridge, 5) - 0.55f;
			float const d_base = Pillow_Sd_Round_Box(x, y, 24.0f, 38.2f, 19.8f, 2.6f, 1.1f);
			return Pillow_Sdf_Smooth_Union(d_ridge, d_base, 0.5f);
		}
		case 5: {
			// Sculpted pine tree silhouette for the Features tab (trees, Tiberium, walls, overlays, smudges, starts).
			static float const tier1[] = {24.0f, 5.2f, 33.8f, 18.0f, 14.2f, 18.0f};
			static float const tier2[] = {24.0f, 13.5f, 37.6f, 27.6f, 10.4f, 27.6f};
			static float const tier3[] = {24.0f, 22.0f, 40.5f, 35.8f,  7.5f, 35.8f};
			float const d1 = Pillow_Sd_Poly(x, y, tier1, 3) - 0.65f;
			float const d2 = Pillow_Sd_Poly(x, y, tier2, 3) - 0.65f;
			float const d3 = Pillow_Sd_Poly(x, y, tier3, 3) - 0.65f;
			float const d_trunk = Pillow_Sd_Round_Box(x, y, 24.0f, 39.2f, 3.2f, 4.2f, 0.8f);
			float d = Pillow_Sdf_Smooth_Union(d1, d2, 0.6f);
			d = Pillow_Sdf_Smooth_Union(d, d3, 0.6f);
			return Pillow_Sdf_Smooth_Union(d, d_trunk, 0.4f);
		}
		default: {
			// Side-profile tank silhouette with filleted turret, rounded-end barrel, and sloped track lozenge.
			static float const turret[] = {
				13.2f, 21.8f, 16.4f, 14.0f, 27.8f, 14.0f, 31.5f, 17.6f, 31.5f, 21.8f
			};
			static float const hull[] = {
				6.2f, 29.8f, 10.8f, 22.9f, 36.2f, 22.9f, 41.0f, 29.8f, 36.4f, 37.6f, 10.4f, 37.6f
			};
			float const d_turret = Pillow_Sd_Poly(x, y, turret, 5) - 0.50f;
			float const d_barrel = Pillow_Sd_Capsule(x, y, 29.6f, 16.6f, 43.0f, 16.6f, 1.50f);
			float const d_hull = Pillow_Sd_Poly(x, y, hull, 6) - 0.65f;
			return Pillow_Sdf_Smooth_Union(d_hull, std::min(d_turret, d_barrel), 0.35f);
		}
	}
}

void Draw_Pillow_Tab_Icon(ShellCanvasClass & canvas, int tab, float x, float y, float size_du, bool active, bool hover, bool flash, FieldHudTokens const & tk)
{
	float scale = 1.0f, offx = 0.0f, offy = 0.0f;
	canvas.Get_Transform(scale, offx, offy);
	int const inner = std::max(16, (int)std::lround(size_du * scale));
	int const pad = std::max(8, (int)std::ceil(inner * 0.28f));
	int const w = inner + pad * 2;
	int const h = inner + pad * 2;
	unsigned const state = (active ? 1u : 0u) | (hover ? 2u : 0u) | (flash ? 4u : 0u);
	struct PillowKey {
		int Tab, Inner;
		unsigned State, ActiveCol, LitCol, AccentCol;
		bool operator<(PillowKey const & o) const {
			if (Tab != o.Tab) return Tab < o.Tab;
			if (Inner != o.Inner) return Inner < o.Inner;
			if (State != o.State) return State < o.State;
			if (ActiveCol != o.ActiveCol) return ActiveCol < o.ActiveCol;
			if (LitCol != o.LitCol) return LitCol < o.LitCol;
			return AccentCol < o.AccentCol;
		}
	};
	static std::map<PillowKey, std::vector<uint32_t>> _pillow_cache;
	if (_pillow_cache.size() > 64) {
		_pillow_cache.clear();
	}
	PillowKey const key{ tab, inner, state, tk.Active, tk.Lit, tk.Accent };
	auto it = _pillow_cache.find(key);
	if (it == _pillow_cache.end()) {
		int const ss = (inner < 40) ? 4 : 2;
		int const w4 = w * ss;
		int const h4 = h * ss;
		int const inner4 = inner * ss;
		int const pad4 = pad * ss;
		float const step4 = 48.0f / (float)inner4;
		float const aa4 = step4 * 1.15f;
		size_t const n4 = (size_t)w4 * h4;

		std::vector<float> sdf(n4, 0.0f);
		std::vector<float> cov4(n4, 0.0f);
		std::vector<float> h_raw(n4, 0.0f);
		for (int py = 0; py < h4; py++) {
			float const fy = ((float)py + 0.5f - (float)pad4) * step4;
			size_t const row = (size_t)py * w4;
			for (int px = 0; px < w4; px++) {
				float const fx = ((float)px + 0.5f - (float)pad4) * step4;
				float const d = Pillow_Tab_Sdf(tab, fx, fy);
				sdf[row + px] = d;
				float const c = std::clamp(0.5f - d / aa4, 0.0f, 1.0f);
				cov4[row + px] = c;
				float const d_in = std::max(0.0f, -d);
				h_raw[row + px] = c * ((1.0f - std::exp(-d_in / 5.2f)) + d_in * 0.08f);
			}
		}

		// Gentle 3-pass smoothing on the supersampled grid softens medial-axis ridges with zero stair-stepping.
		std::vector<float> height;
		int const smooth_r = std::max(2, (int)std::lround(((float)inner4 / 48.0f) * 0.85f));
		Pillow_Blur_Smooth(h_raw, height, w4, h4, smooth_r);

		float const lx0 = -0.45f, ly0 = -0.78f, lz0 = 0.44f;
		float const llen = std::sqrt(lx0 * lx0 + ly0 * ly0 + lz0 * lz0);
		float const lx = lx0 / llen, ly = ly0 / llen, lz = lz0 / llen;
		float const inv_2step = 1.0f / (2.0f * step4);

		auto chan = [](unsigned rgb, int shift) { return (float)((rgb >> shift) & 0xFFu); };
		auto premul = [](float r, float g, float b, float a) -> uint32_t {
			a = std::clamp(a, 0.0f, 1.0f);
			unsigned const ai = (unsigned)std::lround(a * 255.0f);
			unsigned const ri = (unsigned)std::lround(std::clamp(r, 0.0f, 255.0f) * a);
			unsigned const gi = (unsigned)std::lround(std::clamp(g, 0.0f, 255.0f) * a);
			unsigned const bi = (unsigned)std::lround(std::clamp(b, 0.0f, 255.0f) * a);
			return (ai << 24) | (ri << 16) | (gi << 8) | bi;
		};
		auto over_pm = [](float & dr, float & dg, float & db, float & da, float sr, float sg, float sb, float sa) {
			sa = std::clamp(sa, 0.0f, 1.0f);
			if (sa <= 0.0f) return;
			float const inv = 1.0f - sa;
			dr = sr * sa + dr * inv;
			dg = sg * sa + dg * inv;
			db = sb * sa + db * inv;
			da = sa + da * inv;
		};

		float const inv_ss2 = 1.0f / (float)(ss * ss);
		std::vector<uint32_t> pixels((size_t)w * h, 0u);
		unsigned const mid_col = Blend_Rgb(tk.Active, tk.Lit, 0.58f);
		unsigned const hot_col = Blend_Rgb(tk.Lit, 0xFFFFFFu, 0.55f);

		for (int py = 0; py < h; py++) {
			for (int px = 0; px < w; px++) {
				float ar = 0.0f, ag = 0.0f, ab = 0.0f, aa = 0.0f;
				int const base_y = py * ss;
				int const base_x = px * ss;
				for (int sy = 0; sy < ss; sy++) {
					int const y4 = std::clamp(base_y + sy, 1, h4 - 2);
					size_t const r4 = (size_t)y4 * w4;
					for (int sx = 0; sx < ss; sx++) {
						int const x4 = std::clamp(base_x + sx, 1, w4 - 2);
						size_t const i = r4 + x4;
						float const d = sdf[i];
						float const c = cov4[i];
						float const hv = height[i];
						float const gx = (height[i + 1] - height[i - 1]) * inv_2step;
						float const gy = (height[i + w4] - height[i - w4]) * inv_2step;
						float const dgx = (sdf[i + 1] - sdf[i - 1]) * inv_2step;
						float const dgy = (sdf[i + w4] - sdf[i - w4]) * inv_2step;
						float const dglen = std::max(1e-4f, std::sqrt(dgx * dgx + dgy * dgy));
						float const onx = dgx / dglen;
						float const ony = dgy / dglen;

						float dr = 0.0f, dg = 0.0f, db = 0.0f, da = 0.0f;
						if (!active) {
							// Recessed dark socket ring and lower-right drop shadow so the icon separates cleanly from dark steel keycaps.
							if (c < 1.0f && d < 12.0f) {
								float const out_d = std::max(0.0f, d);
								float const ring = (1.0f - c) * std::exp(-(out_d * out_d) / (2.0f * 1.45f * 1.45f)) * 0.76f;
								over_pm(dr, dg, db, da, 3.0f, 4.0f, 5.0f, ring);
								float const ldot = std::clamp(onx * lx + ony * ly, -1.0f, 1.0f);
								if (ldot < 0.0f) {
									float const drop = (1.0f - c) * std::exp(-out_d / 2.6f) * (-ldot) * 0.52f;
									over_pm(dr, dg, db, da, 2.0f, 3.0f, 4.0f, drop);
								}
							}
							if (flash && c < 1.0f && d < 14.0f) {
								float const halo = (1.0f - c) * std::exp(-std::max(0.0f, d) / 5.2f) * 0.48f;
								over_pm(dr, dg, db, da, chan(tk.Accent, 16), chan(tk.Accent, 8), chan(tk.Accent, 0), halo);
							}
							// Smooth convex satin-pewter metallic dome for readable contrast on all faction keycaps.
							if (c > 0.004f) {
								float const bevel = 2.25f;
								float const nx = -gx * bevel, ny = -gy * bevel, nz = 0.68f;
								float const nlen = std::sqrt(nx * nx + ny * ny + nz * nz);
								float const ndotl = std::clamp((nx * lx + ny * ly + nz * lz) / nlen, -1.0f, 1.0f);
								float const norm_h = std::clamp(hv / 1.40f, 0.0f, 1.0f);
								float const t_mid = std::pow(norm_h, 0.72f);
								float const r0 = hover ? 140.0f : 106.0f, r1 = hover ? 204.0f : 164.0f;
								float const g0 = hover ? 148.0f : 114.0f, g1 = hover ? 212.0f : 172.0f;
								float const b0 = hover ? 152.0f : 118.0f, b1 = hover ? 216.0f : 176.0f;
								float r = r0 + (r1 - r0) * t_mid;
								float g = g0 + (g1 - g0) * t_mid;
								float b = b0 + (b1 - b0) * t_mid;
								if (flash) {
									float const fk = 0.28f + 0.18f * norm_h;
									r = r * (1.0f - fk) + chan(tk.Accent, 16) * fk;
									g = g * (1.0f - fk) + chan(tk.Accent, 8) * fk;
									b = b * (1.0f - fk) + chan(tk.Accent, 0) * fk;
								}
								float const shade = 0.76f + 0.30f * ndotl;
								r *= shade; g *= shade; b *= shade;
								float const spec = std::pow(std::max(0.0f, ndotl), 3.2f) * (hover ? 0.32f : 0.24f);
								r = r * (1.0f - spec) + 255.0f * spec;
								g = g * (1.0f - spec) + 255.0f * spec;
								b = b * (1.0f - spec) + 255.0f * spec;
								float const d_in = std::max(0.0f, -d);
								float const hairline = (1.0f - std::clamp(d_in / 0.9f, 0.0f, 1.0f)) * 0.24f;
								r *= (1.0f - hairline);
								g *= (1.0f - hairline);
								b *= (1.0f - hairline);
								over_pm(dr, dg, db, da, r, g, b, c);
							}
						} else {
							// Selected: soft faction glow halo + dark recessed bezel ring.
							if (c < 1.0f && d < 16.0f) {
								float const out_d = std::max(0.0f, d);
								float const glow_a = (1.0f - c) * std::exp(-out_d / 5.5f) * 0.56f;
								over_pm(dr, dg, db, da, chan(tk.Active, 16), chan(tk.Active, 8), chan(tk.Active, 0), glow_a);
								float const ring = (1.0f - c) * std::exp(-(out_d * out_d) / (2.0f * 0.95f * 0.95f)) * 0.68f;
								over_pm(dr, dg, db, da, 3.0f, 4.0f, 5.0f, ring);
							}
							// Smooth convex glowing pillow dome preserving rich faction tint and 3D shading.
							if (c > 0.004f) {
								float const bevel = 2.15f;
								float const nx = -gx * bevel, ny = -gy * bevel, nz = 0.62f;
								float const nlen = std::sqrt(nx * nx + ny * ny + nz * nz);
								float const ndotl = std::clamp((nx * lx + ny * ly + nz * lz) / nlen, 0.0f, 1.0f);
								float const norm_h = std::clamp(hv / 1.40f, 0.0f, 1.0f);
								float const t_mid = std::pow(norm_h, 0.75f);
								float r = chan(tk.Active, 16) * (1.0f - t_mid) + chan(mid_col, 16) * t_mid;
								float g = chan(tk.Active, 8) * (1.0f - t_mid) + chan(mid_col, 8) * t_mid;
								float b = chan(tk.Active, 0) * (1.0f - t_mid) + chan(mid_col, 0) * t_mid;
								float const core = std::pow(norm_h, 1.85f) * 0.48f;
								r = r * (1.0f - core) + chan(hot_col, 16) * core;
								g = g * (1.0f - core) + chan(hot_col, 8) * core;
								b = b * (1.0f - core) + chan(hot_col, 0) * core;
								float const shade = 0.82f + 0.24f * ndotl;
								r *= shade; g *= shade; b *= shade;
								float const spec = std::pow(ndotl, 3.6f) * 0.30f;
								r = r * (1.0f - spec) + 255.0f * spec;
								g = g * (1.0f - spec) + 255.0f * spec;
								b = b * (1.0f - spec) + 255.0f * spec;
								float const d_in = std::max(0.0f, -d);
								float const hairline = (1.0f - std::clamp(d_in / 1.0f, 0.0f, 1.0f)) * 0.34f;
								r *= (1.0f - hairline);
								g *= (1.0f - hairline);
								b *= (1.0f - hairline);
								over_pm(dr, dg, db, da, r, g, b, c);
							}
						}
						ar += dr; ag += dg; ab += db; aa += da;
					}
				}
				ar *= inv_ss2; ag *= inv_ss2; ab *= inv_ss2; aa *= inv_ss2;
				if (aa > 0.002f) {
					pixels[(size_t)py * w + px] = premul(ar / aa, ag / aa, ab / aa, aa);
				}
			}
		}
		it = _pillow_cache.emplace(key, std::move(pixels)).first;
	}
	int const dst_x = (int)std::lround(offx + x * scale) - pad;
	int const dst_y = (int)std::lround(offy + y * scale) - pad;
	canvas.Draw_Premultiplied(it->second.data(), w, h, dst_x, dst_y);
}


/// <summary>
/// Paints a folder tab: the plate, its lit and hover looks and its key. What stands on the plate is drawn by `face`,
/// which is given the plate's top and height.
/// </summary>
template<typename Face>
void Paint_Tab_Plate(HudPieceStruct const & piece, int slot, bool active, bool flash, bool ready, bool hover, std::string const & chip, Face face)
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	_Canvas->Tile_Image("HUD_METAL_GRAIN.PNG", piece.X, piece.Y, piece.W, piece.H, 384.0f, 384.0f, 180);
	float const rise = active ? 3.0f : std::min(11.0f, piece.H * 11.0f / 82.0f);
	float const bot_pad = active ? 0.0f : 3.0f;
	float const right = piece.X + piece.W;
	float const ty = piece.Y + rise;
	float const th = piece.H - rise - bot_pad;
	Draw_Keycap_Slice(*_Canvas, tk.Atlas, slot, piece.X, ty, piece.W, th, true, 255);
	if (active) {
		float const glow = std::min({HUD_TAB_ICON, piece.W, th});
		_Canvas->Fill_Linear_Gradient(piece.X, ty, piece.W, th, tk.Active, 92, tk.Drawer, 232, true, 1.0f);
		_Canvas->Fill_Radial_Gradient(piece.X + piece.W * 0.5f, ty + th * 0.5f, glow * 0.95f, glow * 0.85f, tk.Active, 78, 28, 0.55f, 0);
	} else {
		_Canvas->Fill_Linear_Gradient(piece.X, ty, piece.W, th, 0x090909u, 36, 0x0D0D0Du, 184, true, 1.0f);
		if (hover || flash) {
			_Canvas->Fill(piece.X, ty, piece.W, th, 0xFFFFFFu, flash ? 34 : 20);
		}
		if (hover && !flash) {
			_Canvas->Frame(piece.X, ty, piece.W, th, 2.0f, Hud_Hover_Outline_Color());
		}
		_Canvas->Fill(piece.X, piece.Y + piece.H - 2.0f, piece.W, 2.0f, 0xB0AAA5u, 76);
	}
	// Clean 45-degree upper-right chamfer cut matching FieldHUD folder shoulder (7u).
	float const cut[] = {right - 7.0f, ty, right, ty, right, ty + 7.0f};
	_Canvas->Polygon_Any(cut, 3, 0x080909u);
	if (active) {
		// Miter active top bar seamlessly into the 45-degree corner chamfer.
		float const lit_bar[] = {piece.X, ty, right - 7.0f, ty, right - 4.0f, ty + 3.0f, piece.X, ty + 3.0f};
		float const act_bar[] = {piece.X, ty + 3.0f, right - 4.0f, ty + 3.0f, right, ty + 7.0f, piece.X, ty + 7.0f};
		_Canvas->Polygon_Any(lit_bar, 4, tk.Lit);
		_Canvas->Polygon_Any(act_bar, 4, tk.Active, 210);
	}
	face(ty, th);
	float const shoulder[] = {piece.X, ty + 0.6f, right - 7.0f, ty + 0.6f, right - 0.6f, ty + 7.0f};
	_Canvas->Polyline(shoulder, 3, 1.2f, active ? tk.Lit : 0x8A918Eu, active ? 225 : 85);
	_Canvas->Line(right - 0.6f, ty + 7.0f, right - 0.6f, piece.Y + piece.H, 1.2f, 0x050607u, 180);
	if (ready || flash) {
		// Amber working/ready indicator dot at lower-right corner.
		_Canvas->Ellipse(right - 12.0f, piece.Y + piece.H - (active ? 14.0f : 16.0f), 6.5f, 6.5f, 0xECB463u, 90);
		_Canvas->Ellipse(right - 12.0f, piece.Y + piece.H - (active ? 14.0f : 16.0f), 4.0f, 4.0f, ready ? tk.Lit : 0xECB463u);
	}
	if (!chip.empty() && chip.size() <= 4) {
		float chipw = std::max(26.0f, _Canvas->Measure(chip.c_str(), SHELL_FONT_HUD_NUM, 16.0f) + 10.0f);
		_Canvas->Fill(piece.X + 6.0f, ty + 6.0f, chipw, 22.0f, 0x050607u, 200);
		_Canvas->Text(piece.X + 6.0f + chipw * 0.5f, ty + 7.5f, chip.c_str(), SHELL_FONT_HUD_NUM, 16.0f, active ? tk.Lit : 0xECEEF0u, SHELL_ALIGN_CENTER);
	}
}


void Paint_Tab(HudPieceStruct & piece, int tab, bool active, bool flash, bool ready, bool hover, bool closed = false)
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	std::string const chip = (Options.ShowKeyHints && _TabCommands[tab] != NULL) ? Command_Key(Find_Command(_TabCommands[tab])) : std::string();
	float top = piece.Y;
	float height = piece.H;
	Begin_Piece(piece, 0x080909u);
	Paint_Tab_Plate(piece, tab, active, flash, ready, hover, chip, [&](float ty, float th) {
		float const icon_sz = std::min(HUD_TAB_ICON, std::min(piece.W - 8.0f, th - 8.0f));
		Draw_Pillow_Tab_Icon(*_Canvas, tab, piece.X + (piece.W - icon_sz) / 2.0f, ty + (th - icon_sz) / 2.0f, icon_sz, active, hover, flash, tk);
		top = ty;
		height = th;
	});
	if (closed) {
		_Canvas->Fill(piece.X, top, piece.W, height, 0x0A0B0Au, 170);
	}
	End_Piece(piece);
}


/// <summary>
/// A tab with a word on it: what a spectator's list or comparison shows.
/// </summary>
void Paint_Word_Tab(HudPieceStruct & piece, int slot, char const * word, std::string const & chip, bool active, bool hover)
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	Begin_Piece(piece, 0x080909u);
	Paint_Tab_Plate(piece, slot, active, false, false, hover, chip, [&](float ty, float th) {
		float const size = Fit_Size(*_Canvas, word, SHELL_FONT_HUD_LABEL, 22.0f, 14.0f, piece.W - 12.0f);
		unsigned const ink = active ? tk.Lit : (hover ? 0xF3F5EDu : 0xD0D3CCu);
		_Canvas->Text(piece.X + piece.W * 0.5f, ty + (th - size) * 0.5f + (chip.empty() ? 0.0f : 6.0f), word, SHELL_FONT_HUD_LABEL, size, ink, SHELL_ALIGN_CENTER);
	});
	End_Piece(piece);
}


void Draw_Drawer_Slice(ShellCanvasClass & canvas, FieldHudTokens const & tk, float x, float y, float w, float h)
{
	canvas.Fill(x, y, w, h, 0x0A0B0Au, 255);
	canvas.Tile_Image("HUD_METAL_GRAIN.PNG", x, y, w, h, 384.0f, 384.0f, 255);
	float const dy0 = 730.0f, dsplit = 870.0f, dy1 = 2006.0f;
	if (y < dsplit) {
		float const sy0 = std::max(y, dy0);
		float const sy1 = std::min(y + h, dsplit);
		float const t0 = (sy0 - dy0) / (dsplit - dy0);
		float const t1 = (sy1 - dy0) / (dsplit - dy0);
		canvas.Fill_Linear_Gradient(x, sy0, w, std::max(1.0f, sy1 - sy0), Blend_Rgb(tk.Drawer, 0x090B0Bu, t0), (int)std::lround(215 + (145 - 215) * t0), Blend_Rgb(tk.Drawer, 0x090B0Bu, t1), (int)std::lround(215 + (145 - 215) * t1), true, 1.0f);
	}
	if (y + h > dsplit) {
		float const sy0 = std::max(y, dsplit);
		float const sy1 = std::min(y + h, dy1);
		float const t0 = std::clamp((sy0 - dsplit) / (dy1 - dsplit), 0.0f, 1.0f);
		float const t1 = std::clamp((sy1 - dsplit) / (dy1 - dsplit), 0.0f, 1.0f);
		canvas.Fill_Linear_Gradient(x, sy0, w, std::max(1.0f, sy1 - sy0), Blend_Rgb(0x090B0Bu, 0x111413u, t0), (int)std::lround(145 + (120 - 145) * t0), Blend_Rgb(0x090B0Bu, 0x111413u, t1), (int)std::lround(145 + (120 - 145) * t1), true, 1.0f);
	}
}

void Paint_Card_Cameo_Overlays(ShellCanvasClass & canvas, HudPieceStruct const & piece, HudCardStruct const & card,
	FieldHudTokens const & tk, float cameoleft, float cameotop, float cameow, float cameoh, float cameobottom,
	bool off, bool progress, int percent, bool hover, int pulse, int slot)
{
	if (progress) {
		canvas.Sync();
		float const built = cameow * percent / 100.0f;
		if (built > 0.0f) {
			canvas.Fill(cameoleft, cameotop, built, cameoh, tk.Active, card.State == CARD_HOLD ? 28 : 56);
		}
		if (built < cameow) {
			canvas.Fill(cameoleft + built, cameotop, cameow - built, cameoh, 0x020405u, card.State == CARD_HOLD ? 168 : 120);
		}
		canvas.Fill_Radial_Gradient(cameoleft + cameow * 0.5f, cameotop + cameoh * 0.46f, cameow * 0.56f, cameoh * 0.48f, 0x020406u, 170, 105, 0.55f, 0);
	}

	// Dark bottom scrim on cameo for clean left-aligned caption legibility.
	canvas.Fill_Linear_Gradient(piece.X, cameobottom - 18.0f, piece.W, 18.0f, 0x000000u, 0, 0x000000u, 150, true, 1.0f);

	// Top-right queue count in Barlow Semi Condensed SemiBold (--lit).
	char text[32];
	if (card.Count > 0) {
		snprintf(text, sizeof(text), "x%d", card.Count);
		float const cw = canvas.Measure(text, SHELL_FONT_HUD_LABEL, 16.0f) + 8.0f;
		bool const wide = card.Count >= 100;
		bool const status = !progress && card.State != CARD_READY && card.Badge[0] && !strchr(card.Badge, '%');
		float const right = wide ? cameoleft + cameow - 3.0f : piece.X + piece.W - 2.0f;
		float const top = wide ? (status ? piece.Y + 24.0f : cameotop + 1.0f) : piece.Y + 2.0f;
		canvas.Fill(right - cw, top, cw, 20.0f, 0x050708u, 210);
		canvas.Text(right - 4.0f, top + 1.0f, text, SHELL_FONT_HUD_LABEL, 16.0f, tk.Lit, SHELL_ALIGN_RIGHT);
	}

	// Centered large build counter / READY overlay.
	float const cx = cameoleft + cameow * 0.5f;
	if (card.State == CARD_READY) {
		float const pill_h = 28.0f;
		float const pill_y = cameotop + (cameoh - pill_h) * 0.5f;
		canvas.Fill(cameoleft + 4.0f, pill_y, cameow - 8.0f, pill_h, 0x040607u, 215);
		canvas.Text(cx, pill_y + 2.5f, "READY", SHELL_FONT_HUD_LABEL, 21.0f, (pulse >= 3) ? SHELL_WHITE : tk.Accent, SHELL_ALIGN_CENTER, 0.06f);
	} else if (progress) {
		if (card.State == CARD_CHARGING && card.Badge[0] != '\0') {
			float const sz = Fit_Size(canvas, card.Badge, SHELL_FONT_HUD_NUM, 32.0f, 19.0f, cameow - 12.0f);
			float const ny = cameotop + (cameoh - 6.0f - sz) * 0.5f;
			canvas.Fill_Radial_Gradient(cx, ny + sz * 0.5f, cameow * 0.42f, sz * 0.9f, tk.Accent, 72, 24, 0.5f, 0);
			canvas.Text(cx + 1.5f, ny + 2.0f, card.Badge, SHELL_FONT_HUD_NUM, sz, 0x000000u, SHELL_ALIGN_CENTER, 0.0f, 230);
			canvas.Text(cx, ny, card.Badge, SHELL_FONT_HUD_NUM, sz, tk.Accent, SHELL_ALIGN_CENTER);
		} else {
			sprintf(text, "%d%%", percent);
			float const sz = Fit_Size(canvas, text, SHELL_FONT_HUD_NUM, 36.0f, 24.0f, cameow - 12.0f);
			bool const hold = (card.State == CARD_HOLD);
			float const ny = cameotop + (cameoh - (hold ? 15.0f : 6.0f) - sz) * 0.5f;
			canvas.Fill_Radial_Gradient(cx, ny + sz * 0.5f, cameow * 0.44f, sz * 0.9f, hold ? tk.Accent : tk.Active, 72, 24, 0.5f, 0);
			Number(canvas, cx + 1.5f, ny + 2.0f, text, SHELL_FONT_HUD_NUM, sz, 0x000000u, SHELL_ALIGN_CENTER, 230);
			Number(canvas, cx, ny, text, SHELL_FONT_HUD_NUM, sz, hold ? tk.Accent : tk.Lit, SHELL_ALIGN_CENTER);
			if (hold) {
				canvas.Text(cx + 1.0f, ny + sz + 3.0f, "HOLD", SHELL_FONT_HUD_LABEL, 13.0f, 0x000000u, SHELL_ALIGN_CENTER, 0.08f, 220);
				canvas.Text(cx, ny + sz + 2.0f, "HOLD", SHELL_FONT_HUD_LABEL, 13.0f, tk.Accent, SHELL_ALIGN_CENTER, 0.08f);
			}
		}
	} else if (card.Badge[0] && !strchr(card.Badge, '%')) {
		unsigned const badgeink = (card.State == CARD_CHARGING) ? tk.Accent : tk.Dim;
		float const rank_shift = (card.Rank > 0) ? (std::clamp(cameoh * 0.28f, 18.0f, 34.0f) + 6.0f) : 0.0f;
		float const bsz = Fit_Size(canvas, card.Badge, SHELL_FONT_HUD_LABEL, 15.0f, 12.0f, std::max(24.0f, piece.W - 18.0f - rank_shift), 0.04f);
		float const bw = canvas.Measure(card.Badge, SHELL_FONT_HUD_LABEL, bsz, 0.04f) + 10.0f;
		float const rim = (card.State == CARD_HELD) ? 6.0f : 0.0f;		// The frame around it would cut the letters.
		canvas.Fill(piece.X + 2.0f + rank_shift, piece.Y + 2.0f, bw, 20.0f + rim, 0x050708u, 215);
		canvas.Text(piece.X + 7.0f + rank_shift, piece.Y + 3.0f + rim, card.Badge, SHELL_FONT_HUD_LABEL, bsz, badgeink, SHELL_ALIGN_LEFT, 0.04f);
	}
	if (card.Rank > 0) {
		Draw_Cameo_Rank(canvas, card.Rank, cameoleft, cameotop, cameow, cameoh, false, off && !progress);
	}
	if (card.State == CARD_READY) {
		canvas.Frame(piece.X, piece.Y, piece.W, piece.H, 2.5f, (pulse >= 3) ? SHELL_WHITE : tk.Accent);
	} else if (card.State == CARD_HELD) {
		canvas.Frame(piece.X, piece.Y, piece.W, piece.H, 3.0f, tk.Accent);
	} else if (hover && !off) {
		canvas.Frame(piece.X, piece.Y, piece.W, piece.H, 1.5f, Hud_Hover_Outline_Color());
	}
	if (Options.ShowKeyHints && slot >= 0 && slot < HUD_CARDS && _GridChip[slot][0] != '\0' && !off) {
		float const hint = 18.0f;
		float const lift = (card.SubId[0] != '\0') ? 10.0f : 0.0f;
		canvas.Fill(piece.X + 3.0f, cameobottom - hint - 4.0f - lift, hint, hint, 0x050708u, 210);
		canvas.Text(piece.X + 3.0f + hint * 0.5f, cameobottom - hint - 3.0f - lift, _GridChip[slot], SHELL_FONT_HUD_NUM, 13.0f, 0xF3F5EDu, SHELL_ALIGN_CENTER);
	}
}


// The map editor offers units the player may never have seen in a sidebar, so there every card has its name.
bool Cards_Have_Names(void)
{
	return(Map.IsCameoText || _LaidPalette);
}


void Paint_Card_Body(HudPieceStruct const & piece, HudCardStruct const & card, bool hover, int pulse, int slot, bool allow_gpu_anim)
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	if (card.State == CARD_EMPTY) {
		if (slot >= 0 && slot < HUD_CARDS) {
			GpuShell_Clear_Hud_Cameo_Slot(slot);
		}
		_Canvas->Set_Transform(_Scale, 0.0f, 0.0f);
		_Canvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
		Draw_Drawer_Slice(*_Canvas, tk, piece.X, piece.Y, piece.W, piece.H);
		return;
	}

	bool const off = (card.State == CARD_LOCK || card.State == CARD_BUSY);
	_Canvas->Set_Transform(_Scale, 0.0f, 0.0f);
	_Canvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	Draw_Drawer_Slice(*_Canvas, tk, piece.X, piece.Y, piece.W, piece.H);
	_Canvas->Fill(piece.X, piece.Y, piece.W, piece.H, 0x060809u, off ? 165 : 95);

	Rect device = Piece_Rect(piece);
	HudCameoStruct const * cameo = Fetch_Cameo(card.Stem, card.Cameo);
	bool const progress = (card.State == CARD_BUILDING || card.State == CARD_HOLD || card.State == CARD_CHARGING);
	int percent = 0;
	if (card.State == CARD_READY) {
		percent = 100;
	} else if (progress) {
		percent = std::clamp(card.Stage * 100 / FactoryClass::STEP_COUNT, 0, 100);
	}

	float const cameow = std::max(1.0f, piece.W - 2.0f);
	float const cameoh = floorf(cameow * 0.75f + 0.5f);
	int const dx = device.X + (int)floorf((device.Width - cameow * _Scale) * 0.5f);
	int const dy = device.Y + (int)floorf(HUD_CARD_TOP * _Scale + 0.5f);
	float const cameoleft = dx / _Scale;
	float const cameotop = dy / _Scale;
	float const cameobottom = cameotop + cameoh;
	float const texttop = cameobottom + 2.0f;
	int const cw_px = std::max(1, (int)lroundf(cameow * _Scale));
	int const ch_px = std::max(1, (int)lroundf(cameoh * _Scale));
	if (cameo != nullptr) {
		bool const dimmed = (off && !progress) || (card.State == CARD_HOLD);
		Draw_Cameo(*_Canvas, *cameo, dimmed, cameoleft, cameotop, cameow, cameoh);
	}

	Paint_Card_Cameo_Overlays(*_Canvas, piece, card, tk, cameoleft, cameotop, cameow, cameoh, cameobottom, off, progress, percent, hover, pulse, slot);

	// Left-aligned 1-line unit name in Barlow Semi Condensed SemiBold (plus small ID underneath for look-alike entries only).
	unsigned const ink = off ? tk.Dim : 0xF3F5EDu;
	if (Cards_Have_Names()) {
		ShellCanvasClass & canvas = *_Canvas;
		bool const lowres = _Height < HUD_SMALL_LINES;
		if (card.SubId[0] != '\0') {
			canvas.Fill_Linear_Gradient(piece.X + 1.0f, cameobottom - 18.0f, piece.W - 2.0f, 18.0f, 0x050708u, 0, 0x050708u, 225, true, 1.0f);
			canvas.Fill(piece.X + 1.0f, cameobottom, piece.W - 2.0f, std::max(1.0f, piece.Y + piece.H - cameobottom - 1.0f), 0x050708u, 225);
			float const inner = piece.W - 10.0f;
			float const nsz = 15.0f;
			std::string const shown = Cameo_Title(canvas, card.Name, SHELL_FONT_HUD_LABEL, nsz, inner);
			float const isz = Fit_Size(canvas, card.SubId, SHELL_FONT_HUD_NUM, 13.0f, 10.0f, inner);
			std::string const id_shown = Ellipsis(canvas, card.SubId, SHELL_FONT_HUD_NUM, isz, inner);
			canvas.Set_Clip(piece.X + 4.0f, cameobottom - 14.0f, inner + 2.0f, piece.Y + piece.H - (cameobottom - 14.0f));
			canvas.Text(piece.X + 5.0f, cameobottom - 10.0f, shown.c_str(), SHELL_FONT_HUD_LABEL, nsz, ink, SHELL_ALIGN_LEFT);
			canvas.Text(piece.X + 5.0f, cameobottom + 9.0f, id_shown.c_str(), SHELL_FONT_HUD_NUM, isz, off ? tk.Dim : 0xA7ACB3u, SHELL_ALIGN_LEFT);
			canvas.Set_Clip(piece.X, piece.Y, piece.W, piece.H);
		} else {
			float const nsz = lowres ? 18.0f : 16.0f;
			float const margin = lowres ? 3.0f : 4.0f;
			float const room = piece.W - 2.0f * margin;
			std::string const shown = Cameo_Title(canvas, card.Name, SHELL_FONT_HUD_LABEL, nsz, room);
			canvas.Set_Clip(piece.X + margin, texttop - 2.0f, room, lowres ? 32.0f : 26.0f);
			canvas.Text(piece.X + margin, texttop + ((lowres ? 26.0f : 20.0f) - nsz) * 0.5f, shown.c_str(), SHELL_FONT_HUD_LABEL, nsz, ink, SHELL_ALIGN_LEFT);
			canvas.Set_Clip(piece.X, piece.Y, piece.W, piece.H);
		}
	}

	// Register GPU BC7/BC1 DDS animated cameo + cached premultiplied badge overlay for active cards.
	if (slot >= 0 && slot < HUD_CARDS) {
		bool const anim_eligible = allow_gpu_anim && card.SubId[0] == '\0'
			&& (!off && card.State != CARD_HOLD && card.Type != RTTI_NONE && GpuShell_Ready());
		std::string const anim_stem = anim_eligible ? Lookup_Cameo_Stem(card.Stem, card.Cameo) : std::string();
		if (anim_eligible && Ensure_Anim_Cameo_Loaded(anim_stem) && Ensure_Cameo_Overlay_Canvas(cw_px, ch_px)) {
			_CameoOvCanvas->Clear_Transparent();
			_CameoOvCanvas->Set_Transform(_Scale, -(float)dx, -(float)dy);
			_CameoOvCanvas->Set_Clip(cameoleft, cameotop, cameow, cameoh);
			Paint_Card_Cameo_Overlays(*_CameoOvCanvas, piece, card, tk, cameoleft, cameotop, cameow, cameoh, cameobottom, off, progress, percent, hover, pulse, slot);
			_CameoOvCanvas->Sync();
			GpuShell_Set_Hud_Cameo_Slot(slot, anim_stem.c_str(), SidebarRect.X + dx, dy, cw_px, ch_px,
				hover, _CameoOvCanvas->Get_Pixels(), _CameoOvCanvas->Get_Width(), cw_px, ch_px);
		} else {
			GpuShell_Clear_Hud_Cameo_Slot(slot);
		}
	}
}


void Paint_Card(HudPieceStruct & piece, HudCardStruct const & card, bool hover, int pulse)
{
	int const slot = (int)(&piece - &_Pieces[PIECE_CARD]);
	Paint_Card_Body(piece, card, hover, pulse, slot, true);
	End_Piece(piece);
}


void Paint_List_Row(HudPieceStruct const & piece, HudCardStruct const & card, bool hover)
{
	if (card.State == CARD_EMPTY || piece.W <= 0.0f || piece.H <= 0.0f) return;
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	ShellCanvasClass & canvas = *_Canvas;
	bool const off = (card.State == CARD_LOCK || card.State == CARD_BUSY);
	bool const held = (card.State == CARD_HELD);

	canvas.Set_Clip(piece.X, piece.Y - 2.0f, piece.W, piece.H + 2.0f);
	if (card.GroupBreak) {
		canvas.Fill(piece.X + 4.0f, piece.Y - 1.5f, piece.W - 8.0f, 1.5f, tk.Edge, 140);
	}
	canvas.Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	canvas.Fill(piece.X, piece.Y, piece.W, piece.H, 0x060809u, off ? 165 : 135);
	if (held) {
		canvas.Fill(piece.X, piece.Y, piece.W, piece.H, tk.Active, 52);
	} else if (hover && !off) {
		canvas.Fill(piece.X, piece.Y, piece.W, piece.H, 0xFFFFFFu, 18);
	}

	float const thumb_w = 48.0f;
	float const thumb_h = 36.0f;
	float const thumb_x = piece.X + 4.0f;
	float const thumb_y = piece.Y + floorf((piece.H - thumb_h) * 0.5f + 0.5f);
	canvas.Fill(thumb_x, thumb_y, thumb_w, thumb_h, 0x040607u, 220);
	if (HudCameoStruct const * cameo = Fetch_Cameo(card.Stem, card.Cameo)) {
		Draw_Cameo(canvas, *cameo, off, thumb_x, thumb_y, thumb_w, thumb_h);
	}
	canvas.Frame(thumb_x, thumb_y, thumb_w, thumb_h, 1.0f, 0x020304u, 200);

	float badge_reserve = 0.0f;
	if (held && card.Badge[0] != '\0') {
		float const bsz = 14.0f;
		float const bw = canvas.Measure(card.Badge, SHELL_FONT_HUD_LABEL, bsz, 0.04f) + 12.0f;
		float const bh = 22.0f;
		float const bx = piece.X + piece.W - bw - 6.0f;
		float const by = piece.Y + (piece.H - bh) * 0.5f;
		canvas.Fill(bx, by, bw, bh, 0x050708u, 220);
		canvas.Text(bx + 6.0f, by + 2.5f, card.Badge, SHELL_FONT_HUD_LABEL, bsz, tk.Accent, SHELL_ALIGN_LEFT, 0.04f);
		badge_reserve = bw + 10.0f;
	}

	float const tx = thumb_x + thumb_w + 10.0f;
	float const tr = piece.X + piece.W - 8.0f - badge_reserve;
	float const avail_w = std::max(24.0f, tr - tx);
	float const nsz = 21.0f;
	float const ny = piece.Y + (piece.H - nsz * 1.15f) * 0.5f;
	unsigned const ink = off ? tk.Dim : 0xF3F5EDu;

	if (card.SubId[0] != '\0') {
		float const isz = 15.0f;
		float const id_w = canvas.Measure(card.SubId, SHELL_FONT_HUD_NUM, isz);
		float const id_gap = 8.0f;
		float const name_budget = std::max(24.0f, avail_w - id_gap - id_w);
		std::string const shown = Cameo_Title(canvas, card.Name, SHELL_FONT_HUD_LABEL, nsz, name_budget);
		float const name_w = canvas.Measure(shown.c_str(), SHELL_FONT_HUD_LABEL, nsz);
		canvas.Text(tx, ny, shown.c_str(), SHELL_FONT_HUD_LABEL, nsz, ink, SHELL_ALIGN_LEFT);
		float const iy = piece.Y + (piece.H - isz * 1.15f) * 0.5f + 1.5f;
		canvas.Text(tx + name_w + id_gap, iy, card.SubId, SHELL_FONT_HUD_NUM, isz, off ? tk.Dim : 0x9CA4A1u, SHELL_ALIGN_LEFT);
	} else {
		std::string const shown = Cameo_Title(canvas, card.Name, SHELL_FONT_HUD_LABEL, nsz, avail_w);
		canvas.Text(tx, ny, shown.c_str(), SHELL_FONT_HUD_LABEL, nsz, ink, SHELL_ALIGN_LEFT);
	}

	if (held) {
		canvas.Frame(piece.X, piece.Y, piece.W, piece.H, 2.5f, tk.Accent);
	} else if (hover && !off) {
		canvas.Frame(piece.X, piece.Y, piece.W, piece.H, 1.5f, Hud_Hover_Outline_Color());
	} else {
		canvas.Fill(piece.X, piece.Y + piece.H - 1.0f, piece.W, 1.0f, 0xFFFFFFu, 18);
	}
}


void Paint_Search_Heading(float x, float y, float w, float h, int tab, bool is_open_tab)
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	ShellCanvasClass & canvas = *_Canvas;
	canvas.Set_Clip(x, y, w, h);
	canvas.Fill(x, y, w, h, 0x070A0Bu, 200);
	canvas.Fill(x, y + 3.0f, 3.0f, h - 6.0f, is_open_tab ? tk.Lit : tk.Edge, 220);
	canvas.Fill(x, y + h - 1.0f, w, 1.0f, tk.Edge, 90);
	char const * const label = (tab >= 0 && tab < HUD_TABS) ? _TabNames[tab] : "";
	float const sz = Fit_Size(canvas, label, SHELL_FONT_HUD_LABEL, 18.0f, 13.0f, w - 18.0f);
	canvas.Text(x + 10.0f, y + (h - sz * 1.15f) * 0.5f, label, SHELL_FONT_HUD_LABEL, sz, is_open_tab ? tk.Lit : tk.Dial, SHELL_ALIGN_LEFT);
}


void Paint_Editor_Grid(HudPieceStruct & grid, bool search_active, bool list_view, bool input_locked)
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	for (int slot = 0; slot < HUD_CARDS; ++slot) {
		GpuShell_Clear_Hud_Cameo_Slot(slot);
	}
	_Canvas->Set_Transform(_Scale, 0.0f, 0.0f);
	_Canvas->Set_Clip(grid.X, grid.Y, grid.W, grid.H);
	Draw_Drawer_Slice(*_Canvas, tk, grid.X, grid.Y, grid.W, grid.H);

	if (search_active) {
		std::vector<LivePlay::SearchHeadingSlot> const & headings = LivePlay::Search_Page_Headings();
		int const open_tab = LivePlay::Palette_Tab();
		for (LivePlay::SearchHeadingSlot const & h : headings) {
			Paint_Search_Heading(grid.X, grid.Y + h.Y, grid.W, h.H, h.Tab, h.Tab == open_tab);
		}
		if (_EditorSlots == 0) {
			_Canvas->Set_Clip(grid.X, grid.Y, grid.W, grid.H);
			_Canvas->Text(grid.X + grid.W * 0.5f, grid.Y + 34.0f, "No matches.", SHELL_FONT_HUD_BODY, 22.0f, tk.Dim, SHELL_ALIGN_CENTER);
		}
	}

	for (int slot = 0; slot < _EditorSlots && slot < HUD_CARDS; ++slot) {
		HudCardStruct const & card = _Cards[slot];
		if (card.State == CARD_EMPTY) continue;
		HudPieceStruct const & piece = _Pieces[PIECE_CARD + slot];
		if (piece.W <= 0.0f || piece.H <= 0.0f) continue;
		bool const off = (card.State == CARD_LOCK || card.State == CARD_BUSY);
		bool const hover = SidebarHover::Should_Draw_Card_Outline(SidebarHover::ItemState{
			_Hover == PIECE_CARD + slot,
			true,
			off,
			input_locked,
			false
		});
		if (list_view) {
			Paint_List_Row(piece, card, hover);
		} else {
			Paint_Card_Body(piece, card, hover, 0, slot, false);
		}
	}
	_Canvas->Set_Clip(grid.X, grid.Y, grid.W, grid.H);
	End_Piece(grid);
}


void Paint_Search_Bar(HudPieceStruct & piece, bool focused, int hover_part, bool caret_on)
{
	using M = LivePlay::SidebarCatalogMetrics;
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	ShellCanvasClass & canvas = *_Canvas;
	canvas.Set_Transform(_Scale, 0.0f, 0.0f);
	canvas.Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	canvas.Fill(piece.X, piece.Y, piece.W, piece.H, 0x050708u, 255);
	canvas.Fill(piece.X, piece.Y, piece.W, 2.0f, 0x000000u, 210);
	canvas.Fill(piece.X, piece.Y + piece.H - 1.0f, piece.W, 1.0f, 0xFFFFFFu, 24);
	unsigned const frame_col = focused ? tk.Lit : (hover_part > 0 ? SHELL_WHITE : tk.Edge);
	canvas.Frame(piece.X, piece.Y, piece.W, piece.H, focused ? 2.0f : 1.5f, frame_col, focused || hover_part > 0 ? 255 : 185);

	std::string const & text = LivePlay::Search_Text();
	bool const has_text = !text.empty();
	float const pad_l = 12.0f;
	float const clear_w = has_text ? M::CLEAR_W : 0.0f;
	float const pad_r = has_text ? 4.0f : 10.0f;
	float const tx = piece.X + pad_l;
	float const room = std::max(16.0f, piece.W - pad_l - pad_r - clear_w);
	float const sz = 24.0f;
	float const ty = piece.Y + piece.H * 0.5f - sz * 0.56f;

	float const full_w = text.empty() ? 0.0f : canvas.Measure(text.c_str(), SHELL_FONT_BODY, sz);
	size_t const caret_pos = LivePlay::Search_Caret_Pos();
	float const caret_x = (caret_pos == 0 || text.empty())
		? 0.0f
		: canvas.Measure(text.substr(0, std::min(caret_pos, text.size())).c_str(), SHELL_FONT_BODY, sz);
	if (full_w <= room) {
		_SearchScrollX = 0.0f;
	} else if (focused) {
		if (caret_x - _SearchScrollX < 0.0f) _SearchScrollX = std::max(0.0f, caret_x - 20.0f);
		if (caret_x - _SearchScrollX > room - 4.0f) _SearchScrollX = caret_x - (room - 4.0f);
		_SearchScrollX = std::clamp(_SearchScrollX, 0.0f, std::max(0.0f, full_w - room + 6.0f));
	} else {
		_SearchScrollX = 0.0f;
	}

	canvas.Set_Clip(tx - 2.0f, piece.Y + 4.0f, room + 4.0f, piece.H - 8.0f);
	if (focused && LivePlay::Search_Has_Selection()) {
		size_t const a = std::min(LivePlay::Search_Selection_Start(), text.size());
		size_t const b = std::min(LivePlay::Search_Selection_End(), text.size());
		float const sx0 = (a == 0) ? 0.0f : canvas.Measure(text.substr(0, a).c_str(), SHELL_FONT_BODY, sz);
		float const sx1 = canvas.Measure(text.substr(0, b).c_str(), SHELL_FONT_BODY, sz);
		canvas.Fill(tx + sx0 - _SearchScrollX, piece.Y + 10.0f, std::max(2.0f, sx1 - sx0), piece.H - 20.0f, tk.Lit, 85);
	}
	if (has_text) {
		canvas.Text(tx - _SearchScrollX, ty, text.c_str(), SHELL_FONT_BODY, sz, 0xF3F5EDu);
	} else {
		canvas.Text(tx, ty, "Search", SHELL_FONT_BODY, sz, 0x7E8784u);
	}
	if (focused && caret_on) {
		canvas.Fill(tx + caret_x - _SearchScrollX, piece.Y + 12.0f, 3.0f, piece.H - 24.0f, tk.Lit);
	}

	canvas.Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	if (has_text) {
		float const cx = piece.X + piece.W - M::CLEAR_W * 0.5f;
		float const cy = piece.Y + piece.H * 0.5f;
		float const r = 8.0f;
		unsigned const xcol = (hover_part == 2) ? SHELL_WHITE : 0xA7ACB3u;
		float const d1[] = {cx - r, cy - r, cx + r, cy + r};
		float const d2[] = {cx + r, cy - r, cx - r, cy + r};
		canvas.Polyline(d1, 2, 2.4f, xcol);
		canvas.Polyline(d2, 2, 2.4f, xcol);
	}
	End_Piece(piece);
}


void Paint_View_Toggle(HudPieceStruct & piece, bool list_on, bool hover)
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	ShellCanvasClass & canvas = *_Canvas;
	canvas.Set_Transform(_Scale, 0.0f, 0.0f);
	canvas.Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	canvas.Fill(piece.X, piece.Y, piece.W, piece.H, 0x050708u, 255);
	canvas.Tile_Image("HUD_METAL_GRAIN.PNG", piece.X, piece.Y, piece.W, piece.H, 384.0f, 384.0f, 160);
	Draw_Keycap_Slice(canvas, tk.Atlas, 1, piece.X + 1.0f, piece.Y + 1.0f, piece.W - 2.0f, piece.H - 2.0f, false, 235);
	if (list_on) {
		canvas.Fill_Linear_Gradient(piece.X + 1.0f, piece.Y + 1.0f, piece.W - 2.0f, piece.H - 2.0f, tk.Active, 88, tk.Drawer, 160, true, 1.0f);
		canvas.Fill(piece.X, piece.Y + piece.H - 4.0f, piece.W, 4.0f, tk.Lit);
	} else {
		canvas.Fill_Linear_Gradient(piece.X + 1.0f, piece.Y + 1.0f, piece.W - 2.0f, piece.H - 2.0f, 0x080A0Bu, 95, 0x0E1112u, 175, true, 1.0f);
	}
	if (hover) {
		canvas.Fill(piece.X + 1.0f, piece.Y + 1.0f, piece.W - 2.0f, piece.H - 2.0f, 0xFFFFFFu, 26);
	}
	canvas.Frame(piece.X, piece.Y, piece.W, piece.H, 1.5f, hover ? SHELL_WHITE : (list_on ? tk.Lit : tk.Edge), hover || list_on ? 255 : 185);

	// 3-row list pictogram: crisp bullet + bar rows matching the sidebar's geometry.
	unsigned const ink = list_on ? tk.Lit : (hover ? SHELL_WHITE : 0xD0D3CCu);
	float const ix = piece.X + 15.0f;
	float const iy = piece.Y + 17.0f;
	for (int row = 0; row < 3; ++row) {
		float const ry = iy + row * 12.0f;
		canvas.Fill(ix, ry, 6.0f, 5.0f, ink);
		canvas.Fill(ix + 10.0f, ry, 24.0f, 5.0f, ink);
	}
	End_Piece(piece);
}


size_t Search_Hit_Caret(float click_x)
{
	std::string const & text = LivePlay::Search_Text();
	if (text.empty() || _Canvas == nullptr) return(0);
	float const tx = _Pieces[PIECE_SEARCH].X + 12.0f;
	float const rel = click_x - tx + _SearchScrollX;
	if (rel <= 0.0f) return(0);
	float const sz = 24.0f;
	size_t pos = 0;
	float prev_w = 0.0f;
	while (pos < text.size()) {
		size_t const next = FormTextClass::Next_Char(text, pos);
		float const w = _Canvas->Measure(text.substr(0, next).c_str(), SHELL_FONT_BODY, sz);
		if (rel < (prev_w + w) * 0.5f) return(pos);
		prev_w = w;
		pos = next;
	}
	return(text.size());
}


void Paint_Queue_Cameo_Overlays(ShellCanvasClass & canvas, HudPieceStruct const & piece, HudCardStruct const & item,
	FieldHudTokens const & tk, float cameoleft, float cameotop, float width, float height, bool progress, int percent, bool hover)
{
	if (progress) {
		canvas.Sync();
		float const built = width * percent / 100.0f;
		if (built < width) {
			canvas.Fill(cameoleft + built, cameotop, width - built, height, 0x000000u, 125);
		}
	}
	char text[16];
	if (item.Queue > 0) {
		sprintf(text, "%d", item.Queue);
		canvas.Fill(piece.X + 1.0f, piece.Y + 1.0f, 15.0f, 17.0f, 0x050708u, 220);
		Number(canvas, piece.X + 8.5f, piece.Y + 1.5f, text, SHELL_FONT_HUD_NUM, 13.0f, 0xF3F5EDu, SHELL_ALIGN_CENTER);
	}
	if (item.Rank > 0) {
		float const rx = piece.X + ((item.Queue > 0) ? 17.0f : 0.0f);
		Draw_Cameo_Rank(canvas, item.Rank, rx, piece.Y, cameoleft + width - rx, piece.H, false, item.State == CARD_HOLD);
	}
	if (progress || item.State == CARD_READY) {
		if (item.State == CARD_HOLD) {
			canvas.Fill(piece.X + 3.0f, piece.Y + 3.0f, 2.5f, 9.0f, tk.Accent);
			canvas.Fill(piece.X + 7.0f, piece.Y + 3.0f, 2.5f, 9.0f, tk.Accent);
		}
		if (item.State == CARD_READY) {
			strcpy(text, "RDY");
		} else {
			sprintf(text, "%d%%", percent);
		}
		unsigned const qcol = (item.State == CARD_HOLD || item.State == CARD_READY) ? tk.Accent : tk.Lit;
		float const qcx = (cameoleft + width + piece.X + piece.W) * 0.5f;		// Beside the picture.
		float const qy = piece.Y + (piece.H - 23.0f) * 0.5f - 1.0f;
		Number(canvas, qcx, qy, text, SHELL_FONT_HUD_NUM, 23.0f, qcol, SHELL_ALIGN_CENTER);
	}
	if (item.Count > 1) {
		snprintf(text, sizeof(text), "%d", item.Count);
		bool const wide = item.Count >= 100;
		float const size = wide ? 12.0f : 14.0f;
		float const countw = Number_Width(canvas, text, SHELL_FONT_HUD_LABEL, size) + 6.0f;
		float const right = wide ? cameoleft + width - 1.0f : piece.X + piece.W - 1.0f;
		float const top = wide ? cameotop + height - 13.0f : piece.Y + 1.0f;
		canvas.Fill(right - countw, top, countw, wide ? 13.0f : 17.0f, 0x050708u, 220);
		Number(canvas, right - 3.0f, top + (wide ? -0.5f : 0.5f), text, SHELL_FONT_HUD_LABEL, size, tk.Lit, SHELL_ALIGN_RIGHT);
	}
	if (item.State == CARD_READY || hover) {
		canvas.Frame(piece.X, piece.Y, piece.W, piece.H, 1.5f, item.State == CARD_READY ? tk.Accent : SHELL_WHITE);
	}
}


void Paint_Queue(HudPieceStruct & piece, HudCardStruct const & item, bool hover)
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	int const qslot = (int)(&piece - &_Pieces[PIECE_QUEUE]);
	_Canvas->Set_Transform(_Scale, 0.0f, 0.0f);
	_Canvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	if (piece.W <= 0.0f) {
		GpuShell_Clear_Hud_Cameo_Slot(HUD_CAMEO_SLOT_QUEUE + qslot);
		piece.IsValid = true;
		return;
	}
	if (item.State == CARD_EMPTY) {
		if (qslot >= 0 && qslot < HUD_QUEUE) {
			GpuShell_Clear_Hud_Cameo_Slot(HUD_CAMEO_SLOT_QUEUE + qslot);
		}
		_Canvas->Fill(piece.X, piece.Y, piece.W, piece.H, 0x060908u, 210);
		_Canvas->Fill(piece.X, piece.Y, piece.W, 2.0f, 0x000000u, 195);
		_Canvas->Fill(piece.X, piece.Y + piece.H - 1.0f, piece.W, 1.0f, 0xFFFFFFu, 22);
		End_Piece(piece);
		return;
	}

	_Canvas->Fill(piece.X, piece.Y, piece.W, piece.H, 0x060809u, 235);
	int const percent = (item.State == CARD_READY) ? 100 : ((item.State == CARD_BUILDING || item.State == CARD_HOLD) ? std::clamp(item.Stage * 100 / FactoryClass::STEP_COUNT, 0, 100) : 0);
	bool const progress = (item.State == CARD_BUILDING || item.State == CARD_HOLD);
	float const width = std::min(74.0f, piece.W - 4.0f);
	float const height = std::min(56.0f, piece.H - 4.0f);
	Rect const device = Piece_Rect(piece);
	int const dx = device.X + (int)floorf(2.0f * _Scale + 0.5f);
	int const dy = device.Y + (int)floorf(2.0f * _Scale + 0.5f);
	float const cameoleft = dx / _Scale;
	float const cameotop = dy / _Scale;

	HudCameoStruct const * cameo = Fetch_Cameo(item.Stem, item.Cameo);
	if (cameo != nullptr) {
		Draw_Cameo(*_Canvas, *cameo, item.State == CARD_HOLD, cameoleft, cameotop, width, height);
	}
	Paint_Queue_Cameo_Overlays(*_Canvas, piece, item, tk, cameoleft, cameotop, width, height, progress, percent, hover);

	if (qslot >= 0 && qslot < HUD_QUEUE) {
		bool const anim_eligible = (item.State != CARD_HOLD && GpuShell_Ready());
		std::string const anim_stem = anim_eligible ? Lookup_Cameo_Stem(item.Stem, item.Cameo) : std::string();
		int const cw_px = std::max(1, (int)lroundf(width * _Scale));
		int const ch_px = std::max(1, (int)lroundf(height * _Scale));
		if (anim_eligible && Ensure_Anim_Cameo_Loaded(anim_stem) && Ensure_Cameo_Overlay_Canvas(cw_px, ch_px)) {
			_CameoOvCanvas->Clear_Transparent();
			_CameoOvCanvas->Set_Transform(_Scale, -(float)dx, -(float)dy);
			_CameoOvCanvas->Set_Clip(cameoleft, cameotop, width, height);
			Paint_Queue_Cameo_Overlays(*_CameoOvCanvas, piece, item, tk, cameoleft, cameotop, width, height, progress, percent, hover);
			_CameoOvCanvas->Sync();
			GpuShell_Set_Hud_Cameo_Slot(HUD_CAMEO_SLOT_QUEUE + qslot, anim_stem.c_str(), SidebarRect.X + dx, dy, cw_px, ch_px,
				hover, _CameoOvCanvas->Get_Pixels(), _CameoOvCanvas->Get_Width(), cw_px, ch_px);
		} else {
			GpuShell_Clear_Hud_Cameo_Slot(HUD_CAMEO_SLOT_QUEUE + qslot);
		}
	}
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


// The rows of queue tabs the sidebar reserves: enough for the highest queue number on a tab with several queues,
// none while every tab has a single queue.
int Queue_Rows_Wanted(void)
{
	if (!RuleGate::Build_Queues() || LivePlay::Palette_Shown()) {
		return(0);
	}
	int places = 0;
	for (int tab = 0; tab < HUD_BUILD_TABS; tab++) {
		int list[BuildQueue::MAX];
		int const count = Tab_Queue_List(tab, list);
		if (count > 1) {
			places = std::max(places, list[count - 1] + 1);
		}
	}
	return((places + HUD_QTAB_COLS - 1) / HUD_QTAB_COLS);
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
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	_Canvas->Set_Transform(_Scale, 0.0f, 0.0f);
	_Canvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	Draw_Drawer_Slice(*_Canvas, tk, piece.X, piece.Y, piece.W, piece.H);
	if (shown) {
		float const right = piece.X + piece.W;
		_Canvas->Fill(piece.X, piece.Y, piece.W, piece.H, 0x070809u, 235);
		_Canvas->Tile_Image("HUD_METAL_GRAIN.PNG", piece.X, piece.Y, piece.W, piece.H, 384.0f, 384.0f, 160);
		Draw_Keycap_Slice(*_Canvas, tk.Atlas, (number - 1) & 3, piece.X, piece.Y, piece.W, piece.H, true, 255);
		if (active) {
			_Canvas->Fill_Linear_Gradient(piece.X, piece.Y, piece.W, piece.H, tk.Active, 118, tk.Drawer, 228, true, 1.0f);
			_Canvas->Fill(piece.X, piece.Y, piece.W - 4.0f, 2.5f, tk.Lit);
		} else {
			_Canvas->Fill_Linear_Gradient(piece.X, piece.Y, piece.W, piece.H, 0x080A0Bu, 120, 0x101314u, 205, true, 1.0f);
			_Canvas->Frame(piece.X, piece.Y, piece.W, piece.H, 1.0f, hover ? SHELL_WHITE : tk.Edge, hover ? 255 : 150);
			_Canvas->Fill(piece.X, piece.Y + piece.H - 1.5f, piece.W, 1.5f, 0xE6DFCBu, 38);
		}
		float const cut[] = {right - 4.0f, piece.Y, right, piece.Y, right, piece.Y + 4.0f};
		_Canvas->Polygon_Any(cut, 3, 0x070809u);
		char text[8];
		sprintf(text, "%d", number);
		// Slight recessed shadow when inactive, illuminated lit numeral when active.
		Number(*_Canvas, piece.X + piece.W * 0.5f, piece.Y + (active ? 6.5f : 5.5f), text, SHELL_FONT_HUD_NUM, 30.0f, active ? 0x030507u : 0x000000u, SHELL_ALIGN_CENTER);
		Number(*_Canvas, piece.X + piece.W * 0.5f, piece.Y + 6.0f, text, SHELL_FONT_HUD_NUM, 30.0f, active ? tk.Lit : (hover ? 0xF3F5EDu : 0x9CA4A1u), SHELL_ALIGN_CENTER);
		if (percent > 0) {
			float const bw = piece.W - 8.0f;
			_Canvas->Fill(piece.X + 4.0f, piece.Y + piece.H - 7.0f, bw, 5.0f, 0x040607u, 220);
			Draw_Segment_Track(*_Canvas, piece.X + 4.0f, piece.Y + piece.H - 7.0f, bw, 5.0f, 10, percent / 100.0f, 0.0f, ready ? 0xFFFFFFu : (active ? tk.Lit : tk.Accent), ready ? 0xFFFFFFu : tk.Accent, 0x262C2Bu);
		}
	}
	End_Piece(piece);
}


void Paint_Pager(HudPieceStruct & piece, int page, int pages, int hoverpart)
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	_Canvas->Set_Transform(_Scale, 0.0f, 0.0f);
	_Canvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	_Canvas->Fill(piece.X, piece.Y, piece.W, piece.H, 0x0A0B0Au, 255);
	_Canvas->Tile_Image("HUD_METAL_GRAIN.PNG", piece.X, piece.Y, piece.W, piece.H, 384.0f, 384.0f, 255);
	_Canvas->Fill(piece.X, piece.Y, piece.W, piece.H, tk.InstBot, 215);
	if (pages <= 1) {
		End_Piece(piece);
		return;
	}
	bool const canprev = page > 1;
	bool const cannext = page < pages;
	_Canvas->Frame(piece.X, piece.Y, 96.0f, piece.H, 1.5f, (hoverpart < 0 && canprev) ? tk.Lit : (canprev ? tk.Edge : 0x262C2Bu));
	_Canvas->Frame(piece.X + piece.W - 96.0f, piece.Y, 96.0f, piece.H, 1.5f, (hoverpart > 0 && cannext) ? tk.Lit : (cannext ? tk.Edge : 0x262C2Bu));
	Draw_Glyph(*_Canvas, GLYPH_UP, piece.X + 32.0f, piece.Y + (piece.H - 32.0f) / 2.0f, 32.0f, canprev ? 0xF3F5EDu : tk.Dim, tk.InstBot, canprev ? 255 : HUD_DISABLED_ALPHA);
	Draw_Glyph(*_Canvas, GLYPH_DOWN, piece.X + piece.W - 64.0f, piece.Y + (piece.H - 32.0f) / 2.0f, 32.0f, cannext ? 0xF3F5EDu : tk.Dim, tk.InstBot, cannext ? 255 : HUD_DISABLED_ALPHA);
	char text[32];
	sprintf(text, "PG %d/%d", page, pages);
	_Canvas->Text(piece.X + piece.W / 2.0f, piece.Y + 11.0f, text, SHELL_FONT_HUD_NUM, 20.0f, tk.Dial, SHELL_ALIGN_CENTER);
	End_Piece(piece);
}


/*
**	A house a spectator can watch, as its list and switcher show it.
*/
struct HudWatchRowStruct
{
	char Name[48];
	char Play[48];			// A computer's level and style (Computer_Play); empty for a human.
	unsigned Colour;
	bool IsNod;
	bool IsDefeated;
	bool IsCurrent;
};

float const HUD_WATCH_GAP = ObserverCompare::GAP;	// Between the switcher's cells.


/*
**	The house switcher's cells: the eye (everybody) at the left, as tall as the piece, then one cell per house.
**	Up to eight houses sit in one row; more fill two rows beside the eye.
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
	int const rows = (count > ObserverCompare::BAR_ONE_ROW) ? 2 : 1;
	layout.PerRow = (count + rows - 1) / rows;
	int const cells = layout.PerRow + 1;
	layout.CellW = (piece.W - HUD_WATCH_GAP * (cells - 1)) / cells;
	layout.CellH = (rows == 1) ? piece.H : (piece.H - HUD_WATCH_GAP) / 2.0f;
	return(layout);
}

// Where the switcher's cell `index` starts.
float House_Bar_X(HudPieceStruct const & piece, HouseBarLayoutStruct const & layout, int index)
{
	return(piece.X + (index % layout.PerRow + 1) * (layout.CellW + HUD_WATCH_GAP));
}

float House_Bar_Y(HudPieceStruct const & piece, HouseBarLayoutStruct const & layout, int index)
{
	return(piece.Y + (index / layout.PerRow) * (layout.CellH + HUD_WATCH_GAP));
}

struct ObserverEvent
{
	int Slot;
	int Tick;
	int Seconds;
	std::string Text;
	Coord Position;
	bool Located;
	int Count;
	ObserverBattle::Battle Fight;
	unsigned Serial = 0;
};

struct ObserverStats
{
	HouseClass * House = nullptr;
	int Value[4] = {};
	int Units = 0;
	int PowerLoss = -1;
	long long Destroyed = 0;
	long long Lost = 0;
	bool Out = false;
	ObserverCompare::History History;
};

struct ObserverItem
{
	TechnoTypeClass const * Type;
	int Slot;
	int Count;
	int Progress;
	char const * Status;
	int Line;
	bool NodCameo = false;
};

struct ObserverSide
{
	int Army = 0;
	int Bank = 0;
	int Income = 0;
	int Spending = 0;
	int Harvesters = 0;
	long long Destroyed = 0;
	long long Lost = 0;
	int Power = 0;
	int Low = 0;
	int Units = 0;
	int APM = 0;
	int Humans = 0;
	int Members = 0;
	int Alive = 0;
	std::vector<ObserverItem> Items;
};

struct ObserverPanel
{
	ObserverStats Stats[HUD_WATCH_HOUSES];
	int Count = 0;
	int Alive = 0;
	int Players = 0;
	int Metric = 0;
	int Sample = -100;
	int Offset = 0;
	int Filter = -1;
	int Revision = 0;
	std::vector<std::string> Timers;
	int Focus = -1;
	std::string Inspect;
	std::vector<ObserverEvent> Events;
	std::vector<Point2D> RadarPixels;
	ObserverCompare::Pins<HUD_WATCH_HOUSES> Pins;
	ObserverSide Side[2];
	bool Compare = false;
	ObserverCompare::View View = ObserverCompare::OVERVIEW;
	int Page = 0;
	int Pages = 1;
	int RosterClick = -1;
	unsigned ClickTime = 0;
	Point2D ClickAt;
	unsigned Serial = 0;
	int CivicAlertSeen = 0;
	uint32_t RiotDispatchesSeen = 0u;
	uint32_t StationsDestroyedSeen = 0u;
	uint32_t PatientsDeliveredSeen = 0u;
};

ObserverPanel _Observer;
ObserverCompare::Layout _ObserverLayout;
unsigned long long _ObserverLaid = 0;	// What the layout was made for (Observer_Layout_Key).

enum ObserverButton {
	OBS_ALL, OBS_PREV, OBS_NEXT, OBS_COMPARE, OBS_BASE, OBS_FOLLOW,
	OBS_INFO, OBS_OLDER, OBS_LIVE, OBS_NEWER, OBS_FIGHT, OBS_BACK, OBS_COUNT
};

struct ObserverButtonDef
{
	char const * Label;		// None for the eye and the readout.
	char const * Title;
	char const * Key;
};

ObserverButtonDef const _ObserverDefs[OBS_COUNT] = {
	{nullptr, "All players", "0"},
	{"< PREV", "Previous player", "["},
	{"NEXT >", "Next player", "]"},
	{"COMPARE", "Compare players", "C"},
	{"BASE", "Go to the base", "B"},
	{"FOLLOW", "Follow the selected unit", "F"},
	{nullptr, "", ""},
	{"< OLDER", "Older event", ""},
	{"LIVE", "Latest event", ""},
	{"NEWER >", "Newer event", ""},
	{"FIGHT", "Go to the biggest fight", "SPACE"},
	{"BACK", "Go back to the last view", "BACKSPACE"},
};

int const HUD_OBSERVER_BAR = BAR_COUNT + HUD_TEAMS;	// Added to a spectator's bar button, after the bar's own and the teams.
static_assert(BAR_EDITOR_OPT_BASE >= HUD_OBSERVER_BAR + OBS_COUNT, "editor option hits must not overlap observer bar hits");
HudPieceStruct _ObserverButtons[OBS_COUNT];

bool Comparing_Houses()
{
	return _Observer.Compare;
}


int Observer_Slot(HouseClass const * house)
{
	for (int i = 0; i < _Observer.Count; ++i) {
		if (_Observer.Stats[i].House == house) return i;
	}
	return -1;
}


bool Observer_Matches(ObserverEvent const & event)
{
	int const filter = _Observer.Filter;
	if (filter == -1 || event.Slot < 0) return true;
	if (filter == -2) return _Observer.Pins.Side(event.Slot) >= 0 || _Observer.Pins.Side(event.Fight.Second) >= 0;
	return event.Slot == filter || event.Fight.Includes(filter);
}


int Observer_Index(int offset)
{
	for (int i = 0; i < (int)_Observer.Events.size(); ++i) {
		if (Observer_Matches(_Observer.Events[i]) && offset-- == 0) return i;
	}
	return -1;
}


void Observer_Publish(ObserverEvent event, int previous = -1)
{
	auto & panel = _Observer;
	auto & events = panel.Events;
	int const held = panel.Offset > 0 ? Observer_Index(panel.Offset) : -1;
	unsigned const serial = held >= 0 ? events[held].Serial : 0;
	if (previous >= 0) events.erase(events.begin() + previous);
	else event.Serial = ++panel.Serial;
	event.Seconds = Scen ? int(Scen->ElapsedTimer.Value() / TIMER_SECOND) : 0;
	events.insert(events.begin(), std::move(event));
	if (events.size() > 100) events.pop_back();
	if (panel.Offset > 0) {
		int offset = 0;
		for (auto const & entry : events) {
			if (!Observer_Matches(entry)) continue;
			panel.Offset = offset++;
			if (entry.Serial == serial) break;
		}
		if (!offset) panel.Offset = 0;
	}
	++panel.Revision;
}


void Observer_Event(HouseClass const * house, std::string const & text, Coord const * where = nullptr)
{
	int const slot = house ? Observer_Slot(house) : -1;
	if (house && slot < 0) return;
	if (where) {
		for (auto & event : _Observer.Events) {
			if (Frame - event.Tick > 5 * TICKS_PER_SECOND || event.Slot != slot || event.Text != text || !event.Located) continue;
			int const dx = (event.Position.X - where->X) / 256;
			int const dy = (event.Position.Y - where->Y) / 256;
			if (dx * dx + dy * dy > 36) continue;
			++event.Count;
			++_Observer.Revision;
			return;
		}
	}
	Observer_Publish({slot, int(Frame), 0, text, where ? *where : Coord(0, 0, 0), where != nullptr, 1, {}});
}


bool Observer_Harvester(TechnoClass const * object)
{
	if (object->Fetch_RTTI() != RTTI_UNIT) return false;
	auto const & type = static_cast<UnitClass const *>(object)->Class;
	return type->IsToHarvest || type->IsToVeinHarvest;
}

void Observer_Report(TechnoClass const * object, HouseClass const * attacker, bool destroyed)
{
	int const from = Observer_Slot(attacker);
	int const to = Observer_Slot(object->House);
	if (from < 0 || to < 0 || from == to) return;
	using ObserverBattle::Target;
	Target kind = Observer_Harvester(object) ? Target::HARVESTER : Target::UNIT;
	if (object->Fetch_RTTI() == RTTI_BUILDING) {
		auto const * type = static_cast<BuildingClass const *>(object)->Class;
		kind = type->IsConstructionYard || type->IsRefinery || type->IsWeaponsFactory || type->IsTechBuilding
			? Target::KEY_STRUCTURE : Target::STRUCTURE;
	}
	Coord const where = object->Center_Coord();
	ObserverBattle::Hit const hit{from, to, int(Frame), where.X / 256, where.Y / 256, kind, destroyed,
		destroyed ? object->TClass->Cost_Of(object->House) : 0, destroyed ? object->TClass->Full_Name() : nullptr};
	if (destroyed) {
		_Observer.Stats[from].Destroyed += std::max(hit.Cost, 0);
		_Observer.Stats[to].Lost += std::max(hit.Cost, 0);
	}
	auto & events = _Observer.Events;
	for (int i = 0; i < (int)events.size(); ++i) {
		auto & event = events[i];
		if (Frame - event.Tick > (ObserverBattle::MERGE_SECONDS + 1) * TICKS_PER_SECOND) break;
		auto & fight = event.Fight;
		if (!fight.Can_Merge(hit, TICKS_PER_SECOND)) continue;
		fight.Add(hit);
		event.Position = where;
		if (!destroyed && event.Text == fight.Label() && Frame - event.Tick < TICKS_PER_SECOND) return;
		event.Text = fight.Label();
		event.Tick = Frame;
		if (i == 0) {
			event.Seconds = Scen ? int(Scen->ElapsedTimer.Value() / TIMER_SECOND) : 0;
			++_Observer.Revision;
		} else {
			Observer_Publish(std::move(event), i);
		}
		return;
	}
	ObserverBattle::Battle fight;
	fight.Add(hit);
	Observer_Publish({from, int(Frame), 0, fight.Label(), where, true, 1, std::move(fight)});
}


void Add_Observer_Unit(std::vector<ObserverItem> & items, TechnoClass const & object, int slot)
{
	TechnoTypeClass const * type = object.Techno_Type_Class();
	bool const is_nod = ProductionFaction::Nod_Cameo_For_Object(object);
	for (auto & item : items) {
		if (item.Type == type && item.NodCameo == is_nod) {
			++item.Count;
			return;
		}
	}
	items.push_back({type, slot, 1, -1, "", 0, is_nod});
}


void Observer_Production()
{
	int line[2] = {};
	for (int f = 0; f < Factories.Count(); ++f) {
		auto * factory = Factories[f];
		if (!factory || !factory->Has_Production_Target()) continue;
		HouseClass const * house = factory->Get_House();
		int const slot = Observer_Slot(house);
		int const side = _Observer.Pins.Side(slot);
		if (side < 0 || _Observer.Stats[slot].Out) continue;
		int const number = ++line[side];
		auto & items = _Observer.Side[side].Items;
		HousesType const factory_origin = ProductionFaction::Factory_Origin(*factory);
		if (auto const * current = factory->Get_Object()) {
			auto const * ctype = current->Techno_Type_Class();
			bool const is_nod = factory_origin != HOUSE_NONE && ctype != nullptr
				? ProductionFaction::Nod_Cameo_For_Look(*ctype->Effective_Cameo_Type(), factory_origin, house)
				: ProductionFaction::Nod_Cameo_For_Object(*current);
			int const percent = std::clamp(factory->Completion() * 100 / FactoryClass::STEP_COUNT, 0, 100);
			char const * state = factory->Has_Completed() ? "READY" : !factory->Is_Building() ? "HOLD" : "";
			items.push_back({ctype, slot, 1, percent, state, number, is_nod});
		}
		for (int i = 0; i < factory->Pending_Count(); ++i) {
			auto const * type = factory->Waiting_Type(i);
			if (!type) break;
			bool const is_nod = factory_origin != HOUSE_NONE
				? ProductionFaction::Nod_Cameo_For_Look(*type->Effective_Cameo_Type(), factory_origin, house)
				: ProductionFaction::Nod_Cameo(*type->Effective_Cameo_Type(), house);
			if (!items.empty() && items.back().Line == number && items.back().Progress < 0 && items.back().Type == type && items.back().NodCameo == is_nod) {
				++items.back().Count;
			} else {
				items.push_back({type, slot, 1, -1, "QUEUE", number, is_nod});
			}
		}
	}
}


void Observer_Compare_Sample()
{
	auto & panel = _Observer;
	for (int i = 0; i < panel.Count; ++i) {
		int const index = panel.Pins.Side(i);
		if (index < 0) continue;
		auto & side = panel.Side[index];
		auto const & stat = panel.Stats[i];
		auto * house = stat.House;
		++side.Members;
		side.Destroyed += stat.Destroyed;
		side.Lost += stat.Lost;
		if (house->IsHuman) {
			side.APM += CommandStats::Average_APM(house);
			++side.Humans;
		}
		if (stat.Out) continue;
		++side.Alive;
		side.Army += stat.Value[0];
		side.Bank += house->Own_Money();
		side.Harvesters += stat.Value[3];
		side.Units += stat.Units;
		side.Power += house->Power - house->Drain;
		side.Low += house->Power < house->Drain;
		for (auto pair : {std::pair{&side.Income, stat.History.Income}, std::pair{&side.Spending, stat.History.Spending}}) {
			*pair.first = *pair.first < 0 || pair.second < 0 ? -1 : *pair.first + pair.second;
		}
	}
	if (panel.View == ObserverCompare::PRODUCTION) Observer_Production();
	panel.Pages = 1;
	for (auto & side : panel.Side) {
		if (panel.View == ObserverCompare::ARMY) {
			std::stable_sort(side.Items.begin(), side.Items.end(), [](auto const & a, auto const & b) {
				return a.Count > b.Count;
			});
		}
		panel.Pages = std::max(panel.Pages, (int(side.Items.size()) + ObserverCompare::PAGE_SIZE - 1) / ObserverCompare::PAGE_SIZE);
	}
	panel.Page = std::clamp(panel.Page, 0, panel.Pages - 1);
}


void Observer_Sample()
{
	auto & panel = _Observer;
	if (Frame >= panel.Sample && Frame - panel.Sample < 5) return;
	panel.Sample = Frame;
	HouseClass * houses[HUD_WATCH_HOUSES];
	panel.Count = Observer_View_Houses(houses, HUD_WATCH_HOUSES);
	panel.Alive = 0;
	panel.Players = (PlayerPtr != NULL && !PlayerPtr->IsObserver) ? 1 : 0;	// one who was beaten and stayed counts
	panel.Focus = -1;
	panel.Inspect.clear();
	for (int i = 0; i < panel.Count; ++i) {
		auto & stat = panel.Stats[i];
		auto house = houses[i];
		if (house != stat.House) {
			stat = {};
			stat.House = house;
			stat.Out = house->IsDefeated;
		}
		if (house == Observer_View_House()) panel.Focus = i;
		if (!stat.Out && house->IsDefeated) Observer_Event(house, "ELIMINATED");
		stat.Out = house->IsDefeated;
		if (!Horde::Is_Horde(house)) {
			++panel.Players;
			if (!stat.Out) ++panel.Alive;
		}
		if (house->Drain > house->Power) {
			if (stat.PowerLoss == -1) stat.PowerLoss = Frame;
			if (stat.PowerLoss >= 0 && Frame - stat.PowerLoss >= 3 * TICKS_PER_SECOND) {
				Observer_Event(house, "LOW POWER");
				stat.PowerLoss = -2;
			}
		} else {
			if (stat.PowerLoss == -2 && !stat.Out) Observer_Event(house, "POWER RESTORED");
			stat.PowerLoss = -1;
		}
		stat.Value[0] = stat.Value[3] = stat.Units = 0;
		stat.Value[1] = house->Available_Money();
	}
	panel.Pins.Refresh(panel.Count, [&](int i, int j) {
		return Shell_Score_Same_Team((int)houses[i]->HeapID, (int)houses[j]->HeapID);
	});
	if (panel.Compare && !panel.Pins.Select(-1)) {
		panel.Compare = false;
		panel.Filter = -1;
		panel.Offset = 0;
	}
	if (panel.Compare) {
		for (auto & side : panel.Side) {
			ObserverSide fresh;
			fresh.Items.swap(side.Items);
			fresh.Items.clear();
			side = std::move(fresh);
		}
	}
	for (int n = 0; n < Technos.Count(); ++n) {
		auto object = Technos[n];
		if (!object || object->IsInLimbo || object->Strength <= 0 || !object->House) continue;
		if (Observer_Inspected_ID() >= 0 && object->ID == Observer_Inspected_ID() && object->House == Observer_View_House()) {
			panel.Inspect = std::string(object->Techno_Type_Class()->Full_Name()) + "  " + std::to_string(int(object->Get_Health_Ratio() * 100 + 0.5)) + "%";
			if (object->Veterancy.Is_Elite()) panel.Inspect += " ELITE";
			else if (object->Veterancy.Is_Veteran()) panel.Inspect += " VETERAN";
		}
		if (object->Fetch_RTTI() == RTTI_BUILDING) continue;
		for (int i = 0; i < panel.Count; ++i) {
			auto & stat = panel.Stats[i];
			if (object->House != stat.House) continue;
			if (Observer_Harvester(object)) ++stat.Value[3];
			else if (object->Get_Primary_Weapon()) {
				++stat.Units;
				auto const * type = object->Techno_Type_Class();
				stat.Value[0] += type->Cost_Of(object->House);
				if (panel.Compare && !stat.Out && panel.View == ObserverCompare::ARMY) {
					int const side = panel.Pins.Side(i);
					if (side >= 0) {
						auto & items = panel.Side[side].Items;
						Add_Observer_Unit(items, *object, i);
					}
				}
			}
			break;
		}
	}
	for (int i = 0; i < panel.Count; ++i) {
		auto & stat = panel.Stats[i];
		stat.History.Record(Frame / TICKS_PER_SECOND, houses[i]->HarvestedCredits, houses[i]->CreditsSpent, stat.Value[0]);
		stat.Value[2] = stat.History.Income;
	}
	if (panel.Compare) Observer_Compare_Sample();
	if (RoadTraffic::Is_Active()) {
		int const alert = static_cast<int>(RoadTraffic::Civic_Alert_Level());
		if (alert > panel.CivicAlertSeen) {
			if (alert >= static_cast<int>(RoadTrafficMath::ALERT_LOCKDOWN)) {
				Observer_Event(nullptr, "CIVIC LOCKDOWN");
			} else if (alert >= static_cast<int>(RoadTrafficMath::ALERT_EMERGENCY)) {
				Observer_Event(nullptr, "EMERGENCY RESPONSE");
			}
			panel.CivicAlertSeen = alert;
		} else if (alert < panel.CivicAlertSeen) {
			panel.CivicAlertSeen = alert;
		}
		uint32_t const riot_n = RoadTraffic::Riot_Dispatches();
		if (riot_n > panel.RiotDispatchesSeen) {
			Coord where;
			Observer_Event(nullptr, "RIOT POLICE DEPLOYED", RoadTraffic::Last_Riot_Coord(where) ? &where : nullptr);
			panel.RiotDispatchesSeen = riot_n;
		}
		uint32_t const st_lost = RoadTraffic::Stations_Destroyed();
		if (st_lost > panel.StationsDestroyedSeen) {
			Coord where;
			Observer_Event(nullptr, "EMERGENCY STATION LOST", RoadTraffic::Last_Station_Loss_Coord(where) ? &where : nullptr);
			panel.StationsDestroyedSeen = st_lost;
		}
		uint32_t const evac_n = RoadTraffic::Patients_Delivered();
		if (evac_n > panel.PatientsDeliveredSeen) {
			Coord where;
			Observer_Event(nullptr, "HOSPITAL EVACUATION", RoadTraffic::Last_Evacuation_Coord(where) ? &where : nullptr);
			panel.PatientsDeliveredSeen = evac_n;
		}
	} else {
		panel.CivicAlertSeen = 0;
		panel.RiotDispatchesSeen = 0u;
		panel.StationsDestroyedSeen = 0u;
		panel.PatientsDeliveredSeen = 0u;
	}
}

/// <summary>
/// What a spectator's sidebar is laid out for: it is laid out again when this changes.
/// </summary>
unsigned long long Observer_Layout_Key()
{
	auto const & pins = _Observer.Pins;
	unsigned long long key = Hash_Add(1469598103934665603ULL, (unsigned)Spectate_Mode());
	key = Hash_Add(Hash_Add(key, _Observer.Compare), _Observer.Compare && _Observer.View != ObserverCompare::OVERVIEW && _Observer.Pages > 1);
	key = Hash_Add(Hash_Add(key, pins.CanGroup), _Observer.Timers.size());
	for (int place = 0; place < pins.Count; ++place) key = Hash_Add(key, pins.Order[place] * 2 + pins.Break(place));
	return(key);
}


/// <summary>
/// Works out a spectator's sidebar below the radar for the view in hand.
/// </summary>
void Observer_Arrange()
{
	auto const & pins = _Observer.Pins;
	int breaks = 0;
	for (int place = 0; place < pins.Count; ++place) breaks += pins.Break(place);
	auto const face = Spectate_Mode() == 2 ? ObserverCompare::PLAYER : _Observer.Compare ? ObserverCompare::COMPARE : ObserverCompare::LIST;
	_ObserverLayout = ObserverCompare::Arrange(face, pins.Count, breaks, int(_Observer.Timers.size()), pins.CanGroup);
	_ObserverLaid = Observer_Layout_Key();
}


/// <summary>
/// Places the pieces only a spectator has, and the tabs and readouts that stand elsewhere than a player's.
/// </summary>
void Observer_Place(float left, float inner)
{
	auto const & at = _ObserverLayout;
	auto const & panel = _Observer;
	bool const watching = Spectate_Mode() == 2;
	bool const items = panel.Compare && panel.View != ObserverCompare::OVERVIEW && panel.Pages > 1;
	int const tabs = panel.Compare && !watching ? 3 : HUD_BUILD_TABS;
	for (int tab = 0; tab < HUD_TABS; ++tab) {
		Set_Piece(PIECE_TAB + tab, left + tab * inner / tabs, at.Tabs, tab < tabs ? inner / tabs : 0.0f, ObserverCompare::TAB_HEIGHT);
	}
	Set_Piece(PIECE_HOUSEBAR, left, ObserverCompare::BAR_TOP, inner, at.BarHeight);
	Set_Piece(PIECE_ACTIVITY, left, at.Activity, inner, at.ActivityFoot - at.Activity);
	Set_Piece(PIECE_TEAMS, 0.0f, 0.0f, 0.0f, 0.0f);
	if (watching) return;
	Set_Piece(PIECE_CREDITS, left, 58.0f, inner, 83.0f);
	Set_Piece(PIECE_POWER, 0.0f, 0.0f, 0.0f, 0.0f);
	Set_Piece(PIECE_PAGER, 0.0f, 0.0f, 0.0f, 0.0f);
	if (!panel.Compare) {
		Set_Piece(PIECE_HOUSELIST, left, at.Body, inner, std::max(0, at.Activity - ObserverCompare::GAP - at.Body));
		return;
	}
	Set_Piece(PIECE_HOUSELIST, left, at.Body, inner, items ? ObserverCompare::PAGER_TOP - 2 : ObserverCompare::COMPARE_FOOT);
	if (items) Set_Piece(PIECE_PAGER, left, at.Body + ObserverCompare::PAGER_TOP, inner, ObserverCompare::PAGER_HEIGHT);
	if (panel.Pins.CanGroup) {
		Set_Piece(PIECE_TEAMS, left, at.Body + ObserverCompare::COMPARE_FOOT + ObserverCompare::GAP, inner, ObserverCompare::PAGER_HEIGHT);
	}
}


// Where the list's player at this place of the order starts.
float Watch_Row_Y(int place)
{
	int gaps = 0;
	for (int i = 1; i <= place; ++i) gaps += _Observer.Pins.Break(i);
	return(_Pieces[PIECE_HOUSELIST].Y + place * _ObserverLayout.Pitch + gaps * ObserverCompare::TEAM_GAP);
}


// Where the activity list's event starts, counted from the newest shown; the heading is one above the first.
float Activity_Row_Y(int row)
{
	return(_Pieces[PIECE_ACTIVITY].Y + _ObserverLayout.Timers * ObserverCompare::TIMER + ObserverCompare::HEADING + row * ObserverCompare::EVENT);
}


void Paint_House_List(HudPieceStruct & piece, HudWatchRowStruct const * rows, int count, int hover)
{
	Begin_Piece(piece, SHELL_PANEL);
	auto & panel = _Observer;
	int peak = 1;
	for (int i = 0; i < count; ++i) {
		if (!rows[i].IsDefeated) peak = std::max(peak, panel.Stats[i].Value[panel.Metric]);
	}
	// The lines of text close up as the rows get lower.
	bool const three = _ObserverLayout.Lines == 3;
	float const high = _ObserverLayout.Pitch - ObserverCompare::ROW_GAP;
	float const spare = three ? (_ObserverLayout.Pitch - 110) / 16.0f : (_ObserverLayout.Pitch - 63) / 47.0f;
	float const first = three ? 8 + 7 * spare : 2 + 10 * spare;
	float const second = three ? 42 + 12 * spare : 28 + 26 * spare;
	float const third = 68 + 15 * spare;
	for (int place = 0; place < count; ++place) {
		int const slot = panel.Pins.Order[place];
		if (slot >= count) continue;
		auto & row = rows[slot];
		auto & stat = panel.Stats[slot];
		float x = piece.X, y = Watch_Row_Y(place);
		int value = stat.Value[panel.Metric];
		auto ink = row.IsDefeated ? SHELL_MUTED : SHELL_WHITE;
		_Canvas->Fill(x, y, piece.W, high, SHELL_PANEL2);
		_Canvas->Fill(x, y, 7, high, row.Colour);
		_Canvas->Text(x + 16, y + first + 1, std::to_string(slot + 1).c_str(), SHELL_FONT_HUD_NUM, 22, ink);
		std::string label = row.IsDefeated ? "OUT" : value < 0 ? "--" : std::to_string(value);
		float const size = Fit_Size(*_Canvas, label.c_str(), SHELL_FONT_HUD_NUM, 22, 14, 110);
		float const room = piece.W - 76 - _Canvas->Measure(label.c_str(), SHELL_FONT_HUD_NUM, size);
		auto name = Ellipsis(*_Canvas, row.Name, SHELL_FONT_BODY_BOLD, 23, room);
		_Canvas->Text(x + 54, y + first, name.c_str(), SHELL_FONT_BODY_BOLD, 23, ink);
		_Canvas->Text(x + piece.W - 10, y + first + 1, label.c_str(), SHELL_FONT_HUD_NUM, size, ink, SHELL_ALIGN_RIGHT);
		if (!row.IsDefeated && value > 0) _Canvas->Fill(x, y + high - 4, piece.W * value / peak, 4, row.Colour);
		_Canvas->Text(x + 16, y + second, row.IsNod ? "NOD" : "GDI", SHELL_FONT_HUD_LABEL, 19, row.IsDefeated ? SHELL_MUTED : SHELL_SOFT);
		if (!row.IsDefeated) {
			std::string const figures[] = {std::to_string(stat.Value[1]) + " CR", std::to_string(stat.Value[3]) + " HARV", std::to_string(stat.Units) + " UNITS"};
			float const columns[] = {70, 186, 276, piece.W};
			float fit = 19;
			for (int i = 0; i < 3; ++i) fit = Fit_Size(*_Canvas, figures[i].c_str(), SHELL_FONT_HUD_LABEL, fit, 12, columns[i + 1] - columns[i] - 8);
			for (int i = 0; i < 3; ++i) _Canvas->Text(x + columns[i], y + second, figures[i].c_str(), SHELL_FONT_HUD_LABEL, fit, SHELL_SOFT);
			if (three) {
				bool low = stat.House && stat.House->Power < stat.House->Drain;
				std::string const state = Ellipsis(*_Canvas, (std::string(low ? "LOW POWER" : "POWER OK") + "    " + row.Play).c_str(), SHELL_FONT_HUD_LABEL, 17, piece.W - 24);
				_Canvas->Text(x + 16, y + third, state.c_str(), SHELL_FONT_HUD_LABEL, 17, low ? SHELL_AMBER : SHELL_MUTED);
			}
		}
		if (hover == slot) _Canvas->Frame(x, y, piece.W, high, 2, SHELL_WHITE);
	}
	End_Piece(piece);
}

enum ComparePart
{
	COMPARE_NONE, COMPARE_LEFT, COMPARE_RIGHT, COMPARE_ITEM
};


int Compare_Hit(HudPieceStruct const & piece, float x, float y)
{
	x -= piece.X;
	y -= piece.Y;
	int const side = x < piece.W * 0.5f ? 0 : 1;
	if (y < 106) return COMPARE_LEFT + side;
	int const row = int(y - ObserverCompare::ITEMS_TOP) / ObserverCompare::ITEM;
	if (_Observer.View != ObserverCompare::OVERVIEW && y >= ObserverCompare::ITEMS_TOP && row < ObserverCompare::PAGE_SIZE) {
		return COMPARE_ITEM + row * 2 + side;
	}
	return COMPARE_NONE;
}


// Where the row under the pointer starts in a spectator's list, comparison or activity, for its hover box.
float Observer_Row_Y(int index, int part)
{
	float const top = _Pieces[index].Y;
	if (index == PIECE_ACTIVITY) return(part < 0 ? top + (-1 - part) * ObserverCompare::TIMER : part ? Activity_Row_Y(part - 1) : Activity_Row_Y(0) - ObserverCompare::HEADING);
	if (!_Observer.Compare) return(part > 0 ? Watch_Row_Y(_Observer.Pins.Place(part - 1)) : top);
	return(part >= COMPARE_ITEM ? top + ObserverCompare::ITEMS_TOP + (part - COMPARE_ITEM) / 2 * ObserverCompare::ITEM : top);
}


unsigned long long Observer_Compare_Key(unsigned long long key)
{
	auto const & panel = _Observer;
	key = Hash_Add(Hash_Add(key, panel.Page), panel.View);
	key = Hash_Add(Hash_Add(key, panel.Pins.CanGroup), panel.Pins.Teams);
	for (int i = 0; i < 2; ++i) {
		auto const & side = panel.Side[i];
		key = Hash_Add(Hash_Add(key, panel.Pins.Slot[i]), panel.Pins.Key(panel.Pins.Slot[i]));
		for (int value : {side.Members, side.Alive, side.Units}) key = Hash_Add(key, value);
		if (panel.View == ObserverCompare::OVERVIEW) {
			key = Hash_Add(key, panel.Sample / TICKS_PER_SECOND);
			key = Hash_Add(Hash_Add(key, side.Destroyed), side.Lost);
			for (int value : {side.Army, side.Bank, side.Income, side.Spending, side.Harvesters, side.Low, side.Power, side.APM, side.Humans}) {
				key = Hash_Add(key, value);
			}
		} else {
			key = Hash_Add(key, side.Items.size());
			int const first = panel.Page * ObserverCompare::PAGE_SIZE;
			for (int j = first; j < first + ObserverCompare::PAGE_SIZE && j < int(side.Items.size()); ++j) {
				auto const & item = side.Items[j];
				key = Hash_Add(key, (uintptr_t)item.Type);
				key = Hash_Add(key, item.NodCameo ? 1u : 0u);
				for (int value : {item.Slot, item.Count, item.Line, item.Progress}) key = Hash_Add(key, value);
				key = Hash_Text(key, item.Status);
			}
		}
	}
	return key;
}


void Paint_Observer_Trend(float x, float y, float width)
{
	auto & panel = _Observer;
	auto & canvas = *_Canvas;
	int const second = Frame / TICKS_PER_SECOND;
	int const span = std::min(second, ObserverCompare::WINDOW);
	int peak = 1;
	int values[2][ObserverCompare::WINDOW + 1] = {};
	for (int i = 0; i < panel.Count; ++i) {
		int const side = panel.Pins.Side(i);
		if (side < 0) continue;
		for (int t = 0; t <= span; ++t) {
			int const value = panel.Stats[i].History.Value(second - span + t);
			int & sample = values[side][t];
			sample = sample < 0 || value < 0 ? -1 : sample + value;
			peak = std::max(peak, sample);
		}
	}
	canvas.Text(x + 10, y, "ARMY VALUE", SHELL_FONT_HUD_LABEL, 22, SHELL_SOFT);
	std::string const period = "LAST " + std::to_string(span) + " S";
	canvas.Text(x + width - 10, y, period.c_str(), SHELL_FONT_HUD_LABEL, 20, SHELL_MUTED, SHELL_ALIGN_RIGHT);
	x += 10;
	y += 42;
	width -= 20;
	for (int row = 0; row <= 3; ++row) canvas.Fill(x, y + row * 48, width, 2, SHELL_RULE);
	for (int side = 0; side < 2; ++side) {
		unsigned const ink = House_Accent(panel.Stats[panel.Pins.Slot[side]].House);
		auto const & line = values[side];
		for (int t = 1; t <= span; ++t) {
			if (line[t - 1] < 0 || line[t] < 0) continue;
			canvas.Line(x + width * (t - 1) / span, y + 144 - 144.0f * line[t - 1] / peak,
				x + width * t / span, y + 144 - 144.0f * line[t] / peak, 4, ink);
		}
	}
}


void Paint_Observer_Overview(HudPieceStruct const & piece, unsigned const (&inks)[2])
{
	auto & canvas = *_Canvas;
	float const mid = piece.X + piece.W * 0.5f;
	auto const & a = _Observer.Side[0];
	auto const & b = _Observer.Side[1];
	float y = piece.Y + 124;
	auto metric = [&](char const * label, long long left, long long right, bool signed_value = false) {
		canvas.Fill(piece.X, y, piece.W, 58, SHELL_PANEL2);
		canvas.Text(mid, y + 12, label, SHELL_FONT_HUD_LABEL, 21, SHELL_SOFT, SHELL_ALIGN_CENTER);
		long long const peak = std::max({1LL, left, right});
		for (int side = 0; side < 2; ++side) {
			long long const value = side ? right : left;
			std::string const text = value < 0 && !signed_value ? "--" : std::to_string(value);
			float const size = Fit_Size(canvas, text.c_str(), SHELL_FONT_HUD_NUM, 26, 15, 108);
			canvas.Text(side ? piece.X + piece.W - 9 : piece.X + 9, y + (46 - size) / 2, text.c_str(),
				SHELL_FONT_HUD_NUM, size, signed_value && value < 0 ? SHELL_AMBER : SHELL_WHITE, side ? SHELL_ALIGN_RIGHT : SHELL_ALIGN_LEFT);
			float const w = piece.W * 0.5f - 4;
			float const length = value > 0 ? w * value / peak : 0;
			canvas.Fill(side ? mid + 4 : piece.X, y + 48, w, 6, SHELL_RULE);
			if (length > 0) canvas.Fill(side ? mid + 4 : mid - 4 - length, y + 48, length, 6, inks[side]);
		}
		y += 66;
	};
	metric("ARMY VALUE", a.Army, b.Army);
	metric("COMBAT UNITS", a.Units, b.Units);
	metric("KILLS (CR)", a.Destroyed, b.Destroyed);
	metric("LOSSES (CR)", a.Lost, b.Lost);
	metric("CREDITS", a.Bank, b.Bank);
	metric("INCOME / MIN", a.Income, b.Income);
	metric("SPENT / MIN", a.Spending, b.Spending);
	metric("HARVESTERS", a.Harvesters, b.Harvesters);
	if (_Observer.Pins.Teams) metric("LOW POWER", a.Low, b.Low);
	else metric("POWER NET", a.Power, b.Power, true);
	metric("CMD APM", a.Humans ? a.APM : -1, b.Humans ? b.APM : -1);
	Paint_Observer_Trend(piece.X, y + 10, piece.W);
}


void Paint_Observer_Items(HudPieceStruct const & piece, int side, unsigned ink, int hover)
{
	auto & canvas = *_Canvas;
	auto const & panel = _Observer;
	auto const & data = panel.Side[side];
	bool const army = panel.View == ObserverCompare::ARMY;
	float const width = piece.W * 0.5f - 4;
	float const x = piece.X + side * (width + 8);
	int const count = army ? data.Units : int(data.Items.size());
	std::string const label = std::to_string(count) + (army ? (count == 1 ? " UNIT" : " UNITS") : (count == 1 ? " ENTRY" : " ENTRIES"));
	canvas.Text(x + width / 2, piece.Y + 114, label.c_str(), SHELL_FONT_HUD_LABEL, 21, SHELL_SOFT, SHELL_ALIGN_CENTER);
	int const first = panel.Page * ObserverCompare::PAGE_SIZE;
	if (first >= int(data.Items.size())) {
		canvas.Text(x + width / 2, piece.Y + 182, first ? "--" : army ? "NO UNITS" : "IDLE", SHELL_FONT_HUD_LABEL, 22, SHELL_MUTED, SHELL_ALIGN_CENTER);
	}
	for (int row = 0; row < ObserverCompare::PAGE_SIZE && first + row < int(data.Items.size()); ++row) {
		auto const & item = data.Items[first + row];
		float const y = piece.Y + ObserverCompare::ITEMS_TOP + row * ObserverCompare::ITEM;
		canvas.Fill(x, y, width, 94, SHELL_PANEL2);
		auto const * cameo = Fetch_Cameo(Cameo_Stem_Resolved(item.Type, item.NodCameo).c_str(), Sidebar_Cameo_Resolved(item.Type, item.NodCameo));
		if (cameo) Draw_Cameo(canvas, *cameo, false, x + 5, y + 6, 68, 51);
		std::string amount = army ? "x" + std::to_string(item.Count) : item.Status;
		if (!army) {
			std::string const queue = (panel.Pins.Teams ? "P" + std::to_string(item.Slot + 1) + " " : "") + "Q" + std::to_string(item.Line);
			canvas.Text(x + 80, y + 4, queue.c_str(), SHELL_FONT_HUD_LABEL, 17, SHELL_MUTED);
			if (amount.empty()) amount = std::to_string(item.Progress) + "%";
			else if (item.Count > 1) amount += " x" + std::to_string(item.Count);
		}
		float const size = Fit_Size(canvas, amount.c_str(), SHELL_FONT_HUD_NUM, army ? 28 : 21, 14, width - 85);
		canvas.Text(x + 80, y + (army ? 14 : 26), amount.c_str(), SHELL_FONT_HUD_NUM, size, item.Progress < 0 && !army ? SHELL_SOFT : ink);
		auto const title = Cameo_Title(canvas, item.Type->Full_Name(), SHELL_FONT_BODY_BOLD, 21, width - 10);
		canvas.Text(x + 5, y + 59, title.c_str(), SHELL_FONT_BODY_BOLD, 21, SHELL_WHITE);
		if (item.Progress > 0) canvas.Fill(x, y + 89, width * item.Progress / 100, 5, ink);
		if (hover == COMPARE_ITEM + row * 2 + side) canvas.Frame(x, y, width, 94, 2, SHELL_WHITE);
	}
}


void Paint_Observer_Compare(HudPieceStruct & piece, HudWatchRowStruct const * rows, int hover)
{
	auto const & panel = _Observer;
	auto & canvas = *_Canvas;
	Begin_Piece(piece, SHELL_PANEL);
	float const x = piece.X, y = piece.Y, width = piece.W;
	unsigned inks[2];
	for (int side = 0; side < 2; ++side) {
		int const slot = panel.Pins.Slot[side];
		auto const & row = rows[slot];
		auto const & data = panel.Side[side];
		inks[side] = row.Colour;
		float const w = width / 2 - 4;
		float const left = x + side * (w + 8);
		canvas.Fill(left, y, w, 106, SHELL_PANEL2);
		canvas.Fill(left, y, w, 6, row.Colour);
		std::string id = "P" + std::to_string(slot + 1) + (row.IsNod ? "   NOD" : "   GDI");
		if (panel.Pins.Teams) {
			int team = 1;
			for (int i = 0; i < panel.Pins.Key(slot); ++i) {
				if (panel.Pins.Key(i) == i) ++team;
			}
			id = "TEAM  " + std::to_string(team);
		}
		if (!data.Alive) id += "   OUT";
		canvas.Text(left + 8, y + 18, id.c_str(), SHELL_FONT_HUD_LABEL, 21, row.Colour);
		canvas.Text(left + w - 8, y + 18, ">", SHELL_FONT_HUD_LABEL, 21, SHELL_WHITE, SHELL_ALIGN_RIGHT);
		std::string name = panel.Pins.Teams ? std::to_string(data.Alive) + " / " + std::to_string(data.Members) + " ALIVE" : row.Name;
		float const size = Fit_Size(canvas, name.c_str(), SHELL_FONT_BODY_BOLD, 23.0f, 17.0f, w - 16);
		name = Ellipsis(canvas, name.c_str(), SHELL_FONT_BODY_BOLD, size, w - 16);
		canvas.Text(left + 8, y + 54 + (23.0f - size) * 0.5f, name.c_str(), SHELL_FONT_BODY_BOLD, size, SHELL_WHITE);
		if (hover == COMPARE_LEFT + side) canvas.Frame(left, y, w, 106, 2, SHELL_WHITE);
	}
	if (panel.View == ObserverCompare::OVERVIEW) {
		Paint_Observer_Overview(piece, inks);
	} else {
		for (int side = 0; side < 2; ++side) Paint_Observer_Items(piece, side, inks[side], hover);
	}
	End_Piece(piece);
}


void Paint_Activity(HudPieceStruct & piece)
{
	Begin_Piece(piece, SHELL_PANEL);
	for (int i = 0; i < _ObserverLayout.Timers && i < int(_Observer.Timers.size()); ++i) {
		float const y = piece.Y + i * ObserverCompare::TIMER;
		auto label = Ellipsis(*_Canvas, _Observer.Timers[i].c_str(), SHELL_FONT_HUD_LABEL, 21, piece.W - 16);
		_Canvas->Fill(piece.X, y, piece.W, ObserverCompare::TIMER - ObserverCompare::GAP, SHELL_PANEL2);
		_Canvas->Text(piece.X + 8, y + 6, label.c_str(), SHELL_FONT_HUD_LABEL, 21, SHELL_AMBER);
	}
	float const top = Activity_Row_Y(0);
	_Canvas->Text(piece.X + 6, top - 42, "ACTIVITY", SHELL_FONT_HUD_LABEL, 22, SHELL_SOFT);
	_Canvas->Text(piece.X + piece.W - 8, top - 42, _Observer.Filter == -2 ? "PINNED" : _Observer.Filter < 0 ? "ALL" : "WATCHED", SHELL_FONT_HUD_LABEL, 22, SHELL_WHITE, SHELL_ALIGN_RIGHT);
	if (Observer_Index(_Observer.Offset) < 0) {
		_Canvas->Text(piece.X + 6, top + 10, "NO RECENT EVENTS", SHELL_FONT_HUD_LABEL, 19, SHELL_MUTED);
	}
	for (int i = 0; i < _ObserverLayout.Events; ++i) {
		int index = Observer_Index(_Observer.Offset + i);
		if (index < 0) break;
		auto & event = _Observer.Events[index];
		if (event.Slot >= _Observer.Count) continue;
		float x = piece.X, y = Activity_Row_Y(i);
		_Canvas->Fill(x, y, piece.W, 66, SHELL_PANEL2);
		char label[96];
		int seconds = event.Seconds;
		auto const & fight = event.Fight;
		if (fight.First >= 0) {
			_Canvas->Fill(x, y, 7, 66, House_Accent(_Observer.Stats[fight.First].House));
			_Canvas->Fill(x + piece.W - 7, y, 7, 66, House_Accent(_Observer.Stats[fight.Second].House));
			snprintf(label, sizeof(label), "%02d:%02d  P%d vs P%d   %d / %d CR LOST", seconds / 60, seconds % 60,
				fight.First + 1, fight.Second + 1, fight.Left.Credits, fight.Right.Credits);
		} else if (event.Slot < 0) {
			_Canvas->Fill(x, y, 7, 66, SHELL_AMBER);
			snprintf(label, sizeof(label), "%02d:%02d  CITY", seconds / 60, seconds % 60);
		} else {
			auto house = _Observer.Stats[event.Slot].House;
			_Canvas->Fill(x, y, 7, 66, House_Accent(house));
			snprintf(label, sizeof(label), "%02d:%02d  P%d  %s", seconds / 60, seconds % 60, event.Slot + 1, (char const *)house->IniName);
		}
		float const size = Fit_Size(*_Canvas, label, SHELL_FONT_HUD_LABEL, 20, 15, piece.W - 32);
		auto title = Ellipsis(*_Canvas, label, SHELL_FONT_HUD_LABEL, size, piece.W - 32);
		_Canvas->Text(x + 16, y + 3, title.c_str(), SHELL_FONT_HUD_LABEL, size, SHELL_SOFT);
		std::string line = (event.Located ? "> " : "") + event.Text;
		if (event.Count > 1) line += " x" + std::to_string(event.Count);
		auto shown = Ellipsis(*_Canvas, line.c_str(), SHELL_FONT_BODY_BOLD, 23, piece.W - 24);
		_Canvas->Text(x + 16, y + 30, shown.c_str(), SHELL_FONT_BODY_BOLD, 23, SHELL_WHITE);
	}
	End_Piece(piece);
}

/// <summary>
/// The players' row a spectator sees in place of the mode buttons, in the look of the tabs below it: the eye for
/// everybody, then a tab per house in its colour. Lit are the watched house, both sides of a comparison, or the eye.
/// </summary>
/// <param name="hover">0 for the eye, 1 on for a house, -1 for none.</param>
void Paint_House_Bar(HudPieceStruct & piece, HudWatchRowStruct const * rows, int count, int hover)
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	Begin_Piece(piece, 0x080909u);
	HouseBarLayoutStruct const layout = House_Bar_Layout(piece, count);
	std::string const nokey;
	auto ink = [&](bool lit, bool under) { return(lit ? tk.Lit : (under ? 0xF3F5EDu : 0xD0D3CCu)); };

	HudPieceStruct cell = {piece.X, piece.Y, layout.CellW, piece.H};
	bool const all = Spectate_Mode() == 1 && !_Observer.Compare;
	_Canvas->Set_Clip(cell.X, cell.Y, cell.W, cell.H);
	Paint_Tab_Plate(cell, 0, all, false, false, hover == 0, nokey, [&](float ty, float th) {
		float const eye = std::min({HUD_TAB_ICON, cell.W - 8.0f, th - 8.0f});
		Draw_Glyph(*_Canvas, GLYPH_EYE, cell.X + (cell.W - eye) * 0.5f, ty + (th - eye) * 0.5f, eye, ink(all, hover == 0), all ? Blend_Rgb(tk.Drawer, tk.Active, 0.35f) : 0x202323u);
	});

	cell.H = layout.CellH;
	for (int place = 0; place < count; ++place) {
		int const slot = _Observer.Pins.Order[place];
		if (slot >= count) continue;
		HudWatchRowStruct const & row = rows[slot];
		bool const lit = _Observer.Compare ? _Observer.Pins.Side(slot) >= 0 : row.IsCurrent;
		cell.X = House_Bar_X(piece, layout, place);
		cell.Y = House_Bar_Y(piece, layout, place);
		_Canvas->Set_Clip(cell.X, cell.Y, cell.W, cell.H);
		Paint_Tab_Plate(cell, place, lit, false, false, hover == slot + 1, nokey, [&](float ty, float th) {
			float const strip = 6.0f;
			std::string const number = std::to_string(slot + 1);
			float const size = Fit_Size(*_Canvas, number.c_str(), SHELL_FONT_HUD_NUM, std::min(28.0f, (th - strip) * 0.7f), 11.0f, cell.W - 8.0f);
			_Canvas->Text(cell.X + cell.W * 0.5f, ty + (th - strip - size * 1.2f) * 0.5f, number.c_str(), SHELL_FONT_HUD_NUM, size,
				row.IsDefeated ? SHELL_MUTED : ink(lit, hover == slot + 1), SHELL_ALIGN_CENTER);
			_Canvas->Fill(cell.X + 3.0f, ty + th - strip - 1.0f, cell.W - 6.0f, strip, row.Colour, row.IsDefeated ? 110 : 255);
		});
	}
	End_Piece(piece);
}


/// <summary>
/// A computer's level and the style it plays in match setup's words, for a spectator's sidebar.
/// Empty for a human and for the horde, which no commander leads.
/// </summary>
std::string Computer_Play(HouseClass const * house)
{
	if (house->IsHuman || Horde::Is_Horde(house)) {
		return(std::string());
	}
	char text[48];
	snprintf(text, sizeof(text), "%s " SHELL_DOT " %s", Computer_Level_Name(Computer_Level(house->Difficulty)), AIPersonality::Of(house).Name);
	Upper(text);
	return(text);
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
		snprintf(row.Play, sizeof(row.Play), "%s", Computer_Play(list[index]).c_str());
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
		key = Hash_Text(key, rows[index].Play);
		key = Hash_Add(key, rows[index].Colour);
		key = Hash_Add(key, (rows[index].IsNod ? 1u : 0u) | (rows[index].IsDefeated ? 2u : 0u) | (rows[index].IsCurrent ? 4u : 0u));
	}
	return(Hash_Add(key, (unsigned)count));
}


float const HUD_SIDE_GAP = 4.0f;
int const HUD_SIDE_ONE_ROW = 4;
int const HUD_SIDE_MISSION_ROW = 4;		// A mission's houses go by their names, not by a commander's.

/*
**	The map editor's row of sides: one tab for each house still in the battle, in several lines when there are many.
*/
struct SideRowStruct
{
	int Count;
	int PerRow;
	int Rows;
	float CellW;
	float CellH;
};

SideRowStruct Side_Row(int count)
{
	SideRowStruct row;
	row.Count = count;
	if (Session.Type == GAME_NORMAL && count > HUD_SIDE_MISSION_ROW) {
		row.PerRow = HUD_SIDE_MISSION_ROW;
		row.Rows = (count + row.PerRow - 1) / row.PerRow;
	} else {
		row.Rows = (count > HUD_SIDE_ONE_ROW) ? 2 : 1;
		row.PerRow = std::max(1, (count + row.Rows - 1) / row.Rows);
	}
	row.CellW = (HUD_DESIGN_WIDTH - 60.0f - HUD_SIDE_GAP * (row.PerRow - 1)) / row.PerRow;
	row.CellH = (row.Rows == 1) ? 60.0f : 46.0f;
	return(row);
}

float Side_Row_Height(SideRowStruct const & row)
{
	return(row.Rows * (row.CellH + HUD_SIDE_GAP) - HUD_SIDE_GAP);
}

HudPieceStruct Side_Cell(SideRowStruct const & row, int index)
{
	HudPieceStruct cell = _Pieces[PIECE_SIDES];
	cell.X += (index % row.PerRow) * (row.CellW + HUD_SIDE_GAP);
	cell.Y += (index / row.PerRow) * (row.CellH + HUD_SIDE_GAP);
	cell.W = row.CellW;
	cell.H = row.CellH;
	return(cell);
}

std::string Side_Name(HouseClass const * house)
{
	char name[48];
	bool const passive = (house != NULL && house->Class != NULL && house->Class->IsMultiplayPassive);
	snprintf(name, sizeof(name), "%s", (house == PlayerPtr) ? "YOU"
		: (Session.Type == GAME_NORMAL || passive) ? house->Class->Name() : Commander_Surname((char const *)house->IniName));
	Upper(name);
	return(name);
}

// In the look of the tabs above it: a tab per house in its color, the chosen one lit.
void Paint_Sides(HudPieceStruct & piece, std::vector<int> const & sides, int chosen, int hover)
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	Begin_Piece(piece, 0x080909u);
	SideRowStruct const row = Side_Row((int)sides.size());
	for (int index = 0; index < row.Count; index++) {
		HouseClass const * const house = Houses[sides[index]];
		HudPieceStruct const cell = Side_Cell(row, index);
		bool const on = (sides[index] == chosen);
		_Canvas->Set_Clip(cell.X, cell.Y, cell.W, cell.H);
		Paint_Tab_Plate(cell, index, on, false, false, hover == index, std::string(), [&](float ty, float th) {
			float const strip = 6.0f;
			float const room = cell.W - 12.0f;
			std::string label = Side_Name(house);
			if (house != PlayerPtr && _Canvas->Measure(label.c_str(), SHELL_FONT_HUD_LABEL, 16.0f) > room) {
				if (label == "NEUTRAL") label = "NEUT";
				else if (label == "SPECIAL") label = "SPEC";
			}
			if (house != PlayerPtr && _Canvas->Measure(label.c_str(), SHELL_FONT_HUD_LABEL, 16.0f) > room) {
				label = std::to_string(index + 1);
			}
			float const size = Fit_Size(*_Canvas, label.c_str(), SHELL_FONT_HUD_LABEL, 22.0f, 14.0f, room);
			unsigned const ink = on ? tk.Lit : (hover == index ? 0xF3F5EDu : 0xD0D3CCu);
			_Canvas->Text(cell.X + cell.W * 0.5f, ty + (th - strip - size * 1.2f) * 0.5f, label.c_str(), SHELL_FONT_HUD_LABEL, size, ink, SHELL_ALIGN_CENTER);
			_Canvas->Fill(cell.X + 3.0f, ty + th - strip - 1.0f, cell.W - 6.0f, strip, House_Accent(house));
		});
	}
	End_Piece(piece);
}


SideRowStruct Kind_Row(int count)
{
	SideRowStruct row;
	row.Count = std::max(1, count);
	row.Rows = LivePlay::Kind_Row_Count(row.Count);
	row.PerRow = LivePlay::Kind_Per_Row(row.Count);
	row.CellW = (HUD_DESIGN_WIDTH - 60.0f - HUD_SIDE_GAP * (row.PerRow - 1)) / row.PerRow;
	row.CellH = (row.Rows == 1) ? 60.0f : 46.0f;
	return(row);
}

void Paint_Editor_Kinds(HudPieceStruct & piece, int count, int chosen, int hover, char const * (*label_fn)(int))
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	Begin_Piece(piece, 0x080909u);
	SideRowStruct const row = Kind_Row(count);
	for (int index = 0; index < count; index++) {
		HudPieceStruct const cell = Side_Cell(row, index);
		bool const on = (index == chosen);
		_Canvas->Set_Clip(cell.X, cell.Y, cell.W, cell.H);
		Paint_Tab_Plate(cell, index, on, false, false, hover == index, std::string(), [&](float ty, float th) {
			char const * const label = label_fn(index);
			float const room = cell.W - 8.0f;
			float const size = Fit_Size(*_Canvas, label, SHELL_FONT_HUD_LABEL, 19.0f, 12.0f, room);
			unsigned const ink = on ? tk.Lit : (hover == index ? 0xF3F5EDu : 0xD0D3CCu);
			_Canvas->Text(cell.X + cell.W * 0.5f, ty + (th - size * 1.2f) * 0.5f, label, SHELL_FONT_HUD_LABEL, size, ink, SHELL_ALIGN_CENTER);
		});
	}
	End_Piece(piece);
}


/// <summary>
/// Paints the parts of the sidebar that never change: the panel and its rules.
/// </summary>
void Paint_Base(void)
{
	FieldHudProfile const profile = Field_Hud_Profile(Field_Hud_House());
	FieldHudTokens const & tk = Field_Hud_Tokens(profile);
	_LastBaseProfile = profile;
	_Canvas->Reset_Transform();
	_Canvas->Clear_Clip();
	_Canvas->Clear(0x0A0B0Au);
	_Canvas->Set_Transform(_Scale, 0.0f, 0.0f);
	// Oxidized dark metal grain base + 3-sliced Cycles-baked hardware casework atlas at exact 1:1 ratio (S = 440/268).
	_Canvas->Tile_Image("HUD_METAL_GRAIN.PNG", 0.0f, 0.0f, HUD_DESIGN_WIDTH, HUD_DESIGN_HEIGHT, 384.0f, 384.0f, 255);
	_Canvas->Draw_Image_Slice(tk.Atlas, 0.0f, 0.0f, 804.0f, 282.0f, 0.0f, 0.0f, HUD_DESIGN_WIDTH, 154.0f);
	_Canvas->Draw_Image_Slice(tk.Atlas, 0.0f, 282.0f, 804.0f, 651.0f, 0.0f, 154.0f, HUD_DESIGN_WIDTH, 356.0f);
	_Canvas->Draw_Image_Slice(tk.Atlas, 0.0f, 933.0f, 804.0f, 1767.0f, 0.0f, 510.0f, HUD_DESIGN_WIDTH, HUD_DESIGN_HEIGHT - 510.0f);
	// Subtle side casing shadow & recessed bevel rail.
	_Canvas->Fill_Linear_Gradient(0.0f, 0.0f, 10.0f, HUD_DESIGN_HEIGHT, 0x000000u, 180, 0x000000u, 0, false, 1.0f);
	_Canvas->Fill(0.0f, 0.0f, 2.0f, HUD_DESIGN_HEIGHT, tk.Edge, 140);
	if (Spectate_Mode() != 1) {
		// Recessed build catalog drawer behind cameo cards (aligned inside baked 30..410 rails).
		_Canvas->Tile_Image("HUD_METAL_GRAIN.PNG", 30.0f, 730.0f, 380.0f, 1276.0f, 384.0f, 384.0f, 255);
		_Canvas->Fill_Linear_Gradient(30.0f, 730.0f, 380.0f, 140.0f, tk.Drawer, 215, 0x090B0Bu, 145, true, 1.0f);
		_Canvas->Fill_Linear_Gradient(30.0f, 870.0f, 380.0f, 1136.0f, 0x090B0Bu, 145, 0x111413u, 120, true, 1.0f);
		// Side & bottom drawer frame only (leave top open at y=730 so active folder tab joins #catalog!).
		_Canvas->Fill(30.0f, 730.0f, 1.5f, 1276.0f, 0x000000u, 180);
		_Canvas->Fill(408.5f, 730.0f, 1.5f, 1276.0f, 0x000000u, 180);
		// Continuous baked horizontal sill trim above the production queue strip (#queue:before).
		Draw_Panel_Sill(*_Canvas, tk.Atlas, 30.0f, 2006.0f, 380.0f, 10.0f);
		_Canvas->Fill(30.0f, 2016.0f, 380.0f, 2.0f, 0x000000u, 200);
	}
	if (profile != FHUD_NOD) {
		HudPieceStruct const & radar = _Pieces[PIECE_RADAR];
		_Canvas->Fill(radar.X, radar.Y - 1.0f, radar.W, 1.0f, 0x584B39u, 220);
		_Canvas->Fill(radar.X, radar.Y + radar.H, radar.W, 1.0f, 0x584B39u, 220);
	}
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


// Rolling net cashflow (harvested minus spent) per minute using existing house counters (read-only).
int Net_Flow_Per_Minute(HouseClass const * house)
{
	static HouseClass const * _net_house = nullptr;
	static int _net_frame[HUD_INCOME_RING] = {};
	static unsigned _net_gain[HUD_INCOME_RING] = {};
	static unsigned _net_spend[HUD_INCOME_RING] = {};
	static int _net_head = 0;
	static int _net_count = 0;
	static int _net_shown = 0;
	if (house == NULL) return(0);
	int const second = Frame / TICKS_PER_SECOND;
	if (_net_house != house || (_net_count > 0 && second < _net_frame[(_net_head + HUD_INCOME_RING - 1) % HUD_INCOME_RING])) {
		_net_house = house;
		_net_head = 0;
		_net_count = 0;
		_net_shown = 0;
	}
	int last = (_net_head + HUD_INCOME_RING - 1) % HUD_INCOME_RING;
	if (_net_count == 0 || second != _net_frame[last]) {
		_net_frame[_net_head] = second;
		_net_gain[_net_head] = house->HarvestedCredits;
		_net_spend[_net_head] = house->CreditsSpent;
		_net_head = (_net_head + 1) % HUD_INCOME_RING;
		_net_count = std::min(_net_count + 1, HUD_INCOME_RING);
		last = (_net_head + HUD_INCOME_RING - 1) % HUD_INCOME_RING;
		int const first = (_net_head + HUD_INCOME_RING - _net_count) % HUD_INCOME_RING;
		int const seconds = _net_frame[last] - _net_frame[first];
		if (seconds >= 5) {
			long long const delta = ((long long)_net_gain[last] - (long long)_net_gain[first]) - ((long long)_net_spend[last] - (long long)_net_spend[first]);
			_net_shown = (int)(delta * 60 / seconds);
		}
	}
	return(_net_shown);
}


/// buttons, and while no house is watched the house list stands in for the build controls.
/// </summary>
bool Piece_Shown(int index, int spectate)
{
	if (index == PIECE_ACTIVITY) return spectate != 0;
	if (index == PIECE_SIDES) return _LaidPalette;
	if (index == PIECE_SEARCH || index == PIECE_VIEW_TOGGLE) return _LaidPalette && spectate == 0;
	if (index == PIECE_EDITOR_GRID) return false;
	if (index >= PIECE_QUEUE && index < PIECE_QUEUE + HUD_QUEUE) return !_LaidPalette && spectate != 1;
	if (index == PIECE_TAB + LivePlay::GROUND_TAB || index == PIECE_TAB + LivePlay::FEATURES_TAB) return _LaidPalette && spectate == 0;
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
		return(index < PIECE_CARD || index >= PIECE_PAGER);
	}
	return(index != PIECE_HOUSELIST);
}


int Page_Count(void);
int Below_Editor_Bar(int top);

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
			if (index == PIECE_ACTIVITY) {
				float const heading = Activity_Row_Y(0) - ObserverCompare::HEADING;
				if (y < heading) part = -1 - int((y - piece.Y) / ObserverCompare::TIMER);
				else if (y >= Activity_Row_Y(0)) part = 1 + int((y - Activity_Row_Y(0)) / ObserverCompare::EVENT);
				if (part > _ObserverLayout.Events) return -1;
			} else if (index == PIECE_HOUSELIST && _Observer.Compare) {
				part = Compare_Hit(piece, x, y);
			} else if (index == PIECE_HOUSELIST) {
				for (int place = 0; place < _Observer.Pins.Count; ++place) {
					float const top = Watch_Row_Y(place);
					if (y >= top && y < top + _ObserverLayout.Pitch - ObserverCompare::ROW_GAP) part = _Observer.Pins.Order[place] + 1;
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
					int const place = line * layout.PerRow + cell - 1;
					if (place < count) {
						part = _Observer.Pins.Order[place] + 2;
					}
				}
			} else if (index == PIECE_SIDES) {
				SideRowStruct const row = (_LaidGround || _LaidFeatures) ? Kind_Row(_LaidSides) : Side_Row(_LaidSides);
				for (int side = 0; side < row.Count; side++) {
					HudPieceStruct const cell = Side_Cell(row, side);
					if (x >= cell.X && x < cell.X + cell.W && y >= cell.Y && y < cell.Y + cell.H) part = side + 1;
				}
			} else if (index == PIECE_SEARCH) {
				bool const on_clear = !LivePlay::Search_Text().empty()
					&& x >= piece.X + piece.W - LivePlay::SidebarCatalogMetrics::CLEAR_W;
				part = on_clear ? 2 : 1;
			} else if (index == PIECE_VIEW_TOGGLE) {
				part = 1;
			} else if (index == PIECE_CLOCK) {
				if (x < _ClockSplitX) {
					part = 1;
				}
			} else if (index == PIECE_PAGER) {
				if ((spectate == 1 ? _Observer.Pages : spectate ? _WatchPages : Page_Count()) <= 1) {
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


// Is the tool the one in the map editor's hand?
bool Tool_Is_On(int tool)
{
	if (_LaidGround) {
		return((tool == 1 && LivePlay::Ground::Is_Copy_Active()) || (tool == 2 && LivePlay::Ground::Is_Remove_Active()));
	}
	if (_LaidFeatures && tool == 2 && LivePlay::Objects::Is_Remove_Active()) {
		return(true);
	}
	LivePlay::Tool const hand = LivePlay::Tool_In_Hand();
	return((tool == 0 && hand == LivePlay::Tool::MOVE) || (tool == 1 && hand == LivePlay::Tool::COPY) || (tool == 2 && hand == LivePlay::Tool::REMOVE));
}


int Shown_Tab(void)
{
	return(_LaidPalette ? LivePlay::Palette_Tab() : Map.ActiveTab);
}


int Page_Count(void)
{
	if (_LaidPalette) {
		return(LivePlay::Palette_Pages());
	}
	return(std::max(1, (Map.Tab_Row_Count() + _Rows - 1) / _Rows));
}


int Page_Number(void)
{
	if (_LaidPalette) {
		return(LivePlay::Palette_Page() + 1);
	}
	return(std::min(Page_Count(), (Map.Column[0].TopIndex + _Rows - 1) / _Rows + 1));
}


// Does the build grid have more than one page, the player's own or a watched house's?
bool Strip_Paged(void)
{
	return(_LaidPalette || (Spectate_Mode() != 0 ? _WatchPages : Page_Count()) > 1);
}


/// <summary>
/// Turns the build grid by a whole page.
/// </summary>
bool Turn_Page(bool up)
{
	if (_LaidPalette) {
		int const page = LivePlay::Palette_Page() + (up ? -1 : 1);
		if (page < 0 || page >= LivePlay::Palette_Pages()) {
			return(false);
		}
		LivePlay::Want({LivePlay::Action::PAGE, up ? -1 : 1});
		return(true);
	}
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
	int const bw = (width + 127) & ~127;
	int const bh = (height + 127) & ~127;
	if (gadget.Image == nullptr || gadget.Image->Get_Width() < width || gadget.Image->Get_Height() < height) {
		delete gadget.Image;
		gadget.Image = new DSurface(bw, bh);
	}
	if (_Over == nullptr) {
		_Over = new ShellCanvasClass;
	}
	_Over->Set_Skin(Hud_Skin());
	return(_Over->Resize(std::max(_Over->Get_Width(), bw), std::max(_Over->Get_Height(), bh)));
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
		_Over->Text(boxw / 2.0f, 14.0f, "OBJECTIVE TIME LIMIT", SHELL_FONT_HUD_LABEL, 24.0f, label, SHELL_ALIGN_CENTER, 0.16f);
		char text[32];
		Format_Clock(text, seconds, "");
		Number(*_Over, boxw / 2.0f, 46.0f, text, SHELL_FONT_HUD_NUM, 76.0f, ink, SHELL_ALIGN_CENTER, alpha);
		float fraction = (_TimerTotal > 0) ? std::clamp((float)ticks / (float)_TimerTotal, 0.0f, 1.0f) : 0.0f;
		_Over->Fill(24.0f, boxh - 22.0f, boxw - 48.0f, 8.0f, flash ? SHELL_BLACK : SHELL_PANEL2);
		_Over->Fill(24.0f, boxh - 22.0f, (boxw - 48.0f) * fraction, 8.0f, ink);
		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, width, height, *_TimerGadget.Image, 0, 0);
	}

	_TimerGadget.X = Tactical_Screen_Rect().X + (Tactical_Screen_Rect().Width - width) / 2;
	_TimerGadget.Y = Below_Editor_Bar(Tactical_Screen_Rect().Y + (int)(28.0f * _Scale));
	_TimerGadget.Width = width;
	_TimerGadget.Height = height;
	_TimerGadget.IsArmed = true;
}


/// <summary>
/// Names the key a command is bound to at present, or nothing if it has none.
/// </summary>
std::string Command_Key(CommandClass const * command)
{
	if (command == NULL) {
		return(std::string());
	}
	struct KeyCacheEntry {
		uintptr_t Command;
		std::string Label;
	};
	static std::vector<KeyCacheEntry> cache;
	static int cached_count = -1;
	static int cached_frame = -1000;
	int const count = HotkeyCommands.Count();
	if (count != cached_count || Frame - cached_frame >= 60 || Frame < cached_frame) {
		cache.clear();
		cached_count = count;
		cached_frame = Frame;
	}
	uintptr_t const id = (uintptr_t)command;
	for (KeyCacheEntry const & entry : cache) {
		if (entry.Command == id) {
			return(entry.Label);
		}
	}
	std::string label;
	for (int index = 0; index < count; index++) {
		if (HotkeyCommands.Fetch_By_Position(index) == command) {
			char buffer[128];
			buffer[0] = '\0';
			Build_Hotkey_String((KeyNumType)HotkeyCommands.Fetch_ID_By_Position(index), buffer);
			Upper(buffer);
			label = buffer;
			break;
		}
	}
	cache.push_back({ id, label });
	return(label);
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
		case BAR_TAUNT:		return(Wheel_Taunt_Is_Open());
		case BAR_CHAT:		return(Wheel_Chat_Is_Open());
		case BAR_GIVE:		return(Wheel_Give_Is_Open());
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
		case BAR_GIVE:
			return(Give_Available());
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
/// Paints the command bar's metal casing, top sill, recessed group wells and inter-group dividers.
/// Shared unchanged between the battle bar and the editor's bottom bar.
/// </summary>
void Paint_Bar_Backdrop(float designw, float designh, float top, float high, std::vector<std::pair<float, float>> const & tabs, bool show_latency)
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	_BarCanvas->Reset_Transform();
	_BarCanvas->Clear_Clip();
	_BarCanvas->Clear(0x0A0B0Au);
	_BarCanvas->Set_Transform(_Scale, 0.0f, 0.0f);
	// FieldHUD oxidized metal grain casing + faction wash + continuous baked top sill trim.
	_BarCanvas->Tile_Image("HUD_METAL_GRAIN.PNG", 0.0f, 0.0f, designw, designh, 384.0f, 384.0f, 255);
	_BarCanvas->Fill(0.0f, 0.0f, designw, designh, tk.CasingTint, tk.CasingAlpha);
	_BarCanvas->Fill_Linear_Gradient(0.0f, 0.0f, designw, 24.0f, 0x000000u, 155, 0x000000u, 0, true, 1.0f);
	_BarCanvas->Fill_Linear_Gradient(0.0f, designh - 20.0f, designw, 20.0f, 0x000000u, 0, 0x000000u, 130, true, 1.0f);
	Draw_Panel_Sill(*_BarCanvas, tk.Atlas, 0.0f, 0.0f, designw, 10.0f);
	_BarCanvas->Fill(0.0f, designh - 2.0f, designw, 2.0f, tk.Edge, 220);
	for (size_t ti = 0; ti < tabs.size(); ti++) {
		std::pair<float, float> const & tab = tabs[ti];
		float const bx = tab.first - 4.0f;
		float const bw = (tab.second - tab.first) + 8.0f;
		Draw_Instrument_Well(*_BarCanvas, tk, bx, top - 2.0f, bw, high + 4.0f, 0.0f);
		if (show_latency && ti == 1 && Net_Latency_Active() && !_HeadSpectator) {
			NetLatencyRowType lat;
			Net_Latency_Row(PlayerPtr, lat);
			int const bars = LatencyView::Bars_For(lat.Band);
			unsigned const ccol = (bars >= 3) ? 0x71F473u : ((bars == 2) ? 0xFFBB4Fu : 0xFF6852u);
			Draw_Segment_Track(*_BarCanvas, tab.second - 34.0f, top + (high - 14.0f) * 0.5f, 30.0f, 14.0f, 4, bars / 4.0f, 0.0f, ccol, ccol, 0x34403Eu);
		}
		if (ti > 0) {
			float const gx = (tabs[ti - 1].second + tab.first) * 0.5f;
			_BarCanvas->Fill(gx - 1.0f, 18.0f, 2.0f, designh - 32.0f, 0x000000u, 145);
			_BarCanvas->Fill(gx + 1.0f, 18.0f, 1.0f, designh - 32.0f, 0xDDC59Au, 52);
		}
	}
	_BarCanvas->Sync();
	Copy_Canvas(*_BarCanvas, 0, 0, _BarWidth, _BarHeight, *_BarGadget.Image, 0, 0);
	_BarDirty = true;
}


/// <summary>
/// Lays out the editor's bottom bar from pure item specifications and repaints its plates.
/// </summary>
void Bar_Layout_Editor(std::vector<LivePlay::EditorBarItemSpec> const & specs, int opt_count, int const * order_bars, int order_count)
{
	if (_BarHeight <= 0 || _BarWidth <= 0 || _BarCanvas == nullptr || _BarGadget.Image == nullptr) {
		return;
	}
	float const designw = floorf(_BarWidth / _Scale);
	float const designh = floorf(_BarHeight / _Scale);
	LivePlay::EditorBarLayout const layout = LivePlay::Layout_Editor_Bar(designw, specs);
	_EditorBarShowWords = layout.ShowWords;

	for (int index = 0; index < BAR_COUNT; index++) {
		_BarPieces[index] = {};
	}
	for (int team = 0; team < HUD_TEAMS; team++) {
		_TeamPieces[team] = {};
		GpuShell_Clear_Hud_Cameo_Slot(HUD_CAMEO_SLOT_TEAM + team);
	}
	for (int i = 0; i < HUD_EDITOR_OPT_MAX; i++) {
		_EditorOptPieces[i] = {};
	}

	_BarPieces[BAR_OPTIONS] = {layout.Options.X, layout.Options.Y, layout.Options.W, layout.Options.H, 0, false};
	_BarPieces[BAR_SELECTION] = {layout.Selection.X, layout.Selection.Y, layout.Selection.W, layout.Selection.H, 0, false};

	_EditorOptCount = std::clamp(opt_count, 0, HUD_EDITOR_OPT_MAX);
	int const placed_opts = std::min(_EditorOptCount, (int)layout.Items.size());
	_EditorOptCount = placed_opts;
	for (int i = 0; i < placed_opts; i++) {
		LivePlay::BarBox const & b = layout.Items[(size_t)i];
		_EditorOptPieces[i] = {b.X, b.Y, b.W, b.H, 0, false};
	}
	if (order_bars != nullptr && order_count > 0) {
		int const avail = std::max(0, (int)layout.Items.size() - placed_opts);
		int const placed_orders = std::min(order_count, avail);
		for (int i = 0; i < placed_orders; i++) {
			int const bar = order_bars[i];
			if (bar < 0 || bar >= BAR_COUNT) continue;
			LivePlay::BarBox const & b = layout.Items[(size_t)(placed_opts + i)];
			_BarPieces[bar] = {b.X, b.Y, b.W, b.H, 0, false};
		}
	}

	Paint_Bar_Backdrop(designw, designh, 12.0f, 72.0f, layout.Groups, false);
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
	_BarCanvas->Set_Skin(Hud_Skin());
	if (!_BarCanvas->Resize(_BarWidth, _BarHeight)) {
		_BarHeight = 0;
		return;
	}
	if (_BarGadget.Image == nullptr || _BarGadget.Image->Get_Width() != _BarWidth || _BarGadget.Image->Get_Height() != _BarHeight) {
		delete _BarGadget.Image;
		_BarGadget.Image = new DSurface(_BarWidth, _BarHeight);
	}

	_BarHasOrders = Order_Modes_Available();
	_BarIsEditor = _LaidPalette && !_HeadSpectator;
	_EditorBarLayoutKey = 0;
	if (_BarIsEditor) {
		Bar_Layout_Editor({}, 0, nullptr, 0);
		return;
	}
	_EditorOptCount = 0;
	for (int i = 0; i < HUD_EDITOR_OPT_MAX; i++) {
		_EditorOptPieces[i] = {};
	}

	/*
	**	Functional groups, each drawn as a tab standing on the bottom edge, 40 u apart with no rules between:
	**	Options | System & comm | Selection + SelectType | Commands | Move modes | Segmented Stances | Toggles | flex void | Right-anchored Teams.
	*/
	float const top = 12.0f;
	float const high = 72.0f;
	float const selw = 420.0f;
	float const groupgap = BarFit::GroupGap;
	float const btngap = 8.0f;
	float const designw = floorf(_BarWidth / _Scale);
	float const designh = floorf(_BarHeight / _Scale);
	float widths[BAR_COUNT];
	for (int index = 0; index < BAR_COUNT; index++) {
		if (index == BAR_SELECTION) {
			widths[index] = selw;
		} else if (Bar_Is_Order_Mode(index) && !_BarHasOrders) {
			widths[index] = 0.0f;
		} else if (index == BAR_OPTIONS) {
			widths[index] = BarFit::OptionsSize;
		} else {
			widths[index] = 72.0f;
		}
	}

	for (int index = 0; index < BAR_COUNT; index++) {
		_BarPieces[index].X = 0.0f;
		_BarPieces[index].Y = top;
		_BarPieces[index].W = 0.0f;
		_BarPieces[index].H = high;
		_BarPieces[index].IsValid = false;
	}

	std::vector<std::pair<float, float>> tabs;
	float x = 24.0f;
	float group_left = x;
	float last_right = x;
	auto place_btn = [&](int idx, float after_gap) {
		_BarPieces[idx].X = x;
		_BarPieces[idx].Y = top;
		_BarPieces[idx].W = widths[idx];
		_BarPieces[idx].H = high;
		_BarPieces[idx].IsValid = false;
		last_right = x + widths[idx];
		x += widths[idx] + after_gap;
	};
	auto close_group = [&]() {
		tabs.push_back(std::make_pair(group_left, last_right));
	};
	auto end_group = [&]() {
		close_group();
		x = last_right + groupgap;
		group_left = x;
	};

	// 1. Options, alone, 72 x 72 u without a label
	place_btn(BAR_OPTIONS, btngap);
	end_group();

	// 2. System & comm: Diplomacy, Give credits, Chat, Taunt, Beacon (+ latency meter when active).
	place_btn(BAR_DIPLOMACY, btngap);
	place_btn(BAR_GIVE, btngap);
	place_btn(BAR_CHAT, btngap);
	place_btn(BAR_TAUNT, btngap);
	place_btn(BAR_BEACON, Net_Latency_Active() ? 42.0f : btngap);
	if (Net_Latency_Active()) {
		last_right += 34.0f;
	}
	end_group();

	// 3. Selection: SEL readout + Select Type
	place_btn(BAR_SELECTION, btngap);
	place_btn(BAR_SELECTTYPE, btngap);
	end_group();

	if (_BarHasOrders) {
		// 4. One-shot commands: Stop, Scatter, Deploy
		place_btn(BAR_STOP, btngap);
		place_btn(BAR_SCATTER, btngap);
		place_btn(BAR_DEPLOY, btngap);
		end_group();

		// 5. Armed move modes: Attack-move, Reverse
		place_btn(BAR_ATTACKMOVE, btngap);
		place_btn(BAR_REVERSE, btngap);
		end_group();

		// 6. Joined 4-cell segmented Stance control (0 u internal gap): Aggressive, Guard, Hold ground, Hold fire
		place_btn(BAR_AGGRESSIVE, 0.0f);
		place_btn(BAR_GUARD, 0.0f);
		place_btn(BAR_HOLDGROUND, 0.0f);
		place_btn(BAR_HOLDFIRE, btngap);
		end_group();

		// 7. Behaviour toggles: Scout, Prone
		place_btn(BAR_SCOUT, btngap);
		place_btn(BAR_PRONE, 0.0f);
		close_group();
	} else {
		// Classic orders: Guard, Stop, Scatter, Deploy
		place_btn(BAR_GUARD, btngap);
		place_btn(BAR_STOP, btngap);
		place_btn(BAR_SCATTER, btngap);
		place_btn(BAR_DEPLOY, 0.0f);
		close_group();
	}

	float const gapw = 6.0f;
	float const right_limit = designw - 24.0f;
	float const least_cell = 36.0f;

	// Where the control groups do not fit even at their least width (4:3 and 5:4 screens), the buttons and the
	// selection readout left of them narrow just enough. Gaps keep their size.
	float const excess = last_right + groupgap + least_cell * HUD_TEAMS + gapw * (HUD_TEAMS - 1) - right_limit;
	if (excess > 0.0f) {
		float sum = 0.0f;
		for (HudPieceStruct const & piece : _BarPieces) sum += piece.W;
		float const factor = BarFit::Shrink_Factor(sum, excess);
		float xs[BAR_COUNT];
		float cuts[BAR_COUNT];
		for (int i = 0; i < BAR_COUNT; i++) {
			xs[i] = _BarPieces[i].X;
			cuts[i] = _BarPieces[i].W - floorf(_BarPieces[i].W * factor);
		}
		auto moved = [&](float at) {
			float result = at;
			for (int i = 0; i < BAR_COUNT; i++) {
				if (cuts[i] > 0.0f && xs[i] < at) result -= cuts[i];
			}
			return(result);
		};
		for (int i = 0; i < BAR_COUNT; i++) {
			if (_BarPieces[i].W <= 0.0f) continue;
			_BarPieces[i].X = moved(xs[i]);
			_BarPieces[i].W -= cuts[i];
		}
		for (auto & tab : tabs) {
			tab = std::make_pair(moved(tab.first), moved(tab.second));
		}
		last_right = moved(last_right);
	}

	float const left_end = last_right;

	// Right-anchored Control Groups 1..9 at the right edge.
	{
		float const room = std::max(0.0f, right_limit - (left_end + groupgap));
		float const cell = BarFit::Team_Cell(room, HUD_TEAMS, gapw, least_cell, HUD_TEAM_WIDTH);
		float const rowwidth = cell * HUD_TEAMS + gapw * (HUD_TEAMS - 1);
		float tx = BarFit::Teams_Left(left_end, right_limit, rowwidth);
		tabs.push_back(std::make_pair(tx, tx + rowwidth));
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

	if (_HeadSpectator) {
		tabs.clear();
		for (auto & item : _BarPieces) item = {};
		for (auto & item : _TeamPieces) item = {};
		x = group_left = 24;
		place_btn(BAR_OPTIONS, btngap);
		place_btn(BAR_CHAT, btngap);
		end_group();
		// The eye is square; the readout in the middle takes what the ten buttons with a word leave.
		float const room = designw - x - high - 8 * btngap - 3 * groupgap - 24;
		float const unit = floorf(std::min(std::clamp((room - 740) / 10, 120.0f, 184.0f), (room - 300) / 10));
		for (int i = 0; i < OBS_COUNT; ++i) {
			float w = i == OBS_ALL ? high : i == OBS_INFO ? room - 10 * unit : unit;
			_ObserverButtons[i] = {x, top, w, high, 0, false};
			last_right = x + w;
			x = last_right + btngap;
			if (i == OBS_FOLLOW || i == OBS_INFO || i == OBS_NEWER || i == OBS_BACK) end_group();
		}
	}
	Paint_Bar_Backdrop(designw, designh, top, high, tabs, true);
}


void Bar_End_Piece(HudPieceStruct & piece)
{
	_BarCanvas->Clear_Clip();
	_BarCanvas->Sync();
	piece.IsValid = true;
	Rect rect = Piece_Rect(piece);
	Copy_Canvas(*_BarCanvas, rect.X, rect.Y, rect.Width, rect.Height, *_BarGadget.Image, rect.X, rect.Y);
	_BarDirty = true;
}


// Half-second steps of the taunt wait still to run, 0 to 10; the button redraws only when it changes.
unsigned Bar_Cooldown_Steps(int index)
{
	if (index != BAR_TAUNT || !Bar_Is_Enabled(index)) {
		return(0);
	}
	return((Taunt_Cooldown_Ms() + 499) / 500);
}


/// <summary>
/// Cuts the top-right corner of a bar cell: 12 u at 45 degrees, in the tab's ground, with the cell's frame
/// colour along the cut edge (none for a cell without a frame).
/// </summary>
void Bar_Notch(HudPieceStruct const & piece, bool framed, unsigned frame)
{
	float const cut = 5.0f;		// FieldHUD subtle 3em keycap shoulder bevel.
	float const right = piece.X + piece.W;
	float const triangle[6] = {right - cut, piece.Y, right, piece.Y, right, piece.Y + cut};
	_BarCanvas->Polygon_Any(triangle, 3, 0x0A0B0Au);
	if (framed) {
		_BarCanvas->Line(right - cut, piece.Y + 0.5f, right - 0.5f, piece.Y + cut, 1.0f, frame, 145);
	}
}


void Paint_Bar_Button(int index, bool on, bool enabled, bool hover, bool partial = false)
{
	HudPieceStruct & piece = _BarPieces[index];
	if (piece.W <= 0.0f) {
		piece.IsValid = true;
		return;
	}
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	bool const segmented = _BarHasOrders && (index == BAR_AGGRESSIVE || index == BAR_GUARD || index == BAR_HOLDGROUND || index == BAR_HOLDFIRE);
	int const ink_alpha = enabled ? 255 : 95;
	// FieldHUD rule: grayscale/muted neutral when inactive, luminous --lit/--accent when active!
	unsigned const ink = !enabled ? 0x7A7E7Cu : (on ? tk.Lit : (hover ? 0xF4F6F2u : 0xD0D3CCu));
	_BarCanvas->Set_Transform(_Scale, 0.0f, 0.0f);
	_BarCanvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	if (index == BAR_OPTIONS) {
		Draw_Keycap_Slice(*_BarCanvas, tk.Atlas, 0, piece.X + 1.0f, piece.Y + 2.0f, piece.W - 2.0f, piece.H - 4.0f, false, enabled ? 255 : 140);
		if (hover && enabled) _BarCanvas->Fill(piece.X + 1.0f, piece.Y + 2.0f, piece.W - 2.0f, piece.H - 4.0f, 0xFFFFFFu, 36);
		float const gear = piece.H * 0.56f;
		if (!Draw_Studio_Icon(*_BarCanvas, SICON_GEAR, piece.X + (piece.W - gear) * 0.5f, piece.Y + (piece.H - gear) * 0.5f, gear, hover && enabled, false, ink_alpha)) {
			Draw_Glyph(*_BarCanvas, GLYPH_GEAR, piece.X + (piece.W - gear) / 2.0f, piece.Y + (piece.H - gear) / 2.0f, gear, hover ? tk.Lit : 0xE5E8DCu, 0x1E2223u, ink_alpha);
		}
		Bar_Notch(piece, false, 0);
		Bar_End_Piece(piece);
		return;
	}
	float const inset_top = on ? 4.0f : 2.0f;
	Draw_Keycap_Slice(*_BarCanvas, tk.Atlas, index, piece.X + 1.0f, piece.Y + inset_top, piece.W - 2.0f, piece.H - inset_top - 2.0f, false, enabled ? 255 : 135);
	_BarCanvas->Fill_Linear_Gradient(piece.X + 1.0f, piece.Y + inset_top, piece.W - 2.0f, piece.H - inset_top - 2.0f, on ? tk.Active : 0x080A0Au, on ? 72 : 45, on ? tk.Active : 0x06070Au, on ? 115 : 108, true, 1.0f);
	if (hover && enabled && !on) {
		_BarCanvas->Fill(piece.X + 1.0f, piece.Y + inset_top, piece.W - 2.0f, piece.H - inset_top - 2.0f, 0xFFFFFFu, 30);
	}
	float const icon_yoff = on ? 2.0f : 0.0f;
	int const sicon = (index == BAR_GIVE) ? SICON_GIVE : Studio_Icon_For_Glyph(_BarDefs[index].Glyph);
	float const isz = std::min(piece.W, piece.H) * 0.58f;
	if (sicon < 0 || !Draw_Studio_Icon(*_BarCanvas, sicon, piece.X + (piece.W - isz) * 0.5f, piece.Y + (piece.H - isz) * 0.5f + icon_yoff, isz, on || (hover && enabled), false, ink_alpha)) {
		if (index == BAR_GIVE) {
			auto mix = [ink_alpha](int shift) -> unsigned {
				int const from = (int)((0x16191Au >> shift) & 0xFF);
				int const to = (int)((0xD0D3CCu >> shift) & 0xFF);
				return((unsigned)((to * ink_alpha + from * (255 - ink_alpha)) / 255) << shift);
			};
			Hud_Icon_Draw(*_BarCanvas, HudIcon::Find("coin"), piece.X + piece.W / 2.0f, piece.Y + piece.H / 2.0f + icon_yoff, 1.8f, enabled ? ink : (mix(16) | mix(8) | mix(0)));
		} else {
			Draw_Icon(*_BarCanvas, _BarDefs[index].Glyph, piece.X, piece.Y + icon_yoff, piece.W, piece.H, ink, 0x16191Au, 0.56f, ink_alpha);
		}
	}
	if (on) {
		_BarCanvas->Fill(piece.X, piece.Y + piece.H - 4.0f, piece.W, 4.0f, tk.Lit);
	} else if (partial && enabled) {
		for (float dx = 0.0f; dx < piece.W; dx += 12.0f) {
			_BarCanvas->Fill(piece.X + dx, piece.Y + piece.H - 4.0f, std::min(6.0f, piece.W - dx), 4.0f, tk.Accent);
		}
	}
	unsigned wait = Bar_Cooldown_Steps(index);
	if (wait > 0) {
		// Flush at button bottom (wheel.css:29) so it never overlaps the icon.
		float const room = piece.W - 4.0f;
		_BarCanvas->Fill(piece.X + 2.0f, piece.Y + piece.H - 3.0f, room, 3.0f, 0x1A1E1Fu, 210);
		_BarCanvas->Fill(piece.X + 2.0f, piece.Y + piece.H - 3.0f, room * (float)std::min(wait, 10u) / 10.0f, 3.0f, tk.Accent);
	}
	{
		std::string chip = Options.ShowKeyHints ? Command_Key(Bar_Command(index)) : std::string();
		if (!chip.empty() && chip.size() <= 3) {
			float const inset = (!segmented || index == BAR_HOLDFIRE) ? BarFit::ButtonCut + 4.0f : 4.0f;
			float chipw = _BarCanvas->Measure(chip.c_str(), SHELL_FONT_HUD_NUM, 15.0f) + 8.0f;
			_BarCanvas->Fill(piece.X + piece.W - chipw - inset, piece.Y + 4.0f, chipw, 20.0f, 0x050607u, 205);
			_BarCanvas->Text(piece.X + piece.W - chipw / 2.0f - inset, piece.Y + 5.0f, chip.c_str(), SHELL_FONT_HUD_NUM, 15.0f, enabled ? tk.Accent : SHELL_MUTED, SHELL_ALIGN_CENTER, 0.0f, ink_alpha);
		}
	}
	if (segmented) {
		if (index != BAR_AGGRESSIVE) {
			_BarCanvas->Fill(piece.X, piece.Y + 4.0f, 1.5f, piece.H - 8.0f, 0x000000u, 150);
		}
		if (on || (hover && enabled)) {
			_BarCanvas->Frame(piece.X, piece.Y, piece.W, piece.H, 1.5f, on ? tk.Lit : SHELL_WHITE);
		}
		if (index == BAR_HOLDFIRE) {
			Bar_Notch(piece, on || (hover && enabled), on ? tk.Lit : 0);
		}
	} else {
		if (on || (hover && enabled)) {
			_BarCanvas->Frame(piece.X, piece.Y, piece.W, piece.H, 1.5f, on ? tk.Lit : SHELL_WHITE);
		}
		Bar_Notch(piece, on || (hover && enabled), on ? tk.Lit : 0);
	}
	Bar_End_Piece(piece);
}


/// <summary>
/// Paints the FieldHUD selection readout: dark recessed well with zero "SEL" / "NOTHING SELECTED" text when empty.
/// </summary>
void Paint_Bar_Selection(void)
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	HudPieceStruct & piece = _BarPieces[BAR_SELECTION];
	_BarCanvas->Set_Transform(_Scale, 0.0f, 0.0f);
	_BarCanvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	Draw_Instrument_Well(*_BarCanvas, tk, piece.X, piece.Y, piece.W, piece.H, 0.0f);
	bool const any = _SelCount > 0;
	_SelIsScrolling = false;
	if (!any) {
		GpuShell_Clear_Hud_Cameo_Slot(HUD_CAMEO_SLOT_SEL);
		Bar_End_Piece(piece);
		return;
	}
	float const wellw = 96.0f;
	_BarCanvas->Fill(piece.X, piece.Y, wellw, piece.H, 0x050607u, 220);
	std::string const base_stem = (_SelType != NULL) ? Cameo_Stem_Resolved(_SelType, _SelNodCameo) : std::string();
	ShapeSet const * const sel_shape = (_SelType != NULL) ? Sidebar_Cameo_Resolved(_SelType, _SelNodCameo) : nullptr;
	std::string const base_anim_stem = (_SelType != NULL) ? Lookup_Cameo_Stem(base_stem.c_str(), sel_shape) : std::string();
	std::vector<std::string> const state_stems = HudUnitStatus::Candidate_Cameo_Stems(
		!base_anim_stem.empty() ? base_anim_stem : base_stem, _SelStatus);

	HudCameoStruct const * cameo = nullptr;
	for (size_t si = 0; si + 1 < state_stems.size() && cameo == nullptr; ++si) {
		cameo = Fetch_Cameo(state_stems[si].c_str(), nullptr);
	}
	if (cameo == nullptr && _SelType != NULL) {
		if (LivePlay::Active()) {
			HouseClass const * const sel_house = (CurrentObject.Count() > 0 && CurrentObject[0] != nullptr)
				? CurrentObject[0]->Owner_HouseClass()
				: PlayerPtr;
			bool const look_alike = Is_Editor_Look_Alike(Editor_Tab_For_Techno(_SelType), _SelType, sel_house);
			if (!look_alike && !Is_Placeholder_Cameo_Stem(base_stem) && Stem_Has_Art(base_stem)) {
				cameo = Fetch_Cameo(base_stem.c_str(), sel_shape);
			} else {
				std::string ed_stem;
				ShapeSet const * ed_shape = nullptr;
				Resolve_Editor_Techno_Cameo(_SelType, sel_house, ed_stem, ed_shape, look_alike);
				cameo = Fetch_Cameo(ed_stem.c_str(), ed_shape);
			}
		} else {
			cameo = Fetch_Cameo(base_stem.c_str(), sel_shape);
		}
	}
	if (cameo != nullptr) {
		Draw_Cameo(*_BarCanvas, *cameo, false, piece.X + 2.0f, piece.Y + 1.0f, wellw - 2.0f, piece.H - 2.0f);
		if (_SelRank > 0) {
			Draw_Cameo_Rank(*_BarCanvas, _SelRank, piece.X + 2.0f, piece.Y + 1.0f, wellw - 2.0f, piece.H - 2.0f);
		}
	}
	auto draw_repair_badge = [&](ShellCanvasClass & canvas) {
		if (!_SelRepairing || _SelStatus.Count >= HudUnitStatus::MAX_BADGES) return;
		float const bsz = 24.0f;
		float const gap = 3.0f;
		float const bw_edge = 1.35f;
		float const pad = std::max(2.0f, bsz * 0.14f);
		float const bx = (piece.X + wellw - 3.0f) - bsz - _SelStatus.Count * (bsz + gap);
		float const by = (piece.Y + piece.H - 3.0f) - bsz;
		canvas.Fill(bx, by, bsz, bsz, 0x07090Cu, 232);
		canvas.Fill(bx + bw_edge, by + bw_edge, bsz - bw_edge * 2.0f, 1.5f, 0xFFFFFFu, 36);
		Draw_Glyph(canvas, GLYPH_REPAIR, bx + pad, by + pad, bsz - pad * 2.0f, 0xF1B238u, 0x07090Cu);
		canvas.Frame(bx, by, bsz, bsz, bw_edge, 0xF1B238u, 225);
	};
	if (_SelStatus.Count > 0) {
		Draw_Status_Badges(*_BarCanvas, _SelStatus, piece.X + wellw - 3.0f, piece.Y + piece.H - 3.0f, 24.0f, 3.0f, 1.35f);
	}
	draw_repair_badge(*_BarCanvas);
	_BarCanvas->Fill(piece.X, piece.Y, 4.0f, piece.H, tk.Edge);
	_BarCanvas->Fill(piece.X + wellw, piece.Y, 2.0f, piece.H, 0xFFFFFFu, 28);

	// Register GPU DDS animated cameo for the D9 selection well: animates on unit/group selection
	// (prefers live state variant <STEM>_ATK/_PRONE/_MOVE/_HOLD/_HEAL/_HARV, falling back to default).
	{
		std::string anim_stem;
		if (_SelType != NULL && GpuShell_Ready()) {
			for (std::string const & cand : state_stems) {
				if (Ensure_Anim_Cameo_Loaded(cand)) {
					anim_stem = cand;
					break;
				}
			}
		}
		float const cx0 = piece.X + 2.0f;
		float const cy0 = piece.Y + 1.0f;
		float const cw = wellw - 2.0f;
		float const ch = piece.H - 2.0f;
		int const bx = (int)floorf(cx0 * _Scale);
		int const by = (int)floorf(cy0 * _Scale);
		int const bw = std::max(1, (int)lroundf(cw * _Scale));
		int const bh = std::max(1, (int)lroundf(ch * _Scale));
		if (_BarGadget.Width > 0 && !anim_stem.empty() && Ensure_Cameo_Overlay_Canvas(bw, bh)) {
			_CameoOvCanvas->Clear_Transparent();
			_CameoOvCanvas->Set_Transform(_Scale, -(float)bx, -(float)by);
			_CameoOvCanvas->Set_Clip(cx0, cy0, cw, ch);
			if (_SelRank > 0) {
				Draw_Cameo_Rank(*_CameoOvCanvas, _SelRank, cx0, cy0, cw, ch);
			}
			if (_SelStatus.Count > 0) {
				Draw_Status_Badges(*_CameoOvCanvas, _SelStatus, piece.X + wellw - 3.0f, piece.Y + piece.H - 3.0f, 24.0f, 3.0f, 1.35f);
			}
			draw_repair_badge(*_CameoOvCanvas);
			_CameoOvCanvas->Fill(piece.X, piece.Y, 4.0f, piece.H, tk.Edge);
			_CameoOvCanvas->Sync();
			int const sx_off = (!Options.IsSidebarOnRight && SidebarSurface != nullptr) ? SidebarSurface->Get_Width() : 0;
			GpuShell_Set_Hud_Cameo_Slot(HUD_CAMEO_SLOT_SEL, anim_stem.c_str(), sx_off + _BarGadget.X + bx, _BarGadget.Y + by, bw, bh,
				true, _CameoOvCanvas->Get_Pixels(), _CameoOvCanvas->Get_Width(), bw, bh);
		} else {
			GpuShell_Clear_Hud_Cameo_Slot(HUD_CAMEO_SLOT_SEL);
		}
	}

	char text[32];
	float const left = piece.X + wellw + 12.0f;
	float countw = Number_Width(*_BarCanvas, "x000", SHELL_FONT_HUD_NUM, 26.0f);
	float right = piece.X + piece.W - 12.0f;
	if (_SelCount > 1) {		// A single unit needs no count.
		right -= countw + 12.0f;
		sprintf(text, "x%d", _SelCount);
		Number(*_BarCanvas, piece.X + piece.W - 12.0f, piece.Y + 19.0f, text, SHELL_FONT_HUD_NUM, 26.0f, tk.Accent, SHELL_ALIGN_RIGHT);
		_BarCanvas->Fill(right + 6.0f, piece.Y + 10.0f, 1.5f, piece.H - 20.0f, 0xFFFFFFu, 26);
	}

	float room = right - left;
	float size = Fit_Size(*_BarCanvas, _SelName, SHELL_FONT_HUD_LABEL, 24.0f, 16.0f, room);
	float namew = _BarCanvas->Measure(_SelName, SHELL_FONT_HUD_LABEL, size);
	float nametop = piece.Y + 6.0f + (24.0f - size) * 0.5f;
	if (namew <= room) {
		_BarCanvas->Text(left, nametop, _SelName, SHELL_FONT_HUD_LABEL, size, SHELL_WHITE);
	} else {
		_SelIsScrolling = true;
		float span = namew + 60.0f;
		float shift = fmodf((timeGetTime() / 120) * 4.0f, span);
		_BarCanvas->Set_Clip(left, piece.Y + 2.0f, room, 38.0f);
		_BarCanvas->Text(left - shift, nametop, _SelName, SHELL_FONT_HUD_LABEL, size, SHELL_WHITE);
		_BarCanvas->Text(left - shift + span, nametop, _SelName, SHELL_FONT_HUD_LABEL, size, SHELL_WHITE);
		_BarCanvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	}

	float percentw = Number_Width(*_BarCanvas, "100%", SHELL_FONT_HUD_NUM, 19.0f);
	float powerw = Power_Figure_Width(*_BarCanvas, _SelPlus, _SelMinus, 19.0f);
	float barw = std::max(20.0f, room - percentw - 12.0f - (powerw > 0.0f ? powerw + 14.0f : 0.0f));
	if (powerw > 0.0f) {
		Draw_Power_Figure(*_BarCanvas, right - percentw - 12.0f - powerw, piece.Y + 39.0f, _SelPlus, _SelMinus, 19.0f, SHELL_GREEN, SHELL_RED);
	}
	unsigned health = Health_Ink(_SelHealth);
	_BarCanvas->Fill(left, piece.Y + 47.0f, barw, 10.0f, 0x050607u);
	_BarCanvas->Fill(left, piece.Y + 47.0f, barw * _SelHealth / 100.0f, 10.0f, health);
	sprintf(text, "%d%%", _SelHealth);
	Number(*_BarCanvas, right, piece.Y + 40.0f, text, SHELL_FONT_HUD_NUM, 19.0f, 0xC7CCBFu, SHELL_ALIGN_RIGHT);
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
	int typenod[HUD_TEAMS][12] = {};
	bool typefirstnod[HUD_TEAMS][12] = {};
	int typeranks[HUD_TEAMS][12];
	for (int t = 0; t < HUD_TEAMS; t++) {
		for (int s = 0; s < 12; s++) {
			typeranks[t][s] = -1;
		}
	}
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
		int const obj_rank = VeteranLogic::Cameo_Rank_Of(object->Veterancy.Experience);
		bool const obj_nod = ProductionFaction::Nod_Cameo_For_Object(*object);
		for (int slot = 0; slot < 12; slot++) {
			if (types[team][slot] == type || types[team][slot] == NULL) {
				if (types[team][slot] == NULL) {
					typefirstnod[team][slot] = obj_nod;
				}
				types[team][slot] = type;
				typecounts[team][slot]++;
				if (obj_nod) typenod[team][slot]++;
				typeranks[team][slot] = VeteranLogic::Combine_Selection_Rank(typeranks[team][slot], obj_rank);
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
		entry.NodCameo = false;
		entry.Rank = 0;
		int best = 0;
		for (int slot = 0; slot < 12; slot++) {
			if (typecounts[team][slot] > best) {
				best = typecounts[team][slot];
				entry.Type = types[team][slot];
				int const gdi = typecounts[team][slot] - typenod[team][slot];
				entry.NodCameo = typenod[team][slot] != gdi ? typenod[team][slot] > gdi : typefirstnod[team][slot];
				entry.Rank = std::max(0, typeranks[team][slot]);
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
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	if (entry.Count <= 0) {
		GpuShell_Clear_Hud_Cameo_Slot(HUD_CAMEO_SLOT_TEAM + team);
		_BarCanvas->Fill(piece.X, piece.Y, piece.W, piece.H, 0x060908u, 115);
		char label[8];
		sprintf(label, "%d", team + 1);
		Number(*_BarCanvas, piece.X + piece.W * 0.5f, piece.Y + (piece.H - 22.0f) * 0.5f, label, SHELL_FONT_HUD_NUM, 22.0f, tk.Dim, SHELL_ALIGN_CENTER);
		_BarCanvas->Fill(piece.X + piece.W * 0.26f, piece.Y + piece.H - 2.0f, piece.W * 0.48f, 1.5f, hover ? SHELL_WHITE : tk.Edge, hover ? 220 : 185);
		Bar_End_Piece(piece);
		return;
	}
	// Unified occupied team tab (hud.css:342-350): full-bleed cameo (grayscale static frame 0 unselected,
	// animated GPU DDS cameo when selected), top-left Oxanium digit, bottom-right xN, --lit active bar.
	_BarCanvas->Fill(piece.X, piece.Y, piece.W, piece.H, entry.IsSelected ? tk.InstTop : 0x090B0Cu, 235);
	std::string const team_stem = (entry.Type != NULL) ? Cameo_Stem_Resolved(entry.Type, entry.NodCameo) : std::string();
	ShapeSet const * const team_shape = (entry.Type != NULL) ? Sidebar_Cameo_Resolved(entry.Type, entry.NodCameo) : nullptr;
	HudCameoStruct const * cameo = (entry.Type != NULL) ? Fetch_Cameo(team_stem.c_str(), team_shape) : nullptr;
	bool const has_cameo_area = (piece.W >= 48.0f);
	if (cameo != nullptr && has_cameo_area) {
		if (entry.IsSelected) {
			Draw_Cameo(*_BarCanvas, *cameo, false, piece.X, piece.Y, piece.W, piece.H);
		} else {
			Draw_Cameo_Grayscale(*_BarCanvas, *cameo, piece.X, piece.Y, piece.W, piece.H);
		}
	}
	auto paint_team_overlays = [&](ShellCanvasClass & canvas, bool include_scrim) {
		if (include_scrim) {
			canvas.Fill_Linear_Gradient(piece.X, piece.Y, piece.W, piece.H, 0x000000u, 130, 0x000000u, 165, true, 1.0f);
			if (entry.Rank > 0) {
				Draw_Cameo_Rank(canvas, entry.Rank, piece.X, piece.Y, piece.W, piece.H, true, !entry.IsSelected);
			}
		}
		if (entry.IsSelected) {
			canvas.Fill(piece.X, piece.Y, piece.W, piece.H, tk.Active, 46);
		}
		char text[16];
		sprintf(text, "%d", team + 1);
		canvas.Fill(piece.X + 2.0f, piece.Y + 2.0f, 20.0f, 20.0f, 0x040707u, 195);
		Number(canvas, piece.X + 12.0f, piece.Y + 2.0f, text, SHELL_FONT_HUD_NUM, 16.0f, entry.IsSelected ? tk.Lit : 0xF3F5EDu, SHELL_ALIGN_CENTER);
		sprintf(text, "x%d", entry.Count);
		float const chipw = canvas.Measure(text, SHELL_FONT_HUD_NUM, 14.0f) + 6.0f;
		canvas.Fill(piece.X + piece.W - chipw - 2.0f, piece.Y + piece.H - 22.0f, chipw, 17.0f, 0x040707u, 200);
		canvas.Text(piece.X + piece.W - 5.0f, piece.Y + piece.H - 22.0f, text, SHELL_FONT_HUD_NUM, 14.0f, entry.IsSelected ? tk.Accent : 0xDAD7CFu, SHELL_ALIGN_RIGHT);
		if (flash) {
			canvas.Frame(piece.X, piece.Y, piece.W, piece.H, 2.0f, SHELL_RED);
		} else if (entry.IsSelected) {
			canvas.Fill(piece.X, piece.Y + piece.H - 4.0f, piece.W, 4.0f, tk.Lit);
			canvas.Frame(piece.X, piece.Y, piece.W, piece.H, 1.5f, tk.Lit, 195);
		} else if (hover) {
			canvas.Frame(piece.X, piece.Y, piece.W, piece.H, 1.5f, SHELL_WHITE);
		}
		bool const framed = flash || entry.IsSelected || hover;
		unsigned const notch_col = flash ? SHELL_RED : (entry.IsSelected ? tk.Lit : SHELL_WHITE);
		float const cut = 5.0f;
		float const right = piece.X + piece.W;
		float const triangle[6] = {right - cut, piece.Y, right, piece.Y, right, piece.Y + cut};
		canvas.Polygon_Any(triangle, 3, 0x0A0B0Au);
		if (framed) {
			canvas.Line(right - cut, piece.Y + 0.5f, right - 0.5f, piece.Y + cut, 1.0f, notch_col, 145);
		}
	};
	paint_team_overlays(*_BarCanvas, cameo != nullptr && has_cameo_area);

	// Bottom bar squad/team tabs animate ONLY when that group is selected (static frame 0 grayscale when unselected).
	if (entry.IsSelected && entry.Type != NULL && has_cameo_area && _BarGadget.Width > 0 && GpuShell_Ready()) {
		std::string const anim_stem = Lookup_Cameo_Stem(team_stem.c_str(), team_shape);
		int const bx = (int)floorf(piece.X * _Scale);
		int const by = (int)floorf(piece.Y * _Scale);
		int const bw = std::max(1, (int)lroundf(piece.W * _Scale));
		int const bh = std::max(1, (int)lroundf(piece.H * _Scale));
		if (!anim_stem.empty() && Ensure_Anim_Cameo_Loaded(anim_stem) && Ensure_Cameo_Overlay_Canvas(bw, bh)) {
			_CameoOvCanvas->Clear_Transparent();
			_CameoOvCanvas->Set_Transform(_Scale, -(float)bx, -(float)by);
			_CameoOvCanvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
			paint_team_overlays(*_CameoOvCanvas, true);
			_CameoOvCanvas->Sync();
			int const sx_off = (!Options.IsSidebarOnRight && SidebarSurface != nullptr) ? SidebarSurface->Get_Width() : 0;
			GpuShell_Set_Hud_Cameo_Slot(HUD_CAMEO_SLOT_TEAM + team, anim_stem.c_str(), sx_off + _BarGadget.X + bx, _BarGadget.Y + by, bw, bh,
				true, _CameoOvCanvas->Get_Pixels(), _CameoOvCanvas->Get_Width(), bw, bh);
		} else {
			GpuShell_Clear_Hud_Cameo_Slot(HUD_CAMEO_SLOT_TEAM + team);
		}
	} else {
		GpuShell_Clear_Hud_Cameo_Slot(HUD_CAMEO_SLOT_TEAM + team);
	}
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
		case BAR_GIVE:
			if (Session.Type == GAME_NORMAL) return("Credits can be given in skirmish and network games only.");
			if (TeamFunds::Is_Shared()) return("Allies share their credits in this match: there is nothing to give.");
			return("You have no ally to give credits to.");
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


void Observer_Refresh()
{
	auto & panel = _Observer;
	panel.Sample = -100;
	panel.Page = 0;
	panel.Filter = -1;
	panel.Offset = 0;
	++panel.Revision;
}


void Observer_Compare(bool enable)
{
	auto & panel = _Observer;
	if (enable && !panel.Pins.Select(Observer_Slot(Observer_View_House()))) return;
	panel.Compare = enable;
	if (enable) panel.View = ObserverCompare::OVERVIEW;
	Observer_Refresh();
}


void Observer_View_Tab(ObserverCompare::View view)
{
	_Observer.View = view;
	_Observer.Sample = -100;
	_Observer.Page = 0;
}


void Observer_Group()
{
	auto & pins = _Observer.Pins;
	if (!pins.CanGroup) return;
	pins.Teams = !pins.Teams;
	pins.Select(-1);
	Observer_Refresh();
}


void Observer_Select(int slot)
{
	if (slot >= _Observer.Count) return;
	HouseClass * house = slot >= 0 ? _Observer.Stats[slot].House : nullptr;
	bool const center = house && house == Observer_View_House() && !_Observer.Compare;
	Observer_Compare(false);
	Observer_View_Watch(house);
	if (center) Observer_Camera_Base(house);
}


int Observer_Best_Fight()
{
	int best = -1;
	int priority = 0;
	for (int i = 0; i < (int)_Observer.Events.size(); ++i) {
		auto const & event = _Observer.Events[i];
		if (!Observer_Matches(event)) continue;
		int const value = event.Fight.Priority(Frame, TICKS_PER_SECOND);
		if (value > priority) {
			best = i;
			priority = value;
		}
	}
	return best;
}


void Observer_Jump(int index)
{
	if (index < 0 || index >= (int)_Observer.Events.size()) return;
	auto const & event = _Observer.Events[index];
	if (!event.Located || !Observer_Camera_Center(event.Position)) return;
	_Observer.Offset = 0;
	for (int i = 0; i < index; ++i) {
		if (Observer_Matches(_Observer.Events[i])) ++_Observer.Offset;
	}
}


void Observer_Action(int button)
{
	auto & panel = _Observer;
	switch (button) {
		case OBS_ALL: Observer_Select(-1); break;
		case OBS_COMPARE: Observer_Compare(!panel.Compare); break;
		case OBS_BASE: Observer_Camera_Base(Observer_View_House()); break;
		case OBS_FOLLOW:
			if (Observer_Camera_Following()) Observer_Camera_Stop();
			else Observer_Camera_Follow();
			break;
		case OBS_FIGHT: Observer_Jump(Observer_Best_Fight()); break;
		case OBS_PREV:
		case OBS_NEXT: {
			int next = panel.Pins.Place(panel.Focus);
			if (next < 0 && button == OBS_PREV) next = 0;
			for (int j = 0; j < panel.Count; ++j) {
				next = (next + panel.Count + (button == OBS_PREV ? -1 : 1)) % panel.Count;
				int const slot = panel.Pins.Order[next];
				if (!panel.Stats[slot].Out) {
					Observer_Select(slot);
					break;
				}
			}
			break;
		}
		case OBS_OLDER:
			if (Observer_Index(panel.Offset + 1) >= 0) ++panel.Offset;
			break;
		case OBS_LIVE: panel.Offset = 0; break;
		case OBS_NEWER: panel.Offset = std::max(0, panel.Offset - 1); break;
		case OBS_BACK: Observer_Camera_Back(); break;
	}
}


void Observer_Metric(int metric)
{
	_Observer.Metric = metric;
}


bool Observer_Key(KeyNumType input)
{
	if (input == KN_NONE || (input & (KN_RLSE_BIT | KN_CTRL_BIT | KN_ALT_BIT | KN_BUTTON))) return false;
	int const code = input & 0xFF;
	bool const shift = (input & KN_SHIFT_BIT) != 0;
	if (code >= KN_1 && code <= (shift ? KN_7 : KN_9)) {
		Observer_Select(code - KN_1 + (shift ? 9 : 0));
		return true;
	}
	if (shift) return false;
	switch (code) {
		case KN_ESC:
			if (!_Observer.Compare && !Observer_View_House()) return false;
			[[fallthrough]];
		case KN_0: Observer_Action(OBS_ALL); break;
		case KN_C: Observer_Action(OBS_COMPARE); break;
		case KN_B: Observer_Action(OBS_BASE); break;
		case KN_F: Observer_Action(OBS_FOLLOW); break;
		case KN_SPACE: Observer_Action(OBS_FIGHT); break;
		case KN_BACKSPACE:
			if (!Observer_Camera_Has_Back()) return false;
			Observer_Action(OBS_BACK);
			break;
		case KN_LBRACKET: Observer_Action(OBS_PREV); break;
		case KN_RBRACKET: Observer_Action(OBS_NEXT); break;
		case KN_T:
			if (!_Observer.Compare) return false;
			Observer_Group();
			break;
		case KN_O:
		case KN_A:
		case KN_P:
			if (!_Observer.Compare) return false;
			Observer_View_Tab(code == KN_A ? ObserverCompare::ARMY : code == KN_P ? ObserverCompare::PRODUCTION : ObserverCompare::OVERVIEW);
			break;
		default: return false;
	}
	return true;
}


/// <summary>
/// Paints a spectator's button with the command bar's hover look and key (Paint_Bar_Button); one without a label is
/// the eye.
/// </summary>
void Paint_Observer_Button(ShellCanvasClass & canvas, HudPieceStruct const & piece, int slot, char const * label, char const * key, bool active, bool dim, bool hover)
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	float const x = piece.X + 1.0f, y = piece.Y + 2.0f, w = piece.W - 2.0f, h = piece.H - 4.0f;
	hover = hover && !dim;
	unsigned const ink = active ? tk.Lit : (dim ? tk.Dim : (hover ? 0xF4F6F2u : 0xD0D3CCu));
	canvas.Set_Transform(_Scale, 0, 0);
	canvas.Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	Draw_Instrument_Well(canvas, tk, piece.X - 4.0f, piece.Y - 2.0f, piece.W + 8.0f, piece.H + 4.0f);
	Draw_Keycap_Slice(canvas, tk.Atlas, slot, x, y, w, h, false, dim ? 140 : 255);
	if (active) canvas.Fill(x, y, w, h, tk.Active, 78);
	else if (hover) canvas.Fill(x, y, w, h, 0xFFFFFFu, 30);
	if (label) {
		float const size = Fit_Size(canvas, label, SHELL_FONT_HUD_LABEL, 22, 16, piece.W - 14);
		auto const shown = Ellipsis(canvas, label, SHELL_FONT_HUD_LABEL, size, piece.W - 14);
		canvas.Text(piece.X + piece.W * 0.5f, piece.Y + (piece.H - size) * 0.5f, shown.c_str(), SHELL_FONT_HUD_LABEL, size, ink, SHELL_ALIGN_CENTER);
	} else {
		Draw_Icon(canvas, GLYPH_EYE, piece.X, piece.Y, piece.W, piece.H, ink, 0x16191Au, 0.56f);
	}
	if (active) canvas.Fill(x, y + h - 4.0f, w, 4.0f, tk.Lit);
	std::string const chip = Options.ShowKeyHints ? key : "";
	if (!chip.empty() && chip.size() <= 3) {
		float const inset = BarFit::ButtonCut + 4.0f;
		float const chipw = canvas.Measure(chip.c_str(), SHELL_FONT_HUD_NUM, 15.0f) + 8.0f;
		canvas.Fill(piece.X + piece.W - chipw - inset, piece.Y + 4.0f, chipw, 20.0f, 0x050607u, 205);
		canvas.Text(piece.X + piece.W - chipw / 2.0f - inset, piece.Y + 5.0f, chip.c_str(), SHELL_FONT_HUD_NUM, 15.0f, dim ? SHELL_MUTED : tk.Accent, SHELL_ALIGN_CENTER);
	}
	if (hover) canvas.Frame(piece.X, piece.Y, piece.W, piece.H, 1.5f, active ? tk.Lit : SHELL_WHITE);
}


void Paint_Observer_Bar()
{
	for (int i : {BAR_OPTIONS, BAR_CHAT}) {
		auto & piece = _BarPieces[i];
		bool hover = _Hover == PIECE_COUNT + i;
		bool enabled = Bar_Is_Enabled(i);
		unsigned key = hover + 2 * enabled;
		if (!piece.IsValid || piece.Key != key) {
			piece.Key = key;
			Paint_Bar_Button(i, false, enabled, hover);
		}
	}
	auto & panel = _Observer;
	// The watched player keeps the first line; with nobody watched, a fight takes both.
	bool const watching = panel.Focus >= 0 && !panel.Compare;
	std::string info;
	if (watching) {
		auto & stat = panel.Stats[panel.Focus];
		info = "P" + std::to_string(panel.Focus + 1) + "  " + (char const *)stat.House->IniName + "    ";
		info += panel.Inspect.empty() ? std::to_string(stat.Units) + " UNITS    " + std::to_string(stat.Value[3]) + " HARV" : panel.Inspect;
	}
	int latest = Observer_Index(panel.Offset);
	std::string detail;
	if (latest >= 0) {
		auto const & event = panel.Events[latest];
		auto const & fight = event.Fight;
		if (fight.First >= 0 && watching) {
			detail = "P" + std::to_string(fight.First + 1) + " vs P" + std::to_string(fight.Second + 1) + "   " + event.Text;
		} else if (fight.First >= 0) {
			auto loss = [&](int slot, ObserverBattle::Loss const & lost) {
				return "P" + std::to_string(slot + 1) + "  " + (char const *)panel.Stats[slot].House->IniName
					+ "   " + std::to_string(lost.Count) + " LOST   " + std::to_string(lost.Credits) + " CR"
					+ (lost.Name.empty() ? "" : "  (" + lost.Name + ")");
			};
			info = event.Text + "     " + loss(fight.First, fight.Left);
			detail = loss(fight.Second, fight.Right);
		} else {
			(watching ? detail : info) = (event.Slot < 0 ? "CITY  " : "P" + std::to_string(event.Slot + 1) + "  ") + event.Text;
		}
	}
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	int const best = Observer_Best_Fight();
	for (int i = 0; i < OBS_COUNT; ++i) {
		auto & piece = _ObserverButtons[i];
		bool active = (i == OBS_ALL && panel.Focus < 0 && !panel.Compare) || (i == OBS_LIVE && !panel.Offset)
			|| (i == OBS_COMPARE && panel.Compare) || (i == OBS_FOLLOW && Observer_Camera_Following());
		bool dim = (i == OBS_BACK && !Observer_Camera_Has_Back()) || (i == OBS_NEWER && !panel.Offset) || (i == OBS_OLDER && Observer_Index(panel.Offset + 1) < 0)
			|| (i == OBS_COMPARE && panel.Count < 2) || (i == OBS_FIGHT && best < 0)
			|| (i == OBS_BASE && panel.Focus < 0) || (i == OBS_FOLLOW && !Observer_Camera_Can_Follow());
		bool const hover = _Hover == PIECE_COUNT + HUD_OBSERVER_BAR + i;
		unsigned long long key = active + 2 * dim + 4 * hover + 8 * Options.ShowKeyHints;
		if (i == OBS_INFO) key = Hash_Text(Hash_Text(key, info.c_str()), detail.c_str());
		if (piece.IsValid && piece.Key == key) continue;
		piece.Key = key;
		auto & canvas = *_BarCanvas;
		if (i != OBS_INFO) {
			Paint_Observer_Button(canvas, piece, i, _ObserverDefs[i].Label, _ObserverDefs[i].Key, active, dim, hover);
			Bar_Notch(piece, hover && !dim, active ? tk.Lit : 0);
			Bar_End_Piece(piece);
			continue;
		}
		canvas.Set_Transform(_Scale, 0, 0);
		canvas.Set_Clip(piece.X, piece.Y, piece.W, piece.H);
		Draw_Instrument_Well(canvas, tk, piece.X, piece.Y, piece.W, piece.H, 0.0f);
		float const size = Fit_Size(canvas, info.c_str(), SHELL_FONT_HUD_MED, 22, 16, piece.W - 14);
		auto shown = Ellipsis(canvas, info.c_str(), SHELL_FONT_HUD_MED, size, piece.W - 14);
		bool const two = !detail.empty();
		canvas.Text(piece.X + piece.W * 0.5f, piece.Y + (two ? 8 : (piece.H - size) * 0.5f), shown.c_str(), SHELL_FONT_HUD_MED, size, 0xF3F5EDu, SHELL_ALIGN_CENTER);
		if (two) {
			auto second = Ellipsis(canvas, detail.c_str(), SHELL_FONT_HUD_MED, 21, piece.W - 14);
			canvas.Text(piece.X + piece.W * 0.5f, piece.Y + 39, second.c_str(), SHELL_FONT_HUD_MED, 21, SHELL_SOFT, SHELL_ALIGN_CENTER);
		}
		Bar_Notch(piece, false, 0);
		Bar_End_Piece(piece);
	}
}

/// <summary>
/// Paints one data-driven option button on the editor's bottom bar. Brush sizes take the look of
/// control-group numbers; tool options take the sign-and-word look of Move/Copy, dropping words
/// first when the screen is narrow, and lighting up as the bar lights a held order.
/// </summary>
void Paint_Editor_Bar_Option(int index, bool hover)
{
	if (index < 0 || index >= _EditorOptCount) return;
	HudPieceStruct & piece = _EditorOptPieces[index];
	if (piece.W <= 0.0f) {
		piece.IsValid = true;
		return;
	}
	LivePlay::BarOption const & opt = _EditorOpts[index];
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	bool const on = opt.Active;
	bool const enabled = opt.Enabled;
	int const ink_alpha = enabled ? 255 : 95;
	unsigned const ink = !enabled ? 0x7A7E7Cu : (on ? tk.Lit : (hover ? 0xF4F6F2u : 0xD0D3CCu));

	_BarCanvas->Set_Transform(_Scale, 0.0f, 0.0f);
	_BarCanvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);

	if (opt.Kind == LivePlay::BarKind::NUMBER) {
		_BarCanvas->Fill(piece.X, piece.Y, piece.W, piece.H, on ? tk.InstTop : 0x060908u, on ? 235 : 165);
		if (on) {
			_BarCanvas->Fill(piece.X, piece.Y, piece.W, piece.H, tk.Active, 46);
		} else if (hover && enabled) {
			_BarCanvas->Fill(piece.X, piece.Y, piece.W, piece.H, 0xFFFFFFu, 24);
		}
		float const nsz = on ? 24.0f : 22.0f;
		Number(*_BarCanvas, piece.X + piece.W * 0.5f, piece.Y + (piece.H - nsz) * 0.5f - 1.0f, opt.Word.c_str(), SHELL_FONT_HUD_NUM, nsz, ink, SHELL_ALIGN_CENTER);
		if (on) {
			_BarCanvas->Fill(piece.X, piece.Y + piece.H - 4.0f, piece.W, 4.0f, tk.Lit);
			_BarCanvas->Frame(piece.X, piece.Y, piece.W, piece.H, 1.5f, tk.Lit, 195);
		} else if (hover && enabled) {
			_BarCanvas->Frame(piece.X, piece.Y, piece.W, piece.H, 1.5f, SHELL_WHITE);
		} else {
			_BarCanvas->Fill(piece.X + piece.W * 0.24f, piece.Y + piece.H - 2.0f, piece.W * 0.52f, 1.5f, tk.Edge, 185);
		}
		Bar_Notch(piece, on || (hover && enabled), on ? tk.Lit : SHELL_WHITE);
		Bar_End_Piece(piece);
		return;
	}

	float const inset_top = on ? 4.0f : 2.0f;
	Draw_Keycap_Slice(*_BarCanvas, tk.Atlas, index, piece.X + 1.0f, piece.Y + inset_top, piece.W - 2.0f, piece.H - inset_top - 2.0f, false, enabled ? 255 : 135);
	_BarCanvas->Fill_Linear_Gradient(piece.X + 1.0f, piece.Y + inset_top, piece.W - 2.0f, piece.H - inset_top - 2.0f,
		on ? tk.Active : 0x080A0Au, on ? 72 : 45, on ? tk.Active : 0x06070Au, on ? 115 : 108, true, 1.0f);
	if (hover && enabled && !on) {
		_BarCanvas->Fill(piece.X + 1.0f, piece.Y + inset_top, piece.W - 2.0f, piece.H - inset_top - 2.0f, 0xFFFFFFu, 30);
	}
	float const yoff = on ? 2.0f : 0.0f;
	bool const has_sign = opt.Sign != LivePlay::BarSign::NONE;
	if (_EditorBarShowWords && !opt.Word.empty()) {
		if (has_sign) {
			float const ssz = 26.0f;
			Draw_Bar_Option_Sign(*_BarCanvas, opt.Sign, piece.X + (piece.W - ssz) * 0.5f, piece.Y + 7.0f + yoff, ssz, ink, ink_alpha);
			float const fsz = Fit_Size(*_BarCanvas, opt.Word.c_str(), SHELL_FONT_HUD_LABEL, 18.0f, 13.0f, piece.W - 10.0f);
			std::string const shown = Ellipsis(*_BarCanvas, opt.Word.c_str(), SHELL_FONT_HUD_LABEL, fsz, piece.W - 10.0f);
			_BarCanvas->Text(piece.X + piece.W * 0.5f, piece.Y + 38.0f + yoff, shown.c_str(), SHELL_FONT_HUD_LABEL, fsz, ink, SHELL_ALIGN_CENTER, 0.04f, ink_alpha);
		} else {
			float const fsz = Fit_Size(*_BarCanvas, opt.Word.c_str(), SHELL_FONT_HUD_LABEL, 20.0f, 14.0f, piece.W - 12.0f);
			std::string const shown = Ellipsis(*_BarCanvas, opt.Word.c_str(), SHELL_FONT_HUD_LABEL, fsz, piece.W - 12.0f);
			_BarCanvas->Text(piece.X + piece.W * 0.5f, piece.Y + (piece.H - fsz) * 0.5f - 2.0f + yoff, shown.c_str(), SHELL_FONT_HUD_LABEL, fsz, ink, SHELL_ALIGN_CENTER, 0.04f, ink_alpha);
		}
	} else if (has_sign) {
		float const ssz = std::min(piece.W - 14.0f, 34.0f);
		Draw_Bar_Option_Sign(*_BarCanvas, opt.Sign, piece.X + (piece.W - ssz) * 0.5f, piece.Y + (piece.H - 4.0f - ssz) * 0.5f + yoff, ssz, ink, ink_alpha);
	} else if (!opt.Word.empty()) {
		float const fsz = Fit_Size(*_BarCanvas, opt.Word.c_str(), SHELL_FONT_HUD_LABEL, 18.0f, 13.0f, piece.W - 8.0f);
		std::string const shown = Ellipsis(*_BarCanvas, opt.Word.c_str(), SHELL_FONT_HUD_LABEL, fsz, piece.W - 8.0f);
		_BarCanvas->Text(piece.X + piece.W * 0.5f, piece.Y + (piece.H - fsz) * 0.5f - 2.0f + yoff, shown.c_str(), SHELL_FONT_HUD_LABEL, fsz, ink, SHELL_ALIGN_CENTER, 0.04f, ink_alpha);
	}
	if (on) {
		_BarCanvas->Fill(piece.X, piece.Y + piece.H - 4.0f, piece.W, 4.0f, tk.Lit);
	}
	if (on || (hover && enabled)) {
		_BarCanvas->Frame(piece.X, piece.Y, piece.W, piece.H, 1.5f, on ? tk.Lit : SHELL_WHITE);
	}
	Bar_Notch(piece, on || (hover && enabled), on ? tk.Lit : SHELL_WHITE);
	Bar_End_Piece(piece);
}


/// <summary>
/// Paints the editor's selection well when a tool is in hand: picture on the left, name and
/// plain short state below on the right.
/// </summary>
void Paint_Editor_Bar_Tool(HudCameoStruct const * cameo, int tool_sign, bool pick_crosshair, std::string const & name, std::string const & detail)
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	HudPieceStruct & piece = _BarPieces[BAR_SELECTION];
	GpuShell_Clear_Hud_Cameo_Slot(HUD_CAMEO_SLOT_SEL);
	_SelIsScrolling = false;
	if (piece.W <= 0.0f) {
		piece.IsValid = true;
		return;
	}
	_BarCanvas->Set_Transform(_Scale, 0.0f, 0.0f);
	_BarCanvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	Draw_Instrument_Well(*_BarCanvas, tk, piece.X, piece.Y, piece.W, piece.H, 0.0f);

	float const wellw = std::min(96.0f, piece.W * 0.36f);
	_BarCanvas->Fill(piece.X, piece.Y, wellw, piece.H, 0x050607u, 220);
	if (cameo != nullptr) {
		Draw_Cameo(*_BarCanvas, *cameo, false, piece.X + 2.0f, piece.Y + 1.0f, wellw - 2.0f, piece.H - 2.0f);
	} else if (tool_sign >= 0) {
		float const ssz = 34.0f;
		Draw_Tool_Sign(*_BarCanvas, tool_sign, piece.X + (wellw - ssz) * 0.5f, piece.Y + (piece.H - ssz) * 0.5f, ssz, 0xDCDFD8u, 255);
	} else if (pick_crosshair) {
		float const cx = piece.X + wellw * 0.5f;
		float const cy = piece.Y + piece.H * 0.5f;
		_BarCanvas->Line(cx - 14.0f, cy, cx - 5.0f, cy, 2.2f, 0xDCDFD8u);
		_BarCanvas->Line(cx + 5.0f, cy, cx + 14.0f, cy, 2.2f, 0xDCDFD8u);
		_BarCanvas->Line(cx, cy - 14.0f, cx, cy - 5.0f, 2.2f, 0xDCDFD8u);
		_BarCanvas->Line(cx, cy + 5.0f, cx, cy + 14.0f, 2.2f, 0xDCDFD8u);
		_BarCanvas->Frame(cx - 2.0f, cy - 2.0f, 4.0f, 4.0f, 1.5f, tk.Lit);
	}
	_BarCanvas->Fill(piece.X, piece.Y, 4.0f, piece.H, tk.Edge);
	_BarCanvas->Fill(piece.X + wellw, piece.Y, 2.0f, piece.H, 0xFFFFFFu, 28);

	float const left = piece.X + wellw + 12.0f;
	float const room = std::max(0.0f, piece.X + piece.W - 12.0f - left);
	if (room > 20.0f) {
		float const size = Fit_Size(*_BarCanvas, name.c_str(), SHELL_FONT_HUD_LABEL, 24.0f, 16.0f, room);
		std::string const shown = Ellipsis(*_BarCanvas, name.c_str(), SHELL_FONT_HUD_LABEL, size, room);
		float const nametop = detail.empty() ? piece.Y + (piece.H - size) * 0.5f - 2.0f : piece.Y + 8.0f + (24.0f - size) * 0.5f;
		_BarCanvas->Text(left, nametop, shown.c_str(), SHELL_FONT_HUD_LABEL, size, SHELL_WHITE);
		if (!detail.empty()) {
			float const dsz = Fit_Size(*_BarCanvas, detail.c_str(), SHELL_FONT_HUD_LABEL, 18.0f, 14.0f, room);
			std::string const dshown = Ellipsis(*_BarCanvas, detail.c_str(), SHELL_FONT_HUD_LABEL, dsz, room);
			_BarCanvas->Text(left, piece.Y + 40.0f, dshown.c_str(), SHELL_FONT_HUD_LABEL, dsz, 0xC7CCBFu);
		}
	}
	Bar_End_Piece(piece);
}


/// <summary>
/// Paints the editor's selection well when neither a tool nor a unit selection is active:
/// the cell under the pointer ("Cell X, Y"), its height and kind of ground.
/// </summary>
void Paint_Editor_Bar_Cell(bool valid, int cx, int cy, int height, int land_type, bool bridge)
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	HudPieceStruct & piece = _BarPieces[BAR_SELECTION];
	GpuShell_Clear_Hud_Cameo_Slot(HUD_CAMEO_SLOT_SEL);
	_SelIsScrolling = false;
	if (piece.W <= 0.0f) {
		piece.IsValid = true;
		return;
	}
	_BarCanvas->Set_Transform(_Scale, 0.0f, 0.0f);
	_BarCanvas->Set_Clip(piece.X, piece.Y, piece.W, piece.H);
	Draw_Instrument_Well(*_BarCanvas, tk, piece.X, piece.Y, piece.W, piece.H, 0.0f);
	if (valid) {
		_BarCanvas->Fill(piece.X, piece.Y, 4.0f, piece.H, tk.Edge);
		float const left = piece.X + 16.0f;
		float const room = std::max(0.0f, piece.W - 28.0f);
		std::string const line1 = LivePlay::Format_Cell_Label(cx, cy);
		char line2[64];
		snprintf(line2, sizeof(line2), "Height %d  " SHELL_DOT "  %s", height, LivePlay::Ground_Kind_Name(land_type, bridge));
		float const s1 = Fit_Size(*_BarCanvas, line1.c_str(), SHELL_FONT_HUD_LABEL, 24.0f, 16.0f, room);
		float const s2 = Fit_Size(*_BarCanvas, line2, SHELL_FONT_HUD_LABEL, 19.0f, 14.0f, room);
		_BarCanvas->Text(left, piece.Y + 8.0f + (24.0f - s1) * 0.5f, line1.c_str(), SHELL_FONT_HUD_LABEL, s1, SHELL_WHITE);
		_BarCanvas->Text(left, piece.Y + 40.0f, line2, SHELL_FONT_HUD_LABEL, s2, 0xC7CCBFu);
	}
	Bar_End_Piece(piece);
}


/// <summary>
/// Which battle order buttons actually work on the current selection while time is held.
/// Dead or disabled buttons are left out rather than shown greyed.
/// </summary>
bool Editor_Order_Works(int index, bool has_player_techno, bool has_player_move, bool has_player_fire)
{
	if (!Bar_Is_Enabled(index)) return(false);
	switch (index) {
		case BAR_SELECTTYPE: return(has_player_techno);
		case BAR_STOP:
		case BAR_DEPLOY: return(has_player_move || has_player_fire);
		case BAR_SCATTER: return(has_player_move);
		case BAR_GUARD: return(_BarHasOrders ? true : has_player_move);
		default: return(true);
	}
}


void Update_Editor_Bar(void)
{
	unsigned long long const seed = 1469598103934665603ULL;
	bool const using_tool = LivePlay::Using_Tool();
	std::vector<LivePlay::BarOption> opts;
	int order_bars[BAR_COUNT];
	int order_groups[BAR_COUNT];
	bool order_joined[BAR_COUNT];
	int order_count = 0;
	int zone3_mode = 0;

	if (using_tool) {
		opts = LivePlay::Editor_Bar_Options();
		if (opts.size() > (size_t)HUD_EDITOR_OPT_MAX) opts.resize((size_t)HUD_EDITOR_OPT_MAX);
		if (!opts.empty()) zone3_mode = 1;
	} else if (_SelCount > 0) {
		opts = LivePlay::Editor_Bar_Options();
		if (opts.size() > (size_t)HUD_EDITOR_OPT_MAX) opts.resize((size_t)HUD_EDITOR_OPT_MAX);
		if (LivePlay::Can(LivePlay::Action::PLAY)) {
			bool has_player_techno = false;
			bool has_player_move = false;
			bool has_player_fire = false;
			for (int i = 0; i < CurrentObject.Count(); ++i) {
				ObjectClass const * const obj = CurrentObject[i];
				if (obj == NULL) continue;
				if (obj->Is_Techno() && static_cast<TechnoClass const *>(obj)->House != NULL
					&& static_cast<TechnoClass const *>(obj)->House->Is_Player_Control()) {
					has_player_techno = true;
				}
				if (obj->Can_Player_Move()) has_player_move = true;
				if (obj->Can_Player_Fire()) has_player_fire = true;
			}
			if (has_player_techno) {
				auto try_order = [&](int bar, int group, bool joined) {
					if (order_count >= BAR_COUNT) return;
					if (!Editor_Order_Works(bar, has_player_techno, has_player_move, has_player_fire)) return;
					bool const join_prev = joined && order_count > 0 && order_groups[order_count - 1] == group;
					order_bars[order_count] = bar;
					order_groups[order_count] = group;
					order_joined[order_count] = join_prev;
					++order_count;
				};
				try_order(BAR_SELECTTYPE, 0, false);
				if (_BarHasOrders) {
					try_order(BAR_STOP, 1, false);
					try_order(BAR_SCATTER, 1, false);
					try_order(BAR_DEPLOY, 1, false);
					try_order(BAR_ATTACKMOVE, 2, false);
					try_order(BAR_REVERSE, 2, false);
					try_order(BAR_AGGRESSIVE, 3, false);
					try_order(BAR_GUARD, 3, true);
					try_order(BAR_HOLDGROUND, 3, true);
					try_order(BAR_HOLDFIRE, 3, true);
					try_order(BAR_SCOUT, 4, false);
					try_order(BAR_PRONE, 4, false);
				} else {
					try_order(BAR_GUARD, 1, false);
					try_order(BAR_STOP, 1, false);
					try_order(BAR_SCATTER, 1, false);
					try_order(BAR_DEPLOY, 1, false);
				}
			}
		}
		if (!opts.empty() && order_count > 0) zone3_mode = 3;
		else if (!opts.empty()) zone3_mode = 1;
		else if (order_count > 0) zone3_mode = 2;
	}

	unsigned long long layout_key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(seed, (unsigned)zone3_mode),
		(unsigned)_BarWidth), (unsigned)_BarHeight), (unsigned)Field_Hud_Profile(Field_Hud_House())), _BarHasOrders ? 1u : 0u);
	if (!opts.empty()) {
		layout_key = Hash_Add(layout_key, (unsigned)opts.size());
		for (LivePlay::BarOption const & opt : opts) {
			layout_key = Hash_Add(Hash_Add(layout_key, (unsigned)opt.Kind), (unsigned)opt.Group);
		}
	}
	if (order_count > 0) {
		layout_key = Hash_Add(layout_key, (unsigned)order_count);
		for (int i = 0; i < order_count; ++i) {
			layout_key = Hash_Add(Hash_Add(Hash_Add(layout_key, (unsigned)order_bars[i]), (unsigned)order_groups[i]), order_joined[i] ? 1u : 0u);
		}
	}
	if (layout_key != _EditorBarLayoutKey) {
		std::vector<LivePlay::EditorBarItemSpec> specs;
		if (!opts.empty()) {
			specs = LivePlay::Editor_Bar_Item_Specs(opts);
		}
		if (order_count > 0) {
			int const grp_off = opts.empty() ? 0 : 10;
			specs.reserve(specs.size() + (size_t)order_count);
			for (int i = 0; i < order_count; ++i) {
				specs.push_back({LivePlay::BarKind::BUTTON, order_groups[i] + grp_off, order_joined[i], 72.0f, 72.0f, 44.0f});
			}
		}
		Bar_Layout_Editor(specs, (int)opts.size(), order_count > 0 ? order_bars : nullptr, order_count);
		_EditorBarLayoutKey = layout_key;
	}
	for (int i = 0; i < _EditorOptCount && i < (int)opts.size(); ++i) {
		_EditorOpts[i] = opts[(size_t)i];
	}

	// 1. Options gear.
	{
		HudPieceStruct & piece = _BarPieces[BAR_OPTIONS];
		bool const enabled = Bar_Is_Enabled(BAR_OPTIONS);
		bool const hover = (_Hover == PIECE_COUNT + BAR_OPTIONS);
		unsigned long long key = Hash_Add(Hash_Add(Hash_Add(seed, enabled ? 1u : 0u), hover ? 1u : 0u), Accent());
		if (!piece.IsValid || key != piece.Key) {
			piece.Key = key;
			Paint_Bar_Button(BAR_OPTIONS, false, enabled, hover, false);
		}
	}

	// 2. Selection well: tool in hand -> picture & name; units selected -> battle readout; neither -> cell under pointer.
	{
		HudPieceStruct & piece = _BarPieces[BAR_SELECTION];
		if (using_tool) {
			HudCameoStruct const * cameo = nullptr;
			int tool_sign = -1;
			bool pick_crosshair = false;
			std::string name;
			std::string detail;
			LivePlay::Tool const hand = LivePlay::Tool_In_Hand();
			if (hand == LivePlay::Tool::GROUND) {
				LivePlay::Ground::CardInfo card;
				if (LivePlay::Ground::Active_Tool_Card(card)) {
					name = card.Name;
					detail = LivePlay::Ground::Active_Tool_Subtitle();
					if (LivePlay::Ground::Is_Remove_Active()) {
						tool_sign = 2;
					} else {
						int const theater = (Scen != NULL) ? int(Scen->Theater) : 0;
						char stem[64];
						snprintf(stem, sizeof(stem), "GRND_%d_%d_%d_%d_%d", theater, int(card.Kind), card.ChoiceId, card.Tile, card.Overlay);
						auto it = _CameosByName.find(stem);
						if (it == _CameosByName.end()) {
							std::vector<uint32_t> pixels;
							if (LivePlay::Ground::Render_Card_Art(card, 128, 96, pixels)) {
								HudCameoStruct entry{};
								entry.Used = Spawner_Render_Clock_Ms();
								if (Build_Bitmap_Cameo_Entry(pixels, 128, 96, 64, 48, entry)) {
									it = _CameosByName.emplace(stem, std::move(entry)).first;
								}
							}
						}
						if (it != _CameosByName.end()) cameo = &it->second;
					}
				}
			} else if (hand == LivePlay::Tool::FEATURE) {
				LivePlay::Objects::CardInfo card;
				if (LivePlay::Objects::Active_Tool_Card(card)) {
					name = card.Name;
					detail = LivePlay::Objects::Active_Tool_Subtitle();
					if (LivePlay::Objects::Is_Remove_Active()) {
						tool_sign = 2;
					} else {
						int const theater = (Scen != NULL) ? int(Scen->Theater) : 0;
						char stem[64];
						snprintf(stem, sizeof(stem), "FEAT_%d_%d_%d", theater, int(card.Kind), card.ChoiceId);
						auto it = _CameosByName.find(stem);
						if (it == _CameosByName.end()) {
							std::vector<uint32_t> pixels;
							if (LivePlay::Objects::Render_Card_Art(card, 128, 96, pixels)) {
								HudCameoStruct entry{};
								entry.Used = Spawner_Render_Clock_Ms();
								if (Build_Bitmap_Cameo_Entry(pixels, 128, 96, 64, 48, entry)) {
									it = _CameosByName.emplace(stem, std::move(entry)).first;
								}
							}
						}
						if (it != _CameosByName.end()) cameo = &it->second;
					}
				}
			} else if (hand == LivePlay::Tool::PLACE) {
				TechnoTypeClass const * const type = LivePlay::Held_Unit_Type();
				int const side = LivePlay::Palette_Side();
				HouseClass const * const house = (side >= 0 && side < Houses.Count()) ? Houses[side] : PlayerPtr;
				if (type != NULL) {
					name = type->Full_Name();
					if (house != NULL) {
						std::string ed_stem;
						ShapeSet const * ed_shape = nullptr;
						bool const look_alike = Is_Editor_Look_Alike(Editor_Tab_For_Techno(type), type, house);
						Resolve_Editor_Techno_Cameo(type, house, ed_stem, ed_shape, look_alike);
						cameo = Fetch_Cameo(ed_stem.c_str(), ed_shape);
						if (LivePlay::Objects::Is_Base_Plan_Mode() && type->RTTI == RTTI_BUILDINGTYPE) {
							detail = "Base plan";
						} else if (house == PlayerPtr) {
							detail = "For you";
						} else if (LivePlay::Objects::Is_Passive_House(house) || Session.Type == GAME_NORMAL) {
							detail = std::string("For ") + house->Class->Name();
						} else {
							detail = std::string("For ") + (char const *)house->IniName;
						}
					}
				}
			} else if (hand == LivePlay::Tool::MOVE) {
				tool_sign = 0; name = "Move";
			} else if (hand == LivePlay::Tool::COPY) {
				tool_sign = 1; name = "Copy";
			} else if (hand == LivePlay::Tool::REMOVE) {
				tool_sign = 2; name = "Remove";
			} else if (hand == LivePlay::Tool::PICK) {
				pick_crosshair = true; name = "Pick on map"; detail = "Scripting";
			}
			unsigned long long key = Hash_Add(Hash_Add(seed, 1u), Accent());
			key = Hash_Add(key, (unsigned long long)(uintptr_t)cameo);
			key = Hash_Add(Hash_Add(key, (unsigned)(tool_sign + 2)), pick_crosshair ? 1u : 0u);
			key = Hash_Text(Hash_Text(key, name.c_str()), detail.c_str());
			key = Hash_Add(key, (unsigned)piece.W);
			if (!piece.IsValid || key != piece.Key) {
				piece.Key = key;
				Paint_Editor_Bar_Tool(cameo, tool_sign, pick_crosshair, name, detail);
			}
		} else if (_SelCount > 0) {
			unsigned long long key = Hash_Add(seed, 2u);
			key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Text(Hash_Add(key, Accent()), _SelName),
				(unsigned)_SelCount), (unsigned)_SelHealth), (unsigned)_SelPlus), (unsigned)_SelMinus),
				(unsigned long long)(uintptr_t)_SelType), (unsigned)_SelRank), _SelStatus.Pack_Key());
			key = Hash_Add(key, _SelNodCameo ? 1u : 0u);
			key = Hash_Add(key, _SelRepairing ? 1u : 0u);
			key = Hash_Add(key, _Hover == PIECE_COUNT + BAR_SELECTION ? 1u : 0u);
			key = Hash_Add(key, (unsigned)piece.W);
			if (_SelIsScrolling) {
				key = Hash_Add(key, Spawner_Render_Clock_Ms() / 120);
			}
			if (!piece.IsValid || key != piece.Key) {
				piece.Key = key;
				Paint_Bar_Selection();
			}
		} else {
			bool valid = false;
			int cx = -1, cy = -1, ch = 0, cl = -1;
			bool cbr = false;
			Point2D const ptr = LivePlay::Ground::Test_Pointer_Or(Hud_Pointer());
			if (TacticalMap != NULL && ScenarioActive && Tactical_Screen_Rect().Is_Point_Within(ptr) && !Hud_Panel_At(ptr)) {
				Cell const cell = TacticalMap->Pixel_To_Cell(Observer_Zoom_Screen_To_View(ptr));
				if (cell != CELL_NONE && Map.In_Radar(cell)) {
					CellClass const & here = Map[cell];
					valid = true;
					cx = cell.X;
					cy = cell.Y;
					ch = int(here.Height);
					cl = int(here.Land_Type());
					cbr = here.IsUnderBridge || here.Is_Overlay_Bridge() || here.Is_Overlay_Low_Bridge() || here.Is_Overlay_Rail_Bridge();
				}
			}
			unsigned long long key = Hash_Add(Hash_Add(seed, 3u), Accent());
			key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(key, valid ? 1u : 0u), (unsigned)(cx + 1024)),
				(unsigned)(cy + 1024)), (unsigned)(ch + 64)), (unsigned)(cl + 16)), cbr ? 1u : 0u);
			key = Hash_Add(key, (unsigned)piece.W);
			if (!piece.IsValid || key != piece.Key) {
				piece.Key = key;
				Paint_Editor_Bar_Cell(valid, cx, cy, ch, cl, cbr);
			}
		}
	}

	// 3. Tool options / selected object properties, plus working player order buttons when room allows.
	for (int i = 0; i < _EditorOptCount; ++i) {
		HudPieceStruct & piece = _EditorOptPieces[i];
		LivePlay::BarOption const & opt = _EditorOpts[i];
		bool const hover = (_Hover == PIECE_COUNT + BAR_EDITOR_OPT_BASE + i);
		unsigned long long key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(seed, Accent()),
			(unsigned)opt.Kind), (unsigned)opt.Sign), opt.Active ? 1u : 0u), opt.Enabled ? 1u : 0u);
		key = Hash_Add(Hash_Add(Hash_Text(key, opt.Word.c_str()), hover ? 1u : 0u), _EditorBarShowWords ? 1u : 0u);
		key = Hash_Add(key, (unsigned)piece.W);
		if (!piece.IsValid || key != piece.Key) {
			piece.Key = key;
			Paint_Editor_Bar_Option(i, hover);
		}
	}
	for (int index = 0; index < BAR_COUNT; ++index) {
		if (index == BAR_OPTIONS || index == BAR_SELECTION) continue;
		HudPieceStruct & piece = _BarPieces[index];
		if (piece.W <= 0.0f) {
			piece.IsValid = true;
			continue;
		}
		bool const on = Bar_Is_On(index);
		bool const enabled = Bar_Is_Enabled(index);
		bool const hover = (_Hover == PIECE_COUNT + index);
		bool const partial = Bar_Is_Partial(index);
		unsigned long long key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(seed, on ? 1u : 0u), enabled ? 1u : 0u), hover ? 1u : 0u), Accent()), partial ? 1u : 0u);
		key = Hash_Text(key, Options.ShowKeyHints ? Command_Key(Bar_Command(index)).c_str() : "");
		key = Hash_Add(key, (unsigned)piece.W);
		if (!piece.IsValid || key != piece.Key) {
			piece.Key = key;
			Paint_Bar_Button(index, on, enabled, hover, partial);
		}
	}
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
		GpuShell_Clear_Hud_Cameo_Slot(HUD_CAMEO_SLOT_SEL);
		for (int t = 0; t < HUD_TEAMS; ++t) GpuShell_Clear_Hud_Cameo_Slot(HUD_CAMEO_SLOT_TEAM + t);
		return;
	}

	// A match on other rules than the last shows or hides the order mode buttons, and holding or
	// resuming time hands the bottom bar between the editor and the battle.
	if (_BarHasOrders != Order_Modes_Available() || (!_HeadSpectator && _BarIsEditor != _LaidPalette)) {
		Bar_Layout();
		if (_BarHeight <= 0) {
			return;
		}
	}

	static Surface * _BarLastSurface = nullptr;
	static int _BarLastX = -1, _BarLastY = -1, _BarLastW = -1, _BarLastH = -1;
	_BarGadget.X = 0;
	_BarGadget.Y = CompositeSurface->Get_Height() - _BarHeight;
	_BarGadget.Width = std::min(_BarWidth, CompositeSurface->Get_Width());
	_BarGadget.Height = _BarHeight;
	if (_BarLastSurface != CompositeSurface || _BarLastX != _BarGadget.X || _BarLastY != _BarGadget.Y || _BarLastW != _BarGadget.Width || _BarLastH != _BarGadget.Height) {
		_BarLastSurface = CompositeSurface;
		_BarLastX = _BarGadget.X;
		_BarLastY = _BarGadget.Y;
		_BarLastW = _BarGadget.Width;
		_BarLastH = _BarGadget.Height;
		_BarDirty = true;
	}
	if (_HeadSpectator) {
		GpuShell_Clear_Hud_Cameo_Slot(HUD_CAMEO_SLOT_SEL);
		for (int t = 0; t < HUD_TEAMS; ++t) GpuShell_Clear_Hud_Cameo_Slot(HUD_CAMEO_SLOT_TEAM + t);
		Paint_Observer_Bar();
		_BarGadget.IsArmed = _BarDirty;
		_BarDirty = false;
		return;
	}

	/*
	**	The selection is refreshed immediately on selection change and polled periodically otherwise.
	*/
	static unsigned _BarSelSerial = 0;
	bool const deselected = LivePlay::Editing() && _SelCount != CurrentObject.Count();	// While time is held, the frame does not tell.
	if (SelectionSerial != _BarSelSerial || deselected || Frame - _SelFrame >= 4 || Frame < _SelFrame) {
		_BarSelSerial = SelectionSerial;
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
		_SelRank = 0;
		_SelNodCameo = false;
		if (_SelType != NULL) {
			int min_rank = -1;
			int nod_votes = 0;
			int gdi_votes = 0;
			bool first_set = false;
			bool first_nod = false;
			for (int index = 0; index < _SelCount; index++) {
				ObjectClass const * object = CurrentObject[index];
				if (object == NULL || !object->Is_Techno() || object->Class_Of() != _SelType) continue;
				TechnoClass const * techno = static_cast<TechnoClass const *>(object);
				int const rank = VeteranLogic::Cameo_Rank_Of(techno->Veterancy.Experience);
				min_rank = VeteranLogic::Combine_Selection_Rank(min_rank, rank);
				bool const obj_nod = ProductionFaction::Nod_Cameo_For_Object(*techno);
				if (!first_set) {
					first_nod = obj_nod;
					first_set = true;
				}
				if (obj_nod) ++nod_votes; else ++gdi_votes;
			}
			_SelRank = std::max(0, min_rank);
			_SelNodCameo = first_set ? (nod_votes != gdi_votes ? nod_votes > gdi_votes : first_nod)
				: ProductionFaction::Nod_Cameo(*_SelType->Effective_Cameo_Type(), PlayerPtr);
		}
		_SelPlus = 0;
		_SelMinus = 0;
		_SelRepairing = false;
		int status_counts[HudUnitStatus::STATUS_COUNT] = {};
		for (int index = 0; index < _SelCount; index++) {
			ObjectClass const * const obj = CurrentObject[index];
			if (obj != NULL && obj->What_Am_I() == RTTI_BUILDING && static_cast<BuildingClass const *>(obj)->IsRepairing) {
				_SelRepairing = true;
			}
			uint8_t const smask = Unit_Status_Mask(obj);
			if (smask == HudUnitStatus::BIT_NONE) continue;
			for (int k = 0; k < HudUnitStatus::STATUS_COUNT; ++k) {
				if ((smask & HudUnitStatus::Bit_Of(static_cast<HudUnitStatus::StatusKind>(k))) != 0u) {
					status_counts[k]++;
				}
			}
		}
		_SelStatus = HudUnitStatus::Aggregate_Selection(status_counts);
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

	if (_BarIsEditor) {
		Update_Editor_Bar();
		if (_BarDirty) {
			_BarGadget.IsArmed = true;
			_BarDirty = false;
		}
		return;
	}

	unsigned long long const seed = 1469598103934665603ULL;
	for (int index = 0; index < BAR_COUNT; index++) {
		HudPieceStruct & piece = _BarPieces[index];
		unsigned long long key;
		if (index == BAR_SELECTION) {
			key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Text(Hash_Add(seed, Accent()), _SelName), (unsigned)_SelCount), (unsigned)_SelHealth), (unsigned)_SelPlus), (unsigned)_SelMinus), (unsigned long long)(uintptr_t)_SelType), (unsigned)_SelRank), _SelStatus.Pack_Key());
			key = Hash_Add(key, _SelNodCameo ? 1u : 0u);
			key = Hash_Add(key, _SelRepairing ? 1u : 0u);
			key = Hash_Add(key, _Hover == PIECE_COUNT + BAR_SELECTION ? 1u : 0u);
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
	**	Team tabs: refreshed immediately on selection change, scanned periodically otherwise.
	*/
	static unsigned _TeamSelSerial = 0;
	if (SelectionSerial != _TeamSelSerial || LivePlay::Editing() || Frame - _TeamFrame >= 15 || Frame < _TeamFrame) {
		_TeamSelSerial = SelectionSerial;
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
		key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(key, entry.IsSelected ? 1u : 0u), hover ? 1u : 0u), flash ? 1u : 0u), (unsigned)entry.Rank), entry.NodCameo ? 1u : 0u);
		if (!piece.IsValid || key != piece.Key) {
			piece.Key = key;
			Paint_Team(team, hover, flash);
		}
	}
	if (_BarDirty) {
		_BarGadget.IsArmed = true;
		_BarDirty = false;
	}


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
		if (piece.W > 0.0f && x >= piece.X && x < piece.X + piece.W && y >= piece.Y && y < piece.Y + piece.H) {
			return(index);
		}
	}
	if (_BarIsEditor) {
		for (int i = 0; i < _EditorOptCount; i++) {
			HudPieceStruct const & piece = _EditorOptPieces[i];
			if (piece.W > 0.0f && x >= piece.X && x < piece.X + piece.W && y >= piece.Y && y < piece.Y + piece.H) {
				return(BAR_EDITOR_OPT_BASE + i);
			}
		}
		return(-1);
	}
	for (int team = 0; team < HUD_TEAMS; team++) {
		HudPieceStruct const & piece = _TeamPieces[team];
		if (piece.W > 0.0f && x >= piece.X && x < piece.X + piece.W && y >= piece.Y && y < piece.Y + piece.H) {
			return(BAR_COUNT + team);
		}
	}
	if (_HeadSpectator && Observer_View_Spectating()) {
		for (int i = 0; i < OBS_COUNT; ++i) {
			HudPieceStruct const & piece = _ObserverButtons[i];
			if (i != OBS_INFO && x >= piece.X && x < piece.X + piece.W) return(HUD_OBSERVER_BAR + i);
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
	float const progress = _ScoreMotion.Sample(_ScoreIsOn, timeGetTime(), Hud_Instant());
	if ((!_ScoreIsOn && progress <= 0.0f) || !GameActive || Debug_Map || PlayerPtr == NULL || Session.Type == GAME_NORMAL || CompositeSurface == NULL) {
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
			Wrap_Text(*_Over, line, SHELL_FONT_HUD_LABEL, 22.0f, boxw - 56.0f, notes);
		}
	}
	float boxh = headh + 52.0f + rowh * count + 20.0f + (notes.empty() ? 0.0f : noteh * notes.size() + 16.0f);
	int width = (int)ceilf(boxw * _Scale);
	int height = (int)ceilf(boxh * _Scale);
	if (width > Tactical_Screen_Rect().Width || height > Tactical_Screen_Rect().Height || !Ready_Overlay(_ScoreGadget, width, height)) {
		return;
	}

	unsigned now = timeGetTime();
	// A new footer can resize the surface between timed refreshes.
	if (_ScoreAt == 0 || width != _ScoreWidth || height != _ScoreHeight || now - _ScoreAt >= (_ScoreIsScrolling ? 110u : 500u)) {
		_ScoreAt = now;
		_ScoreWidth = width;
		_ScoreHeight = height;
		_ScoreIsScrolling = false;
		unsigned accent = Accent();
		_Over->Set_Transform(_Scale, 0.0f, 0.0f);
		_Over->Set_Clip(0.0f, 0.0f, boxw, boxh);
		_Over->Fill(0.0f, 0.0f, boxw, boxh, SHELL_PANEL);
		_Over->Fill(0.0f, 0.0f, boxw, headh, accent);
		_Over->Text(28.0f, 18.0f, "SCORE CARD", SHELL_FONT_DISPLAY, 30.0f, SHELL_BLACK, SHELL_ALIGN_LEFT, 0.1f);
		char clock[32];
		Format_Clock(clock, (Scen != NULL) ? (int)(Scen->ElapsedTimer.Value() / TIMER_SECOND) : 0, "");
		_Over->Text(boxw - 28.0f, 22.0f, clock, SHELL_FONT_HUD_NUM, 26.0f, SHELL_BLACK, SHELL_ALIGN_RIGHT);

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
		_Over->Text(76.0f, y, "SIDE", SHELL_FONT_HUD_LABEL, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		for (int column = 0; column < columns; column++) {
			_Over->Text(colx[column], y, heads[column], SHELL_FONT_HUD_LABEL, 22.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.1f);
		}
		if (ping) {
			_Over->Text(pingx, y, Net_Latency_Header().c_str(), SHELL_FONT_HUD_LABEL, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);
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
			int values[6] = {kills, house->UnitsLost + house->BuildingsLost, house->CurUnits + house->CurInfantry + house->CurAircraft - StartDelivery::Carriers_Of(house),
				house->CurBuildings, house->Own_Money(), Shell_Score_Army(rows[row])};
			for (int column = 0; column < 6; column++) {
				// Kills and losses are public, as on the old score list; a rival's live strength is not.
				if ((column >= 2 && !open) || values[column] < 0) {
					strcpy(text, "-");
				} else {
					sprintf(text, "%d", values[column]);
				}
				_Over->Text(colx[column], y + 13.0f, text, SHELL_FONT_HUD_NUM, 26.0f, ink, SHELL_ALIGN_RIGHT);
			}
			if (ping) {
				NetLatencyRowType latency;
				Net_Latency_Row(house, latency);
				if (!latency.HasValue) {
					_Over->Text(pingx + 88.0f, y + 13.0f, "-", SHELL_FONT_HUD_NUM, 26.0f, SHELL_MUTED, SHELL_ALIGN_LEFT);
				} else if (latency.IsLocal) {
					_Over->Text(pingx, y + 13.0f, latency.Value.c_str(), SHELL_FONT_HUD_NUM, 26.0f, SHELL_SOFT, SHELL_ALIGN_LEFT);
				} else {
					unsigned const band = latency.Band == LatencyView::Quality::Good ? SHELL_GREEN : (latency.Band == LatencyView::Quality::Fair ? SHELL_AMBER : SHELL_RED);
					Net_Latency_Draw_Meter(*_Over, pingx, y + 9.0f, latency.Band, band);
					_Over->Text(pingx + 88.0f, y + 13.0f, latency.Value.c_str(), SHELL_FONT_HUD_NUM, 26.0f, ink, SHELL_ALIGN_LEFT);
					_Over->Text(pingx + 240.0f, y + 17.0f, latency.Peak.c_str(), SHELL_FONT_HUD_NUM, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT);
					if (!latency.Loss.empty()) {
						_Over->Text(boxw - 28.0f, y + 15.0f, latency.Loss.c_str(), SHELL_FONT_HUD_NUM, 22.0f, latency.LossLevel >= 2 ? SHELL_RED : SHELL_AMBER, SHELL_ALIGN_RIGHT);
					}
				}
			}
			if (hill) {
				// Hold time is public, like the hill ring on the ground.
				Format_Hill_Time(text, GameModes::Hill_Hold_Ms(house));
				_Over->Text(colx[6], y + 13.0f, text, SHELL_FONT_HUD_NUM, 26.0f, ink, SHELL_ALIGN_RIGHT);
			}
			int reached = 0;
			int hordekills = 0;
			if (horde && Horde::Player_Record(house, reached, hordekills)) {
				sprintf(text, "%d", reached);
				_Over->Text(colx[6], y + 13.0f, text, SHELL_FONT_HUD_NUM, 26.0f, ink, SHELL_ALIGN_RIGHT);
				sprintf(text, "%d", hordekills);
				_Over->Text(colx[7], y + 13.0f, text, SHELL_FONT_HUD_NUM, 26.0f, ink, SHELL_ALIGN_RIGHT);
			}
			y += rowh;
		}
		if (!notes.empty()) {
			_Over->Fill(0.0f, y, boxw, 2.0f, SHELL_RULE2);
			y += 16.0f;
			for (std::string const & note : notes) {
				_Over->Text(28.0f, y, note.c_str(), SHELL_FONT_HUD_LABEL, 22.0f, SHELL_SOFT, SHELL_ALIGN_LEFT);
				y += noteh;
			}
		}
		_Over->Frame(0.0f, 0.0f, boxw, boxh, 2.0f, SHELL_RULE2);
		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, width, height, *_ScoreGadget.Image, 0, 0);
	}

	Rect const field = Tactical_Screen_Rect();
	Rect const target(field.X + (field.Width - width) / 2, field.Y + (field.Height - height) / 3, width, height);
	Rect const origin(field.X + field.Width / 2, field.Y, 1, 1);
	_ScoreGadget.Present(HudMotion::Between(origin, target, progress), width, height);
}


HudOverlayClass _WatchGadget;
unsigned long long _WatchKey = 0;
std::unordered_map<int, int> _WatchState;		// Per (house, weapon): 1 charging or held, 2 ready.
bool _WatchSeeded = false;
bool _ShowSuperTimers = true;
DSurface * _WatchImage = nullptr;

struct HudWatchStruct {
	int House;
	int ID;
	int State;		// 0 charging, 1 ready, 2 held, 3 offline, 4 active drain.
	int Seconds;
	int Ticks;
	bool ChargeDrain;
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
	if (!SuperTimer::Should_Show_Panel(Options.ShowSuperTimers, _ShowSuperTimers, Session.Type == GAME_NORMAL)) {
		if (!_Observer.Timers.empty()) {
			_Observer.Timers.clear();
			++_Observer.Revision;
		}
		_WatchKey = 0;
		return;
	}

	bool seeall = PlayerPtr->IsObserver || PlayerPtr->IsDefeated;
	std::vector<HudWatchStruct> rows;
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * house = Houses[index];
		if (house == NULL || house->Class == NULL || house->IsObserver || house->IsDefeated || (house == PlayerPtr && !seeall)) continue;
		if (Session.Type != GAME_NORMAL && house->Class->IsMultiplayPassive) continue;
		bool lowpower = (house->Drain != 0 && house->Power < house->Drain);
		for (int id = 0; id < house->SuperWeapon.Count(); id++) {
			SuperClass * super = house->SuperWeapon[id];
			if (super == NULL || !super->Is_Present() || (super->Class != NULL && !super->Class->Shows_In_Alert_List())) continue;
			HudWatchStruct row;
			row.House = index;
			row.ID = id;
			row.Ticks = std::max(0, (int)super->Control.Value());
			row.Seconds = row.Ticks / TICKS_PER_SECOND;
			row.ChargeDrain = (super->Class != NULL && super->Class->UseChargeDrain);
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
			if (Observer_View_Spectating()) Observer_Event(house, std::string(SuperWeaponTypes[row.ID]->Full_Name()) + " READY");
			sprintf(text, "%s %s READY", (char const *)house->IniName, SuperWeaponTypes[row.ID]->Full_Name());
			if (!Observer_View_Spectating()) Session.Messages.Add_Message(NULL, 0, text, house->Scheme, TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW), int(Rule->MessageDelay * TICKS_PER_MINUTE));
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
		if (!_Observer.Timers.empty()) {
			_Observer.Timers.clear();
			++_Observer.Revision;
		}
		_WatchKey = 0;
		return;
	}
	std::stable_sort(rows.begin(), rows.end(), [](HudWatchStruct const & a, HudWatchStruct const & b) {
		auto bucket = [](HudWatchStruct const & r) -> int {
			HouseClass * const h = Houses[r.House];
			bool const own_or_ally = (PlayerPtr != NULL) && ((h == PlayerPtr) || (!PlayerPtr->IsObserver && PlayerPtr->Is_Ally(h)));
			if (r.State == 4) return(0);
			if (r.State == 1) return(own_or_ally ? 2 : 1);
			if (r.State == 0) return(own_or_ally ? 4 : 3);
			return(5);
		};
		int const ba = bucket(a);
		int const bb = bucket(b);
		if (ba != bb) return(ba < bb);
		if ((ba == 3 || ba == 4) && a.Ticks != b.Ticks) {
			return(a.Ticks < b.Ticks);
		}
		if (a.House != b.House) return(a.House < b.House);
		return(a.ID < b.ID);
	});

	if (Observer_View_Spectating()) {
		std::vector<std::string> timers;
		for (auto const & row : rows) {
			for (int i = 0; i < _Observer.Count; ++i) {
				if (_Observer.Stats[i].House != Houses[row.House]) continue;
				char clock[24];
				Format_Clock(clock, row.Seconds, "");
				char const * state = row.State == 1 ? "READY" : row.State == 2 ? "HOLD" : row.State == 3 ? "OFFLINE" : row.State == 4 ? "ACTIVE" : clock;
				timers.push_back("P" + std::to_string(i + 1) + " " + state + "  " + SuperWeaponTypes[row.ID]->Full_Name());
				break;
			}
		}
		if (_Observer.Timers != timers) {
			_Observer.Timers.swap(timers);
			++_Observer.Revision;
		}
		return;
	}

	int const maxrows = 8;
	int shown = std::min((int)rows.size(), maxrows);
	int more = (int)rows.size() - shown;
	float const boxw = 440.0f;
	float const rowh = 40.0f;
	float boxh = rowh * shown + (more > 0 ? 32.0f : 0.0f) + 6.0f;
	int width = (int)ceilf(boxw * _Scale);
	int height = (int)ceilf(boxh * _Scale);
	bool const alpha_plate = AccessOptions.HudPopupBackground < 100;
	if (width + (int)(32.0f * _Scale) > Tactical_Screen_Rect().Width || height > Tactical_Screen_Rect().Height
		|| !Ready_Overlay(_WatchGadget, width, height) || (alpha_plate && !Popup_Ready(width, height))) {
		return;
	}
	_WatchGadget.UsePopupPlate = true;

	unsigned long long key = 1469598103934665603ULL;
	key = Hash_Add(key, (unsigned)shown);
	key = Hash_Add(key, (unsigned)more);
	key = Hash_Add(key, (unsigned)width);
	key = Hash_Add(key, (unsigned)AccessOptions.HudPopupBackground);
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
			ShellCanvasClass * canvas = alpha_plate ? _PopupCanvas : _Over;
			canvas->Set_Transform(_Scale, 0.0f, 0.0f);
			canvas->Set_Clip(0.0f, 0.0f, boxw, boxh);
			if (alpha_plate) {
				canvas->Clear_Transparent();
			} else {
				canvas->Fill(0.0f, 0.0f, boxw, boxh, SHELL_PANEL);
			}
			float y = 0.0f;
			int const rule_alpha = alpha_plate ? std::clamp(AccessOptions.HudPopupBackground * 255 / 40, 0, 255) : 255;
			bool const shadow_text = AccessOptions.HudPopupBackground < 50;
			auto draw_watch_text = [&](float tx, float ty, char const * str, ShellFontType font, float tsize, unsigned rgb, ShellAlignType align = SHELL_ALIGN_LEFT) {
				if (shadow_text) {
					canvas->Text(tx + 1.5f, ty + 1.5f, str, font, tsize, 0x050709, align, 0.0f, 210);
				}
				canvas->Text(tx, ty, str, font, tsize, rgb, align);
			};
			for (int at = 0; at < shown; at++) {
				HudWatchStruct const & row = rows[at];
				HouseClass * house = Houses[row.House];
				bool ally = (house != PlayerPtr && PlayerPtr->Is_Ally(house));
				bool ready = (row.State == 1);
				if (rule_alpha > 0) {
					canvas->Fill(0.0f, y, boxw, 2.0f, SHELL_RULE, rule_alpha);
				}
				if (ready) {
					if (!alpha_plate) {
						canvas->Fill(0.0f, y + 2.0f, boxw, rowh - 2.0f, flash ? SHELL_PANEL2 : SHELL_PANEL);
					} else if (flash) {
						canvas->Fill(0.0f, y + 2.0f, boxw, rowh - 2.0f, SHELL_PANEL2, 160);
					}
				}
				if (ally && rule_alpha > 0) {
					canvas->Fill(0.0f, y + 2.0f, 4.0f, rowh - 2.0f, accent, rule_alpha);
				}
				canvas->Fill(14.0f, y + 11.0f, 20.0f, 20.0f, Watch_Colour(house));
				char const * label = SuperWeaponTypes[row.ID]->Full_Name();
				float size = Fit_Size(*canvas, label, SHELL_FONT_BODY_BOLD, 20.0f, 13.0f, 260.0f);
				draw_watch_text(44.0f, y + 9.0f, label, SHELL_FONT_BODY_BOLD, size, SHELL_WHITE);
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
				} else if (row.ChargeDrain) {
					strcpy(value, "CHARGING");
					ink = SHELL_MUTED;
				} else {
					Format_Clock(value, row.Seconds, "");
				}
				float const vsize = Fit_Size(*canvas, value, SHELL_FONT_HUD_NUM, 22.0f, 16.0f, 136.0f);
				draw_watch_text(boxw - 14.0f, y + 8.0f + (22.0f - vsize) * 0.5f, value, SHELL_FONT_HUD_NUM, vsize, ink, SHELL_ALIGN_RIGHT);
				y += rowh;
			}
			if (more > 0) {
				char text[32];
				sprintf(text, "+%d MORE", more);
				if (shadow_text) {
					canvas->Text(15.5f, y + 7.5f, text, SHELL_FONT_HUD_LABEL, 18.0f, 0x050709, SHELL_ALIGN_LEFT, 0.1f, 210);
				}
				canvas->Text(14.0f, y + 6.0f, text, SHELL_FONT_HUD_LABEL, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);
			}
			if (rule_alpha > 0) {
				canvas->Frame(0.0f, 0.0f, boxw, boxh, 2.0f, SHELL_RULE2, rule_alpha);
			}
			canvas->Clear_Clip();
			canvas->Sync();
			if (alpha_plate) {
				Copy_Alpha_Keyed_Canvas(*canvas, width, height, *_WatchGadget.Image, AccessOptions.HudPopupBackground);
			} else {
				Copy_Canvas(*canvas, 0, 0, width, height, *_WatchGadget.Image, 0, 0);
			}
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

// The map editor's bar has the top of the battlefield (liveplayview.h); what else stands there goes below it.
int Below_Editor_Bar(int top)
{
	LivePlay::Box const bar = LivePlay::Panel_Bounds();
	return((bar.W > 0) ? std::max(top, bar.Y + bar.H + (int)(8.0f * _Scale)) : top);
}


/// <summary>
/// The top of a mode tracker strip: the top edge of the battlefield, or below the mission timer
/// or whatever gadget is given when one is showing.
/// </summary>
int Strip_Top(HudOverlayClass const * above)
{
	int top = Below_Editor_Bar(Tactical_Screen_Rect().Y + (int)(8.0f * _Scale));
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
			boxw += _Over->Measure(part.Text.c_str(), SHELL_FONT_HUD_LABEL, size, 0.08f) + gap;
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
			x += _Over->Text(x, texty, shown[at].Text.c_str(), SHELL_FONT_HUD_LABEL, size, shown[at].Ink, SHELL_ALIGN_LEFT, 0.08f) + gap;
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
	std::string title(GameModes::Active().Name);
	for (char & letter : title) letter = (char)toupper((unsigned char)letter);
	Paint_Strip(_HillGadget, _DropKey, _DropImage, title.c_str(), parts, -1.0f, 0, std::string(), false, Strip_Top(nullptr));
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
	} else if (status.SecondsToNext >= 0 && status.Phase != HORDE_PHASE_LEVEL) {
		sprintf(text, "NEXT LEVEL %d:%02d", status.SecondsToNext / 60, status.SecondsToNext % 60);
		ink = status.SecondsToNext <= 10 ? SHELL_AMBER : SHELL_WHITE;
	} else {
		sprintf(text, "ENEMIES LEFT %d", status.EnemiesLeft);
	}
	parts.push_back({text, ink});
	if (status.Phase == HORDE_PHASE_LEVEL && status.SecondsToNext >= 0) {
		sprintf(text, "NEXT %d:%02d", status.SecondsToNext / 60, status.SecondsToNext % 60);
		parts.push_back({text, status.SecondsToNext <= 10 ? SHELL_AMBER : SHELL_MUTED});
	}
	if ((status.SecondsToNext < 0 || status.Phase == HORDE_PHASE_LEVEL) && status.Inbound > 0) {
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
char const * const HUD_BAY_PHOTOS[2] = {"GDSS_PHILADELPHIA.PNG", "TUNNEL_ENTRANCE.PNG"};	// GDI, Nod.
int _BayPhotoSide = -1;				// The side the values below are for.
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


// The bay panel is the local player's: GDI loads dropships, Nod loads Montauks.
bool Bay_Is_Nod(void)
{
	return(PlayerPtr != NULL && PlayerPtr->ActLike == HOUSE_BAD);
}


char const * Bay_Title(void)
{
	return(Bay_Is_Nod() ? "TUNNEL ENTRANCE" : "DROPSHIP BAY");
}


char const * Bay_Photo(void)
{
	return(HUD_BAY_PHOTOS[Bay_Is_Nod() ? 1 : 0]);
}


bool Bay_Photo_Ready(void)
{
	int const side = Bay_Is_Nod() ? 1 : 0;
	if (_BayPhotoSide != side) {
		_BayPhotoSide = side;
		_BayPhotoState = 0;
	}
	if (_BayPhotoState == 0) {
		int width = 0;
		int height = 0;
		bool const found = Shell_Image_Size(Bay_Photo(), width, height) && width >= 64 && height >= 64;
		_BayPhotoState = found ? 1 : -1;
		_BayPhotoW = width;
		_BayPhotoH = height;
		if (!found) {
			DebugString("HUD: Shell\\%s is not available; the bay panel shows the original bay art\n", Bay_Photo());
		}
	}
	return(_BayPhotoState > 0);
}


/*
**	Nod's panel plays the Nod flag, silent and over and over, in place of a still. It decodes to a
**	surface of its own, so a transmission can play beside it. When the movie is missing the still shows.
*/
char const * const HUD_BAY_FLAG = "NOD_FLAG.VQA";
VQHandle * _BayFeed = nullptr;
DSurface * _BayFeedWork = nullptr;
bool _BayFeedMissing = false;
unsigned _BayFeedLast = 0;			// When the movie last gave a frame.
unsigned _BayFeedFrames = 0;		// Frames shown so far; part of what the picture box compares.
int _BayFeedW = 0;
int _BayFeedH = 0;
std::vector<uint32_t> _BayFeedPixels;


void Bay_Feed_Stop(void)
{
	if (_BayFeed != nullptr) {
		Movie_Destroy(_BayFeed);
		delete _BayFeed;
		_BayFeed = nullptr;
	}
}


void Bay_Feed_Start(void)
{
	if (_BayFeedWork == nullptr) {
		_BayFeedWork = new DSurface(640, 480);
	}
	bool const muted = Get_Option(OPTION_NO_AUDIO);
	Set_Option(OPTION_NO_AUDIO);
	_BayFeed = _BayFeedWork->Bytes_Per_Pixel() == 2 ? Movie_Create(HUD_BAY_FLAG, _BayFeedWork, Rect(0, 0, 0, 0), Rect(0, 0, 0, 0), 0, false) : nullptr;
	if (!muted) {
		Clear_Option(OPTION_NO_AUDIO);
	}
	if (_BayFeed != nullptr && (_BayFeed->VQA->Get_VQA_Width() > _BayFeedWork->Get_Width() || _BayFeed->VQA->Get_VQA_Height() > _BayFeedWork->Get_Height())) {
		Bay_Feed_Stop();
	}
	if (_BayFeed == nullptr) {
		_BayFeedMissing = true;
		DebugString("HUD: %s cannot be played; the bay panel shows its still\n", HUD_BAY_FLAG);
		return;
	}
	_BayFeedLast = timeGetTime();
}


/// <summary>
/// Moves the flag on when its next frame is due and starts it again at the end.
/// </summary>
/// <returns>bool; Is there a frame of it to show?</returns>
bool Bay_Feed(void)
{
	if (!Bay_Is_Nod() || _BayFeedMissing) {
		return(false);
	}
	if (_BayFeed == nullptr) {
		Bay_Feed_Start();
		if (_BayFeed == nullptr) {
			return(!_BayFeedPixels.empty());
		}
	}
	bool finished = false;
	if (Movie_Advance_Frame(_BayFeed, finished)) {
		_BayFeedLast = timeGetTime();
		Rect const source = _BayFeed->InitialRect;
		uint8_t const * base = (uint8_t const *)_BayFeedWork->Lock();
		if (base != nullptr) {
			int const stride = _BayFeedWork->Stride();
			bool const is565 = Shell_Surface_Is_565();
			_BayFeedW = source.Width;
			_BayFeedH = source.Height;
			_BayFeedPixels.resize((size_t)_BayFeedW * _BayFeedH);
			for (int y = 0; y < _BayFeedH; y++) {
				uint16_t const * row = (uint16_t const *)(base + (size_t)(source.Y + y) * stride) + source.X;
				uint32_t * out = &_BayFeedPixels[(size_t)y * _BayFeedW];
				for (int x = 0; x < _BayFeedW; x++) {
					unsigned const p = row[x];
					unsigned const r = is565 ? (p >> 11) & 0x1F : (p >> 10) & 0x1F;
					unsigned const g = is565 ? (p >> 5) & 0x3F : ((p >> 5) & 0x1F) << 1;
					unsigned const b = p & 0x1F;
					out[x] = 0xFF000000u | (((r << 3) | (r >> 2)) << 16) | (((g << 2) | (g >> 4)) << 8) | ((b << 3) | (b >> 2));
				}
			}
			_BayFeedWork->Unlock();
			_BayFeedFrames++;
		}
	} else if (finished || (GameInFocus && timeGetTime() - _BayFeedLast > 1500)) {
		// The last frame stays up until the new pass gives its first.
		Bay_Feed_Stop();
	}
	return(!_BayFeedPixels.empty());
}


/// <summary>
/// Draws the bay's picture box (design units x, y, w, h; the panel is panelw by panelh) into the
/// overlay canvas: GDI's GDSS Philadelphia still drifting slowly, or Nod's waving flag, behind faint
/// scanlines and a rare line of static, or the original bay art when the picture is missing, with the station caption
/// and link tag on top and the landing zone readout below. Unless force is set it draws nothing
/// while the picture has not moved since it was last drawn.
/// </summary>
/// <returns>bool; Was the box drawn? drawn then holds its device rectangle.</returns>
bool Bay_Picture(float x, float y, float w, float h, float panelw, float panelh, DropStatusType const & status, bool force, Rect & drawn)
{
	bool const feed = Bay_Feed();
	bool const photo = feed || Bay_Photo_Ready();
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
	if (feed) {
		// The movie fills the box and is cut to it evenly.
		pich = bh;
		picw = (int)((long long)pich * _BayFeedW / _BayFeedH);
		if (picw < bw) {
			picw = bw;
			pich = (int)((long long)picw * _BayFeedH / _BayFeedW);
		}
		shiftx = (picw - bw) / 2;
		shifty = (pich - bh) / 2;
	} else if (photo) {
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
	}
	if (photo) {
		// Once in about eight seconds the picture breaks up for three tenths of a second.
		unsigned const at = tick % 80;
		unsigned const start = Bay_Noise((tick / 80) * 7919u + 1u) % 70u;
		if (at >= start && at < start + 3) {
			burst = Bay_Noise(tick * 31u + 5u) | 1u;
		}
	}
	bool const blink = photo && ((tick / 5) & 1) != 0;
	unsigned const key = ((unsigned)shiftx * 73856093u) ^ ((unsigned)shifty * 19349663u) ^ burst ^ (blink ? 0x9E3779B9u : 0u) ^ (feed ? _BayFeedFrames * 83492791u : 0u);
	if (!force && key == _BayPicKey) {
		return(false);
	}
	_BayPicKey = key;
	drawn = Rect(bx, by, bw, bh);

	unsigned const accenttext = Accent_Text();
	char text[64];
	_Over->Set_Clip(x, y, w, h);
	_Over->Fill(x, y, w, h, SHELL_GRID);
	if (feed) {
		_Over->Draw_Pixels(_BayFeedPixels.data(), _BayFeedW, _BayFeedH, (float)(bx - shiftx) / s, (float)(by - shifty) / s, (float)picw / s, (float)pich / s, 255, false, false);
	}
	if (photo) {
		if (!feed) _Over->Draw_Image(Bay_Photo(), (float)(bx - shiftx) / s, (float)(by - shifty) / s, (float)picw / s, (float)pich / s);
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
		float const tagw = _Over->Measure(tag, SHELL_FONT_HUD_LABEL, 16.0f);
		_Over->Text(x + w - 12.0f, y + 9.0f, tag, SHELL_FONT_HUD_LABEL, 16.0f, linkink, SHELL_ALIGN_RIGHT);
		Bay_Text(x + 36.0f, y + 5.0f, w - 36.0f - tagw - 28.0f, Bay_Is_Nod() ? "TUNNEL NETWORK" : "GDSS PHILADELPHIA", SHELL_FONT_HUD_LABEL, 20.0f, SHELL_WHITE);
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
	float const shipsw = _Over->Measure(text, SHELL_FONT_HUD_NUM, 20.0f);
	_Over->Text(x + w - 12.0f, y + h - 31.0f, text, SHELL_FONT_HUD_NUM, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT);
	sprintf(text, "LZ %s", status.NoBay ? "HELD ZONE" : (status.Forward ? "FORWARD" : "BAY APRON"));
	Bay_Text(x + 12.0f, y + h - 31.0f, w - 24.0f - shipsw - 16.0f, text, SHELL_FONT_HUD_LABEL, 20.0f, status.Forward ? accenttext : SHELL_SOFT);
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
	// Keep the visible buttons and their press coordinates together throughout the drawer's travel.
	Rect const sample = _BayGadget.Source;
	float const x = (sample.X + (xy.X - _BayBox.X) * ((float)sample.Width / _BayBox.Width)) / _Scale;
	float const y = (sample.Y + (xy.Y - _BayBox.Y) * ((float)sample.Height / _BayBox.Height)) / _Scale;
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
		ok = GameModes::Drop_Catalog_Entry(PlayerPtr, _BayCursor, entry) && GameModes::Drop_Can_Load(PlayerPtr, _BayShip, entry.Type) == DROP_REFUSE_NONE;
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
	if (_BayBox.Width <= 0 || Keyboard == NULL || Hud_Wheel_Is_Open()) {
		return(false);
	}
	if ((flags & (GadgetClass::LEFTPRESS|GadgetClass::RIGHTPRESS)) == 0) {
		return((flags & (GadgetClass::LEFTRELEASE|GadgetClass::RIGHTRELEASE)) != 0);
	}
	int const hit = Bay_Hit(Point2D(Keyboard->MouseQX, Keyboard->MouseQY));
	if (hit == -2) {
		return(false);
	}
	if (!_BayWasPrematch && !_BayIsOpen && hit != BAY_HIT_TAB) return(true);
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
	if (_BayBox.Width <= 0 || !_BayFocus || PlayerPtr == NULL || input == KN_NONE || (input & KN_RLSE_BIT) != 0 || _LogIsOn || Hud_Wheel_Is_Open() || Session.Messages.Is_Edit()) {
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
			if (code >= (KN_1 & 0xFF) && code <= (KN_9 & 0xFF) && code - (KN_1 & 0xFF) < GameModes::Drop_Preset_Count(PlayerPtr)) {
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
	_Over->Frame(x, y, w, h, 2.0f, hover && enabled ? Accent_Edge() : SHELL_RULE2);
	float keyw = 0.0f;
	if (key != nullptr && key[0] != '\0') {
		keyw = _Over->Measure(key, SHELL_FONT_HUD_NUM, 18.0f) + 16.0f;
		_Over->Frame(x + w - keyw - 8.0f, y + (h - 30.0f) / 2.0f, keyw, 30.0f, 2.0f, on && enabled ? SHELL_BLACK : SHELL_RULE2);
		_Over->Text(x + w - 8.0f - keyw / 2.0f, y + (h - 30.0f) / 2.0f + 4.0f, key, SHELL_FONT_HUD_NUM, 18.0f, on && enabled ? SHELL_BLACK : SHELL_MUTED, SHELL_ALIGN_CENTER);
		keyw += 8.0f;
	}
	Bay_Text(x + 12.0f, y + (h - 22.0f * 1.3f) / 2.0f, w - 24.0f - keyw, label, SHELL_FONT_BODY_BOLD, 22.0f, ink);
	Bay_Hit_Add(x, y, w, h, id);
}


Rect Bay_Tab_Box(void)
{
	Rect const field = Tactical_Screen_Rect();
	return Rect(field.X + (int)(16.0f * _Scale), field.Y + (int)(field.Height * 0.32f),
		(int)ceilf(HUD_BAY_TAB_W * _Scale), (int)ceilf(HUD_BAY_TAB_H * _Scale));
}


/// <summary>
/// The bay drawer's tab while it is shut: a button at the left edge of the battlefield that
/// opens it, showing how much cargo is bought.
/// </summary>
void Bay_Tab(DropStatusType const & status)
{
	Rect const tab = Bay_Tab_Box();
	int const width = tab.Width;
	int const height = tab.Height;
	if (width > Tactical_Screen_Rect().Width || height > Tactical_Screen_Rect().Height || !Ready_Overlay(_BayGadget, width, height)) {
		return;
	}
	std::string const key = Command_Key(Find_Command("DropshipBay"));
	DropBayShipType cargo[2]{};
	GameModes::Drop_Bay_Ship(PlayerPtr, 0, cargo[0]);
	GameModes::Drop_Bay_Ship(PlayerPtr, 1, cargo[1]);
	_BayBox = tab;
	_BayGadget.Present(_BayBox, width, height);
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
			float const chipw = _Over->Measure(key.c_str(), SHELL_FONT_HUD_NUM, 20.0f) + 18.0f;
			_Over->Frame(right - chipw, 15.0f, chipw, 34.0f, 2.0f, SHELL_RULE2);
			_Over->Text(right - chipw / 2.0f, 20.0f, key.c_str(), SHELL_FONT_HUD_NUM, 20.0f, SHELL_WHITE, SHELL_ALIGN_CENTER);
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
		float const tonsw = _Over->Measure(tons, SHELL_FONT_HUD_NUM, 20.0f);
		_Over->Text(right, 20.0f, tons, SHELL_FONT_HUD_NUM, 20.0f, status.Hold || status.Locked ? SHELL_AMBER : Accent_Text(), SHELL_ALIGN_RIGHT);
		right -= tonsw + 12.0f;
		Bay_Text(22.0f, 16.0f, right - 22.0f, Bay_Title(), SHELL_FONT_DISPLAY, 26.0f, SHELL_WHITE);
		_Over->Frame(0.0f, 0.0f, w, h, 2.0f, hover ? Accent_Edge() : SHELL_RULE2);
		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, width, height, *_BayGadget.Image, 0, 0);
	}
}


/// <summary>
/// The open bay: the gantry picture with the wave's ships, the switches and presets, a card per
/// ship with its seats, the catalog of units with their weight, price and when they may fly, a
/// line about whatever the mouse or the keys are on, and the launch or close button. Laid out
/// in design units, drawn again only when something it shows changes.
/// </summary>
void Bay_Panel(DropStatusType const & status, float progress)
{
	bool const prematch = status.Prematch;
	float const W = HUD_BAY_W;
	float const pad = 24.0f;
	float const maxh = Tactical_Screen_Rect().Height / _Scale - 32.0f;
	_BayCount = GameModes::Drop_Catalog_Count(PlayerPtr);
	_BayCursor = std::clamp(_BayCursor, 0, std::max(0, _BayCount - 1));
	_BayShip = std::clamp(_BayShip, 0, 1);
	int const presets = std::min(GameModes::Drop_Preset_Count(PlayerPtr), 8);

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
	_BayBox = HudMotion::Between(Bay_Tab_Box(), Rect(x, y, width, height), progress);
	_BayGadget.Present(_BayBox, width, height);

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
		GameModes::Drop_Catalog_Entry(PlayerPtr, index, entries[index]);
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
	hash = Hash_Add(hash, (unsigned)(PlayerPtr != NULL ? PlayerPtr->Granted_Veterancy_Rank() : 0));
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
		Draw_Glyph(*_Over, Bay_Is_Nod() ? GLYPH_NOD : GLYPH_GDI, 16.0f, 10.0f, 44.0f, SHELL_BLACK, accent);
		float const titlew = _Over->Measure(Bay_Title(), SHELL_FONT_DISPLAY, 34.0f);
		_Over->Text(72.0f, 12.0f, Bay_Title(), SHELL_FONT_DISPLAY, 34.0f, SHELL_BLACK, SHELL_ALIGN_LEFT, 0.06f);
		sprintf(text, "WAVE %d " SHELL_DOT " TIER %d " SHELL_DOT " %d SHIP%s " SHELL_DOT " %dT EACH", status.NextWave, status.Tier, status.Ships, status.Ships == 1 ? "" : "S", status.Capacity);
		float const headright = prematch ? W - pad : W - headh - 12.0f;
		float const headroom = headright - (72.0f + titlew + 32.0f);
		Bay_Text(headright, 18.0f, headroom, text, SHELL_FONT_HUD_LABEL, 24.0f, SHELL_BLACK, SHELL_ALIGN_RIGHT);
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
		float const valuew = _Over->Measure(value, SHELL_FONT_HUD_NUM, 26.0f);
		_Over->Text(W - pad, headh + 11.0f, value, SHELL_FONT_HUD_NUM, 26.0f, accenttext, SHELL_ALIGN_RIGHT);
		Bay_Text(pad, headh + 13.0f, W - 2.0f * pad - valuew - 24.0f, text, SHELL_FONT_HUD_LABEL, 24.0f, ink);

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
		Bay_Text(colx, presety, colw, text, SHELL_FONT_HUD_LABEL, 18.0f, SHELL_MUTED);
		for (int preset = 0; preset < presets; preset++) {
			float const px = colx + (preset % 4) * (chipw + 10.0f);
			float const py = presety + 28.0f + (preset / 4) * (chiph + 10.0f);
			bool const over = hover == BAY_HIT_PRESET + preset;
			_Over->Fill(px, py, chipw, chiph, over ? SHELL_PANEL2 : SHELL_PANEL);
			_Over->Frame(px, py, chipw, chiph, 2.0f, over ? Accent_Edge() : SHELL_RULE);
			sprintf(text, "%d %s", preset + 1, GameModes::Drop_Preset_Name(PlayerPtr, preset));
			Bay_Text(px + 10.0f, py + 10.0f, chipw - 20.0f, text, SHELL_FONT_HUD_LABEL, 18.0f, status.Locked ? SHELL_RULE2 : SHELL_SOFT);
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
			float const flightw = std::min(_Over->Measure(flight, SHELL_FONT_HUD_LABEL, 18.0f), 300.0f);
			Bay_Text(statex, top + 12.0f, W - pad - 14.0f - flightw - 16.0f - statex, text, SHELL_FONT_HUD_LABEL, 20.0f, SHELL_SOFT);
			Bay_Text(W - pad - 14.0f, top + 13.0f, 300.0f, flight, SHELL_FONT_HUD_LABEL, 18.0f, flies ? SHELL_MUTED : SHELL_AMBER, SHELL_ALIGN_RIGHT);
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
						float const bx = sx + (slotw - cw) / 2.0f;
						float const by = sy + 6.0f;
						Draw_Cameo(*_Over, *cameo, false, bx, by, cw, ch);
						int const rank = Production_Cameo_Rank(cargo[ship].Types[slot], PlayerPtr);
						if (rank > 0) {
							Draw_Cameo_Rank(*_Over, rank, bx, by, cw, ch);
						}
					}
				} else {
					sprintf(text, "%d", slot + 1);
					_Over->Text(sx + slotw / 2.0f, sy + sloth / 2.0f - 14.0f, text, SHELL_FONT_HUD_NUM, 22.0f, SHELL_RULE2, SHELL_ALIGN_CENTER);
				}
				_Over->Frame(sx, sy, slotw, sloth, over ? 3.0f : 2.0f, over ? SHELL_RED : SHELL_RULE);
			}
			_Over->Frame(pad, top, W - 2.0f * pad, shiph, chosen ? 3.0f : 2.0f, chosen ? Accent_Edge() : SHELL_RULE2);
		}

		// The catalog.
		sprintf(text, "CARGO " SHELL_DOT " CLICK OR ENTER LOADS SHIP %d " SHELL_DOT " CLICK A SEAT TO UNLOAD IT", _BayShip + 1);
		Bay_Text(pad, caty + 6.0f, W - 2.0f * pad, text, SHELL_FONT_HUD_LABEL, 20.0f, SHELL_MUTED);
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
					float const bx = cx + (cellw - cw) / 2.0f;
					float const by = cy + 8.0f;
					Draw_Cameo(*_Over, *cameo, later, bx, by, cw, ch);
					int const rank = Production_Cameo_Rank(entry.Type, PlayerPtr);
					if (rank > 0) {
						Draw_Cameo_Rank(*_Over, rank, bx, by, cw, ch, false, later);
					}
				} else {
					std::string const shown = Cameo_Title(*_Over, entry.Type->Full_Name(), SHELL_FONT_BODY_BOLD, 20.0f, cellw - 16.0f);
					_Over->Text(cx + cellw / 2.0f, cy + 40.0f, shown.c_str(), SHELL_FONT_BODY_BOLD, 20.0f, later ? SHELL_RULE2 : SHELL_WHITE, SHELL_ALIGN_CENTER);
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
					float const tagw = _Over->Measure(text, SHELL_FONT_HUD_NUM, 18.0f) + 14.0f;
					_Over->Fill(cx + cellw - tagw - 6.0f, cy + 6.0f, tagw, 28.0f, why == DROP_REFUSE_TIER ? accent : SHELL_RED);
					_Over->Text(cx + cellw - 6.0f - tagw / 2.0f, cy + 9.0f, text, SHELL_FONT_HUD_NUM, 18.0f, SHELL_BLACK, SHELL_ALIGN_CENTER);
				}
				Bay_Credits(value, entry.Type->Cost_Of(PlayerPtr), "");
				Bay_Text(cx + 10.0f, cy + ch + 20.0f, cellw * 0.6f - 10.0f, value, SHELL_FONT_HUD_NUM, 22.0f, why == DROP_REFUSE_MONEY ? SHELL_RED : (later ? SHELL_RULE2 : SHELL_WHITE));
				sprintf(text, "%dT", entry.Tons);
				Bay_Text(cx + cellw - 10.0f, cy + ch + 20.0f, cellw * 0.4f - 10.0f, text, SHELL_FONT_HUD_NUM, 22.0f, (why == DROP_REFUSE_WEIGHT || why == DROP_REFUSE_SEATS) ? SHELL_RED : accenttext, SHELL_ALIGN_RIGHT);
				_Over->Frame(cx, cy, cellw, cellh, (over || cursor) ? 3.0f : 2.0f, (over || cursor) ? (usable ? Accent_Edge() : SHELL_RED) : SHELL_RULE);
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
			snprintf(text, sizeof(text), "EMPTY SHIP %d AND LOAD %s (WHAT FITS, IS ALLOWED AND IS AFFORDABLE)", _BayShip + 1, GameModes::Drop_Preset_Name(PlayerPtr, subject - BAY_HIT_PRESET));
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
		Bay_Text(pad + 14.0f, infoy + 14.0f, W - 2.0f * pad - 28.0f, text, SHELL_FONT_HUD_LABEL, 20.0f, infoink);

		// Footer: totals and the launch or close button.
		Bay_Credits(value, cargo[0].Cost + cargo[1].Cost, " CR");
		sprintf(text, "BOUGHT %s " SHELL_DOT " %dT ABOARD", value, cargo[0].Tons + cargo[1].Tons);
		Bay_Text(pad, footy + 26.0f, W - 3.0f * pad - launchw, text, SHELL_FONT_HUD_LABEL, 22.0f, SHELL_SOFT);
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
			unsigned launchink = prematch && can ? SHELL_BLACK : SHELL_WHITE;
			if (prematch && can && over) {
				// The holotable's hovered call to action (Shell_Focus style A): accent bar along the bottom, accent
				// border drawn through Shell_Focus_Frame so the frame does not cover the bar.
				ShellFocusInkType mark = Shell_Focus(*_Over, bx, by, launchw, bh, Hud_Focus_Palette(), true);
				launchink = mark.Ink;
				mark.Border = mark.Accent;
				Shell_Focus_Frame(*_Over, bx, by, launchw, bh, 2.0f, mark);
			} else {
				_Over->Fill(bx, by, launchw, bh, fill);
				_Over->Frame(bx, by, launchw, bh, 2.0f, prematch && can ? SHELL_GREEN : (over ? Accent_Edge() : SHELL_RULE2));
			}
			if (prematch) {
				strcpy(text, launched ? "LAUNCHED" : "LAUNCH WAVE 1  [G]");
			} else if (!baykey.empty()) {
				snprintf(text, sizeof(text), "CLOSE  [%s]", baykey.c_str());
			} else {
				strcpy(text, "CLOSE");
			}
			Bay_Text(bx + launchw / 2.0f, by + (bh - 28.0f * 1.3f) / 2.0f, launchw - 24.0f, text, SHELL_FONT_DISPLAY, 28.0f, launchink, SHELL_ALIGN_CENTER);
		}

		_Over->Frame(0.0f, 0.0f, W, H, 3.0f, _BayFocus ? Accent_Edge() : SHELL_RULE2);
		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, width, height, *_BayGadget.Image, 0, 0);
	} else if (Bay_Is_Nod() || Bay_Photo_Ready()) {
		// Only the picture box moves while the rest of the panel stands still.
		Rect picture;
		_Over->Set_Transform(_Scale, 0.0f, 0.0f);
		if (Bay_Picture(pad, bodyy, artw, arth, W, H, status, false, picture)) {
			_Over->Clear_Clip();
			_Over->Sync();
			Copy_Canvas(*_Over, picture.X, picture.Y, picture.Width, picture.Height, *_BayGadget.Image, picture.X, picture.Y);
		}
	}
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
		_BayMotion = {};
		_BayIsOpen = false;
		_BayFocus = false;
		_BayWasPrematch = false;
		_BayReadySent = false;
		_BayKey = 0;
		Bay_Feed_Stop();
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
	float const progress = _BayMotion.Sample(_BayIsOpen, timeGetTime(), status.Prematch || Hud_Instant());
	if (status.Prematch || _BayIsOpen || progress > 0.0f) {
		Bay_Panel(status, status.Prematch ? 1.0f : progress);
		// A pre-match bay that stays undrawable (no room for it) must not hold the first wave back.
		static int undrawn = 0;
		undrawn = (status.Prematch && _BayBox.Width <= 0) ? undrawn + 1 : 0;
		if (undrawn >= 120 && !status.Ready && !_BayReadySent) {
			Bay_Send(DROP_OP_READY, 0, 0, nullptr);
			_BayReadySent = true;
		}
	} else {
		_BayFocus = false;
		Bay_Feed_Stop();
		Bay_Tab(status);
	}
}


/// <summary>
/// Keeps the end-of-game banner, dressed like the debrief's: a win is a block of the side's
/// colour with black text and the black emblem; a loss is a dark block with the text in
/// the side's colour and the ordinary emblem. It is drawn once. A player beaten while others
/// fight on gets the battlefield back after a few seconds.
/// </summary>
void Update_Banner(void)
{
	_BannerGadget.Width = 0;
	_BannerGadget.Height = 0;
	if (_BannerIsOn && !_BannerIsWon && !_BannerIsResult && Session.Type != GAME_NORMAL && PlayerPtr != NULL && PlayerPtr->IsDefeated
		&& timeGetTime() - _BannerSince > HUD_BANNER_MS) {
		bool ending = false;
		for (int index = 0; index < Houses.Count(); index++) {
			ending = ending || (Houses[index] != NULL && (Houses[index]->IsToWin || Houses[index]->IsToLose));
		}
		_BannerIsOn = ending;
	}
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
		char text[96];
		strncpy(text, _BannerText, sizeof(text) - 1);
		text[sizeof(text) - 1] = '\0';
		Upper(text);
		float size = Fit_Size(*_Over, text, SHELL_FONT_DISPLAY, 88.0f, 28.0f, room, 0.06f);
		_Over->Text(48.0f, boxh / 2.0f - size * 0.8f, text, SHELL_FONT_DISPLAY, size, _BannerIsWon ? SHELL_BLACK : (_BannerIsResult ? SHELL_WHITE : Accent_Text()), SHELL_ALIGN_LEFT, 0.06f);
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
	_Over->Set_Skin(Hud_Skin());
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
	float const progress = _LogMotion.Sample(_LogIsOn, timeGetTime(), Hud_Instant());
	if ((!_LogIsOn && progress <= 0.0f) || !GameActive || Debug_Map || CompositeSurface == NULL) {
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
	key = Hash_Add(key, (unsigned)height);
	key = Hash_Text(key, _LogEdit.c_str());
	key = Hash_Add(key, (unsigned)(_LogScope + (caret ? 2 : 0) + (Options.ShowKeyHints ? 4 : 0) + (network ? 8 : 0) + (canspeak ? 16 : 0)));
	for (HudLogStruct const & entry : _Log) {
		key = Hash_Add(key, (unsigned)entry.Color);
	}
	if (key != _LogKey) {
		_LogKey = key;
		float const entryh = 76.0f;
		float const headh = 64.0f;
		float const rowh = 36.0f;
		float const size = 24.0f;
		float const textx = 180.0f;
		struct RowStruct { std::string Time; std::string Head; std::string Text; unsigned HeadInk; };
		std::vector<RowStruct> rows;
		std::vector<std::string> lines;
		for (HudLogStruct const & entry : _Log) {
			lines.clear();
			Wrap_Text(*_Over, entry.Text, SHELL_FONT_BODY, size, boxw - textx - 28.0f, lines);
			size_t const colon = entry.Text.find(':');
			unsigned head_ink = SHELL_WHITE;
			bool has_head = false;
			if (colon != std::string::npos && colon > 0 && colon < 64
				&& _strnicmp(entry.Text.c_str(), "Objective", 9) != 0
				&& _strnicmp(entry.Text.c_str(), "Mission", 7) != 0
				&& entry.Color >= 0 && entry.Color < ColorSchemes.Count() && ColorSchemes[entry.Color] != NULL) {
				has_head = true;
				head_ink = Scheme_Text_Ink(entry.Color);
			}
			char clock[24];
			Format_Clock(clock, entry.Seconds, "");
			for (size_t index = 0; index < lines.size(); index++) {
				std::string head;
				std::string body = lines[index];
				if (index == 0 && has_head && colon < body.size() && body[colon] == ':') {
					head = body.substr(0, colon + 1);
					body = body.substr(colon + 1);
					while (!body.empty() && body[0] == ' ') body.erase(0, 1);
				}
				rows.push_back({index == 0 ? std::string(clock) : std::string(), head, body, head_ink});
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
			float hintsize = Fit_Size(*_Over, hint, SHELL_FONT_HUD_LABEL, 20.0f, 10.0f, boxw - 220.0f, 0.06f);
			_Over->Text(boxw - 24.0f, 20.0f, hint, SHELL_FONT_HUD_LABEL, hintsize, SHELL_BLACK, SHELL_ALIGN_RIGHT, 0.06f);
		}
		if (rows.empty()) {
			_Over->Text(24.0f, headh + 16.0f, "NOTHING HAS BEEN SAID YET", SHELL_FONT_HUD_LABEL, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);
		}
		for (int row = 0; row < _LogVisible && first + row < _LogRows; row++) {
			RowStruct const & entry = rows[(size_t)(first + row)];
			float y = headh + 10.0f + row * rowh;
			if (!entry.Time.empty()) {
				Number(*_Over, 24.0f, y + 2.0f, entry.Time.c_str(), SHELL_FONT_HUD_NUM, 20.0f, SHELL_MUTED);
			}
			float bx = textx;
			if (!entry.Head.empty()) {
				_Over->Text(bx, y, entry.Head.c_str(), SHELL_FONT_BODY_BOLD, size, entry.HeadInk);
				bx += _Over->Measure(entry.Head.c_str(), SHELL_FONT_BODY_BOLD, size) + 8.0f;
			}
			_Over->Text(bx, y, entry.Text.c_str(), SHELL_FONT_BODY, size, SHELL_WHITE);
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
			_Over->Text(24.0f, baseline, "READ ONLY", SHELL_FONT_HUD_LABEL, 22.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);
		} else {
			char const * who = "SAY";
			if (network) {
				who = PlayerPtr->IsObserver ? "TO OBSERVERS" : (_LogScope == 1 ? "TO TEAM" : "TO ALL");
			}
			float whosize = Fit_Size(*_Over, who, SHELL_FONT_HUD_LABEL, 20.0f, 10.0f, textx - 36.0f, 0.1f);
			_Over->Text(24.0f, baseline + 2.0f, who, SHELL_FONT_HUD_LABEL, whosize, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.1f);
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
	Rect const field = Tactical_Screen_Rect();
	Rect const target(field.X + (field.Width - width) / 2, field.Y + (field.Height - height) / 2, width, height);
	Rect origin = Bar_Button_Rect(BAR_CHAT);
	if (!origin.Is_Valid()) origin = Rect(field.X + field.Width / 2, field.Y + field.Height - 1, 1, 1);
	_LogBox = HudMotion::Between(origin, target, progress);
	_LogGadget.Present(_LogBox, width, height);
	_LogClick.X = _LogIsOn ? 0 : _LogBox.X;
	_LogClick.Y = _LogIsOn ? 0 : _LogBox.Y;
	_LogClick.Width = _LogIsOn ? CompositeSurface->Get_Width() : _LogBox.Width;
	_LogClick.Height = _LogIsOn ? CompositeSurface->Get_Height() : _LogBox.Height;
}


/// <summary>
/// The chat panel's click handler: a click inside the panel is kept from the map, a click
/// outside it closes the panel.
/// </summary>
bool Log_Click(unsigned flags)
{
	if (Keyboard == NULL) return(false);
	if (!_LogIsOn) return _LogBox.Is_Point_Within(Point2D(Keyboard->MouseQX, Keyboard->MouseQY));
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
	if (type->Armor >= 0 && (Rule == NULL || type->Armor < Rule->ArmorTypes.Count())) {
		made += std::string(" Armour: ") + Armor_Name_From_Type(type->Armor) + ".";
	}
	return(made);
}


/// <summary>
/// Composes the tooltip for a piece of the sidebar while the map editor has it.
/// </summary>
bool Palette_Tip(int piece, int part, std::string & title, std::string & key, std::string & stats, std::string & body)
{
	if (piece == PIECE_SEARCH) {
		if (part == 2 && !LivePlay::Search_Text().empty()) {
			title = "Clear search";
			key = "ESC";
			body = "Clear the search field.";
		} else {
			title = "Search";
			key = "CTRL+F";
			body = "Search all six tabs by name or internal ID.";
		}
		return(true);
	}
	if (piece == PIECE_VIEW_TOGGLE) {
		bool const list_on = LivePlay::Palette_List_View();
		title = list_on ? "Pictures view" : "List view";
		body = list_on ? "Show items as picture cards." : "Show items as a list with full names.";
		return(true);
	}
	if (piece >= PIECE_CARD && piece < PIECE_CARD + HUD_CARDS) {
		int const slot = piece - PIECE_CARD;
		HudCardStruct const & card = _Cards[slot];
		if (card.State == CARD_EMPTY) return(false);
		if (LivePlay::Search_Active() && card.SearchIndex >= 0) {
			char const * const blocked = LivePlay::Can_Edit_Map_Text() ? "" : LivePlay::Map_Edit_Blocked_Reason();
			if (!LivePlay::Search_Item_Tip(card.SearchIndex, blocked, title, stats, body)) return(false);
			if (body.empty()) {
				TechnoTypeClass const * const type = LivePlay::Search_Item_Techno(card.SearchIndex);
				if (type != NULL) body = Build_Description(type->Name(), type);
			}
			return(!title.empty());
		}
		if (_LaidGround) {
			bool const can_edit = LivePlay::Can(LivePlay::Action::CARD);
			std::string const blocked = can_edit ? std::string() : LivePlay::Explain(LivePlay::Action::CARD).Body;
			return(LivePlay::Ground::Card_Tip(slot, can_edit, blocked.c_str(), title, body));
		}
		if (_LaidFeatures) {
			bool const can_edit = LivePlay::Can(LivePlay::Action::CARD);
			std::string const blocked = can_edit ? std::string() : LivePlay::Explain(LivePlay::Action::CARD).Body;
			return(LivePlay::Objects::Card_Tip(slot, can_edit, blocked.c_str(), title, body));
		}
		TechnoTypeClass const * const type = Fetch_Techno_Type(card.Type, card.ID);
		if (type == NULL) {
			return(false);
		}
		title = type->Full_Name();
		stats = std::string(type->Name()) + "  -  " + std::to_string(card.Cost) + " CR";
		body = Build_Description(type->Name(), type);
		return(true);
	}
	if (piece >= PIECE_TAB && piece < PIECE_TAB + HUD_TABS) {
		int const tab = piece - PIECE_TAB;
		title = _TabNames[tab];
		key = (_TabCommands[tab] != NULL) ? Command_Key(Find_Command(_TabCommands[tab])) : std::string();
		if (tab == LivePlay::GROUND_TAB) {
			body = MapSession::Is_Open() ? "Tiles, height, cliffs, shores, roads, ramps, bridges, tunnels and areas." : "A random map has no file.";
		} else if (tab == LivePlay::FEATURES_TAB) {
			body = MapSession::Is_Open() ? "Trees, Tiberium, walls, overlays, smudges and start positions." : "A random map has no file.";
		} else {
			body.clear();
		}
		return(true);
	}
	LivePlay::Help help;
	if (piece >= PIECE_MODE && piece < PIECE_MODE + HUD_MODES) {
		help = LivePlay::Explain(_ToolActions[piece - PIECE_MODE]);
	} else if (piece == PIECE_SIDES && _LaidGround && part > 0 && part <= LivePlay::Ground::Kind_Count()) {
		title = LivePlay::Ground::Kind_Title(part - 1);
		return(true);
	} else if (piece == PIECE_SIDES && _LaidFeatures && part > 0 && part <= LivePlay::Objects::Kind_Count()) {
		title = LivePlay::Objects::Kind_Title(part - 1);
		return(true);
	} else if (piece == PIECE_SIDES && !_LaidGround && !_LaidFeatures && part > 0 && part <= (int)LivePlay::Palette_Sides().size()) {
		HouseClass const * const house = Houses[LivePlay::Palette_Sides()[part - 1]];
		bool const passive = (house != NULL && house->Class != NULL && house->Class->IsMultiplayPassive);
		title = (house == PlayerPtr) ? "You" : (Session.Type == GAME_NORMAL || passive) ? house->Class->Name() : (char const *)house->IniName;
		stats = house->Class->Name();
		if (stats == title) stats.clear();
		body = "Buildings and units are placed for this side.";
		return(true);
	}
	title = help.Title;
	key = help.Key;
	body = help.Body;
	return(!title.empty());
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
	if (piece >= PIECE_COUNT + HUD_EDIT_HIT) {
		LivePlay::Help const help = LivePlay::Explain(LivePlay::Action(piece - PIECE_COUNT - HUD_EDIT_HIT));
		title = help.Title;
		key = help.Key;
		body = help.Body;
		return(!title.empty());
	}
	if (_LaidPalette && (piece == PIECE_SIDES || piece == PIECE_SEARCH || piece == PIECE_VIEW_TOGGLE
		|| (piece >= PIECE_MODE && piece < PIECE_QUEUE))) {
		return(Palette_Tip(piece, part, title, key, stats, body));
	}
	if (piece >= PIECE_COUNT + HUD_SQUAD_HIT) {
		int index = piece - PIECE_COUNT - HUD_SQUAD_HIT;
		if (index < 0 || index >= _SquadShownCount || _SquadUnits[index] == NULL) {
			return(false);
		}
		ObjectClass const * unit = _SquadUnits[index];
		TechnoTypeClass const * type = static_cast<TechnoTypeClass const *>(unit->Class_Of());
		title = (type != NULL) ? type->Full_Name() : "Unit";
		int const hp = std::clamp((int)(unit->Get_Health_Ratio() * 100.0 + 0.5), 0, 100);
		int const rank = unit->Is_Techno() ? VeteranLogic::Cameo_Rank_Of(static_cast<TechnoClass const *>(unit)->Veterancy.Experience) : 0;
		char const * rank_label = (rank >= 2) ? "  -  ELITE" : ((rank == 1) ? "  -  VETERAN" : "");
		sprintf(text, "HP %d%%%s", hp, rank_label);
		stats = text;
		std::string const status_text = HudUnitStatus::Format_Labels(Unit_Status_Mask(unit));
		if (!status_text.empty()) {
			stats += "  -  ";
			stats += status_text;
		}
		body = "Click to isolate. Shift/Right-click to remove. Ctrl-click to select matching type.";
		return(true);
	}
	if (piece >= PIECE_COUNT + HUD_ROSTER_HIT) {
		int index = piece - PIECE_COUNT - HUD_ROSTER_HIT;
		if (index < 0 || index >= _RosterShownCount) {
			return(false);
		}
		HudRosterCardStruct const & card = _RosterCards[index];
		title = card.Name;
		char const * rank_label = (card.Rank >= 2) ? "  -  ELITE" : ((card.Rank == 1) ? "  -  VETERAN" : "");
		sprintf(text, "HP %d%%%s", card.HealthPercent, rank_label);
		stats = text;
		if (card.HostName[0] != '\0') {
			stats += std::string("  -  ") + card.HostName;
		}
		if (card.CanEject) {
			body = "Click to disembark this passenger. Shift-click to disembark all passengers of this type.";
		} else {
			body = "Transport must land or surface on clear ground before passengers can disembark.";
		}
		return(true);
	}
	if (piece >= PIECE_COUNT + HUD_SUPER_HIT) {
		int index = piece - PIECE_COUNT - HUD_SUPER_HIT;
		if (index < 0 || index >= _SuperCount) {
			return(false);
		}
		HudSuperStruct const & entry = _Supers[index];
		title = entry.Name;
		int const number = _SuperPlaces[index].Key;
		char cmdname[24];
		sprintf(cmdname, "Superweapon%d", number);
		key = (number >= 1 && number <= HudSuperPack::KEYS) ? Command_Key(Find_Command(cmdname)) : std::string();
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
		if (bar >= BAR_EDITOR_OPT_BASE && bar < BAR_EDITOR_OPT_BASE + _EditorOptCount) {
			LivePlay::BarOption const & opt = _EditorOpts[bar - BAR_EDITOR_OPT_BASE];
			title = opt.TipTitle.empty() ? opt.Word : opt.TipTitle;
			key = opt.Key;
			body = opt.TipBody;
			return(!title.empty());
		}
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
		if (bar >= HUD_OBSERVER_BAR && bar < HUD_OBSERVER_BAR + OBS_COUNT) {
			int const button = bar - HUD_OBSERVER_BAR;
			title = _ObserverDefs[button].Title;
			key = _ObserverDefs[button].Key;
			if (button == OBS_BASE && _Observer.Focus < 0) body = "Watch a player first.";
			if (button == OBS_FOLLOW && !Observer_Camera_Can_Follow()) body = "Select a unit first.";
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
			if (Quick_Chat_Available()) {
				body = "Quick replies: hold, move to one and let go, or click and pick. LOG opens the chat panel.";
				if (!chatkey.empty()) {
					body += " " + chatkey + " types a line.";
				}
			} else if (!chatkey.empty()) {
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
		if (card.Rank >= 2) {
			stats += "  -  ELITE";
		} else if (card.Rank == 1) {
			stats += "  -  VETERAN";
		}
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
		int const qtab = std::clamp(Map.ActiveTab, 0, HUD_BUILD_TABS - 1);
		int list[BuildQueue::MAX];
		int const qcount = Tab_Queue_List(qtab, list);
		int const queue = piece - PIECE_QTAB;
		if (qcount <= 1 || std::find(list, list + qcount, queue) == list + qcount) {
			return(false);
		}
		title = "Build queue";
		sprintf(text, "QUEUE %d OF %d", BuildQueue::Number_Of(queue), qcount);
		stats = text;
		body = "Each production building of this kind builds its own queue, and shows the queue's number. New orders, holds, cancels and placing go to the queue chosen here. Double-click to go to its building. Aircraft always use their one queue.";
		return(true);
	}
	if (piece >= PIECE_TAB && piece < PIECE_TAB + HUD_BUILD_TABS && Spectate_Mode() == 1) {
		static char const * const _metrics[] = {"Army value", "Credits", "Income per minute", "Harvesters"};
		static char const * const _views[] = {"Compare players", "Army composition", "Live production", ""};
		static char const * const _viewkeys[] = {"O", "A", "P", ""};
		int const tab = piece - PIECE_TAB;
		title = _Observer.Compare ? _views[tab] : _metrics[tab];
		if (_Observer.Compare) {
			key = _viewkeys[tab];
			if (tab == 0) body = "Army excludes harvesters. Kills and losses use replacement costs since you started observing. Income and spending use up to one game minute. APM counts human commands.";
		}
		return(true);
	}
	if (piece >= PIECE_TAB && piece < PIECE_TAB + HUD_TABS) {
		int const tab = piece - PIECE_TAB;
		title = _TabNames[tab];
		key = (_TabCommands[tab] != NULL) ? Command_Key(Find_Command(_TabCommands[tab])) : std::string();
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
	if (piece == PIECE_ACTIVITY && Observer_View_Spectating()) {
		if (part == 0) {
			title = "Activity";
			body = _Observer.Compare ? "Click to show events involving either pinned side or all players."
				: "Watch a player and click here to filter the feed. Space jumps to the most important recent fight.";
			return true;
		}
		if (part < 0) {
			title = "Superweapons";
			for (auto const & timer : _Observer.Timers) stats += timer + "\n";
			return true;
		}
		int const index = Observer_Index(_Observer.Offset + part - 1);
		if (index < 0) return false;
		auto const & event = _Observer.Events[index];
		title = event.Text;
		auto const & fight = event.Fight;
		if (fight.First >= 0) {
			auto losses = [&](int slot, ObserverBattle::Loss const & lost) {
				stats += "P" + std::to_string(slot + 1) + "  " + (char const *)_Observer.Stats[slot].House->IniName
					+ "    " + std::to_string(lost.Count) + " LOST    " + std::to_string(lost.Credits) + " CR\n";
				if (!lost.Name.empty()) {
					body += "P" + std::to_string(slot + 1) + " lost " + lost.Name;
					if (lost.Count > 1) body += " and " + std::to_string(lost.Count - 1) + " more";
					body += ". ";
				}
			};
			losses(fight.First, fight.Left);
			losses(fight.Second, fight.Right);
			body += "Credits show replacement cost. ";
		}
		if (event.Located) body += "Click to jump. Backspace returns.";
		return true;
	}
	if (piece == PIECE_HOUSELIST && _Observer.Compare) {
		auto const & panel = _Observer;
		if (part == COMPARE_LEFT || part == COMPARE_RIGHT) {
			int const side = part - COMPARE_LEFT;
			title = panel.Pins.Teams ? "Pinned team" : "Pinned player";
			for (int i = 0; i < panel.Count; ++i) {
				if (panel.Pins.Side(i) == side) stats += "P" + std::to_string(i + 1) + "  " + (char const *)panel.Stats[i].House->IniName + "\n";
			}
			body = "Click for the next side. Right-click for the previous side.";
		} else if (part >= COMPARE_ITEM) {
			auto const & items = panel.Side[(part - COMPARE_ITEM) % 2].Items;
			int const at = panel.Page * ObserverCompare::PAGE_SIZE + (part - COMPARE_ITEM) / 2;
			if (at >= int(items.size())) return false;
			auto const & item = items[at];
			title = item.Type->Full_Name();
			if (panel.View == ObserverCompare::ARMY) {
				stats = std::to_string(item.Count) + " IN THE FIELD";
			} else {
				stats = "P" + std::to_string(item.Slot + 1) + "   QUEUE " + std::to_string(item.Line) + "   " +
					(item.Progress < 0 ? std::to_string(item.Count) + " WAITING" : std::to_string(item.Progress) + "%  " + item.Status);
				body = "Each queue lists the current order followed by waiting orders.";
			}
		} else return false;
		return true;
	}
	if (piece == PIECE_TEAMS) {
		title = _Observer.Pins.Teams ? "Compare players" : "Compare teams";
		key = "T";
		return true;
	}
	if (piece == PIECE_HOUSELIST || piece == PIECE_HOUSEBAR) {
		HouseClass * houses[HUD_WATCH_HOUSES];
		int const count = Observer_View_Houses(houses, HUD_WATCH_HOUSES);
		int const index = (piece == PIECE_HOUSELIST) ? part - 1 : part - 2;
		if (piece == PIECE_HOUSEBAR && part == 1) {
			title = _ObserverDefs[OBS_ALL].Title;
			key = _ObserverDefs[OBS_ALL].Key;
			return(true);
		}
		if (part <= 0 || index < 0 || index >= count) {
			return(false);
		}
		title = (char const *)houses[index]->IniName;
		stats = houses[index]->IsDefeated ? "DEFEATED" : "WATCH";
		key = index < 9 ? std::to_string(index + 1) : "Shift+" + std::to_string(index - 8);
		body = "A second click or B shows the base.";
		std::string const play = Computer_Play(houses[index]);
		if (!play.empty()) {
			stats = "COMPUTER " SHELL_DOT " " + play + "  -  " + stats;
		}
		return(true);
	}
	HouseClass const * readout = Observer_View_Spectating() ? Observer_View_House() : PlayerPtr;
	switch (piece) {
		case PIECE_CREDITS:
			title = "Credits";
			if (readout == NULL || Spectate_Mode() == 1) {
				return(false);
			}
			body = "Funds available, and the income from harvesting over the last minute of play.";
			if (TeamFunds::Is_Shared()) {
				sprintf(text, "%s OF THEM YOUR OWN", TeamFunds::Sum_Text(readout->Own_Money()).c_str());
				stats = text;
				body = "The funds you share with your allies. What you buy is paid from your own first. Your income from harvesting over the last minute of play is below.";
			}
			return(true);
		case PIECE_POWER:
			title = "Power";
			if (readout != NULL) {
				sprintf(text, "OUTPUT %d  -  DRAIN %d", readout->Power, readout->Drain);
				stats = text;
			}
			body = "Low power slows production and shuts down defences and radar.";
			return(true);
		case PIECE_RADARHEAD:
		case PIECE_CLOCK:
			if (part == 1 || piece == PIECE_RADARHEAD) {
				title = "Match time, game clock & weather";
				std::string line1;
				std::string line2;
				WeatherWord::Readout sky;
				if (IonStormClass::Weather_Readout(sky) && sky.Now != WeatherWord::WORD_NONE) {
					line1 = "WIND ";
					line1 += Wind_Label(Wind_Screen_Direction());
					line1 += " (";
					line1 += WeatherWind::Force_Label(IonStormClass::Sim_Wind_Speed());
					line1 += ")";
					if (sky.Next != WeatherWord::WORD_NONE) {
						char eta[32];
						WeatherWord::Format_Eta(eta, sizeof(eta), sky.NextSeconds);
						char next[40];
						WeatherWord::Upper(next, sizeof(next), WeatherWord::Name(sky.Next));
						WeatherWord::Upper(eta, sizeof(eta), eta);
						sprintf(text, "NEXT: %s %s", next, eta);
						line1 += "  " SHELL_DOT "  ";
						line1 += text;
					}
				}
				int moon = 0;
				if (IonStormClass::Moon_Phase(moon)) {
					char phase[32];
					WeatherWord::Upper(phase, sizeof(phase), Lunar::Name(moon));
					sprintf(text, "MOON: %s", phase);
					line2 = text;
				}
				stats = line1;
				if (!line2.empty()) {
					if (!stats.empty()) stats += "\n";
					stats += line2;
				}
				body.clear();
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
/// Fills one icon of the set turned a quarter: clockwise when right is set, else counter-clockwise.
/// </summary>
void Draw_Glyph_Turned(ShellCanvasClass & canvas, int glyph, bool right, float x, float y, float size, unsigned rgb, unsigned ground)
{
	if (glyph < 0 || glyph >= GLYPH_COUNT) return;
	ShellSkin::SkinType const * const skin = canvas.Get_Skin();
	unsigned ink = rgb;
	unsigned back = ground;
	if (skin != nullptr) {
		int ignore = 255;
		skin->Map(ShellSkin::FILL, ink, ignore);
		ignore = 255;
		skin->Map(ShellSkin::FILL, back, ignore);
	}
	canvas.Set_Skin(nullptr);
	HudIconEntry const & icon = HudIcons[glyph];
	float const scale = size / 48.0f;
	auto turn = [&](float gx, float gy, float & sx, float & sy) {
		sx = x + (right ? 48.0f - gy : gy) * scale;
		sy = y + (right ? gx : 48.0f - gx) * scale;
	};
	float work[64];
	for (int index = 0; index < icon.Count; index++) {
		HudIconElement const & element = HudIconElements[icon.First + index];
		float const * at = HudIconPoints + element.Start * 2;
		unsigned const colour = element.Cut ? back : ink;
		if (element.Kind == HUD_ICON_CIRCLE) {
			float cx;
			float cy;
			turn(at[0], at[1], cx, cy);
			canvas.Ellipse(cx, cy, at[2] * scale, at[2] * scale, colour);
			continue;
		}
		int const count = std::min((int)element.Count, 32);
		for (int point = 0; point < count; point++) {
			turn(at[point * 2], at[point * 2 + 1], work[point * 2], work[point * 2 + 1]);
		}
		canvas.Polygon_Any(work, count, colour);
	}
	canvas.Set_Skin(skin);
}


/// <summary>
/// Keeps the super weapon and support power cards: a block of cards at the centre of the
/// battlefield's left edge, four to a row, the second row above the first, so that a card never
/// moves when a later one comes or goes and none lies under the arch that opens on the command
/// bar. Collapsed (the default) only the READY cards and the one being aimed are shown, packed
/// from the left; the reveal button beside them shows the rest and counts the hidden ones. Each
/// card shows the weapon's logo under a state header with the key number that fires it, a
/// charge foot, the cost and the level pips. Drawn again only when a charge step, the state, the
/// flash step, the cost, the hover or a card's place on the screen changes.
/// </summary>
void Update_Super(void)
{
	_SuperCount = 0;
	_SuperGadget.Width = 0;
	_SuperGadget.Height = 0;
	if (!GameActive || !ScenarioActive || Debug_Map || PlayerPtr == NULL || CompositeSurface == NULL || !_IsLaidOut) {
		_SuperKey = 0;
		_SuperGadget.SkipBlit = false;
		GpuShell_Clear_Hud_Super();
		return;
	}

	/*
	**	Weapons are numbered in the order they appear; one that goes is dropped from the list.
	*/
	unsigned now = timeGetTime();
	auto present = [](int id) {
		SuperClass const * super = ((unsigned)id < (unsigned)PlayerPtr->SuperWeapon.Count()) ? PlayerPtr->SuperWeapon[id] : NULL;
		return(super != NULL && (super->Is_Present() || id < _SuperDemo));
	};
	for (size_t at = 0; at < _SuperOrder.size();) {
		int id = _SuperOrder[at];
		if (!present(id)) {
			_SuperOrder.erase(_SuperOrder.begin() + at);
			_SuperWasReady.erase(id);
			_SuperSlides.erase(id);
		} else {
			at++;
		}
	}
	for (int id = 0; id < PlayerPtr->SuperWeapon.Count(); id++) {
		if (present(id) && std::find(_SuperOrder.begin(), _SuperOrder.end(), id) == _SuperOrder.end()) {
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
		strncpy(entry.Stem, SuperWeaponTypes[id]->Sidebar_Image_For_House(PlayerPtr), sizeof(entry.Stem) - 1);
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
		_SuperGadget.SkipBlit = false;
		GpuShell_Clear_Hud_Super();
		Super_Log(0, nullptr);
		return;
	}

	// Each card 128 x 124 u: a 24 u header, the 128 x 96 cameo, a 4 u charge foot; a 4 u frame when READY or ACTIVE.
	float const cw = HudSuperPack::CARD_W;
	float const ch = HudSuperPack::CARD_H;
	float const hh = 24.0f;
	float const block_top = HudSuperPack::Block_Top(count);
	float const blockh = HudSuperPack::Block_Height(HudSuperPack::Rows(count));
	Rect const & area = Tactical_Screen_Rect();
	int const bottom = (_BarGadget.Width > 0) ? _BarGadget.Y : CompositeSurface->Get_Height();
	int left = area.X + (int)(HudSuperPack::TARGET_X * _Scale);
	int top = area.Y + area.Height / 2 + (int)floorf(block_top * _Scale);
	if (_BayBox.Width > 0) {
		// Orbital Drop's bay stands at the same edge: the block goes below its tab, or beside its open panel.
		if (_BayBox.Height <= (int)ceilf(HUD_BAY_TAB_H * _Scale)) {
			top = std::max(top, _BayBox.Y + _BayBox.Height + (int)(12.0f * _Scale));
		} else {
			left = std::max(left, _BayBox.X + _BayBox.Width + (int)(12.0f * _Scale));
		}
	}
	int const height = (int)ceilf(blockh * _Scale);
	top = std::min(top, bottom - height);
	if (top < area.Y) {
		_SuperKey = 0;
		_SuperGadget.SkipBlit = false;
		GpuShell_Clear_Hud_Super();
		Super_Log(0, nullptr);
		return;
	}

	/*
	**	Collapsed, only the READY cards and the one being aimed are shown, packed from the left;
	**	the others wait in the edge. Every change of a card's place slides it there.
	*/
	HudSuperPack::Card packs[HUD_SUPER_MAX];
	for (int index = 0; index < count; index++) {
		packs[index].Ready = (_Supers[index].State == HSUP_READY);
		packs[index].Aimed = (Map.IsTargettingMode == _Supers[index].ID);
		packs[index].Active = (_Supers[index].State == HSUP_ACTIVE);
	}
	int const hidden = HudSuperPack::Pack(packs, count, _SuperOpen, _SuperPlaces);
	bool const instant = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
	float cardx[HUD_SUPER_MAX];
	float cardy[HUD_SUPER_MAX];
	bool visible[HUD_SUPER_MAX];
	bool moving = false;
	float right = HudSuperPack::TARGET_X + HudSuperPack::TARGET_W;
	for (int index = 0; index < count; index++) {
		HudSuperPack::Box const rest = HudSuperPack::Rest_Box(_SuperPlaces[index], count);
		HudSuperPack::Slide & slide = _SuperSlides[_Supers[index].ID];
		slide.Aim(rest.X, rest.Y, now, instant);
		slide.At(now, cardx[index], cardy[index]);
		moving = moving || slide.Is_Moving(now);
		visible[index] = cardx[index] + cw > HudSuperPack::CARDS_X + 0.5f;
		if (visible[index]) {
			right = std::max(right, cardx[index] + cw);
		}
	}
	bool const counted = hidden > 0 && (!_SuperOpen || moving);
	int const width = (int)ceilf((right - HudSuperPack::TARGET_X) * _Scale);
	int const max_w = std::max(width, (int)ceilf((HudSuperPack::CARDS_X + std::min(count, HudSuperPack::PER_ROW) * (cw + HudSuperPack::GAP) - HudSuperPack::TARGET_X) * _Scale));
	if (!Ready_Overlay(_SuperGadget, max_w, height) || !Super_Ready(max_w, height)) {
		_SuperKey = 0;
		_SuperGadget.SkipBlit = false;
		GpuShell_Clear_Hud_Super();
		return;
	}
	if (_SuperGadget.Image != _SuperImage) {
		_SuperImage = _SuperGadget.Image;
		_SuperKey = 0;
	}

	// The gadget's corner in design units: x from the battlefield's left, y from its centre.
	auto pixel_x = [&](float x) {return(floorf((x - HudSuperPack::TARGET_X) * _Scale + 0.5f));};
	auto pixel_y = [&](float y) {return(floorf((y - block_top) * _Scale + 0.5f));};
	unsigned accent = Accent();
	bool const target_hover = (_Hover == PIECE_COUNT + HUD_SUPER_HIT + HUD_SUPER_TARGET);
	unsigned long long key = 1469598103934665603ULL;
	key = Hash_Add(key, (unsigned)count);
	key = Hash_Add(key, accent);
	key = Hash_Add(key, (unsigned)(width * 65536 + height));
	key = Hash_Add(key, (unsigned)(_SuperOpen ? 1 : 0) + (target_hover ? 2u : 0u) + (counted ? 4u : 0u));
	key = Hash_Add(key, (unsigned)hidden);
	bool flashes[HUD_SUPER_MAX];
	std::string chips[HUD_SUPER_MAX];
	for (int index = 0; index < count; index++) {
		HudSuperStruct const & entry = _Supers[index];
		int const number = _SuperPlaces[index].Key;
		bool flash = entry.State == HSUP_READY && (int)(_SuperReadyAt[entry.ID] + 4000 - now) > 0 && ((now / 180) & 1) == 0;
		flashes[index] = flash;
		bool hover = (_Hover == PIECE_COUNT + HUD_SUPER_HIT + index);
		chips[index].clear();
		if (number >= 1 && number <= HudSuperPack::KEYS && Options.ShowKeyHints) {
			char cmdname[24];
			sprintf(cmdname, "Superweapon%d", number);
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
		key = Hash_Add(key, packs[index].Aimed ? 1u : 0u);
		key = Hash_Add(key, (unsigned)number);
		key = Hash_Add(key, visible[index] ? 1u : 0u);
		key = Hash_Add(key, (unsigned)(int)pixel_x(cardx[index]));
		key = Hash_Add(key, (unsigned)(int)pixel_y(cardy[index]));
		key = Hash_Text(key, chips[index].c_str());
	}

	bool const repainted = (key != _SuperKey);
	if (repainted) {
		_SuperKey = key;
		unsigned const text = Accent_Text();
		ShellCanvasClass * const paint = _SuperCanvas;
		paint->Clear_Clip();
		paint->Clear_Transparent();
		/*
		**	The cards that the collapsed form hides first, the READY and aimed ones last, so that a
		**	moving card passes under them. Each is drawn around its own corner and clipped at the
		**	cards' left edge; the gaps stay clear and show the battlefield.
		*/
		for (int pass = 0; pass < 2; pass++) {
			for (int index = 0; index < count; index++) {
				if (!visible[index] || (packs[index].Ready || packs[index].Aimed || packs[index].Active) != (pass == 1)) {
					continue;
				}
				float const x = 0.0f;
				paint->Set_Transform(_Scale, pixel_x(cardx[index]), pixel_y(cardy[index]));
				// In whole pixels, so that the edge stands still while cards slide past it.
				float const clip_left = std::clamp((pixel_x(HudSuperPack::CARDS_X) - pixel_x(cardx[index]) + 0.01f) / _Scale, 0.0f, cw);
				auto card_clip = [&]() {paint->Set_Clip(clip_left, 0.0f, cw - clip_left, ch);};
				card_clip();
				HudSuperStruct const & entry = _Supers[index];
				bool const hover = (_Hover == PIECE_COUNT + HUD_SUPER_HIT + index);
				bool const aimed = packs[index].Aimed;
				int const number = _SuperPlaces[index].Key;
				bool const flash = flashes[index];
				bool const ready = entry.State == HSUP_READY;
				bool const active = entry.State == HSUP_ACTIVE;
				bool const offline = entry.State == HSUP_OFFLINE;
				bool const hold = entry.State == HSUP_HOLD;
				bool const funds = entry.State == HSUP_FUNDS;
				bool const dimmed = hold || offline || funds;
				// Dark recessed FieldHUD support card: full-bleed cameo + bottom dark scrim + bottom-left Oxanium timer / READY + pulsing bottom glow.
				paint->Tile_Image("HUD_METAL_GRAIN.PNG", x, 0.0f, cw, ch, 384.0f, 384.0f, 255);
				FieldHudTokens const & stk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
				paint->Fill(x, 0.0f, cw, ch, 0x060809u, 220);

				float const cy = 4.0f;
				float const cameo_h = ch - 10.0f;
				HudCameoStruct const * cameo = Fetch_Cameo(entry.Stem, entry.Cameo);
				if (cameo != nullptr) {
					float drawh = cameo_h;
					float draww = drawh * cameo->Width / std::max(1, cameo->Height);
					if (draww > cw - 4.0f) {
						draww = cw - 4.0f;
						drawh = draww * cameo->Height / std::max(1, cameo->Width);
					}
					Draw_Cameo(*paint, *cameo, dimmed, x + (cw - draww) * 0.5f, cy + (cameo_h - drawh) * 0.5f, draww, drawh);
				} else {
					float const glyph = 64.0f;
					Draw_Super_Glyph(*paint, entry.Kind, x + (cw - glyph) * 0.5f, cy + (cameo_h - glyph) * 0.5f, glyph, offline ? SHELL_RED : (active ? SHELL_AMBER : (ready ? text : SHELL_WHITE)));
				}
				// Bottom dark gradient scrim for crisp Oxanium/Barlow readout legibility.
				paint->Fill_Linear_Gradient(x, ch - 46.0f, cw, 46.0f, 0x000000u, 0, 0x030506u, 232, true, 1.0f);

				// Cost chip on upper-left and support level pips on upper-right.
				if (entry.Cost > 0) {
					char cost[16];
					sprintf(cost, "%d", entry.Cost);
					float const chipw = paint->Measure(cost, SHELL_FONT_HUD_LABEL, 15.0f) + 8.0f;
					paint->Fill(x + 3.0f, 4.0f, chipw, 19.0f, 0x050708u, 215);
					paint->Text(x + 7.0f, 5.0f, cost, SHELL_FONT_HUD_LABEL, 15.0f, (entry.Short || funds) ? SHELL_RED : stk.CreditsInk);
				}
				if (entry.Levels > 0) {
					float const platew = entry.Levels * 10.0f + (entry.Levels - 1) * 4.0f + 8.0f;
					float const plateh = 18.0f;
					Draw_Super_Pips(*paint, x + cw - 4.0f - platew, 4.0f, entry.Level, entry.Levels, ready ? text : SHELL_WHITE);
				}

				// Subtle pulsing bottom glow on READY (hide 12-seg bar when ready per hud.css:371-379).
				if (ready) {
					float const glow_a = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL) ? (0.45f + 0.55f * (0.5f + 0.5f * sinf((float)(Spawner_Render_Clock_Ms() % 2700u) / 2700.0f * 6.2831853f))) : 0.85f;
					paint->Fill_Linear_Gradient(x, ch - 26.0f, cw, 26.0f, stk.Accent, 0, stk.Accent, (int)std::lround(110.0f * glow_a), true, 1.0f);
					paint->Fill(x, ch - 4.0f, cw, 4.0f, flash ? SHELL_WHITE : stk.Accent);
				} else {
					float const foot_y = ch - 9.0f;
					float const fraction = funds ? 1.0f : std::clamp((float)entry.Stage / (float)FactoryClass::STEP_COUNT, 0.0f, 1.0f);
					paint->Fill(x, foot_y, cw, 7.0f, 0x050707u, 225);
					unsigned const foot_ink = active ? SHELL_AMBER : (offline ? stk.Accent : (funds ? SHELL_MUTED : (hold ? SHELL_MUTED : stk.Lit)));
					Draw_Segment_Track(*paint, x + 2.0f, foot_y + 1.0f, cw - 4.0f, 5.0f, 22, fraction, 0.0f, foot_ink, foot_ink, hold ? 0x262C2Bu : 0x34403Eu);
				}
				Draw_Panel_Sill(*paint, stk.Atlas, x, 0.0f, cw, 3.0f);
				// Thin outer edge (stronger --lit only when armed/hovered).
				paint->Frame(x, 0.0f, cw, ch, (aimed || hover) ? 2.5f : 1.5f, (aimed || hover) ? stk.Lit : (active ? SHELL_AMBER : stk.Edge), (aimed || hover) ? 255 : 185);

				// Bottom-left state/timer readout & bottom-right hotkey chip.
				char slot_txt[16];
				char const * const right_slot = !chips[index].empty() ? chips[index].c_str() : ((number > 0) ? (snprintf(slot_txt, sizeof(slot_txt), "%d", number), slot_txt) : nullptr);
				int const clamped_s = std::clamp(entry.Seconds, 0, 99 * 60 + 59);
				char timer[16];
				sprintf(timer, "%02d:%02d", clamped_s / 60, clamped_s % 60);
				if (ready) {
					paint->Text(x + 6.0f, ch - 30.0f, "READY", SHELL_FONT_HUD_LABEL, 17.0f, flash ? SHELL_WHITE : stk.Accent, SHELL_ALIGN_LEFT, 0.04f);
				} else if (active) {
					Number(*paint, x + 6.0f, ch - 32.0f, timer, SHELL_FONT_HUD_NUM, 18.0f, SHELL_AMBER, SHELL_ALIGN_LEFT);
				} else if (offline) {
					// Restore blocked-power countdown timer alongside weather/power glyph (Design.md:39).
					bool const storm = (entry.Reason == HSUP_REASON_ION_STORM);
					float tx = x + 5.0f;
					bool const drew_icon = storm
						? Draw_Studio_Icon(*paint, SICON_WX_ION_STORM, tx, ch - 31.0f, 18.0f, true, false, 255, 0xFF000000u | stk.Accent, false)
						: (Draw_Field_Glyph_Mask(*paint, 2, tx, ch - 31.0f, 18.0f, 0xFF6553u, 255)
							|| Draw_Studio_Icon(*paint, SICON_POWER, tx, ch - 31.0f, 18.0f, true, false, 255, 0xFFFF6553u, false));
					if (drew_icon) {
						tx += 21.0f;
					}
					Number(*paint, tx, ch - 32.0f, timer, SHELL_FONT_HUD_NUM, 17.0f, storm ? stk.Accent : 0xFF6553u, SHELL_ALIGN_LEFT);
				} else if (hold) {
					paint->Fill(x + 6.0f, ch - 27.0f, 3.0f, 11.0f, stk.Accent);
					paint->Fill(x + 11.0f, ch - 27.0f, 3.0f, 11.0f, stk.Accent);
					Number(*paint, x + 18.0f, ch - 32.0f, timer, SHELL_FONT_HUD_NUM, 17.0f, stk.Accent, SHELL_ALIGN_LEFT);
				} else if (funds) {
					paint->Text(x + 6.0f, ch - 30.0f, "NO FUNDS", SHELL_FONT_HUD_LABEL, 14.0f, SHELL_SOFT, SHELL_ALIGN_LEFT);
				} else {
					Number(*paint, x + 6.0f, ch - 32.0f, timer, SHELL_FONT_HUD_NUM, 18.0f, stk.CreditsInk, SHELL_ALIGN_LEFT);
				}
				if (right_slot != nullptr) {
					float const slot_sz = Fit_Size(*paint, right_slot, SHELL_FONT_HUD_NUM, 15.0f, 11.0f, 38.0f);
					std::string const slot_shown = Ellipsis(*paint, right_slot, SHELL_FONT_HUD_NUM, slot_sz, 38.0f);
					paint->Text(x + cw - 5.0f, ch - 30.0f, slot_shown.c_str(), SHELL_FONT_HUD_NUM, slot_sz, ready ? stk.Lit : stk.Dim, SHELL_ALIGN_RIGHT);
				}
			}
		}

		/*
		**	The left-edge #expand handle: beveled right-trapezoid with dark brushed casing,
		**	crisp stroked '<'/'>' chevron, and Oxanium count of hidden powers when collapsed.
		*/
		{
			FieldHudTokens const & stk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
			HudSuperPack::Box const box = HudSuperPack::Target_Box();
			float const tw = box.W;
			float const th = box.H;
			float const bevel = 14.0f;
			float const upper = counted ? (th - HudSuperPack::COUNT_H) : th;
			paint->Set_Transform(_Scale, 0.0f, pixel_y(box.Y));
			paint->Clear_Clip();
			float const trap[12] = { 0.0f, 0.0f, tw - bevel, 0.0f, tw, bevel, tw, th - bevel, tw - bevel, th, 0.0f, th };
			paint->Polygon_Any(trap, 6, _SuperOpen ? stk.InstTop : stk.InstBot);
			paint->Tile_Image("HUD_METAL_GRAIN.PNG", 0.0f, 0.0f, tw, th, 384.0f, 384.0f, 70);
			paint->Fill_Linear_Gradient(0.0f, 0.0f, tw, th, _SuperOpen ? stk.InstTop : 0x262C2Cu, 110, 0x050708u, 155, true, 1.0f);
			paint->Fill(0.0f, 0.0f, tw - bevel, 1.5f, 0xE7ECEAu, 48);
			unsigned const ink = _SuperOpen ? stk.Lit : (target_hover ? 0xF3F5EDu : stk.Dial);
			float const chx = tw * 0.46f;
			float const chy = upper * 0.5f;
			float const cw_c = 11.0f;
			float const ch_c = 16.0f;
			float chev_pts[6];
			if (_SuperOpen) {
				float const o[6] = { chx + cw_c * 0.5f, chy - ch_c, chx - cw_c * 0.5f, chy, chx + cw_c * 0.5f, chy + ch_c };
				memcpy(chev_pts, o, sizeof(o));
			} else {
				float const c[6] = { chx - cw_c * 0.5f, chy - ch_c, chx + cw_c * 0.5f, chy, chx - cw_c * 0.5f, chy + ch_c };
				memcpy(chev_pts, c, sizeof(c));
			}
			paint->Polyline(chev_pts, 3, 4.5f, 0x040607u, 220, false, true);
			paint->Polyline(chev_pts, 3, 2.8f, ink, 255, false, true);
			if (counted) {
				paint->Fill(8.0f, upper - 1.0f, tw - 16.0f, 1.5f, stk.Edge, 190);
				char many[8];
				snprintf(many, sizeof(many), "%d", hidden);
				Number(*paint, tw * 0.48f, upper + 17.0f, many, SHELL_FONT_HUD_NUM, 22.0f, stk.Accent, SHELL_ALIGN_CENTER);
			}
			if (_SuperOpen) {
				paint->Fill(0.0f, th - 4.0f, tw - bevel, 4.0f, stk.Lit);
			}
			unsigned const rim = _SuperOpen ? stk.Lit : (target_hover ? SHELL_WHITE : stk.Edge);
			paint->Polyline(trap, 6, 1.8f, rim, (_SuperOpen || target_hover) ? 255 : 210, true, false);
		}
		paint->Clear_Clip();
		paint->Set_Transform(_Scale, 0.0f, 0.0f);
		paint->Sync();
		// Dim unhovered, unarmed support cards and toggle pill to ~48% opacity; highlight hovered/armed at 100%.
		bool const use_gpu_alpha = GpuSprite_Skip_Cpu && GpuShell_Ready();
		if (use_gpu_alpha) {
			uint32_t * px = paint->Get_Pixels();
			int const pitch = paint->Get_Width();
			auto scale_rect_alpha = [&](int rx0, int ry0, int rx1, int ry1, unsigned alpha_scale) {
				if (alpha_scale >= 255u) return;
				rx0 = std::clamp(rx0, 0, width);
				ry0 = std::clamp(ry0, 0, height);
				rx1 = std::clamp(rx1, rx0, width);
				ry1 = std::clamp(ry1, ry0, height);
				for (int ry = ry0; ry < ry1; ++ry) {
					uint32_t * row = px + (size_t)ry * (size_t)pitch;
					for (int rx = rx0; rx < rx1; ++rx) {
						uint32_t const p = row[rx];
						if (p == 0u) continue;
						unsigned const oa = (p >> 24) & 255u;
						unsigned const or_ = (p >> 16) & 255u;
						unsigned const og = (p >> 8) & 255u;
						unsigned const ob = p & 255u;
						row[rx] = (((oa * alpha_scale + 127u) / 255u) << 24)
							| (((or_ * alpha_scale + 127u) / 255u) << 16)
							| (((og * alpha_scale + 127u) / 255u) << 8)
							| ((ob * alpha_scale + 127u) / 255u);
					}
				}
			};
			for (int index = 0; index < count; index++) {
				if (!visible[index]) continue;
				bool const hover = (_Hover == PIECE_COUNT + HUD_SUPER_HIT + index);
				bool const lit = hover || packs[index].Aimed;
				if (!lit) {
					int const x0 = (int)std::max(pixel_x(cardx[index]), pixel_x(HudSuperPack::CARDS_X));
					int const y0 = (int)pixel_y(cardy[index]);
					int const x1 = (int)pixel_x(cardx[index] + cw);
					int const y1 = (int)pixel_y(cardy[index] + ch);
					scale_rect_alpha(x0, y0, x1, y1, 122u);
				}
			}
			HudSuperPack::Box const box = HudSuperPack::Target_Box();
			if (!target_hover && !_SuperOpen) {
				int const tx0 = 0;
				int const ty0 = (int)pixel_y(box.Y);
				int const tx1 = (int)ceilf(box.W * _Scale);
				int const ty1 = ty0 + (int)ceilf(box.H * _Scale);
				scale_rect_alpha(tx0, ty0, tx1, ty1, 122u);
			}
		} else {
			Copy_Alpha_Keyed_Canvas(*paint, width, height, *_SuperGadget.Image, 100);
		}
	}

	if (left + width > CompositeSurface->Get_Width() || top + height > CompositeSurface->Get_Height()) {
		_SuperKey = 0;
		_SuperGadget.SkipBlit = false;
		GpuShell_Clear_Hud_Super();
		Super_Log(count, nullptr);
		return;
	}
	bool const super_gpu = GpuSprite_Skip_Cpu && GpuShell_Ready();
	if (super_gpu) {
		int const sx_off = (!Options.IsSidebarOnRight && SidebarSurface != nullptr) ? SidebarSurface->Get_Width() : 0;
		int const gx = sx_off + left;
		unsigned const gpu_gen = GpuShell_Generation();
		if (repainted || _SuperGpuGen != gpu_gen || gx != _SuperGpuX || top != _SuperGpuY || width != _SuperGpuW || height != _SuperGpuH) {
			GpuShell_Set_Hud_Super(_SuperCanvas->Get_Pixels(), _SuperCanvas->Get_Width(), gx, top, width, height);
			_SuperGpuGen = gpu_gen;
			_SuperGpuX = gx;
			_SuperGpuY = top;
			_SuperGpuW = width;
			_SuperGpuH = height;
		}
	} else {
		_SuperGpuGen = 0;
		GpuShell_Clear_Hud_Super();
	}
	_SuperGadget.X = left;
	_SuperGadget.Y = top;
	_SuperGadget.Width = width;
	_SuperGadget.Height = height;
	_SuperGadget.IsKeyed = true;
	_SuperGadget.SkipBlit = super_gpu;
	_SuperGadget.IsArmed = true;
	float const clip_x = (float)left + (HudSuperPack::CARDS_X - HudSuperPack::TARGET_X) * _Scale;
	for (int index = 0; index < count; index++) {
		// A hidden card takes no clicks; a card still sliding out takes them on its part past the clip.
		if (!_SuperPlaces[index].Shown || !visible[index]) {
			_SuperRects[index] = Rect(0, 0, 0, 0);
			continue;
		}
		int const x0 = left + (int)pixel_x(cardx[index]);
		int const x1 = left + (int)pixel_x(cardx[index] + cw);
		int const from = std::max(x0, (int)ceilf(clip_x));
		_SuperRects[index] = Rect(from, top + (int)pixel_y(cardy[index]), std::max(0, x1 - from), (int)(ch * _Scale));
	}
	HudSuperPack::Box const box = HudSuperPack::Target_Box();
	_SuperTarget = Rect(left, top + (int)pixel_y(box.Y), (int)ceilf(box.W * _Scale), (int)ceilf(box.H * _Scale));
	Super_Log(count, &_SuperGadget);
	_SuperCount = count;
}


/// <summary>
/// Finds what of the support power block is under a point of the screen: a card's place in the
/// list, HUD_SUPER_TARGET for the reveal button, or -1. Hidden cards are not found.
/// </summary>
int Super_Hit(Point2D const & xy)
{
	auto within = [&](Rect const & rect) {
		return(xy.X >= rect.X && xy.X < rect.X + rect.Width && xy.Y >= rect.Y && xy.Y < rect.Y + rect.Height);
	};
	if (_SuperCount > 0 && within(_SuperTarget)) {
		return(HUD_SUPER_TARGET);
	}
	for (int index = 0; index < _SuperCount; index++) {
		if (within(_SuperRects[index])) {
			return(index);
		}
	}
	return(-1);
}


/// <summary>
/// The superweapon cards' own click handler, run from the button list ahead of the tactical
/// map so that nothing under a card ever sees the click. A left press only notes the card;
/// the weapon is armed when the click is let go (see Hud_Input). A right press cancels
/// targeting. A left press on the reveal button shows or hides the cards that are not ready.
/// Both buttons' presses and releases over a card or the button are taken.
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
	if (index == HUD_SUPER_TARGET) {
		if (flags & GadgetClass::LEFTPRESS) {
			_SuperOpen = !_SuperOpen;
			_SuperKey = 0;
		}
		return(true);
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
			if (building->Class->Is_Factory()
				&& !ProductionFaction::Uses_Per_Factory_Queue(PlayerPtr->Has_Build_Queues(), building->Class->ToBuild)
				&& (!PlayerPtr->Has_Build_Queues() || building->IsLeader || PlayerPtr->Factory_Count(building->Class->ToBuild) > 1)) {
				factory = true;
			}
			if (building->Can_Repair()) repair = true;
			if (!building->Considered_Vehicle() && building->Can_Demolish()) sell = true;
			if (building->Offers_Power_Button()) {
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
		if (id == CMD_PRIMARY) {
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
				if (!building->Considered_Vehicle() && building->Can_Demolish()) OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::SELL, TargetClass(building)));
				break;
			case CMD_PRIMARY:
				if (!primarydone && building->Class->Is_Factory()
					&& !ProductionFaction::Uses_Per_Factory_Queue(PlayerPtr->Has_Build_Queues(), building->Class->ToBuild)) {
					OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::PRIMARY, TargetClass(building)));
					primarydone = true;
				}
				break;
			case CMD_POWER:
				if (building->Offers_Power_Button()) {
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
	if (!GameActive || !ScenarioActive || Debug_Map || PlayerPtr == NULL || CompositeSurface == NULL || !_IsLaidOut || _LogIsOn) {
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
	if (_BarPieces[BAR_STOP].W > 0.0f) {
		left = std::min(left, _BarGadget.X + (int)floorf(_BarPieces[BAR_STOP].X * _Scale));		// Above the Stop button.
	}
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
		FieldHudTokens const & ctk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
		_Over->Set_Transform(_Scale, 0.0f, 0.0f);
		_Over->Set_Clip(0.0f, 0.0f, boxw, bh);
		_Over->Fill(0.0f, 0.0f, boxw, bh, 0x0B1012u);		// Opaque: _Over is shared, and what it last held would show through.
		for (int index = 0; index < shown; index++) {
			HudCmdStruct const & cmd = _Cmds[_CmdShown[index]];
			float const x = index * (bw + gap);
			bool const over = (hover == index) && cmd.Enabled;
			unsigned const ink = !cmd.Enabled ? 0x5E6866u : (cmd.On ? ctk.Lit : 0xF3F5EDu);
			_Over->Tile_Image("HUD_METAL_GRAIN.PNG", x, 0.0f, bw, bh, 384.0f, 384.0f, 180);
			_Over->Fill(x, 0.0f, bw, bh, cmd.On ? ctk.Active : 0x0B1012u, cmd.On ? 64 : 185);
			_Over->Fill(x, 0.0f, bw, 2.0f, over ? ctk.Lit : (cmd.On ? ctk.Lit : ctk.Edge));
			int const sicon = Studio_Icon_For_Glyph(cmd.Glyph);
			float const isz = std::min(bw, bh - 34.0f) * 0.62f;
			if (sicon < 0 || !Draw_Studio_Icon(*_Over, sicon, x + (bw - isz) * 0.5f, 6.0f + (bh - 34.0f - isz) * 0.5f, isz, cmd.On || over, false, cmd.Enabled ? 255 : 120)) {
				Draw_Icon(*_Over, cmd.Glyph, x, 6.0f, bw, bh - 34.0f, ink, 0x0B1012u, 0.62f);
			}
			float const size = Fit_Size(*_Over, cmd.Label, SHELL_FONT_HUD_LABEL, 19.0f, 13.0f, bw - 10.0f);
			_Over->Text(x + bw / 2.0f, bh - 30.0f, cmd.Label, SHELL_FONT_HUD_LABEL, size, ink, SHELL_ALIGN_CENTER);
			if (Options.ShowKeyHints && cmd.Key[0] != '\0') {
				float const chipw = _Over->Measure(cmd.Key, SHELL_FONT_HUD_NUM, 15.0f) + 10.0f;
				_Over->Fill(x + bw - chipw - 4.0f, 5.0f, chipw, 21.0f, 0x050708u, 215);
				_Over->Text(x + bw - chipw / 2.0f - 4.0f, 6.0f, cmd.Key, SHELL_FONT_HUD_NUM, 15.0f, cmd.Enabled ? ctk.Accent : 0x5E6866u, SHELL_ALIGN_CENTER);
			}
			if (over || cmd.On) {
				_Over->Frame(x, 0.0f, bw, bh, 1.5f, over ? SHELL_WHITE : ctk.Lit);
			}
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


int Roster_Hit(Point2D const & xy)
{
	for (int index = 0; index < _RosterShownCount; index++) {
		Rect const & rect = _RosterRects[index];
		if (xy.X >= rect.X && xy.X < rect.X + rect.Width && xy.Y >= rect.Y && xy.Y < rect.Y + rect.Height) {
			return(index);
		}
	}
	return(-1);
}


bool Roster_Contains(Point2D const & xy)
{
	return(_RosterGadget.Width > 0
		&& _RosterGadget.Height > 0
		&& xy.X >= _RosterGadget.X
		&& xy.X < _RosterGadget.X + _RosterGadget.Width
		&& xy.Y >= _RosterGadget.Y
		&& xy.Y < _RosterGadget.Y + _RosterGadget.Height);
}


bool Roster_Click(unsigned flags)
{
	if (_RosterShownCount <= 0 || Keyboard == NULL) {
		return(false);
	}
	bool const pressed = (flags & (GadgetClass::LEFTPRESS|GadgetClass::LEFTRELEASE|GadgetClass::RIGHTPRESS|GadgetClass::RIGHTRELEASE)) != 0;
	if (!pressed) {
		return(false);
	}
	Point2D const mouse(Keyboard->MouseQX, Keyboard->MouseQY);
	if (!Roster_Contains(mouse)) {
		return(false);
	}
	int const hit = Roster_Hit(mouse);
	if ((flags & GadgetClass::LEFTPRESS) != 0 && hit >= 0) {
		bool const same_type = Keyboard->Down(Options.KeySelect1) || Keyboard->Down(Options.KeySelect2);
		int type_keys[PassengerRoster::MAX_CARDS] = {};
		bool can_eject[PassengerRoster::MAX_CARDS] = {};
		int picked[PassengerRoster::MAX_CARDS] = {};
		for (int i = 0; i < _RosterShownCount; i++) {
			type_keys[i] = _RosterCards[i].TypeKey;
			can_eject[i] = _RosterCards[i].CanEject;
		}
		int const picked_count = PassengerRoster::Pick_Eject_Slots(type_keys, can_eject, _RosterShownCount, hit, same_type, picked);
		if (picked_count <= 0 || PlayerPtr == NULL) {
			Sound_Effect(Rule->ScoldSound);
		} else {
			for (int i = 0; i < picked_count; i++) {
				HudRosterCardStruct const & card = _RosterCards[picked[i]];
				OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::EJECT_PASSENGER, card.Host, card.Passenger));
			}
		}
	}
	return(true);
}


int Gather_Roster(void)
{
	_RosterTotalPassengers = 0;
	_RosterTotalCapacity = 0;
	_RosterHostCount = 0;
	_RosterLeadKind = PassengerRoster::HOST_NONE;
	if (!RuleGate::Selective_Passenger_Eject() || PlayerPtr == NULL || Observer_View_Spectating() || _HeadSpectator) {
		return(0);
	}

	int gathered = 0;
	for (int index = 0; index < CurrentObject.Count(); index++) {
		TechnoClass * host = dynamic_cast<TechnoClass *>(CurrentObject[index]);
		if (host == NULL) {
			continue;
		}

		PassengerRoster::HostFacts facts;
		facts.Active = host->IsActive;
		facts.InLimbo = host->IsInLimbo;
		facts.Strength = host->Strength;
		facts.PlayerControlled = (host->House == PlayerPtr);
		facts.Loaner = host->IsALoaner || (host->Is_Foot() && SuperClass::Is_Support_Loaner(static_cast<FootClass const *>(host)));
		facts.Tethered = host->IsTethered;
		facts.CargoCount = host->Cargo.How_Many();

		int capacity_add = 0;
		RTTIType const rtti = host->Fetch_RTTI();
		if (rtti == RTTI_BUILDING) {
			BuildingClass const * bldg = static_cast<BuildingClass const *>(host);
			facts.IsBuilding = true;
			facts.CanBeOccupied = (bldg->Class != NULL && bldg->Class->CanBeOccupied);
			facts.UnderConstruction = (bldg->Mission == MISSION_CONSTRUCTION);
			facts.Selling = (bldg->Mission == MISSION_DECONSTRUCTION);
			capacity_add = bldg->Max_Occupants();
		} else if (rtti == RTTI_UNIT) {
			UnitClass const * unit = static_cast<UnitClass const *>(host);
			facts.IsUnit = true;
			facts.MaxPassengers = (unit->Class != NULL) ? unit->Class->Max_Passengers() : 0;
			facts.Commandeered = (unit->CommandeeredFrom != HOUSE_NONE);
			facts.NotUnderground = unit->Not_Underground();
			facts.InAir = unit->In_Air();
			capacity_add = (facts.MaxPassengers > 0) ? facts.MaxPassengers : (facts.Commandeered ? 1 : 0);
		} else if (rtti == RTTI_AIRCRAFT) {
			AircraftClass const * air = static_cast<AircraftClass const *>(host);
			facts.IsAircraft = true;
			facts.MaxPassengers = (air->Class != NULL) ? air->Class->Max_Passengers() : 0;
			facts.OnGround = air->On_Ground();
			facts.InAir = air->In_Air();
			facts.TotedVehicle = air->Has_Toted_Vehicle();
			facts.HeightAGL = air->HeightAGL;
			facts.OnBuilding = (Map[(Coord const &)air->PositionCoord].Cell_Building() != NULL);
			capacity_add = facts.MaxPassengers;
		}

		PassengerRoster::HostKind const hkind = PassengerRoster::Classify_Host(facts);
		if (hkind == PassengerRoster::HOST_NONE) {
			continue;
		}
		bool const can_eject = PassengerRoster::Host_Can_Eject_Now(facts);

		FootClass * lifo[64] = {};
		int lifo_count = 0;
		for (FootClass * node = host->Cargo.Attached_Object(); node != NULL && lifo_count < 64; ) {
			lifo[lifo_count++] = node;
			node = (node->Next != NULL && node->Next->Is_Foot()) ? static_cast<FootClass *>(node->Next) : NULL;
		}
		if (lifo_count <= 0) {
			continue;
		}

		_RosterHostCount++;
		if (_RosterHostCount == 1) {
			_RosterLeadKind = hkind;
		}
		_RosterTotalPassengers += lifo_count;
		_RosterTotalCapacity += capacity_add;

		int const room = PassengerRoster::MAX_CARDS - gathered;
		if (room <= 0) {
			continue;
		}
		int order[PassengerRoster::MAX_CARDS] = {};
		int const take = PassengerRoster::Boarding_Order(lifo_count, order, room);
		for (int i = 0; i < take; i++) {
			FootClass * pass = lifo[order[i]];
			if (pass == NULL || !pass->IsActive || pass->Strength <= 0) {
				continue;
			}
			TechnoTypeClass const * ptype = pass->Techno_Type_Class();
			HudRosterCardStruct & card = _RosterCards[gathered];
			card.Host = TargetClass(host);
			card.Passenger = TargetClass(pass);
			card.Type = ptype;
			card.NodCameo = ProductionFaction::Nod_Cameo_For_Object(*pass);
			int tkey = gathered;
			for (int prev = 0; prev < gathered; prev++) {
				if (_RosterCards[prev].Type == ptype) {
					tkey = _RosterCards[prev].TypeKey;
					break;
				}
			}
			card.TypeKey = tkey;
			card.HealthPercent = std::clamp((int)(pass->Get_Health_Ratio() * 100.0 + 0.5), 1, 100);
			card.Rank = pass->Veterancy.Is_Elite() ? 2 : (pass->Veterancy.Is_Veteran() ? 1 : 0);
			card.CanEject = can_eject;
			card.HostKind = hkind;
			char const * pname = (ptype != NULL && ptype->Full_Name() != NULL) ? ptype->Full_Name() : "Passenger";
			strncpy(card.Name, pname, sizeof(card.Name) - 1);
			card.Name[sizeof(card.Name) - 1] = '\0';
			char const * hname = (host->Full_Name() != NULL) ? host->Full_Name() : "";
			strncpy(card.HostName, hname, sizeof(card.HostName) - 1);
			card.HostName[sizeof(card.HostName) - 1] = '\0';
			gathered++;
		}
	}
	return(gathered);
}


void Update_Roster(void)
{
	_RosterGadget.Width = 0;
	_RosterGadget.Height = 0;
	_RosterShownCount = 0;
	if (!GameActive || !ScenarioActive || Debug_Map || PlayerPtr == NULL || CompositeSurface == NULL || !_IsLaidOut || _LogIsOn) {
		_RosterKey = 0;
		return;
	}

	int const gathered = Gather_Roster();
	if (gathered <= 0) {
		_RosterKey = 0;
		return;
	}

	Rect const tac = Tactical_Screen_Rect();
	float const anchor_x = (_BarPieces[BAR_SELECTION].W > 0.0f) ? _BarPieces[BAR_SELECTION].X : (tac.X / _Scale + 16.0f);
	float const bar_top = ((_BarGadget.Width > 0) ? (float)_BarGadget.Y : (float)CompositeSurface->Get_Height()) / _Scale;
	float const cmd_left = (tac.X + tac.Width) / _Scale + 100.0f;		// The command panel is cleared upward, below.
	PassengerRoster::StripLayout const layout = PassengerRoster::Compute_Layout(
		gathered,
		anchor_x,
		bar_top,
		tac.X / _Scale,
		tac.Y / _Scale,
		(tac.X + tac.Width) / _Scale,
		cmd_left);
	if (layout.Shown <= 0) {
		_RosterKey = 0;
		return;
	}

	int const left = (int)floorf(layout.X * _Scale + 0.5f);
	int const width = (int)ceilf(layout.W * _Scale);
	int const height = (int)ceilf(layout.H * _Scale);
	int top = (int)floorf(layout.Y * _Scale + 0.5f);
	if (_CmdGadget.Width > 0 && _CmdGadget.X < left + width && _CmdGadget.X + _CmdGadget.Width > left && _CmdGadget.Y < top + height && _CmdGadget.Y + _CmdGadget.Height > top) {
		top = _CmdGadget.Y - height - (int)ceilf(8.0f * _Scale);
		if (top < tac.Y) {
			_RosterKey = 0;
			return;
		}
	}
	if (!Ready_Overlay(_RosterGadget, width, height)) {
		return;
	}
	if (_RosterGadget.Image != _RosterImage) {
		_RosterImage = _RosterGadget.Image;
		_RosterKey = 0;
	}

	int const card_y = top + (int)floorf(layout.Card_Y() * _Scale + 0.5f);
	int const card_w_px = (int)ceilf(layout.CardW * _Scale);
	int const card_h_px = (int)ceilf(layout.CardH * _Scale);
	Point2D const mouse = Hud_Pointer();
	int hover = -1;
	for (int slot = 0; slot < layout.Shown; slot++) {
		int const cx = left + (int)floorf(layout.Card_X(slot) * _Scale + 0.5f);
		_RosterRects[slot] = Rect(cx, card_y, card_w_px, card_h_px);
		if (mouse.X >= cx && mouse.X < cx + card_w_px && mouse.Y >= card_y && mouse.Y < card_y + card_h_px) {
			hover = slot;
		}
	}

	unsigned const accent = Accent();
	unsigned long long key = 1469598103934665603ULL;
	key = Hash_Add(Hash_Add(Hash_Add(key, accent), (unsigned)width), (unsigned)height);
	key = Hash_Add(Hash_Add(Hash_Add(key, (unsigned)_RosterTotalPassengers), (unsigned)_RosterTotalCapacity), (unsigned)_RosterHostCount);
	key = Hash_Add(key, (unsigned)_RosterLeadKind);
	for (int slot = 0; slot < layout.Shown; slot++) {
		HudRosterCardStruct const & card = _RosterCards[slot];
		key = Hash_Add(key, (unsigned long long)(uintptr_t)card.Type);
		key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(key, (unsigned)card.HealthPercent), (unsigned)card.Rank), card.CanEject ? 1u : 0u), card.NodCameo ? 1u : 0u);
		key = Hash_Add(key, (hover == slot) ? 1u : 0u);
	}

	if (key != _RosterKey) {
		FieldHudTokens const & rtk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
		_RosterKey = key;
		_Over->Set_Transform(_Scale, 0.0f, 0.0f);
		_Over->Set_Clip(0.0f, 0.0f, layout.W, layout.H);
		Draw_Drawer_Slice(*_Over, rtk, 0.0f, 0.0f, layout.W, layout.H);
		_Over->Fill(0.0f, 0.0f, layout.W, layout.H, 0x050708u, 150);
		_Over->Fill(0.0f, 0.0f, layout.W, layout.HeaderH, rtk.InstTop, 210);
		Draw_Panel_Sill(*_Over, rtk.Atlas, 0.0f, 0.0f, layout.W, 3.0f);
		_Over->Frame(0.0f, 0.0f, layout.W, layout.H, 1.5f, rtk.Edge, 210);

		float htx = layout.Pad;
		if (Draw_Studio_Icon(*_Over, SICON_TAB_INFANTRY, htx, 6.0f, 20.0f, true, false, 255, 0xFF000000u | rtk.Accent, false)) {
			htx += 24.0f;
		}
		char const * header = "PASSENGERS";
		if (_RosterHostCount == 1 && _RosterLeadKind == PassengerRoster::HOST_GARRISON) {
			header = "GARRISON";
		} else if (_RosterHostCount == 1 && _RosterLeadKind == PassengerRoster::HOST_COMMANDEERED) {
			header = "DRIVER";
		}
		_Over->Text(htx, 7.0f, header, SHELL_FONT_HUD_LABEL, 18.0f, rtk.Accent, SHELL_ALIGN_LEFT, 0.08f);

		char count_text[32];
		if (_RosterTotalPassengers > layout.Shown) {
			if (_RosterTotalCapacity > 0) {
				sprintf(count_text, "%d/%d (+%d)", _RosterTotalPassengers, _RosterTotalCapacity, _RosterTotalPassengers - layout.Shown);
			} else {
				sprintf(count_text, "%d (+%d)", _RosterTotalPassengers, _RosterTotalPassengers - layout.Shown);
			}
		} else if (_RosterTotalCapacity > 0) {
			sprintf(count_text, "%d/%d", _RosterTotalPassengers, _RosterTotalCapacity);
		} else {
			sprintf(count_text, "%d", _RosterTotalPassengers);
		}
		_Over->Text(layout.W - layout.Pad, 7.0f, count_text, SHELL_FONT_HUD_NUM, 18.0f, 0xF3F5EDu, SHELL_ALIGN_RIGHT);

		for (int slot = 0; slot < layout.Shown; slot++) {
			HudRosterCardStruct const & card = _RosterCards[slot];
			float const cx = layout.Card_X(slot);
			float const cy = layout.Card_Y();
			float const cw = layout.CardW;
			float const ch = layout.CardH;
			bool const over = (hover == slot);

			_Over->Fill(cx, cy, cw, ch, 0x060809u, 225);
			HudCameoStruct const * cameo = (card.Type != NULL)
				? Fetch_Cameo(Cameo_Stem_Resolved(card.Type, card.NodCameo).c_str(), Sidebar_Cameo_Resolved(card.Type, card.NodCameo))
				: nullptr;
			if (cameo != nullptr) {
				Draw_Cameo(*_Over, *cameo, !card.CanEject, cx + 2.0f, cy + 2.0f, cw - 4.0f, ch - 8.0f);
			} else {
				std::string const shown = Cameo_Title(*_Over, card.Name, SHELL_FONT_HUD_LABEL, 18.0f, cw - 8.0f);
				_Over->Text(cx + cw * 0.5f, cy + ch * 0.5f - 10.0f, shown.c_str(), SHELL_FONT_HUD_LABEL, 18.0f, card.CanEject ? 0xF3F5EDu : rtk.Dim, SHELL_ALIGN_CENTER);
			}

			if (card.Rank > 0) {
				Draw_Cameo_Rank(*_Over, card.Rank, cx, cy, cw, ch, true, !card.CanEject);
			}

			_Over->Fill(cx, cy + ch - 7.0f, cw, 7.0f, SHELL_BLACK);
			_Over->Fill(cx, cy + ch - 7.0f, cw * card.HealthPercent / 100.0f, 7.0f, Health_Ink(card.HealthPercent));

			unsigned const border = over ? (card.CanEject ? SHELL_WHITE : SHELL_AMBER) : (card.CanEject ? SHELL_RULE2 : SHELL_RULE);
			_Over->Frame(cx, cy, cw, ch, 2.0f, border);
		}

		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, width, height, *_RosterGadget.Image, 0, 0);
	}

	_RosterGadget.X = left;
	_RosterGadget.Y = top;
	_RosterGadget.Width = width;
	_RosterGadget.Height = height;
	_RosterGadget.IsArmed = true;
	_RosterShownCount = layout.Shown;
}


int Squad_Hit(Point2D const & xy)
{
	if (_SquadShownCount <= 0 || _SquadGadget.Width <= 0 || _SquadGadget.Height <= 0) {
		return(-1);
	}
	for (int i = 0; i < _SquadShownCount; ++i) {
		Rect const & r = _SquadRects[i];
		if (xy.X >= r.X && xy.X < r.X + r.Width && xy.Y >= r.Y && xy.Y < r.Y + r.Height) {
			return(i);
		}
	}
	return(-1);
}

bool Squad_Contains(Point2D const & xy)
{
	return(_SquadShownCount > 0 && _SquadGadget.Width > 0 && _SquadGadget.Height > 0
		&& xy.X >= _SquadGadget.X && xy.X < _SquadGadget.X + _SquadGadget.Width
		&& xy.Y >= _SquadGadget.Y && xy.Y < _SquadGadget.Y + _SquadGadget.Height);
}

bool Squad_Click(unsigned flags)
{
	if (_SquadShownCount <= 0 || Keyboard == NULL) {
		return(false);
	}
	bool const pressed = (flags & (GadgetClass::LEFTPRESS|GadgetClass::LEFTRELEASE|GadgetClass::RIGHTPRESS|GadgetClass::RIGHTRELEASE)) != 0;
	if (!pressed) {
		return(false);
	}
	Point2D const mouse(Keyboard->MouseQX, Keyboard->MouseQY);
	if (!Squad_Contains(mouse)) {
		return(false);
	}
	int const hit = Squad_Hit(mouse);
	if (hit < 0 || hit >= _SquadShownCount) {
		return(true);
	}
	ObjectClass * target = _SquadUnits[hit];
	bool still_selected = false;
	for (int i = 0; i < CurrentObject.Count(); ++i) {
		if (CurrentObject[i] == target) {
			still_selected = true;
			break;
		}
	}
	if (!still_selected || target == NULL) {
		return(true);
	}
	if ((flags & GadgetClass::RIGHTPRESS) != 0) {
		target->Unselect();
		Map.Flag_To_Redraw();
		return(true);
	}
	if ((flags & GadgetClass::LEFTPRESS) != 0) {
		bool const shift = Keyboard->Down(Options.KeySelect1) || Keyboard->Down(Options.KeySelect2);
		bool const ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
		if (ctrl) {
			TechnoTypeClass const * match_type = static_cast<TechnoTypeClass const *>(target->Class_Of());
			std::vector<ObjectClass *> keep;
			for (int i = 0; i < CurrentObject.Count(); ++i) {
				ObjectClass * obj = CurrentObject[i];
				if (obj != NULL && obj->Class_Of() == match_type) {
					keep.push_back(obj);
				}
			}
			Unselect_All();
			for (ObjectClass * obj : keep) {
				obj->Select();
			}
		} else if (shift) {
			target->Unselect();
		} else {
			Unselect_All();
			target->Select();
		}
		Map.Flag_To_Redraw();
	}
	return(true);
}

void Hide_Squad_Cameos(int from = 0)
{
	for (int i = from; i < HUD_SQUAD_MAX; ++i) {
		GpuShell_Clear_Hud_Cameo_Slot(HUD_CAMEO_SLOT_SQUAD + i);
	}
}


void Update_Squad(void)
{
	_SquadGadget.Width = 0;
	_SquadGadget.Height = 0;
	_SquadShownCount = 0;
	if (!GameActive || !ScenarioActive || Debug_Map || PlayerPtr == NULL || CompositeSurface == NULL || !_IsLaidOut || _LogIsOn
		|| _RosterShownCount > 0 || Hud_Wheel_Is_Open() || Observer_View_Spectating()) {
		_SquadKey = 0;
		Hide_Squad_Cameos();
		return;
	}

	int total = 0;
	for (int i = 0; i < CurrentObject.Count(); ++i) {
		ObjectClass * obj = CurrentObject[i];
		if (obj == NULL || !obj->IsActive || obj->IsInLimbo) continue;
		RTTIType const rtti = (RTTIType)obj->What_Am_I();
		if (rtti != RTTI_UNIT && rtti != RTTI_INFANTRY && rtti != RTTI_AIRCRAFT) continue;
		TechnoClass * techno = static_cast<TechnoClass *>(obj);
		if (techno->House == NULL || !techno->House->Is_Player_Control()) continue;
		if (total < HUD_SQUAD_MAX) {
			_SquadUnits[total] = obj;
		}
		++total;
	}
	if (total < 2) {
		_SquadKey = 0;
		Hide_Squad_Cameos();
		return;
	}
	int const shown = std::min(total, HUD_SQUAD_MAX);
	float const tile_w = 76.0f;
	float const tile_h = 68.0f;
	float const gap = 4.0f;
	float const pad = 6.0f;
	float const extra_w = (total > shown) ? 44.0f : 0.0f;
	float const strip_w = pad * 2.0f + shown * tile_w + (shown - 1) * gap + extra_w;
	float const strip_h = pad * 2.0f + tile_h;

	Rect const tac = Tactical_Screen_Rect();
	int const width = (int)ceilf(strip_w * _Scale);
	int const height = (int)ceilf(strip_h * _Scale);
	if (width > tac.Width - 16 || !Ready_Overlay(_SquadGadget, width, height)) {
		_SquadKey = 0;
		Hide_Squad_Cameos();
		return;
	}
	if (_SquadGadget.Image != _SquadImage) {
		_SquadImage = _SquadGadget.Image;
		_SquadKey = 0;
	}

	// The strip starts at the selection card's left edge, as the passengers' strip does.
	int const card_left = (_BarPieces[BAR_SELECTION].W > 0.0f) ? _BarGadget.X + (int)floorf(_BarPieces[BAR_SELECTION].X * _Scale) : tac.X + (int)(16.0f * _Scale);
	int const left = std::clamp(card_left, tac.X, tac.X + tac.Width - width);
	int const bar_top = (_BarGadget.Width > 0) ? _BarGadget.Y : CompositeSurface->Get_Height();
	int top = bar_top - height - (int)ceilf(8.0f * _Scale);
	if (_CmdGadget.Width > 0 && _CmdGadget.Height > 0 && _CmdGadget.X < left + width && _CmdGadget.X + _CmdGadget.Width > left && _CmdGadget.Y < top + height && _CmdGadget.Y + _CmdGadget.Height > top) {
		top = _CmdGadget.Y - height - (int)ceilf(8.0f * _Scale);
	}
	if (top < tac.Y) {
		_SquadKey = 0;
		Hide_Squad_Cameos();
		return;
	}

	Point2D const mouse = Hud_Pointer();
	int hover = -1;
	int const card_y_px = top + (int)floorf(pad * _Scale + 0.5f);
	int const card_w_px = (int)ceilf(tile_w * _Scale);
	int const card_h_px = (int)ceilf(tile_h * _Scale);
	for (int i = 0; i < shown; ++i) {
		int const cx_px = left + (int)floorf((pad + i * (tile_w + gap)) * _Scale + 0.5f);
		_SquadRects[i] = Rect(cx_px, card_y_px, card_w_px, card_h_px);
		if (mouse.X >= cx_px && mouse.X < cx_px + card_w_px && mouse.Y >= card_y_px && mouse.Y < card_y_px + card_h_px) {
			hover = i;
		}
	}

	unsigned const accent = Accent();
	unsigned long long key = 1469598103934665603ULL;
	key = Hash_Add(Hash_Add(Hash_Add(key, accent), (unsigned)width), (unsigned)height);
	key = Hash_Add(Hash_Add(Hash_Add(key, (unsigned)total), (unsigned)left), (unsigned)top);	// The moving cameos stand at a place on the screen.
	for (int i = 0; i < shown; ++i) {
		ObjectClass const * obj = _SquadUnits[i];
		int const hp = std::clamp((int)(obj->Get_Health_Ratio() * 100.0 + 0.5), 0, 100);
		int const rank = obj->Is_Techno() ? VeteranLogic::Cameo_Rank_Of(static_cast<TechnoClass const *>(obj)->Veterancy.Experience) : 0;
		uint8_t const smask = Unit_Status_Mask(obj);
		bool const obj_nod = obj->Is_Techno() && ProductionFaction::Nod_Cameo_For_Object(*static_cast<TechnoClass const *>(obj));
		key = Hash_Add(key, (unsigned long long)(uintptr_t)obj);
		key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(key, (unsigned)hp), (unsigned)rank), (unsigned)smask), (hover == i) ? 1u : 0u), obj_nod ? 1u : 0u);
	}

	if (key != _SquadKey) {
		FieldHudTokens const & stk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
		_SquadKey = key;
		_Over->Set_Transform(_Scale, 0.0f, 0.0f);
		_Over->Set_Clip(0.0f, 0.0f, strip_w, strip_h);
		Draw_Drawer_Slice(*_Over, stk, 0.0f, 0.0f, strip_w, strip_h);
		_Over->Fill(0.0f, 0.0f, strip_w, strip_h, 0x050708u, 175);
		Draw_Panel_Sill(*_Over, stk.Atlas, 0.0f, 0.0f, strip_w, 2.5f);
		_Over->Frame(0.0f, 0.0f, strip_w, strip_h, 1.5f, stk.Edge, 210);

		for (int i = 0; i < shown; ++i) {
			ObjectClass const * obj = _SquadUnits[i];
			TechnoTypeClass const * type = static_cast<TechnoTypeClass const *>(obj->Class_Of());
			float const cx = pad + i * (tile_w + gap);
			float const cy = pad;
			int const hp = std::clamp((int)(obj->Get_Health_Ratio() * 100.0 + 0.5), 0, 100);
			int const rank = obj->Is_Techno() ? VeteranLogic::Cameo_Rank_Of(static_cast<TechnoClass const *>(obj)->Veterancy.Experience) : 0;
			bool const over = (hover == i);

			_Over->Fill(cx, cy, tile_w, tile_h, 0x060809u, 228);
			HudUnitStatus::BadgeList const badges = HudUnitStatus::Pick_Badges(Unit_Status_Mask(obj));
			HudCameoStruct const * cameo = nullptr;
			std::string moving_stem;
			if (type != NULL) {
				bool const obj_nod = obj->Is_Techno() && ProductionFaction::Nod_Cameo_For_Object(*static_cast<TechnoClass const *>(obj));
				std::string const base_sq = Cameo_Stem_Resolved(type, obj_nod);
				ShapeSet const * const sq_shape = Sidebar_Cameo_Resolved(type, obj_nod);
				std::string const resolved_sq = Lookup_Cameo_Stem(base_sq.c_str(), sq_shape);
				std::vector<std::string> const sq_cands = HudUnitStatus::Candidate_Cameo_Stems(
					!resolved_sq.empty() ? resolved_sq : base_sq, badges);
				for (size_t si = 0; si + 1 < sq_cands.size() && cameo == nullptr; ++si) {
					cameo = Fetch_Cameo(sq_cands[si].c_str(), nullptr);
				}
				if (cameo == nullptr) {
					cameo = Fetch_Cameo(base_sq.c_str(), sq_shape);
				}
				if (GpuShell_Ready()) {
					for (std::string const & stem : sq_cands) {
						if (Ensure_Anim_Cameo_Loaded(stem)) {
							moving_stem = stem;
							break;
						}
					}
				}
			}
			if (cameo != nullptr) {
				Draw_Cameo(*_Over, *cameo, false, cx + 2.0f, cy + 2.0f, tile_w - 4.0f, tile_h - 10.0f);
			} else if (type != NULL) {
				char short_name[4] = {};
				strncpy(short_name, type->Name(), 3);
				_Over->Text(cx + tile_w * 0.5f, cy + tile_h * 0.5f - 12.0f, short_name, SHELL_FONT_HUD_LABEL, 16.0f, 0xF3F5EDu, SHELL_ALIGN_CENTER);
			}
			auto const paint_over_cameo = [&](ShellCanvasClass & canvas) {
				if (rank > 0) {
					Draw_Cameo_Rank(canvas, rank, cx, cy, tile_w, tile_h, true, false);
				}
				if (badges.Count > 0) {
					Draw_Status_Badges(canvas, badges, cx + tile_w - 3.0f, cy + tile_h - 9.0f, 20.0f, 2.0f, 1.1f);
				}
				canvas.Fill(cx, cy + tile_h - 7.0f, tile_w, 7.0f, 0x050708u);
				canvas.Fill(cx, cy + tile_h - 7.0f, tile_w * hp / 100.0f, 7.0f, Health_Ink(hp));
				canvas.Frame(cx, cy, tile_w, tile_h, over ? 2.0f : 1.2f, over ? SHELL_WHITE : stk.Edge, over ? 255 : 195);
			};
			paint_over_cameo(*_Over);

			// The card moves as the bar's own cameo does: everything in the strip is selected.
			int const mx = (int)floorf((cx + 2.0f) * _Scale);
			int const my = (int)floorf((cy + 2.0f) * _Scale);
			int const mw = std::max(1, (int)lroundf((tile_w - 4.0f) * _Scale));
			int const mh = std::max(1, (int)lroundf((tile_h - 10.0f) * _Scale));
			if (!moving_stem.empty() && Ensure_Cameo_Overlay_Canvas(mw, mh)) {
				_CameoOvCanvas->Clear_Transparent();
				_CameoOvCanvas->Set_Transform(_Scale, -(float)mx, -(float)my);
				_CameoOvCanvas->Set_Clip(cx, cy, tile_w, tile_h);
				paint_over_cameo(*_CameoOvCanvas);
				_CameoOvCanvas->Sync();
				int const sx_off = (!Options.IsSidebarOnRight && SidebarSurface != nullptr) ? SidebarSurface->Get_Width() : 0;
				GpuShell_Set_Hud_Cameo_Slot(HUD_CAMEO_SLOT_SQUAD + i, moving_stem.c_str(), sx_off + left + mx, top + my, mw, mh,
					true, _CameoOvCanvas->Get_Pixels(), _CameoOvCanvas->Get_Width(), mw, mh);
			} else {
				GpuShell_Clear_Hud_Cameo_Slot(HUD_CAMEO_SLOT_SQUAD + i);
			}
		}
		Hide_Squad_Cameos(shown);
		if (total > shown) {
			char more[12];
			snprintf(more, sizeof(more), "+%d", total - shown);
			Number(*_Over, strip_w - pad - 2.0f, (strip_h - 20.0f) * 0.5f, more, SHELL_FONT_HUD_NUM, 18.0f, stk.Accent, SHELL_ALIGN_RIGHT);
		}
		_Over->Clear_Clip();
		_Over->Sync();
		Copy_Canvas(*_Over, 0, 0, width, height, *_SquadGadget.Image, 0, 0);
	}

	_SquadGadget.X = left;
	_SquadGadget.Y = top;
	_SquadGadget.Width = width;
	_SquadGadget.Height = height;
	_SquadGadget.IsArmed = true;
	_SquadShownCount = shown;
}


/*
**	The wheel (radialmenu.h): a menu over the battlefield, used either by holding the press that opened it, moving to a
**	wedge and letting go, or by clicking. For taunts and quick replies it is an arch standing on the command bar, always
**	in the same place, outlined together with the bar's edge and the button it belongs to: two rows of slots, and in its
**	centre the words and a few small buttons ("chips"). The beacon wheel is a ring with an open middle; it holds ten fixed wedges (beaconmsg.h): eight ready-made messages, Type...
**	and Remove (Cancel while the beacon is being placed); it opens where a press in beacon placement mode lands, or on
**	one of the player's own beacons. While a wheel is open it takes every mouse press and release: the window procedure
**	keeps the map out (Hud_Wheel_Takes_Press, scroll.cpp) and _WheelGadget, at the head of the button list, keeps out
**	the radar, the sidebar and the command bar; only a click beside an arch left open, on a HUD panel, closes it and
**	goes on to the panel. The game runs on. It sends only events that exist (a taunt is Taunt_Send, a beacon the beacon
**	events of beacon.cpp) and ordinary chat.
**
**	A press that opens a beacon wheel is decided in the window procedure, where the map would otherwise take it: the
**	gate writes a ticket (the press's point and the beacon it is for), and the press, when it comes through the input
**	queue to _WheelGadget, opens the wheel the ticket names. While a ticket waits every press is kept from the map.
*/
HudClickClass _WheelGadget;				// Full screen; takes the clicks while a wheel is open, and releases held back.
HudOverlayClass _WheelView;				// Carries the wheel's picture; last in the list, so drawn over the other readouts.
DSurface * _WheelImage = nullptr;
unsigned long long _WheelKey = 0;
RadialMenu::GestureType _Gesture;
RadialMenu::SwallowType _Swallow;
RadialMenu::KindType _WheelKind = RadialMenu::KIND_TAUNT;
RadialMenu::WheelGeomType _WheelGeom{};
int _WheelPage = 0;
HudMotion::Shift _WheelRise;
bool _WheelCaptured = false;			// The wheel holds the mouse capture while its left press is down.
bool _WheelBarPress = false;			// True only while the Taunts bar button's command runs from its left press.
Point2D _WheelPress(0, 0);				// Where that press was.
int _WheelKeyPress = 0;					// The key (low byte) pressed in this input frame, for a command run from it.
std::vector<int> _WheelOrder;			// The arch's lines (taunts of the table, or quick replies) in display order.
std::vector<int> _WheelCats;			// The category of each line in display order.
std::vector<int> _WheelLines;			// For each wedge of the page: its line, -1 for More.
int _ReplyScope = -1;					// Whom quick replies go to: 1 the allies, 0 everyone, -1 not chosen this match.
std::vector<RadialMenu::ChoiceType> _WheelChoices;
int _GiveTo = -1;						// The gifts' arch: the heap index of the ally it gives to.
BeaconWheelType _WheelBeacon{};			// The beacon wheel's beacon (beacon.h).
bool _WheelFocusLost = false;			// The window lost the focus since the wheel opened (Hud_Wheel_Focus_Lost).
float _WheelScale = 0.0f;				// The HUD scale and the battlefield view the wheel was laid out for: a
Rect _WheelArea(0, 0, 0, 0);			// relayout that changes either closes it (its geometry is in old pixels).
bool _WheelDoubleGuard = false;			// No left press yet since a beacon wheel opened (Wheel_Double_Click).
Point2D _WheelOpenAt(0, 0);				// That wheel's opening press, and the gesture clock then.
unsigned _WheelOpenMs = 0;

// A press the window procedure gave a beacon wheel, waiting for the input queue to bring it to _WheelGadget.
struct WheelTicketType
{
	bool Live;
	Point2D At;							// The press, in composite pixels (the queue carries the same point).
	unsigned Ms;
	BeaconWheelType Beacon;
};
WheelTicketType _WheelTicket{};
unsigned const WHEEL_TICKET_MS = 2000;	// A ticket whose press never comes lapses after this.

// The capture demo ([Benchmark] WheelDemo, viewdiag.cpp): a pointer of its own and no device polling.
bool _WheelDemo = false;
Point2D _WheelDemoAt(0, 0);

// The arch's chips, in design units from the middle of its foot. Hit and drawn from these.
struct WheelChipType
{
	float X;
	float Y;
	float W;
	float H;
	char const * Text;
};

enum ChatChipType {
	CHIP_ALLIES,
	CHIP_ALL,
	CHIP_TYPE,
	CHIP_LOG,

	CHAT_CHIPS
};

WheelChipType const _ChatChips[CHAT_CHIPS] = {
	{-210.0f, -84.0f, 206.0f, 68.0f, "ALLIES"},
	{4.0f, -84.0f, 206.0f, 68.0f, "ALL"},
	{-210.0f, -160.0f, 206.0f, 68.0f, "TYPE..."},
	{4.0f, -160.0f, 206.0f, 68.0f, "LOG"},
};
WheelChipType const _TauntChips[] = {
	{-196.0f, -84.0f, 392.0f, 68.0f, ""},		// The mute switch; its text says how it stands.
};
WheelChipType const _GiveChips[] = {
	{-196.0f, -84.0f, 392.0f, 68.0f, "NEXT ALLY"},		// Only with more than one to give to.
};
float const WHEEL_OUTLINE = 5.0f;				// The accent outline of an arch, the bar's edge under it, and a ring.
unsigned const WHEEL_RULE = SHELL_RULE2;		// The thin rules between the slots and the rows.


bool Wheel_Taunt_Is_Open(void)
{
	return(_Gesture.Is_Open() && _WheelKind == RadialMenu::KIND_TAUNT);
}


bool Wheel_Chat_Is_Open(void)
{
	return(_Gesture.Is_Open() && _WheelKind == RadialMenu::KIND_CHAT);
}


bool Wheel_Give_Is_Open(void)
{
	return(_Gesture.Is_Open() && _WheelKind == RadialMenu::KIND_GIVE);
}


bool Wheel_Is_Arch(void)
{
	return(RadialMenu::Is_Arch_Kind(_WheelKind));
}


/// <summary>
/// The next house after this heap index, going round, that the player may give credits to; NULL when there is none.
/// The search ends with the house at the index itself.
/// </summary>
HouseClass const * Give_Next_Ally(int after)
{
	int const count = Houses.Count();
	for (int step = 1; step <= count; step++) {
		HouseClass const * house = Houses[(std::max(after, -1) + step) % count];
		if (house != NULL && TeamFunds::Can_Give(PlayerPtr, house)) {
			return(house);
		}
	}
	return(NULL);
}


bool Give_Available(void)
{
	return(GameActive && !Session.Play && PlayerPtr != NULL && !PlayerPtr->IsObserver && !PlayerPtr->IsDefeated && Give_Next_Ally(-1) != NULL);
}


HouseClass const * Give_Receiver(void)
{
	return((_GiveTo >= 0 && _GiveTo < Houses.Count()) ? Houses[_GiveTo] : NULL);
}


// Greys the gifts the player cannot afford at the moment.
void Give_Refresh_Choices(void)
{
	int const money = PlayerPtr->Own_Money();
	for (size_t wedge = 0; wedge < _WheelChoices.size(); wedge++) {
		_WheelChoices[wedge].Enabled = TeamFunds::Offer_Sum(_WheelLines[wedge], money) > 0;
	}
}


// Quick replies are for a player in a skirmish or network match; everyone else gets the chat panel from the button.
bool Quick_Chat_Available(void)
{
	return(GameActive && Session.Type != GAME_NORMAL && !Session.Play && PlayerPtr != NULL && !PlayerPtr->IsObserver && !PlayerPtr->IsDefeated);
}


// Do quick replies go to the allies? Until the player picks, they do when there is another person among them.
bool Reply_To_Allies(void)
{
	if (_ReplyScope < 0 && PlayerPtr != NULL) {
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * house = Houses[index];
			if (house != NULL && house != PlayerPtr && house->IsHuman && !house->IsDefeated && !house->IsObserver && PlayerPtr->Is_Ally(house)) {
				return(true);
			}
		}
	}
	return(_ReplyScope == 1);
}


/// <summary>
/// Says a line as the player: over the network as the chat hotkeys do, and in a game with nobody else to hear it,
/// straight to the log as the player's own message.
/// </summary>
void Chat_Say(char const * words, bool allies)
{
	if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
		ChatScopeType scope = ChatScopeType::Everyone;
		if (PlayerPtr->IsObserver) {
			scope = ChatScopeType::Observers;
		} else if (allies && !Session.ObiWan) {
			scope = ChatScopeType::Allies;
		}
		Session.MessageScope = scope;
		Session.MessageTarget = -1;
		Session.MessageAddress = IPXAddressClass();
		Chat_Send(words);
	} else {
		Chat_Show(PlayerPtr, ChatScopeType::Everyone, NULL, words);
		Chat_Speech_Own(words);
	}
}


Point2D Wheel_Pointer(void)
{
	if (_WheelDemo) {
		return(_WheelDemoAt);
	}
	return(Hud_Pointer());
}


bool Wheel_Is_Beacon(void)
{
	return(_WheelKind == RadialMenu::KIND_BEACON_PLACE || _WheelKind == RadialMenu::KIND_BEACON_LABEL);
}


bool Wheel_Ticket_Waiting(void)
{
	return(_WheelTicket.Live && timeGetTime() - _WheelTicket.Ms < WHEEL_TICKET_MS);
}


void Wheel_Release_Capture(void)
{
	if (_WheelCaptured) {
		_WheelCaptured = false;
		if (GetCapture() == MainWindow) {
			ReleaseCapture();
		}
	}
}


/// <summary>
/// Closes the wheel without sending anything. A left press that still holds it has its release held back.
/// </summary>
void Wheel_Close_Now(char const * why)
{
	if (!_Gesture.Is_Open()) {
		return;
	}
	if (_Gesture.Is_Down() && _Gesture.Control == RadialMenu::CONTROL_LEFT) {
		_Swallow.Taken(true);
	}
	_Gesture.Close();
	Wheel_Release_Capture();
	_WheelKey = 0;
	_WheelPage = 0;
	_WheelView.Width = 0;
	_WheelView.Height = 0;
	DebugString("[WHEEL] closed (%s)\n", why);
}


/// <summary>
/// The wedges of the arch's page: a line each, and More when there are more lines than the arch has slots.
/// </summary>
void Wheel_Arch_Page(void)
{
	RadialMenu::PageType const page = RadialMenu::Page_Of((int)_WheelOrder.size(), _WheelPage);
	_WheelLines.clear();
	_WheelChoices.clear();
	std::vector<int> cats;
	for (int wedge = 0; wedge < page.Count; wedge++) {
		_WheelLines.push_back(_WheelOrder[(size_t)(page.First + wedge)]);
		_WheelChoices.push_back(RadialMenu::ChoiceType{RadialMenu::CHOICE_LINE, true});
		cats.push_back(_WheelCats[(size_t)(page.First + wedge)]);
	}
	if (page.More) {
		_WheelLines.push_back(-1);
		_WheelChoices.push_back(RadialMenu::ChoiceType{RadialMenu::CHOICE_MORE, true});
		cats.push_back(-1);
	}
	_WheelGeom.Wedges = page.Wedges;
	_WheelGeom.Inner = RadialMenu::Inner_Count(cats);
	_WheelKey = 0;
}


/// <summary>
/// Reads the local side's taunts (taunt.cpp's side, so the lines shown are the lines Taunt_Send sends) into display
/// order: the categories in the order they first appear in the table, the lines of each in table order.
/// </summary>
void Wheel_Taunt_Build(void)
{
	int const count = Taunt_Count(Taunt_Local_Is_Nod());
	std::vector<std::string> names;
	std::vector<int> cats;
	for (int line = 0; line < count; line++) {
		char name[32];
		Taunt_Category(line, name, sizeof(name));
		int id = -1;
		for (size_t known = 0; known < names.size(); known++) {
			if (_stricmp(names[known].c_str(), name) == 0) {
				id = (int)known;
			}
		}
		if (id < 0) {
			id = (int)names.size();
			names.push_back(name);
		}
		cats.push_back(id);
	}
	_WheelOrder = RadialMenu::Display_Order(cats);
	for (int line : _WheelOrder) {
		_WheelCats.push_back(cats[(size_t)line]);
	}
}


/// <summary>
/// After a wheel opens: the map drops a press it took (a press on the command bar can resolve to a cell, and the map
/// would act on its release under the wheel), the wheel goes back to the head of the button list, and a left press
/// that holds it takes the mouse capture so that its release reaches the game off the window.
/// </summary>
void Wheel_Opened(void)
{
	_WheelRise.Begin(1, timeGetTime());
	Map.Abort_Drag_Select();
	if (_Gesture.Is_Down() && _Gesture.Control == RadialMenu::CONTROL_LEFT && Keyboard != NULL && Keyboard->Down(KN_LMOUSE)) {
		SetCapture(MainWindow);
		_WheelCaptured = true;
	}
	if (_WheelGadget.IsListed) {
		Map.Add_First_Button(_WheelGadget);
	}
	_WheelKey = 0;
	_WheelFocusLost = false;
	_WheelScale = _Scale;
	_WheelArea = Tactical_Screen_Rect();
	_WheelDoubleGuard = false;
}


/// <summary>
/// The screen rectangle of a command bar button; empty when the bar or the button is not laid out.
/// </summary>
Rect Bar_Button_Rect(int index)
{
	HudPieceStruct const & piece = _BarPieces[index];
	if (_BarGadget.Width <= 0 || piece.W <= 0.0f) {
		return(Rect(0, 0, 0, 0));
	}
	Rect rect = Piece_Rect(piece);
	rect.Y += _BarGadget.Y;
	return(rect);
}


/// <summary>
/// Opens the arch of taunts or of quick replies. It always stands at the same place, at the left end of the command
/// bar, whether its button or a key opened it. Dragged open from the button, a direction past its edge still picks.
/// </summary>
void Wheel_Open_Arch(RadialMenu::KindType kind, RadialMenu::ControlType control, int key, Point2D const & press)
{
	bool const chat = (kind == RadialMenu::KIND_CHAT);
	bool const give = (kind == RadialMenu::KIND_GIVE);
	if (!Hud_Active() || !_IsLaidOut || !(give ? Give_Available() : (chat ? Quick_Chat_Available() : Taunt_Available()))) {
		return;
	}
	Wheel_Close_Now("another wheel");
	Rect const & area = Tactical_Screen_Rect();
	RadialMenu::LayoutType const layout = RadialMenu::Arch_Layout(_Scale);
	Rect const origin = Bar_Button_Rect(give ? BAR_GIVE : (chat ? BAR_CHAT : BAR_TAUNT));
	float cx, cy;
	RadialMenu::Arch_Centre(layout, (float)area.X, (_BarGadget.Width > 0) ? (float)_BarGadget.Y : (float)(area.Y + area.Height), cx, cy);
	_LogIsOn = false;
	_WheelKind = kind;
	_WheelPage = 0;
	_WheelGeom.CX = floorf(cx + 0.5f);
	_WheelGeom.CY = floorf(cy + 0.5f);
	_WheelGeom.Layout = layout;
	_WheelGeom.Arch = true;
	_WheelGeom.Origin = RadialMenu::BoxType{(float)origin.X, (float)origin.Y, (float)origin.Width, (float)origin.Height};
	if (give) {
		// The owner of what is selected, else the ally of the last gift, else the first one.
		HouseClass const * chosen = (CurrentObject.Count() > 0) ? CurrentObject[0]->Owner_HouseClass() : NULL;
		if (!TeamFunds::Can_Give(PlayerPtr, chosen)) {
			chosen = TeamFunds::Can_Give(PlayerPtr, Give_Receiver()) ? Give_Receiver() : Give_Next_Ally(-1);
		}
		_GiveTo = chosen->HeapID;
	}
	_WheelGeom.ChipCount = give ? (Give_Next_Ally(_GiveTo)->HeapID != _GiveTo ? 1 : 0) : (chat ? (int)CHAT_CHIPS : 1);
	for (int chip = 0; chip < _WheelGeom.ChipCount; chip++) {
		WheelChipType const & def = give ? _GiveChips[chip] : (chat ? _ChatChips[chip] : _TauntChips[chip]);
		_WheelGeom.Chips[chip] = RadialMenu::BoxType{_WheelGeom.CX + def.X * _Scale, _WheelGeom.CY + def.Y * _Scale, def.W * _Scale, def.H * _Scale};
	}
	_WheelOrder.clear();
	_WheelCats.clear();
	if (chat) {
		for (int reply = 0; reply < QUICK_REPLY_COUNT; reply++) {
			_WheelOrder.push_back(reply);
			_WheelCats.push_back(0);
		}
	} else if (give) {
		for (int offer = 0; offer < TeamFunds::OFFER_COUNT; offer++) {
			_WheelOrder.push_back(offer);
			_WheelCats.push_back(0);
		}
	} else {
		Wheel_Taunt_Build();
	}
	Wheel_Arch_Page();
	if (give) {
		Give_Refresh_Choices();
	}
	_Gesture.Open(control, key, (float)press.X, (float)press.Y, timeGetTime(), control == RadialMenu::CONTROL_LEFT);
	Wheel_Opened();
	DebugString("[WHEEL] %s open, %s, %d lines, %d inside, centre %d,%d\n", give ? "give" : (chat ? "chat" : "taunt"),
		control == RadialMenu::CONTROL_LEFT ? "left press" : (control == RadialMenu::CONTROL_KEY ? "key" : "click"),
		(int)_WheelOrder.size(), _WheelGeom.Inner, (int)_WheelGeom.CX, (int)_WheelGeom.CY);
}


/// <summary>
/// Runs what a left press on a command bar button does. The Taunts and Give credits buttons' press opens their arch
/// and holds it (Hud_Taunt_Toggle, Hud_Give_Toggle), the Chat button's the quick replies; where there are none, or with the chat panel open, the
/// Chat button runs its command.
/// </summary>
void Bar_Run(int bar, CommandClass const * command, Point2D const & press)
{
	if (bar == BAR_CHAT && !_LogIsOn && Quick_Chat_Available()) {
		Wheel_Open_Arch(RadialMenu::KIND_CHAT, RadialMenu::CONTROL_LEFT, 0, press);
		return;
	}
	_WheelBarPress = (bar == BAR_TAUNT || bar == BAR_GIVE);
	_WheelPress = press;
	command->Execute();
	_WheelBarPress = false;
}


/// <summary>
/// The beacon wheel's ten wedges (beaconmsg.h): the messages, Type... and Remove (Cancel in a PLACE wheel).
/// </summary>
void Wheel_Beacon_Choices(void)
{
	_WheelLines.clear();
	_WheelChoices.clear();
	for (int wedge = 0; wedge < BeaconMessage::COUNT; wedge++) {
		BeaconMessage::KindType const kind = BeaconMessage::Message(wedge).Kind;
		RadialMenu::ChoiceKind const choice = (kind == BeaconMessage::KIND_TYPE) ? RadialMenu::CHOICE_TYPE
			: ((kind == BeaconMessage::KIND_REMOVE) ? RadialMenu::CHOICE_REMOVE : RadialMenu::CHOICE_MESSAGE);
		_WheelLines.push_back(wedge);
		_WheelChoices.push_back(RadialMenu::ChoiceType{choice, true});
	}
	_WheelGeom.Wedges = BeaconMessage::COUNT;
	_WheelKey = 0;
}


/// <summary>
/// Opens a beacon wheel for a press that came through the input queue. A PLACE wheel is centred on the press and held
/// by it: moving to a message and letting go places the beacon with it, letting go without moving places a plain
/// beacon and leaves the wheel open on it. A LABEL wheel (a press on one of the player's own beacons) opens on the
/// marker in click mode and the press's release is held back. Either is clamped whole into the battlefield view. A
/// press refused as a placing click was before (the limit, a cell off the radar) opens nothing.
/// </summary>
void Wheel_Open_Beacon(BeaconWheelType const & beacon, Point2D const & press)
{
	if (!Hud_Active() || !_IsLaidOut) {
		return;
	}
	Wheel_Close_Now("another wheel");
	BeaconWheelType wheel = beacon;
	if (!Beacon_Wheel_Begin(wheel)) {
		Map.Abort_Drag_Select();
		_Swallow.Taken(true);
		DebugString("[WHEEL] beacon refused\n");
		return;
	}
	Rect const & area = Tactical_Screen_Rect();
	RadialMenu::LayoutType const layout = RadialMenu::Beacon_Layout(_Scale);
	RadialMenu::BoxType box{(float)area.X, (float)area.Y, (float)area.Width, (float)area.Height};
	float cx = (float)press.X;
	float cy = (float)press.Y;
	Point2D anchor;
	if (wheel.Label && Beacon_Wheel_Anchor(wheel, anchor)) {
		cx = (float)anchor.X;
		cy = (float)anchor.Y;
	}
	// The ring stands clear of the power cards at the left edge, where it would reach them.
	float clear_x = cx;
	float clear_y = cy;
	RadialMenu::Clamp_Centre(layout, box, clear_x, clear_y);
	if (_SuperCount > 0 && _SuperGadget.Width > 0) {
		// The block's drawn extent: the reveal button and every card shown.
		Rect const block(_SuperGadget.X, _SuperGadget.Y, _SuperGadget.Width, _SuperGadget.Height);
		float const room = RadialMenu::Plate_Radius(layout);
		if (clear_y + room > block.Y && clear_y - room < block.Y + block.Height) {
			float const inset = (float)(block.X + block.Width) - box.X;
			box.X += inset;
			box.W -= inset;
		}
	}
	RadialMenu::Clamp_Centre(layout, box, cx, cy);
	_WheelBeacon = wheel;
	_WheelKind = wheel.Label ? RadialMenu::KIND_BEACON_LABEL : RadialMenu::KIND_BEACON_PLACE;
	_WheelPage = 0;
	_WheelGeom.CX = floorf(cx + 0.5f);
	_WheelGeom.CY = floorf(cy + 0.5f);
	_WheelGeom.Layout = layout;
	_WheelGeom.Arch = false;
	_WheelGeom.Inner = 0;
	_WheelGeom.ChipCount = 0;
	_WheelGeom.Origin = RadialMenu::BoxType{0.0f, 0.0f, 0.0f, 0.0f};
	Wheel_Beacon_Choices();
	unsigned const now = timeGetTime();		// Presentation only: the gesture's clock.
	if (wheel.Label) {
		_Gesture.Open_Clicked(now);
		_Swallow.Taken(true);
	} else {
		bool const flick = RadialMenu::Is_Flick(_WheelGeom.CX, _WheelGeom.CY, (float)press.X, (float)press.Y);
		_Gesture.Open(RadialMenu::CONTROL_LEFT, 0, (float)press.X, (float)press.Y, now, flick);
	}
	Wheel_Opened();
	_WheelDoubleGuard = true;
	_WheelOpenAt = press;
	_WheelOpenMs = now;
	DebugString("[WHEEL] beacon %s open, slot %d, cell %d,%d, press %d,%d, centre %d,%d\n", wheel.Label ? "label" : "place", wheel.Slot,
		(int)wheel.Where.X, (int)wheel.Where.Y, press.X, press.Y, (int)_WheelGeom.CX, (int)_WheelGeom.CY);
}


/// <summary>
/// Sends a line of the arch that was open: a taunt of the table, or a quick reply as ordinary chat.
/// </summary>
void Wheel_Send_Line(int line)
{
	if (line < 0) {
		return;
	}
	if (_WheelKind == RadialMenu::KIND_CHAT) {
		if (line < QUICK_REPLY_COUNT) {
			DebugString("[WHEEL] reply %d to %s\n", line + 1, Reply_To_Allies() ? "allies" : "all");
			Chat_Say(QuickReplies.Reply[line].Words, Reply_To_Allies());
		}
		return;
	}
	if (_WheelKind == RadialMenu::KIND_GIVE) {
		int const sum = TeamFunds::Offer_Sum(line, PlayerPtr->Own_Money());
		DebugString("[WHEEL] give %d to house %d\n", sum, _GiveTo);
		TeamFunds::Send_Gift(Give_Receiver(), sum);
		return;
	}
	DebugString("[WHEEL] taunt pick %d\n", line + 1);
	Taunt_Send(line);
}


/// <summary>
/// Presses one of the small buttons in the arch's centre: the taunts' mute switch, or for quick replies whom they go
/// to, the line to type in and the chat panel. The last two close the arch.
/// </summary>
void Wheel_Press_Chip(int chip)
{
	_WheelKey = 0;
	if (_WheelKind == RadialMenu::KIND_TAUNT) {
		Taunt_Set_Muted(!Taunt_Is_Muted());
		return;
	}
	if (_WheelKind == RadialMenu::KIND_GIVE) {
		if (HouseClass const * next = Give_Next_Ally(_GiveTo)) {
			_GiveTo = next->HeapID;
		}
		return;
	}
	switch (chip) {
		case CHIP_ALLIES:
		case CHIP_ALL:
			_ReplyScope = (chip == CHIP_ALLIES) ? 1 : 0;
			break;

		case CHIP_TYPE: {
			CommandClass const * command = Find_Command(Reply_To_Allies() ? "ChatToAllies" : "ChatToAll");
			Wheel_Close_Now("type a line");
			if (command != NULL) {
				command->Execute();
			}
			break;
		}

		case CHIP_LOG:
			Wheel_Close_Now("chat panel");
			Hud_Chat_Open();
			break;
	}
}


/// <summary>
/// Carries out what a gesture event means for the open wheel (RadialMenu::Decide).
/// </summary>
void Wheel_Apply(RadialMenu::GestureEventType const & ev)
{
	if (ev.Kind == RadialMenu::EV_NONE || !_Gesture.Is_Open()) {
		return;
	}
	bool const cooling = (_WheelKind == RadialMenu::KIND_TAUNT) && Taunt_Cooldown_Ms() > 0;
	RadialMenu::OutcomeType const outcome = RadialMenu::Decide(_WheelKind, ev, _WheelChoices.data(), (int)_WheelChoices.size(), cooling);
	int const wedge = (ev.Target.Kind == RadialMenu::TARGET_WEDGE) ? ev.Target.Wedge : -1;
	switch (outcome) {
		case RadialMenu::OUT_NONE:
		case RadialMenu::OUT_TO_OPEN:
			break;

		case RadialMenu::OUT_SEND: {
			int const line = (wedge >= 0 && wedge < (int)_WheelLines.size()) ? _WheelLines[(size_t)wedge] : -1;
			Wheel_Close_Now("sent");
			Wheel_Send_Line(line);
			break;
		}

		case RadialMenu::OUT_SCOLD:
		case RadialMenu::OUT_SCOLD_CLOSE:
			DebugString("[WHEEL] scold cooldown\n");
			Sound_Effect(Rule->ScoldSound);
			if (outcome == RadialMenu::OUT_SCOLD_CLOSE) {
				Wheel_Close_Now("cooling");
			}
			break;

		case RadialMenu::OUT_PAGE:
			_WheelPage++;
			Wheel_Arch_Page();
			break;

		case RadialMenu::OUT_CHIP:
			Wheel_Press_Chip(ev.Target.Wedge);
			break;

		case RadialMenu::OUT_PLACE_PLAIN_TO_LABEL: {
			// A click: the beacon goes up at once, as a click always placed it, and the wheel stays open on it.
			int const slot = Beacon_Wheel_Place(_WheelBeacon, NULL);
			DebugString("[WHEEL] beacon placed plain, slot %d\n", slot);
			if (slot < 0) {
				Wheel_Close_Now("refused");
				break;
			}
			_WheelBeacon.Label = true;
			_WheelBeacon.Slot = slot;
			_WheelKind = RadialMenu::KIND_BEACON_LABEL;
			_WheelKey = 0;
			break;
		}

		case RadialMenu::OUT_PLACE_MESSAGE:
		case RadialMenu::OUT_PLACE_TYPE:
		case RadialMenu::OUT_PLACE_PLAIN: {
			BeaconWheelType const beacon = _WheelBeacon;
			char const * const words = (outcome == RadialMenu::OUT_PLACE_MESSAGE && wedge >= 0) ? BeaconMessage::Message(wedge).Words : NULL;
			Wheel_Close_Now("placed");
			int const slot = Beacon_Wheel_Place(beacon, words);
			DebugString("[WHEEL] beacon placed, slot %d, message \"%s\"\n", slot, (words != NULL) ? words : "");
			if (slot >= 0 && outcome == RadialMenu::OUT_PLACE_TYPE) {
				Beacon_Wheel_Type(slot);
			}
			break;
		}

		case RadialMenu::OUT_LABEL:
		case RadialMenu::OUT_TYPE:
		case RadialMenu::OUT_REMOVE: {
			int const slot = _WheelBeacon.Slot;
			Wheel_Close_Now(outcome == RadialMenu::OUT_REMOVE ? "removed" : "labelled");
			Beacon_Wheel_End_Placement();
			if (outcome == RadialMenu::OUT_LABEL && wedge >= 0) {
				DebugString("[WHEEL] beacon label, slot %d, message \"%s\"\n", slot, BeaconMessage::Message(wedge).Words);
				Beacon_Wheel_Set_Label(slot, BeaconMessage::Message(wedge).Words);
			} else if (outcome == RadialMenu::OUT_TYPE) {
				Beacon_Wheel_Type(slot);
			} else if (outcome == RadialMenu::OUT_REMOVE) {
				DebugString("[WHEEL] beacon remove, slot %d\n", slot);
				Beacon_Wheel_Remove(slot);
			}
			break;
		}

		case RadialMenu::OUT_CLOSE_END_PLACEMENT:
			Wheel_Close_Now("backed out, placement ends");
			Beacon_Wheel_End_Placement();
			break;

		default:
			Wheel_Close_Now(ev.Kind == RadialMenu::EV_LOST ? "lost" : "backed out");
			break;
	}
	if (!_Gesture.Is_Down()) {
		Wheel_Release_Capture();
	}
}


bool Wheel_May_Stay(void);


/// <summary>
/// Is this press, beside an arch that was left open, on one of the HUD's own controls (the command bar, the sidebar,
/// a support power card or another panel)? It then closes the arch and goes on to the control.
/// </summary>
bool Wheel_Passes_Press(Point2D const & at)
{
	if (!Wheel_Is_Arch() || _Gesture.Phase != RadialMenu::PHASE_OPEN
		|| RadialMenu::Hit(_WheelGeom, (float)at.X, (float)at.Y, false, false).Kind != RadialMenu::TARGET_OUTSIDE) {
		return(false);
	}
	return(Bar_Hit(at) != -2 || (Map.IsSidebarActive && at.X >= SidebarRect.X) || Hud_Panel_At(at));
}


/// <summary>
/// Is this left press the second press of a double click whose first press opened the beacon wheel? The window
/// turns a double click into a press and a release in the queue, and the press would land on whatever wedge lies
/// under the opening press (the marker's plate, or a press near a screen edge that moved the wheel inward). Only the
/// first left press after the opening one is asked, within the system's double-click time and rectangle. The time is
/// the gesture's clock of the last input poll, so no clock is read here.
/// </summary>
bool Wheel_Double_Click(Point2D const & at)
{
	if (!_WheelDoubleGuard || _WheelKind != RadialMenu::KIND_BEACON_LABEL) {
		return(false);
	}
	int const dx = std::abs(at.X - _WheelOpenAt.X);
	int const dy = std::abs(at.Y - _WheelOpenAt.Y);
	return(dx <= GetSystemMetrics(SM_CXDOUBLECLK) && dy <= GetSystemMetrics(SM_CYDOUBLECLK)
		&& _Gesture.LastTickMs - _WheelOpenMs <= (unsigned)GetDoubleClickTime());
}


/// <summary>
/// A mouse press or release for the wheel (the gadget's handler, from the queued event). Returns true when it is
/// taken: every press and release while a wheel is open, and a release held back after one closed. A wheel that may no
/// longer stay (the input lock, the focus lost, a relayout, ...: Wheel_May_Stay) closes here first, before a press or a
/// release can pick in it, and the event is held back.
/// </summary>
bool Wheel_Mouse(unsigned flags, Point2D const & at)
{
	bool const left_press = (flags & GadgetClass::LEFTPRESS) != 0;
	bool const right_press = (flags & GadgetClass::RIGHTPRESS) != 0;
	bool const left_release = (flags & GadgetClass::LEFTRELEASE) != 0;
	bool const right_release = (flags & GadgetClass::RIGHTRELEASE) != 0;
	if (left_press) {
		_Swallow.Press(true);
	}
	if (right_press) {
		_Swallow.Press(false);
	}
	if (!_Gesture.Is_Open()) {
		if (left_press && Wheel_Ticket_Waiting() && at.X == _WheelTicket.At.X && at.Y == _WheelTicket.At.Y) {
			_WheelTicket.Live = false;
			Wheel_Open_Beacon(_WheelTicket.Beacon, at);
			return(true);
		}
		if (left_release && _Swallow.Release(true)) {
			return(true);
		}
		if (right_release && _Swallow.Release(false)) {
			return(true);
		}
		return(false);
	}

	if (!Wheel_May_Stay()) {
		if (left_press || right_press) {
			_Swallow.Taken(left_press);
		}
		Wheel_Close_Now("closing condition");
		if (left_release || right_release) {
			_Swallow.Release(left_release);
		}
		return(true);
	}

	float const x = (float)at.X;
	float const y = (float)at.Y;
	if (left_press && Wheel_Passes_Press(at)) {
		Wheel_Close_Now("another control");
		return(false);
	}
	if (left_press) {
		bool const second = Wheel_Double_Click(at);
		_WheelDoubleGuard = false;
		_Swallow.Taken(true);
		if (second) {
			DebugString("[WHEEL] double click's second press held back\n");
			return(true);
		}
		Wheel_Apply(_Gesture.Left_Press(_WheelGeom, x, y, _Scale));
	} else if (right_press) {
		_Swallow.Taken(false);
		Wheel_Apply(_Gesture.Right_Press());
	} else if (left_release) {
		if (!_Swallow.Release(true) && _Gesture.Is_Down() && _Gesture.Control == RadialMenu::CONTROL_LEFT) {
			Wheel_Apply(_Gesture.Release(_WheelGeom, x, y, _Scale));
		}
	} else if (right_release) {
		_Swallow.Release(false);
	}
	return(true);
}


bool Wheel_Click(unsigned flags)
{
	if (Keyboard == NULL) {
		return(false);
	}
	return(Wheel_Mouse(flags, Point2D(Keyboard->MouseQX, Keyboard->MouseQY)));
}


/// <summary>
/// The keys of an open wheel: the release of the key that holds it, Escape, and in an arch 1 to 9 and 0 for the first
/// ten taunts of the table, the first ten quick replies or the gifts (eaten with Ctrl, Shift or Alt held, so a team key cannot slip through). Every other
/// key goes on to the hotkeys. Returns true when the key was taken.
/// </summary>
bool Wheel_Keyboard(KeyNumType input)
{
	if (!_Gesture.Is_Open() || input == KN_NONE) {
		return(false);
	}
	int const code = (int)(input & 0xFF);
	if (code == KN_LMOUSE || code == KN_RMOUSE) {
		return(false);
	}
	bool const released = (input & KN_RLSE_BIT) != 0;
	if (released) {
		if (_Gesture.Is_Down() && _Gesture.Control == RadialMenu::CONTROL_KEY && code == _Gesture.Key) {
			Point2D const at = Wheel_Pointer();
			Wheel_Apply(_Gesture.Release(_WheelGeom, (float)at.X, (float)at.Y, _Scale));
			return(true);
		}
		return(false);
	}
	if (code == KN_ESC) {
		Wheel_Apply(_Gesture.Escape());
		return(true);
	}
	// In the beacon wheel Enter is Type... and Delete is Remove (Cancel while placing), today's keys for a beacon.
	if (Wheel_Is_Beacon() && (code == (KN_RETURN & 0xFF) || code == (KN_DELETE & 0xFF)) && (input & (KN_SHIFT_BIT|KN_CTRL_BIT|KN_ALT_BIT)) == 0) {
		int const wedge = (code == (KN_RETURN & 0xFF)) ? BeaconMessage::TYPE : BeaconMessage::REMOVE;
		RadialMenu::GestureEventKind const kind = (_WheelKind == RadialMenu::KIND_BEACON_PLACE) ? RadialMenu::EV_HOLD_RELEASE : RadialMenu::EV_CLICK;
		Wheel_Apply(RadialMenu::GestureEventType{kind, RadialMenu::TargetType{RadialMenu::TARGET_WEDGE, wedge}});
		return(true);
	}
	if (Wheel_Is_Arch() && ((code >= KN_1 && code <= KN_9) || code == KN_0)) {
		if ((input & (KN_SHIFT_BIT|KN_CTRL_BIT|KN_ALT_BIT)) == 0) {
			int const pick = (code == KN_0) ? 9 : code - KN_1;
			if (pick < (int)_WheelOrder.size()) {
				bool const broke = (_WheelKind == RadialMenu::KIND_GIVE && TeamFunds::Offer_Sum(pick, PlayerPtr->Own_Money()) <= 0);
				if (broke || (_WheelKind == RadialMenu::KIND_TAUNT && Taunt_Cooldown_Ms() > 0)) {
					DebugString("[WHEEL] scold %s\n", broke ? "credits" : "cooldown");
					Sound_Effect(Rule->ScoldSound);
				} else {
					Wheel_Close_Now("sent");
					Wheel_Send_Line(pick);
				}
			}
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// A ticket whose press is no longer in the input queue will not be met: drop it, so the gate stops keeping presses
/// from the map. The window procedure queues the press in the same message that wrote the ticket, so an empty queue
/// means the press was taken or flushed (a load, a dialog). Not in the capture demo, which feeds its presses itself.
/// </summary>
void Wheel_Ticket_Check(void)
{
	if (_WheelTicket.Live && !_WheelDemo && Keyboard != NULL && Keyboard->Check() == 0) {
		_WheelTicket.Live = false;
		DebugString("[WHEEL] ticket dropped, its press is gone\n");
	}
}


/// <summary>
/// The wheel's part of each input poll: the gesture's clock (a release that went missing closes the wheel without a
/// pick), the pointer's movement (a press becomes a hold), the mouse wheel (turns a paged arch) and the cursor.
/// </summary>
void Wheel_Input_Tick(void)
{
	if (!_Gesture.Is_Open()) {
		Wheel_Ticket_Check();
		return;
	}
	if (!Wheel_May_Stay()) {
		Wheel_Close_Now("closing condition");
		return;
	}
	// A key that holds the wheel is not polled: with [Options] HoldKeyboard the keyboard hook keeps Ctrl, Alt and
	// function-key combinations (the default Ctrl+T among them) from Windows and posts them to the queue, so the
	// device never reads such a key as down (keyhold.cpp, keyholdrule.cpp). Its release comes through the queue
	// (Wheel_Keyboard); a left press stands for it, and Escape, a right click or a lost focus close the wheel.
	bool const polling = !Spawner_Frame_Checksum() && Keyboard != NULL && !_WheelDemo && _Gesture.Control != RadialMenu::CONTROL_KEY;
	bool down = true;
	bool empty = true;
	if (polling && _Gesture.Is_Down()) {
		down = Keyboard->Down(KeyNumType(_Gesture.Control == RadialMenu::CONTROL_KEY ? _Gesture.Key : (int)KN_LMOUSE)) != 0;
		empty = Keyboard->Check() == 0;
	}
	RadialMenu::GestureEventType const ev = _Gesture.Tick(timeGetTime(), down, empty, polling);
	if (ev.Kind == RadialMenu::EV_LOST) {
		Wheel_Apply(ev);
		return;
	}
	Point2D const at = Wheel_Pointer();
	_Gesture.Move((float)at.X, (float)at.Y, _Scale);
	int const turn = Game_Window_Take_Wheel();
	if (turn != 0 && Wheel_Is_Arch() && RadialMenu::Page_Count((int)_WheelOrder.size()) > 1) {
		int const pages = RadialMenu::Page_Count((int)_WheelOrder.size());
		_WheelPage = (_WheelPage + ((turn > 0) ? pages - 1 : 1)) % pages;
		Wheel_Arch_Page();
	}
	Map.Override_Mouse_Shape(MOUSE_NORMAL, false);
}


/// <summary>
/// Should the open wheel stay open? It closes, sending nothing, when the match ends, a dialog, an overlay or another
/// HUD panel opens, the window loses focus, the input lock takes the HUD, the player is defeated or an observer, its
/// content is no longer available, or input stopped reaching it.
/// </summary>
bool Wheel_May_Stay(void)
{
	if (!GameActive || !ScenarioActive || Debug_Map || _BannerIsOn || SpecialDialog != SDLG_NONE || !GameInFocus || Overlay_Is_Active()) {
		return(false);
	}
	if ((Scen != NULL && Scen->IsInputLocked) || PlayerPtr == NULL || PlayerPtr->IsObserver || PlayerPtr->IsDefeated) {
		return(false);
	}
	if (_LogIsOn || _BayIsOpen || _TxIsModal || _ScoreIsOn || Session.Messages.Is_Edit()) {
		return(false);
	}
	if (!Hud_Active() || !_IsLaidOut || CompositeSurface == NULL || _Gesture.Is_Stale(timeGetTime())) {
		return(false);
	}
	if (_WheelFocusLost || _Scale != _WheelScale || Tactical_Screen_Rect() != _WheelArea) {
		return(false);
	}
	if (_WheelKind == RadialMenu::KIND_TAUNT && !Taunt_Available()) {
		return(false);
	}
	if (_WheelKind == RadialMenu::KIND_CHAT && !Quick_Chat_Available()) {
		return(false);
	}
	if (_WheelKind == RadialMenu::KIND_GIVE && (!Give_Available() || !TeamFunds::Can_Give(PlayerPtr, Give_Receiver()))) {
		return(false);
	}
	if (Wheel_Is_Beacon() && !Beacon_Wheel_Valid(_WheelBeacon)) {
		return(false);
	}
	return(true);
}


/// <summary>
/// The window procedure asks this before the map sees a mouse press. While a wheel is open, or a ticket waits, it
/// takes every press, so the map never acts on one meant for the wheel; the queued press then reaches the wheel's
/// gadget. Otherwise a left press on the battlefield that no HUD panel covers is taken when it opens a beacon wheel
/// (Beacon_Takes_Press); the gate writes the ticket that the queued press will open the wheel with.
/// </summary>
bool Wheel_Takes_Press(Point2D const & screen, bool left)
{
	if (Spawner_Frame_Checksum() || !Hud_Active() || !_IsLaidOut || (Scen != NULL && Scen->IsInputLocked) || SpecialDialog != SDLG_NONE) {
		return(false);
	}
	if (_Gesture.Is_Open() || Wheel_Ticket_Waiting()) {
		return(true);
	}
	BeaconWheelType beacon{};
	if (left && Tactical_Screen_Rect().Is_Point_Within(screen) && !Hud_Panel_At(screen) && Beacon_Takes_Press(screen, beacon)) {
		_WheelTicket.Live = true;
		_WheelTicket.At = screen;
		_WheelTicket.Ms = timeGetTime();
		_WheelTicket.Beacon = beacon;
		return(true);
	}
	return(false);
}


/// <summary>
/// Draws one line of text centred on a point, with a dark shadow when the popup plate is faint.
/// </summary>
void Wheel_Text(ShellCanvasClass & canvas, float x, float cy, char const * text, ShellFontType font, float size, unsigned rgb, bool shadow, float tracking = 0.0f)
{
	float const y = cy - size * 0.675f;
	if (shadow) {
		canvas.Text(x + 1.5f, y + 1.5f, text, font, size, 0x050709, SHELL_ALIGN_CENTER, tracking, 210);
	}
	canvas.Text(x, y, text, font, size, rgb, SHELL_ALIGN_CENTER, tracking);
}


/// <summary>
/// Paints one slot of the arch: its icon over its label, which takes two rows when it is long.
/// </summary>
void Wheel_Paint_Slot(ShellCanvasClass & canvas, RadialMenu::SectorType const & sector, bool outer, int icon, std::string const & label,
	unsigned ink, unsigned icon_ink, bool shadow, float rise)
{
	float const mid = (sector.A0 + sector.A1) / 2.0f;
	float const radius = (sector.R1 + sector.R2) / 2.0f;
	float x, y;
	// Keep each label inside its wedge so a flick can land before the wheel settles.
	RadialMenu::Point_At(0.0f, 0.0f, radius - rise, mid, x, y);

	// The slot is as wide as its chord where it stands at the top, and as its depth where it lies at an end.
	float const lean = mid * (RadialMenu::PI_F / 180.0f);
	float const chord = 2.0f * radius * sinf((sector.A1 - sector.A0) * 0.5f * (RadialMenu::PI_F / 180.0f));
	float const room = chord * fabsf(cosf(lean)) + (sector.R2 - sector.R1) * fabsf(sinf(lean)) - 28.0f;

	std::string rows[2];
	int const count = RadialMenu::Split_Label(label, rows[0], rows[1]);
	float const base_size = outer ? 25.0f : 22.0f;
	float size = base_size;
	for (int row = 0; row < count; row++) {
		size = std::min(size, Fit_Size(canvas, rows[row].c_str(), SHELL_FONT_HUD_LABEL, base_size, 18.0f, room));
	}
	float const scale = outer ? 3.5f : 2.6f;
	float const icon_y = y - (outer ? 32.0f : 26.0f) - (count > 1 ? 6.0f : 0.0f);
	if (shadow) {
		Hud_Icon_Draw(canvas, icon, x + 2.0f, icon_y + 2.0f, scale, 0x050709);
	}
	Hud_Icon_Draw(canvas, icon, x, icon_y, scale, icon_ink);
	float text_y = y + (outer ? 37.0f : 29.0f) - (count > 1 ? 4.0f : 0.0f);
	for (int row = 0; row < count; row++) {
		if (canvas.Measure(rows[row].c_str(), SHELL_FONT_HUD_LABEL, size) > room) {
			rows[row] = Ellipsis(canvas, rows[row].c_str(), SHELL_FONT_HUD_LABEL, size, room);
		}
		Wheel_Text(canvas, x, text_y, rows[row].c_str(), SHELL_FONT_HUD_LABEL, size, ink, shadow);
		text_y += size * 1.05f;
	}
}


/// <summary>
/// The icon and label of one of the arch's slots: a reply's own, or the taunt's tag ("label|icon", tauntline.h). A
/// taunt without a tag shows its first words and the speech bubble.
/// </summary>
void Wheel_Slot_Content(int line, int & icon, std::string & label)
{
	if (line < 0) {
		icon = HudIcon::Find("go");
		label = "More";
		return;
	}
	if (_WheelKind == RadialMenu::KIND_CHAT) {
		icon = HudIcon::Find(QuickReplies.Reply[line].Icon);
		label = QuickReplies.Reply[line].Words;
		return;
	}
	if (_WheelKind == RadialMenu::KIND_GIVE) {
		TeamFunds::OfferType const & offer = TeamFunds::Offers[line];
		icon = HudIcon::Find("coin");
		label = (offer.Percent > 0) ? std::string(offer.Label) : TeamFunds::Sum_Text(offer.Credits);
		return;
	}
	char tag[40];
	Taunt_Tag(line, tag, sizeof(tag));
	label = TauntLine::Tag_Part(tag, 0);
	icon = HudIcon::Find(TauntLine::Tag_Part(tag, 1).c_str());
	if (label.empty()) {
		char words[100];
		Taunt_Text(line, words, sizeof(words));
		label = words;
		if (label.size() > 20) {
			size_t const gap = label.rfind(' ', 20);
			label = label.substr(0, gap == std::string::npos ? 20 : gap) + "...";
		}
	}
}


/// <summary>
/// Paints the arch around (0, 0), the middle of its foot on the bar's top edge, in design units on the alpha popup
/// canvas: an inner and an outer row of slots, the chips and the words in the centre, and one accent outline.
/// </summary>
void Wheel_Paint_Arch(ShellCanvasClass & canvas, RadialMenu::TargetType const & pointed, bool opaque, bool shadow, unsigned wait, float rise)
{
	RadialMenu::LayoutType const d = RadialMenu::Arch_Layout(1.0f);
	unsigned const accent = Accent();
	bool const chat = (_WheelKind == RadialMenu::KIND_CHAT);
	bool const give = (_WheelKind == RadialMenu::KIND_GIVE);
	bool const cooling = wait > 0;
	int const wedges = (int)_WheelChoices.size();
	int const pointed_wedge = (pointed.Kind == RadialMenu::TARGET_WEDGE) ? pointed.Wedge : -1;
	static float pts[2 * 200];

	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	if (opaque) {
		canvas.Pie(0.0f, 0.0f, d.OuterR, d.OuterR, 180.0f, 180.0f, tk.InstBot);
		canvas.Tile_Image("HUD_METAL_GRAIN.PNG", -d.OuterR, -d.OuterR, d.OuterR * 2.0f, d.OuterR, 384.0f, 384.0f, 44);
	}
	for (int t = 0; t < 36; t++) {
		float const a0 = 180.0f + (float)t * 5.0f;
		canvas.Arc(0.0f, 0.0f, d.OuterR - 13.0f, d.OuterR - 13.0f, a0, 1.5f, 2.0f, tk.Edge, 190);
	}
	RadialMenu::WheelGeomType unit = _WheelGeom;
	unit.Layout = d;
	for (int wedge = 0; wedge < wedges; wedge++) {
		RadialMenu::SectorType const sector = RadialMenu::Wedge_Sector(unit, wedge);
		bool const lit = (wedge == pointed_wedge);
		bool const grey = (cooling && _WheelChoices[(size_t)wedge].Kind == RadialMenu::CHOICE_LINE) || !_WheelChoices[(size_t)wedge].Enabled;
		if (lit) {
			int const n = RadialMenu::Sector_Points(0.0f, 0.0f, sector.R1, sector.R2, sector.A0, sector.A1, 3.0f, pts, 200);
			canvas.Polygon_Any(pts, n, grey ? SHELL_MUTED : tk.Active, grey ? 96 : 102);
			canvas.Polyline(pts, n, 3.0f, grey ? SHELL_MUTED : tk.Lit, 255, true);
		}
		int icon = -1;
		std::string label;
		Wheel_Slot_Content(_WheelLines[(size_t)wedge], icon, label);
		unsigned const ink = grey ? SHELL_MUTED : (lit ? 0xFFFFFFu : SHELL_WHITE);
		unsigned const icon_ink = lit ? (grey ? SHELL_MUTED : tk.Lit) : (grey ? SHELL_MUTED : tk.Accent);
		Wheel_Paint_Slot(canvas, sector, wedge >= _WheelGeom.Inner, icon, label, ink, icon_ink, shadow && !lit, rise);
	}

	// Thin rules between the slots and the rows, then the one outline that the bar's edge carries on.
	for (int wedge = 0; wedge < wedges; wedge++) {
		RadialMenu::SectorType const sector = RadialMenu::Wedge_Sector(unit, wedge);
		if (sector.A0 <= -89.9f) {
			continue;
		}
		float x0, y0, x1, y1;
		RadialMenu::Point_At(0.0f, 0.0f, sector.R1, sector.A0, x0, y0);
		RadialMenu::Point_At(0.0f, 0.0f, sector.R2, sector.A0, x1, y1);
		canvas.Line(x0, y0, x1, y1, 3.0f, WHEEL_RULE);
	}
	canvas.Arc(0.0f, 0.0f, d.CentreR, d.CentreR, 180.0f, 180.0f, 3.0f, WHEEL_RULE);
	if (_WheelGeom.Inner > 0 && _WheelGeom.Inner < wedges) {
		canvas.Arc(0.0f, 0.0f, d.BandR, d.BandR, 180.0f, 180.0f, 3.0f, WHEEL_RULE);
	}
	canvas.Arc(0.0f, 0.0f, d.OuterR, d.OuterR, 180.0f, 180.0f, WHEEL_OUTLINE, Accent_Line());

	// The chips.
	int const chip_alpha = opaque ? 255 : 230;
	for (int chip = 0; chip < _WheelGeom.ChipCount; chip++) {
		WheelChipType const & def = give ? _GiveChips[chip] : (chat ? _ChatChips[chip] : _TauntChips[chip]);
		bool const hot = pointed.Kind == RadialMenu::TARGET_CHIP && pointed.Wedge == chip;
		bool on = false;
		char const * text = def.Text;
		if (give) {
			on = false;
		} else if (!chat) {
			on = Taunt_Is_Muted();
			text = on ? "OTHERS: MUTED" : "OTHERS: HEARD";
		} else if (chip == CHIP_ALLIES || chip == CHIP_ALL) {
			on = (Reply_To_Allies() == (chip == CHIP_ALLIES));
		}
		canvas.Fill(def.X, def.Y, def.W, def.H, on ? accent : SHELL_PANEL2, on ? 255 : chip_alpha);
		canvas.Frame(def.X, def.Y, def.W, def.H, hot ? 4.0f : 2.0f, hot ? SHELL_WHITE : WHEEL_RULE);
		Wheel_Text(canvas, def.X + def.W / 2.0f, def.Y + def.H / 2.0f, text, SHELL_FONT_HUD_LABEL, 26.0f, on ? SHELL_BLACK : SHELL_WHITE, false, 0.06f);
	}

	// The words above the chips: whom a reply or a gift goes to, or the pointed taunt in full.
	if (chat) {
		Wheel_Text(canvas, 0.0f, -202.0f, Reply_To_Allies() ? "SAY TO ALLIES" : "SAY TO ALL", SHELL_FONT_HUD_LABEL, 27.0f, Accent_Text(), shadow, 0.06f);
		return;
	}
	int const line = (pointed_wedge >= 0 && pointed_wedge < wedges) ? _WheelLines[(size_t)pointed_wedge] : -1;
	char head[64] = "TAUNT";
	char words[100] = "Pick a line";
	HouseClass const * const to = give ? Give_Receiver() : NULL;
	std::string const play = (to != NULL) ? Computer_Play(to) : std::string();
	if (give) {
		int const sum = (line >= 0) ? TeamFunds::Offer_Sum(line, PlayerPtr->Own_Money()) : 0;
		if (sum > 0) {
			snprintf(head, sizeof(head), "GIVE %s TO", TeamFunds::Sum_Text(sum).c_str());
		} else {
			strcpy(head, line >= 0 ? "NOT ENOUGH CREDITS" : "GIVE CREDITS TO");
		}
		snprintf(words, sizeof(words), "%s", to != NULL ? (char const *)to->IniName : "");
	} else if (line >= 0) {
		char category[32];
		Taunt_Category(line, category, sizeof(category));
		Upper(category);
		snprintf(head, sizeof(head), "%s / %s", Taunt_Local_Is_Nod() ? "CABAL" : "EVA", category);
		Taunt_Text(line, words, sizeof(words));
	} else if (pointed_wedge >= 0) {
		int const pages = RadialMenu::Page_Count((int)_WheelOrder.size());
		strcpy(head, "MORE");
		snprintf(words, sizeof(words), "Page %d of %d", (_WheelPage % pages) + 1, pages);
	} else if (cooling) {
		words[0] = '\0';
	}
	if (cooling) {
		snprintf(head, sizeof(head), "NEXT IN %u S", (wait + 999) / 1000);
	}
	float size = 34.0f;
	std::vector<std::string> wrapped;
	for (;;) {
		wrapped.clear();
		Wrap_Text(canvas, words, SHELL_FONT_BODY_BOLD, size, give ? 340.0f : 430.0f, wrapped);
		if (size <= 24.0f || wrapped.size() <= (give ? 1u : (size > 30.0f ? 2u : 3u))) {
			break;
		}
		size -= 1.0f;
	}
	// A computer ally's level and style take the line under its name.
	if (!play.empty()) {
		float const playsize = Fit_Size(canvas, play.c_str(), SHELL_FONT_HUD_LABEL, 21.0f, 14.0f, 400.0f);
		Wheel_Text(canvas, 0.0f, -94.0f, play.c_str(), SHELL_FONT_HUD_LABEL, playsize, SHELL_WHITE, shadow);
	}
	float y = (play.empty() ? -104.0f : -124.0f) - size * 0.6f - (float)(wrapped.empty() ? 0 : wrapped.size() - 1) * size * 1.2f;
	Wheel_Text(canvas, 0.0f, (words[0] == '\0') ? -140.0f : y - size * 0.6f - 20.0f, head, SHELL_FONT_HUD_LABEL, 25.0f, Accent_Text(), shadow, 0.06f);
	if (words[0] != '\0') {
		for (std::string const & row : wrapped) {
			float x = 0.0f;
			if (to != NULL && &row == &wrapped.front()) {
				// The ally's colour, in a square before the name.
				float const box = size * 0.6f;
				float const wide = canvas.Measure(row.c_str(), SHELL_FONT_BODY_BOLD, size);
				x = box * 0.75f;
				canvas.Fill(x - wide * 0.5f - box * 1.5f, y - box * 0.5f, box, box, Watch_Colour(to));
			}
			Wheel_Text(canvas, x, y, row.c_str(), SHELL_FONT_BODY_BOLD, size, SHELL_WHITE, shadow);
			y += size * 1.2f;
		}
	}
}


/// <summary>
/// Draws a beacon message's glyph (beaconmsg.h) on the canvas, centred on a point; unit is the size of one of the
/// glyph's 20 box units.
/// </summary>
void Wheel_Beacon_Glyph(ShellCanvasClass & canvas, int glyph, float cx, float cy, float unit, float thickness, unsigned rgb)
{
	BeaconMessage::GlyphType const shape = BeaconMessage::Glyph(glyph);
	for (int index = 0; index < shape.Count; index++) {
		BeaconMessage::StrokeType const & stroke = shape.Strokes[index];
		if (stroke.Kind == 'C') {
			canvas.Ellipse_Outline(cx + stroke.A * unit, cy + stroke.B * unit, stroke.C * unit, stroke.C * unit, thickness, rgb);
		} else {
			canvas.Line(cx + stroke.A * unit, cy + stroke.B * unit, cx + stroke.C * unit, cy + stroke.D * unit, thickness, rgb);
		}
	}
}


/// <summary>
/// Paints the beacon's ring around (0, 0) in design units on the alpha popup canvas: ten wedges, each a glyph and a
/// short name, the first centred on the top, around an open middle through which the spot shows. (ax, ay) is the
/// beacon's point relative to the centre when the ring was moved off it (anchored).
/// </summary>
void Wheel_Paint_Beacon(ShellCanvasClass & canvas, RadialMenu::TargetType const & pointed, bool opaque, bool shadow, bool anchored, float ax, float ay, float rise)
{
	RadialMenu::LayoutType const d = RadialMenu::Beacon_Layout(1.0f);
	unsigned const accent = Accent();
	bool const placing = (_WheelKind == RadialMenu::KIND_BEACON_PLACE);
	int const wedges = BeaconMessage::COUNT;
	int const pointed_wedge = (pointed.Kind == RadialMenu::TARGET_WEDGE) ? pointed.Wedge : -1;
	float const label_r = 290.0f - rise;
	static float pts[2 * 200];

	// The leader from the beacon's point to the ring's middle, left out where it would run behind the wedges.
	if (anchored) {
		float const reach = sqrtf(ax * ax + ay * ay);
		if (reach > d.OuterR) {
			canvas.Line(ax, ay, ax / reach * d.OuterR, ay / reach * d.OuterR, 4.0f, accent, 255, true);
		}
		float const inside = std::min(reach, d.CentreR);
		canvas.Line(ax / reach * inside, ay / reach * inside, 0.0f, 0.0f, 4.0f, accent, 255, true);
	}

	RadialMenu::WheelGeomType unit = _WheelGeom;
	unit.Layout = d;
	float const chord = 2.0f * label_r * sinf(RadialMenu::PI_F / wedges) - 12.0f;
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	for (int wedge = 0; wedge < wedges; wedge++) {
		RadialMenu::SectorType const sector = RadialMenu::Wedge_Sector(unit, wedge);
		bool const lit = (wedge == pointed_wedge);
		bool const remove = (wedge == BeaconMessage::REMOVE);
		if (lit || opaque) {
			int const n = RadialMenu::Sector_Points(0.0f, 0.0f, sector.R1, sector.R2, sector.A0, sector.A1, 4.0f, pts, 200);
			// The wedge under the pointer is lit as on the other wheels; Remove stays red.
			if (lit && !remove) {
				if (opaque) canvas.Polygon_Any(pts, n, SHELL_PANEL);
				canvas.Polygon_Any(pts, n, tk.Active, 102);
				canvas.Polyline(pts, n, 3.0f, tk.Lit, 255, true);
			} else {
				canvas.Polygon_Any(pts, n, lit ? SHELL_RED : SHELL_PANEL);
			}
		}
		unsigned const ink = lit ? (remove ? SHELL_BLACK : 0xFFFFFFu) : SHELL_WHITE;
		unsigned const glyph_ink = lit ? (remove ? SHELL_BLACK : tk.Lit) : (remove ? SHELL_RED : accent);
		float x, y;
		RadialMenu::Point_At(0.0f, 0.0f, label_r, RadialMenu::Wedge_Mid(wedge, wedges), x, y);
		if (shadow && !lit) {
			Wheel_Beacon_Glyph(canvas, wedge, x + 2.0f, y - 26.0f, 2.6f, 5.0f, 0x050709);
		}
		Wheel_Beacon_Glyph(canvas, wedge, x, y - 28.0f, 2.6f, 5.0f, glyph_ink);
		char const * const name = (remove && placing) ? "Cancel" : BeaconMessage::Message(wedge).Tag;
		float const size = Fit_Size(canvas, name, SHELL_FONT_BODY_BOLD, 33.0f, 20.0f, chord);
		Wheel_Text(canvas, x, y + 26.0f, name, SHELL_FONT_BODY_BOLD, size, ink, shadow && !lit);
	}
	for (int wedge = 0; wedge < wedges; wedge++) {
		RadialMenu::SectorType const sector = RadialMenu::Wedge_Sector(unit, wedge);
		float x0, y0, x1, y1;
		RadialMenu::Point_At(0.0f, 0.0f, sector.R1, sector.A0, x0, y0);
		RadialMenu::Point_At(0.0f, 0.0f, sector.R2, sector.A0, x1, y1);
		canvas.Line(x0, y0, x1, y1, 3.0f, WHEEL_RULE);
	}
	bool const centre_lit = pointed.Kind == RadialMenu::TARGET_CENTRE;
	for (int t = 0; t < 36; t++) {
		canvas.Arc(0.0f, 0.0f, d.OuterR + 4.0f, d.OuterR + 4.0f, (float)t * 10.0f, 5.0f, 2.0f, tk.Edge, 185);
	}
	canvas.Ellipse_Outline(0.0f, 0.0f, d.OuterR, d.OuterR, WHEEL_OUTLINE, Accent_Line());
	canvas.Ellipse_Outline(0.0f, 0.0f, d.CentreR, d.CentreR, 3.0f, centre_lit ? SHELL_WHITE : Accent_Line());

	// What letting go or clicking in the middle does, on a chip of its own: the middle has no plate.
	float const keep_w = placing ? 148.0f : 100.0f;
	canvas.Fill(-keep_w / 2.0f, 74.0f, keep_w, 44.0f, SHELL_PANEL2, 230);
	canvas.Frame(-keep_w / 2.0f, 74.0f, keep_w, 44.0f, centre_lit ? 4.0f : 2.0f, centre_lit ? SHELL_WHITE : WHEEL_RULE);
	Wheel_Text(canvas, 0.0f, 96.0f, placing ? "No label" : "Keep", SHELL_FONT_BODY_BOLD, 29.0f, SHELL_WHITE, false);

	if (placing) {
		canvas.Line(ax - 22.0f, ay, ax + 22.0f, ay, 5.0f, SHELL_WHITE);
		canvas.Line(ax, ay - 22.0f, ax, ay + 22.0f, 5.0f, SHELL_WHITE);
	}
}

/// <summary>
/// Keeps the open wheel: closes it when it may not stay, and otherwise draws it on a popup plate of its shape (one that
/// honours the popup background setting) where it was opened, an arch with its outline carried on along the command
/// bar's top edge and round the button it belongs to. It is drawn again only when what it shows changes.
/// </summary>
void Update_Wheel(void)
{
	_WheelView.Width = 0;
	_WheelView.Height = 0;
	_WheelView.PlateRadius = 0.0f;
	_WheelView.EdgeCount = 0;
	if (CompositeSurface != NULL && _IsLaidOut) {
		_WheelGadget.X = 0;
		_WheelGadget.Y = 0;
		_WheelGadget.Width = CompositeSurface->Get_Width();
		_WheelGadget.Height = CompositeSurface->Get_Height();
	} else {
		_WheelGadget.Width = 0;
		_WheelGadget.Height = 0;
	}
	if (!_Gesture.Is_Open()) {
		_WheelKey = 0;
		return;
	}
	if (!Wheel_May_Stay()) {
		Wheel_Close_Now("closing condition");
		return;
	}
	Map.Override_Mouse_Shape(MOUSE_NORMAL, false);

	RadialMenu::LayoutType const & layout = _WheelGeom.Layout;
	RadialMenu::BoxType const plate = RadialMenu::Plate_Box(layout, _WheelGeom.CX, _WheelGeom.CY, _WheelGeom.Arch);
	float left = plate.X;
	float top = plate.Y;
	float right = plate.X + plate.W;
	float bottom = plate.Y + plate.H;
	// A beacon wheel shifted off its point is tied to it by a dashed line; a PLACE wheel marks the point with a cross.
	Point2D anchor(0, 0);
	bool const anchored = Wheel_Is_Beacon() && Beacon_Wheel_Anchor(_WheelBeacon, anchor)
		&& (fabsf(anchor.X - _WheelGeom.CX) > 1.0f || fabsf(anchor.Y - _WheelGeom.CY) > 1.0f);
	if (anchored) {
		float const reach = 28.0f * _Scale;
		left = std::min(left, anchor.X - reach);
		top = std::min(top, anchor.Y - reach);
		right = std::max(right, anchor.X + reach);
		bottom = std::max(bottom, anchor.Y + reach);
	}
	int const boxx = (int)floorf(left) - 2;
	int const boxy = (int)floorf(top) - 2;
	int const width = (int)ceilf(right) + 2 - boxx;
	int const height = (int)ceilf(bottom) + (_WheelGeom.Arch ? 0 : 2) - boxy;		// The arch ends where the bar begins.
	if (!Ready_Overlay(_WheelView, width, height) || !Popup_Ready(width, height)) {
		return;
	}
	if (_WheelView.Image != _WheelImage) {
		_WheelImage = _WheelView.Image;
		_WheelKey = 0;
	}

	bool const opaque = AccessOptions.HudPopupBackground >= 100;
	bool const shadow = AccessOptions.HudPopupBackground < 50;
	unsigned const wait = (_WheelKind == RadialMenu::KIND_TAUNT) ? Taunt_Cooldown_Ms() : 0u;
	if (_WheelKind == RadialMenu::KIND_GIVE) {
		Give_Refresh_Choices();
	}
	bool const muted = Taunt_Is_Muted();
	Point2D const at = Wheel_Pointer();
	RadialMenu::TargetType const pointed = _Gesture.Pointed(_WheelGeom, (float)at.X, (float)at.Y);

	unsigned const now = timeGetTime();
	int const rise = _WheelRise.Pixels(now, 12.0f * _Scale, Hud_Instant());
	unsigned long long key = 1469598103934665603ULL;
	key = Hash_Add(key, (unsigned)rise);
	key = Hash_Add(key, (unsigned)_WheelKind);
	key = Hash_Add(key, _Gesture.Phase == RadialMenu::PHASE_OPEN ? 1u : 0u);
	key = Hash_Add(key, (unsigned)pointed.Kind * 4096u + (unsigned)(pointed.Wedge + 1));
	key = Hash_Add(key, (unsigned)_WheelPage);
	key = Hash_Add(key, (wait + 999) / 1000);
	key = Hash_Add(key, muted ? 1u : 0u);
	key = Hash_Add(key, (_WheelKind == RadialMenu::KIND_CHAT && Reply_To_Allies()) ? 1u : 0u);
	key = Hash_Add(key, (unsigned)AccessOptions.HudPopupBackground);
	key = Hash_Add(key, Accent());
	key = Hash_Add(key, (unsigned long long)(_Scale * 10000.0f));
	key = Hash_Add(key, (unsigned)(boxx * 65536 + boxy));
	key = Hash_Add(key, (unsigned)(width * 65536 + height));
	key = Hash_Add(key, Player_Is_Nod() ? 1u : 0u);
	key = Hash_Add(key, Taunt_Local_Is_Nod() ? 1u : 0u);
	key = Hash_Add(key, (unsigned)_WheelOrder.size());
	if (_WheelKind == RadialMenu::KIND_GIVE) {
		key = Hash_Add(key, (unsigned)_GiveTo);
		key = Hash_Add(key, (unsigned)PlayerPtr->Own_Money());
	}
	if (Wheel_Is_Beacon()) {
		key = Hash_Add(key, anchored ? (unsigned)(anchor.X * 65536 + anchor.Y) : 0xFFFFFFFFu);
		key = Hash_Add(key, (unsigned)(_WheelBeacon.Slot + 1));
		key = Hash_Text(key, _WheelBeacon.Label ? Beacon_Wheel_Label(_WheelBeacon.Slot) : "");
	}
	if (key != _WheelKey) {
		_WheelKey = key;
		ShellCanvasClass & canvas = *_PopupCanvas;
		canvas.Clear_Transparent();
		float const ox = _WheelGeom.CX - boxx;
		float const oy = _WheelGeom.CY - boxy;
		canvas.Set_Transform(_Scale, ox, oy);
		canvas.Set_Clip(-ox / _Scale, -oy / _Scale, width / _Scale, height / _Scale);
		if (Wheel_Is_Beacon()) {
			Wheel_Paint_Beacon(canvas, pointed, opaque, shadow, anchored, anchored ? (anchor.X - _WheelGeom.CX) / _Scale : 0.0f,
				anchored ? (anchor.Y - _WheelGeom.CY) / _Scale : 0.0f, rise / _Scale);
		} else {
			Wheel_Paint_Arch(canvas, pointed, opaque, shadow, wait, rise / _Scale);
		}
		canvas.Clear_Clip();
		canvas.Sync();
		Copy_Alpha_Keyed_Canvas(canvas, width, height, *_WheelView.Image, opaque ? 100 : AccessOptions.HudPopupBackground);
	}

	_WheelView.X = boxx;
	_WheelView.Y = boxy;
	_WheelView.Width = width;
	_WheelView.Height = height;
	_WheelView.UsePopupPlate = true;
	_WheelView.PlateX = _WheelGeom.CX - boxx;
	_WheelView.PlateY = _WheelGeom.CY - boxy;
	_WheelView.PlateRadius = RadialMenu::Plate_Radius(layout);
	_WheelView.PlateHole = _WheelGeom.Arch ? 0.0f : layout.CentreR;
	_WheelView.PlateHalf = _WheelGeom.Arch;
	if (_WheelGeom.Arch && _BarGadget.Width > 0) {
		unsigned const accent = HudSkin::Map(_PopupCanvas->Get_Skin(), Accent_Line());
		int const line = std::max(2, (int)(WHEEL_OUTLINE * _Scale + 0.5f));
		int const bar = (int)_WheelGeom.CY;
		RadialMenu::BoxType const & button = _WheelGeom.Origin;
		_WheelView.EdgeColor = DSurface::Build_Hicolor_Pixel((accent >> 16) & 0xFF, (accent >> 8) & 0xFF, accent & 0xFF);
		if (button.W > 0.0f) {
			int const x0 = (int)button.X;
			int const x1 = (int)(button.X + button.W);
			int const y1 = (int)(button.Y + button.H);
			_WheelView.Edges[0] = Rect(_BarGadget.X, bar, x0 - _BarGadget.X, line);
			_WheelView.Edges[1] = Rect(x1, bar, _BarGadget.X + _BarGadget.Width - x1, line);
			_WheelView.Edges[2] = Rect(x0, bar, line, y1 - bar);
			_WheelView.Edges[3] = Rect(x1 - line, bar, line, y1 - bar);
			_WheelView.Edges[4] = Rect(x0, y1 - line, x1 - x0, line);
			_WheelView.EdgeCount = 5;
		} else {
			_WheelView.Edges[0] = Rect(_BarGadget.X, bar, _BarGadget.Width, line);
			_WheelView.EdgeCount = 1;
		}
	}
	_WheelView.IsArmed = true;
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
		if (Options.IsDiegeticUiAudio && Spatial.Available()) {
			Shell_Play_Sound(SHELL_SFX_ALERT);
		} else {
			Sound_Effect(notify != VOC_NONE ? notify : Rule->GenericClick, 0.5f);
		}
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
		_Over->Text(tx, 16.0f, "ACHIEVEMENT UNLOCKED", SHELL_FONT_HUD_LABEL, 20.0f, metal, SHELL_ALIGN_LEFT, 0.14f);
		if (waiting > 0) {
			char more[16];
			sprintf(more, "+%d", waiting);
			_Over->Text(boxw - 24.0f, 16.0f, more, SHELL_FONT_HUD_LABEL, 20.0f, SHELL_MUTED, SHELL_ALIGN_RIGHT, 0.1f);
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
	// The super weapon cards stand at the left edge, the selection command panel, passenger roster and squad strip above the bar.
	for (HudClickClass const * gadget : {&_SuperGadget, &_CmdGadget, &_RosterGadget, &_SquadGadget}) {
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
	if (_CmdGadget.Width > 0 && _CmdGadget.X < x + _SayBlock.Width && _CmdGadget.X + _CmdGadget.Width > x && _CmdGadget.Y < y + _SayBlock.Height && _CmdGadget.Y + _CmdGadget.Height > y) {
		y = _CmdGadget.Y - _SayBlock.Height - (int)(8.0f * _Scale);
	}
	if (_RosterGadget.Width > 0 && _RosterGadget.X < x + _SayBlock.Width && _RosterGadget.X + _RosterGadget.Width > x && _RosterGadget.Y < y + _SayBlock.Height && _RosterGadget.Y + _RosterGadget.Height > y) {
		y = _RosterGadget.Y - _SayBlock.Height - (int)(8.0f * _Scale);
	}
	if (_SquadGadget.Width > 0 && _SquadGadget.X < x + _SayBlock.Width && _SquadGadget.X + _SquadGadget.Width > x && _SquadGadget.Y < y + _SayBlock.Height && _SquadGadget.Y + _SquadGadget.Height > y) {
		y = _SquadGadget.Y - _SayBlock.Height - (int)(8.0f * _Scale);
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
	if (!Options.ToolTips || Hud_Wheel_Is_Open() || _LogIsOn || _BayIsOpen || _ScoreIsOn || _TxIsModal) {
		_TipKey = 0;
		return;
	}
	std::string title;
	std::string key;
	std::string stats;
	std::string body;

	// With nothing under the mouse, a carried pavement brush or levelling building explains itself here.
	bool const explainer = _Hover < 0 && GameActive && !Debug_Map
		&& (PavePlan::Explainer(title, stats, body) || BuildLevelPlan::Explainer(title, stats, body));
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
	if (_Over == nullptr) {
		_Over = new ShellCanvasClass;
	}
	_Over->Set_Skin(Hud_Skin());
	if (!_Over->Resize(std::max(_Over->Get_Width(), (int)ceilf(460.0f * _Scale)), std::max(_Over->Get_Height(), 1))) {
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
			if (!line.empty() && _Over->Measure(trial.c_str(), SHELL_FONT_HUD_BODY, 23.0f) > room) {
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

	std::vector<std::string> stat_lines;
	{
		size_t st_at = 0;
		while (!stats.empty() && st_at <= stats.size()) {
			size_t nl = stats.find('\n', st_at);
			std::string sl = stats.substr(st_at, nl == std::string::npos ? std::string::npos : nl - st_at);
			if (!sl.empty()) stat_lines.push_back(std::move(sl));
			if (nl == std::string::npos) break;
			st_at = nl + 1;
		}
	}
	for (std::string const & sl : stat_lines) {
		float const need = _Over->Measure(sl.c_str(), SHELL_FONT_HUD_LABEL, 22.0f) + pad * 2.0f + 8.0f;
		if (need > boxw) boxw = std::min(680.0f, need);
	}
	float const headh = 60.0f;
	float boxh = headh + (stat_lines.empty() ? 0.0f : (stat_lines.size() * 30.0f + 14.0f)) + ((_TipPlus > 0 || _TipMinus > 0) ? 44.0f : 0.0f) + lines.size() * 34.0f + ((stat_lines.empty() && lines.empty()) ? 0.0f : 28.0f);
	float const maxh = std::max(360.0f, (CompositeSurface != NULL ? CompositeSurface->Get_Height() : _Height) / _Scale - 320.0f);
	boxh = std::min(boxh, maxh);
	int width = (int)ceilf(boxw * _Scale);
	int height = (int)ceilf(boxh * _Scale);
	if (!Ready_Overlay(_TipGadget, width, height)) {
		return;
	}

	unsigned long long hash = 1469598103934665603ULL;
	hash = Hash_Add(hash, (unsigned)_Hover);
	if (_Over->Measure(title.c_str(), SHELL_FONT_HUD_LABEL, 28.0f) > boxw - pad * 2.0f - 120.0f) {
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
		FieldHudTokens const & ttk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
		_TipKey = hash;
		_Over->Sync();
		_Over->Clear(0x0B1012u);
		_Over->Set_Transform(_Scale, 0.0f, 0.0f);
		_Over->Set_Clip(0.0f, 0.0f, boxw, boxh);
		// Dark FieldHUD tooltip plate (--seat, 3u top --lit bar, Barlow Semi Condensed SemiBold title, Barlow Medium body).
		_Over->Fill(0.0f, 0.0f, boxw, boxh, 0x0B1012u, 255);
		_Over->Fill(0.0f, 0.0f, boxw, headh, ttk.InstTop, 210);
		_Over->Fill(0.0f, 0.0f, boxw, 3.0f, ttk.Lit);
		_Over->Frame(0.0f, 0.0f, boxw, boxh, 1.5f, ttk.Edge, 190);
		float keywidth = 0.0f;
		if (!key.empty()) {
			keywidth = _Over->Measure(key.c_str(), SHELL_FONT_HUD_NUM, 22.0f) + 24.0f;
			_Over->Fill(boxw - pad - keywidth, 13.0f, keywidth, 34.0f, 0x050708u, 220);
			_Over->Frame(boxw - pad - keywidth, 13.0f, keywidth, 34.0f, 1.5f, ttk.Edge);
			_Over->Text(boxw - pad - keywidth / 2.0f, 16.0f, key.c_str(), SHELL_FONT_HUD_NUM, 22.0f, ttk.Accent, SHELL_ALIGN_CENTER);
			keywidth += 14.0f;
		}
		float titlewidth = boxw - pad * 2.0f - keywidth;
		float size = Fit_Size(*_Over, title.c_str(), SHELL_FONT_HUD_LABEL, 28.0f, 18.0f, titlewidth);
		if (_Over->Measure(title.c_str(), SHELL_FONT_HUD_LABEL, size) <= titlewidth) {
			_Over->Text(pad, (headh - size * 1.25f) / 2.0f + 1.0f, title.c_str(), SHELL_FONT_HUD_LABEL, size, 0xF3F5EDu);
		} else {
			Scroll_Text(*_Over, pad, (headh - size * 1.25f) / 2.0f + 1.0f, titlewidth, size * 1.5f, title.c_str(), SHELL_FONT_HUD_LABEL, size, 0xF3F5EDu, 0.0f, 0.0f, boxw, boxh);
		}
		float y = headh + 12.0f;
		if (!stat_lines.empty()) {
			for (std::string const & sl : stat_lines) {
				float statsize = Fit_Size(*_Over, sl.c_str(), SHELL_FONT_HUD_LABEL, 22.0f, 16.0f, boxw - pad * 2.0f);
				_Over->Text(pad, y, sl.c_str(), SHELL_FONT_HUD_LABEL, statsize, ttk.Accent);
				y += 30.0f;
			}
			y += 10.0f;
		}
		if (_TipPlus > 0 || _TipMinus > 0) {
			Draw_Power_Figure(*_Over, pad, y, _TipPlus, _TipMinus, 24.0f, 0x71F473u, 0xFF6553u);
			y += 40.0f;
		}
		for (std::string const & line : lines) {
			_Over->Text(pad, y, line.c_str(), SHELL_FONT_HUD_BODY, 23.0f, ttk.Dim);
			y += 32.0f;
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
	} else if (_Hover >= PIECE_COUNT + HUD_EDIT_HIT) {
		// A tooltip of the map editor's bar sits below it.
		LivePlay::Box const button = LivePlay::Bar_Bounds(LivePlay::Action(_Hover - PIECE_COUNT - HUD_EDIT_HIT));
		x = std::clamp(button.X + (button.W - width) / 2, 0, std::max(0, CompositeSurface != NULL ? CompositeSurface->Get_Width() - width : 0));
		y = Below_Editor_Bar(0);
	} else if (_Hover >= PIECE_COUNT + HUD_SQUAD_HIT) {
		// A #squad tile's tooltip sits directly above the squad strip.
		int over = _Hover - PIECE_COUNT - HUD_SQUAD_HIT;
		if (over < 0 || over >= _SquadShownCount) {
			return;
		}
		x = std::clamp(_SquadRects[over].X, 0, std::max(0, CompositeSurface != NULL ? CompositeSurface->Get_Width() - width : 0));
		y = std::max(Tactical_Screen_Rect().Y, _SquadGadget.Y - height - (int)(10.0f * _Scale));
	} else if (_Hover >= PIECE_COUNT + HUD_ROSTER_HIT) {
		// A passenger roster card's tooltip sits directly above the roster strip.
		int over = _Hover - PIECE_COUNT - HUD_ROSTER_HIT;
		if (over < 0 || over >= _RosterShownCount) {
			return;
		}
		x = std::clamp(_RosterRects[over].X, 0, std::max(0, CompositeSurface != NULL ? CompositeSurface->Get_Width() - width : 0));
		y = std::max(Tactical_Screen_Rect().Y, _RosterGadget.Y - height - (int)(10.0f * _Scale));
	} else if (_Hover >= PIECE_COUNT + HUD_SUPER_HIT) {
		// A superweapon card's tooltip sits beside the card.
		int over = _Hover - PIECE_COUNT - HUD_SUPER_HIT;
		if (over < 0 || over >= _SuperCount) {
			return;
		}
		x = _SuperRects[over].X + _SuperRects[over].Width + (int)(12.0f * _Scale);
		y = std::clamp(_SuperRects[over].Y, 0, std::max(0, _BarGadget.Y - height - (int)(12.0f * _Scale)));
	} else if (_Hover >= PIECE_COUNT) {
		// A bar button's tooltip sits above the bar.
		int over = _Hover - PIECE_COUNT;
		HudPieceStruct const & p = (over >= BAR_EDITOR_OPT_BASE && over < BAR_EDITOR_OPT_BASE + _EditorOptCount)
			? _EditorOptPieces[over - BAR_EDITOR_OPT_BASE]
			: ((over >= HUD_OBSERVER_BAR && over < HUD_OBSERVER_BAR + OBS_COUNT)
				? _ObserverButtons[over - HUD_OBSERVER_BAR]
				: ((over >= BAR_COUNT && over < BAR_COUNT + HUD_TEAMS) ? _TeamPieces[over - BAR_COUNT] : _BarPieces[std::min(over, (int)BAR_COUNT - 1)]));
		Rect anchor = Piece_Rect(p);
		x = std::clamp(anchor.X, 0, std::max(0, CompositeSurface != NULL ? CompositeSurface->Get_Width() - width : 0));
		y = _BarGadget.Y - height - (int)(12.0f * _Scale);
	} else {
		Rect anchor = Piece_Rect(_Pieces[_Hover]);
		x = SidebarRect.X - width - (int)(24.0f * _Scale);
		int const beside = (_Hover == PIECE_HOUSELIST || _Hover == PIECE_ACTIVITY) ? (int)(Observer_Row_Y(_Hover, _HoverPart) * _Scale) : anchor.Y;
		y = std::clamp(beside, 0, std::max(0, _Height - height));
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
	return((Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH) && (Spawner_Benchmark_Frames() <= 0 || Viewdiag_Tx_Test()));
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
		int const max_zoom = std::clamp((int)std::lround(4.0f * _Scale), 1, 8);		// 2x at 1920x1080, 4x at 3840x2160.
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
	/*
	**	The window is never narrower than its header and buttons need (TX_MIN_DESIGN_WIDTH), however
	**	small the picture; a narrower picture sits centred in it.
	*/
	int const inner = std::max(dispw, std::min((int)(TX_MIN_DESIGN_WIDTH * _Scale), CompositeSurface->Get_Width()) - pad * 2);
	int const picx = pad + (inner - dispw) / 2;
	int width = inner + pad * 2;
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
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	float dw = width / _Scale;
	float dh = height / _Scale;
	float headh = head / _Scale;
	_Over->Set_Transform(_Scale, 0.0f, 0.0f);
	_Over->Set_Clip(0.0f, 0.0f, dw, dh);
	Draw_Instrument_Well(*_Over, tk, 0.0f, 0.0f, dw, dh);
	Draw_Instrument_Well(*_Over, tk, 0.0f, 0.0f, dw, headh);
	char const * voice = nod ? "CABAL" : "EVA";
	float voicew = _Over->Measure(voice, SHELL_FONT_DISPLAY, 30.0f, 0.1f) + 40.0f;
	if (voicew + 60.0f < dw) {
		_Over->Fill(voicew, 10.0f, 1.5f, headh - 20.0f, 0xFFFFFFu, 26);
		_Over->Text(voicew / 2.0f, (headh - 40.0f) / 2.0f, voice, SHELL_FONT_DISPLAY, 30.0f, tk.Accent, SHELL_ALIGN_CENTER, 0.1f);
	} else {
		voicew = 0.0f;
	}
	char const * hint = "ESC TO SKIP";
	float hintw = _Over->Measure(hint, SHELL_FONT_HUD_LABEL, 20.0f, 0.1f);
	float room = dw - voicew - 40.0f;
	char const * title = "INCOMING TRANSMISSION";
	float titlesize = Fit_Size(*_Over, title, SHELL_FONT_HUD_LABEL, 28.0f, 12.0f, room, 0.16f);
	float titlew = _Over->Measure(title, SHELL_FONT_HUD_LABEL, titlesize, 0.16f);
	if (titlew <= room) {
		_Over->Text(voicew + 20.0f, (headh - titlesize * 1.35f) / 2.0f, title, SHELL_FONT_HUD_LABEL, titlesize, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.16f);
	}
	if (titlew + hintw + 60.0f <= room) {
		_Over->Text(dw - 20.0f, (headh - 27.0f) / 2.0f, hint, SHELL_FONT_HUD_LABEL, 20.0f, tk.Dim, SHELL_ALIGN_RIGHT, 0.1f);
	}
	_Over->Fill(picx / _Scale, headh, dispw / _Scale, disph / _Scale, SHELL_BLACK);
	_Over->Frame(0.0f, 0.0f, dw, dh, 2.0f, tk.Edge);
	_Over->Clear_Clip();
	_Over->Sync();
	Copy_Canvas(*_Over, 0, 0, width, height, *_TxGadget.Image, 0, 0);

	_TxZoom = zoom;
	_TxSrcWidth = moview;
	_TxSrcHeight = movieh;
	_TxMovieRect = Rect(picx, head, dispw, disph);
	_TxCapRect = cap > 0 ? Rect(pad, head + disph, inner, cap) : Rect(0, 0, 0, 0);
	_TxCapFollow.Reset();
	_TxCapBlock = CaptionBlockType();
	_TxBarRect = Rect(pad, head + disph + cap + (foot - barh) / 2, inner, barh);
	_TxGadget.Image->Fill_Rect(_TxMovieRect, 0x0020);
	_TxGadget.Image->Fill_Rect(_TxBarRect, DSurface::Build_Hicolor_Pixel(0x2A, 0x2E, 0x34));
	Rect const & field = Tactical_Screen_Rect();
	int const gap = std::max(4, (int)std::lround(24.0f * _Scale));
	int const right = std::min(field.X + field.Width, CompositeSurface->Get_Width());
	int bottom = std::min(field.Y + field.Height, CompositeSurface->Get_Height());
	if (_BarGadget.Width > 0) bottom = std::min(bottom, _BarGadget.Y);
	_TxGadget.X = std::max(0, right - width - gap);
	_TxGadget.Y = std::max(0, std::min(field.Y + gap, bottom - height - gap));
	_TxGadget.Width = width;
	_TxGadget.Height = height;
	_TxWindow = Rect(_TxGadget.X, _TxGadget.Y, width, height);
	_TxRowRect = Rect(pad, head + disph + cap + foot, inner, std::max(0, row - pad / 2));
	Viewdiag_Tx_Dressed(width, height, dispw, disph, zoom, titlew <= room, titlew + hintw + 60.0f <= room);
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

	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
	float dw = width / _Scale;
	float dh = height / _Scale;
	// The row shows its own part of the window's ground.
	_Over->Set_Transform(_Scale, (float)-_TxRowRect.X, (float)-_TxRowRect.Y);
	_Over->Set_Clip(_TxRowRect.X / _Scale, _TxRowRect.Y / _Scale, dw, dh);
	Draw_Instrument_Well(*_Over, tk, 0.0f, 0.0f, _TxWindow.Width / _Scale, _TxWindow.Height / _Scale);
	_Over->Set_Transform(_Scale, 0.0f, 0.0f);
	_Over->Set_Clip(0.0f, 0.0f, dw, dh);
	_TxButton[0] = Rect(0, 0, 0, 0);
	_TxButton[1] = Rect(0, 0, 0, 0);
	if (show) {
		float const gap = 16.0f;
		float buttonw = std::min(320.0f, (dw - gap) / 2.0f);
		float buttonh = dh - 8.0f;
		float top = 4.0f;
		char const * const labels[2] = {"REPLAY  [R]", "RESUME  [ENTER]"};
		for (int index = 0; index < 2; index++) {
			float x = dw - buttonw * (2 - index) - gap * (1 - index);
			bool primary = (index == 1);
			bool lit = (hover == index);
			unsigned ink = SHELL_WHITE;
			if (primary && lit) {
				// The holotable's hovered call to action (Shell_Focus style A): accent bar along the bottom.
				ink = Shell_Focus(*_Over, x, top, buttonw, buttonh, Hud_Focus_Palette(), true).Ink;
			} else if (primary) {
				_Over->Fill(x, top, buttonw, buttonh, tk.Accent);
				ink = SHELL_BLACK;
			} else {
				Draw_Instrument_Well(*_Over, tk, x, top, buttonw, buttonh);
				_Over->Frame(x, top, buttonw, buttonh, 1.5f, lit ? tk.Lit : tk.Edge);
			}
			float size = Fit_Size(*_Over, labels[index], SHELL_FONT_HUD_LABEL, 26.0f, 10.0f, buttonw - 24.0f, 0.1f);
			_Over->Text(x + buttonw / 2.0f, top + (buttonh - size * 1.35f) / 2.0f, labels[index], SHELL_FONT_HUD_LABEL, size, ink, SHELL_ALIGN_CENTER, 0.1f);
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
/// as row-wise premultiplied-alpha RGBA prefix sums (with optional house-colour tint) for
/// artifact-free 2D area-filtered horizontal spin in the end-of-transmission PiP window.
/// </summary>
void Tx_Load_End_Logo(void)
{
	bool const obs = Observer_View_Spectating() || (PlayerPtr != NULL && PlayerPtr->IsObserver);
	int const side = obs ? 2 : (Player_Is_Nod() ? 1 : 0);
	uint32_t const tint = Logo_Tint(PlayerPtr);
	if (_TxLogo.Side == side && _TxLogo.Tint == tint && (side == 2 || !_TxLogo.Prefix.empty())) {
		return;
	}
	_TxLogo.Side = side;
	_TxLogo.Tint = tint;
	_TxLogo.Width = 0;
	_TxLogo.Height = 0;
	_TxLogo.Prefix.clear();
	if (side == 2) {
		return;
	}

	std::vector<uint32_t> pixels;
	if (!Shell_Load_Image_ARGB(side ? "NOD.PNG" : "GDI.PNG", 256, _TxLogo.Width, _TxLogo.Height, pixels, tint)) {
		return;
	}
	int const w = _TxLogo.Width;
	int const h = _TxLogo.Height;
	size_t const stride = (size_t)(w + 1) * 4u;
	_TxLogo.Prefix.assign((size_t)h * stride, 0.0f);
	for (int y = 0; y < h; y++) {
		uint32_t const * src = pixels.data() + (size_t)y * (size_t)w;
		float * dst = _TxLogo.Prefix.data() + (size_t)y * stride;
		float sr = 0.0f, sg = 0.0f, sb = 0.0f, sa = 0.0f;
		for (int x = 0; x < w; x++) {
			uint32_t const px = src[x];
			float const a = (float)((px >> 24) & 0xFFu) * (1.0f / 255.0f);
			sr += (float)((px >> 16) & 0xFFu) * a;
			sg += (float)((px >> 8) & 0xFFu) * a;
			sb += (float)(px & 0xFFu) * a;
			sa += a;
			size_t const o = (size_t)(x + 1) * 4u;
			dst[o + 0] = sr;
			dst[o + 1] = sg;
			dst[o + 2] = sb;
			dst[o + 3] = sa;
		}
	}
}


/// <summary>
/// The ground of the transmission window's end screen (Tx_Draw_End_Logo), also the radar pane's face while no radar
/// is active (queue/w2/hudrefresh-2530.md H3): a dark CRT ground, a drifting grid, perspective floor and ceiling
/// lines scrolling toward the viewer, a sweep band, the horizon and pulsing corner ticks, all in one colour. Drawn in
/// device pixels into x, y, fw, fh: the caller sets a transform of one unit to the pixel. Seconds drive the motion.
/// Presentation only.
/// </summary>
void Draw_Transmission_Ground(ShellCanvasClass & canvas, float x, float y, float fw, float fh, float, float elapsed_s, unsigned grid_col, bool clip_to_brackets)
{
	canvas.Fill(x, y, fw, fh, 0x050709);
	float const cx = x + fw * 0.5f;
	float const cy = y + fh * 0.5f;
	float const line_w = std::max(1.0f, _Scale * 0.8f);
	float const m = std::max(10.0f, std::min(fw, fh) * 0.04f);
	if (clip_to_brackets) {
		// The grid stays inside the rectangle the corner brackets span (port-6102); the clip is restored below,
		// before the brackets.
		canvas.Set_Clip(x + m, y + m, fw - 2.0f * m, fh - 2.0f * m);
	}
	// Subtle drifting background technical grid.
	float const bg_step = std::max(24.0f, fh / 10.0f);
	float const drift_x = fmodf(elapsed_s * 10.0f, bg_step);
	for (float gx = x + fmodf(fw * 0.5f + drift_x, bg_step); gx < x + fw; gx += bg_step) {
		canvas.Line(gx, y, gx, y + fh, line_w, grid_col, 22);
	}
	for (float gy = y + fmodf(fh * 0.5f, bg_step); gy < y + fh; gy += bg_step) {
		canvas.Line(x, gy, x + fw, gy, line_w, grid_col, 22);
	}

	// Perspective wireframe floor & ceiling planes converging toward center horizon,
	// with horizontal depth lines scrolling smoothly forward.
	int const rays = 12;
	float const ray_shift = sinf(elapsed_s * 0.55f) * 0.025f;
	for (int i = -rays; i <= rays; i++) {
		float const t = (float)i / (float)rays + ray_shift;
		float const far_x = cx + t * fw * 0.22f;
		float const near_x = cx + t * fw * 1.15f;
		canvas.Line(far_x, cy, near_x, y + fh, line_w, grid_col, 68);
		canvas.Line(far_x, cy, near_x, y, line_w, grid_col, 48);
	}
	int const depths = 7;
	float const scroll_phase = fmodf(elapsed_s * 0.65f, 1.0f);
	for (int d = 0; d < depths; d++) {
		float const f = ((float)d + scroll_phase) / (float)depths;
		float const q = f * f;
		float const fade_in = std::min(1.0f, f * 4.0f);
		int const a_floor = (int)((32.0f + 72.0f * f) * fade_in);
		int const a_ceil = (int)((22.0f + 50.0f * f) * fade_in);
		canvas.Line(x, cy + q * (fh * 0.5f), x + fw, cy + q * (fh * 0.5f), line_w, grid_col, a_floor);
		canvas.Line(x, cy - q * (fh * 0.5f), x + fw, cy - q * (fh * 0.5f), line_w, grid_col, a_ceil);
	}
	// Subtle vertical telemetry sweep across the grid behind the steady emblem.
	float const sweep_y = y + fmodf(elapsed_s * fh * 0.22f, fh);
	canvas.Fill(x, sweep_y - 3.0f, fw, 6.0f, grid_col, 16);
	canvas.Line(x, sweep_y, x + fw, sweep_y, std::max(1.0f, line_w), grid_col, 42);

	// Horizon accent line and pulsing corner reticle ticks.
	float const pulse = 0.85f + 0.15f * sinf(elapsed_s * 2.4f);
	canvas.Line(x, cy, x + fw, cy, std::max(1.0f, line_w * 1.4f), grid_col, (int)(118.0f * pulse));
	if (clip_to_brackets) {
		canvas.Set_Clip(x, y, fw, fh);
	}
	float const tick = std::max(16.0f, std::min(fw, fh) * 0.07f);
	float const tw = std::max(1.5f, line_w * 1.6f);
	int const ta = (int)(155.0f * pulse);
	canvas.Line(x + m, y + m, x + m + tick, y + m, tw, grid_col, ta);
	canvas.Line(x + m, y + m, x + m, y + m + tick, tw, grid_col, ta);
	canvas.Line(x + fw - m - tick, y + m, x + fw - m, y + m, tw, grid_col, ta);
	canvas.Line(x + fw - m, y + m, x + fw - m, y + m + tick, tw, grid_col, ta);
	canvas.Line(x + m, y + fh - m, x + m + tick, y + fh - m, tw, grid_col, ta);
	canvas.Line(x + m, y + fh - m - tick, x + m, y + fh - m, tw, grid_col, ta);
	canvas.Line(x + fw - m - tick, y + fh - m, x + fw - m, y + fh - m, tw, grid_col, ta);
	canvas.Line(x + fw - m, y + fh - m - tick, x + fw - m, y + fh - m, tw, grid_col, ta);
}


/// <summary>
/// Draws the end-of-transmission screen into _TxMovieRect on _TxGadget.Image: dark CRT background,
/// animated faction-colored perspective wireframe grid scrolling toward the viewer, the player's
/// faction PNG emblem held steady and crisp with exact area-box filtering, and CRT scanlines when
/// Options.MenuScanlines is enabled.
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
	unsigned const grid_col = Accent_Line();
	float const fw = (float)outw;
	float const fh = (float)outh;
	float const cx = fw * 0.5f;
	float const cy = fh * 0.5f;
	unsigned const elapsed_ms = (now >= _TxEndedAt) ? (now - _TxEndedAt) : 0u;
	float const elapsed_s = (float)elapsed_ms * 0.001f;

	_Over->Set_Transform(1.0f, 0.0f, 0.0f);
	_Over->Set_Clip(0.0f, 0.0f, fw, fh);
	Draw_Transmission_Ground(*_Over, 0.0f, 0.0f, fw, fh, 1.0f, elapsed_s, grid_col);

	// Fallback static vector glyph when the Shell PNG is unavailable (or neutral eye for observers).
	if (_TxLogo.Prefix.empty()) {
		float const sz = std::min(fw, fh) * 0.45f;
		if (Observer_View_Spectating() || (PlayerPtr != NULL && PlayerPtr->IsObserver)) {
			Draw_Glyph(*_Over, GLYPH_EYE, cx - sz * 0.4f, cy - sz * 0.4f, sz * 0.8f, grid_col, 0x050709);
		} else {
			bool const nod = Player_Is_Nod();
			if (!_Over->Draw_Image(nod ? "NOD.PNG" : "GDI.PNG", cx - sz * 0.5f, cy - sz * 0.5f, sz, sz, 255, Logo_Tint(PlayerPtr))) {
				Draw_Glyph(*_Over, nod ? GLYPH_NOD : GLYPH_GDI, cx - sz * 0.4f, cy - sz * 0.4f, sz * 0.8f, grid_col, 0x050709);
			}
		}
	}

	_Over->Clear_Clip();
	_Over->Sync();
	Copy_Canvas(*_Over, 0, 0, outw, outh, *image, _TxMovieRect.X, _TxMovieRect.Y);

	uint8_t * dest = (uint8_t *)image->Lock();
	if (dest != nullptr) {
		int const deststride = image->Stride();
		bool const is565 = Shell_Surface_Is_565();

		// Steady, centered faction PNG with exact premultiplied area-box resampling.
		if (!_TxLogo.Prefix.empty() && _TxLogo.Width > 0 && _TxLogo.Height > 0) {
			int const sw = _TxLogo.Width;
			int const sh = _TxLogo.Height;
			size_t const pstride = (size_t)(sw + 1) * 4u;
			float const * pref = _TxLogo.Prefix.data();

			float draw_w = 0.0f;
			float draw_h = 0.0f;
			End_Logo_Fit(fw, fh, sw, sh, draw_w, draw_h);
			float const half_w = std::max(8.0f, draw_w * 0.5f);
			float const half_h = std::max(8.0f, draw_h * 0.5f);

			float const x_left = cx - half_w;
			float const x_right = cx + half_w;
			float const y_top = cy - half_h;
			float const y_bot = cy + half_h;
			int const px0 = std::clamp((int)floorf(x_left), 0, outw - 1);
			int const px1 = std::clamp((int)ceilf(x_right) - 1, 0, outw - 1);
			int const py0 = std::clamp((int)floorf(y_top), 0, outh - 1);
			int const py1 = std::clamp((int)ceilf(y_bot) - 1, 0, outh - 1);
			float const inv_2hw = 1.0f / (2.0f * half_w);
			float const inv_2hh = 1.0f / (2.0f * half_h);

			auto sample_prefix = [&](int sy, float u, float & r, float & g, float & b, float & a) {
				float const clamped = std::clamp(u, 0.0f, (float)sw);
				int const i = (int)floorf(clamped);
				float const * rowp = pref + (size_t)sy * pstride;
				if (i >= sw) {
					size_t const o = (size_t)sw * 4u;
					r = rowp[o + 0]; g = rowp[o + 1]; b = rowp[o + 2]; a = rowp[o + 3];
					return;
				}
				float const f = clamped - (float)i;
				float const omf = 1.0f - f;
				size_t const o0 = (size_t)i * 4u;
				size_t const o1 = o0 + 4u;
				r = rowp[o0 + 0] * omf + rowp[o1 + 0] * f;
				g = rowp[o0 + 1] * omf + rowp[o1 + 1] * f;
				b = rowp[o0 + 2] * omf + rowp[o1 + 2] * f;
				a = rowp[o0 + 3] * omf + rowp[o1 + 3] * f;
			};

			for (int py = py0; py <= py1; py++) {
				float const oy0 = std::max((float)py, y_top);
				float const oy1 = std::min((float)(py + 1), y_bot);
				float const cov_y = oy1 - oy0;
				if (cov_y <= 0.0f) continue;

				float const v0 = (oy0 - y_top) * inv_2hh * (float)sh;
				float const v1 = (oy1 - y_top) * inv_2hh * (float)sh;
				float const inv_dv = 1.0f / std::max(v1 - v0, 1.0e-6f);
				int const sy0 = std::clamp((int)floorf(v0), 0, sh - 1);
				int const sy1 = std::clamp((int)ceilf(v1) - 1, 0, sh - 1);

				uint16_t * row = (uint16_t *)(dest + (size_t)(_TxMovieRect.Y + py) * deststride) + _TxMovieRect.X;
				for (int px = px0; px <= px1; px++) {
					float const ox0 = std::max((float)px, x_left);
					float const ox1 = std::min((float)(px + 1), x_right);
					float const cov_x = ox1 - ox0;
					if (cov_x <= 0.0f) continue;

					float const u0 = (ox0 - x_left) * inv_2hw * (float)sw;
					float const u1 = (ox1 - x_left) * inv_2hw * (float)sw;
					float const inv_du = 1.0f / std::max(u1 - u0, 1.0e-6f);

					float ar = 0.0f, ag = 0.0f, ab = 0.0f, aa = 0.0f;
					for (int sy = sy0; sy <= sy1; sy++) {
						float const wv = (std::min(v1, (float)(sy + 1)) - std::max(v0, (float)sy)) * inv_dv;
						if (wv <= 0.0f) continue;
						float r0, g0, b0, a0, r1, g1, b1, a1;
						sample_prefix(sy, u0, r0, g0, b0, a0);
						sample_prefix(sy, u1, r1, g1, b1, a1);
						float const k = inv_du * wv;
						ar += (r1 - r0) * k;
						ag += (g1 - g0) * k;
						ab += (b1 - b0) * k;
						aa += (a1 - a0) * k;
					}

					float const cov = cov_x * cov_y;
					float const pa = std::clamp(aa * cov, 0.0f, 1.0f);
					unsigned const a = (unsigned)(pa * 255.0f + 0.5f);
					if (a == 0u) continue;

					unsigned const dp = row[px];
					unsigned dr, dg, db;
					if (is565) {
						dr = (dp >> 11) & 0x1Fu; dg = (dp >> 5) & 0x3Fu; db = dp & 0x1Fu;
						dr = (dr << 3) | (dr >> 2); dg = (dg << 2) | (dg >> 4); db = (db << 3) | (db >> 2);
					} else {
						dr = (dp >> 10) & 0x1Fu; dg = (dp >> 5) & 0x1Fu; db = dp & 0x1Fu;
						dr = (dr << 3) | (dr >> 2); dg = (dg << 3) | (dg >> 2); db = (db << 3) | (db >> 2);
					}
					unsigned const inv_a = 255u - a;
					unsigned const or_ = std::min(255u, (unsigned)std::clamp((int)(ar * cov + 0.5f), 0, 255) + (dr * inv_a) / 255u);
					unsigned const og_ = std::min(255u, (unsigned)std::clamp((int)(ag * cov + 0.5f), 0, 255) + (dg * inv_a) / 255u);
					unsigned const ob_ = std::min(255u, (unsigned)std::clamp((int)(ab * cov + 0.5f), 0, 255) + (db * inv_a) / 255u);
					uint16_t const packed = is565
						? (uint16_t)(((or_ >> 3) << 11) | ((og_ >> 2) << 5) | (ob_ >> 3))
						: (uint16_t)(((or_ >> 3) << 10) | ((og_ >> 3) << 5) | (ob_ >> 3));
					row[px] = packed != 0 ? packed : (uint16_t)0x0020;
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
		unsigned const accent = HudSkin::Map(Hud_Skin(), Accent());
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
		_TxVolume = Audio.Adjust_Volume_All(Announce_Duck_Movie_Percent());
		DebugString("Transmission: the game sound dips to %d%% of %d\n", Announce_Duck_Movie_Percent(), _TxVolume);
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


bool Hud_Wheel_Is_Open(void)
{
	return(_Gesture.Is_Open());
}


void Hud_Wheel_Close(void)
{
	_WheelTicket.Live = false;
	Wheel_Close_Now("backed out");
}


void Hud_Wheel_Focus_Lost(void)
{
	_WheelTicket.Live = false;
	_SuperPressed = -1;
	_CmdPressed = -1;
	if (_Gesture.Is_Open()) {
		_WheelFocusLost = true;
	}
}


bool Hud_Wheel_Takes_Press(Point2D const & screen, bool left)
{
	return(Wheel_Takes_Press(screen, left));
}


int Hud_Wheel_Beacon_Slot(void)
{
	return((_Gesture.Is_Open() && _WheelKind == RadialMenu::KIND_BEACON_LABEL) ? _WheelBeacon.Slot : -1);
}


bool Hud_Wheel_Radar_Press(Cell const & cell, Point2D const & screen)
{
	if (Spawner_Frame_Checksum() || !Hud_Active() || !_IsLaidOut || (Scen != NULL && Scen->IsInputLocked) || SpecialDialog != SDLG_NONE) {
		return(false);
	}
	if (_Gesture.Is_Open() || !Beacon_Is_Placing() || cell == CELL_NONE || Map.PendingObjectPtr != NULL || Map.PendingObject != NULL || Beacon_Chat_Is_Open()) {
		return(false);
	}
	BeaconWheelType beacon{};
	beacon.Label = false;
	beacon.Slot = -1;
	beacon.Where = cell;
	beacon.HasCell = false;
	Wheel_Open_Beacon(beacon, screen);
	return(true);
}


/// <summary>
/// The capture demo ([Benchmark] WheelDemo, viewdiag.cpp) drives the wheels through the functions the mouse and the
/// bar use: a press goes through the gate (Wheel_Takes_Press) and then the gadget's handler (Wheel_Mouse), the
/// Taunts button through the bar's own command. The demo has a pointer of its own and the device is never polled;
/// nothing here touches the real cursor. step counts game frames (below 0 only the cards are set up) from the demo's first frame. A script's name may end
/// in +n: the HUD then shows n support power cards, whatever the house owns.
/// </summary>
void Hud_Wheel_Demo(char const * name, int step)
{
	if (name == NULL || !Hud_Active() || !_IsLaidOut || PlayerPtr == NULL) {
		return;
	}
	std::string text = name;
	size_t const plus = text.find('+');
	if (plus != std::string::npos) {
		_SuperDemo = std::clamp(atoi(text.c_str() + plus + 1), 0, HUD_SUPER_MAX);
		text.resize(plus);
	}
	char const * const script = text.c_str();
	_WheelDemo = true;
	Rect const & area = Tactical_Screen_Rect();
	Point2D const middle(area.X + area.Width / 2, area.Y + area.Height / 2);
	auto press = [](Point2D const & at) {
		_WheelDemoAt = at;
		if (!_Gesture.Is_Open()) {
			Wheel_Takes_Press(at, true);
		}
		Wheel_Mouse(GadgetClass::LEFTPRESS, at);
	};
	auto release = [](Point2D const & at) {
		_WheelDemoAt = at;
		Wheel_Mouse(GadgetClass::LEFTRELEASE, at);
	};
	auto click = [&](Point2D const & at) {
		press(at);
		release(at);
	};
	auto wedge_point = [](int wedge, float fraction) -> Point2D {
		RadialMenu::SectorType const sector = RadialMenu::Wedge_Sector(_WheelGeom, wedge);
		float x, y;
		RadialMenu::Point_At(_WheelGeom.CX, _WheelGeom.CY, sector.R1 + (sector.R2 - sector.R1) * fraction, (sector.A0 + sector.A1) / 2.0f, x, y);
		return(Point2D((int)floorf(x + 0.5f), (int)floorf(y + 0.5f)));
	};
	auto press_bar = [](int bar) {
		CommandClass const * command = Bar_Command(bar);
		Rect const button = Bar_Button_Rect(bar);
		if (command == NULL || !Bar_Is_Enabled(bar) || button.Width <= 0) {
			DebugString("[WHEELDEMO] bar button %d not available\n", bar);
			return;
		}
		_WheelDemoAt = Point2D(button.X + button.Width / 2, button.Y + button.Height / 2);
		Bar_Run(bar, command, _WheelDemoAt);
	};
	auto taunt_wedge_of_line = [](int line) -> int {
		for (size_t wedge = 0; wedge < _WheelLines.size(); wedge++) {
			if (_WheelLines[wedge] == line) {
				return((int)wedge);
			}
		}
		return(0);
	};

	if (_stricmp(script, "taunt") == 0) {
		// Open from the Taunts button, hold, move to the third slot of the outer row, release: sent.
		if (step == 0) {
			press_bar(BAR_TAUNT);
		} else if (step == 2 && Wheel_Taunt_Is_Open()) {
			_WheelDemoAt = wedge_point(_WheelGeom.Inner + 2, 0.5f);
		} else if (step == 6) {
			release(_WheelDemoAt);
		}
	} else if (_stricmp(script, "give") == 0) {
		// Open the gifts from their button, hold, move to 1,000, release: given. Then click them open again and pick Half.
		if (step == 0) {
			press_bar(BAR_GIVE);
		} else if (step == 2 && Wheel_Give_Is_Open()) {
			_WheelDemoAt = wedge_point(1, 0.5f);
		} else if (step == 10) {
			release(_WheelDemoAt);
		} else if (step == 30) {
			press_bar(BAR_GIVE);
			release(_WheelDemoAt);
		} else if (step == 32 && Wheel_Give_Is_Open() && _WheelGeom.ChipCount > 0) {
			RadialMenu::BoxType const & chip = _WheelGeom.Chips[0];
			click(Point2D((int)(chip.X + chip.W / 2.0f), (int)(chip.Y + chip.H / 2.0f)));
		} else if (step == 34 && Wheel_Give_Is_Open()) {
			_WheelDemoAt = wedge_point(5, 0.5f);
		} else if (step == 44 && Wheel_Give_Is_Open()) {
			click(_WheelDemoAt);
		}
	} else if (_stricmp(script, "pool") == 0) {
		// Spend 1,500 more than the player holds, with and without the rule "Shared credits"; the log shows every purse.
		if (step == 0 || step == 1) {
			if (step == 1) {
				PlayerPtr->Spend_Money(PlayerPtr->Own_Money() + 1500);
			}
			for (int index = 0; index < Houses.Count(); index++) {
				if (Houses[index] != NULL && !Houses[index]->Class->IsMultiplayPassive) {
					DebugString("[POOL] step %d house %d holds %d, can spend %d, ally %d\n", step, index, Houses[index]->Stored_Money(),
						Houses[index]->Available_Money(), TeamFunds::Is_Team(TeamFunds::Pair_Of(PlayerPtr, Houses[index])) ? 1 : 0);
				}
			}
		}
	} else if (_stricmp(script, "chat") == 0) {
		// Open the quick replies from the Chat button, hold, move to Need help, release: said. Then click them open again,
		// switch whom they go to, and pick Yes.
		if (step == 0) {
			press_bar(BAR_CHAT);
		} else if (step == 2 && Wheel_Chat_Is_Open()) {
			_WheelDemoAt = wedge_point(6, 0.5f);
		} else if (step == 6) {
			release(_WheelDemoAt);
		} else if (step == 12) {
			press_bar(BAR_CHAT);
			release(_WheelDemoAt);
		} else if (step == 14 && Wheel_Chat_Is_Open()) {
			RadialMenu::BoxType const & chip = _WheelGeom.Chips[Reply_To_Allies() ? CHIP_ALL : CHIP_ALLIES];
			click(Point2D((int)(chip.X + chip.W / 2.0f), (int)(chip.Y + chip.H / 2.0f)));
		} else if (step == 20 && Wheel_Chat_Is_Open()) {
			click(wedge_point(0, 0.5f));
		}
	} else if (_stricmp(script, "taunt-cool") == 0) {
		// Send one by clicks, open again, point at a line while the cooldown runs, then click it: scolded.
		if (step == 0) {
			press_bar(BAR_TAUNT);
			release(_WheelDemoAt);
		} else if (step == 2 && Wheel_Taunt_Is_Open()) {
			click(wedge_point(taunt_wedge_of_line(0), 0.5f));
		} else if (step == 4) {
			press_bar(BAR_TAUNT);
			release(_WheelDemoAt);
		} else if (step == 5 && Wheel_Taunt_Is_Open()) {
			_WheelDemoAt = wedge_point(taunt_wedge_of_line(2), 0.5f);
		} else if (step == 14 && Wheel_Taunt_Is_Open()) {
			click(_WheelDemoAt);
		}
	} else if (_stricmp(script, "beacon") == 0) {
		// Placement on, press at the middle of the battlefield, hold, move to Defend here, release: placed with it.
		if (step == 0) {
			if (!Beacon_Is_Placing()) {
				Beacon_Toggle_Placement();
			}
			press(middle);
		} else if (step == 2 && _Gesture.Is_Open()) {
			_WheelDemoAt = wedge_point(1, 0.55f);
		} else if (step == 6) {
			release(_WheelDemoAt);
		} else if (step == 8) {
			_WheelDemoAt = Point2D(area.X + area.Width - 40, area.Y + 40);
		}
	} else if (_stricmp(script, "beacon-corner") == 0) {
		// Placement on, press near the battlefield's left edge at half height (the very corner is off the map at the
		// start position and is refused like a placing click there; the wheel is moved in and tied to the point),
		// release without moving: a plain beacon and its LABEL wheel; then a click on Remove.
		int const inset = (int)floorf(60.0f * _Scale + 0.5f);
		Point2D const corner(area.X + inset, area.Y + area.Height / 2);
		if (step == 0) {
			if (!Beacon_Is_Placing()) {
				Beacon_Toggle_Placement();
			}
			press(corner);
		} else if (step == 5) {
			release(corner);
		} else if (step == 7 && _Gesture.Is_Open()) {
			_WheelDemoAt = wedge_point(0, 0.55f);
		} else if (step == 12 && _Gesture.Is_Open()) {
			click(wedge_point(BeaconMessage::REMOVE, 0.55f));
		}
	} else if (_stricmp(script, "beacon-label") == 0) {
		// A click places a plain beacon; its wheel stays open; a click on Attack here labels it.
		if (step == 0) {
			if (!Beacon_Is_Placing()) {
				Beacon_Toggle_Placement();
			}
			click(Point2D(middle.X - area.Width / 5, middle.Y));
		} else if (step == 3 && _Gesture.Is_Open()) {
			_WheelDemoAt = wedge_point(0, 0.55f);
		} else if (step == 6 && _Gesture.Is_Open()) {
			click(_WheelDemoAt);
		} else if (step == 8) {
			_WheelDemoAt = Point2D(area.X + area.Width - 40, area.Y + 40);
		}
	}
}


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


void Hud_Toggle_Super_Timers(void)
{
	_ShowSuperTimers = SuperTimer::Toggle_State(_ShowSuperTimers, Session.Type == GAME_NORMAL);
	_WatchKey = 0;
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


bool Hud_Options_Bounds(Rect & bounds)
{
	if (!_IsLaidOut || !_BarGadget.IsListed) return(false);
	bounds = Bar_Button_Rect(BAR_OPTIONS);
	if (!bounds.Is_Valid()) return(false);
	// The pause menu spans the display, while the command bar lives on CompositeSurface.
	if (!Options.IsSidebarOnRight && SidebarSurface != nullptr) bounds.X += SidebarSurface->Get_Width();
	return(true);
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
	_BannerSince = timeGetTime();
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
	_Canvas->Set_Skin(Hud_Skin());
	if (!_Canvas->Resize(width, height)) {
		return;
	}
	if (CompositeSurface != NULL) {
		if (_Over == nullptr) {
			_Over = new ShellCanvasClass;
		}
		_Over->Set_Skin(Hud_Skin());
		int const ow = std::min(1760, CompositeSurface->Get_Width());
		int const oh = std::min(1440, CompositeSurface->Get_Height());
		_Over->Resize(std::max(_Over->Get_Width(), ow), std::max(_Over->Get_Height(), oh));
	}
	if (width != _Width || height != _Height) {
		_Cameos.clear();
		_CameosByName.clear();
	}
	GpuShell_Clear_Hud_Cameos();
	_SquadKey = 0;
	_Width = width;
	_Height = height;
	_Scale = height / HUD_DESIGN_HEIGHT;

	float const left = 30.0f;					// 18em * 440/268 = 29.6u inside baked side rails.
	float const inner = HUD_DESIGN_WIDTH - 60.0f;	// 380u (232em) opening between rails.
	/*
	**	FieldHUD unified 3-row #funds monitor inside (30..410, 16..141), leaving baked bezel & bumpers intact.
	*/
	_LaidHouseColour = Accent_Is_House();
	_HeadSpectator = (Spectate_Mode() != 0);
	if (_HeadSpectator) {
		Observer_Arrange();
		Set_Piece(PIECE_BRAND, left, 16.0f, 190.0f, 42.0f);
		Set_Piece(PIECE_CLOCK, 220.0f, 16.0f, 190.0f, 42.0f);
		Set_Piece(PIECE_CREDITS, left, 58.0f, inner, 46.0f);
		Set_Piece(PIECE_POWER, left, 104.0f, inner, 37.0f);
	} else {
		Set_Piece(PIECE_BRAND, 0.0f, 0.0f, 0.0f, 0.0f);
		Set_Piece(PIECE_CREDITS, left, 16.0f, inner, 88.0f);	// Row 1 credits/flow (51u) + Row 2 silo bar (37u)
		Set_Piece(PIECE_CLOCK, 270.0f, 16.0f, 140.0f, 51.0f);	// Row 1 right clock toggle
		Set_Piece(PIECE_POWER, left, 104.0f, inner, 37.0f);		// Row 3 power bar (37u)
	}
	// FieldHUD undistorted radar opening (380 x 330) + weather strip directly BELOW the radar bezel.
	Set_Piece(PIECE_RADAR, left, 168.0f, inner, 330.0f);
	Set_Piece(PIECE_RADARHEAD, left, 514.0f, inner, 52.0f);
	float const modew = inner / HUD_MODES;
	float const modeh = 68.0f;
	float const modetop = 578.0f;
	_LaidPalette = LivePlay::Palette_Shown();
	_LaidGround = _LaidPalette && (LivePlay::Palette_Tab() == LivePlay::GROUND_TAB);
	_LaidFeatures = _LaidPalette && (LivePlay::Palette_Tab() == LivePlay::FEATURES_TAB);
	int const tab_count = _LaidPalette ? HUD_TABS : HUD_BUILD_TABS;
	float const tabgap = 0.0f;
	float const tabw = inner / tab_count;
	float const tabh = 82.0f;
	float const tabtop = 648.0f;
	for (int index = 0; index < HUD_MODES; index++) {
		Set_Piece(PIECE_MODE + index, left + index * modew, modetop, modew, modeh);
	}
	for (int index = 0; index < HUD_TABS; index++) {
		if (index < tab_count) {
			Set_Piece(PIECE_TAB + index, left + index * (tabw + tabgap), tabtop, tabw, tabh);
		} else {
			Set_Piece(PIECE_TAB + index, 0.0f, 0.0f, 0.0f, 0.0f);
		}
	}
	_LaidSides = _LaidPalette ? (_LaidGround ? LivePlay::Ground::Kind_Count()
		: (_LaidFeatures ? LivePlay::Objects::Kind_Count() : (int)LivePlay::Palette_Sides().size())) : 0;
	_QueueRow = RuleGate::Build_Queues();
	_QueueRows = Queue_Rows_Wanted();
	float const qtabh = 48.0f;
	float const qtabw = 124.0f;		// A card's width and column.
	for (int index = 0; index < BuildQueue::MAX; index++) {
		if (index < _QueueRows * HUD_QTAB_COLS) {
			Set_Piece(PIECE_QTAB + index, left + (index % HUD_QTAB_COLS) * (qtabw + 4.0f), 732.0f + (index / HUD_QTAB_COLS) * (qtabh + 6.0f), qtabw, qtabh);
		} else {
			Set_Piece(PIECE_QTAB + index, 0.0f, 0.0f, 0.0f, 0.0f);
		}
	}
	float gridtop = _HeadSpectator ? _ObserverLayout.Body : 732.0f + _QueueRows * (qtabh + 6.0f);
	if (_LaidPalette) {
		Set_Piece(PIECE_SIDES, left, 732.0f, inner, Side_Row_Height((_LaidGround || _LaidFeatures) ? Kind_Row(_LaidSides) : Side_Row(_LaidSides)));
		gridtop = 732.0f + _Pieces[PIECE_SIDES].H + 4.0f;
	} else {
		Set_Piece(PIECE_SIDES, 0.0f, 0.0f, 0.0f, 0.0f);
	}
	float const gridbottom = _HeadSpectator ? _ObserverLayout.GridFoot : 2004.0f;
	// Cards fit 3-across cleanly inside 30..410 (3 * 124 + 2 * 4 = 380).
	float const cardgap = 4.0f;
	float const cardw = 124.0f;
	float const cameow = std::max(1.0f, cardw - 2.0f);
	float const cameoh = floorf(cameow * 0.75f + 0.5f);
	float const fitratio = cameow * _Scale / 64.0f;
	_CameoScale = std::max(1, (int)floorf(fitratio + 0.015f));
	_CameoFit = (fitratio >= 0.985f) ? 1.0f : fitratio;
	float const caption = (_Height < HUD_SMALL_LINES) ? HUD_CARD_CAPTION_SMALL : HUD_CARD_CAPTION;
	float const cardh = floorf(HUD_CARD_TOP + cameoh + (Cards_Have_Names() ? caption : 0.0f) + 0.5f);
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
	_EditorGridTop = gridtop;
	_EditorCardH = cardh;
	_EditorCardPitch = pitch;
	_LaidEditorGrid = false;
	for (int i = 0; i < 4; ++i) {
		_EditorLookAlikes[i].Count = 0;
		_EditorLookAlikes[i].Ids.clear();
	}
	for (int index = 0; index < HUD_CARDS; index++) {
		int row = index / HUD_COLUMNS;
		if (row < _Rows) {
			Set_Piece(PIECE_CARD + index, left + (index % HUD_COLUMNS) * (cardw + cardgap), gridtop + row * pitch, cardw, cardh);
		} else {
			Set_Piece(PIECE_CARD + index, 0.0f, 0.0f, 0.0f, 0.0f);
		}
	}
	/*
	**	The production strip: two rows of three on the card columns. While the grid has pages the
	**	pager takes the second row's place.
	*/
	_StripPaged = Strip_Paged();
	for (int index = 0; index < HUD_QUEUE; index++) {
		int const row = index / HUD_COLUMNS;
		if (row == 0 || !_StripPaged) {
			Set_Piece(PIECE_QUEUE + index, left + (index % HUD_COLUMNS) * (cardw + cardgap), 2020.0f + row * 62.0f, cardw, 60.0f);
		} else {
			Set_Piece(PIECE_QUEUE + index, 0.0f, 0.0f, 0.0f, 0.0f);
		}
	}
	if (_StripPaged) {
		Set_Piece(PIECE_PAGER, left, 2094.0f, inner, 48.0f);
	} else {
		Set_Piece(PIECE_PAGER, 0.0f, 0.0f, 0.0f, 0.0f);
	}
	if (_LaidPalette) {
		LivePlay::EditorSidebarStripLayout const strip = LivePlay::Layout_Editor_Sidebar_Strip(gridtop);
		Set_Piece(PIECE_SEARCH, strip.Search.X, strip.Search.Y, strip.Search.W, strip.Search.H);
		Set_Piece(PIECE_VIEW_TOGGLE, strip.ViewToggle.X, strip.ViewToggle.Y, strip.ViewToggle.W, strip.ViewToggle.H);
		Set_Piece(PIECE_EDITOR_GRID, left, gridtop, inner, gridbottom - gridtop);
	} else {
		Set_Piece(PIECE_SEARCH, 0.0f, 0.0f, 0.0f, 0.0f);
		Set_Piece(PIECE_VIEW_TOGGLE, 0.0f, 0.0f, 0.0f, 0.0f);
		Set_Piece(PIECE_EDITOR_GRID, 0.0f, 0.0f, 0.0f, 0.0f);
	}
	if (_HeadSpectator) Observer_Place(left, inner);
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
			if (Observer_View_Spectating() || _LaidPalette) {
				button.Set_Size(0, 0);		// A spectator's cards are read only, and the map editor's are its own.
			} else {
				button.Set_Size(card.Width, card.Height);
			}
		}
	}
	int below = radar.Y + radar.Height + 2;
	SidebarClass::Background.Set_Position(SidebarRect.X, below);
	SidebarClass::Background.Set_Size(width, height - below);

	_WatchKey = 0;
	_LogKey = 0;
	_MsgKey = 0;
	_ScoreAt = 0;
	_SuperKey = 0;
	_RosterKey = 0;
	_TxLogo.Side = -1;
	_LastGather = -1000;
	Paint_Base();
	Bar_Layout();
}


namespace {

/// <summary>
/// Every gadget of the HUD's battlefield readouts and panels, in the order they join the button list.
/// </summary>
std::vector<HudOverlayClass *> Hud_Gadget_List(void)
{
	std::vector<HudOverlayClass *> gadgets = {&_BarGadget, &_TimerGadget, &_ScoreGadget, &_BannerGadget, &_SuperGadget, &_CmdGadget, &_RosterGadget, &_SquadGadget, &_LogGadget, &_LogClick, &_TxGadget, &_WatchGadget, &_HillGadget, &_TimedGadget, &_BayGadget, &_AchGadget, &_SayGadget, &_HordeVoteGadget, &_TipGadget};
	for (HudOverlayClass & arrow : _HordeArrows) {
		gadgets.push_back(&arrow);
	}
	gadgets.push_back(&_WheelView);
	gadgets.push_back(&_WheelGadget);		// The last IsFirst gadget, so the head of the list.
	return(gadgets);
}


}	// namespace


/// <summary>
/// Is a HUD panel that takes clicks under this point of the screen? A press there is the panel's, not the beacon
/// wheel's. Readouts that only show a picture do not count, nor do the wheel's own gadgets.
/// </summary>
bool Hud_Panel_At(Point2D const & point)
{
	if (LivePlay::Over_Panel(point)) return true;
	for (HudOverlayClass const * gadget : Hud_Gadget_List()) {
		if (gadget == &_WheelGadget || gadget == &_WheelView || !gadget->IsListed || !gadget->Takes_Clicks() || gadget->Width <= 0 || gadget->Height <= 0) {
			continue;
		}
		if (point.X >= gadget->X && point.X < gadget->X + gadget->Width && point.Y >= gadget->Y && point.Y < gadget->Y + gadget->Height) {
			return(true);
		}
	}
	return(false);
}


float Hud_Scale(void)
{
	return(_Scale);
}


unsigned long long Hud_Look(void)
{
	return(Hash_Add(Hash_Add(1469598103934665603ULL, (unsigned long long)(uintptr_t)Hud_Skin()), (unsigned)Field_Hud_Profile(PlayerPtr)));
}


void Hud_Bar_Ground(ShellCanvasClass & canvas, float width, float height)
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(PlayerPtr));
	canvas.Set_Skin(Hud_Skin());
	canvas.Tile_Image("HUD_METAL_GRAIN.PNG", 0.0f, 0.0f, width, height, 384.0f, 384.0f, 255);
	canvas.Fill(0.0f, 0.0f, width, height, tk.CasingTint, tk.CasingAlpha);
	canvas.Fill_Linear_Gradient(0.0f, 0.0f, width, 24.0f, 0x000000u, 155, 0x000000u, 0, true, 1.0f);
	canvas.Fill_Linear_Gradient(0.0f, height - 20.0f, width, 20.0f, 0x000000u, 0, 0x000000u, 130, true, 1.0f);
	canvas.Frame(0.0f, 0.0f, width, height, 2.0f, tk.Edge, 220);
}


void Hud_Bar_Well(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Draw_Instrument_Well(canvas, Field_Hud_Tokens(Field_Hud_Profile(PlayerPtr)), x, y, w, h);
}


unsigned Hud_Bar_Key(ShellCanvasClass & canvas, int cap, float x, float y, float w, float h, bool on, bool enabled, bool hover)
{
	FieldHudTokens const & tk = Field_Hud_Tokens(Field_Hud_Profile(PlayerPtr));
	canvas.Fill(x, y, w, h, 0x040506u);
	Draw_Keycap_Slice(canvas, tk.Atlas, cap, x + 1.0f, y + 1.0f, w - 2.0f, h - 2.0f, false, enabled ? 255 : 135);
	canvas.Fill_Linear_Gradient(x + 1.0f, y + 1.0f, w - 2.0f, h - 2.0f, on ? tk.Active : 0x080A0Au, on ? 72 : 45, on ? tk.Active : 0x06070Au, on ? 115 : 108, true, 1.0f);
	if (hover) {
		canvas.Fill(x + 1.0f, y + 1.0f, w - 2.0f, h - 2.0f, 0xFFFFFFu, 30);
	}
	if (on) {
		canvas.Fill(x, y + h - 4.0f, w, 4.0f, tk.Lit);
	}
	canvas.Frame(x, y, w, h, 1.5f, hover ? SHELL_WHITE : (on ? tk.Lit : 0x020304u));
	return(!enabled ? 0x7A7E7Cu : ((on || hover) ? 0xFFFFFFu : 0xDCDFD8u));
}


// Test only (liveplayshot.cpp): where the thing named is in the sidebar, in screen pixels.
Rect Hud_Palette_Rect(LivePlay::Hit const & hit)
{
	HudPieceStruct piece = {};
	if (!_LaidPalette) {
		return(Rect(0, 0, 0, 0));
	}
	for (int tool = 0; tool < HUD_MODES; tool++) {
		if (_ToolActions[tool] == hit.Id) piece = _Pieces[PIECE_MODE + tool];
	}
	if (hit.Id == LivePlay::Action::TAB) {
		piece = _Pieces[PIECE_TAB + hit.Slot];
	} else if (hit.Id == LivePlay::Action::CARD) {
		piece = _Pieces[PIECE_CARD + hit.Slot];
	} else if (hit.Id == LivePlay::Action::SIDE) {
		if (_LaidGround || _LaidFeatures) {
			if (hit.Slot >= 0 && hit.Slot < _LaidSides) {
				piece = Side_Cell(Kind_Row(_LaidSides), hit.Slot);
			}
		} else {
			std::vector<int> const & sides = LivePlay::Palette_Sides();
			piece = Side_Cell(Side_Row(_LaidSides), (int)(std::find(sides.begin(), sides.end(), hit.Slot) - sides.begin()));
		}
	} else if (hit.Id == LivePlay::Action::PAGE) {
		piece = _Pieces[PIECE_PAGER];
		if (hit.Slot > 0) piece.X += piece.W - 96.0f;
		piece.W = 96.0f;
	} else if (hit.Id == LivePlay::Action::VIEW_TOGGLE) {
		piece = _Pieces[PIECE_VIEW_TOGGLE];
	} else if (hit.Id == LivePlay::Action::SEARCH) {
		piece = _Pieces[PIECE_SEARCH];
		piece.W = std::max(1.0f, piece.W - LivePlay::SidebarCatalogMetrics::CLEAR_W);
	} else if (hit.Id == LivePlay::Action::SEARCH_CLEAR) {
		piece = _Pieces[PIECE_SEARCH];
		piece.X += piece.W - LivePlay::SidebarCatalogMetrics::CLEAR_W;
		piece.W = LivePlay::SidebarCatalogMetrics::CLEAR_W;
	}
	Rect rect = Piece_Rect(piece);
	rect.X += SidebarRect.X;
	return(rect);
}


bool Hud_Editor_Art_Pending(void)
{
	return(_LaidPalette && _EditorArtPending);
}


namespace LivePlay {

bool Editor_Bar_Shown()
{
	return _IsLaidOut && _BarHeight > 0 && _BarGadget.Width > 0 && _BarIsEditor;
}


Box Editor_Bar_Bounds()
{
	if (!_IsLaidOut || _BarHeight <= 0 || _BarGadget.Width <= 0) return {};
	int const sx_off = (!Options.IsSidebarOnRight && SidebarSurface != nullptr) ? SidebarSurface->Get_Width() : 0;
	return {sx_off + _BarGadget.X, _BarGadget.Y, _BarGadget.Width, _BarHeight};
}


Box Editor_Bar_Option_Bounds(BarAction action, int value)
{
	if (!Editor_Bar_Shown()) return {};
	int const sx_off = (!Options.IsSidebarOnRight && SidebarSurface != nullptr) ? SidebarSurface->Get_Width() : 0;
	for (int i = 0; i < _EditorOptCount; ++i) {
		if (_EditorOpts[i].Action != action) continue;
		if (value != 0 && _EditorOpts[i].Value != value) continue;
		Rect r = Piece_Rect(_EditorOptPieces[i]);
		if (!r.Is_Valid()) return {};
		return {sx_off + _BarGadget.X + r.X, _BarGadget.Y + r.Y, r.Width, r.Height};
	}
	return {};
}


int Editor_Bar_Battle_Count()
{
	if (!_IsLaidOut || _BarHeight <= 0 || _BarGadget.Width <= 0) return 0;
	int count = 0;
	for (int b : {BAR_DIPLOMACY, BAR_GIVE, BAR_CHAT, BAR_TAUNT, BAR_BEACON}) {
		if (_BarPieces[b].W > 0.0f) ++count;
	}
	for (int t = 0; t < HUD_TEAMS; ++t) {
		if (_TeamPieces[t].W > 0.0f) ++count;
	}
	return count;
}

}


void Hud_Observer_Radar_Process()
{
	if (Map.RadarSurface) {
		for (auto const & point : _Observer.RadarPixels) Map.Radar_Pixel(point);
	}
	_Observer.RadarPixels.clear();
	if (!Observer_View_Spectating() || !Map.RadarSurface || !Map.Is_Radar_Tactical()) return;
	int const best = Observer_Best_Fight();
	if (best >= 0 && Frame - _Observer.Events[best].Fight.Tick <= ObserverBattle::MERGE_SECONDS * TICKS_PER_SECOND) {
		Map.Radar_Pixel(Map.Coord_To_Radar_Pixel(_Observer.Events[best].Position, false));
	}
}


void Hud_Observer_Radar_Draw(Rect const & radar)
{
	if (!Observer_View_Spectating() || !Map.RadarSurface || !Map.Is_Radar_Tactical()) return;
	Rect const bounds = Map.RadarSurface->Get_Rect();
	int const best = Observer_Best_Fight();
	if (best < 0) return;
	int shown = 0;
	auto mark = [&](int index) {
		auto const & event = _Observer.Events[index];
		if (event.Fight.First < 0 || Frame - event.Fight.Tick > ObserverBattle::MERGE_SECONDS * TICKS_PER_SECOND || !Observer_Matches(event)) return;
		auto const center = Map.Coord_To_Radar_Pixel(event.Position, false);
		if (!bounds.Is_Point_Within(center)) return;
		++shown;
		int const radius = std::max(3, int((index == best ? 12 : 8) * _Scale));
		int const ink = index == best ? DSurface::Build_Hicolor_Pixel(255, 188, 52) : DSurface::Build_Hicolor_Pixel(255, 255, 255);
		for (int dx = -radius; dx <= radius; ++dx) {
			int const dy = radius - std::abs(dx);
			for (int sign : {-1, 1}) {
				Point2D const point(center.X + dx, center.Y + sign * dy);
				if (!bounds.Is_Point_Within(point)) continue;
				Map.RadarSurface->Put_Pixel(point, ink);
				_Observer.RadarPixels.push_back(point);
				if (!dy) break;
			}
		}
		Rect const box(center.X - radius, center.Y - radius, radius * 2 + 1, radius * 2 + 1);
		Map.LastDrawRect = Intersect(Union(Map.LastDrawRect, box + radar.Top_Left()), radar);
	};
	mark(best);
	for (int i = 0; i < (int)_Observer.Events.size() && shown < 4; ++i) {
		if (i != best) mark(i);
	}
}


void Observer_Hud_Reset()
{
	_Observer = {};
}

void Observer_Hud_Damage(TechnoClass const * object, HouseClass const * attacker, bool destroyed)
{
	Observer_Report(object, attacker, destroyed);
}


void Hud_Activate(bool on)
{
	if (!Hud_Active()) {
		return;
	}
	_SuperGadget.Handler = Super_Click;
	_WheelGadget.Handler = Wheel_Click;
	_LogClick.Handler = Log_Click;
	_CmdGadget.Handler = Cmd_Click;
	_RosterGadget.Handler = Roster_Click;
	_SquadGadget.Handler = Squad_Click;
	_BayGadget.Handler = Bay_Click;
	_HordeVoteGadget.Handler = Horde_Vote_Click;
	std::vector<HudOverlayClass *> const gadgets = Hud_Gadget_List();
	if (!on) {
		Wheel_Close_Now("HUD off");
		GpuShell_Clear_Hud_Cameos();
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
	Hud_Wheel_Close();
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
/// Opens or closes the taunts' arch; the TauntMenu command calls this. Run from the Taunts button's press, or from a
/// key, that press holds it; otherwise it opens in click mode.
/// </summary>
void Hud_Taunt_Toggle(void)
{
	if (Wheel_Taunt_Is_Open()) {
		Wheel_Close_Now("toggled");
		return;
	}
	if (!Hud_Active() || !Taunt_Available()) {
		return;
	}
	if (_WheelBarPress) {
		Wheel_Open_Arch(RadialMenu::KIND_TAUNT, RadialMenu::CONTROL_LEFT, 0, _WheelPress);
	} else {
		Wheel_Open_Arch(RadialMenu::KIND_TAUNT, _WheelKeyPress != 0 ? RadialMenu::CONTROL_KEY : RadialMenu::CONTROL_NONE, _WheelKeyPress, Wheel_Pointer());
	}
}


/// <summary>
/// Opens or closes the arch of gifts of credits; the GiveCredits command calls this. Held open as the taunts' arch is.
/// </summary>
void Hud_Give_Toggle(void)
{
	if (Wheel_Give_Is_Open()) {
		Wheel_Close_Now("toggled");
		return;
	}
	if (!Hud_Active() || !Give_Available()) {
		return;
	}
	if (_WheelBarPress) {
		Wheel_Open_Arch(RadialMenu::KIND_GIVE, RadialMenu::CONTROL_LEFT, 0, _WheelPress);
	} else {
		Wheel_Open_Arch(RadialMenu::KIND_GIVE, _WheelKeyPress != 0 ? RadialMenu::CONTROL_KEY : RadialMenu::CONTROL_NONE, _WheelKeyPress, Wheel_Pointer());
	}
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
/// Is this point of the screen on a super weapon's card?
/// </summary>
bool Hud_Super_Card_At(Point2D const & point)
{
	return(Hud_Active() && Super_Hit(point) >= 0);
}


/// <summary>
/// Does for the Nth superweapon (counted among the cards shown, from one, as their key numbers
/// read) what a click on its card does: starts targeting, or cancels it if that weapon is
/// already being aimed. A hidden card is never fired.
/// </summary>
void Hud_Super_Activate(int number)
{
	if (!GameActive || !ScenarioActive || PlayerPtr == NULL || number < 1) {
		return;
	}
	int id = -1;
	if (_SuperCount > 0) {
		int const index = HudSuperPack::Key_To_Index(_SuperPlaces, _SuperCount, number);
		if (index < 0) {
			return;
		}
		id = _Supers[index].ID;
	} else {
		// No cards laid out yet: count the weapons present, as the cards would list them revealed.
		std::vector<int> order = _SuperOrder;
		if (order.empty()) {
			for (int at = 0; at < PlayerPtr->SuperWeapon.Count(); at++) {
				if (PlayerPtr->SuperWeapon[at] != NULL && PlayerPtr->SuperWeapon[at]->Is_Present()) {
					order.push_back(at);
				}
			}
		}
		if (number > (int)order.size() || number > HUD_SUPER_MAX) {
			return;
		}
		id = order[number - 1];
	}
	if ((unsigned)id >= (unsigned)PlayerPtr->SuperWeapon.Count() || PlayerPtr->SuperWeapon[id] == NULL) {
		return;
	}
	if (Map.IsTargettingMode == id) {
		Map.IsTargettingMode = SUPER_NONE;
		return;
	}
	SidebarClass::StripClass::SelectClass::Item_Action(RTTI_SPECIAL, id, NULL, GadgetClass::LEFTPRESS);
	Map.AimGuard.Clear();	// Picked with a key: the next click is meant for the map.
}


void Hud_Invalidate(void)
{
	_BayMotion = {};
	_ScoreMotion = {};
	_LogMotion = {};
	for (int index = 0; index < PIECE_COUNT; index++) {
		_Pieces[index].IsValid = false;
	}
	_Cameos.clear();
	_CameosByName.clear();
	_StemArtCache.clear();
	_CameoStemCache.clear();
	_SelFrame = -1000;		// The type it shows can be gone with the last battle.
	_SelCount = 0;
	_SelType = NULL;
	_SquadKey = 0;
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
	_ShowSuperTimers = true;
	_WatchState.clear();
	_TipKey = 0;
	_SuperKey = 0;
	_SuperGpuGen = 0;
	_SuperGadget.SkipBlit = false;
	GpuShell_Clear_Hud_Super();
	_AnimCameoMissing.clear();
	_AnimCameoGpuGen = 0;
	GpuShell_Clear_Hud_Cameos();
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
	_TxLogo.Width = 0;
	_TxLogo.Height = 0;
	_TxLogo.Prefix.clear();
	_ScoreIsOn = false;
	_Log.clear();
	_SuperKey = 0;
	_SuperPressed = -1;
	Hud_Wheel_Close();
	_CmdKey = 0;
	_CmdCount = 0;
	_CmdShownCount = 0;
	_SuperOrder.clear();
	_SuperReadyAt.clear();
	_SuperWasReady.clear();
	_SuperLevel.clear();
	_SuperSlides.clear();
	_SuperOpen = false;
	_SuperCount = 0;
	_LogIsOn = false;
	_LogScroll = 0;
	_LogKey = 0;
	_LogEdit.clear();
	_LogScope = 0;
	_ReplyScope = -1;
}


/// <summary>
/// Sends the line typed in the chat panel (Chat_Say).
/// </summary>
void Log_Send(void)
{
	if (_LogEdit.empty() || PlayerPtr == NULL) {
		return;
	}
	Chat_Say(_LogEdit.c_str(), _LogScope == 1);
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

	if (Observer_View_Spectating()) Observer_Camera_Update();

	// While the editor's search field holds the keyboard, it takes every non-mouse key before any panel or hotkey.
	if (LivePlay::Search_Focused()) {
		int const scode = (int)(input & 0xFF);
		if (input != KN_NONE && (input & KN_BUTTON) == 0 && scode != VK_LBUTTON && scode != VK_RBUTTON && scode != VK_MBUTTON) {
			if ((input & KN_RLSE_BIT) == 0) {
				LivePlay::Search_Key(input);
			}
			input = KN_NONE;
		}
	}

	// The wheel first, so that no other panel's Escape or digit sees a key meant for it.
	int const keycode = (int)(input & 0xFF);
	bool const keypress = input != KN_NONE && (input & KN_RLSE_BIT) == 0 && keycode != KN_LMOUSE && keycode != KN_RMOUSE;
	_WheelKeyPress = keypress ? keycode : 0;
	Wheel_Input_Tick();
	if (!(Scen != NULL && Scen->IsInputLocked) && Wheel_Keyboard(input)) {
		input = KN_NONE;
	}
	/*
	**	Escape skips a transmission that is playing over a running (network) game. Once it has
	**	ended and only its emblem is held, the key closes the window quietly and does its usual job.
	*/
	if (!_TxIsModal && _TxGadget.Width > 0 && (input & 0xFF) == KN_ESC && (input & KN_RLSE_BIT) == 0
		&& !_LogIsOn && !Hud_Wheel_Is_Open() && !Session.Messages.Is_Edit()) {
		if (_TxEndHolding) {
			_TxHasWindow = false;
			Tx_Close();
		} else {
			Tx_Skip();
			_TxHasWindow = false;
			Speak(VOX_TRANSMISSION_ABORTED, true);
			input = KN_NONE;
		}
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
	**	Grid keys: a free letter chosen for each place in the build grid acts as a left-click
	**	on that card (Shift as the engine's Shift-click). Not while typing, with Ctrl or Alt
	**	held, or while a panel is open.
	*/
	if (!(Scen != NULL && Scen->IsInputLocked && !_LaidPalette) && input != KN_NONE && (input & KN_RLSE_BIT) == 0 && (Map.IsSidebarActive || _LaidPalette) && Grid_Keys_On() && !Observer_View_Spectating() && !_LogIsOn && !Hud_Wheel_Is_Open() && !Session.Messages.Is_Edit() && !LivePlay::Search_Focused() && (input & (KN_CTRL_BIT|KN_ALT_BIT)) == 0 && !(LivePlay::Tool_In_Hand() == LivePlay::Tool::GROUND && LivePlay::Ground::Wants_Key(input)) && !(_LaidPalette && LivePlay::Objects::Wants_Key(input, LivePlay::Tool_In_Hand(), static_cast<int>(Frame) == 0, LivePlay::Palette_Is_Building_Context()))) {
		int code = (int)(input & 0xFF);
		if (!HotkeyCommands.Is_Present((int)input)) {
			for (int slot = 0; slot < HUD_CARDS; slot++) {
				if (_GridCode[slot] != 0 && _GridCode[slot] == code && _Cards[slot].State != CARD_EMPTY) {
					HudCardStruct const & card = _Cards[slot];
					Shell_Play_Sound(SHELL_SFX_QUEUE_ADD);
					if (_LaidPalette) {
						LivePlay::Want({LivePlay::Action::CARD, slot});
						input = KN_NONE;
						break;
					}

					// The factory is looked up afresh: the one noted when the cards were last gathered may have gone since.
					FactoryClass * factory = NULL;
					for (int c = 0; c < SidebarClass::COLUMNS; c++) {
						SidebarClass::StripClass const & strip = Map.Column[c];
						for (int i = 0; i < strip.BuildableCount; i++) {
							if (strip.Buildables[i].BuildableType == card.Type && strip.Buildables[i].BuildableID == card.ID) {
								factory = strip.Buildables[i].Factory;
							}
						}
					}
					SidebarClass::StripClass::SelectClass::Item_Action(card.Type, card.ID, factory, GadgetClass::LEFTPRESS);
					Map.AimGuard.Clear();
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
					Log_Send();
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

	if (Observer_View_Spectating() && !Session.Play && !(Scen && Scen->IsInputLocked) && !_TxIsModal
		&& !_LogIsOn && !_BayFocus && !Hud_Wheel_Is_Open() && !Session.Messages.Is_Edit() && Observer_Key(input)) {
		input = KN_NONE;
	}

	int part = 0;
	Point2D const pointer = Spawner_Frame_Checksum() ? Hud_Pointer() : xy;
	int bar = Bar_Hit(pointer);
	int super = Super_Hit(pointer);
	int roster = Roster_Hit(pointer);
	bool on_roster = Roster_Contains(pointer);
	int squad = Squad_Hit(pointer);
	bool on_squad = Squad_Contains(pointer);
	int hit = (squad >= 0)
		? PIECE_COUNT + HUD_SQUAD_HIT + squad
		: ((roster >= 0)
			? PIECE_COUNT + HUD_ROSTER_HIT + roster
			: ((super >= 0) ? PIECE_COUNT + HUD_SUPER_HIT + super : ((bar >= 0) ? PIECE_COUNT + bar : ((bar == -2 && !on_roster && !on_squad && (Map.IsSidebarActive || _LaidPalette)) ? Hit_Test(pointer, part) : -1))));
	if (LivePlay::Over_Panel(pointer)) {
		LivePlay::Action const button = LivePlay::Bar_Pick(pointer);
		hit = (button != LivePlay::Action::NONE) ? PIECE_COUNT + HUD_EDIT_HIT + (int)button : -1;
	} else if (_LaidPalette != LivePlay::Palette_Shown() && hit >= 0 && hit < PIECE_COUNT) {
		hit = -1;		// The sidebar changes hands in the next picture, and what lies here now is not what a click is for.
	}
	if (bar != -2 || super >= 0 || on_roster || on_squad || LivePlay::Over_Panel(pointer)) {
		Map.Override_Mouse_Shape(MOUSE_NORMAL, false);
	}
	if (hit != _Hover || part != _HoverPart) {
		_Hover = hit;
		_HoverPart = part;
		_HoverSince = timeGetTime();
		Map.Flag_To_Redraw();
	}
	if (_BarIsEditor && !LivePlay::Using_Tool() && _SelCount == 0 && TacticalMap != NULL && ScenarioActive) {
		int cx = -1, cy = -1;
		Point2D const cptr = LivePlay::Ground::Test_Pointer_Or(pointer);
		if (Tactical_Screen_Rect().Is_Point_Within(cptr) && !Hud_Panel_At(cptr)) {
			Cell const cell = TacticalMap->Pixel_To_Cell(Observer_Zoom_Screen_To_View(cptr));
			if (cell != CELL_NONE && Map.In_Radar(cell)) {
				cx = cell.X;
				cy = cell.Y;
			}
		}
		if (cx != _EditorCellX || cy != _EditorCellY) {
			_EditorCellX = cx;
			_EditorCellY = cy;
			Map.Flag_To_Redraw();
		}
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
	unsigned const when = press && leftbutton ? timeGetTime() : 0;
	bool const search_was_focused = LivePlay::Search_Focused();
	if (press && search_was_focused && (bar != -2 || hit != PIECE_SEARCH || !leftbutton)) {
		LivePlay::Release_Search_Focus();
	}
	if (press && _Observer.RosterClick >= 0) {
		int const slot = _Observer.RosterClick;
		_Observer.RosterClick = -1;
		// The first press replaced the list, so the second lands over the production grid.
		if (leftbutton && Observer_View_Spectating() && !_Observer.Compare && slot == Observer_Slot(Observer_View_House())
			&& when - _Observer.ClickTime <= GetDoubleClickTime()
			&& std::abs(pointer.X - _Observer.ClickAt.X) <= GetSystemMetrics(SM_CXDOUBLECLK)
			&& std::abs(pointer.Y - _Observer.ClickAt.Y) <= GetSystemMetrics(SM_CYDOUBLECLK)) {
			Observer_Camera_Base(Observer_View_House());
			input = KN_NONE;
			return;
		}
	}

	/*
	**	A click on the command bar runs the button's command, the one its hotkey runs.
	**	While held, the editor's bottom bar takes its own option buttons and never lets clicks pass through.
	*/
	if (bar != -2) {
		if (Observer_View_Spectating() && bar != BAR_OPTIONS && bar != BAR_CHAT) {
			if (press && leftbutton && bar >= HUD_OBSERVER_BAR && bar < HUD_OBSERVER_BAR + OBS_COUNT) Observer_Action(bar - HUD_OBSERVER_BAR);
			input = KN_NONE;
			return;
		}
		if (!_HeadSpectator && _BarIsEditor != LivePlay::Palette_Shown()) {
			input = KN_NONE;		// The bar changes hands in the next picture.
			return;
		}
		if (bar >= BAR_EDITOR_OPT_BASE && bar < BAR_EDITOR_OPT_BASE + _EditorOptCount) {
			if (press && leftbutton && !LivePlay::Ground::Is_Dragging() && !LivePlay::Objects::Is_Dragging()) {
				LivePlay::BarOption const & opt = _EditorOpts[bar - BAR_EDITOR_OPT_BASE];
				if (opt.Enabled && LivePlay::Run_Editor_Bar_Option(opt.Action, opt.Value)) {
					Shell_Play_Sound(SHELL_SFX_SELECT);
					Map.Flag_To_Redraw();
				} else {
					Sound_Effect(Rule->ScoldSound);
				}
			}
			input = KN_NONE;
			return;
		}
		if (bar >= BAR_COUNT && bar < BAR_COUNT + HUD_TEAMS) {

			/*
			**	A team tab: a click selects the team, as its number key does; a second
			**	click soon after selects it and centres the view on it.
			*/
			if (press && leftbutton && _Teams[bar - BAR_COUNT].Count > 0) {
				int team = bar - BAR_COUNT;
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
				Bar_Run(bar, command, (Keyboard != NULL) ? Point2D(Keyboard->MouseQX, Keyboard->MouseQY) : pointer);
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
	if (_LaidPalette && press && !leftbutton && hit < PIECE_COUNT) {
		LivePlay::Drop_Tool();		// As a right click on the map does.
		input = KN_NONE;
		return;
	}
	if (hit == PIECE_ACTIVITY && spectating) {
		if (press && leftbutton) {
			if (!part) {
				_Observer.Filter = _Observer.Filter == -1 ? (_Observer.Compare ? -2 : _Observer.Focus) : -1;
				_Observer.Offset = 0;
			} else if (part > 0) {
				Observer_Jump(Observer_Index(_Observer.Offset + part - 1));
			}
		}
		input = KN_NONE;
	} else if (hit == PIECE_HOUSELIST && _Observer.Compare) {
		if (press && (part == COMPARE_LEFT || part == COMPARE_RIGHT)) {
			_Observer.Pins.Step(part - COMPARE_LEFT, leftbutton ? 1 : -1);
			Observer_Refresh();
		}
		input = KN_NONE;
	} else if (hit == PIECE_TEAMS) {
		if (press && leftbutton) Observer_Group();
		input = KN_NONE;
	} else if (Spectate_Mode() == 1 && hit >= PIECE_TAB && hit < PIECE_TAB + HUD_BUILD_TABS) {
		if (press && leftbutton) {
			if (_Observer.Compare) Observer_View_Tab(static_cast<ObserverCompare::View>(hit - PIECE_TAB));
			else Observer_Metric(hit - PIECE_TAB);
		}
		input = KN_NONE;
	} else if (Spectate_Mode() == 1 && hit == PIECE_PAGER) {
		int const page = std::clamp(_Observer.Page + part, 0, _Observer.Pages - 1);
		if (press && leftbutton && page != _Observer.Page) {
			_Observer.Page = page;
		}
		input = KN_NONE;
	} else if (hit == PIECE_HOUSELIST || hit == PIECE_HOUSEBAR) {

		/*
		**	A spectator's houses: a row or cell watches that house, the switcher's eye goes
		**	back to none. Choosing what to look at is all a click here does.
		*/
		if (press && leftbutton && part > 0) {
			HouseClass * houses[HUD_WATCH_HOUSES];
			int const count = Observer_View_Houses(houses, HUD_WATCH_HOUSES);
			int const index = (hit == PIECE_HOUSELIST) ? part - 1 : part - 2;
			if (index < count) {
				Observer_Select(index);
				if (hit == PIECE_HOUSELIST) {
					_Observer.RosterClick = index;
					_Observer.ClickTime = when;
					_Observer.ClickAt = pointer;
				}
			}
		}
		input = KN_NONE;
	} else if (hit == PIECE_SIDES) {
		if (_LaidGround) {
			if (press && part > 0 && part <= LivePlay::Ground::Kind_Count()) {
				Shell_Play_Sound(SHELL_SFX_TAB);
				LivePlay::Want({LivePlay::Action::SIDE, part - 1});
			}
		} else if (_LaidFeatures) {
			if (press && part > 0 && part <= LivePlay::Objects::Kind_Count()) {
				Shell_Play_Sound(SHELL_SFX_TAB);
				LivePlay::Want({LivePlay::Action::SIDE, part - 1});
			}
		} else {
			std::vector<int> const & sides = LivePlay::Palette_Sides();
			if (press && part > 0 && part <= (int)sides.size()) {
				Shell_Play_Sound(SHELL_SFX_TAB);
				LivePlay::Want({LivePlay::Action::SIDE, sides[part - 1]});
			}
		}
		input = KN_NONE;
	} else if (hit == PIECE_SEARCH) {
		if (press && leftbutton) {
			if (part == 2 && !LivePlay::Search_Text().empty()) {
				Shell_Play_Sound(SHELL_SFX_SELECT);
				LivePlay::Clear_Search(search_was_focused);
			} else {
				float const click_x = (pointer.X - SidebarRect.X) / _Scale;
				size_t const pos = Search_Hit_Caret(click_x);
				bool const shift = (Keyboard != NULL && (Keyboard->Down(KN_LSHIFT) || Keyboard->Down(KN_RSHIFT)));
				bool const dbl = search_was_focused && (when - _SearchClickAt) <= GetDoubleClickTime()
					&& std::abs(pointer.X - _SearchClickX) <= GetSystemMetrics(SM_CXDOUBLECLK)
					&& std::abs(pointer.Y - _SearchClickY) <= GetSystemMetrics(SM_CYDOUBLECLK);
				_SearchClickAt = dbl ? 0 : when;
				_SearchClickX = pointer.X;
				_SearchClickY = pointer.Y;
				LivePlay::Search_Click_Caret(pos, shift, dbl);
			}
		}
		input = KN_NONE;
	} else if (hit == PIECE_VIEW_TOGGLE) {
		if (press && leftbutton) {
			Shell_Play_Sound(SHELL_SFX_SELECT);
			LivePlay::Want({LivePlay::Action::VIEW_TOGGLE, 0});
		}
		input = KN_NONE;
	} else if (_LaidPalette && hit >= PIECE_CARD && hit < PIECE_CARD + HUD_CARDS) {
		if (press && _Cards[hit - PIECE_CARD].State != CARD_EMPTY) {
			Shell_Play_Sound(SHELL_SFX_SELECT);
			LivePlay::Want({LivePlay::Action::CARD, hit - PIECE_CARD});
		}
		input = KN_NONE;
	} else if (hit == PIECE_CLOCK) {
		if (press && leftbutton) {
			_HudClockElapsed = !_HudClockElapsed;
			_Pieces[PIECE_CLOCK].IsValid = false;
		}
		input = KN_NONE;
	} else if (hit >= PIECE_QTAB && hit < PIECE_COUNT) {
		if (press && leftbutton && !spectating) {
			int const qtab = std::clamp(Map.ActiveTab, 0, HUD_BUILD_TABS - 1);
			int list[BuildQueue::MAX];
			int const queue = hit - PIECE_QTAB;
			int const qcount = Tab_Queue_List(qtab, list);
			if (qcount > 1 && std::find(list, list + qcount, queue) != list + qcount) {

				/*
				**	One click selects the queue; a second soon after on the same tab brings the
				**	camera to the factory building it belongs to.
				*/
				static int _QueueClick = -1;
				static unsigned _QueueClickAt = 0;
				bool const twice = (_QueueClick == hit && when - _QueueClickAt < 450);
				Select_Tab_Queue(qtab, queue);
				if (twice) {
					Center_On_Queue(qtab, queue);
				}
				_QueueClick = twice ? -1 : hit;
				_QueueClickAt = when;
			}
		}
		input = KN_NONE;
	} else if (hit >= PIECE_TAB && hit < PIECE_TAB + HUD_TABS) {
		if (press && leftbutton) {
			int const target_tab = hit - PIECE_TAB;
			if (_LaidPalette) {
				LivePlay::Want({LivePlay::Action::TAB, target_tab});
			} else {
				Map.Set_Active_Tab(target_tab);
			}
			if (spectating) {
				_LastGather = -1000;
			}
		}
		input = KN_NONE;
	} else if (hit >= PIECE_MODE && hit < PIECE_MODE + HUD_MODES) {
		int mode = hit - PIECE_MODE;
		if (press && leftbutton) {
			if (_LaidPalette) {
				LivePlay::Click_Button({_ToolActions[mode]});
			} else if (!Mode_Is_Enabled(mode)) {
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
		if (press && leftbutton && part && spectating) {
			_WatchPage = std::clamp(_WatchPage + part, 0, _WatchPages - 1);
			_LastGather = -1000;
		} else if (press && leftbutton && part != 0) {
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
							Shell_Play_Sound(SHELL_SFX_QUEUE_CANCEL);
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
	if (complete) {
		_BarDirty = true;
	}
	bool const want_palette = LivePlay::Palette_Shown();
	bool const want_ground = want_palette && (LivePlay::Palette_Tab() == LivePlay::GROUND_TAB);
	bool const want_features = want_palette && (LivePlay::Palette_Tab() == LivePlay::FEATURES_TAB);
	if (SidebarSurface->Get_Width() != _Width || SidebarSurface->Get_Height() != _Height || _QueueRow != RuleGate::Build_Queues() || _QueueRows != Queue_Rows_Wanted() || _StripPaged != Strip_Paged()
		|| (Spectate_Mode() != 0) != _HeadSpectator || _LaidPalette != want_palette || _LaidGround != want_ground || _LaidFeatures != want_features
		|| (_LaidPalette && !_LaidGround && !_LaidFeatures && _LaidSides != (int)LivePlay::Palette_Sides().size())
		|| _Canvas->Get_Skin() != Hud_Skin() || _LaidHouseColour != Accent_Is_House()) {
		Hud_Layout();
	}
	if (GpuShell_Ready() && GpuShell_Generation() != _AnimCameoGpuGen) {
		_AnimCameoGpuGen = GpuShell_Generation();
		_AnimCameoMissing.clear();
		GpuShell_Clear_Hud_Cameos();
		for (int i = 0; i < HUD_CARDS; ++i) _Pieces[PIECE_CARD + i].IsValid = false;
		for (int i = 0; i < HUD_QUEUE; ++i) _Pieces[PIECE_QUEUE + i].IsValid = false;
		_BarPieces[BAR_SELECTION].IsValid = false;
		for (int team = 0; team < HUD_TEAMS; ++team) _TeamPieces[team].IsValid = false;
		_SquadKey = 0;
	}

	bool movie = Map.Is_Playing_Movie();
	if (_WasMovie && !movie) {
		complete = true;
	}
	_WasMovie = movie;
	if (complete) {
		_IsPushAll = true;
	}

	bool online = (_TrialRadarCause >= 0) ? false : Map.Is_Radar_Active();
	static bool _WasRadarOnline = false;
	if (!complete && online && !_WasRadarOnline && !movie && Spectate_Mode() == 0) {
		Shell_Play_Sound(SHELL_SFX_RADAR_SCAN);
	}
	_WasRadarOnline = online;
	unsigned now = timeGetTime();
	unsigned const radarnow = Spawner_Render_Clock_Ms();
	float radaropen = 0.0f;
	bool const radar_reduced = (_TrialRadarCause >= 0) || (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
	RadarFx::Look const radarlook = _RadarTimeline.Update(online, radarnow, radar_reduced, radaropen);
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
	unsigned const sideaccent = accent;
	if (spectate) {
		if (_Observer.Focus != Observer_Slot(Observer_View_House())) {
			if (!_Observer.Compare) {
				_Observer.Filter = -1;
				_Observer.Offset = 0;
			}
			_Observer.Sample = -100;
		}
		Observer_Sample();
		if (_ObserverLaid != Observer_Layout_Key()) {
			Hud_Layout();
		}
	}
	{
		static unsigned long long _shown = 0;
		FieldHudProfile const cur_profile = Field_Hud_Profile(watched != NULL ? watched : PlayerPtr);
		unsigned long long const shown = Hash_Add(Hash_Add(Hash_Add(seed, (unsigned)spectate), (unsigned long long)(uintptr_t)watched), (unsigned)cur_profile);
		if (shown != _shown || cur_profile != _LastBaseProfile) {
			if (spectate == 1) GpuShell_Clear_Hud_Cameos();
			_shown = shown;
			_WatchPage = 0;
			Paint_Base();
			_LastGather = -1000;
		}
	}
	char watchname[48] = {};
	if (watched != NULL) {
		strncpy(watchname, (char const *)watched->IniName, sizeof(watchname) - 1);
		Upper(watchname);
	}
	std::string const watchplay = (watched != NULL) ? Computer_Play(watched) : std::string();

	/*
	**	Brand, clocks, credits, power, radar state.
	*/
	unsigned const watchcolour = (watched != NULL) ? House_Accent(watched) : sideaccent;
	key = Hash_Text(Hash_Add(Hash_Add(Hash_Add(seed, accent), (unsigned)spectate), watchcolour), watchname);
	key = Hash_Text(key, watchplay.c_str());
	key = Hash_Add(key, Logo_Tint(spectate != 0 ? (HouseClass const *)watched : PlayerPtr));
	if (!_Pieces[PIECE_BRAND].IsValid || key != _Pieces[PIECE_BRAND].Key) {
		_Pieces[PIECE_BRAND].Key = key;
		if (spectate != 0 && _Pieces[PIECE_BRAND].W > 0.0f) {
			Paint_Brand_Spectator(_Pieces[PIECE_BRAND], watchname, watchplay.c_str(), watchcolour, watched);
		} else {
			_Pieces[PIECE_BRAND].IsValid = true;
		}
	}

	if (spectate == 0) {
		bool observer = (PlayerPtr != NULL && PlayerPtr->IsObserver);
		int credits = Map.Credits.Current;
		int income = Income_Per_Minute(PlayerPtr);
		int net_flow = Net_Flow_Per_Minute(PlayerPtr);
		int stored = (PlayerPtr != NULL) ? PlayerPtr->Tiberium.Get_Total_Amount() : 0;
		int green_tib = (PlayerPtr != NULL) ? PlayerPtr->Tiberium.Get_Amount(0) : 0;
		int blue_tib = std::max(0, stored - green_tib);
		int capacity = (PlayerPtr != NULL) ? PlayerPtr->Capacity : 0;
		bool const full_flash = (capacity > 0 && stored >= capacity && AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL);
		unsigned const flash_step = full_flash ? ((radarnow % 1650u) < 792u ? 1u : 0u) : 0u;
		key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(seed, (unsigned)credits), (unsigned)income), observer ? 1u : 0u), accent), (unsigned)stored), (unsigned)capacity);
		key = Hash_Add(Hash_Add(Hash_Add(key, (unsigned)green_tib), (unsigned)net_flow), flash_step);
		if (!_Pieces[PIECE_CREDITS].IsValid || (key != _Pieces[PIECE_CREDITS].Key && (complete || (Frame & 1) == 0 || credits == Map.Credits.Credits))) {
			_Pieces[PIECE_CREDITS].Key = key;
			Paint_Credits(_Pieces[PIECE_CREDITS], credits, income, observer, stored, capacity, green_tib, blue_tib, net_flow, radarnow);
			if (!_HeadSpectator) _Pieces[PIECE_CLOCK].IsValid = false;
		}
	} else if (watched != NULL) {
		int credits = watched->Available_Money();
		int income = _Observer.Focus >= 0 ? _Observer.Stats[_Observer.Focus].Value[2] : -1;
		int net_flow = Net_Flow_Per_Minute(watched);
		int stored = watched->Tiberium.Get_Total_Amount();
		int green_tib = watched->Tiberium.Get_Amount(0);
		int blue_tib = std::max(0, stored - green_tib);
		int capacity = watched->Capacity;
		bool const full_flash = (capacity > 0 && stored >= capacity && AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL);
		unsigned const flash_step = full_flash ? ((radarnow % 1650u) < 792u ? 1u : 0u) : 0u;
		key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(seed, (unsigned)credits), (unsigned)income), sideaccent), (unsigned)stored), (unsigned)capacity);
		key = Hash_Add(Hash_Add(Hash_Add(key, (unsigned)green_tib), (unsigned)net_flow), flash_step);
		if (!_Pieces[PIECE_CREDITS].IsValid || key != _Pieces[PIECE_CREDITS].Key) {
			_Pieces[PIECE_CREDITS].Key = key;
			_PaintHouse = watched;
			Paint_Credits(_Pieces[PIECE_CREDITS], credits, income, false, stored, capacity, green_tib, blue_tib, net_flow, radarnow);
			_PaintHouse = nullptr;
		}
	} else {
		auto & tile = _Pieces[PIECE_CREDITS];
		unsigned const alive = _Observer.Alive * 256 + _Observer.Players;
		if (!tile.IsValid || tile.Key != alive) {
			tile.Key = alive;
			Paint_Alive(tile, _Observer.Alive, _Observer.Players);
		}
	}

	/*
	**	The clock piece paints after PIECE_CREDITS so it always sits cleanly on the top-right of Row 1.
	**	All values are read, never written.
	*/
	int const gameseconds = (Scen != NULL) ? (int)(Scen->ElapsedTimer.Value() / TIMER_SECOND) : 0;
	int daymins = ClockFace::NO_TIME;
	{
		int phase = 0;
		bool running = false;
		if (IonStormClass::Clock_Phase(phase, running)) {
			daymins = ClockFace::Minutes_From_Phase(phase);
		}
	}
	SYSTEMTIME local;
	GetLocalTime(&local);
	WeatherWord::Readout sky;
	IonStormClass::Weather_Readout(sky, false);
	int const wxcycle = Viewdiag_Hud_Weather_Cycle();
	if (wxcycle > 0 && Frame >= wxcycle) {
		sky.Now = WeatherWord::WORD_CLEAR + ((Frame - wxcycle) / 8) % (WeatherWord::WORD_EVENT - WeatherWord::WORD_CLEAR + 1);
		sky.Event = (sky.Now == WeatherWord::WORD_EVENT) ? Atmosphere::KIND_ACID_SHOWER : 0;
	}
	int moon = -1;
	if (daymins >= 0 && !ClockFace::Is_Daytime(daymins)) {
		IonStormClass::Moon_Phase(moon);
	}
	key = Hash_Add(Hash_Add(Hash_Add(seed, (unsigned)gameseconds), local.wHour), local.wMinute);
	key = Hash_Add(key, (unsigned)(daymins + 1));
	key = Hash_Add(Hash_Add(key, (unsigned)sky.Now * 256u + (unsigned)sky.Event), (unsigned)(moon + 1));
	int const direction = Wind_Screen_Direction();
	key = Hash_Add(key, direction);
	key = Hash_Add(key, (unsigned)sky.Next * 4096u + (unsigned)std::max(0, sky.NextSeconds));
	key = Hash_Add(key, _HudClockElapsed ? 1u : 0u);
	key = Hash_Text(key, Profiles.Name().c_str());
	if (!_Pieces[PIECE_CLOCK].IsValid || key != _Pieces[PIECE_CLOCK].Key) {
		_Pieces[PIECE_CLOCK].Key = key;
		char match[32];
		char world[16] = {};
		char clock[16];
		Format_Clock(match, gameseconds, "T+");
		int glyph = 1;
		if (daymins >= 0) {
			ClockFace::Format_Time_Of_Day(world, daymins);
			glyph = ClockFace::Is_Daytime(daymins) ? 1 : 2;
		}
		sprintf(clock, "%02d:%02d", local.wHour, local.wMinute);
		char weather[40];
		Weather_Label(weather, sizeof(weather), sky.Now, sky.Event);
		int const next_icon = (sky.Next != WeatherWord::WORD_NONE) ? HudHead::Weather_Icon(sky.Next) : -1;
		bool const cur_ion = (sky.Now == WeatherWord::WORD_ION_STORM);
		bool const next_ion = (sky.Next == WeatherWord::WORD_ION_STORM);
		Paint_Clock(_Pieces[PIECE_CLOCK], match, world, glyph, weather, clock, moon, HudHead::Weather_Icon(sky.Now), direction, next_icon, sky.NextSeconds, next_ion, cur_ion);
	}

	if (spectate != 1) {
		HouseClass const * powered = (watched != NULL) ? watched : PlayerPtr;
		int output = (powered != NULL) ? powered->Power : 0;
		int drain = (powered != NULL) ? powered->Drain : 0;
		bool const low = (drain > output);
		unsigned const flash_step = (low && AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL) ? ((radarnow % 1650u) < 792u ? 1u : 0u) : 0u;
		key = Hash_Add(Hash_Add(Hash_Add(seed, (unsigned)output), (unsigned)drain), flash_step);
		if (!_Pieces[PIECE_POWER].IsValid || key != _Pieces[PIECE_POWER].Key) {
			_Pieces[PIECE_POWER].Key = key;
			Paint_Power(_Pieces[PIECE_POWER], output, drain, radarnow);
		}
	}

	/*
	**	The radar pane belongs to the radar while it is on; while it is off the HUD
	**	shows the 3-profile FieldHUD receiver face (GDI spinning eagle, Nod spinning scorpion,
	**	Observer clean green graticule with no animation loop on standby).
	*/
	if (!radarowned) {
		bool wasvalid = _Pieces[PIECE_RADAR].IsValid;
		static unsigned noisephase = 0;
		static RadarFx::Cause lastcause = RadarFx::CAUSE_NONE;
		RadarFx::Cause const cause = (radarlook != RadarFx::LOOK_OFFLINE) ? RadarFx::CAUSE_NONE : Radar_Down_Cause();
		bool const moving = (radarlook != RadarFx::LOOK_OFFLINE);
		bool const noisy = (cause == RadarFx::CAUSE_LOW_POWER || cause == RadarFx::CAUSE_JAMMED);
		FieldHudProfile const rprofile = Field_Hud_Profile((watched != NULL) ? (HouseClass const *)watched : PlayerPtr);
		bool const spin = (rprofile != FHUD_NEUTRAL) && (AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL);
		unsigned phase = 0u;
		if (moving) {
			phase = radarnow / 50u;
		} else if (noisy) {
			phase = radarnow / 50u;
		} else if (spin) {
			phase = radarnow / 33u;
		}
		static unsigned long long emblemkey = 0;
		_PaintHouse = watched;
		unsigned long long const emblem = Radar_Emblem_Key((watched != NULL) ? (HouseClass const *)watched : PlayerPtr) ^ ((unsigned long long)rprofile << 56);
		_PaintHouse = nullptr;
		if (!wasvalid || phase != noisephase || emblem != emblemkey || cause != lastcause || moving || Map.LastDrawRect.Is_Valid()) {
			noisephase = phase;
			emblemkey = emblem;
			lastcause = cause;
			_PaintHouse = watched;
			Paint_Radar_Offline(_Pieces[PIECE_RADAR], phase, radarnow, radarlook, radaropen, cause);
			_PaintHouse = nullptr;
		}
		Map.LastDrawRect = RECT_NONE;
	} else {
		_Pieces[PIECE_RADAR].IsValid = false;
	}

	/*
	**	A spectator's players' row and activity, and while no house is watched the tabs with the list or the comparison.
	*/
	if (spectate != 0) {
		HudWatchRowStruct rows[HUD_WATCH_HOUSES];
		int const count = std::min(Watch_Rows(rows), _Observer.Count);
		bool const locked = (Scen != NULL && Scen->IsInputLocked);
		auto stale = [&key](HudPieceStruct & piece) {
			if (piece.IsValid && piece.Key == key) return(false);
			piece.Key = key;
			return(true);
		};
		auto & feed = _Pieces[PIECE_ACTIVITY];
		key = Hash_Add(Hash_Add(Hash_Add(seed, _Observer.Revision), _Observer.Offset), _Observer.Filter + 1);
		if (stale(feed)) {
			Paint_Activity(feed);
		}

		unsigned long long const houses = Hash_Add(Watch_Rows_Key(rows, count), Hud_Hover_Outline_Color());
		auto & switcher = _Pieces[PIECE_HOUSEBAR];
		int const cell = (_Hover == PIECE_HOUSEBAR && !locked) ? _HoverPart - 1 : -1;
		key = Hash_Add(houses, (unsigned)(cell + 2));
		for (int slot = 0; slot < count; ++slot) key = Hash_Add(key, _Observer.Compare ? _Observer.Pins.Side(slot) + 2 : 0);
		if (stale(switcher)) {
			Paint_House_Bar(switcher, rows, count, cell);
		}

		if (spectate == 1) {
			static char const * const _metrics[] = {"ARMY", "CR", "INCOME", "HARV"};
			static char const * const _views[] = {"OVERVIEW", "UNITS", "BUILD"};
			static char const * const _viewkeys[] = {"O", "A", "P"};
			for (int tab = 0; tab < (_Observer.Compare ? 3 : HUD_BUILD_TABS); ++tab) {
				HudPieceStruct & piece = _Pieces[PIECE_TAB + tab];
				bool const active = tab == (_Observer.Compare ? (int)_Observer.View : _Observer.Metric);
				bool const hover = SidebarHover::Should_Draw_Tab_Outline(SidebarHover::ItemState{_Hover == PIECE_TAB + tab, true, false, locked, active});
				key = Hash_Add(Hash_Add(Hash_Add(seed, active), hover), Hud_Hover_Outline_Color());
				key = Hash_Add(Hash_Add(key, Options.ShowKeyHints), _Observer.Compare);
				if (stale(piece)) {
					Paint_Word_Tab(piece, tab, _Observer.Compare ? _views[tab] : _metrics[tab], _Observer.Compare && Options.ShowKeyHints ? _viewkeys[tab] : "", active, hover);
				}
			}

			HudPieceStruct & piece = _Pieces[PIECE_HOUSELIST];
			int const hover = (_Hover == PIECE_HOUSELIST) ? _HoverPart - (_Observer.Compare ? 0 : 1) : -1;
			key = Hash_Add(Hash_Add(houses, (unsigned)(hover + 2)), _Observer.Compare);
			if (_Observer.Compare) {
				key = Observer_Compare_Key(key);
			} else {
				key = Hash_Add(key, _Observer.Metric);
				for (int i = 0; i < count; ++i) {
					auto & stat = _Observer.Stats[i];
					key = Hash_Add(key, stat.Value[_Observer.Metric]);
					key = Hash_Add(Hash_Add(Hash_Add(key, stat.Units), stat.Value[1]), stat.Value[3]);
					key = Hash_Add(key, stat.House && stat.House->Power < stat.House->Drain);
				}
			}
			if (stale(piece)) {
				if (_Observer.Compare) {
					Paint_Observer_Compare(piece, rows, hover);
				} else {
					Paint_House_List(piece, rows, count, hover);
				}
			}

			HudPieceStruct & teams = _Pieces[PIECE_TEAMS];
			bool const over = _Hover == PIECE_TEAMS;
			key = Hash_Add(Hash_Add(Hash_Add(seed, _Observer.Pins.Teams), over), Options.ShowKeyHints);
			if (teams.W > 0.0f && stale(teams)) {
				Paint_Observer_Button(*_Canvas, teams, 0, _Observer.Pins.Teams ? "BY PLAYER" : "BY TEAM", "T", false, false, over);
				End_Piece(teams);
			}

			HudPieceStruct & pager = _Pieces[PIECE_PAGER];
			int const turn = (_Hover == PIECE_PAGER) ? _HoverPart : 0;
			key = Hash_Add(Hash_Add(Hash_Add(seed, _Observer.Page), _Observer.Pages), (unsigned)(turn + 2));
			if (pager.W > 0.0f && stale(pager)) {
				Paint_Pager(pager, _Observer.Page + 1, _Observer.Pages, turn);
			}
		}
	}

	/*
	**	Mode buttons.
	*/
	for (int mode = 0; mode < HUD_MODES && spectate == 0; mode++) {
		HudPieceStruct & piece = _Pieces[PIECE_MODE + mode];
		bool on = _LaidPalette ? Tool_Is_On(mode) : Mode_Is_On(mode);
		bool enabled = _LaidPalette ? LivePlay::Can(_ToolActions[mode]) : Mode_Is_Enabled(mode);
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
	} else if (_LaidPalette) {
		tabstate = 0;
	}
	bool const input_locked = (Scen != NULL && Scen->IsInputLocked);
	unsigned const hover_rgb = Hud_Hover_Outline_Color();
	int const tab_count = _LaidPalette ? HUD_TABS : HUD_BUILD_TABS;
	for (int tab = 0; tab < tab_count && spectate != 1; tab++) {
		HudPieceStruct & piece = _Pieces[PIECE_TAB + tab];
		bool active = (Shown_Tab() == tab);
		bool const closed = _LaidPalette && ((tab == LivePlay::GROUND_TAB || tab == LivePlay::FEATURES_TAB) && !MapSession::Is_Open());
		bool flash = (tabstate & (1 << tab)) != 0;
		bool ready = (tabstate & (1 << (tab + 8))) != 0;
		bool hover = SidebarHover::Should_Draw_Tab_Outline(SidebarHover::ItemState{
			_Hover == PIECE_TAB + tab,
			true,
			closed,
			input_locked,
			active
		});
		key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(Hash_Add(seed, active ? 1u : 0u), flash ? 1u : 0u), ready ? 1u : 0u), hover ? 1u : 0u), sideaccent);
		key = Hash_Add(key, closed ? 1u : 0u);
		key = Hash_Add(key, hover_rgb);
		key = Hash_Add(key, Options.ShowKeyHints ? 1u : 0u);
		if (Options.ShowKeyHints && _TabCommands[tab] != NULL) {
			key = Hash_Text(key, Command_Key(Find_Command(_TabCommands[tab])).c_str());
		}
		if (!piece.IsValid || key != piece.Key) {
			piece.Key = key;
			_PaintHouse = watched;
			Paint_Tab(piece, tab, active, flash, ready, hover, closed);
			_PaintHouse = nullptr;
		}
	}

	// The map editor's sides, or ground/feature kinds when on the Ground or Features tab.
	if (_LaidPalette) {
		HudPieceStruct & piece = _Pieces[PIECE_SIDES];
		int const over = (_Hover == PIECE_SIDES) ? _HoverPart - 1 : -1;
		if (_LaidGround) {
			int const chosen = LivePlay::Ground::Active_Kind();
			int const count = LivePlay::Ground::Kind_Count();
			key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(seed, 1u), (unsigned)chosen), (unsigned)(over + 1)), sideaccent);
			if (!piece.IsValid || key != piece.Key) {
				piece.Key = key;
				Paint_Editor_Kinds(piece, count, chosen, over, LivePlay::Ground::Kind_Label);
			}
		} else if (_LaidFeatures) {
			int const chosen = LivePlay::Objects::Active_Kind();
			int const count = LivePlay::Objects::Kind_Count();
			key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(seed, 2u), (unsigned)chosen), (unsigned)(over + 1)), sideaccent);
			if (!piece.IsValid || key != piece.Key) {
				piece.Key = key;
				Paint_Editor_Kinds(piece, count, chosen, over, LivePlay::Objects::Kind_Label);
			}
		} else {
			std::vector<int> const & sides = LivePlay::Palette_Sides();
			int const chosen = LivePlay::Palette_Side();
			key = Hash_Add(Hash_Add(Hash_Add(Hash_Add(seed, 0u), (unsigned)chosen), (unsigned)(over + 1)), sideaccent);
			for (int side : sides) {
				key = Hash_Add(key, (unsigned)side);
			}
			if (!piece.IsValid || key != piece.Key) {
				piece.Key = key;
				Paint_Sides(piece, sides, chosen, over);
			}
		}
	}

	// Build queue tabs, one for each queue of the tab in use, labelled with the queue's number; none while it has a single queue.
	if (_QueueRow && spectate == 0) {
		int const qtab = std::clamp(Map.ActiveTab, 0, HUD_BUILD_TABS - 1);
		int list[BuildQueue::MAX];
		int const qcount = Tab_Queue_List(qtab, list);
		for (int slot = 0; slot < _QueueRows * HUD_QTAB_COLS; slot++) {
			HudPieceStruct & piece = _Pieces[PIECE_QTAB + slot];
			bool const shown = (qcount > 1 && std::find(list, list + qcount, slot) != list + qcount);
			int const queue = shown ? slot : -1;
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
	if (listchanged || complete || _LaidPalette || Frame - _LastGather >= 6 || Frame < _LastGather) {
		Gather();
	}
	bool const editor_search = _LaidPalette && LivePlay::Search_Active();
	bool const editor_list = _LaidPalette && LivePlay::Palette_List_View();
	bool const use_editor_grid = _LaidPalette && (editor_search || editor_list);
	if (_LaidEditorGrid != use_editor_grid) {
		_LaidEditorGrid = use_editor_grid;
		for (int i = 0; i < HUD_CARDS; ++i) {
			GpuShell_Clear_Hud_Cameo_Slot(i);
			_Pieces[PIECE_CARD + i].IsValid = false;
		}
		_Pieces[PIECE_EDITOR_GRID].IsValid = false;
		if (!use_editor_grid && _LaidPalette) {
			// Clear any leftover search headings or list dividers from the drawer slice behind normal cards.
			HudPieceStruct & grid = _Pieces[PIECE_EDITOR_GRID];
			FieldHudTokens const & dtk = Field_Hud_Tokens(Field_Hud_Profile(Field_Hud_House()));
			_Canvas->Set_Transform(_Scale, 0.0f, 0.0f);
			_Canvas->Set_Clip(grid.X, grid.Y, grid.W, grid.H);
			Draw_Drawer_Slice(*_Canvas, dtk, grid.X, grid.Y, grid.W, grid.H);
			End_Piece(grid);
		}
	}
	int const grid_page = spectate == 0 ? Page_Number() : _WatchPage + 1;
	_PaintHouse = watched;		// A watched house's production is shown in its colour; nothing on it is clickable.
	if (use_editor_grid && spectate != 1) {
		HudPieceStruct & grid = _Pieces[PIECE_EDITOR_GRID];
		key = Hash_Add(Hash_Add(Hash_Add(seed, editor_search ? 1u : 0u), editor_list ? 1u : 0u), sideaccent);
		key = Hash_Add(Hash_Add(key, hover_rgb), (unsigned)_EditorSlots);
		key = Hash_Add(key, (unsigned)(LivePlay::Search_Revision() & 0xFFFFFFFFu));
		key = Hash_Add(key, (unsigned)LivePlay::Palette_Tab());
		key = Hash_Add(key, (unsigned)grid_page);
		if (editor_search) {
			for (LivePlay::SearchHeadingSlot const & h : LivePlay::Search_Page_Headings()) {
				key = Hash_Add(Hash_Add(key, (unsigned)h.Tab), (unsigned)(int)h.Y);
			}
		}
		for (int slot = 0; slot < _EditorSlots && slot < HUD_CARDS; ++slot) {
			bool const hover = (_Hover == PIECE_CARD + slot);
			key = Hash_Add(Hash_Add(key, (unsigned)(Card_Key(_Cards[slot]) & 0xFFFFFFFFu)), (unsigned)(Card_Key(_Cards[slot]) >> 32));
			key = Hash_Add(Hash_Add(key, hover ? 1u : 0u), (unsigned)(int)_Pieces[PIECE_CARD + slot].Y);
		}
		if (!grid.IsValid || key != grid.Key) {
			grid.Key = key;
			Paint_Editor_Grid(grid, editor_search, editor_list, input_locked);
		}
	} else {
		for (int slot = 0; slot < _Rows * HUD_COLUMNS && spectate != 1; slot++) {
			HudPieceStruct & piece = _Pieces[PIECE_CARD + slot];
			bool const off = (_Cards[slot].State == CARD_LOCK || _Cards[slot].State == CARD_BUSY);
			bool hover = SidebarHover::Should_Draw_Card_Outline(SidebarHover::ItemState{
				_Hover == PIECE_CARD + slot && spectate == 0,
				_Cards[slot].State != CARD_EMPTY,
				off,
				input_locked,
				false
			});
			key = Hash_Add(Hash_Add(Hash_Add(Card_Key(_Cards[slot]), hover ? 1u : 0u), sideaccent), Map.IsCameoText ? 1u : 0u);
			key = Hash_Add(key, hover_rgb);
			key = Hash_Add(key, Options.ShowKeyHints ? (unsigned)_GridChip[slot][0] : 0u);
			int pulse = 0;
			if (_Cards[slot].State == CARD_READY) {
				pulse = (int)((now / 180) % 6);		// A ready card pulses; only it is redrawn for that.
				key = Hash_Add(key, (unsigned)(pulse >= 3));
			}
			if (!piece.IsValid || key != piece.Key) {
				piece.Key = key;
				Paint_Card(piece, _Cards[slot], hover, pulse);
			}
		}
	}
	if (!_LaidPalette) {
		for (int slot = 0; slot < HUD_QUEUE && spectate != 1; slot++) {
			HudPieceStruct & piece = _Pieces[PIECE_QUEUE + slot];
			bool hover = (_Hover == PIECE_QUEUE + slot);
			key = Hash_Add(Hash_Add(Card_Key(_Queue[slot]), hover ? 1u : 0u), sideaccent);
			if (!piece.IsValid || key != piece.Key) {
				piece.Key = key;
				Paint_Queue(piece, _Queue[slot], hover);
			}
		}
	} else if (spectate == 0) {
		bool const sfocus = LivePlay::Search_Focused();
		std::uint64_t const srev = LivePlay::Search_Revision();
		if (srev != _SearchBlinkRev) {
			_SearchBlinkRev = srev;
			_SearchBlinkAt = now;
		}
		bool const caret_on = sfocus && (Hud_Instant() || (((now - _SearchBlinkAt) / 530u) & 1u) == 0u);
		int const shover = (_Hover == PIECE_SEARCH) ? _HoverPart : 0;
		HudPieceStruct & spiece = _Pieces[PIECE_SEARCH];
		key = Hash_Add(Hash_Add(Hash_Add(seed, sfocus ? 1u : 0u), (unsigned)shover), caret_on ? 1u : 0u);
		key = Hash_Add(Hash_Add(key, (unsigned)(srev & 0xFFFFFFFFu)), sideaccent);
		key = Hash_Text(key, LivePlay::Search_Text().c_str());
		if (!spiece.IsValid || key != spiece.Key) {
			spiece.Key = key;
			Paint_Search_Bar(spiece, sfocus, shover, caret_on);
		}

		bool const list_on = LivePlay::Palette_List_View();
		bool const vhover = (_Hover == PIECE_VIEW_TOGGLE);
		HudPieceStruct & vpiece = _Pieces[PIECE_VIEW_TOGGLE];
		key = Hash_Add(Hash_Add(Hash_Add(seed, list_on ? 1u : 0u), vhover ? 1u : 0u), sideaccent);
		if (!vpiece.IsValid || key != vpiece.Key) {
			vpiece.Key = key;
			Paint_View_Toggle(vpiece, list_on, vhover);
		}
		if (_EditorArtPending) {
			Map.Flag_To_Redraw();
		}
	}
	_PaintHouse = nullptr;

	if (spectate != 1 && _StripPaged) {
		int page = grid_page;
		int pages = (spectate == 0) ? Page_Count() : _WatchPages;
		int pagerhover = (_Hover == PIECE_PAGER) ? _HoverPart : 0;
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
	**	Apply FieldHUD glass finish (CRT scanlines, descending #sweep beam, .corners tick brackets,
	**	inset shadow, and Nod 45-deg corners) directly onto SidebarSurface via diff buffers so the
	**	GPU compositor (compositedirty.cpp:567) uploads it with zero accumulation across frames.
	*/
	if (radarowned && GameActive && ScenarioActive && SidebarSurface != NULL) {
		Rect const full_r = Piece_Rect(_Pieces[PIECE_RADAR]);
		if (full_r.Width > 0 && full_r.Height > 0 && (complete || Map.LastDrawRect.Is_Valid() || AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL)) {
			static std::vector<uint16_t> _OnlineRadarBase;
			static std::vector<uint16_t> _OnlineRadarPrev;
			static int _OnlineRadarW = 0;
			static int _OnlineRadarH = 0;
			static unsigned _OnlineRadarLastTick = 0xFFFFFFFFu;
			static FieldHudProfile _OnlineRadarLastProfile = FHUD_NEUTRAL;
			FieldHudProfile const rp = Field_Hud_Profile((watched != NULL) ? watched : PlayerPtr);
			unsigned const sweep_tick = radarnow / 33u;
			bool const need_radar_pass = complete || Map.LastDrawRect.Is_Valid() || rp != _OnlineRadarLastProfile || sweep_tick != _OnlineRadarLastTick;
			Map.LastDrawRect = RECT_NONE;
			if (need_radar_pass) {
				_OnlineRadarLastTick = sweep_tick;
				_OnlineRadarLastProfile = rp;
				FieldHudTokens const & rtk = Field_Hud_Tokens(rp);
				bool const is565 = Shell_Surface_Is_565();
				bool const do_sweep = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL);
				float const sphase = do_sweep ? ((float)(radarnow % 9000u) / 9000.0f) : -1.0f;
				float const band_h = full_r.Height * 0.27f;
				float const band_y0 = (sphase >= 0.0f && sphase < 0.75f) ? (-band_h * 1.2f + (sphase / 0.75f) * (full_r.Height + band_h * 2.2f)) : -1000.0f;
				float const band_y1 = band_y0 + band_h;
				int const ar = (rtk.Accent >> 16) & 255, ag = (rtk.Accent >> 8) & 255, ab = rtk.Accent & 255;
				int const lr = (rtk.Lit >> 16) & 255, lg = (rtk.Lit >> 8) & 255, lb = rtk.Lit & 255;
				float const ox0 = 30.8f * _Scale, ox1 = 409.2f * _Scale;
				float const oy0 = 168.3f * _Scale, oy1 = 495.5f * _Scale;
				float const ocut = 35.6f * _Scale;
				int const tick_w = std::max(3, (int)std::lround(5.0f * _Scale));
				int const mid_w = std::max(8, (int)std::lround(16.0f * _Scale));
				int const tick_step = std::max(8, (int)std::lround(15.0f * _Scale));
				int const mid_y = full_r.Height / 2;
				int const cx0 = std::max(0, full_r.X);
				int const cy0 = std::max(0, full_r.Y);
				int const cx1 = std::min(SidebarSurface->Get_Width(), full_r.X + full_r.Width);
				int const cy1 = std::min(SidebarSurface->Get_Height(), full_r.Y + full_r.Height);
				int const bw = cx1 - cx0;
				int const bh = cy1 - cy0;
				if (bw > 0 && bh > 0) {
					bool const reset_buf = complete || _OnlineRadarW != bw || _OnlineRadarH != bh || _OnlineRadarBase.size() != (size_t)bw * bh;
					if (reset_buf) {
						_OnlineRadarW = bw;
						_OnlineRadarH = bh;
						_OnlineRadarBase.assign((size_t)bw * bh, 0u);
						_OnlineRadarPrev.assign((size_t)bw * bh, 0u);
					}
					CompositeDirty_Push_Known_Lock();
					uint8_t * raw = (uint8_t *)SidebarSurface->Lock();
					if (raw != nullptr && SidebarSurface->Bytes_Per_Pixel() == 2) {
						int const sstr = SidebarSurface->Stride();
						uint32_t const * base_px = (_Canvas != nullptr) ? _Canvas->Get_Pixels() : nullptr;
						int const base_w = (_Canvas != nullptr) ? _Canvas->Get_Width() : 0;
						int const base_h = (_Canvas != nullptr) ? _Canvas->Get_Height() : 0;
						for (int row = 0; row < bh; row++) {
							int const sy = cy0 + row;
							int const ly = sy - full_r.Y;
							float const fy = (float)sy + 0.5f;
							float inset = 0.0f;
							bool row_out = false;
							if (rp == FHUD_NOD) {
								if (fy < oy0 || fy > oy1) {
									row_out = true;
								} else {
									if (fy < oy0 + ocut) inset = std::max(inset, (oy0 + ocut) - fy);
									if (fy > oy1 - ocut) inset = std::max(inset, fy - (oy1 - ocut));
								}
							}
							bool const tick_y_ok = (rp != FHUD_NOD) || (fy >= oy0 + ocut * 0.6f && fy <= oy1 - ocut * 0.6f);
							uint16_t * sp = (uint16_t *)(raw + (size_t)sy * sstr) + cx0;
							uint16_t * bp = _OnlineRadarBase.data() + (size_t)row * bw;
							uint16_t * pp = _OnlineRadarPrev.data() + (size_t)row * bw;
							bool const scan = ((ly % 4) == 3);
							float const sweep_t = (ly >= band_y0 && ly <= band_y1) ? ((ly - band_y0) / std::max(1.0f, band_h)) : -1.0f;
							int const sw_a = (sweep_t >= 0.0f) ? (int)std::lround((sweep_t > 0.94f ? (0.08f + (sweep_t - 0.94f) / 0.06f * 0.28f) : (sweep_t / 0.94f * 0.08f)) * 255.0f) : 0;
							int const vig_top = (ly < 22) ? (22 - ly) * 5 : 0;
							int const vig_bot = (ly > full_r.Height - 16) ? (ly - (full_r.Height - 16)) * 5 : 0;
							int const dark = std::min(160, (scan ? 34 : 0) + vig_top + vig_bot);
							bool const on_tick = tick_y_ok && ((ly % tick_step) < 2);
							bool const on_mid = tick_y_ok && (std::abs(ly - mid_y) < 1);
							for (int col = 0; col < bw; col++) {
								int const sx = cx0 + col;
								int const lx = sx - full_r.X;
								float const fx = (float)sx + 0.5f;
								uint16_t const cur = sp[col];
								if (reset_buf || cur != pp[col]) {
									bp[col] = cur;
								}
								uint16_t styled;
								if (rp == FHUD_NOD && (row_out || fx < ox0 + inset || fx > ox1 - inset)) {
									unsigned const bg = (base_px != nullptr && sx >= 0 && sx < base_w && sy >= 0 && sy < base_h) ? (base_px[(size_t)sy * base_w + sx] & 0xFFFFFFu) : 0x0E0D0Cu;
									styled = To_16(bg, is565);
								} else {
									uint16_t const p = bp[col];
									int r, g, b;
									if (is565) {
										r = ((p >> 11) & 31) * 255 / 31;
										g = ((p >> 5) & 63) * 255 / 63;
										b = (p & 31) * 255 / 31;
									} else {
										r = ((p >> 10) & 31) * 255 / 31;
										g = ((p >> 5) & 31) * 255 / 31;
										b = (p & 31) * 255 / 31;
									}
									if (dark > 0) {
										int const keep = 255 - dark;
										r = (r * keep) >> 8;
										g = (g * keep) >> 8;
										b = (b * keep) >> 8;
									}
									if (sw_a > 0) {
										r = std::min(255, r + ((lr * sw_a) >> 8));
										g = std::min(255, g + ((lg * sw_a) >> 8));
										b = std::min(255, b + ((lb * sw_a) >> 8));
									}
									bool const edge_corner = (on_mid && (lx < mid_w || lx >= full_r.Width - mid_w)) || (on_tick && (lx < tick_w || lx >= full_r.Width - tick_w));
									if (edge_corner) {
										r = (r + ar) >> 1;
										g = (g + ag) >> 1;
										b = (b + ab) >> 1;
									}
									styled = To_16(((unsigned)r << 16) | ((unsigned)g << 8) | (unsigned)b, is565);
								}
								sp[col] = styled;
								pp[col] = styled;
							}
						}
					}
					if (raw != nullptr) SidebarSurface->Unlock();
					CompositeDirty_Pop_Known_Lock();
					Rect const dirty_r(cx0, cy0, bw, bh);
					CompositeDirty_Mark_Surface(SidebarSurface, dirty_r);
					if (VisibleSurface != NULL && !Video_Get_Playfield_Present()) {
						VisibleSurface->Blit_From(Rect(dirty_r.X + SidebarRect.X, dirty_r.Y, dirty_r.Width, dirty_r.Height), *SidebarSurface, dirty_r);
					}
				}
			}
		}
	}

	FrameProf::Mark prof_updates;
	Update_Bar();
	Update_Super();
	Update_Cmds();
	Update_Roster();
	Update_Squad();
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
	Update_Wheel();
	Update_Tip();
	prof_updates.Stop(FrameProf::S_Hud_Update);
	{
		bool const show_anim_cameos = GameActive && ScenarioActive && !movie && !_ScoreIsOn && !_TxIsModal
			&& !Hud_Wheel_Is_Open() && !_LogIsOn && !_BayIsOpen && (spectate != 1)
			&& (AccessOptions.ReduceFlashes == ACCESS_FLASHES_FULL);
		GpuShell_Set_Hud_Cameos_Visible(show_anim_cameos);
	}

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

	Video_Hold_Cloud_Overlay(true);
	Pause_Scenario();
	Pause_Ingame_Movie(false);		// The pause stopped the movie as well; it is what is to play.
	Keyboard->Clear();
	_TxIsModal = true;
	_TxGadget.IsDimming = false;
	_TxHasWindow = false;

	bool ended = false;
	int hover = -1;
	unsigned shown = timeGetTime();
	while (GameActive) {
		if (OwnerDraw::Dialog_Message_Handler()) {
			break;
		}
		Viewdiag_Tx_Pass(ended);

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
	Viewdiag_Tx_Done(ended);

	_TxIsModal = false;
	_TxGadget.IsDimming = false;
	Tx_Skip();
	Keyboard->Clear();
	Resume_Scenario();
	Video_Hold_Cloud_Overlay(false);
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
	key = Hash_Add(Hash_Add(Hash_Add(key, Accent()), (unsigned)Tactical_Screen_Rect().Width), (unsigned)AccessOptions.HudPopupBackground);

	bool const alpha_plate = AccessOptions.HudPopupBackground < 100;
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
				if (colon != std::string::npos && colon > 0 && colon < 64) {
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
				if (colon != std::string::npos && colon > 0 && colon < 64) {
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
						headink = Scheme_Text_Ink(lines[index].Color);
						head += ":";
					}
				}
			}
			if (editing && caret) {
				text += "_";
			}

			float headw = head.empty() ? 0.0f : (caption ? _Over->Measure(head.c_str(), SHELL_FONT_HUD_LABEL, 20.0f, 0.14f) : _Over->Measure(head.c_str(), SHELL_FONT_BODY_BOLD, size)) + 18.0f;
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
				indent = row.Head.empty() ? 0.0f : (row.IsCaption ? _Over->Measure(row.Head.c_str(), SHELL_FONT_HUD_LABEL, 20.0f, 0.14f) : _Over->Measure(row.Head.c_str(), SHELL_FONT_BODY_BOLD, size)) + 18.0f;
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
		if (_MsgWidth <= 0 || _MsgHeight <= 0
			|| (alpha_plate ? !Popup_Ready(_MsgWidth, _MsgHeight) : !_Over->Resize(std::max(_Over->Get_Width(), _MsgWidth), std::max(_Over->Get_Height(), _MsgHeight)))) {
			_MsgKey = 0;
			return;
		}
		if (_MsgImage == nullptr || _MsgImage->Get_Width() < _MsgWidth || _MsgImage->Get_Height() < _MsgHeight) {
			delete _MsgImage;
			_MsgImage = new DSurface(_MsgWidth, _MsgHeight);
			_TimerKey = 0;
			_TipKey = 0;
		}
		ShellCanvasClass * canvas = alpha_plate ? _PopupCanvas : _Over;
		canvas->Set_Transform(_Scale, 0.0f, 0.0f);
		canvas->Set_Clip(0.0f, 0.0f, boxw, boxh);
		if (alpha_plate) {
			canvas->Clear_Transparent();
		} else {
			canvas->Fill(0.0f, 0.0f, boxw, boxh, SHELL_PANEL);
		}
		int const rule_alpha = alpha_plate ? std::clamp(AccessOptions.HudPopupBackground * 255 / 40, 0, 255) : 255;
		bool const shadow_text = AccessOptions.HudPopupBackground < 50;
		for (size_t index = 0; index < rows.size(); index++) {
			RowStruct const & row = rows[index];
			float top = rowh * index;
			if (row.IsEdit) {
				canvas->Fill(0.0f, top, boxw, rowh, SHELL_PANEL2, alpha_plate ? 190 : 255);
			}
			if (rule_alpha > 0 || row.IsEdit) {
				canvas->Fill(0.0f, top, 5.0f, rowh, Accent(), row.IsEdit ? 255 : rule_alpha);
			}
			if (row.IsFirst && index > 0 && rule_alpha > 0) {
				canvas->Fill(5.0f, top, boxw - 5.0f, 1.0f, SHELL_RULE, rule_alpha);
			}
			int const shadow_alpha = row.Alpha * 210 / 255;
			if (!row.Head.empty()) {
				if (row.IsCaption) {
					if (shadow_text && shadow_alpha > 0) canvas->Text(pad + 1.5f, top + 11.5f, row.Head.c_str(), SHELL_FONT_HUD_LABEL, 20.0f, 0x050709, SHELL_ALIGN_LEFT, 0.14f, shadow_alpha);
					canvas->Text(pad, top + 10.0f, row.Head.c_str(), SHELL_FONT_HUD_LABEL, 20.0f, row.HeadInk, SHELL_ALIGN_LEFT, 0.14f, row.Alpha);
				} else {
					if (shadow_text && shadow_alpha > 0) canvas->Text(pad + 1.5f, top + 5.5f, row.Head.c_str(), SHELL_FONT_BODY_BOLD, size, 0x050709, SHELL_ALIGN_LEFT, 0.0f, shadow_alpha);
					canvas->Text(pad, top + 4.0f, row.Head.c_str(), SHELL_FONT_BODY_BOLD, size, row.HeadInk, SHELL_ALIGN_LEFT, 0.0f, row.Alpha);
				}
			}
			if (shadow_text && shadow_alpha > 0) canvas->Text(pad + indents[index] + 1.5f, top + 5.5f, row.Text.c_str(), SHELL_FONT_BODY, size, 0x050709, SHELL_ALIGN_LEFT, 0.0f, shadow_alpha);
			canvas->Text(pad + indents[index], top + 4.0f, row.Text.c_str(), SHELL_FONT_BODY, size, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.0f, row.Alpha);
		}
		if (alpha_plate && rule_alpha > 0) {
			canvas->Frame(0.0f, 0.0f, boxw, boxh, 1.5f, SHELL_RULE, rule_alpha);
		}
		canvas->Clear_Clip();
		canvas->Sync();
		if (alpha_plate) {
			Copy_Alpha_Keyed_Canvas(*canvas, _MsgWidth, _MsgHeight, *_MsgImage, AccessOptions.HudPopupBackground);
		} else {
			Copy_Canvas(*canvas, 0, 0, _MsgWidth, _MsgHeight, *_MsgImage, 0, 0);
		}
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
	if (_HordeVoteGadget.Width > 0 && left + _MsgWidth > _HordeVoteGadget.X - 8) {
		top = std::max(top, _HordeVoteGadget.Y + _HordeVoteGadget.Height + (int)(12.0f * _Scale));
	}
	if (_AchGadget.Width > 0 && left + _MsgWidth > _AchGadget.X - 8) {
		top = std::max(top, _AchGadget.Y + _AchGadget.Height + (int)(12.0f * _Scale));
	}
	LivePlay::Box const bar = LivePlay::Panel_Bounds();
	if (bar.W > 0 && left + _MsgWidth > bar.X - 8) {
		top = std::max(top, bar.Y + bar.H + (int)(12.0f * _Scale));
	}
	int width = std::min(_MsgWidth, CompositeSurface->Get_Width() - left);
	int height = std::min(_MsgHeight, CompositeSurface->Get_Height() - top);
	if (_MsgImage == nullptr || width <= 0 || height <= 0 || left < 0 || top < 0) {
		return;
	}
	Video_Ui_Scope_Rect(left, top, width, height);
	if (alpha_plate) {
		Emit_Hud_Popup_Plate(left, top, width, height);
	}
	CompositeSurface->Blit_From(Rect(left, top, width, height), *_MsgImage, Rect(0, 0, width, height), alpha_plate);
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
		float const least = 9.0f / _Scale;		// Never under 9 pixels.
		float const size = Fit_Size(*_Over, text, SHELL_FONT_BODY_BOLD, std::max(17.0f, least), std::max(10.0f, least), std::max(60.0f, Tactical_Screen_Rect().Width / _Scale - 48.0f));
		float boxw = _Over->Measure(text, SHELL_FONT_BODY_BOLD, size) + 24.0f;
		float boxh = size + 13.0f;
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
	if (_LogIsOn || Hud_Wheel_Is_Open() || Session.Messages.Is_Edit() || PlayerPtr == NULL || PlayerPtr->IsObserver) {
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
	if (_LogIsOn || Hud_Wheel_Is_Open() || Session.Messages.Is_Edit()) {
		return;
	}
	if (Hud_Active() && Session.Type != GAME_NORMAL) {
		_ScoreIsOn = !_ScoreIsOn;
		_ScoreAt = 0;
	} else {
		Map.Zoom_Mode_Control();
	}
}


void Hud_Set_Trial_Demo(int super_count)
{
	_SuperDemo = std::clamp(super_count, 0, HUD_SUPER_MAX);
	_SuperKey = 0;
}


void Hud_Set_Trial_Radar_Cause(int cause)
{
	_TrialRadarCause = cause;
	_Pieces[PIECE_RADAR].IsValid = false;
}
